#include <QLoggingCategory>
#include "youtubevideourlparser.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

#ifdef SLAQ_HAS_QTWEBENGINE
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#endif

Q_STATIC_LOGGING_CATEGORY(lcYoutubeVideoUrlParser, "slaq.YoutubeVideoUrlParser")

namespace {

constexpr int kResolveTimeoutMs = 20000;
constexpr int kDefaultStreamTtlSecs = 3 * 60 * 60;
constexpr qint64 kMaxProxyHeaderBytes = 16 * 1024;
constexpr qint64 kProxyReadBufferSize = 256 * 1024;

QByteArray httpReasonPhrase(int statusCode)
{
    switch (statusCode) {
    case 200: return QByteArrayLiteral("OK");
    case 206: return QByteArrayLiteral("Partial Content");
    case 400: return QByteArrayLiteral("Bad Request");
    case 403: return QByteArrayLiteral("Forbidden");
    case 404: return QByteArrayLiteral("Not Found");
    case 405: return QByteArrayLiteral("Method Not Allowed");
    case 416: return QByteArrayLiteral("Range Not Satisfiable");
    case 502: return QByteArrayLiteral("Bad Gateway");
    default:  return QByteArrayLiteral("Status");
    }
}

void writeSimpleHttpError(QTcpSocket *socket, int statusCode, const QByteArray &message)
{
    if (socket == nullptr || socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    QByteArray resp;
    resp.append("HTTP/1.1 ");
    resp.append(QByteArray::number(statusCode));
    resp.append(' ');
    resp.append(httpReasonPhrase(statusCode));
    resp.append("\r\nContent-Type: text/plain\r\nContent-Length: ");
    resp.append(QByteArray::number(message.size()));
    resp.append("\r\nConnection: close\r\n\r\n");
    resp.append(message);
    socket->write(resp);
    socket->disconnectFromHost();
}

QString cleanSlackTitle(const QString &rawTitle)
{
    QString title = rawTitle.trimmed();
    // Strip Slack mrkdwn link wrapper: <https://...|Display Title>
    if (title.startsWith(QLatin1Char('<')) && title.endsWith(QLatin1Char('>'))) {
        const int pipeIdx = title.indexOf(QLatin1Char('|'));
        if (pipeIdx > 0) {
            title = title.mid(pipeIdx + 1, title.size() - pipeIdx - 2);
        } else {
            title = title.mid(1, title.size() - 2);
        }
    }
    return title.simplified().left(120);
}

QString detectJsRuntimeArg()
{
    static const struct { const char *name; const char *bin; } kRuntimes[] = {
        { "deno", "deno" },
        { "node", "node" },
        { "bun", "bun" },
        { "quickjs", "qjs" },
    };
    for (const auto &rt : kRuntimes) {
        const QString path = QStandardPaths::findExecutable(QString::fromLatin1(rt.bin));
        if (!path.isEmpty()) {
            return QString::fromLatin1(rt.name) + QLatin1Char(':') + path;
        }
    }
    return QString();
}

QString findYtDlpBinary()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("yt-dlp")),
        QDir(appDir).filePath(QStringLiteral("../libexec/yt-dlp")),
        QDir::home().filePath(QStringLiteral(".local/bin/yt-dlp")),
        QStandardPaths::findExecutable(QStringLiteral("yt-dlp"))
    };
    for (const QString &candidate : candidates) {
        if (candidate.isEmpty()) {
            continue;
        }
        const QFileInfo fi(candidate);
        if (fi.exists() && fi.isExecutable()) {
            return fi.absoluteFilePath();
        }
    }
    return QString();
}

} // namespace

