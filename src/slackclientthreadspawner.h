#pragma once

#include <QThread>
#include <QMutex>
#include "slackclient.h"
#include "slackoauthmanager.h"
#include "QQmlObjectListModel.h"
#include "networkaccessmanager.h"

class ThreadExecutor;
class SearchMessagesModel;

class SlackClientThreadSpawner : public QThread
{
    Q_OBJECT

    Q_PROPERTY(bool isDevice READ isDevice CONSTANT)
    Q_PROPERTY(bool isOnline READ isOnline NOTIFY onlineChanged)
    Q_PROPERTY(QString lastTeam READ lastTeam WRITE setLastTeam NOTIFY lastTeamChanged)
    Q_PROPERTY(QDateTime buildTime MEMBER m_buildTime CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QStringList searchHistory READ searchHistory NOTIFY searchHistoryChanged)
    Q_PROPERTY(int searchScope READ searchScope WRITE setSearchScope NOTIFY searchScopeChanged)
    Q_PROPERTY(MessageListModel *searchResultsModel READ searchResultsModel CONSTANT)

public:
    enum SearchScope {
        CurrentWorkspace = 0,
        AllWorkspaces = 1,
        CurrentChannel = 2,
        DirectMessages = 3
    };
    Q_ENUM(SearchScope)

    explicit SlackClientThreadSpawner(QObject *parent = nullptr);
    virtual ~SlackClientThreadSpawner();

    QString lastTeam() const;
    bool isOnline();
    QStringList searchHistory() const;
    int searchScope() const;
    void setSearchScope(int scope);
    MessageListModel *searchResultsModel() const;
    Q_INVOKABLE void removeSearchHistoryItem(const QString &query);
    Q_INVOKABLE void clearSearchHistory();

    Q_INVOKABLE SlackTeamClient *slackClient(const QString& teamId);
    Q_INVOKABLE SlackUser *selfUser(const QString& teamId);
    Q_INVOKABLE UsersModel *usersModel(const QString& teamId);
    Q_INVOKABLE ChatsModel *chatsModel(const QString& teamId);
    Q_INVOKABLE SlackTeamClient::ClientStatus slackClientStatus(const QString& teamId);
    Q_INVOKABLE QQmlObjectListModel<TeamInfo>* teamsModel();
    Q_INVOKABLE MessageListModel *getSearchMessages(const QString &teamId);
    Q_INVOKABLE FilesSharesModel *getFilesSharesModel(const QString &teamId);
    Q_INVOKABLE void reconnectClient();
    Q_INVOKABLE QStringList recentReactions(const QString &teamId, const QString &channelId) const;
    Q_INVOKABLE QVariantList activeHuddles(const QString &teamId);
    Q_INVOKABLE Chat *getChannel(const QString& teamId, const QString& channelId);
    Q_INVOKABLE void openChannelMention(const QString &teamId, const QString &channelId);
    Q_INVOKABLE QVariantMap userGroupDetails(const QString &teamId, const QString &userGroupId);
    Q_INVOKABLE void requestUserGroupDetails(const QString &teamId, const QString &userGroupId);
    Q_INVOKABLE QString teamDomain(const QString &teamId);
    Q_INVOKABLE QVariantMap userPreferences(const QString &teamId) const;
    Q_INVOKABLE void requestUserPreferences(const QString &teamId);
    Q_INVOKABLE void setUserPreference(const QString &teamId, const QString &key, const QVariant &value);
    Q_INVOKABLE void openSearchResult(const QString &teamId, const QString &channelId,
                                      const QString &messageTs, const QString &threadTs = QString());
    Q_INVOKABLE void loadMessagesAround(const QString &teamId, const QString &channelId, const QString &targetTs);
    Q_INVOKABLE void dumpChannel(const QString& teamId, const QString& channelId);
    Q_INVOKABLE QString resourceForFileType(const QString& fileType, const QString& fileName);
    Q_INVOKABLE SlackOAuthManager *oauthManager() const { return m_oauthManager; }

