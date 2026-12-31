#include <QLoggingCategory>
#include <QApplication>
#include <QQmlContext>
#include <QQmlApplicationEngine>
#include <QNetworkProxyFactory>
#include <QThread>
#include <QQuickStyle>

#include <QtGui/qpa/qplatformtheme.h>

#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QProcess>
#include <QWindow>
#include <memory>

#if defined(Q_OS_UNIX) && !defined(Q_OS_LINUX)
#include <cerrno>
#include <csignal>
#endif

#include "slackclient.h"
#include "slackoauthmanager.h"
#include "networkaccessmanagerfactory.h"
#include "notificationlistener.h"
#include "navigationstate.h"
#include "filemodel.h"
#include "emojiprovider.h"
#include "imagescache.h"
#include "slackclientthreadspawner.h"
#include "slacksecurity.h"
#include "emojiinfo.h"
#include "teaminfo.h"
#include "QQmlObjectListModel.h"
#include "downloadmanager.h"
#include "slaqtext.h"
#include "richtextcomposer.h"
#include "spellchecker.h"
#include "UsersModel.h"
#include "qtsystemexceptionhandler.h"
#include "youtubevideourlparser.h"

Q_STATIC_LOGGING_CATEGORY(lcMain, "slaq.Main")

namespace {

bool isProcessAliveAndNotZombie(qint64 pid)
{
    if (pid <= 0) {
        return false;
    }
#if defined(Q_OS_LINUX)
    QFile statFile(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!statFile.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray statData = statFile.readAll();
    const qsizetype rparen = statData.lastIndexOf(')');
    if (rparen < 0 || rparen + 2 >= statData.size()) {
        return false;
    }
    const char state = statData.at(rparen + 2);
    // 'Z' = zombie, 'X'/'x' = dead
    if (state == 'Z' || state == 'X' || state == 'x') {
        return false;
    }
    // Guard against PID reuse by an unrelated executable
    const qsizetype lparen = statData.indexOf('(');
    if (lparen >= 0 && rparen > lparen) {
        const QByteArray comm = statData.mid(lparen + 1, rparen - lparen - 1).toLower();
        if (!comm.contains("slaq")) {
            const QString exeTarget = QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget();
            if (!exeTarget.isEmpty()
                && !QFileInfo(exeTarget).fileName().contains(QStringLiteral("slaq"), Qt::CaseInsensitive)) {
                return false;
            }
        }
    }
    return true;
#elif defined(Q_OS_UNIX)
    return ::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
#else
    return true;
#endif
}

bool notifyExistingInstance(const QString &ipcServerName,
                            const QUrl &oauthUrl,
                            const QString &activationToken,
                            int connectTimeoutMs = 800)
{
    QLocalSocket socket;
    socket.connectToServer(ipcServerName, QIODevice::ReadWrite);
    if (!socket.waitForConnected(connectTimeoutMs)) {
        return false;
    }
    QJsonObject msg;
    msg.insert(QStringLiteral("cmd"), QStringLiteral("activate"));
    if (!activationToken.isEmpty()) {
        msg.insert(QStringLiteral("activationToken"), activationToken);
    }
    if (oauthUrl.isValid()) {
        msg.insert(QStringLiteral("url"), QString::fromLatin1(oauthUrl.toEncoded()));
    }
    const QByteArray wire = QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n';
    if (socket.write(wire) != wire.size()) {
        socket.disconnectFromServer();
        return false;
    }
    socket.flush();
    while (socket.bytesToWrite() > 0) {
        if (!socket.waitForBytesWritten(1500)) {
            socket.disconnectFromServer();
            return false;
        }
    }
    if (socket.bytesAvailable() > 0 || socket.waitForReadyRead(1500)) {
        const QByteArray ack = socket.readLine().trimmed();
        socket.disconnectFromServer();
        return ack == QByteArrayLiteral("OK");
    }
    socket.disconnectFromServer();
    return false;
}

void raiseAndActivateWindow(QQmlApplicationEngine *engine, const QString &activationToken)
{
    if (!engine) {
        return;
    }
    if (!activationToken.isEmpty()) {
        qputenv("XDG_ACTIVATION_TOKEN", activationToken.toUtf8());
    }
    for (QObject *root : engine->rootObjects()) {
        if (auto *win = qobject_cast<QWindow *>(root)) {
            if (win->windowStates() & Qt::WindowMinimized) {
                win->setWindowStates(win->windowStates() & ~Qt::WindowMinimized);
            }
            if (!win->isVisible()) {
                win->show();
            }
            win->raise();
            win->requestActivate();
        }
    }
}

} // namespace

int main(int argc, char *argv[])
{
    QtSystemExceptionHandler exceptionHandler("");
    qSetMessagePattern("%{time h:mm:ss.zzz} [%{if-debug}D%{endif}%{if-info}I%{endif}%{if-warning}W%{endif}%{if-critical}C%{endif}%{if-fatal}F%{endif}] %{if-category}%{category}%{endif} %{file}:%{line} %{message}");
    //qputenv("QT_QUICK_CONTROLS_MATERIAL_VARIANT", "Dense");
//    qputenv("GST_DEBUG_NO_COLOR", "1");
//    qputenv("GST_DEBUG", "4");
//    qputenv("GST_DEBUG_FILE", "gst_debug.log");

    QApplication app(argc, argv);

    app.setWindowIcon(QIcon(QStringLiteral(":/icons/app_icon.png")));

    app.setOrganizationName(QStringLiteral("Slaq"));
    app.setApplicationName(QStringLiteral("Slaq"));
    app.setApplicationVersion(QString(SLAQ_VERSION));

    // Single-instance guard + custom URI scheme (`slaq://...`) forwarding.
    // Check if an existing live (non-zombie) Slaq instance is already running; if so,
    // ask it to raise/activate its window (forwarding Wayland XDG_ACTIVATION_TOKEN and any slaq:// URI) and exit.
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QString userSuffix = qEnvironmentVariable("USER", QStringLiteral("user"));
    const QString ipcServerName = runtimeDir.isEmpty()
                                      ? QStringLiteral("slaq_oauth_ipc_%1").arg(userSuffix)
                                      : QDir(runtimeDir).filePath(QStringLiteral("slaq_oauth_ipc"));
    const QString lockFilePath = runtimeDir.isEmpty()
                                     ? QDir(QDir::tempPath()).filePath(QStringLiteral("slaq_%1.lock").arg(userSuffix))
                                     : QDir(runtimeDir).filePath(QStringLiteral("slaq.lock"));

    QUrl launchOAuthUrl;
    const QStringList cliArgs = app.arguments();
    if (cliArgs.size() > 1) {
        const QUrl candidateUrl(cliArgs.at(1));
        if (candidateUrl.isValid()
            && candidateUrl.scheme().compare(QStringLiteral("slaq"), Qt::CaseInsensitive) == 0) {
            launchOAuthUrl = candidateUrl;
        }
    }
    QString launchActivationToken = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
    if (launchActivationToken.isEmpty()) {
        launchActivationToken = qEnvironmentVariable("DESKTOP_STARTUP_ID");
    }

    if (notifyExistingInstance(ipcServerName, launchOAuthUrl, launchActivationToken, 600)) {
        qCInfo(lcMain) << "Slaq is already running; switched to existing instance.";
        return 0;
    }

    QLockFile instanceLock(lockFilePath);
    instanceLock.setStaleLockTime(0);
    if (!instanceLock.tryLock(0)) {
        qint64 lockPid = 0;
        QString lockHost;
        QString lockApp;
        instanceLock.getLockInfo(&lockPid, &lockHost, &lockApp);

        if (!isProcessAliveAndNotZombie(lockPid)) {
            qCWarning(lcMain) << "Removing stale/zombie lock from PID" << lockPid;
            instanceLock.removeStaleLockFile();
            instanceLock.tryLock(0);
        } else {
            // Existing live non-zombie process may still be finishing startup; retry IPC briefly.
            for (int attempt = 0; attempt < 5; ++attempt) {
                QThread::msleep(300);
                if (notifyExistingInstance(ipcServerName, launchOAuthUrl, launchActivationToken, 600)) {
                    qCInfo(lcMain) << "Slaq is already running (PID" << lockPid << "); switched to existing instance.";
                    return 0;
                }
            }
            if (isProcessAliveAndNotZombie(lockPid)) {
                qCWarning(lcMain) << "Another Slaq instance (PID" << lockPid << ") is running; refusing to start a second copy.";
                return 0;
            }
            qCWarning(lcMain) << "Previous Slaq instance (PID" << lockPid << ") exited/zombied; taking over lock.";
            instanceLock.removeStaleLockFile();
            instanceLock.tryLock(0);
        }
    }

    // Bind IPC server early so any concurrent second launch connects immediately.
    QLocalServer ipcServer;
    ipcServer.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(ipcServerName);
    const bool ipcListening = ipcServer.listen(ipcServerName);
    if (!ipcListening) {
        qCWarning(lcMain) << "Failed to start single-instance IPC server:" << ipcServer.errorString();
    }

    QString pendingActivationToken;
    QUrl pendingOAuthUrl;
    bool uiLoaded = false;

    QNetworkProxyFactory::setUseSystemConfiguration(true);

    QSettings settings;
    SlackSecurity::restrictFilePermissions(settings.fileName());
    QQuickStyle::setStyle(settings.value("style", QStringLiteral("Material")).toString());

    int emojiFontId = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/NotoColorEmoji.ttf"));
    const QStringList emojiFamilies = QFontDatabase::applicationFontFamilies(emojiFontId);
    qCDebug(lcMain) << "emoji fonts:" << emojiFamilies;
    if (!emojiFamilies.isEmpty()) {
        ImagesCache::instance()->setEmojiFontFamily(emojiFamilies.constFirst());
    }

    auto engine = std::make_unique<QQmlApplicationEngine>();
    engine->setNetworkAccessManagerFactory(new NetworkAccessManagerFactory());

    qCDebug(lcMain) << "GUI thread" << QThread::currentThread();
    qRegisterMetaType<SlackTeamClient*>("SlackClient*");
    qRegisterMetaType<EmojiInfo*>("EmojiInfo*");
    qRegisterMetaType<TeamInfo*>("TeamInfo*");
    qRegisterMetaType<Attachment*>("Attachment*");
    qRegisterMetaType<Message*>("Message*");
    qRegisterMetaType<Message>("Message");
    qRegisterMetaType<QList<Message*>>("QList<Message*>");
    qRegisterMetaType<EmojiCategoryHolder*>("EmojiCategoryHolder*");
    qRegisterMetaType<QList<EmojiInfo*>>("QList<EmojiInfo*>");
    //qRegisterMetaType<QQmlObjectListModel<EmojiInfo>>("QQmlObjectListModel<EmojiInfo>");
    qRegisterMetaType<ChatsModel::ChatType>("ChatsModel::ChatType");
    qRegisterMetaType<SlackTeamClient::ClientStatus>("SlackTeamClient::ClientStatus");
    qRegisterMetaType<Chat*>("Chat*");
    qRegisterMetaType<SlackUser*>("User*");
    qRegisterMetaType<FileShare*>("FileShare*");

    qmlRegisterType<NotificationListener>("com.iskrembilen", 1, 0, "DesktopNotifications");
    qmlRegisterUncreatableType<ChatsModel>("com.iskrembilen", 1, 0, "ChatsModel", "Only instantiated by c++");
    qmlRegisterUncreatableType<UsersModel>("com.iskrembilen", 1, 0, "UsersModel", "Only instantiated by c++");
    qmlRegisterUncreatableType<Attachment>("com.iskrembilen", 1, 0, "Attachment", "Only instantiated by c++");
    qmlRegisterUncreatableType<MessageListModel>("com.iskrembilen", 1, 0, "MessageListModel", "Only instantiated by c++");
    qmlRegisterUncreatableType<SlackUser>("com.iskrembilen", 1, 0, "User", "Only instantiated by c++");
    qmlRegisterUncreatableType<Chat>("com.iskrembilen", 1, 0, "Chat", "Only instantiated by c++");
    qmlRegisterUncreatableType<SlackTeamClient>("com.iskrembilen", 1, 0, "SlackTeamClient", "Only instantiated by c++");
    qmlRegisterUncreatableType<SlackOAuthManager>("com.iskrembilen", 1, 0, "SlackOAuthManager", "Only instantiated by c++");
    qmlRegisterUncreatableType<FileShare>("com.iskrembilen", 1, 0, "FileShare", "Only instantiated by c++");
    qmlRegisterUncreatableType<FilesSharesModel>("com.iskrembilen", 1, 0, "FilesSharesModel", "Only instantiated by c++");

    qmlRegisterUncreatableType<QQmlObjectListModelBase> ("SlaqQmlModels", 1, 0, "QQmlObjectListModelBase",
                                                         QStringLiteral("!!!"));
    qmlRegisterUncreatableType<EmojiInfo>("SlaqQmlModels", 1, 0, "EmojiInfo", QStringLiteral("!!!"));

    qmlRegisterRevision<QQuickText, 6>("SlackComponents", 1, 0);
    qmlRegisterRevision<QQuickLabel, 6>("SlackComponents", 1, 0);
    qmlRegisterType<SlackText>("SlackComponents", 1, 0, "SlackText");
    qmlRegisterType<RichTextComposer>("SlackComponents", 1, 0, "RichTextComposer");

    //SlackConfig::clearWebViewCache();
    const QStringList availableStyles = {
        QStringLiteral("Basic"),
        QStringLiteral("Fusion"),
        QStringLiteral("Imagine"),
        QStringLiteral("Material"),
        QStringLiteral("Universal"),
        QStringLiteral("FluentWinUI3")
    };
    engine->rootContext()->setContextProperty(QStringLiteral("spellChecker"), SpellChecker::instance());
    engine->rootContext()->setContextProperty("availableStyles", availableStyles);
    //instantiate ImageCache
    engine->rootContext()->setContextProperty(QStringLiteral("imagesCache"), ImagesCache::instance());
    engine->addImageProvider(QStringLiteral("emoji"), new EmojiProvider);
    engine->rootContext()->setContextProperty(QStringLiteral("emojiCategoriesModel"),
                                              ImagesCache::instance()->emojiCategoriesModel());
    QPointer<SlackClientThreadSpawner> _slackThread = new SlackClientThreadSpawner(qApp);

    engine->rootContext()->setContextProperty(QStringLiteral("slackClient"), _slackThread);
    engine->rootContext()->setContextProperty(QStringLiteral("slackOAuth"), _slackThread->oauthManager());
    engine->rootContext()->setContextProperty(QStringLiteral("teamsModel"), _slackThread->teamsModel());
    engine->rootContext()->setContextProperty(QStringLiteral("slackConfig"), SlackConfig::instance());
    auto &navigation = NavigationState::instance();
    navigation.setTeamsModel(_slackThread->teamsModel());
    engine->rootContext()->setContextProperty(QStringLiteral("navigationState"), &navigation);
    QObject::connect(_slackThread, &SlackClientThreadSpawner::teamLeft, &navigation, &NavigationState::removeTeam);
    _slackThread->start();

    // Handle activation requests and custom URI scheme OAuth callbacks from secondary launches.
    if (ipcListening) {
        QObject::connect(&ipcServer, &QLocalServer::newConnection, &app, [&]() {
            while (QLocalSocket *client = ipcServer.nextPendingConnection()) {
                auto handleClient = [&, client]() {
                    if (client->property("slaqHandled").toBool() || client->bytesAvailable() <= 0) {
                        return;
                    }
                    client->setProperty("slaqHandled", true);
                    const QByteArray payload = client->read(8192).trimmed();
                    client->write("OK\n");
                    client->flush();
                    if (payload.isEmpty()) {
                        return;
                    }

                    QString activationToken;
                    QUrl redirectUrl;
                    QJsonParseError parseError;
                    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
                    if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
                        const QJsonObject obj = doc.object();
                        activationToken = obj.value(QStringLiteral("activationToken")).toString();
                        const QString urlStr = obj.value(QStringLiteral("url")).toString();
                        if (!urlStr.isEmpty()) {
                            redirectUrl = QUrl::fromEncoded(urlStr.toLatin1());
                        }
                    } else {
                        redirectUrl = QUrl::fromEncoded(payload);
                    }

                    if (redirectUrl.isValid()
                        && redirectUrl.scheme().compare(QStringLiteral("slaq"), Qt::CaseInsensitive) == 0) {
                        if (_slackThread) {
                            _slackThread->handleOAuthRedirectUrl(redirectUrl);
                        } else {
                            pendingOAuthUrl = redirectUrl;
                        }
                    }

                    if (uiLoaded) {
                        raiseAndActivateWindow(engine.get(), activationToken);
                    } else {
                        pendingActivationToken = activationToken;
                    }
                };
                QObject::connect(client, &QLocalSocket::readyRead, &app, handleClient);
                QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
                if (client->bytesAvailable() > 0) {
                    handleClient();
                }
            }
        });
    }