YoutubeVideoUrlParser::YoutubeVideoUrlParser(QObject *parent)
    : QObject(parent)
{
    m_ytDlpPath = findYtDlpBinary();
    if (!m_ytDlpPath.isEmpty()) {
        qCDebug(lcYoutubeVideoUrlParser) << "Using yt-dlp binary:" << m_ytDlpPath;
    }
    m_webKitHelperPath = findWebKitHelperBinary();

    m_youtubeIdRegular.setPattern(
        QStringLiteral("(?:https?://)?(?:www\\.|m\\.|music\\.)?youtube\\.com/watch\\?(?:[^#\\s]*&)?v=([A-Za-z0-9_-]{11})(?:[&#/?]|$)"));
    m_youtubeIdShort.setPattern(
        QStringLiteral("(?:https?://)?(?:www\\.)?youtu\\.be/([A-Za-z0-9_-]{11})(?:[?#&/]|$)"));
    m_youtubeIdEmbed.setPattern(
        QStringLiteral("(?:https?://)?(?:www\\.)?youtube(?:-nocookie)?\\.com/embed/([A-Za-z0-9_-]{11})(?:[?#&/]|$)"));
    m_youtubeIdShortsOrLive.setPattern(
        QStringLiteral("(?:https?://)?(?:www\\.|m\\.)?youtube\\.com/(?:shorts|live)/([A-Za-z0-9_-]{11})(?:[?#&/]|$)"));
}

YoutubeVideoUrlParser::~YoutubeVideoUrlParser()
{
    for (auto it = m_inFlight.begin(); it != m_inFlight.end(); ++it) {
        if (it.value()) {
            it.value()->kill();
            it.value()->waitForFinished(1000);
        }
    }
    m_inFlight.clear();

    if (m_webPlayerProcess) {
        m_webPlayerProcess->terminate();
        if (!m_webPlayerProcess->waitForFinished(1000)) {
            m_webPlayerProcess->kill();
        }
    }
#ifdef SLAQ_HAS_QTWEBENGINE
    if (m_webEnginePlayer) {
        m_webEnginePlayer->close();
        delete m_webEnginePlayer;
    }
#endif
}

bool YoutubeVideoUrlParser::isValidVideoId(const QString &videoId)
{
    if (videoId.size() != 11) {
        return false;
    }
    for (QChar ch : videoId) {
        const ushort u = ch.unicode();
        const bool ok = (u >= 'a' && u <= 'z')
                        || (u >= 'A' && u <= 'Z')
                        || (u >= '0' && u <= '9')
                        || u == '-' || u == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

QString YoutubeVideoUrlParser::findWebKitHelperBinary()
{
#ifdef SLAQ_HAS_WEBKITGTK_HELPER
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("slaq-login-helper")),
        QDir(appDir).filePath(QStringLiteral("../libexec/slaq-login-helper")),
        QStandardPaths::findExecutable(QStringLiteral("slaq-login-helper"))
    };
    for (const QString &candidate : candidates) {
        if (!candidate.isEmpty()) {
            const QFileInfo fi(candidate);
            if (fi.exists() && fi.isExecutable()) {
                return fi.absoluteFilePath();
            }
        }
    }
#endif
    return QString();
}

bool YoutubeVideoUrlParser::webPlayerAvailable() const
{
#ifdef SLAQ_HAS_WEBKITGTK_HELPER
    if (!m_webKitHelperPath.isEmpty()) {
        return true;
    }
#endif
#ifdef SLAQ_HAS_QTWEBENGINE
    return true;
#else
    return false;
#endif
}

QDateTime YoutubeVideoUrlParser::extractExpiry(const QUrl &url)
{
    const QUrlQuery query(url);
    bool ok = false;
    const qint64 expireEpoch = query.queryItemValue(QStringLiteral("expire")).toLongLong(&ok);
    if (ok && expireEpoch > QDateTime::currentSecsSinceEpoch() + 60) {
        return QDateTime::fromSecsSinceEpoch(expireEpoch);
    }
    return QDateTime::currentDateTime().addSecs(kDefaultStreamTtlSecs);
}

QString YoutubeVideoUrlParser::generateToken()
{
    QByteArray raw(16, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(raw.data()), 4);
    return QString::fromLatin1(raw.toHex());
}

bool YoutubeVideoUrlParser::ensureProxyServer()
{
    if (m_proxyServer != nullptr && m_proxyServer->isListening()) {
        return true;
    }
    if (m_proxyNam == nullptr) {
        m_proxyNam = new QNetworkAccessManager(this);
    }
    if (m_proxyServer == nullptr) {
        m_proxyServer = new QTcpServer(this);
        connect(m_proxyServer, &QTcpServer::newConnection,
                this, &YoutubeVideoUrlParser::handleProxyConnection);
    }
    if (!m_proxyServer->listen(QHostAddress::LocalHost, 0)) {
        qCWarning(lcYoutubeVideoUrlParser) << "Failed to start local YouTube media proxy:" << m_proxyServer->errorString();
        return false;
    }
    return true;
}