    QString version() const;
    Q_INVOKABLE void openMessageInSlack(const QString &teamId, const QString &channelId, const QString &ts);
    Q_INVOKABLE bool openExternalUrl(const QString &url) const;
    Q_INVOKABLE QString sanitizeFilename(const QString &name) const;

signals:
    void recentReactionsChanged(const QString &teamId, const QString &channelId, const QStringList &names);
    void huddlesChanged(const QString &teamId);
    void attachmentVideoReady(QObject *player, const QUrl &source, const QString &error);
    void desktopNotification(const QString &teamId, const QString &channelId, const QString &title, const QString &body);
    void threadStarted();

    //signals from thread
    void testConnectionFail(const QString& teamId);
    void testLoginSuccess(QString userId, const QString& teamId, QString team);
    void testLoginFail(const QString& teamId);

    void accessTokenSuccess(QString userId, const QString& teamId, QString team);
    void accessTokenFail(const QString& teamId);

    void loadMessagesSuccess(const QString& teamId, QString channelId);
    void loadMessagesFail(const QString& teamId);

    void initFail(const QString& teamId, const QString &why);
    void initSuccess(const QString& teamId);

    void reconnectFail(const QString& teamId);
    void reconnectAccessTokenFail(const QString& teamId);

    void messageReceived(const QString& teamId, QVariantMap message);
    void messageUpdated(const QString& teamId, QVariantMap message);
    void channelCountersUpdated(const QString& teamId, const QString& channelId, int unreadMessages, int unreadPersonalMessages);
    void badgeCountsUpdated(const QString& teamId, int unreadActivity, int unreadMentions);
    void channelOpenRequested(const QString &teamId, Chat *channel);
    void messageJumpRequested(const QString &teamId, Chat *channel, const QString &messageTs, const QString &threadTs);
    void channelJoined(const QString& teamId, const QString& channelId);
    void channelLeft(const QString& teamId, const QString& channelId);

    void postFileSuccess(const QString& teamId);
    void postFileFail(const QString& teamId);

    void networkOff(const QString& teamId);
    void networkOn(const QString& teamId);

    void reconnecting(const QString& teamId);
    void disconnected(const QString& teamId);
    void connected(const QString& teamId);
    void lastChannelChanged(const QString& teamId);
    void lastTeamChanged(QString lastTeam);
    void teamLeft(const QString& teamId);
    void onlineChanged(bool isOnline);
    void searchResultsReady(const QString& query, int page, int pages, const QString &teamId,
                            int scope, int totalCount, bool stillLoading);
    void searchHistoryChanged();
    void searchScopeChanged();
    void workspaceSwitchRequested(const QString &teamId);
    void userGroupDetailsLoaded(const QString &teamId, const QString &userGroupId);
    void userPreferencesChanged(const QString &teamId, const QVariantMap &prefs, bool syncedFromSlack);
    void userTyping(const QString& teamId, const QString& channelId, const QString& userName, const QString& threadTs);

    void chatsModelChanged(const QString& teamId, ChatsModel* chatsModel);
    void usersModelChanged(const QString& teamId, UsersModel* usersModel);
    void searchStarted();
    void error(const QJsonObject& err);

public slots:
    // Slack OAuth2 & Workspace Domain Session login procedure
    void startOAuthLogin(const QString &workspaceDomain = QString());
    void signInWithSessionToken(const QString &token,
                                const QString &sessionCookie = QString(),
                                const QString &workspaceDomain = QString());
    void cancelOAuthLogin();
    bool handleOAuthRedirectUrl(const QUrl &url);

    void startClient(const QString& teamId);
    void testLogin(const QString& teamId);

    void setActiveWindow(const QString& teamId, const QString &windowId);

    QStringList getNickSuggestions(const QString& teamId, const QString &currentText, const int cursorPosition);

    bool isDevice() const;
    QString lastChannel(const QString& teamId);

