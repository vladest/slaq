#pragma once

#include <atomic>
#include <QObject>
#include <QPointer>
#include <QImage>
#include <QFile>
#include <QJsonObject>
#include <QUrl>
#include <QTimer>
#include <QThread>
#include <QtQml>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkInformation>
#include <QtNetwork/QNetworkReply>

#include "slackconfig.h"
#include "slackstream.h"
#include "messageformatter.h"
#include "teaminfo.h"

class SlackTeamClient : public QObject
{
    Q_OBJECT


public:
    explicit SlackTeamClient(QObject *spawner,
                             const QString& teamId,
                             const QString &accessToken = QString(""),
                             const QString &sessionCookie = QString(""),
                             QObject *parent = nullptr);
    virtual ~SlackTeamClient();

    Q_INVOKABLE void setActiveWindow(const QString &windowId);

    Q_INVOKABLE QStringList getNickSuggestions(const QString &currentText, const int cursorPosition);
    Q_INVOKABLE TeamInfo *teamInfo();
    QVariantList activeHuddles() const;

    enum ClientStates {
        UNINITIALIZED = -1,
        DISCONNECTED = 0,
        CONNECTING,
        CONNECTED,
        RECONNECTING
    };
    Q_ENUM(ClientStates)

    Q_INVOKABLE ClientStates getState() const;
    void setState(ClientStates state);

    enum ClientStatus {
        UNDEFINED = -1,
        STARTED = 0,
        LOGGEDIN,
        LOGINFAILED,
        INITED
    };
    Q_ENUM(ClientStatus)

    Q_INVOKABLE ChatsModel *currentChatsModel();

signals:
    void messagePermalinkReady(const QString &url);
    void ownReactionAdded(const QString &teamId, const QString &channelId, const QString &name, quint64 eventTime);
    void huddlesChanged(const QString &teamId);
    void desktopNotification(const QString &teamId, const QString &channelId, const QString &title, const QString &body);
    void testConnectionFail(const QString& teamId);
    void testLoginSuccess(QString userId, QString teamId, QString team);
    void testLoginFail(const QString& teamId);

    void loadMessagesSuccess(const QString& teamId, QString channelId);
    void loadMessagesFail(const QString& teamId);

    void initFail(const QString& teamId, const QString &why);
    void initSuccess(const QString& teamId);

    void reconnectFail(const QString& teamId);
    void reconnectAccessTokenFail(const QString& teamId);

    // signals to main thread
    void messageReceived(Message* message);
    void messagesReceived(const QString &channelId, const QList<Message*>& messages, bool hasMore, const QString &threadTs);
    void searchMessagesReceived(const QJsonArray& matches, int total, const QString& query, int page, int pages, quint64 generation);
    void messageUpdated(Message* message, bool replace = true);
    void messageDeleted(const QString& channelId, quint64 ts);
    void error(QJsonObject err);
    void fileSharesReceived(const QList<FileShare*>& shares, int total, int page, int pages);

    void channelUpdated(Chat* chat);
    void channelJoined(Chat* chat);
    void channelLeft(const QString& channelId);
    void chatJoined(const QString& channelId);
    void chatLeft(const QString& channelId);

    void postFileSuccess(const QString& teamId);
    void postFileFail(const QString& teamId);

    void networkOff(const QString& teamId);
    void networkOn(const QString& teamId);

    void reconnecting(const QString& teamId);
    void disconnected(const QString& teamId);
    void connected(const QString& teamId);

    void isOnlineChanged(const QString& teamId);
    void lastChannelChanged(const QString& teamId);

    void teamInfoChanged(const QString& teamId);
    void stateChanged(const QString& teamId);

    void userTyping(const QString& teamId, const QString& channelId, const QString& userName, const QString& threadTs);
    void usersPresenceChanged(const QStringList& users, const QString& presence, const QDateTime& snoozeEnds = QDateTime());

