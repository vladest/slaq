#include <QLoggingCategory>
#include "slackembeddedlogin.h"
#include "slacksecurity.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#ifdef SLAQ_HAS_QTWEBENGINE
#include <QNetworkCookie>
#include <QTimer>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#endif

Q_STATIC_LOGGING_CATEGORY(lcSlackEmbeddedLogin, "slaq.SlackEmbeddedLogin")

SlackEmbeddedLogin::SlackEmbeddedLogin(QObject *parent)
    : QObject(parent)
{
}

SlackEmbeddedLogin::~SlackEmbeddedLogin()
{
    cleanup();
}

QString SlackEmbeddedLogin::findWebKitGtkHelper() const
{
#ifdef SLAQ_HAS_WEBKITGTK_HELPER
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("slaq-login-helper")),
        QDir(appDir).filePath(QStringLiteral("../libexec/slaq-login-helper")),
        QStandardPaths::findExecutable(QStringLiteral("slaq-login-helper"))
    };
    for (const QString &path : candidates) {
        if (!path.isEmpty()) {
            const QFileInfo fi(path);
            if (fi.exists() && fi.isExecutable()) {
                return fi.absoluteFilePath();
            }
        }
    }
#endif
    return QString();
}

bool SlackEmbeddedLogin::isAvailable() const
{
    if (!findWebKitGtkHelper().isEmpty()) {
        return true;
    }
#ifdef SLAQ_HAS_QTWEBENGINE
    return true;
#else
    return false;
#endif
}

QString SlackEmbeddedLogin::backendName() const
{
    if (!findWebKitGtkHelper().isEmpty()) {
        return QStringLiteral("WebKitGTK");
    }
#ifdef SLAQ_HAS_QTWEBENGINE
    return QStringLiteral("QtWebEngine");
#else
    return QString();
#endif
}

void SlackEmbeddedLogin::start(const QUrl &loginUrl, const QString &workspaceDomain)
{
    cleanup();

    QUrl safeUrl = loginUrl;
    if (!safeUrl.isValid() || !SlackSecurity::isAllowedAuthUrl(safeUrl)) {
        safeUrl = QUrl(QStringLiteral("https://slack.com/signin"));
    }

    if (!findWebKitGtkHelper().isEmpty()) {
        startWebKitGtkHelper(safeUrl, workspaceDomain);
        return;
    }

#ifdef SLAQ_HAS_QTWEBENGINE
    startQtWebEngine(safeUrl, workspaceDomain);
    return;
#endif

    emit failed(tr("Embedded browser login is not available on this build."));
}

void SlackEmbeddedLogin::cancel()
{
    if (!m_running) {
        return;
    }
    cleanup();
    emit cancelled();
}

void SlackEmbeddedLogin::cleanup()
{
    m_running = false;
    if (m_helperProcess) {
        disconnect(m_helperProcess, nullptr, this, nullptr);
        if (m_helperProcess->state() != QProcess::NotRunning) {
            m_helperProcess->terminate();
            if (!m_helperProcess->waitForFinished(1000)) {
                m_helperProcess->kill();
                m_helperProcess->waitForFinished(500);
            }
        }
        m_helperProcess->deleteLater();
        m_helperProcess = nullptr;
    }
#ifdef SLAQ_HAS_QTWEBENGINE
    if (m_webPollTimer) {
        m_webPollTimer->stop();
        m_webPollTimer->deleteLater();
        m_webPollTimer = nullptr;
    }
    if (m_webView) {
        m_webView->close();
        m_webView->deleteLater();
        m_webView = nullptr;
    }
    if (m_webProfile) {
        m_webProfile->deleteLater();
        m_webProfile = nullptr;
    }
    m_webToken.clear();
    m_webCookie.clear();
    m_webDomain.clear();
    m_webRedirectedFromSsb = false;
#endif
}

