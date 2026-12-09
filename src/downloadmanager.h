#pragma once

#include <QtNetwork>
#include <QtCore>
#include <QHash>
#include <QTemporaryFile>

class QWindow;

class DownloadManager: public QObject
{
    Q_OBJECT
public:
    explicit DownloadManager(QObject *parent = nullptr);
    ~DownloadManager() override;

    Q_INVOKABLE void saveAttachment(QWindow *window, const QUrl &url, const QString &name,
                                    const QString &title, const QString &mimeType, const QString &token);
    Q_INVOKABLE void append(const QUrl &url, const QString& where, const QString& token);
    Q_INVOKABLE void clearBuffer(const QUrl &url);
    Q_INVOKABLE QByteArray buffer(const QUrl &url);

    struct DownloadRequest {
        QUrl what;
        QString where;
        QString token;
    };

signals:
    void allFinished();
    void finished(const QUrl& url, const QString& fileName, QNetworkReply::NetworkError error);
    void downloaded(const QUrl& url, qreal progress);

private slots:
    void startNextDownload();
    void downloadProgress(qint64 bytesReceived, qint64 bytesTotal);
    void downloadFinished();
    void downloadReadyRead();

private:
    QString saveFileName(const QUrl &url);
    bool isHttpRedirect() const;
    void reportRedirect();

    QNetworkAccessManager manager;
    QQueue<DownloadRequest> downloadQueue;
    QNetworkReply *currentDownload = nullptr;
    QFile output;
    QElapsedTimer downloadTime;
    DownloadRequest currentRequest;
    QHash<QUrl, QByteArray> m_downloadedBuffers;
    QHash<QUrl, QTemporaryFile*> m_temporaryDownloads;

    int downloadedCount = 0;
    int totalCount = 0;
    bool m_downloading = false;
};