    QString userName(const QString& teamId, const QString &userId);
    bool handleAccessTokenReply(const QJsonObject &bootData);

    //channels
    void createChat(const QString& teamId, const QString &channelName, bool isPrivate);
    void markChannel(const QString& teamId, ChatsModel::ChatType type, const QString& channelId, quint64 time = 0);
    void setConversationStar(const QString &teamId, const QString &id, bool starred);
    void joinChannel(const QString& teamId, const QString& channelId);
    void leaveChannel(const QString& teamId, const QString& channelId);
    void archiveChannel(const QString& teamId, const QString& channelId);
    void leaveGroup(const QString& teamId, const QString& groupId);
    QString getChannelName(const QString& teamId, const QString& channelId);
    int getTotalUnread(const QString& teamId, ChatsModel::ChatType type, bool personal);
    Chat* getGeneralChannel(const QString& teamId);

    //messages
    void searchMessages(const QString& teamId, const QString& searchString, int page = 1);
    void searchMessagesWithScope(const QString& teamId, const QString& searchString,
                                 int scope, const QString& channelId = QString());
    void loadMessages(const QString& teamId, const QString& channelId);
    void loadBrowseableChannels(const QString& teamId);
    void postMessage(const QString& teamId, const QString& channelId, const QString& content,
                     const QString &thread_ts = "", const QString &blocksJson = "",
                     const QString &accentColor = "");
    void updateMessage(const QString& teamId, const QString& channelId, const QString& content,
                       const QString& slackTs, const QString &blocksJson = "");
    void deleteMessage(const QString& teamId, const QString& channelId, const QString& slackTs);
    void postFile(const QString& teamId, const QString& channelId, const QString& filePath,
                  const QString& title, const QString& comment, const QString &threadTs = "");
    void deleteReaction(const QString& teamId, const QString& channelId, const QString& ts, const QString& reaction);
    void addReaction(const QString& teamId, const QString& channelId,
                     const QString& ts, const QString& reaction);

    //from slack thread to main thread
    void onMessageReceived(Message* message);
    void onMessageUpdated(Message* message, bool replace = true);
    void onMessageDeleted(const QString& channelId, quint64 ts);
    void onChannelUpdated(Chat *chat);
    void onChannelJoined(Chat *chat);
    void onChannelLeft(const QString &channelId);
    void onSearchMessagesReceived(const QJsonArray &messages, int total, const QString &query,
                                  int page, int pages, quint64 generation);

    //chats
    void openChat(const QString& teamId, const QStringList &userIds, const QString &channelId = QString());
    void closeChat(const QString& teamId, const QString& chatId);

    //teams
    void onTeamInfoChanged(const QString& teamId);
    void connectToTeam(const QString& teamId,
                       const QString &accessToken = QString(""),
                       const QString &sessionCookie = QString(""));
    void leaveTeam(const QString& teamId);
    void setLastTeam(const QString& lastTeam);
    void appendTeam(const QString& teamId);

    void onOnlineChanged(const QString& teamId);

    QString setMediaSource(QObject *mediaPlayer, const QString& teamId, const QString& url);
    QString teamToken(const QString& teamId);

    void onUsersDataChanged(const QList<QPointer<SlackUser> > &users, bool last);
    void onConversationsDataChanged(const QList<Chat *> &chats, bool last);
    void onConversationMembersChanged(const QString &channelId, const QStringList& members, bool last);
    void onUsersPresenceChanged(const QStringList &users, const QString &presence,
                                const QDateTime& snoozeEnds = QDateTime());
    void onMessagesReceived(const QString &channelId, const QList<Message *> &messages, bool hasMore, const QString &threadTs);

    void sendUserTyping(const QString& teamId, const QString& channelId, const QString& threadTs);
    void updateUserInfo(const QString& teamId, SlackUser *user);
    void updateUserProfile(const QString &teamId, const QVariantMap &profileFields);
    void updateUserStatus(const QString &teamId, const QString &statusText,
                          const QString &statusEmoji, qint64 expiration = 0);
    void updateUserAvatar(const QString& teamId, const QString &filePath, int cropSide = 0, int cropX = 0, int cropY = 0);

