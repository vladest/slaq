#include <QLoggingCategory>
#include "slackoauthmanager.h"
#include "slacksecurity.h"
#include "embeddedlogin/slackembeddedlogin.h"

#include <QDebug>
#include <QDesktopServices>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSettings>
#include <QUrlQuery>

#ifndef QT_NO_SSL
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#endif

#include <QtNetworkAuth/QOAuthHttpServerReplyHandler>
#include <QtNetworkAuth/QOAuthUriSchemeReplyHandler>

Q_STATIC_LOGGING_CATEGORY(lcSlackOAuthManager, "slaq.SlackOAuthManager")

namespace {

constexpr auto kSlackTokenEndpoint = "https://slack.com/api/oauth.v2.access";
constexpr auto kSlackDefaultAuthHost = "slack.com";
constexpr auto kSlackAuthPath = "/oauth/v2/authorize";

// Shared parser for Slack's oauth.v2.access JSON payload.
// Slack returns user tokens nested under "authed_user.access_token" and reports errors with
// HTTP 200 + {"ok": false, "error": "..."}. Hoisting authed_user fields allows
// QOAuth2AuthorizationCodeFlow to process the response natively while keeping team/user info
// accessible in extraTokens().
void handleSlackTokenNetworkReply(QNetworkReply *reply, QAbstractOAuthReplyHandler *handler)
{
    if (!reply || !handler)
        return;

    if (reply->error() != QNetworkReply::NoError) {
        emit handler->tokenRequestErrorOccurred(QAbstractOAuth::Error::NetworkError,
                                                reply->errorString());
        return;
    }

    const QByteArray data = reply->readAll();
    if (data.isEmpty()) {
        emit handler->tokenRequestErrorOccurred(QAbstractOAuth::Error::ServerError,
                                                QStringLiteral("Empty token response from Slack"));
        return;
    }

    emit handler->replyDataReceived(data);

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        emit handler->tokenRequestErrorOccurred(
            QAbstractOAuth::Error::ServerError,
            QStringLiteral("Invalid JSON response from Slack: %1").arg(parseError.errorString()));
        return;
    }

    const QJsonObject obj = doc.object();
    QVariantMap ret = obj.toVariantMap();

    if (obj.contains(QStringLiteral("ok")) && !obj.value(QStringLiteral("ok")).toBool()) {
        QString err = obj.value(QStringLiteral("error")).toString();
        if (err.isEmpty())
            err = QStringLiteral("slack_oauth_error");
        ret.insert(QStringLiteral("error"), err);
        if (!ret.contains(QStringLiteral("error_description"))) {
            const QString warning = obj.value(QStringLiteral("warning")).toString();
            ret.insert(QStringLiteral("error_description"),
                       warning.isEmpty()
                           ? QStringLiteral("Slack OAuth token exchange failed: %1").arg(err)
                           : warning);
        }
        emit handler->tokensReceived(ret);
        return;
    }

    // Prefer the authed_user token (xoxp-) for Slack desktop client operations.
    const QJsonObject authedUser = obj.value(QStringLiteral("authed_user")).toObject();
    if (!authedUser.isEmpty()) {
        const QString userAccessToken = authedUser.value(QStringLiteral("access_token")).toString();
        if (!userAccessToken.isEmpty()) {
            ret.insert(QStringLiteral("access_token"), userAccessToken);

            const QString userTokenType = authedUser.value(QStringLiteral("token_type")).toString();
            if (!userTokenType.isEmpty())
                ret.insert(QStringLiteral("token_type"), userTokenType);

            const QString userScope = authedUser.value(QStringLiteral("scope")).toString();
            if (!userScope.isEmpty())
                ret.insert(QStringLiteral("scope"), userScope);

            const QString userRefreshToken = authedUser.value(QStringLiteral("refresh_token")).toString();
            if (!userRefreshToken.isEmpty())
                ret.insert(QStringLiteral("refresh_token"), userRefreshToken);

            if (authedUser.contains(QStringLiteral("expires_in")))
                ret.insert(QStringLiteral("expires_in"), authedUser.value(QStringLiteral("expires_in")).toVariant());
        }
    }

    emit handler->tokensReceived(ret);
}

QString normalizedCallbackPath(QString path)
{
    path = path.trimmed();
    if (path.isEmpty())
        return QStringLiteral("/oauth/callback");
    if (!path.startsWith(QLatin1Char('/')))
        path.prepend(QLatin1Char('/'));
    return path;
}

} // namespace

class SlackOAuthHttpServerReplyHandler : public QOAuthHttpServerReplyHandler
{
public:
    using QOAuthHttpServerReplyHandler::QOAuthHttpServerReplyHandler;

protected:
    void networkReplyFinished(QNetworkReply *reply) override
    {
        handleSlackTokenNetworkReply(reply, this);
    }
};

class SlackOAuthUriSchemeReplyHandler : public QOAuthUriSchemeReplyHandler
{
public:
    using QOAuthUriSchemeReplyHandler::QOAuthUriSchemeReplyHandler;

protected:
    void networkReplyFinished(QNetworkReply *reply) override
    {
        handleSlackTokenNetworkReply(reply, this);
    }
};

SlackOAuthManager::SlackOAuthManager(QNetworkAccessManager *nam, QObject *parent)
    : QObject(parent)
    , m_nam(nam)
    , m_userScopes(defaultUserScopes())
{
    if (!m_nam) {
        m_nam = new QNetworkAccessManager(this);
        m_ownsNam = true;
    }
    loadSettings();

    m_embeddedLogin = new SlackEmbeddedLogin(this);
    connect(m_embeddedLogin, &SlackEmbeddedLogin::credentialsCaptured,
            this, [this](const QString &token, const QString &cookie, const QString &domain) {
        setStatusMessage(tr("Session captured! Verifying with Slack..."));
        signInWithSessionToken(token, cookie, domain.isEmpty() ? m_lastWorkspaceDomain : domain);
    });
    connect(m_embeddedLogin, &SlackEmbeddedLogin::browserOAuthRequested, this, [this] {
        setAuthenticating(false);
        setStatusMessage(tr("Browser OAuth requires a Slack app client ID."));
        emit browserOAuthRequested();
    });
    connect(m_embeddedLogin, &SlackEmbeddedLogin::cancelled,
            this, [this]() {
        setAuthenticating(false);
        setStatusMessage(tr("Sign-in cancelled."));
    });
    connect(m_embeddedLogin, &SlackEmbeddedLogin::failed,
            this, [this](const QString &errorMessage) {
        setAuthenticating(false);
        setStatusMessage(errorMessage);
        emit authenticationFailed(tr("Embedded sign-in failed"), errorMessage);
    });
}