    void usersDataChanged(const QList<QPointer<SlackUser>>& users, bool last);
    void conversationsDataChanged(const QList<Chat*>& chats, bool last);
    void conversationMembersChanged(const QString &channelId, const QStringList& members, bool last);
    void badgeCountsUpdated(const QString &teamId, int unreadActivity, int unreadMentions);
    void userGroupDetailsLoaded(const QString &teamId, const QString &userGroupId);
    void userPreferencesLoaded(const QString &teamId, const QVariantMap &prefs, bool syncedFromSlack);
    void userPreferenceUpdated(const QString &teamId, const QString &key, const QVariant &value, bool ok);

public slots:
    void startConnections();
    void startClient();
    void testLogin();

    void deleteReaction(const QString &channelId, const QString &ts, const QString &reaction);
    void requestMessagePermalink(const QString &channelId, const QString &ts);
    void addReaction(const QString &channelId, const QString& ts, const QString &reaction);

    void searchMessages(const QString& searchString, int page = 1, quint64 generation = 0);
    void loadMessages(const QString& channelId, const QString &latest = "",
                      const QString &oldest = "", const QString &threadTs = "");
    void loadMessagesAround(const QString &channelId, const QString &targetTs);
    void postMessage(const QString& channelId, QString content, const QString &thread_ts = QString(),
                     const QString &blocksJson = QString(), const QString &accentColor = QString());
    void updateMessage(const QString& channelId, QString content, const QString& slackTs,
                       const QString &blocksJson = QString());
    void deleteMessage(const QString& channelId, const QString& slackTs);

    void postFile(const QString& channelId, const QString& filePath, const QString& title,
                  const QString& comment, const QString &threadTs = QString());
    void deleteFile(const QString& fileId);

    void createChat(const QString &channelName, bool isPrivate);
    void markChannel(ChatsModel::ChatType type, const QString& channelId, quint64 time = 0);
    void setConversationStar(const QString &id, bool starred);
    void joinChannel(const QString& channelId);
    void leaveChannel(const QString& channelId);
    void archiveChannel(const QString& channelId);
    void openChat(const QStringList &userIds, const QString &channelId = QString());
    void closeChat(const QString& chatId);
    QString getChannelName(const QString& channelId);
    Chat *getChannel(const QString& channelId);

    void requestTeamInfo();
    void requestConversationsList(const QString& cursor, bool useUserConversations = true, bool browseOnly = false);
    void loadBrowseableChannels();
    void requestConversationMembers(const QString& channelId, const QString& cursor);
    void requestConversationInfo(const QString& channelId);

    void requestUsersList(const QString& cursor, bool huddlesOnly = false);
    void requestTeamEmojis();

    // request presence supscriptions. Rate limited
    void requestPresence(const QString& userId);
    void requestPresence(const QStringList& userIds);

    void requestUserInfo(SlackUser* user);
    void requestUserInfoById(const QString& userId);
    void updateUserInfo(SlackUser* user);
    void updateUserProfile(const QVariantMap &profileFields);
    void updateUserStatus(const QString &statusText, const QString &statusEmoji, qint64 expiration = 0);
    void requestUserPreferences();
    void setUserPreference(const QString &key, const QVariant &value);
    void updateUserAvatar(const QString &filePath, int cropSide = 0, int cropX = 0, int cropY = 0);
    void setPresence(bool isAway);
    void setDnD(int minutes);
    void cancelDnD();

    QString userName(const QString &userId);
    QString lastChannel();
    void setSaveOnDestroy(bool save) { m_saveOnDestroy = save; }
    bool isOnline() const;
    bool isDevice() const;
    void onFetchMoreSearchData(const QString& query, int page);
    void parseUserDndChange(const QJsonObject &message);
    SlackTeamClient::ClientStatus getStatus() const;
    void sendUserTyping(const QString& channelId, const QString& threadTs);
    void requestSharedFiles(int page, const QString &channelId = QString(), const QString &userId = QString());
    void requestSharedFileInfo(const QString &fileId);
    void requestChannelsInfo(const QString &channelId);
    void requestClientCounts();
    void requestUserGroupDetails(const QString &userGroupId, bool refreshGroups,
                                 const QStringList &missingChannelIds);

private slots:
    void handleStartReply();
    void handleTestLoginReply();
    void handleLoadMessagesReply();
    void handleCommonReply();
    void handlePostFile();
    void handleCreateChatReply();
    void handleNetworkReachabilityChanged(QNetworkInformation::Reachability reachability);
    void handleStreamStart();
    void handleStreamEnd();