void YoutubeVideoUrlParser::pruneExpiredRoutes()
{
    const QDateTime now = QDateTime::currentDateTime();
    for (auto it = m_proxyRoutes.begin(); it != m_proxyRoutes.end();) {
        if (it->validUntil <= now) {
            it = m_proxyRoutes.erase(it);
        } else {
            ++it;
        }
    }
}

QUrl YoutubeVideoUrlParser::registerProxyRoute(const QUrl &upstreamUrl,
                                               const QMap<QByteArray, QByteArray> &headers,
                                               const QDateTime &validUntil,
                                               const QString &ext,
                                               bool isHls)
{
    if (!ensureProxyServer()) {
        return upstreamUrl;
    }
    pruneExpiredRoutes();

    QString safeExt;
    for (QChar ch : ext) {
        if (ch.isLetterOrNumber()) {
            safeExt.append(ch.toLower());
        }
    }
    if (safeExt.isEmpty()) {
        safeExt = isHls ? QStringLiteral("m3u8") : QStringLiteral("mp4");
    }

    const QString token = generateToken();
    ProxyRoute route;
    route.upstreamUrl = upstreamUrl;
    route.headers = headers;
    route.validUntil = validUntil;
    route.isHls = isHls;
    m_proxyRoutes.insert(token, route);

    return QUrl(QStringLiteral("http://127.0.0.1:%1/%2.%3")
                    .arg(m_proxyServer->serverPort())
                    .arg(token, safeExt));
}

void YoutubeVideoUrlParser::handleProxyConnection()
{
    while (QTcpSocket *socket = m_proxyServer->nextPendingConnection()) {
        auto buffer = QSharedPointer<QByteArray>::create();
        auto handled = QSharedPointer<bool>::create(false);

        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer, handled]() {
            if (*handled) {
                return;
            }
            buffer->append(socket->readAll());
            const int headerEnd = buffer->indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                if (buffer->size() > kMaxProxyHeaderBytes) {
                    *handled = true;
                    writeSimpleHttpError(socket, 400, QByteArrayLiteral("Header too large"));
                }
                return;
            }
            *handled = true;
            serveProxyRequest(socket, buffer->left(headerEnd));
        });
    }
}

void YoutubeVideoUrlParser::serveProxyRequest(QTcpSocket *socket, const QByteArray &rawRequest)
{
    const QList<QByteArray> lines = rawRequest.split('\n');
    if (lines.isEmpty()) {
        writeSimpleHttpError(socket, 400, QByteArrayLiteral("Empty request"));
        return;
    }

    const QList<QByteArray> reqLine = lines.first().trimmed().split(' ');
    if (reqLine.size() < 2) {
        writeSimpleHttpError(socket, 400, QByteArrayLiteral("Malformed request line"));
        return;
    }

    const QByteArray method = reqLine.at(0).toUpper();
    if (method != "GET" && method != "HEAD") {
        writeSimpleHttpError(socket, 405, QByteArrayLiteral("Method Not Allowed"));
        return;
    }

    QString path = QString::fromLatin1(reqLine.at(1));
    const int queryPos = path.indexOf(QLatin1Char('?'));
    if (queryPos >= 0) {
        path.truncate(queryPos);
    }
    if (path.startsWith(QLatin1Char('/'))) {
        path.remove(0, 1);
    }
    const int dotPos = path.indexOf(QLatin1Char('.'));
    const QString token = dotPos >= 0 ? path.left(dotPos) : path;

    const auto it = m_proxyRoutes.constFind(token);
    if (it == m_proxyRoutes.constEnd() || it->validUntil <= QDateTime::currentDateTime()) {
        writeSimpleHttpError(socket, 404, QByteArrayLiteral("Stream expired or not found"));
        return;
    }

    const ProxyRoute route = it.value();

    // Extract client Range header for seeking
    QByteArray rangeHeader;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const int colon = line.indexOf(':');
        if (colon <= 0) {
            continue;
        }
        const QByteArray key = line.left(colon).trimmed().toLower();
        if (key == "range") {
            rangeHeader = line.mid(colon + 1).trimmed();
            break;
        }
    }

    dispatchProxyUpstream(socket, method, route, rangeHeader, 0);
}