SlackOAuthManager::~SlackOAuthManager()
{
    cleanupFlow();
}

QString SlackOAuthManager::defaultUserScopes()
{
    return QStringLiteral(
        "channels:read,channels:history,channels:write,"
        "groups:read,groups:history,groups:write,"
        "im:read,im:history,im:write,"
        "mpim:read,mpim:history,mpim:write,"
        "chat:write,users:read,users:read.email,usergroups:read,stars:read,stars:write,"
        "users.profile:read,users.profile:write,users:write,"
        "team:read,emoji:read,reactions:read,reactions:write,"
        "files:read,files:write,search:read,dnd:read,dnd:write");
}

QString SlackOAuthManager::normalizeWorkspaceSubdomain(const QString &workspaceInput)
{
    QString host = workspaceInput.trimmed();
    if (host.isEmpty())
        return QString();

    if (host.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
        || host.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
        host = QUrl(host).host();
    } else {
        const qsizetype slashPos = host.indexOf(QLatin1Char('/'));
        if (slashPos >= 0)
            host = host.left(slashPos);
    }

    host = host.trimmed().toLower();
    if (host.endsWith(QStringLiteral(".slack.com")))
        host.chop(QStringLiteral(".slack.com").size());
    return host;
}

QString SlackOAuthManager::normalizeSessionCookie(const QString &rawCookie)
{
    QString c = rawCookie.trimmed();
    if (c.isEmpty())
        return QString();

    if ((c.startsWith(QLatin1Char('"')) && c.endsWith(QLatin1Char('"')))
        || (c.startsWith(QLatin1Char('\'')) && c.endsWith(QLatin1Char('\'')))) {
        c = c.mid(1, c.size() - 2).trimmed();
    }

    if (c.startsWith(QStringLiteral("d="), Qt::CaseInsensitive)) {
        c = c.mid(2).trimmed();
    }

    const qsizetype semiPos = c.indexOf(QLatin1Char(';'));
    if (semiPos >= 0) {
        c = c.left(semiPos).trimmed();
    }

    return c;
}

QUrl SlackOAuthManager::buildWorkspaceUrl(const QString &workspaceInput)
{
    QString teamId;
    QUrl url = buildAuthorizationUrl(workspaceInput, &teamId);
    if (!teamId.isEmpty()) {
        return QUrl(QStringLiteral("https://app.slack.com/client/%1").arg(teamId));
    }
    if (url.host() == QLatin1String(kSlackDefaultAuthHost)) {
        return QUrl(QStringLiteral("https://slack.com/signin"));
    }
    url.setPath(QString());
    return url;
}

QUrl SlackOAuthManager::buildAuthorizationUrl(const QString &workspaceInput, QString *teamIdOut)
{
    if (teamIdOut)
        teamIdOut->clear();

    QString trimmed = workspaceInput.trimmed();
    if (trimmed.isEmpty()) {
        QUrl url;
        url.setScheme(QStringLiteral("https"));
        url.setHost(QLatin1String(kSlackDefaultAuthHost));
        url.setPath(QLatin1String(kSlackAuthPath));
        return url;
    }

    // If the user supplied a Slack Workspace or Enterprise Grid ID (e.g. T01234567 / E01234567),
    // target slack.com and pass it via the `team` query parameter.
    static const QRegularExpression teamIdRe(QStringLiteral("^[TE][A-Z0-9]{6,}$"),
                                             QRegularExpression::CaseInsensitiveOption);
    if (teamIdRe.match(trimmed).hasMatch()) {
        if (teamIdOut)
            *teamIdOut = trimmed.toUpper();
        QUrl url;
        url.setScheme(QStringLiteral("https"));
        url.setHost(QLatin1String(kSlackDefaultAuthHost));
        url.setPath(QLatin1String(kSlackAuthPath));
        return url;
    }

    // Otherwise treat input as a workspace subdomain (e.g. "acme"), full workspace domain
    // ("acme.slack.com"), Enterprise Grid domain ("acme.enterprise.slack.com"), or full URL.
    if (trimmed.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
        || trimmed.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
        QUrl parsed(trimmed);
        trimmed = parsed.host();
    } else {
        const qsizetype slashPos = trimmed.indexOf(QLatin1Char('/'));
        if (slashPos >= 0)
            trimmed = trimmed.left(slashPos);
    }

    trimmed = trimmed.trimmed().toLower();
    if (trimmed.isEmpty()) {
        QUrl url;
        url.setScheme(QStringLiteral("https"));
        url.setHost(QLatin1String(kSlackDefaultAuthHost));
        url.setPath(QLatin1String(kSlackAuthPath));
        return url;
    }

    if (!trimmed.contains(QLatin1Char('.'))) {
        trimmed.append(QStringLiteral(".slack.com"));
    }

    static const QRegularExpression validSlackHostRe(
        QStringLiteral("^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\\.)*slack\\.com$"));
    if (!validSlackHostRe.match(trimmed).hasMatch()) {
        qCWarning(lcSlackOAuthManager) << "Rejected non-Slack workspace host:" << trimmed;
        trimmed = QLatin1String(kSlackDefaultAuthHost);
    }

    QUrl url;
    url.setScheme(QStringLiteral("https"));
    url.setHost(trimmed);
    url.setPath(QLatin1String(kSlackAuthPath));
    return url;
}

