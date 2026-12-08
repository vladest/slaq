#pragma once

#include <QObject>
#include <QDateTime>
#include <QUrl>
#include <QPointer>
#include <QNetworkAccessManager>
#include <QtNetworkAuth/QOAuth2AuthorizationCodeFlow>

class QAbstractOAuthReplyHandler;
class SlackOAuthHttpServerReplyHandler;
class SlackOAuthUriSchemeReplyHandler;
class SlackEmbeddedLogin;

class SlackOAuthManager : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool authenticating READ isAuthenticating NOTIFY authenticatingChanged)
    Q_PROPERTY(bool resolvingDomain READ isResolvingDomain NOTIFY resolvingDomainChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QUrl authorizationUrl READ authorizationUrl NOTIFY authorizationUrlChanged)
    Q_PROPERTY(QString computedRedirectUri READ computedRedirectUri NOTIFY redirectConfigChanged)

    Q_PROPERTY(QString resolvedTeamId READ resolvedTeamId NOTIFY workspaceResolvedChanged)
    Q_PROPERTY(QString resolvedTeamName READ resolvedTeamName NOTIFY workspaceResolvedChanged)
    Q_PROPERTY(QString resolvedWorkspaceUrl READ resolvedWorkspaceUrl NOTIFY workspaceResolvedChanged)
    Q_PROPERTY(QString resolvedSsoInfo READ resolvedSsoInfo NOTIFY workspaceResolvedChanged)

    Q_PROPERTY(QString clientId READ clientId WRITE setClientId NOTIFY clientIdChanged)
    Q_PROPERTY(QString clientSecret READ clientSecret WRITE setClientSecret NOTIFY clientSecretChanged)
    Q_PROPERTY(bool envCredentialsActive READ envCredentialsActive CONSTANT)

    Q_PROPERTY(RedirectMode redirectMode READ redirectMode WRITE setRedirectMode NOTIFY redirectConfigChanged)
    Q_PROPERTY(QString loopbackHost READ loopbackHost WRITE setLoopbackHost NOTIFY redirectConfigChanged)
    Q_PROPERTY(int loopbackPort READ loopbackPort WRITE setLoopbackPort NOTIFY redirectConfigChanged)
    Q_PROPERTY(QString loopbackPath READ loopbackPath WRITE setLoopbackPath NOTIFY redirectConfigChanged)
    Q_PROPERTY(QString loopbackCertPath READ loopbackCertPath WRITE setLoopbackCertPath NOTIFY redirectConfigChanged)
    Q_PROPERTY(QString loopbackKeyPath READ loopbackKeyPath WRITE setLoopbackKeyPath NOTIFY redirectConfigChanged)
    Q_PROPERTY(QString customSchemeUri READ customSchemeUri WRITE setCustomSchemeUri NOTIFY redirectConfigChanged)
    Q_PROPERTY(bool usePkce READ usePkce WRITE setUsePkce NOTIFY usePkceChanged)
    Q_PROPERTY(QString userScopes READ userScopes WRITE setUserScopes NOTIFY userScopesChanged)
    Q_PROPERTY(QString lastWorkspaceDomain READ lastWorkspaceDomain WRITE setLastWorkspaceDomain NOTIFY lastWorkspaceDomainChanged)
    Q_PROPERTY(bool embeddedLoginAvailable READ embeddedLoginAvailable CONSTANT)
    Q_PROPERTY(QString embeddedLoginBackend READ embeddedLoginBackend CONSTANT)