    void setPresence(const QString& teamId, bool isAway);
    void setDnD(const QString& teamId, int minutes);
    void cancelDnD(const QString& teamId);
    void onFileSharesReceived(const QList<FileShare*>& shares, int total, int page, int pages);
    void deleteFile(const QString& teamId, const QString& fileId);
    void clearSettingsAndRestartApp(bool clear);
    void showError(const QString& errorDomain, const QString& errorMessage,
                   const QString& errorDetails = "", int timeout = 0);

protected:
    void run() override;

private slots:
    void onUserPreferencesLoaded(const QString &teamId, const QVariantMap &prefs, bool syncedFromSlack);
    void onOAuthAuthenticated(const QString &userId,
                              const QString &teamId,
                              const QString &teamName,
                              const QString &accessToken,
                              const QString &sessionCookie,
                              const QString &refreshToken,
                              const QDateTime &expiresAt);

private:
    void rememberReaction(const QString &teamId, const QString &channelId, const QString &name, quint64 eventTime);
    SlackTeamClient *createNewClientInstance(const QString &teamId,
                                             const QString &accessToken = QString(""),
                                             const QString &sessionCookie = QString(""));
    bool checkForPersonal(const QString &msg, SlackUser *selfUser);
    void recordSearchHistory(const QString &query);
    QString buildScopedQuery(const QString &teamId, const QString &rawQuery,
                             SearchScope scope, const QString &channelId) const;

private:
    QQmlObjectListModel<TeamInfo> m_teamsModel;
    mutable QMutex m_teamsMutex;
    QMap<QString, SlackTeamClient*> m_knownTeams;
    QString m_lastTeam;
    bool m_isOnline { false };
    QDateTime m_buildTime;
    ThreadExecutor* m_threadExecutor {nullptr};
    QSettings m_settings;
    QDir m_fileTypesResDir;
    QHash<QString, QString> m_fileTypesCache;
    NetworkAccessManager m_qnam;
    SlackOAuthManager *m_oauthManager { nullptr };
    struct PendingJump {
        QString messageTs;
        QString threadTs;
    };
    QHash<QString, PendingJump> m_pendingJumps;
    QStringList m_searchHistory;
    int m_searchScope { CurrentWorkspace };
    SearchMessagesModel *m_searchResultsModel { nullptr };
    quint64 m_searchGeneration { 0 };
    int m_pendingSearchResponses { 0 };
    int m_activeSearchTotal { 0 };
    int m_activeSearchScope { CurrentWorkspace };
    QString m_activeSearchDisplayQuery;
    QString m_activeSearchTeamId;
    QString m_activeScopedQuery;
    mutable QHash<QString, QVariantMap> m_userPrefs;
    QSet<QString> m_userPrefsSynced;
};

template<typename Callable>
void executeInLoop(Callable &&callable, QObject *object = QCoreApplication::instance())
{
    if (QThread *thread = qobject_cast<QThread *>(object))
        object = QAbstractEventDispatcher::instance(thread);

    QMetaObject::invokeMethod(object, std::forward<Callable>(callable));
    //example:
    //       executeInLoop([&] { clangPchManagerServer.setProgress(progress, total); });
}

class ThreadExecutor: public QObject {
    Q_OBJECT

public:
    explicit ThreadExecutor(SlackClientThreadSpawner* threadSpawner, QObject *parent = nullptr) :
        QObject(parent), m_threadSpawner(threadSpawner) {}
     ~ThreadExecutor() override = default;

public slots:
    void connectToTeam(const QString& teamId,
                       const QString &accessToken = QString(""),
                       const QString &sessionCookie = QString(""));
private:
    SlackClientThreadSpawner* m_threadSpawner {nullptr};
};