QString SlackOAuthManager::computedRedirectUri() const
{
    if (m_redirectMode == CustomUriScheme) {
        return m_customSchemeUri.trimmed();
    }

    QUrl url;
    const bool useHttps = !m_loopbackCertPath.trimmed().isEmpty()
                       && !m_loopbackKeyPath.trimmed().isEmpty();
    url.setScheme(useHttps ? QStringLiteral("https") : QStringLiteral("http"));
    url.setHost(m_loopbackHost.trimmed().isEmpty() ? QStringLiteral("localhost") : m_loopbackHost.trimmed());
    if (m_loopbackPort > 0)
        url.setPort(m_loopbackPort);
    url.setPath(normalizedCallbackPath(m_loopbackPath));
    return url.toString();
}

void SlackOAuthManager::setClientId(const QString &clientId)
{
    const QString trimmed = clientId.trimmed();
    if (m_clientId == trimmed)
        return;
    m_clientId = trimmed;
    emit clientIdChanged();
}

void SlackOAuthManager::setClientSecret(const QString &clientSecret)
{
    const QString trimmed = clientSecret.trimmed();
    if (m_clientSecret == trimmed)
        return;
    m_clientSecret = trimmed;
    emit clientSecretChanged();
}

void SlackOAuthManager::setRedirectMode(RedirectMode mode)
{
    if (m_redirectMode == mode)
        return;
    m_redirectMode = mode;
    emit redirectConfigChanged();
}

void SlackOAuthManager::setLoopbackHost(const QString &host)
{
    const QString trimmed = host.trimmed();
    if (m_loopbackHost == trimmed)
        return;
    m_loopbackHost = trimmed;
    emit redirectConfigChanged();
}

void SlackOAuthManager::setLoopbackPort(int port)
{
    if (port < 0 || port > 65535 || m_loopbackPort == port)
        return;
    m_loopbackPort = port;
    emit redirectConfigChanged();
}

void SlackOAuthManager::setLoopbackPath(const QString &path)
{
    const QString normalized = normalizedCallbackPath(path);
    if (m_loopbackPath == normalized)
        return;
    m_loopbackPath = normalized;
    emit redirectConfigChanged();
}

void SlackOAuthManager::setLoopbackCertPath(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (m_loopbackCertPath == trimmed)
        return;
    m_loopbackCertPath = trimmed;
    emit redirectConfigChanged();
}

void SlackOAuthManager::setLoopbackKeyPath(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (m_loopbackKeyPath == trimmed)
        return;
    m_loopbackKeyPath = trimmed;
    emit redirectConfigChanged();
}

void SlackOAuthManager::setCustomSchemeUri(const QString &uri)
{
    const QString trimmed = uri.trimmed();
    if (m_customSchemeUri == trimmed)
        return;
    m_customSchemeUri = trimmed;
    emit redirectConfigChanged();
}

void SlackOAuthManager::setUsePkce(bool enable)
{
    if (m_usePkce == enable)
        return;
    m_usePkce = enable;
    emit usePkceChanged();
}

void SlackOAuthManager::setUserScopes(const QString &scopes)
{
    const QString trimmed = scopes.trimmed();
    if (m_userScopes == trimmed)
        return;
    m_userScopes = trimmed;
    emit userScopesChanged();
}

void SlackOAuthManager::setLastWorkspaceDomain(const QString &domain)
{
    const QString trimmed = domain.trimmed();
    if (m_lastWorkspaceDomain == trimmed)
        return;
    m_lastWorkspaceDomain = trimmed;
    emit lastWorkspaceDomainChanged();
}

void SlackOAuthManager::loadSettings()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("OAuth"));
    m_clientId = settings.value(QStringLiteral("clientId")).toString().trimmed();
    m_clientSecret = settings.value(QStringLiteral("clientSecret")).toString().trimmed();

    const QString modeStr = settings.value(QStringLiteral("redirectMode"), QStringLiteral("loopback")).toString();
    m_redirectMode = (modeStr == QStringLiteral("uri_scheme")) ? CustomUriScheme : LoopbackServer;

    m_loopbackHost = settings.value(QStringLiteral("loopbackHost"), QStringLiteral("localhost")).toString();
    m_loopbackPort = settings.value(QStringLiteral("loopbackPort"), 8484).toInt();
    m_loopbackPath = normalizedCallbackPath(settings.value(QStringLiteral("loopbackPath"), QStringLiteral("/oauth/callback")).toString());
    m_loopbackCertPath = settings.value(QStringLiteral("loopbackCertPath")).toString();
    m_loopbackKeyPath = settings.value(QStringLiteral("loopbackKeyPath")).toString();
    m_customSchemeUri = settings.value(QStringLiteral("customSchemeUri"), QStringLiteral("slaq://oauth/callback")).toString();
    m_usePkce = settings.value(QStringLiteral("usePkce"), true).toBool();
    m_userScopes = settings.value(QStringLiteral("userScopes"), defaultUserScopes()).toString();
    m_lastWorkspaceDomain = settings.value(QStringLiteral("lastWorkspaceDomain")).toString();
    settings.endGroup();

    // Environment variable overrides for CI / packaged deployments
    const QString envClientId = qEnvironmentVariable("SLAQ_CLIENT_ID").trimmed();
    const QString envClientSecret = qEnvironmentVariable("SLAQ_CLIENT_SECRET").trimmed();
    const QString envRedirectMode = qEnvironmentVariable("SLAQ_REDIRECT_MODE").trimmed().toLower();
    const QString envRedirectUri = qEnvironmentVariable("SLAQ_REDIRECT_URI").trimmed();

    if (!envClientId.isEmpty()) {
        m_clientId = envClientId;
        m_envCredentialsActive = true;
    }
    if (!envClientSecret.isEmpty()) {
        m_clientSecret = envClientSecret;
        m_envCredentialsActive = true;
    }
    if (envRedirectMode == QStringLiteral("uri_scheme")) {
        m_redirectMode = CustomUriScheme;
    } else if (envRedirectMode == QStringLiteral("loopback")) {
        m_redirectMode = LoopbackServer;
    }
    if (!envRedirectUri.isEmpty()) {
        const QUrl envUrl(envRedirectUri);
        if (envUrl.isValid() && !envUrl.scheme().isEmpty()) {
            if (envUrl.scheme() == QStringLiteral("http") || envUrl.scheme() == QStringLiteral("https")) {
                m_redirectMode = LoopbackServer;
                if (!envUrl.host().isEmpty())
                    m_loopbackHost = envUrl.host();
                if (envUrl.port() > 0)
                    m_loopbackPort = envUrl.port();
                if (!envUrl.path().isEmpty())
                    m_loopbackPath = normalizedCallbackPath(envUrl.path());
            } else {
                m_redirectMode = CustomUriScheme;
                m_customSchemeUri = envRedirectUri;
            }
        }
    }
}

