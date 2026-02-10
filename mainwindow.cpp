#include "mainwindow.h"
#include "xorworker.h"

#include <QApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QCheckBox>
#include <QRadioButton>
#include <QSpinBox>
#include <QProgressBar>
#include <QTextEdit>
#include <QPushButton>
#include <QFileDialog>
#include <QMessageBox>
#include <QDir>
#include <QDirIterator>
#include <QButtonGroup>
#include <QLabel>
#include <QRegularExpression>
#include <QDateTime>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    buildUi();
    setWindowTitle(QStringLiteral("XOR File Processor"));
    resize(720, 620);

    m_pollTimer = new QTimer(this);
    connect(m_pollTimer, &QTimer::timeout, this, &MainWindow::onTimerTick);
}

MainWindow::~MainWindow()
{
    if (m_workerThread && m_workerThread->isRunning()) {
        if (m_worker) m_worker->requestCancel();
        m_workerThread->quit();
        m_workerThread->wait(5000);
    }
}

// ─── UI ──────────────────────────────────────────────────────────────────────

void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *mainLay = new QVBoxLayout(central);

    // --- Input group ---
    auto *grpInput  = new QGroupBox(QStringLiteral("Входные файлы"), central);
    auto *inputForm = new QFormLayout(grpInput);

    auto *inputDirRow = new QHBoxLayout;
    m_editInputDir = new QLineEdit(grpInput);
    m_editInputDir->setPlaceholderText(QStringLiteral("Каталог с входными файлами"));
    auto *btnBrowseIn = new QPushButton(QStringLiteral("..."), grpInput);
    btnBrowseIn->setFixedWidth(36);
    connect(btnBrowseIn, &QPushButton::clicked, this, &MainWindow::onBrowseInput);
    inputDirRow->addWidget(m_editInputDir);
    inputDirRow->addWidget(btnBrowseIn);
    inputForm->addRow(QStringLiteral("Каталог:"), inputDirRow);

    m_editMask = new QLineEdit(QStringLiteral("*.txt"), grpInput);
    m_editMask->setToolTip(QStringLiteral(
        "Маски через пробел, например: *.txt *.bin testFile.dat"));
    inputForm->addRow(QStringLiteral("Маска файлов:"), m_editMask);

    m_chkDeleteSource = new QCheckBox(QStringLiteral("Удалять входные файлы после обработки"), grpInput);
    inputForm->addRow(m_chkDeleteSource);

    mainLay->addWidget(grpInput);

    // --- Output group ---
    auto *grpOutput  = new QGroupBox(QStringLiteral("Выходные файлы"), central);
    auto *outputForm = new QFormLayout(grpOutput);

    auto *outDirRow = new QHBoxLayout;
    m_editOutputDir = new QLineEdit(grpOutput);
    m_editOutputDir->setPlaceholderText(QStringLiteral("Каталог для результатов"));
    auto *btnBrowseOut = new QPushButton(QStringLiteral("..."), grpOutput);
    btnBrowseOut->setFixedWidth(36);
    connect(btnBrowseOut, &QPushButton::clicked, this, &MainWindow::onBrowseOutput);
    outDirRow->addWidget(m_editOutputDir);
    outDirRow->addWidget(btnBrowseOut);
    outputForm->addRow(QStringLiteral("Каталог:"), outDirRow);

    auto *dupRow = new QHBoxLayout;
    m_radOverwrite = new QRadioButton(QStringLiteral("Перезаписать"), grpOutput);
    m_radCounter   = new QRadioButton(QStringLiteral("Добавить счётчик"), grpOutput);
    m_radOverwrite->setChecked(true);
    auto *bg = new QButtonGroup(grpOutput);
    bg->addButton(m_radOverwrite);
    bg->addButton(m_radCounter);
    dupRow->addWidget(m_radOverwrite);
    dupRow->addWidget(m_radCounter);
    dupRow->addStretch();
    outputForm->addRow(QStringLiteral("Дубликаты:"), dupRow);

    mainLay->addWidget(grpOutput);

    // --- XOR key ---
    auto *grpXor  = new QGroupBox(QStringLiteral("XOR-ключ (8 байт)"), central);
    auto *xorForm = new QFormLayout(grpXor);
    m_editXorKey  = new QLineEdit(QStringLiteral("0102030405060708"), grpXor);
    m_editXorKey->setMaxLength(16);
    m_editXorKey->setToolTip(QStringLiteral(
        "16 шестнадцатеричных символов = 8 байт, например: 0A1B2C3D4E5F6A7B"));
    xorForm->addRow(QStringLiteral("Hex-значение:"), m_editXorKey);
    mainLay->addWidget(grpXor);

    // --- Timer ---
    auto *grpTimer  = new QGroupBox(QStringLiteral("Режим запуска"), central);
    auto *timerLay  = new QHBoxLayout(grpTimer);
    m_spinInterval  = new QSpinBox(grpTimer);
    m_spinInterval->setRange(1, 86400);
    m_spinInterval->setValue(10);
    m_spinInterval->setSuffix(QStringLiteral(" сек"));
    timerLay->addWidget(new QLabel(QStringLiteral("Интервал:"), grpTimer));
    timerLay->addWidget(m_spinInterval);

    m_btnStartOnce = new QPushButton(QStringLiteral("Разовый запуск"), grpTimer);
    m_btnStartTimer = new QPushButton(QStringLiteral("Запуск по таймеру"), grpTimer);
    m_btnStopTimer  = new QPushButton(QStringLiteral("Остановить таймер"), grpTimer);
    m_btnCancel     = new QPushButton(QStringLiteral("Отмена"), grpTimer);
    m_btnStopTimer->setEnabled(false);
    m_btnCancel->setEnabled(false);
    timerLay->addWidget(m_btnStartOnce);
    timerLay->addWidget(m_btnStartTimer);
    timerLay->addWidget(m_btnStopTimer);
    timerLay->addWidget(m_btnCancel);
    timerLay->addStretch();

    connect(m_btnStartOnce,  &QPushButton::clicked, this, &MainWindow::onStartOnce);
    connect(m_btnStartTimer, &QPushButton::clicked, this, &MainWindow::onStartTimer);
    connect(m_btnStopTimer,  &QPushButton::clicked, this, &MainWindow::onStopTimer);
    connect(m_btnCancel,     &QPushButton::clicked, this, &MainWindow::onCancel);

    mainLay->addWidget(grpTimer);

    // --- Progress ---
    m_progress = new QProgressBar(central);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setTextVisible(true);
    mainLay->addWidget(m_progress);

    // --- Log ---
    m_log = new QTextEdit(central);
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(180);
    mainLay->addWidget(m_log);

    setCentralWidget(central);
}

