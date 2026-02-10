#include "xorworker.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QElapsedTimer>

static constexpr qint64 BUFFER_SIZE = 64 * 1024; // 64 KB chunks

XorWorker::XorWorker(QObject *parent)
    : QObject(parent)
{
}

void XorWorker::setParams(const QStringList &inputFiles,
                          const QString &outputDir,
                          const QByteArray &xorKey,
                          bool deleteSource,
                          bool overwriteDuplicates)
{
    m_inputFiles   = inputFiles;
    m_outputDir    = outputDir;
    m_xorKey       = xorKey;
    m_deleteSource = deleteSource;
    m_overwrite    = overwriteDuplicates;
    m_cancelled.store(false);
}

void XorWorker::requestCancel()
{
    m_cancelled.store(true);
}

QString XorWorker::resolveOutputPath(const QString &inputFile) const
{
    QFileInfo fi(inputFile);
    QString baseName  = fi.completeBaseName();
    QString suffix    = fi.suffix();
    QString candidate = m_outputDir + QDir::separator() + fi.fileName();

    if (m_overwrite) {
        return candidate;
    }

    // Add counter if file exists
    if (!QFile::exists(candidate)) {
        return candidate;
    }

    int counter = 1;
    while (true) {
        QString numbered = m_outputDir + QDir::separator()
                           + baseName + QStringLiteral("_%1").arg(counter);
        if (!suffix.isEmpty())
            numbered += QStringLiteral(".") + suffix;
        if (!QFile::exists(numbered))
            return numbered;
        ++counter;
    }
}

bool XorWorker::xorFile(const QString &inputPath, const QString &outputPath)
{
    QFile inFile(inputPath);
    if (!inFile.open(QIODevice::ReadOnly)) {
        emit statusMessage(QStringLiteral("Ошибка открытия: %1").arg(inputPath));
        return false;
    }

    QFile outFile(outputPath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit statusMessage(QStringLiteral("Ошибка создания: %1").arg(outputPath));
        return false;
    }

    const char *key = m_xorKey.constData();
    const int keyLen = m_xorKey.size(); // always 8
    qint64 totalSize  = inFile.size();
    qint64 bytesRead  = 0;
    qint64 globalOffset = 0;

    QByteArray buffer;
    buffer.resize(BUFFER_SIZE);

    while (!inFile.atEnd()) {
        if (m_cancelled.load()) {
            outFile.close();
            QFile::remove(outputPath);
            return false;
        }

        bytesRead = inFile.read(buffer.data(), BUFFER_SIZE);
        if (bytesRead <= 0)
            break;

        // XOR each byte with the 8-byte key (cyclic)
        for (qint64 i = 0; i < bytesRead; ++i) {
            buffer.data()[i] ^= key[(globalOffset + i) % keyLen];
        }
        globalOffset += bytesRead;

        qint64 written = outFile.write(buffer.constData(), bytesRead);
        if (written != bytesRead) {
            emit statusMessage(QStringLiteral("Ошибка записи: %1").arg(outputPath));
            return false;
        }
    }

    inFile.close();
    outFile.close();
    return true;
}

void XorWorker::process()
{
    int total   = m_inputFiles.size();
    int done    = 0;
    int errors  = 0;

    QDir().mkpath(m_outputDir);

    QElapsedTimer timer;
    timer.start();

    for (int i = 0; i < total; ++i) {
        if (m_cancelled.load()) {
            emit statusMessage(QStringLiteral("Обработка отменена."));
            break;
        }

        const QString &inPath = m_inputFiles.at(i);
        emit statusMessage(QStringLiteral("Обработка [%1/%2]: %3")
                               .arg(i + 1).arg(total).arg(QFileInfo(inPath).fileName()));

        QString outPath = resolveOutputPath(inPath);

        // Ensure we don't overwrite the source when dirs match
        if (QFileInfo(inPath).absoluteFilePath() == QFileInfo(outPath).absoluteFilePath()) {
            outPath = resolveOutputPath(inPath + ".tmp_xor_rename");
            // will get a counter suffix
        }

        if (xorFile(inPath, outPath)) {
            ++done;
            emit fileProcessed(inPath, outPath);

            if (m_deleteSource) {
                if (!QFile::remove(inPath)) {
                    emit statusMessage(QStringLiteral("Не удалось удалить: %1").arg(inPath));
                }
            }
        } else {
            if (!m_cancelled.load())
                ++errors;
        }

        int pct = static_cast<int>(((i + 1) * 100) / total);
        emit progressChanged(pct);
    }

    double elapsed = timer.elapsed() / 1000.0;
    emit statusMessage(QStringLiteral("Готово. Обработано: %1, ошибок: %2, время: %3 с")
                           .arg(done).arg(errors).arg(elapsed, 0, 'f', 2));
    emit finished(done, errors);
}