void YoutubeVideoUrlParser::dispatchProxyUpstream(QTcpSocket *socket,
                                                  const QByteArray &method,
                                                  const ProxyRoute &route,
                                                  const QByteArray &rangeHeader,
                                                  int attempt)
{
    if (socket == nullptr || socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }

    QNetworkRequest upstreamReq(route.upstreamUrl);
    upstreamReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
    upstreamReq.setTransferTimeout(30000);
    for (auto hIt = route.headers.constBegin(); hIt != route.headers.constEnd(); ++hIt) {
        const QByteArray lowerKey = hIt.key().toLower();
        if (lowerKey == "host" || lowerKey == "connection" || lowerKey == "content-length"
            || lowerKey == "accept-encoding" || lowerKey == "range") {
            continue;
        }
        upstreamReq.setRawHeader(hIt.key(), hIt.value());
    }
    upstreamReq.setRawHeader("Accept-Encoding", "identity");
    if (!rangeHeader.isEmpty() && !route.isHls) {
        upstreamReq.setRawHeader("Range", rangeHeader);
    }

    QNetworkReply *reply = (method == "HEAD")
                               ? m_proxyNam->head(upstreamReq)
                               : m_proxyNam->get(upstreamReq);
    reply->setReadBufferSize(kProxyReadBufferSize);

    QPointer<QTcpSocket> sockPtr(socket);
    QPointer<QNetworkReply> replyPtr(reply);

    connect(socket, &QTcpSocket::disconnected, reply, [replyPtr]() {
        if (replyPtr && replyPtr->isRunning()) {
            replyPtr->abort();
        }
    });

    if (route.isHls && method == "GET") {
        // Rewrite upstream URLs inside HLS playlist so segment requests also get yt-dlp's headers
        connect(reply, &QNetworkReply::finished, this, [this, sockPtr, replyPtr, method, route, rangeHeader, attempt]() {
            if (!replyPtr) {
                return;
            }
            const int status = replyPtr->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QByteArray body = replyPtr->readAll();
            const QUrl baseUrl = replyPtr->url();
            replyPtr->deleteLater();
            if (!sockPtr || sockPtr->state() != QAbstractSocket::ConnectedState) {
                return;
            }
            if (status == 403 && attempt < 2) {
                const int delayMs = (attempt == 0) ? 2500 : 3000;
                qCDebug(lcYoutubeVideoUrlParser) << "YouTube HLS proxy got 403; retrying after" << delayMs << "ms warmup";
                QTimer::singleShot(delayMs, this, [this, sockPtr, method, route, rangeHeader, attempt]() {
                    dispatchProxyUpstream(sockPtr, method, route, rangeHeader, attempt + 1);
                });
                return;
            }
            if (status < 200 || status >= 300) {
                writeSimpleHttpError(sockPtr, status > 0 ? status : 502, QByteArrayLiteral("Upstream HLS error"));
                return;
            }
            QByteArray rewritten;
            const QList<QByteArray> playlistLines = body.split('\n');
            for (const QByteArray &rawLine : playlistLines) {
                const QByteArray trimmed = rawLine.trimmed();
                if (trimmed.isEmpty() || trimmed.startsWith('#')) {
                    rewritten.append(trimmed);
                    rewritten.append('\n');
                } else {
                    const QUrl resolved = baseUrl.resolved(QUrl(QString::fromUtf8(trimmed)));
                    const bool nestedHls = resolved.path().endsWith(QStringLiteral(".m3u8"), Qt::CaseInsensitive);
                    const QUrl proxied = registerProxyRoute(resolved, route.headers, route.validUntil,
                                                            nestedHls ? QStringLiteral("m3u8") : QStringLiteral("ts"),
                                                            nestedHls);
                    rewritten.append(proxied.toEncoded());
                    rewritten.append('\n');
                }
            }
            QByteArray header;
            header.append("HTTP/1.1 200 OK\r\n");
            header.append("Content-Type: application/vnd.apple.mpegurl\r\n");
            header.append("Content-Length: ");
            header.append(QByteArray::number(rewritten.size()));
            header.append("\r\nConnection: close\r\n\r\n");
            sockPtr->write(header);
            sockPtr->write(rewritten);
            sockPtr->disconnectFromHost();
        });
        return;
    }

    auto headersSent = QSharedPointer<bool>::create(false);
    auto retrying = QSharedPointer<bool>::create(false);

    auto sendHeadersIfReady = [this, sockPtr, replyPtr, headersSent, retrying, method, route, rangeHeader, attempt]() {
        if (*headersSent || *retrying || !sockPtr || !replyPtr
            || sockPtr->state() != QAbstractSocket::ConnectedState) {
            return;
        }
        const QVariant statusVar = replyPtr->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        if (!statusVar.isValid()) {
            return;
        }
        const int status = statusVar.toInt();
        // Skip intermediate 3xx redirects handled automatically by QNetworkAccessManager
        if (status >= 300 && status < 400) {
            return;
        }
        // YouTube enforces a ~4s warmup delay on freshly minted TVHTML5/web stream URLs
        // before googlevideo.com accepts them (returning HTTP 403 until then).
        if (status == 403 && attempt < 2) {
            *retrying = true;
            const int delayMs = (attempt == 0) ? 2500 : 3000;
            qCDebug(lcYoutubeVideoUrlParser) << "YouTube proxy upstream HTTP 403 for" << replyPtr->url().host()
                     << "- waiting" << delayMs << "ms for YouTube stream warmup (attempt" << (attempt + 1) << ")";
            replyPtr->abort();
            QTimer::singleShot(delayMs, this, [this, sockPtr, method, route, rangeHeader, attempt]() {
                dispatchProxyUpstream(sockPtr, method, route, rangeHeader, attempt + 1);
            });
            return;
        }
        if (status >= 400) {
            qCWarning(lcYoutubeVideoUrlParser) << "YouTube proxy upstream HTTP" << status << "for" << replyPtr->url().host();
        }
        *headersSent = true;
        QByteArray header;
        header.append("HTTP/1.1 ");
        header.append(QByteArray::number(status));
        header.append(' ');
        header.append(httpReasonPhrase(status));
        header.append("\r\n");

        const QByteArray contentType = replyPtr->rawHeader("Content-Type");
        header.append("Content-Type: ");
        header.append(contentType.isEmpty() ? QByteArrayLiteral("video/mp4") : contentType);
        header.append("\r\n");

        const QByteArray contentLength = replyPtr->rawHeader("Content-Length");
        if (!contentLength.isEmpty()) {
            header.append("Content-Length: ");
            header.append(contentLength);
            header.append("\r\n");
        }
        const QByteArray contentRange = replyPtr->rawHeader("Content-Range");
        if (!contentRange.isEmpty()) {
            header.append("Content-Range: ");
            header.append(contentRange);
            header.append("\r\n");
        }
        header.append("Accept-Ranges: bytes\r\n");
        header.append("Connection: close\r\n\r\n");
        sockPtr->write(header);
    };

    connect(reply, &QNetworkReply::metaDataChanged, this, sendHeadersIfReady);

    auto pumpData = [sockPtr, replyPtr, headersSent, retrying, sendHeadersIfReady]() {
        if (*retrying || !sockPtr || !replyPtr || sockPtr->state() != QAbstractSocket::ConnectedState) {
            return;
        }
        sendHeadersIfReady();
        if (!*headersSent || *retrying) {
            return;
        }
        // Apply backpressure so fast upstream downloads don't buffer unbounded data in RAM
        if (sockPtr->bytesToWrite() > 1024 * 1024) {
            return;
        }
        const QByteArray chunk = replyPtr->read(kProxyReadBufferSize);
        if (!chunk.isEmpty()) {
            sockPtr->write(chunk);
        }
    };

    connect(reply, &QNetworkReply::readyRead, this, pumpData);
    connect(socket, &QTcpSocket::bytesWritten, this, [pumpData](qint64) {
        pumpData();
    });

    connect(reply, &QNetworkReply::finished, this, [sockPtr, replyPtr, headersSent, retrying, sendHeadersIfReady]() {
        if (!replyPtr) {
            return;
        }
        if (*retrying) {
            replyPtr->deleteLater();
            return;
        }
        if (sockPtr && sockPtr->state() == QAbstractSocket::ConnectedState) {
            if (!*headersSent) {
                const QVariant statusVar = replyPtr->attribute(QNetworkRequest::HttpStatusCodeAttribute);
                if (statusVar.isValid()) {
                    sendHeadersIfReady();
                    if (*retrying) {
                        replyPtr->deleteLater();
                        return;
                    }
                } else {
                    writeSimpleHttpError(sockPtr, 502, replyPtr->errorString().toUtf8());
                    replyPtr->deleteLater();
                    return;
                }
            }
            const QByteArray remaining = replyPtr->readAll();
            if (!remaining.isEmpty()) {
                sockPtr->write(remaining);
            }
            sockPtr->disconnectFromHost();
        }
        replyPtr->deleteLater();
    });
}

