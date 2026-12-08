#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QUrl>

#ifdef SLAQ_HAS_QTWEBENGINE
class QWebEngineView;
class QWebEngineProfile;
class QTimer;
#endif

class SlackEmbeddedLogin : public QObject
{
    Q_OBJECT

public:
    explicit SlackEmbeddedLogin(QObject *parent = nullptr);
    ~SlackEmbeddedLogin() override;

    bool isAvailable() const;
    QString backendName() const;
    bool isRunning() const { return m_running; }

    void start(const QUrl &loginUrl, const QString &workspaceDomain = QString());
    void cancel();

signals:
    void credentialsCaptured(const QString &token, const QString &cookie, const QString &domain);
    void browserOAuthRequested();
    void cancelled();
    void failed(const QString &errorMessage);

private:
    QString findWebKitGtkHelper() const;
    void startWebKitGtkHelper(const QUrl &loginUrl, const QString &workspaceDomain);
    void cleanup();

#ifdef SLAQ_HAS_QTWEBENGINE
    void startQtWebEngine(const QUrl &loginUrl, const QString &workspaceDomain);
    void probeQtWebEngine();
    void tryFinishQtWebEngine();
    QPointer<QWebEngineView> m_webView;
    QPointer<QWebEngineProfile> m_webProfile;
    QPointer<QTimer> m_webPollTimer;
    QString m_webToken;
    QString m_webCookie;
    QString m_webDomain;
    QString m_webInitialDomain;
    bool m_webRedirectedFromSsb { false };
#endif

    QPointer<QProcess> m_helperProcess;
    bool m_running { false };
};
