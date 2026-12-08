#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QNetworkRequest>
#include <QString>
#include <QUrl>

namespace SlackSecurity {

inline bool isTrustedSlackHost(const QString &host)
{
    const QString h = host.trimmed().toLower();
    if (h.isEmpty()) {
        return false;
    }
    return h == QLatin1String("slack.com")
           || h.endsWith(QLatin1String(".slack.com"))
           || h == QLatin1String("slack-files.com")
           || h.endsWith(QLatin1String(".slack-files.com"))
           || h == QLatin1String("slack-edge.com")
           || h.endsWith(QLatin1String(".slack-edge.com"))
           || h == QLatin1String("slack-msgs.com")
           || h.endsWith(QLatin1String(".slack-msgs.com"))
           || h == QLatin1String("slack-redir.net")
           || h.endsWith(QLatin1String(".slack-redir.net"));
}

inline bool isAllowedAuthUrl(const QUrl &url)
{
    return url.isValid()
           && url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0
           && isTrustedSlackHost(url.host());
}

inline bool isAllowedWebSocketUrl(const QUrl &url)
{
    return url.isValid()
           && url.scheme().compare(QLatin1String("wss"), Qt::CaseInsensitive) == 0
           && isTrustedSlackHost(url.host());
}

inline bool isSafeExternalUrl(const QUrl &url)
{
    if (!url.isValid() || url.isEmpty()) {
        return false;
    }
    const QString scheme = url.scheme().toLower();
    return scheme == QLatin1String("https")
           || scheme == QLatin1String("http")
           || scheme == QLatin1String("mailto");
}

inline bool isPrivateOrLocalAddress(const QString &host)
{
    const QString h = host.trimmed().toLower();
    if (h.isEmpty() || h == QLatin1String("localhost") || h.endsWith(QLatin1String(".local"))
        || h.endsWith(QLatin1String(".localhost"))) {
        return true;
    }

    QHostAddress addr;
    if (!addr.setAddress(h)) {
        return false;
    }
    if (addr.isLoopback() || addr.isLinkLocal() || addr.isNull() || addr.isMulticast()
        || addr.isBroadcast()) {
        return true;
    }
    if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
        const quint32 ip = addr.toIPv4Address();
        if ((ip & 0xFF000000u) == 0x0A000000u) // 10.0.0.0/8
            return true;
        if ((ip & 0xFFF00000u) == 0xAC100000u) // 172.16.0.0/12
            return true;
        if ((ip & 0xFFFF0000u) == 0xC0A80000u) // 192.168.0.0/16
            return true;
        if ((ip & 0xFFC00000u) == 0x64400000u) // 100.64.0.0/10
            return true;
        if ((ip & 0xFF000000u) == 0x00000000u) // 0.0.0.0/8
            return true;
    } else if (addr.protocol() == QAbstractSocket::IPv6Protocol) {
        const Q_IPV6ADDR bytes = addr.toIPv6Address();
        if ((bytes[0] & 0xFE) == 0xFC) // fc00::/7 unique local
            return true;
    }
    return false;
}

inline bool isSafeRemoteImageUrl(const QUrl &url)
{
    if (!url.isValid() || url.isEmpty()) {
        return false;
    }
    if (url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) != 0) {
        return false;
    }
    return !isPrivateOrLocalAddress(url.host());
}

inline QString sanitizeFilename(const QString &rawName, const QString &fallback = QStringLiteral("file"))
{
    QString base = rawName;
    base.replace(QLatin1Char('\\'), QLatin1Char('/'));
    base = QFileInfo(base).fileName();

    QString cleaned;
    cleaned.reserve(base.size());
    for (const QChar ch : base) {
        if (ch.unicode() < 32 || ch == QLatin1Char('"') || ch == QLatin1Char('\'')
            || ch == QLatin1Char('/') || ch == QLatin1Char('\\') || ch == QLatin1Char('\0')) {
            continue;
        }
        cleaned.append(ch);
    }
    cleaned = cleaned.trimmed();
    if (cleaned.isEmpty() || cleaned == QLatin1String(".") || cleaned == QLatin1String("..")) {
        return fallback;
    }
    return cleaned;
}

inline void applySlackAuthHeaders(QNetworkRequest &request, const QString &token, const QString &cookie)
{
    if (!isAllowedAuthUrl(request.url())) {
        return;
    }
    // Never forward Slack credentials across cross-origin redirects.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    if (!token.isEmpty()) {
        request.setRawHeader("Authorization", QByteArray("Bearer ") + token.toUtf8());
    }
    if (!cookie.isEmpty()) {
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        request.setRawHeader("Cookie", QByteArray("d=") + cookie.toUtf8());
    }
}

inline void restrictFilePermissions(const QString &filePath)
{
    if (filePath.isEmpty()) {
        return;
    }
    QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

} // namespace SlackSecurity