public:
    enum RedirectMode {
        LoopbackServer = 0,
        CustomUriScheme = 1
    };
    Q_ENUM(RedirectMode)

    explicit SlackOAuthManager(QNetworkAccessManager *nam = nullptr, QObject *parent = nullptr);
    ~SlackOAuthManager() override;

    static QString defaultUserScopes();
    static QString normalizeWorkspaceSubdomain(const QString &workspaceInput);
    static QString normalizeSessionCookie(const QString &rawCookie);
    static QUrl buildWorkspaceUrl(const QString &workspaceInput);
    static QUrl buildAuthorizationUrl(const QString &workspaceInput, QString *teamIdOut = nullptr);

    bool isAuthenticating() const { return m_authenticating; }
    bool isResolvingDomain() const { return m_resolvingDomain; }
    QString statusMessage() const { return m_statusMessage; }
    QUrl authorizationUrl() const { return m_authorizationUrl; }
    QString computedRedirectUri() const;

    QString resolvedTeamId() const { return m_resolvedTeamId; }
    QString resolvedTeamName() const { return m_resolvedTeamName; }
    QString resolvedWorkspaceUrl() const { return m_resolvedWorkspaceUrl; }
    QString resolvedSsoInfo() const { return m_resolvedSsoInfo; }

    QString clientId() const { return m_clientId; }
    void setClientId(const QString &clientId);

    QString clientSecret() const { return m_clientSecret; }
    void setClientSecret(const QString &clientSecret);

    bool envCredentialsActive() const { return m_envCredentialsActive; }

    RedirectMode redirectMode() const { return m_redirectMode; }
    void setRedirectMode(RedirectMode mode);

    QString loopbackHost() const { return m_loopbackHost; }
    void setLoopbackHost(const QString &host);

    int loopbackPort() const { return m_loopbackPort; }
    void setLoopbackPort(int port);

    QString loopbackPath() const { return m_loopbackPath; }
    void setLoopbackPath(const QString &path);

    QString loopbackCertPath() const { return m_loopbackCertPath; }
    void setLoopbackCertPath(const QString &path);

    QString loopbackKeyPath() const { return m_loopbackKeyPath; }
    void setLoopbackKeyPath(const QString &path);

    QString customSchemeUri() const { return m_customSchemeUri; }
    void setCustomSchemeUri(const QString &uri);

    bool usePkce() const { return m_usePkce; }
    void setUsePkce(bool enable);

    QString userScopes() const { return m_userScopes; }
    void setUserScopes(const QString &scopes);

    QString lastWorkspaceDomain() const { return m_lastWorkspaceDomain; }
    void setLastWorkspaceDomain(const QString &domain);

    bool embeddedLoginAvailable() const;
    QString embeddedLoginBackend() const;

    Q_INVOKABLE void lookupWorkspaceDomain(const QString &workspaceDomain);
    Q_INVOKABLE void openWorkspaceInBrowser(const QString &workspaceDomain);
    Q_INVOKABLE void startEmbeddedLogin(const QString &workspaceDomain = QString());
    Q_INVOKABLE bool signInWithCurl(const QString &curlCommand, const QString &workspaceDomain = QString());
    Q_INVOKABLE void signInWithSessionToken(const QString &token,
                                            const QString &sessionCookie = QString(),
                                            const QString &workspaceDomain = QString());
    Q_INVOKABLE void startSignIn(const QString &workspaceDomain = QString());
    Q_INVOKABLE void cancelSignIn();
    Q_INVOKABLE void openAuthorizationUrlInBrowser();
    Q_INVOKABLE bool handleRedirectUrl(const QUrl &url);
    Q_INVOKABLE bool handleRedirectUrlString(const QString &urlText);
    Q_INVOKABLE void saveSettings();
    Q_INVOKABLE void loadSettings();
    Q_INVOKABLE void resetDefaultScopes();

signals:
    void browserOAuthRequested();
    void authenticatingChanged();
    void resolvingDomainChanged();
    void workspaceResolvedChanged();
    void statusMessageChanged();
    void authorizationUrlChanged();
    void redirectConfigChanged();
    void clientIdChanged();
    void clientSecretChanged();
    void usePkceChanged();
    void userScopesChanged();
    void lastWorkspaceDomainChanged();

    void authenticated(const QString &userId,
                       const QString &teamId,
                       const QString &teamName,
                       const QString &accessToken,
                       const QString &sessionCookie,
                       const QString &refreshToken,
                       const QDateTime &expiresAt);
    void authenticationFailed(const QString &title,
                              const QString &message,
                              const QString &details = QString());

private:
    void cleanupFlow();
    void setAuthenticating(bool active);
    void setStatusMessage(const QString &message);
    void onGranted();
    void onServerReportedError(const QString &error, const QString &errorDescription, const QUrl &uri);
    void onRequestFailed(QAbstractOAuth::Error error);

    QNetworkAccessManager *m_nam { nullptr };
    bool m_ownsNam { false };

    QPointer<QOAuth2AuthorizationCodeFlow> m_oauth;
    QPointer<SlackOAuthHttpServerReplyHandler> m_httpReplyHandler;
    QPointer<SlackOAuthUriSchemeReplyHandler> m_uriReplyHandler;
    QPointer<QNetworkReply> m_domainLookupReply;
    QPointer<QNetworkReply> m_authTestReply;
    QPointer<SlackEmbeddedLogin> m_embeddedLogin;

    bool m_authenticating { false };
    bool m_resolvingDomain { false };
    QString m_statusMessage;
    QUrl m_authorizationUrl;

    QString m_resolvedDomainInput;
    QString m_resolvedTeamId;
    QString m_resolvedTeamName;
    QString m_resolvedWorkspaceUrl;
    QString m_resolvedSsoInfo;

    QString m_clientId;
    QString m_clientSecret;
    bool m_envCredentialsActive { false };

    RedirectMode m_redirectMode { LoopbackServer };
    QString m_loopbackHost { QStringLiteral("localhost") };
    int m_loopbackPort { 8484 };
    QString m_loopbackPath { QStringLiteral("/oauth/callback") };
    QString m_loopbackCertPath;
    QString m_loopbackKeyPath;
    QString m_customSchemeUri { QStringLiteral("slaq://oauth/callback") };
    bool m_usePkce { true };
    QString m_userScopes;
    QString m_lastWorkspaceDomain;
};
