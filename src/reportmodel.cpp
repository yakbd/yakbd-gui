#include "reportmodel.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

namespace kbl {

ReportModel::ReportModel(QObject *parent) : QAbstractListModel(parent) {}

int ReportModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QHash<int, QByteArray> ReportModel::roleNames() const
{
    return {
        {ClassRole, "entryClass"}, {SeverityRole, "severity"}, {KindRole, "kind"},
        {MessageRole, "message"},  {LocationRole, "location"}, {PointerRole, "pointer"},
        {DetailRole, "detail"},    {NavigableRole, "navigable"}, {MissingRole, "missing"},
        {SourceRole, "source"},
    };
}

QVariant ReportModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= int(m_rows.size()))
        return {};
    const ReportEntry &e = m_all[size_t(m_rows[size_t(index.row())])];
    switch (role) {
    case Qt::DisplayRole:
    case MessageRole: return e.message;
    case ClassRole: return e.entryClass;
    case SeverityRole: return e.severity;
    case KindRole: return e.kind;
    case LocationRole: {
        if (!e.pointer.isEmpty())
            return e.missing ? e.pointer + QStringLiteral(" (not in the file)") : e.pointer;
        QString loc = e.file;
        if (e.line > 0)
            loc += QStringLiteral(":%1").arg(e.line);
        if (!e.path.isEmpty())
            loc += (loc.isEmpty() ? QString() : QStringLiteral(" ")) + e.path;
        return loc;
    }
    case PointerRole: return e.pointer;
    case DetailRole: return e.detail;
    case NavigableRole: return !e.pointer.isEmpty();
    case MissingRole: return e.missing;
    case SourceRole: return e.source;
    }
    return {};
}

void ReportModel::setFilter(const QString &f)
{
    if (f == m_filter)
        return;
    m_filter = f;
    refilter();
    emit filterChanged();
}

void ReportModel::setStale(bool s)
{
    if (s == m_stale)
        return;
    m_stale = s;
    emit staleChanged();
}

// Problems: what needs the person's attention: errors and warnings of any class, and the editor's own notes (an
// info from yakbd, such as how an import handled a key, is in All).
static bool isProblem(const ReportEntry &e)
{
    return e.severity == QLatin1String("error") || e.severity == QLatin1String("warning") || e.editorNote;
}

bool ReportModel::accepts(const ReportEntry &e) const
{
    if (m_filter == QLatin1String("all"))
        return true;
    if (m_filter == QLatin1String("losses"))
        return e.entryClass == QLatin1String("loss");
    if (m_filter == QLatin1String("defaults"))
        return e.entryClass == QLatin1String("defaulted");
    return isProblem(e);
}

void ReportModel::refilter()
{
    beginResetModel();
    m_rows.clear();
    for (size_t i = 0; i < m_all.size(); ++i)
        if (accepts(m_all[i]))
            m_rows.push_back(int(i));
    // Errors first, then warnings, then the rest, each in report order.
    auto rank = [&](int i) {
        const QString &s = m_all[size_t(i)].severity;
        return s == QLatin1String("error") ? 0 : s == QLatin1String("warning") ? 1 : 2;
    };
    std::stable_sort(m_rows.begin(), m_rows.end(), [&](int a, int b) { return rank(a) < rank(b); });
    endResetModel();
}

