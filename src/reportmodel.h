// The CLI's report (`-report file.json`) as a list model for the Problems panel.
#pragma once

#include <QAbstractListModel>
#include <QJsonObject>

namespace kbl {

struct ReportEntry {
    QString entryClass; // diagnostic, loss, defaulted
    QString severity;   // info, accept, warning, error
    QString kind;
    QString message;
    QString file;
    int line = 0;
    QString path;       // as reported
    QString pointer;    // a JSON Pointer into the open document, or empty
    bool missing = false; // the document has no value at pointer yet (a default rule fills it)
    QString detail;     // compact JSON
    bool editorNote = false; // the editor's own note (setNote), not the CLI's
    bool yields = false;     // an editor note that is left out while the CLI reports at the same pointer
    bool fromImport = false; // from the conversion that made the open document (kept through later checks)
    bool fromTool = false;   // from a tool run of the editor's own (setToolEntries; kept through later checks)
    QString source;          // the command whose report holds it (import, validate, ...), "editor" for a note
};

class ReportModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY countsChanged)
    Q_PROPERTY(int warningCount READ warningCount NOTIFY countsChanged)
    Q_PROPERTY(int lossCount READ lossCount NOTIFY countsChanged)
    Q_PROPERTY(int defaultCount READ defaultCount NOTIFY countsChanged)
    Q_PROPERTY(int problemCount READ problemCount NOTIFY countsChanged)
    Q_PROPERTY(int total READ total NOTIFY countsChanged)
    Q_PROPERTY(QString source READ source NOTIFY countsChanged)
    Q_PROPERTY(QString toolVersion READ toolVersion NOTIFY countsChanged)
    Q_PROPERTY(bool stale READ stale WRITE setStale NOTIFY staleChanged)

public:
    enum Roles {
        ClassRole = Qt::UserRole + 1,
        SeverityRole,
        KindRole,
        MessageRole,
        LocationRole,
        PointerRole,
        DetailRole,
        NavigableRole,
        MissingRole,
        SourceRole,
    };
    explicit ReportModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filter() const { return m_filter; }
    void setFilter(const QString &f);
    int errorCount() const { return m_errors; }
    int warningCount() const { return m_warnings; }
    int lossCount() const { return m_losses; }
    int defaultCount() const { return m_defaults; }
    int problemCount() const { return m_problems; }
    int total() const { return int(m_all.size()); }
    QString source() const { return m_source; }
    QString toolVersion() const { return m_toolVersion; }
    bool stale() const { return m_stale; }
    void setStale(bool s);

    // Reads a report (format 1; false for anything else). Its pointers are links into the open document unless the
    // CLI read another file (an import). An import's entries (source "import") stay in the list, marked, through the
    // reports that follow, until dropImport or clear: what the conversion lost or changed is only reported once.
    bool load(const QByteArray &json, const QString &source);
    // The open document is no longer the converted one as it came (saved, or the import failed): later reports
    // no longer carry the import's entries; fromList also takes them out of the list now.
    void dropImport(bool fromList = true);
    bool hasImport() const { return !m_import.empty(); }
    Q_INVOKABLE void clear();
    // One note of the editor's own, shown with every report that follows until clearNote or clear (a new document).
    void setNote(const ReportEntry &note);
    void clearNote();
    bool hasNote() const { return m_hasNote; }
    // The diagnostics of a CLI run the editor made itself outside the checks (`yakbd icon` for the chosen taskbar
    // icon): shown with every report that follows until replaced (an empty list removes them) or clear(). One the
    // check reports too (the same kind at the same pointer) is left out while it does.
    void setToolEntries(const std::vector<ReportEntry> &entries);
    const std::vector<ReportEntry> &entries() const { return m_all; }

signals:
    void filterChanged();
    void countsChanged();
    void staleChanged();

private:
    void refilter();
    bool accepts(const ReportEntry &e) const;
    void recount();
    bool noteYields() const;
    void appendTool();

    std::vector<ReportEntry> m_all;
    std::vector<ReportEntry> m_import; // the import's entries, kept for the reports that follow
    std::vector<ReportEntry> m_tool;   // setToolEntries
    std::vector<int> m_rows;
    QString m_filter = QStringLiteral("problems");
    QString m_source;
    QString m_toolVersion;
    int m_errors = 0, m_warnings = 0, m_losses = 0, m_defaults = 0, m_problems = 0;
    bool m_stale = false;
    ReportEntry m_note;
    bool m_hasNote = false;
};

} // namespace kbl