QString YoutubeVideoUrlParser::parseVideoId(const QString &videoUrl) const
{
    if (videoUrl.isEmpty()) {
        return QString();
    }
    const QRegularExpression *patterns[] = {
        &m_youtubeIdRegular,
        &m_youtubeIdShort,
        &m_youtubeIdEmbed,
        &m_youtubeIdShortsOrLive
    };
    for (const QRegularExpression *re : patterns) {
        const QRegularExpressionMatch match = re->match(videoUrl);
        if (match.hasMatch()) {
            const QString id = match.captured(1);
            if (isValidVideoId(id)) {
                return id;
            }
        }
    }
    return QString();
}

bool YoutubeVideoUrlParser::isYoutubeUrl(const QString &videoUrl) const
{
    return !parseVideoId(videoUrl).isEmpty();
}

QUrl YoutubeVideoUrlParser::thumbnailUrl(const QString &videoId) const
{
    if (!isValidVideoId(videoId)) {
        return QUrl();
    }
    return QUrl(QStringLiteral("https://i.ytimg.com/vi/%1/hqdefault.jpg").arg(videoId));
}

bool YoutubeVideoUrlParser::isNotExpired(const QString &videoId) const
{
    const auto it = m_cache.constFind(videoId);
    if (it == m_cache.constEnd()) {
        return false;
    }
    return it->validUntil > QDateTime::currentDateTime().addSecs(60);
}

