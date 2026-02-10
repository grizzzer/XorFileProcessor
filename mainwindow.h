#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QThread>
#include <QTimer>

class QLineEdit;
class QCheckBox;
class QRadioButton;
class QSpinBox;
class QProgressBar;
class QTextEdit;
class QPushButton;
class QGroupBox;
class XorWorker;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onBrowseInput();
    void onBrowseOutput();
    void onStartOnce();
    void onStartTimer();
    void onStopTimer();
    void onCancel();
    void onWorkerFinished(int ok, int err);
    void onTimerTick();

private:
    void buildUi();
    QStringList collectInputFiles() const;
    QByteArray  parseXorKey() const;
    void runProcessing();
    void setUiBusy(bool busy);

    // --- UI ---
    QLineEdit    *m_editInputDir    = nullptr;
    QLineEdit    *m_editMask        = nullptr;
    QCheckBox    *m_chkDeleteSource = nullptr;
    QLineEdit    *m_editOutputDir   = nullptr;
    QRadioButton *m_radOverwrite    = nullptr;
    QRadioButton *m_radCounter      = nullptr;
    QSpinBox     *m_spinInterval    = nullptr;
    QLineEdit    *m_editXorKey      = nullptr;
    QProgressBar *m_progress        = nullptr;
    QTextEdit    *m_log             = nullptr;
    QPushButton  *m_btnStartOnce    = nullptr;
    QPushButton  *m_btnStartTimer   = nullptr;
    QPushButton  *m_btnStopTimer    = nullptr;
    QPushButton  *m_btnCancel       = nullptr;

    // --- Logic ---
    QThread   *m_workerThread = nullptr;
    XorWorker *m_worker       = nullptr;
    QTimer    *m_pollTimer    = nullptr;
    bool       m_busy = false;
};

#endif // MAINWINDOW_H