// ─── Browse slots ────────────────────────────────────────────────────────────

void MainWindow::onBrowseInput()
{
    QString dir = QFileDialog::getExistingDirectory(this,
        QStringLiteral("Выберите каталог входных файлов"), m_editInputDir->text());
    if (!dir.isEmpty()) m_editInputDir->setText(dir);
}

void MainWindow::onBrowseOutput()
{
    QString dir = QFileDialog::getExistingDirectory(this,
        QStringLiteral("Выберите каталог результатов"), m_editOutputDir->text());
    if (!dir.isEmpty()) m_editOutputDir->setText(dir);
}

// ─── Helpers ─────────────────────────────────────────────────────────────────

QStringList MainWindow::collectInputFiles() const
{
    QString inputDir = m_editInputDir->text().trimmed();
    if (inputDir.isEmpty()) return {};

    QDir dir(inputDir);
    if (!dir.exists()) return {};

    // Parse masks separated by spaces
    QStringList masks = m_editMask->text().trimmed().split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (masks.isEmpty()) masks << QStringLiteral("*");

    QStringList result;
    for (const QString &mask : masks) {
        QStringList entries = dir.entryList({mask}, QDir::Files | QDir::Readable);
        for (const QString &f : entries) {
            QString full = dir.absoluteFilePath(f);
            if (!result.contains(full))
                result.append(full);
        }
    }
    return result;
}