void SlackOAuthManager::saveSettings()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("OAuth"));
    settings.setValue(QStringLiteral("clientId"), m_clientId);
    settings.setValue(QStringLiteral("clientSecret"), m_clientSecret);
    settings.setValue(QStringLiteral("redirectMode"),
                      m_redirectMode == CustomUriScheme ? QStringLiteral("uri_scheme") : QStringLiteral("loopback"));
    settings.setValue(QStringLiteral("loopbackHost"), m_loopbackHost);
    settings.setValue(QStringLiteral("loopbackPort"), m_loopbackPort);
    settings.setValue(QStringLiteral("loopbackPath"), m_loopbackPath);
    settings.setValue(QStringLiteral("loopbackCertPath"), m_loopbackCertPath);
    settings.setValue(QStringLiteral("loopbackKeyPath"), m_loopbackKeyPath);
    settings.setValue(QStringLiteral("customSchemeUri"), m_customSchemeUri);
    settings.setValue(QStringLiteral("usePkce"), m_usePkce);
    settings.setValue(QStringLiteral("userScopes"), m_userScopes);
    settings.setValue(QStringLiteral("lastWorkspaceDomain"), m_lastWorkspaceDomain);
    settings.endGroup();
    settings.sync();
    SlackSecurity::restrictFilePermissions(settings.fileName());
}

void SlackOAuthManager::resetDefaultScopes()
{
    setUserScopes(defaultUserScopes());
}

