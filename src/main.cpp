#include <QLoggingCategory>
#include <QApplication>
#include <QQmlContext>
#include <QQmlApplicationEngine>
#include <QNetworkProxyFactory>
#include <QThread>
#include <QQuickStyle>

#include <QtGui/qpa/qplatformtheme.h>

#include <QFontDatabase>
#include <QLocalServer>
#include <QLocalSocket>
#include <QWindow>
#include <memory>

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

    // If invoked by the OS as a custom URI scheme handler (e.g. `slaq slaq://oauth/callback?...`),
    // forward the redirect URI to the already-running instance via a user-scoped QLocalSocket and exit.
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QString oauthIpcName = runtimeDir.isEmpty()
                                     ? QStringLiteral("slaq_oauth_ipc_%1").arg(qEnvironmentVariable("USER", QStringLiteral("user")))
                                     : QDir(runtimeDir).filePath(QStringLiteral("slaq_oauth_ipc"));
    const QStringList cliArgs = app.arguments();
    if (cliArgs.size() > 1) {
        const QUrl candidateUrl(cliArgs.at(1));
        if (candidateUrl.isValid()
            && candidateUrl.scheme().compare(QStringLiteral("slaq"), Qt::CaseInsensitive) == 0) {
            QLocalSocket socket;
            socket.connectToServer(oauthIpcName, QIODevice::WriteOnly);
            if (socket.waitForConnected(1500)) {
                socket.write(candidateUrl.toEncoded().left(8192));
                socket.flush();
                socket.waitForBytesWritten(1500);
                socket.disconnectFromServer();
                return 0;
            }
        }
    }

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

    // Listen for custom URI scheme OAuth callbacks forwarded by secondary launches.
    QLocalServer oauthIpcServer;
    oauthIpcServer.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(oauthIpcName);
    if (oauthIpcServer.listen(oauthIpcName)) {
        QObject::connect(&oauthIpcServer, &QLocalServer::newConnection, &app, [&]() {
            while (QLocalSocket *client = oauthIpcServer.nextPendingConnection()) {
                QObject::connect(client, &QLocalSocket::readyRead, &app, [&, client]() {
                    const QByteArray payload = client->read(8192).trimmed();
                    if (!payload.isEmpty() && _slackThread && engine) {
                        const QUrl redirectUrl = QUrl::fromEncoded(payload);
                        if (_slackThread->handleOAuthRedirectUrl(redirectUrl)) {
                            for (QObject *root : engine->rootObjects()) {
                                if (auto *win = qobject_cast<QWindow *>(root)) {
                                    win->showNormal();
                                    win->raise();
                                    win->requestActivate();
                                }
                            }
                        }
                    }
                });
                QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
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
    if (engine->rootObjects().isEmpty()) {
        qCWarning(lcMain) << "No root objects?";
        //        return 1;
    }

    int ret = app.exec();

    // Close and destroy the entire QML UI before tearing down C++ backend objects and worker threads,
    // preventing QML bindings from evaluating against already-destroyed context properties on exit.
    oauthIpcServer.close();
    engine.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();

    if (_slackThread) {
        _slackThread->quit();
        _slackThread->wait();
        delete _slackThread;
    }
    return ret;
}