int YoutubeVideoUrlParser::expiredIn(const QString &videoId) const
{
    const auto it = m_cache.constFind(videoId);
    if (it == m_cache.constEnd()) {
        return 0;
    }
    const qint64 secs = QDateTime::currentDateTime().secsTo(it->validUntil);
    return secs > 0 ? static_cast<int>(secs) : 0;
}

void YoutubeVideoUrlParser::requestVideoUrl(const QString &videoId)
{
    if (!isValidVideoId(videoId)) {
        emit urlError(videoId, tr("Invalid YouTube video ID"));
        return;
    }

    if (isNotExpired(videoId)) {
        emit urlParsed(videoId, m_cache.value(videoId).proxyUrl);
        return;
    }

    if (m_inFlight.contains(videoId) && m_inFlight.value(videoId)) {
        return;
    }

    if (m_ytDlpPath.isEmpty()) {
        emit urlError(videoId, tr("yt-dlp is not installed"));
        return;
    }

    startYtDlpResolve(videoId, false);
}

void YoutubeVideoUrlParser::startYtDlpResolve(const QString &videoId, bool useFallbackClients)
{
    auto *proc = new QProcess(this);
    m_inFlight.insert(videoId, proc);

    auto *timeoutTimer = new QTimer(proc);
    timeoutTimer->setSingleShot(true);
    connect(timeoutTimer, &QTimer::timeout, proc, [proc, videoId]() {
        if (proc->state() != QProcess::NotRunning) {
            qCWarning(lcYoutubeVideoUrlParser) << "yt-dlp timed out for" << videoId;
            proc->kill();
        }
    });

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, videoId, useFallbackClients](int exitCode, QProcess::ExitStatus exitStatus) {
        m_inFlight.remove(videoId);
        const QByteArray stdOut = proc->readAllStandardOutput().trimmed();
        const QString stdErr = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        proc->deleteLater();

        if (exitStatus != QProcess::NormalExit || exitCode != 0) {
            QString errMsg = stdErr.section(QLatin1Char('\n'), -1).trimmed();
            if (errMsg.isEmpty()) {
                errMsg = tr("Failed to resolve YouTube stream");
            }
            if (!useFallbackClients) {
                qCDebug(lcYoutubeVideoUrlParser) << "yt-dlp default clients failed for" << videoId << "(" << errMsg << "), retrying fallback clients";
                startYtDlpResolve(videoId, true);
                return;
            }
            qCWarning(lcYoutubeVideoUrlParser) << "yt-dlp failed for" << videoId << ":" << errMsg;
            emit urlError(videoId, errMsg);
            return;
        }

        QJsonParseError parseErr;
        const QJsonDocument doc = QJsonDocument::fromJson(stdOut, &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
            if (!useFallbackClients) {
                startYtDlpResolve(videoId, true);
                return;
            }
            emit urlError(videoId, tr("Invalid yt-dlp metadata response"));
            return;
        }

        const QJsonObject obj = doc.object();
        const QUrl upstreamUrl(obj.value(QStringLiteral("url")).toString());
        if (!upstreamUrl.isValid()
            || (upstreamUrl.scheme() != QLatin1String("https") && upstreamUrl.scheme() != QLatin1String("http"))) {
            if (!useFallbackClients) {
                startYtDlpResolve(videoId, true);
                return;
            }
            emit urlError(videoId, tr("yt-dlp returned an invalid media URL"));
            return;
        }

        // YouTube's ANDROID_VR streams reject open-ended Range requests (>2 MB) with HTTP 403
        // when yt-dlp's JS challenge solver fails (common on older distro yt-dlp builds).
        const QString clientParam = QUrlQuery(upstreamUrl).queryItemValue(QStringLiteral("c"));
        if (!useFallbackClients && clientParam == QLatin1String("ANDROID_VR")) {
            qCDebug(lcYoutubeVideoUrlParser) << "yt-dlp returned ANDROID_VR stream for" << videoId << "- retrying android client";
            startYtDlpResolve(videoId, true);
            return;
        }
        if (useFallbackClients && clientParam == QLatin1String("ANDROID_VR")) {
            emit urlError(videoId,
                          tr("YouTube blocked this stream (try updating yt-dlp, or open in Player Window)"));
            return;
        }

        QMap<QByteArray, QByteArray> headers;
        const QJsonObject hdrsObj = obj.value(QStringLiteral("http_headers")).toObject();
        for (auto it = hdrsObj.constBegin(); it != hdrsObj.constEnd(); ++it) {
            headers.insert(it.key().toUtf8(), it.value().toString().toUtf8());
        }
        const QString cookies = obj.value(QStringLiteral("cookies")).toString();
        if (!cookies.isEmpty()) {
            headers.insert(QByteArrayLiteral("Cookie"), cookies.toUtf8());
        }

        const QString protocol = obj.value(QStringLiteral("protocol")).toString();
        const bool isHls = protocol.contains(QStringLiteral("m3u8"), Qt::CaseInsensitive)
                           || upstreamUrl.path().endsWith(QStringLiteral(".m3u8"), Qt::CaseInsensitive);
        const QString ext = obj.value(QStringLiteral("ext")).toString();
        const QDateTime validUntil = extractExpiry(upstreamUrl);

        // Route through localhost proxy so FFmpeg receives yt-dlp's exact User-Agent & HTTP headers.
        const QUrl playableUrl = registerProxyRoute(upstreamUrl, headers, validUntil, ext, isHls);

        CachedStream cached;
        cached.proxyUrl = playableUrl;
        cached.validUntil = validUntil;
        m_cache.insert(videoId, cached);
        emit urlParsed(videoId, playableUrl);
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc, videoId](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            m_inFlight.remove(videoId);
            proc->deleteLater();
            emit urlError(videoId, tr("Unable to launch yt-dlp"));
        }
    });

    QStringList args = {
        QStringLiteral("--no-playlist"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("--no-update"),
        QStringLiteral("--socket-timeout"), QStringLiteral("15"),
    };
    if (useFallbackClients) {
        args << QStringLiteral("--extractor-args")
             << QStringLiteral("youtube:player_client=android");
    }
    args << QStringLiteral("-f")
         << QStringLiteral("b[ext=mp4][height<=720]/b[protocol^=m3u8][height<=720]/b[height<=720]/b")
         << QStringLiteral("-j");
    const QString jsRuntime = detectJsRuntimeArg();
    if (!jsRuntime.isEmpty()) {
        args << QStringLiteral("--js-runtimes") << jsRuntime
             << QStringLiteral("--remote-components") << QStringLiteral("ejs:github");
    }
    args << QStringLiteral("--")
         << (QStringLiteral("https://www.youtube.com/watch?v=") + videoId);

    timeoutTimer->start(kResolveTimeoutMs);
    proc->start(m_ytDlpPath, args);
}