void SlackOAuthManager::lookupWorkspaceDomain(const QString &workspaceDomain)
{
    if (m_domainLookupReply) {
        m_domainLookupReply->abort();
        m_domainLookupReply->deleteLater();
        m_domainLookupReply = nullptr;
    }

    const QString subdomain = normalizeWorkspaceSubdomain(workspaceDomain);
    m_resolvedDomainInput = workspaceDomain.trimmed().toLower();
    m_resolvedTeamId.clear();
    m_resolvedTeamName.clear();
    m_resolvedWorkspaceUrl = buildWorkspaceUrl(workspaceDomain).toString();
    m_resolvedSsoInfo.clear();
    emit workspaceResolvedChanged();

    if (subdomain.isEmpty() || subdomain == QLatin1String(kSlackDefaultAuthHost)) {
        setStatusMessage(tr("Enter a workspace domain (e.g. myteam or myteam.slack.com) to look up workspace details."));
        return;
    }

    QUrl url(QStringLiteral("https://slack.com/api/auth.findTeam"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("domain"), subdomain);
    url.setQuery(query);

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    m_resolvingDomain = true;
    emit resolvingDomainChanged();
    setStatusMessage(tr("Looking up workspace %1.slack.com...").arg(subdomain));

    m_domainLookupReply = m_nam->get(req);
    connect(m_domainLookupReply, &QNetworkReply::finished, this, [this, subdomain]() {
        QNetworkReply *reply = m_domainLookupReply;
        m_domainLookupReply = nullptr;
        m_resolvingDomain = false;
        emit resolvingDomainChanged();

        if (!reply)
            return;

        const QByteArray payload = reply->readAll();
        const QNetworkReply::NetworkError netErr = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (netErr != QNetworkReply::NoError) {
            setStatusMessage(tr("Could not query workspace info (%1). You can still open %2.slack.com directly.")
                                 .arg(errStr, subdomain));
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(payload);
        if (!doc.isObject()) {
            setStatusMessage(tr("Workspace lookup returned an unexpected response. You can still open %1.slack.com directly.")
                                 .arg(subdomain));
            return;
        }

        const QJsonObject obj = doc.object();
        if (!obj.value(QStringLiteral("ok")).toBool()) {
            const QString slackErr = obj.value(QStringLiteral("error")).toString();
            setStatusMessage(tr("Workspace lookup returned '%1'. You can still open %2.slack.com directly.")
                                 .arg(slackErr, subdomain));
            return;
        }

        m_resolvedTeamId = obj.value(QStringLiteral("team_id")).toString();
        m_resolvedTeamName = obj.value(QStringLiteral("name")).toString();
        const QString resolvedDomain = obj.value(QStringLiteral("domain")).toString();
        if (!resolvedDomain.isEmpty()) {
            m_resolvedWorkspaceUrl = QStringLiteral("https://%1.slack.com").arg(resolvedDomain);
        }

        const QJsonValue ssoVal = obj.value(QStringLiteral("sso"));
        if (ssoVal.isBool() && ssoVal.toBool()) {
            const QString ssoType = obj.value(QStringLiteral("sso_type")).toString();
            m_resolvedSsoInfo = ssoType.isEmpty() ? tr("SSO enabled") : tr("SSO (%1)").arg(ssoType);
        } else if (ssoVal.isObject()) {
            const QJsonObject ssoObj = ssoVal.toObject();
            if (ssoObj.value(QStringLiteral("enabled")).toBool()) {
                const QString provider = ssoObj.value(QStringLiteral("name")).toString();
                const QString type = ssoObj.value(QStringLiteral("type")).toString();
                m_resolvedSsoInfo = !provider.isEmpty() ? tr("SSO: %1").arg(provider)
                                                        : (!type.isEmpty() ? tr("SSO (%1)").arg(type) : tr("SSO enabled"));
            }
        }

        emit workspaceResolvedChanged();
        setStatusMessage(tr("Found workspace: %1 (%2)%3")
                             .arg(m_resolvedTeamName.isEmpty() ? subdomain : m_resolvedTeamName,
                                  m_resolvedTeamId.isEmpty() ? subdomain : m_resolvedTeamId,
                                  m_resolvedSsoInfo.isEmpty() ? QString() : QStringLiteral(" — ") + m_resolvedSsoInfo));
    });
}

void SlackOAuthManager::openWorkspaceInBrowser(const QString &workspaceDomain)
{
    setLastWorkspaceDomain(workspaceDomain);
    saveSettings();

    const QUrl url = (!m_resolvedWorkspaceUrl.isEmpty()
                      && m_resolvedDomainInput == workspaceDomain.trimmed().toLower())
                         ? QUrl(m_resolvedWorkspaceUrl)
                         : buildWorkspaceUrl(workspaceDomain);

    qCDebug(lcSlackOAuthManager) << "Opening Slack workspace domain login in browser:" << url;
    if (QDesktopServices::openUrl(url)) {
        setStatusMessage(tr("Opened %1 in your browser. Complete domain/SSO sign-in, then paste your session token and d cookie below.")
                             .arg(url.toString()));
    } else {
        setStatusMessage(tr("Could not launch browser automatically. Open %1 manually.").arg(url.toString()));
    }
}

void SlackOAuthManager::signInWithSessionToken(const QString &token,
                                               const QString &sessionCookie,
                                               const QString &workspaceDomain)
{
    cleanupFlow();

    const QString cleanToken = token.trimmed();
    const QString cleanCookie = normalizeSessionCookie(sessionCookie);

    if (cleanToken.isEmpty()) {
        const QString msg = tr("A Slack session or user token (xoxc-... or xoxp-...) is required.");
        setStatusMessage(msg);
        emit authenticationFailed(tr("Slack login error"), msg);
        return;
    }

    if (cleanToken.startsWith(QStringLiteral("xoxc-")) && cleanCookie.isEmpty()) {
        const QString msg = tr("Workspace session tokens (xoxc-...) also require the Slack 'd' cookie (xoxd-...).");
        setStatusMessage(msg);
        emit authenticationFailed(tr("Slack login error"), msg,
                                  tr("Copy the 'd' cookie value from your browser's DevTools (Application → Cookies → https://app.slack.com)."));
        return;
    }

    if (!workspaceDomain.trimmed().isEmpty()) {
        setLastWorkspaceDomain(workspaceDomain);
        saveSettings();
    }

    QNetworkRequest req(QUrl(QStringLiteral("https://slack.com/api/auth.test")));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    req.setRawHeader("Authorization", QByteArray("Bearer ") + cleanToken.toUtf8());
    if (!cleanCookie.isEmpty()) {
        req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        req.setRawHeader("Cookie", QByteArray("d=") + cleanCookie.toUtf8());
    }

    setAuthenticating(true);
    setStatusMessage(tr("Verifying Slack workspace session via auth.test..."));

    m_authTestReply = m_nam->post(req, QByteArray());
    connect(m_authTestReply, &QNetworkReply::finished, this, [this, cleanToken, cleanCookie]() {
        QNetworkReply *reply = m_authTestReply;
        m_authTestReply = nullptr;
        setAuthenticating(false);

        if (!reply)
            return;

        const QByteArray data = reply->readAll();
        const QNetworkReply::NetworkError netErr = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (netErr != QNetworkReply::NoError) {
            const QString msg = tr("Network error while verifying Slack session: %1").arg(errStr);
            setStatusMessage(msg);
            emit authenticationFailed(tr("Slack sign-in failed"), msg);
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (!doc.isObject()) {
            const QString msg = tr("Invalid response from Slack auth.test.");
            setStatusMessage(msg);
            emit authenticationFailed(tr("Slack sign-in failed"), msg);
            return;
        }

        const QJsonObject obj = doc.object();
        if (!obj.value(QStringLiteral("ok")).toBool()) {
            const QString slackErr = obj.value(QStringLiteral("error")).toString(QStringLiteral("invalid_auth"));
            const QString msg = tr("Slack rejected the credentials (%1).").arg(slackErr);
            const QString details = cleanToken.startsWith(QStringLiteral("xoxc-"))
                                        ? tr("Verify that both the xoxc- token and the matching 'd' cookie (xoxd-...) are from the same active browser session.")
                                        : tr("Verify that your Slack token is valid and not revoked.");
            setStatusMessage(msg);
            emit authenticationFailed(tr("Slack sign-in failed"), msg, details);
            return;
        }

        const QString teamId = obj.value(QStringLiteral("team_id")).toString();
        const QString teamName = obj.value(QStringLiteral("team")).toString();
        const QString userId = obj.value(QStringLiteral("user_id")).toString();
        const QString userName = obj.value(QStringLiteral("user")).toString();

        if (teamId.isEmpty()) {
            const QString msg = tr("Slack auth.test succeeded but did not return a workspace team_id.");
            setStatusMessage(msg);
            emit authenticationFailed(tr("Slack sign-in failed"), msg);
            return;
        }

        qCDebug(lcSlackOAuthManager) << "Slack session verified via auth.test! team:" << teamId << teamName << "user:" << userId << userName;
        setStatusMessage(tr("Signed in to %1 as %2.").arg(teamName.isEmpty() ? teamId : teamName, userName));
        emit authenticated(userId, teamId, teamName, cleanToken, cleanCookie, QString(), QDateTime());
    });
}

bool SlackOAuthManager::embeddedLoginAvailable() const
{
    return m_embeddedLogin != nullptr && m_embeddedLogin->isAvailable();
}

QString SlackOAuthManager::embeddedLoginBackend() const
{
    return m_embeddedLogin ? m_embeddedLogin->backendName() : QString();
}

void SlackOAuthManager::startEmbeddedLogin(const QString &workspaceDomain)
{
    cleanupFlow();

    if (!embeddedLoginAvailable()) {
        const QString msg = tr("Embedded browser login is not available in this build.");
        setStatusMessage(msg);
        emit authenticationFailed(tr("Embedded sign-in unavailable"), msg);
        return;
    }

    const QString trimmed = workspaceDomain.trimmed();
    if (!trimmed.isEmpty()) {
        setLastWorkspaceDomain(trimmed);
        saveSettings();
    }

    const QUrl targetUrl = trimmed.isEmpty()
                               ? QUrl(QStringLiteral("https://slack.com/signin"))
                               : buildWorkspaceUrl(trimmed);

    setAuthenticating(true);
    setStatusMessage(tr("Waiting for sign-in in embedded browser (%1)...").arg(embeddedLoginBackend()));
    m_embeddedLogin->start(targetUrl, trimmed);
}

bool SlackOAuthManager::signInWithCurl(const QString &curlCommand, const QString &workspaceDomain)
{
    static const QRegularExpression tokenRe(QStringLiteral("\\b(xox[cpb]-[A-Za-z0-9-]+)\\b"));
    static const QRegularExpression cookieRe(QStringLiteral("(?:^|[;\\s'\"])d=(xoxd-[A-Za-z0-9%_\\-=+./]+)"));

    const QRegularExpressionMatch tokenMatch = tokenRe.match(curlCommand);
    const QRegularExpressionMatch cookieMatch = cookieRe.match(curlCommand);

    const QString token = tokenMatch.hasMatch() ? tokenMatch.captured(1) : QString();
    const QString cookie = cookieMatch.hasMatch() ? cookieMatch.captured(1) : QString();

    if (token.isEmpty()) {
        setStatusMessage(tr("Could not find a Slack token (xoxc-/xoxp-) in the pasted cURL command."));
        return false;
    }

    signInWithSessionToken(token, cookie, workspaceDomain);
    return true;
}

void SlackOAuthManager::startSignIn(const QString &workspaceDomain)
{
    cleanupFlow();

    if (m_clientId.trimmed().isEmpty()) {
        const QString msg = tr("Slack App Client ID is required before signing in.");
        setStatusMessage(msg);
        emit authenticationFailed(tr("Slack OAuth configuration error"), msg,
                                  tr("Enter your Slack App Client ID (or set SLAQ_CLIENT_ID) in OAuth settings."));
        return;
    }

    setLastWorkspaceDomain(workspaceDomain);
    saveSettings();

    QString targetTeamId;
    const QUrl authUrl = buildAuthorizationUrl(workspaceDomain, &targetTeamId);
    if (targetTeamId.isEmpty()
        && !m_resolvedTeamId.isEmpty()
        && m_resolvedDomainInput == workspaceDomain.trimmed().toLower()) {
        targetTeamId = m_resolvedTeamId;
    }
    if (!authUrl.isValid() || authUrl.host().isEmpty()) {
        const QString msg = tr("Invalid Slack workspace domain: %1").arg(workspaceDomain);
        setStatusMessage(msg);
        emit authenticationFailed(tr("Slack login error"), msg);
        return;
    }

    m_oauth = new QOAuth2AuthorizationCodeFlow(m_nam, this);
    m_oauth->setAuthorizationUrl(authUrl);
    m_oauth->setTokenUrl(QUrl(QLatin1String(kSlackTokenEndpoint)));
    m_oauth->setClientIdentifier(m_clientId);
    if (!m_clientSecret.isEmpty())
        m_oauth->setClientIdentifierSharedKey(m_clientSecret);

    // Slack requires PKCE S256 for custom URI schemes; allow toggling for loopback apps.
    const bool effectivePkce = (m_redirectMode == CustomUriScheme) ? true : m_usePkce;
    m_oauth->setPkceMethod(effectivePkce
                               ? QOAuth2AuthorizationCodeFlow::PkceMethod::S256
                               : QOAuth2AuthorizationCodeFlow::PkceMethod::None);

    // Set up the selected QNetworkAuth reply handler
    if (m_redirectMode == CustomUriScheme) {
        const QUrl redirectUrl(m_customSchemeUri.trimmed());
        if (!redirectUrl.isValid() || redirectUrl.scheme().isEmpty()) {
            const QString msg = tr("Invalid custom redirect URI: %1").arg(m_customSchemeUri);
            cleanupFlow();
            setStatusMessage(msg);
            emit authenticationFailed(tr("Slack OAuth configuration error"), msg);
            return;
        }
        m_uriReplyHandler = new SlackOAuthUriSchemeReplyHandler(redirectUrl, m_oauth);
        if (!m_uriReplyHandler->listen()) {
            qCWarning(lcSlackOAuthManager) << "QOAuthUriSchemeReplyHandler::listen() returned false for" << redirectUrl
                       << "(manual redirect URL paste or OS desktop handler forwarding remains available)";
        }
        m_oauth->setReplyHandler(m_uriReplyHandler);
    } else {
        m_httpReplyHandler = new SlackOAuthHttpServerReplyHandler(m_oauth);
        // QOAuthHttpServerReplyHandler's default constructor starts listening on an ephemeral port;
        // close it so we can bind explicitly to the configured loopback address, port, and TLS mode.
        m_httpReplyHandler->close();
        m_httpReplyHandler->setCallbackHost(m_loopbackHost.trimmed().isEmpty()
                                                ? QStringLiteral("localhost")
                                                : m_loopbackHost.trimmed());
        m_httpReplyHandler->setCallbackPath(normalizedCallbackPath(m_loopbackPath));
        m_httpReplyHandler->setCallbackText(QStringLiteral(
            "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Slaq Sign-In</title>"
            "<style>body{font-family:sans-serif;text-align:center;padding:3rem;background:#1e1e1e;color:#f0f0f0;}"
            "h2{color:#4caf50;}</style></head><body>"
            "<h2>Signed in to Slaq</h2>"
            "<p>Authorization received. You can close this browser tab and return to Slaq.</p>"
            "</body></html>"));

        QHostAddress bindAddress = QHostAddress::LocalHost;
        QHostAddress parsedHost;
        if (parsedHost.setAddress(m_loopbackHost.trimmed()) && parsedHost.isLoopback()) {
            bindAddress = parsedHost;
        } else if (!m_loopbackHost.trimmed().isEmpty()
                   && m_loopbackHost.trimmed().compare(QStringLiteral("localhost"), Qt::CaseInsensitive) != 0) {
            qCWarning(lcSlackOAuthManager) << "Refusing non-loopback OAuth bind host:" << m_loopbackHost << "- using 127.0.0.1";
        }

        bool started = false;
#ifndef QT_NO_SSL
        if (!m_loopbackCertPath.trimmed().isEmpty() && !m_loopbackKeyPath.trimmed().isEmpty()) {
            QFile certFile(m_loopbackCertPath.trimmed());
            QFile keyFile(m_loopbackKeyPath.trimmed());
            if (!certFile.open(QIODevice::ReadOnly) || !keyFile.open(QIODevice::ReadOnly)) {
                const QString msg = tr("Failed to open TLS certificate or private key for HTTPS loopback server.");
                cleanupFlow();
                setStatusMessage(msg);
                emit authenticationFailed(tr("Slack OAuth TLS error"), msg);
                return;
            }
            const QSslCertificate cert(&certFile, QSsl::Pem);
            QSslKey key(&keyFile, QSsl::Rsa, QSsl::Pem);
            if (key.isNull()) {
                keyFile.seek(0);
                key = QSslKey(&keyFile, QSsl::Ec, QSsl::Pem);
            }
            if (cert.isNull() || key.isNull()) {
                const QString msg = tr("Invalid TLS certificate or private key for HTTPS loopback server.");
                cleanupFlow();
                setStatusMessage(msg);
                emit authenticationFailed(tr("Slack OAuth TLS error"), msg);
                return;
            }
            QSslConfiguration sslConfig = QSslConfiguration::defaultConfiguration();
            sslConfig.setLocalCertificate(cert);
            sslConfig.setPrivateKey(key);
            started = m_httpReplyHandler->listen(sslConfig, bindAddress, static_cast<quint16>(m_loopbackPort));
        } else
#endif
        {
            started = m_httpReplyHandler->listen(bindAddress, static_cast<quint16>(m_loopbackPort));
        }

        if (!started) {
            const QString msg = tr("Could not start local OAuth callback server on %1:%2.")
                                    .arg(bindAddress.toString())
                                    .arg(m_loopbackPort);
            cleanupFlow();
            setStatusMessage(msg);
            emit authenticationFailed(tr("Slack OAuth listener error"), msg,
                                      tr("Ensure port %1 is free or pick another port in OAuth settings.").arg(m_loopbackPort));
            return;
        }

        m_oauth->setReplyHandler(m_httpReplyHandler);
    }

    // Configure Slack OAuth v2 parameters:
    // - Use `user_scope` (comma-separated) for user access tokens (xoxp-)
    // - Pass optional `team` ID when targeting a workspace by ID
    const QString scopesToRequest = m_userScopes.trimmed().isEmpty()
                                        ? defaultUserScopes()
                                        : m_userScopes.trimmed();

    m_oauth->setModifyParametersFunction(
        [scopesToRequest, targetTeamId](QAbstractOAuth::Stage stage, QMultiMap<QString, QVariant> *parameters) {
            if (stage == QAbstractOAuth::Stage::RequestingAuthorization) {
                parameters->remove(QStringLiteral("scope"));
                parameters->replace(QStringLiteral("user_scope"), scopesToRequest);
                if (!targetTeamId.isEmpty()) {
                    parameters->replace(QStringLiteral("team"), targetTeamId);
                }
            }
        });

    connect(m_oauth, &QOAuth2AuthorizationCodeFlow::authorizeWithBrowser,
            this, [this](const QUrl &url) {
        m_authorizationUrl = url;
        emit authorizationUrlChanged();
        qCDebug(lcSlackOAuthManager) << "Opening Slack OAuth2 URL in browser:" << url.toString(QUrl::RemoveQuery)
                 << "redirect_uri=" << computedRedirectUri();
        setStatusMessage(tr("Waiting for sign-in in your browser (%1)...").arg(url.host()));
        if (!QDesktopServices::openUrl(url)) {
            setStatusMessage(tr("Could not launch browser automatically. Copy and open the authorization URL manually."));
        }
    });

    connect(m_oauth, &QOAuth2AuthorizationCodeFlow::statusChanged,
            this, [this](QAbstractOAuth::Status status) {
        if (status == QAbstractOAuth::Status::TemporaryCredentialsReceived) {
            setStatusMessage(tr("Authorization code received. Exchanging for Slack access token..."));
        }
    });

    connect(m_oauth, &QOAuth2AuthorizationCodeFlow::granted,
            this, &SlackOAuthManager::onGranted);

    connect(m_oauth, &QOAuth2AuthorizationCodeFlow::serverReportedErrorOccurred,
            this, &SlackOAuthManager::onServerReportedError);

    connect(m_oauth, &QOAuth2AuthorizationCodeFlow::requestFailed,
            this, &SlackOAuthManager::onRequestFailed);

    setAuthenticating(true);
    setStatusMessage(tr("Starting Slack sign-in for %1...").arg(authUrl.host()));
    m_oauth->grant();
}

void SlackOAuthManager::cancelSignIn()
{
    if (!m_authenticating && !m_oauth)
        return;

    cleanupFlow();
    setStatusMessage(tr("Sign-in cancelled."));
}

void SlackOAuthManager::openAuthorizationUrlInBrowser()
{
    if (m_authorizationUrl.isValid()) {
        QDesktopServices::openUrl(m_authorizationUrl);
    }
}

bool SlackOAuthManager::handleRedirectUrl(const QUrl &url)
{
    if (!url.isValid())
        return false;

    if (m_uriReplyHandler) {
        return m_uriReplyHandler->handleAuthorizationRedirect(url);
    }

    // If the user pasted a loopback redirect URL manually while the HTTP handler is active,
    // verify scheme/host/path match the configured redirect URI before forwarding.
    if (m_httpReplyHandler && m_authenticating) {
        const QUrl expected(computedRedirectUri());
        const bool schemeMatch = url.scheme().compare(expected.scheme(), Qt::CaseInsensitive) == 0;
        const bool hostMatch = url.host().compare(expected.host(), Qt::CaseInsensitive) == 0
                               || (url.host() == QLatin1String("127.0.0.1") && expected.host().compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0)
                               || (url.host().compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0 && expected.host() == QLatin1String("127.0.0.1"));
        const bool pathMatch = normalizedCallbackPath(url.path()) == normalizedCallbackPath(expected.path());
        if (!schemeMatch || !hostMatch || !pathMatch) {
            qCWarning(lcSlackOAuthManager) << "Rejected OAuth redirect URL with mismatched endpoint:" << url.toString(QUrl::RemoveQuery);
            return false;
        }
        const QUrlQuery query(url);
        if (query.hasQueryItem(QStringLiteral("code")) || query.hasQueryItem(QStringLiteral("error"))) {
            QVariantMap values;
            for (const auto &item : query.queryItems(QUrl::FullyDecoded)) {
                values.insert(item.first, item.second);
            }
            emit m_httpReplyHandler->callbackReceived(values);
            return true;
        }
    }

    return false;
}

bool SlackOAuthManager::handleRedirectUrlString(const QString &urlText)
{
    const QUrl url(urlText.trimmed());
    if (!url.isValid() || url.scheme().isEmpty()) {
        setStatusMessage(tr("Invalid redirect URL."));
        return false;
    }
    const bool handled = handleRedirectUrl(url);
    if (!handled) {
        setStatusMessage(tr("Redirect URL did not match the active OAuth sign-in session."));
    }
    return handled;
}

void SlackOAuthManager::onGranted()
{
    if (!m_oauth)
        return;

    const QString accessToken = m_oauth->token();
    const QString refreshToken = m_oauth->refreshToken();
    const QDateTime expiresAt = m_oauth->expirationAt();
    const QVariantMap extra = m_oauth->extraTokens();

    const QVariantMap teamMap = extra.value(QStringLiteral("team")).toMap();
    const QVariantMap userMap = extra.value(QStringLiteral("authed_user")).toMap();

    const QString teamId = teamMap.value(QStringLiteral("id")).toString();
    const QString teamName = teamMap.value(QStringLiteral("name")).toString();
    const QString userId = userMap.value(QStringLiteral("id")).toString();

    qCDebug(lcSlackOAuthManager) << "Slack OAuth2 granted! team:" << teamId << teamName << "user:" << userId
             << "hasToken:" << !accessToken.isEmpty() << "hasRefresh:" << !refreshToken.isEmpty();

    cleanupFlow();

    if (accessToken.isEmpty() || teamId.isEmpty()) {
        const QString msg = tr("Slack did not return a user access token or workspace ID.");
        setStatusMessage(msg);
        emit authenticationFailed(tr("Slack login error"), msg,
                                  tr("Ensure your Slack App has the requested User Token Scopes enabled."));
        return;
    }

    setStatusMessage(tr("Signed in to %1.").arg(teamName.isEmpty() ? teamId : teamName));
    emit authenticated(userId, teamId, teamName, accessToken, QString(), refreshToken, expiresAt);
}

void SlackOAuthManager::onServerReportedError(const QString &error,
                                              const QString &errorDescription,
                                              const QUrl &uri)
{
    Q_UNUSED(uri)
    qCWarning(lcSlackOAuthManager) << "Slack OAuth2 server error:" << error << errorDescription;
    cleanupFlow();

    const QString msg = errorDescription.isEmpty()
                            ? tr("Slack rejected the sign-in request (%1).").arg(error)
                            : errorDescription;
    setStatusMessage(msg);
    emit authenticationFailed(tr("Slack sign-in error"), msg, error);
}

void SlackOAuthManager::onRequestFailed(QAbstractOAuth::Error error)
{
    QString detail;
    switch (error) {
    case QAbstractOAuth::Error::NoError:
        return;
    case QAbstractOAuth::Error::NetworkError:
        detail = tr("Network error while contacting Slack.");
        break;
    case QAbstractOAuth::Error::ServerError:
        detail = tr("Slack returned an unexpected response or state mismatch.");
        break;
    case QAbstractOAuth::Error::OAuthTokenNotFoundError:
        detail = tr("Authorization code or user access token was missing from Slack's response.");
        break;
    case QAbstractOAuth::Error::OAuthTokenSecretNotFoundError:
        detail = tr("OAuth token secret not found.");
        break;
    case QAbstractOAuth::Error::OAuthCallbackNotVerified:
        detail = tr("OAuth callback could not be verified.");
        break;
    case QAbstractOAuth::Error::ClientError:
        detail = tr("OAuth client error.");
        break;
    case QAbstractOAuth::Error::ExpiredError:
        detail = tr("OAuth session expired.");
        break;
    }

    qCWarning(lcSlackOAuthManager) << "Slack OAuth2 requestFailed:" << static_cast<int>(error) << detail;
    cleanupFlow();
    setStatusMessage(detail);
    emit authenticationFailed(tr("Slack sign-in failed"), detail);
}

void SlackOAuthManager::cleanupFlow()
{
    if (m_embeddedLogin && m_embeddedLogin->isRunning()) {
        const QSignalBlocker blocker(m_embeddedLogin);
        m_embeddedLogin->cancel();
    }
    if (m_authTestReply) {
        m_authTestReply->abort();
        m_authTestReply->deleteLater();
        m_authTestReply = nullptr;
    }
    if (m_httpReplyHandler) {
        m_httpReplyHandler->close();
        m_httpReplyHandler->deleteLater();
        m_httpReplyHandler = nullptr;
    }
    if (m_uriReplyHandler) {
        m_uriReplyHandler->close();
        m_uriReplyHandler->deleteLater();
        m_uriReplyHandler = nullptr;
    }
    if (m_oauth) {
        m_oauth->disconnect(this);
        m_oauth->deleteLater();
        m_oauth = nullptr;
    }
    if (m_authorizationUrl.isValid()) {
        m_authorizationUrl.clear();
        emit authorizationUrlChanged();
    }
    setAuthenticating(false);
}

void SlackOAuthManager::setAuthenticating(bool active)
{
    if (m_authenticating == active)
        return;
    m_authenticating = active;
    emit authenticatingChanged();
}

void SlackOAuthManager::setStatusMessage(const QString &message)
{
    if (m_statusMessage == message)
        return;
    m_statusMessage = message;
    emit statusMessageChanged();
}