void SlackEmbeddedLogin::startWebKitGtkHelper(const QUrl &loginUrl, const QString &workspaceDomain)
{
    const QString helperPath = findWebKitGtkHelper();
    if (helperPath.isEmpty()) {
        emit failed(tr("WebKitGTK login helper executable (slaq-login-helper) not found."));
        return;
    }

    m_helperProcess = new QProcess(this);
    m_helperProcess->setProcessChannelMode(QProcess::SeparateChannels);
    m_running = true;

    connect(m_helperProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (!m_running) {
            return;
        }
        const QString errStr = m_helperProcess ? m_helperProcess->errorString() : QString();
        qCWarning(lcSlackEmbeddedLogin) << "Embedded login helper error:" << err << errStr;
        cleanup();
        emit failed(tr("Failed to launch WebKitGTK login window: %1").arg(errStr));
    });

    connect(m_helperProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
        if (!m_running) {
            return;
        }
        const QByteArray stdoutData = m_helperProcess ? m_helperProcess->readAllStandardOutput().trimmed() : QByteArray();
        const QByteArray stderrData = m_helperProcess ? m_helperProcess->readAllStandardError().trimmed() : QByteArray();
        cleanup();

        if (!stderrData.isEmpty()) {
            qCDebug(lcSlackEmbeddedLogin) << "slaq-login-helper stderr:" << QString::fromUtf8(stderrData).left(512);
        }

        if (exitStatus != QProcess::NormalExit || exitCode != 0) {
            emit failed(tr("Embedded login window exited unexpectedly (code %1).").arg(exitCode));
            return;
        }

        // Parse last JSON line on stdout
        const QList<QByteArray> lines = stdoutData.split('\n');
        QJsonObject obj;
        for (int i = lines.size() - 1; i >= 0; --i) {
            const QByteArray line = lines.at(i).trimmed();
            if (line.startsWith('{') && line.endsWith('}')) {
                const QJsonDocument doc = QJsonDocument::fromJson(line);
                if (doc.isObject()) {
                    obj = doc.object();
                    break;
                }
            }
        }

        if (obj.value(QStringLiteral("ok")).toBool(false)) {
            const QString token = obj.value(QStringLiteral("token")).toString().trimmed();
            const QString cookie = obj.value(QStringLiteral("cookie")).toString().trimmed();
            const QString domain = obj.value(QStringLiteral("domain")).toString().trimmed();
            if (!token.isEmpty() && !cookie.isEmpty()) {
                emit credentialsCaptured(token, cookie, domain);
                return;
            }
        }

        if (obj.value(QStringLiteral("browserOAuth")).toBool()) {
            emit browserOAuthRequested();
            return;
        }
        if (obj.value(QStringLiteral("cancelled")).toBool(false)) {
            emit cancelled();
            return;
        }

        emit failed(tr("Could not capture Slack session credentials from the embedded login window."));
    });

    QStringList args;
    args << loginUrl.toString();
    if (!workspaceDomain.isEmpty()) {
        args << workspaceDomain;
    }
    m_helperProcess->start(helperPath, args);
}

#ifdef SLAQ_HAS_QTWEBENGINE
void SlackEmbeddedLogin::startQtWebEngine(const QUrl &loginUrl, const QString &workspaceDomain)
{
    m_running = true;
    m_webInitialDomain = workspaceDomain;
    m_webToken.clear();
    m_webCookie.clear();
    m_webDomain.clear();
    m_webRedirectedFromSsb = false;

    // Off-the-record ephemeral profile
    m_webProfile = new QWebEngineProfile(this);
    connect(m_webProfile->cookieStore(), &QWebEngineCookieStore::cookieAdded,
            this, [this](const QNetworkCookie &cookie) {
        if (!m_running) {
            return;
        }
        if (cookie.name() == "d" && cookie.domain().endsWith(QStringLiteral("slack.com"), Qt::CaseInsensitive)) {
            const QString val = QString::fromUtf8(cookie.value());
            if (!val.isEmpty()) {
                m_webCookie = val;
                tryFinishQtWebEngine();
            }
        }
    });

    m_webView = new QWebEngineView();
    m_webView->setAttribute(Qt::WA_DeleteOnClose, true);
    m_webView->setWindowTitle(tr("Sign in to Slack — Slaq"));
    m_webView->resize(1024, 760);

    auto *page = new QWebEnginePage(m_webProfile, m_webView);
    m_webView->setPage(page);

    connect(m_webView, &QObject::destroyed, this, [this]() {
        if (m_running) {
            cleanup();
            emit cancelled();
        }
    });

    connect(m_webView, &QWebEngineView::loadFinished, this, [this](bool) {
        probeQtWebEngine();
    });

    m_webPollTimer = new QTimer(this);
    m_webPollTimer->setInterval(600);
    connect(m_webPollTimer, &QTimer::timeout, this, &SlackEmbeddedLogin::probeQtWebEngine);
    m_webPollTimer->start();

    m_webView->load(loginUrl);
    m_webView->show();
}