bool YoutubeVideoUrlParser::openWebPlayer(const QString &videoId, const QString &title)
{
    if (!isValidVideoId(videoId)) {
        return false;
    }

#ifdef SLAQ_HAS_WEBKITGTK_HELPER
    if (!m_webKitHelperPath.isEmpty()) {
        if (m_webPlayerProcess) {
            m_webPlayerProcess->terminate();
            if (!m_webPlayerProcess->waitForFinished(500)) {
                m_webPlayerProcess->kill();
            }
            m_webPlayerProcess->deleteLater();
            m_webPlayerProcess = nullptr;
        }

        auto *proc = new QProcess(this);
        m_webPlayerProcess = proc;
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this, proc](int, QProcess::ExitStatus) {
            if (m_webPlayerProcess == proc) {
                m_webPlayerProcess = nullptr;
            }
            proc->deleteLater();
        });

        QStringList args = { QStringLiteral("--youtube"), videoId };
        const QString cleanTitle = cleanSlackTitle(title);
        if (!cleanTitle.isEmpty()) {
            args << QStringLiteral("--title") << cleanTitle;
        }
        proc->start(m_webKitHelperPath, args);
        if (proc->waitForStarted(2000)) {
            return true;
        }
        qCWarning(lcYoutubeVideoUrlParser) << "Failed to start WebKitGTK YouTube player:" << proc->errorString();
        m_webPlayerProcess = nullptr;
        proc->deleteLater();
    }