    /**
     * @brief handleStreamMessage
     * @param message Json object with message body
     *
     * Handles all RTM messages for Slack Team
     */
    void handleStreamMessage(const QJsonObject& message);
    void reconnectClient(bool force = false);
    void handleTeamInfoReply();
    void handleTeamEmojisReply();
    void handleSearchMessagesReply();
    void handleConversationsListReply();
    void handleUsersListReply();
    void handleConversationMembersReply();
    void handleConversationInfoReply();
    void handleUsersInfoReply();
    void handleDnDInfoReply();

    void createChannelIfNeeded(const QJsonObject &channel);
    void handleTeamFilesReply();
    void handleChannelsInfoReply();
    void handleClientCountsReply();

    void doPresenceRequest();
private:
    QString activeWindow;

    void applyAuthHeaders(QNetworkRequest &request) const;
    QNetworkReply *executePost(const QString& method, const QMap<QString, QString> &data);
    QNetworkReply *executePostWithFile(const QString& method, const QMap<QString, QString> &,
                                       QFile *file, const QString &fileFormData = QString());
    QNetworkReply *executePost(const QString &method, const QByteArray &data);
    QNetworkReply *executeGet(const QString& method, const QMap<QString,
                              QString>& params = QMap<QString, QString>(),
                              const QVariant &attribute = QVariant());

    bool isOk(const QNetworkReply *reply);
    bool isError(QJsonObject &data);
    void loadConversationStars(const QString &cursor = {});
    void applyConversationStar(const QString &id, bool starred);
    void publishConversationStars();
    QSet<QString> m_conversationStars;
    QSet<QString> m_loadingStars;
    QHash<QString, bool> m_starChanges;
    quint64 m_starGeneration = 0;
    bool m_loadingStarList = false;
    void requestUserGroups();
    quint64 m_userGroupRequest = 0;
    QJsonObject getResult(QNetworkReply *reply);

    void applyHuddle(const QJsonObject &room, const QString &channel, const QString &timestamp);
    void discoverHuddle(const QJsonObject &profile);
    mutable QMutex m_huddleMutex;
    QMap<QString, QVariantMap> m_huddles;
    QHash<QString, QString> m_huddleEventTimes;
    QSet<QString> m_pendingHuddles;
    int m_huddleGeneration = 0;

    void parseMessageUpdate(const QJsonObject& message);
    void parseReactionUpdate(const QJsonObject& message);
    void parseChannelMarkUpdate(const QJsonObject& message);
    void parseBadgeCountsUpdate(const QJsonObject& message);
    void parseActivityUpdate(const QJsonObject& message);
    void parseThreadStateUpdate(const QJsonObject& message);
    void parsePresenceChange(const QJsonObject& message);
    void parseNotification(const QJsonObject& message);


    QString historyMethod(const ChatsModel::ChatType type);
    QString markMethod(ChatsModel::ChatType type);
    void addTeamEmoji(const QString &name, const QString &url);
    void requestDnDInfo(const QString &userId);
    void scheduleReconnect();

private:
    QPointer<QNetworkAccessManager> networkAccessManager;
    QPointer<SlackConfig> config;
    QPointer<SlackStream> stream;
    QPointer<QTimer> reconnectTimer;
    int m_reconnectAttempt { 0 };

    bool m_networkAccessible { true };

    TeamInfo m_teamInfo;
    std::atomic<ClientStates> m_state { ClientStates::UNINITIALIZED };
    std::atomic<ClientStatus> m_status { ClientStatus::UNDEFINED };
    QObject *m_spawner { nullptr };

    static const QMap<QString, QString> kSlackErrors;
    QTimer m_presenceRequestTimer;
    QSet<QString> m_presenceRequestIds;
    QSet<QString> m_fetchedChannelDetails;
    QSet<QString> m_loadingMessages;
    bool m_browseableChannelsLoaded { false };
    bool m_saveOnDestroy { true };
};

QML_DECLARE_TYPE(SlackTeamClient)
