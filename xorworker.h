#ifndef XORWORKER_H
#define XORWORKER_H

#include <QObject>
#include <QStringList>
#include <QByteArray>
#include <atomic>

class XorWorker : public QObject
{
    Q_OBJECT
public:
    explicit XorWorker(QObject *parent = nullptr);

    void setParams(const QStringList &inputFiles,
                   const QString &outputDir,
                   const QByteArray &xorKey,
                   bool deleteSource,
                   bool overwriteDuplicates);

    void requestCancel();

signals:
    void progressChanged(int percent);
    void statusMessage(const QString &msg);
    void fileProcessed(const QString &inputFile, const QString &outputFile);
    void finished(int processedCount, int errorCount);

public slots:
    void process();

private:
    QString resolveOutputPath(const QString &inputFile) const;
    bool xorFile(const QString &inputPath, const QString &outputPath);

    QStringList m_inputFiles;
    QString     m_outputDir;
    QByteArray  m_xorKey;        // 8 bytes
    bool        m_deleteSource = false;
    bool        m_overwrite    = true;
    std::atomic<bool> m_cancelled{false};
};

#endif // XORWORKER_H