#endif

#ifdef SLAQ_HAS_QTWEBENGINE
    if (!m_webEnginePlayer) {
        m_webEnginePlayer = new QWebEngineView();
        m_webEnginePlayer->setAttribute(Qt::WA_DeleteOnClose, true);
        m_webEnginePlayer->resize(854, 480);
        auto *settings = m_webEnginePlayer->settings();
        settings->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
        settings->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
        settings->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, false);
    }
    const QString cleanTitle = cleanSlackTitle(title);
    const QString windowTitle = cleanTitle.isEmpty()
                                    ? QStringLiteral("YouTube — Slaq")
                                    : (cleanTitle + QStringLiteral(" — YouTube (Slaq)"));
    m_webEnginePlayer->setWindowTitle(windowTitle);
    const QString html = QStringLiteral(
        "<!doctype html><html><head>"
        "<meta charset=\"utf-8\">"
        "<meta name=\"referrer\" content=\"strict-origin-when-cross-origin\">"
        "<style>html,body,iframe{margin:0;padding:0;width:100%;height:100%;background:#000;border:0;overflow:hidden;}</style>"
        "</head><body>"
        "<iframe src=\"https://www.youtube.com/embed/%1?autoplay=1&rel=0&modestbranding=1\""
        " allow=\"autoplay; encrypted-media; fullscreen; picture-in-picture\" allowfullscreen></iframe>"
        "</body></html>").arg(videoId);
    m_webEnginePlayer->setHtml(html, QUrl(QStringLiteral("https://app.slack.com/")));
    m_webEnginePlayer->show();
    m_webEnginePlayer->raise();
    m_webEnginePlayer->activateWindow();
    return true;
#endif

    // Graceful fallback: open in system browser
    return QDesktopServices::openUrl(
        QUrl(QStringLiteral("https://www.youtube.com/watch?v=%1").arg(videoId)));
}
