#include <QLoggingCategory>
#include "slackstream.h"
#include "slacksecurity.h"
#include <QThread>
#include <QJsonDocument>
#include <QJsonObject>

Q_STATIC_LOGGING_CATEGORY(lcSlackStream, "slaq.SlackStream")

SlackStream::SlackStream(QObject *parent) :
    QObject(parent), m_isConnected(false), m_awaitingPong(false), m_lastMessageId(0)
{
    webSocket = new QWebSocket(QStringLiteral("org.slaq"), QWebSocketProtocol::VersionLatest, this);
    checkTimer = new QTimer(this);
    connectTimer = new QTimer(this);
    connectTimer->setSingleShot(true);

    connect(webSocket, &QWebSocket::connected, this, &SlackStream::handleListerStart);
    connect(webSocket, &QWebSocket::disconnected, this, &SlackStream::handleListerEnd);
    connect(webSocket, &QWebSocket::textMessageReceived, this, &SlackStream::handleMessage);
    connect(webSocket, &QWebSocket::textFrameReceived, this, &SlackStream::handleFrame);
    connect(webSocket, &QWebSocket::binaryMessageReceived, this, &SlackStream::handleBinaryMessage);
    connect(webSocket, &QWebSocket::binaryFrameReceived, this, &SlackStream::handleBinaryFrame);
    connect(checkTimer, &QTimer::timeout, this, &SlackStream::checkConnection);
    connect(connectTimer, &QTimer::timeout, this, [this] {
        if (!m_isConnected && webSocket) {
            qCWarning(lcSlackStream) << "WebSocket connect timed out, aborting";
            {
                QSignalBlocker blocker(webSocket.data());
                webSocket->abort();
            }
            handleListerEnd();
        }
    });
}

SlackStream::~SlackStream()
{
    checkTimer->stop();
    connectTimer->stop();
    disconnect(webSocket.data(), &QWebSocket::disconnected, this, &SlackStream::handleListerEnd);

    webSocket->abort();
}

void SlackStream::listen(const QUrl& url, const QString &sessionCookie)
{
    if (!SlackSecurity::isAllowedWebSocketUrl(url)) {
        qCWarning(lcSlackStream) << "Refusing to open WebSocket to untrusted URL:" << url.scheme() << url.host();
        return;
    }
    qCDebug(lcSlackStream) << "Connect socket" << url.toString(QUrl::RemoveQuery) << QThread::currentThread();
    checkTimer->stop();
    m_awaitingPong = false;
    if (webSocket->state() != QAbstractSocket::UnconnectedState) {
        QSignalBlocker blocker(webSocket.data());
        webSocket->abort();
    }
    m_isConnected = false;
    connectTimer->start(15000);
    if (sessionCookie.isEmpty()) {
        webSocket->open(url);
    } else {
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        req.setRawHeader("Cookie", QByteArray("d=") + sessionCookie.toUtf8());
        req.setRawHeader("Origin", "https://app.slack.com");
        webSocket->open(req);
    }
}

void SlackStream::checkConnection()
{
    if (!m_isConnected) {
        return;
    }
    if (m_awaitingPong) {
        qCWarning(lcSlackStream) << "WebSocket ping timed out, aborting stale connection";
        checkTimer->stop();
        m_awaitingPong = false;
        webSocket->abort();
        return;
    }
    m_awaitingPong = true;
    QJsonObject values;
    values.insert(QStringLiteral("type"), QJsonValue(QStringLiteral("ping")));
    sendMessage(values);
}

void SlackStream::handleListerStart()
{
    qCWarning(lcSlackStream) << "Socket connected";
    connectTimer->stop();
    m_isConnected = true;
    m_awaitingPong = false;
    emit connected();
    checkTimer->start(15000);
}

void SlackStream::handleListerEnd()
{
    qCDebug(lcSlackStream) << "Socket disconnected";
    connectTimer->stop();
    checkTimer->stop();
    m_isConnected = false;
    m_awaitingPong = false;
    m_lastMessageId = 0;
    emit disconnected();
}

void SlackStream::handleMessage(const QString& message)
{
    m_awaitingPong = false;

    QJsonParseError error;
    QJsonDocument document = QJsonDocument::fromJson(message.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError) {
        qCDebug(lcSlackStream) << "Failed to parse message" << message;
        return;
    }

    emit messageReceived(document.object());
}

void SlackStream::handleBinaryMessage(const QByteArray& message)
{
    Q_UNUSED(message)
    m_awaitingPong = false;
}

void SlackStream::handleFrame(const QString& message)
{
    Q_UNUSED(message)
}

void SlackStream::handleBinaryFrame(const QByteArray &message)
{
    Q_UNUSED(message)
}

void SlackStream::stopStream()
{
    webSocket->abort();
}

void SlackStream::sendBinaryMessage(const QByteArray &message)
{
    if (webSocket->isValid()) {
        webSocket->sendBinaryMessage(message);
    }
}

void SlackStream::sendMessage(QJsonObject &message)
{
    if (!message.contains(QStringLiteral("id"))) {
        message.insert(QStringLiteral("id"), QJsonValue(++m_lastMessageId));
    }
    QJsonDocument document(message);
    const QByteArray& data = document.toJson(QJsonDocument::Compact);
    //qDebug() << "sending" << data;
    webSocket->sendBinaryMessage(data);
}