    DownloadManager downloadManager;
    FileModel fileModel;
    YoutubeVideoUrlParser youtubeParser;
    engine->rootContext()->setContextProperty(QStringLiteral("fileModel"), &fileModel);
    engine->rootContext()->setContextProperty(QStringLiteral("downloadManager"), &downloadManager);
    engine->rootContext()->setContextProperty(QStringLiteral("youtubeParser"), &youtubeParser);
    engine->load(QUrl(QStringLiteral("qrc:/qml/main.qml")));
    uiLoaded = true;
    if (engine->rootObjects().isEmpty()) {
        qCWarning(lcMain) << "No root objects?";
        //        return 1;
    } else if (!pendingActivationToken.isEmpty() || pendingOAuthUrl.isValid()) {
        if (pendingOAuthUrl.isValid() && _slackThread) {
            _slackThread->handleOAuthRedirectUrl(pendingOAuthUrl);
        }
        raiseAndActivateWindow(engine.get(), pendingActivationToken);
        pendingActivationToken.clear();
        pendingOAuthUrl.clear();
    }

    int ret = app.exec();

    // Close and destroy the entire QML UI before tearing down C++ backend objects and worker threads,
    // preventing QML bindings from evaluating against already-destroyed context properties on exit.
    ipcServer.close();
    QLocalServer::removeServer(ipcServerName);
    engine.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();

    if (_slackThread) {
        _slackThread->quit();
        _slackThread->wait();
        delete _slackThread;
    }
    instanceLock.unlock();

    if (app.property("slaqRestartRequested").toBool()) {
        const QStringList args = app.arguments();
        if (!args.isEmpty()) {
            QProcess::startDetached(args.first(), args.mid(1));
        }
    }
    return ret;
}