bool ReportModel::load(const QByteArray &json, const QString &source)
{
    QJsonParseError err;
    const QJsonDocument d = QJsonDocument::fromJson(json, &err);
    // Report format 1 (docs/report-file.md of yakbd-cli): where.pointer is a JSON Pointer into a .kbl.json input,
    // where.path never is.
    if (!d.isObject() || d.object().value(QStringLiteral("format")).toInt() != 1)
        return false;
    const QJsonObject root = d.object();
    const bool import = source == QLatin1String("import");
    m_all.clear();
    if (import)
        m_import.clear();
    m_source = source;
    m_toolVersion = root.value(QStringLiteral("tool")).toObject().value(QStringLiteral("version")).toString();
    // An import's locations are in its source file, not in the document.
    const bool inDocument =
        root.value(QStringLiteral("input")).toObject().value(QStringLiteral("format")).toString() == QLatin1String("kbl.json");
    for (const QJsonValue &v : root.value(QStringLiteral("entries")).toArray()) {
        const QJsonObject o = v.toObject();
        ReportEntry e;
        e.source = source;
        e.fromImport = import;
        e.entryClass = o.value(QStringLiteral("class")).toString();
        e.severity = o.value(QStringLiteral("severity")).toString();
        e.kind = o.value(QStringLiteral("kind")).toString();
        e.message = o.value(QStringLiteral("message")).toString();
        const QJsonObject where = o.value(QStringLiteral("where")).toObject();
        e.file = where.value(QStringLiteral("file")).toString();
        e.line = where.value(QStringLiteral("line")).toInt();
        e.path = where.value(QStringLiteral("path")).toString();
        e.missing = where.value(QStringLiteral("missing")).toBool();
        const QJsonValue det = o.value(QStringLiteral("detail"));
        if (det.isObject())
            e.detail = QString::fromUtf8(QJsonDocument(det.toObject()).toJson(QJsonDocument::Compact));
        else if (det.isArray())
            e.detail = QString::fromUtf8(QJsonDocument(det.toArray()).toJson(QJsonDocument::Compact));
        else if (!det.isUndefined())
            e.detail = det.toVariant().toString();
        if (inDocument && where.contains(QStringLiteral("pointer")))
            e.pointer = where.value(QStringLiteral("pointer")).toString();
        m_all.push_back(e);
        if (import)
            m_import.push_back(e);
    }
    if (!import)
        m_all.insert(m_all.end(), m_import.begin(), m_import.end());
    appendTool();
    if (m_hasNote && !noteYields())
        m_all.push_back(m_note);
    recount();
    m_stale = false;
    refilter();
    emit countsChanged();
    emit staleChanged();
    return true;
}

void ReportModel::appendTool()
{
    for (const ReportEntry &t : m_tool) {
        const bool reported = std::any_of(m_all.begin(), m_all.end(), [&t](const ReportEntry &e) {
            return !e.fromTool && !e.editorNote && e.kind == t.kind && e.pointer == t.pointer;
        });
        if (!reported)
            m_all.push_back(t);
    }
}

void ReportModel::setToolEntries(const std::vector<ReportEntry> &entries)
{
    if (m_tool.empty() && entries.empty())
        return;
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [](const ReportEntry &e) { return e.fromTool; }), m_all.end());
    m_tool = entries;
    for (ReportEntry &e : m_tool)
        e.fromTool = true;
    appendTool();
    recount();
    refilter();
    emit countsChanged();
}

void ReportModel::dropImport(bool fromList)
{
    m_import.clear();
    if (!fromList)
        return;
    const auto from = std::remove_if(m_all.begin(), m_all.end(), [](const ReportEntry &e) { return e.fromImport; });
    if (from == m_all.end())
        return;
    m_all.erase(from, m_all.end());
    recount();
    refilter();
    emit countsChanged();
}

void ReportModel::recount()
{
    m_errors = m_warnings = m_losses = m_defaults = m_problems = 0;
    for (const auto &e : m_all) {
        if (e.severity == QLatin1String("error"))
            ++m_errors;
        else if (e.severity == QLatin1String("warning"))
            ++m_warnings;
        if (e.entryClass == QLatin1String("loss"))
            ++m_losses;
        if (e.entryClass == QLatin1String("defaulted"))
            ++m_defaults;
        if (isProblem(e))
            ++m_problems;
    }
}

// A yielding note is left out while the CLI's report has an entry at its pointer (installer.supplies of yakbd 0.6 to
// 0.9, windows.langIdMissing from 0.10.0, a warning from 0.10.1, says what the note about the Windows language says).
bool ReportModel::noteYields() const
{
    if (!m_note.yields || m_note.pointer.isEmpty())
        return false;
    return std::any_of(m_all.begin(), m_all.end(),
                       [this](const ReportEntry &e) { return !e.editorNote && e.pointer == m_note.pointer; });
}

void ReportModel::setNote(const ReportEntry &note)
{
    clearNote();
    m_note = note;
    m_note.editorNote = true;
    m_note.source = QStringLiteral("editor");
    m_hasNote = true;
    if (!noteYields())
        m_all.push_back(m_note);
    recount();
    refilter();
    emit countsChanged();
}

void ReportModel::clearNote()
{
    if (!m_hasNote)
        return;
    m_hasNote = false;
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [](const ReportEntry &e) { return e.editorNote; }),
                m_all.end());
    recount();
    refilter();
    emit countsChanged();
}

void ReportModel::clear()
{
    beginResetModel();
    m_all.clear();
    m_import.clear();
    m_tool.clear();
    m_rows.clear();
    m_hasNote = false;
    m_errors = m_warnings = m_losses = m_defaults = m_problems = 0;
    m_source.clear();
    m_toolVersion.clear();
    endResetModel();
    emit countsChanged();
}

} // namespace kbl