void SlackEmbeddedLogin::probeQtWebEngine()
{
    if (!m_running || !m_webView) {
        return;
    }
    const QUrl cur = m_webView->url();
    if (!SlackSecurity::isAllowedAuthUrl(cur)) {
        return;
    }
    if (!m_webCookie.isEmpty() && m_webToken.isEmpty() && !m_webRedirectedFromSsb
        && (cur.path().contains(QStringLiteral("/ssb/redirect"))
            || cur.path().contains(QStringLiteral("/ssb/signin_redirect")))) {
        m_webRedirectedFromSsb = true;
        m_webView->load(QUrl(QStringLiteral("https://app.slack.com/client")));
        return;
    }

    static const QString kScript = QStringLiteral(R"JS(
(() => {
  try {
    let token = "";
    let domain = "";
    const cfgRaw = window.localStorage ? window.localStorage.getItem("localConfig_v2") : null;
    if (cfgRaw) {
      try {
        const cfg = JSON.parse(cfgRaw);
        const teams = cfg && cfg.teams ? Object.values(cfg.teams) : [];
        const activeId = cfg && cfg.lastActiveTeamId;
        let chosen = teams.find(t => t && t.id === activeId && t.token && t.token.startsWith("xoxc-"));
        if (!chosen) chosen = teams.find(t => t && t.token && t.token.startsWith("xoxc-"));
        if (chosen) { token = chosen.token || ""; domain = chosen.domain || chosen.url || ""; }
      } catch (e) {}
    }
    if (!token && window.localStorage) {
      const m = Object.values(window.localStorage).join("\n").match(/xoxc-[a-zA-Z0-9-]+/);
      if (m) token = m[0];
    }
    if (!token && window.boot_data && typeof window.boot_data.api_token === "string") {
      token = window.boot_data.api_token;
    }
    if (!domain && window.location && window.location.hostname.endsWith(".slack.com")
        && window.location.hostname !== "app.slack.com") {
      domain = window.location.hostname;
    }
    return token + "\n" + domain;
  } catch (e) { return "\n"; }
})()
)JS");

    m_webView->page()->runJavaScript(kScript, [this](const QVariant &result) {
        if (!m_running) {
            return;
        }
        const QStringList parts = result.toString().split(QLatin1Char('\n'));
        if (!parts.isEmpty() && parts.at(0).startsWith(QStringLiteral("xoxc-")) && parts.at(0).size() > 20) {
            m_webToken = parts.at(0);
        }
        if (parts.size() > 1 && !parts.at(1).isEmpty()) {
            m_webDomain = parts.at(1);
        }
        tryFinishQtWebEngine();
    });
}

void SlackEmbeddedLogin::tryFinishQtWebEngine()
{
    if (!m_running || m_webToken.isEmpty() || m_webCookie.isEmpty()) {
        return;
    }
    const QString token = m_webToken;
    const QString cookie = m_webCookie;
    const QString domain = m_webDomain.isEmpty() ? m_webInitialDomain : m_webDomain;
    cleanup();
    emit credentialsCaptured(token, cookie, domain);
}
#endif
