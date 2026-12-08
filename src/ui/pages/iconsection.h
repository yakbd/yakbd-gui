// The Windows Target page's "Taskbar icon" section: targets.windows.indicatorIcon (format 0.5). The editor converts
// nothing itself: a chosen .png or .ico goes through `yakbd icon <file> -json`, and the .ico it returns is stored as
// base64 in one undo step (a "0.4" file becomes "0.5" in the same step). The section shows the CLI's warnings (also in
// the Problems panel while the stored icon is the one they are about), a preview, the placement and Save/Remove.
#pragma once

#include <QGroupBox>
#include <QImage>
#include <QPointer>

#include <functional>

class QComboBox;
class QLabel;
class QProcess;
class QPushButton;

namespace kbl {

class AppSettings;
class Asker;
class Cli;
class KblDocument;
class ReportModel;
class SchemaModel;

class IconPreview;

class IndicatorIconSection : public QGroupBox
{
    Q_OBJECT

public:
    static constexpr const char *pointer = "/targets/windows/indicatorIcon";

    IndicatorIconSection(KblDocument *doc, Cli *cli, ReportModel *report, AppSettings *settings,
                         std::function<Asker &()> asker, QWidget *parent = nullptr);
    ~IndicatorIconSection() override;

    // Runs the CLI on an image (Choose…, a drop); a file that is not .png or .ico is refused with a message.
    void useImage(const QString &path);
    bool busy() const { return bool(m_proc); }
    // The line under the buttons: the CLI's warnings, the format raise, a refusal or an error ("" for none).
    QString message() const;

    // The frame of an icon Windows draws the indicator from at a display scaling (100, 125, 150, 200 %): an index
    // into frameSizes (each frame's width), -1 for none. See the .cpp for the measurements behind it.
    static int previewFrame(const QList<int> &frameSizes, int scalePercent);

signals:
    void iconRunFinished(bool ok); // for tests: the CLI run of useImage ended (ok: the document has its icon)

protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    void choose();
    void saveAs();
    void remove();
    void setPlacement(int index);
    void onFinished();
    void sync();
    void reset();
    QString currentIco() const;
    void showMessage();

    KblDocument *m_doc;
    Cli *m_cli;
    ReportModel *m_report;
    AppSettings *m_settings;
    std::function<Asker &()> m_asker;

    IconPreview *m_preview;
    QLabel *m_empty;
    QLabel *m_message;
    QPushButton *m_choose;
    QPushButton *m_save;
    QPushButton *m_remove;
    QComboBox *m_placement;

    QPointer<QProcess> m_proc;
    QString m_procFile;      // the image the running CLI converts
    int m_generation = 0;    // a new document drops a run for the old one
    int m_procGeneration = 0;
    QString m_madeIco;       // the ico the last run made (its warnings belong to it)
    QStringList m_warnings;  // the last run's warnings
    QStringList m_kinds;     // and their kinds
    bool m_raised = false;   // the last run raised the file to format 0.5
    QString m_note;          // a refusal or an error, until the next action or another document
    QString m_shownIco;      // the ico the preview shows
};

} // namespace kbl
