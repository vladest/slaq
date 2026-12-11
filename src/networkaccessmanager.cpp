#include <QLoggingCategory>
#include "networkaccessmanager.h"
#include "slacksecurity.h"

Q_STATIC_LOGGING_CATEGORY(lcNetworkAccessManager, "slaq.NetworkAccessManager")

NetworkAccessManager::NetworkAccessManager(QObject *parent) :
    QNetworkAccessManager(parent)
{
    config = SlackConfig::instance();
}

QNetworkReply *NetworkAccessManager::createRequest(Operation op, const QNetworkRequest &request, QIODevice *outgoingData)
{
    const QUrl& url = request.url();
    if (url.scheme() == QLatin1String("team")) {
        QNetworkRequest copy(request);
        // The embedded HTTPS URL can contain a signed query and encoded path characters.
        const QByteArray encoded = url.toEncoded();
        const auto pathStart = encoded.indexOf('/', sizeof("team://") - 1);
        const QUrl targetUrl = pathStart < 0 ? QUrl() : QUrl::fromEncoded(encoded.mid(pathStart + 1));
        if (!SlackSecurity::isAllowedAuthUrl(targetUrl)) {
            qCWarning(lcNetworkAccessManager) << "Blocked team:// request to untrusted URL:" << targetUrl.scheme() << targetUrl.host();
            copy.setUrl(QUrl());
            return QNetworkAccessManager::createRequest(op, copy, outgoingData);
        }
        copy.setUrl(targetUrl);

        const QString teamKey = url.host().toUpper();
        const QString token = config->accessToken(teamKey);
        const QString cookie = config->sessionCookie(teamKey);
        if (token.isEmpty()) {
            qCWarning(lcNetworkAccessManager) << "token for team" << url.host() << "not found";
        }
        SlackSecurity::applySlackAuthHeaders(copy, token, cookie);
        return QNetworkAccessManager::createRequest(op, copy, outgoingData);
    }
    return QNetworkAccessManager::createRequest(op, request, outgoingData);
}
