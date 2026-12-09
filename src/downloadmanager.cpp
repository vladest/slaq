#include <QLoggingCategory>
#include "downloadmanager.h"
#include "slackconfig.h"
#include "slacksecurity.h"
#include <QDebug>
#include <QFileDialog>
#include <QWindow>

Q_STATIC_LOGGING_CATEGORY(lcDownloadManager, "slaq.DownloadManager")

DownloadManager::DownloadManager(QObject *parent)
    : QObject(parent)
{
}

DownloadManager::~DownloadManager()
{
    if (currentDownload != nullptr) {
        currentDownload->abort();
        currentDownload->deleteLater();
        currentDownload = nullptr;
    }
    if (output.isOpen()) {
        output.close();
    }
    qDeleteAll(m_temporaryDownloads);
    m_temporaryDownloads.clear();
}

void DownloadManager::saveAttachment(QWindow *window, const QUrl &url, const QString &name,
                                     const QString &title, const QString &mimeType, const QString &token)
{
    QString filename = SlackSecurity::sanitizeFilename(name, {});
    if (filename.isEmpty()) {
        filename = SlackSecurity::sanitizeFilename(title);
        const QString extension = QMimeDatabase().mimeTypeForName(mimeType).preferredSuffix();
        if (!extension.isEmpty() && QFileInfo(filename).suffix().isEmpty())
            filename += u'.' + extension;
    }
    auto *dialog = new QFileDialog(nullptr, tr("Save attachment"),
                                   QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setAcceptMode(QFileDialog::AcceptSave);
    dialog->selectFile(filename);
    if (window) {
        dialog->winId();
        dialog->windowHandle()->setTransientParent(window);
        connect(window, &QObject::destroyed, dialog, &QWidget::close);
    }
    connect(dialog, &QDialog::accepted, this, [this, dialog, url, token] {
        const auto paths = dialog->selectedFiles();
        if (!paths.isEmpty())
            append(url, paths.first(), token);
    });
    dialog->open();
}

void DownloadManager::append(const QUrl &url, const QString &where, const QString &token)
{
    const bool shouldStart = !m_downloading && downloadQueue.isEmpty();

    DownloadRequest dreq;
    dreq.what = url;
    dreq.where = where;
    dreq.token = token;

    downloadQueue.enqueue(dreq);
    ++totalCount;

    if (shouldStart) {
        m_downloading = true;
        QTimer::singleShot(0, this, SLOT(startNextDownload()));
    }
}

void DownloadManager::clearBuffer(const QUrl &url)
{
    m_downloadedBuffers[url].clear();
}

QByteArray DownloadManager::buffer(const QUrl &url)
{
    return m_downloadedBuffers.value(url);
}

QString DownloadManager::saveFileName(const QUrl &url)
{
    const QString path = url.isLocalFile() ? url.toLocalFile() : url.path();
    const QFileInfo fi(path);
    const QString dirPath = fi.absolutePath();
    QString basename = SlackSecurity::sanitizeFilename(fi.fileName());

    if (basename.isEmpty()) {
        basename = QLatin1String("download");
    }

    QString fullPath = dirPath + QDir::separator() + basename;
    if (QFile::exists(fullPath)) {
        // already exists, don't overwrite
        int i = 0;
        while (QFile::exists(fullPath + QLatin1Char('.') + QString::number(i))) {
            ++i;
        }
        fullPath += QLatin1Char('.') + QString::number(i);
    }

    return fullPath;
}

void DownloadManager::startNextDownload()
{
    if (downloadQueue.isEmpty()) {
        m_downloading = false;
        qCDebug(lcDownloadManager, "%d/%d files downloaded successfully", downloadedCount, totalCount);
        emit allFinished();
        return;
    }

    m_downloading = true;
    currentRequest = downloadQueue.dequeue();

    if (!SlackSecurity::isAllowedAuthUrl(currentRequest.what)) {
        qCWarning(lcDownloadManager) << "Blocked download to untrusted URL:" << currentRequest.what.scheme() << currentRequest.what.host();
        emit finished(currentRequest.what, QString(), QNetworkReply::ContentAccessDenied);
        startNextDownload();
        return;
    }

    if (currentRequest.where == "buffer") {
        m_downloadedBuffers[currentRequest.what] = QByteArray();
    } else if (currentRequest.where == "temp") {
        QTemporaryFile *tempFile = new QTemporaryFile();
        if (!tempFile->open()) {
            qCWarning(lcDownloadManager, "Problem opening temporary save file for download '%s': %s",
                     currentRequest.what.toEncoded().constData(),
                     qPrintable(tempFile->errorString()));
            delete tempFile;
            startNextDownload();
            return;                 // skip this download
        }
        if (QTemporaryFile *oldTemp = m_temporaryDownloads.take(currentRequest.what)) {
            delete oldTemp;
        }
        m_temporaryDownloads[currentRequest.what] = tempFile;
    } else {
        const QUrl targetUrl = currentRequest.where.startsWith(QLatin1String("file:"))
                ? QUrl(currentRequest.where)
                : QUrl::fromLocalFile(currentRequest.where);
        QString filename = saveFileName(targetUrl);
        output.setFileName(filename);
        if (!output.open(QIODevice::WriteOnly)) {
            qCWarning(lcDownloadManager, "Problem opening save file '%s' for download '%s': %s",
                     qPrintable(filename), currentRequest.what.toEncoded().constData(),
                     qPrintable(output.errorString()));

            startNextDownload();
            return;                 // skip this download
        }
    }

    QNetworkRequest request(currentRequest.what);
    const QString cookie = SlackConfig::instance()->sessionCookieForToken(currentRequest.token);
    SlackSecurity::applySlackAuthHeaders(request, currentRequest.token, cookie);
    currentDownload = manager.get(request);
    connect(currentDownload, SIGNAL(downloadProgress(qint64,qint64)),
            SLOT(downloadProgress(qint64,qint64)));
    connect(currentDownload, SIGNAL(finished()),
            SLOT(downloadFinished()));
    connect(currentDownload, SIGNAL(readyRead()),
            SLOT(downloadReadyRead()));

    // prepare the output
    qCDebug(lcDownloadManager) << "Downloading from" << currentRequest.what.host();
    downloadTime.start();
}

void DownloadManager::downloadProgress(qint64 bytesReceived, qint64 bytesTotal)
{
    if (bytesTotal <= 0) {
        return;
    }
    emit downloaded(currentRequest.what, static_cast<qreal>(bytesReceived) / static_cast<qreal>(bytesTotal));
}

void DownloadManager::downloadFinished()
{
    emit downloaded(currentRequest.what, 1.0);
    QString _fileName;
    if (currentRequest.where != QLatin1String("buffer")) {
        if (currentRequest.where == QLatin1String("temp")) {
            QTemporaryFile *tf = m_temporaryDownloads.value(currentRequest.what);
            if (tf != nullptr) {
                _fileName = tf->fileName();
                tf->close();
            }
        } else {
            _fileName = output.fileName();
            output.close();
        }
    }

    if (currentDownload->error() || isHttpRedirect()) {
        // download failed
        qCWarning(lcDownloadManager, "Failed: %s\n", qPrintable(currentDownload->errorString()));
        if (currentRequest.where == QLatin1String("buffer")) {
            m_downloadedBuffers[currentRequest.what].clear();
        } else if (currentRequest.where == QLatin1String("temp")) {
            QTemporaryFile *tf = m_temporaryDownloads.value(currentRequest.what);
            delete tf;
            m_temporaryDownloads.remove(currentRequest.what);
        } else {
            output.remove();
        }
    } else {
        qCDebug(lcDownloadManager) << "Succeeded.";
        emit finished(currentRequest.what, _fileName, currentDownload->error());
        ++downloadedCount;
    }

    currentDownload->deleteLater();
    currentDownload = nullptr;
    startNextDownload();
}

void DownloadManager::downloadReadyRead()
{
    if (currentRequest.where == QLatin1String("buffer")) {
        m_downloadedBuffers[currentRequest.what].append(currentDownload->readAll());
    }  else if (currentRequest.where == QLatin1String("temp")) {
        QTemporaryFile *tf = m_temporaryDownloads.value(currentRequest.what);
        if (tf != nullptr) {
            tf->write( currentDownload->readAll());
        }
    } else {
        output.write(currentDownload->readAll());
    }
}

bool DownloadManager::isHttpRedirect() const
{
    int statusCode = currentDownload->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    return statusCode == 301 || statusCode == 302 || statusCode == 303
           || statusCode == 305 || statusCode == 307 || statusCode == 308;
}

void DownloadManager::reportRedirect()
{
    int statusCode = currentDownload->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QUrl requestUrl = currentDownload->request().url();

    QVariant target = currentDownload->attribute(QNetworkRequest::RedirectionTargetAttribute);
    if (!target.isValid()) {
        return;
    }
    QUrl redirectUrl = target.toUrl();
    if (redirectUrl.isRelative()) {
        redirectUrl = requestUrl.resolved(redirectUrl);
    }
    qCDebug(lcDownloadManager) << "Redirected to: " << redirectUrl.toDisplayString();
}