QByteArray MainWindow::parseXorKey() const
{
    QString hex = m_editXorKey->text().trimmed();
    // Pad with zeroes on the right to 16 hex chars
    while (hex.size() < 16) hex.append('0');
    hex = hex.left(16);
    return QByteArray::fromHex(hex.toLatin1());
}

void MainWindow::setUiBusy(bool busy)
{
    m_busy = busy;
    m_btnStartOnce->setEnabled(!busy);
    m_btnStartTimer->setEnabled(!busy && !m_pollTimer->isActive());
    m_btnCancel->setEnabled(busy);
}

// ─── Processing ──────────────────────────────────────────────────────────────

void MainWindow::runProcessing()
{
    QStringList files = collectInputFiles();
    if (files.isEmpty()) {
        m_log->append(QStringLiteral("[%1] Нет файлов для обработки.")
                          .arg(QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss"))));
        return;
    }

    QByteArray key = parseXorKey();
    if (key.size() != 8) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"),
                             QStringLiteral("XOR-ключ должен быть 8 байт (16 hex-символов)."));
        return;
    }

    QString outDir = m_editOutputDir->text().trimmed();
    if (outDir.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"),
                             QStringLiteral("Укажите каталог для результатов."));
        return;
    }

    setUiBusy(true);
    m_progress->setValue(0);

    // Create worker + thread
    m_workerThread = new QThread(this);
    m_worker = new XorWorker;  // no parent — moved to thread
    m_worker->setParams(files, outDir, key,
                        m_chkDeleteSource->isChecked(),
                        m_radOverwrite->isChecked());
    m_worker->moveToThread(m_workerThread);

    connect(m_workerThread, &QThread::started,  m_worker, &XorWorker::process);
    connect(m_worker, &XorWorker::progressChanged, m_progress, &QProgressBar::setValue);
    connect(m_worker, &XorWorker::statusMessage, this, [this](const QString &msg) {
        m_log->append(QStringLiteral("[%1] %2")
                          .arg(QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss")),
                               msg));
    });
    connect(m_worker, &XorWorker::finished, this, &MainWindow::onWorkerFinished);

    // Cleanup
    connect(m_worker, &XorWorker::finished, m_workerThread, &QThread::quit);
    connect(m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_workerThread, &QThread::finished, m_workerThread, &QObject::deleteLater);

    m_workerThread->start();
}

void MainWindow::onWorkerFinished(int ok, int err)
{
    Q_UNUSED(ok); Q_UNUSED(err);
    setUiBusy(false);
    m_worker       = nullptr;
    m_workerThread = nullptr;
}

// ─── Buttons ─────────────────────────────────────────────────────────────────

void MainWindow::onStartOnce()
{
    if (m_busy) return;
    m_log->append(QStringLiteral("═══ Разовый запуск ═══"));
    runProcessing();
}

void MainWindow::onStartTimer()
{
    if (m_pollTimer->isActive()) return;
    int sec = m_spinInterval->value();
    m_log->append(QStringLiteral("═══ Запуск по таймеру, интервал %1 с ═══").arg(sec));
    m_pollTimer->start(sec * 1000);
    m_btnStartTimer->setEnabled(false);
    m_btnStopTimer->setEnabled(true);
    // Run immediately as well
    onTimerTick();
}

void MainWindow::onStopTimer()
{
    m_pollTimer->stop();
    m_btnStartTimer->setEnabled(!m_busy);
    m_btnStopTimer->setEnabled(false);
    m_log->append(QStringLiteral("═══ Таймер остановлен ═══"));
}

void MainWindow::onCancel()
{
    if (m_worker) {
        m_worker->requestCancel();
        m_log->append(QStringLiteral("Запрос на отмену отправлен..."));
    }
}

void MainWindow::onTimerTick()
{
    if (m_busy) return; // skip tick if previous run is still active
    runProcessing();
}
