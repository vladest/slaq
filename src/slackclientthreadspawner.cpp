#include <QLoggingCategory>
#include <QRegularExpression>
#include <algorithm>
#include <QtMultimedia/QMediaPlayer>
#include <QDesktopServices>
#include <QTemporaryFile>

#include "slackclientthreadspawner.h"
#include "navigationstate.h"
#include "slacksecurity.h"
#include "teaminfo.h"
#include "searchmessagesmodel.h"
#include "debugblock.h"

Q_STATIC_LOGGING_CATEGORY(lcSlackClientThreadSpawner, "slaq.SlackClientThreadSpawner")

SlackClientThreadSpawner::SlackClientThreadSpawner(QObject *parent) :
    QThread(parent)
{
    QSettings settings;
    m_lastTeam = settings.value(QStringLiteral("LastTeam")).toString();
    m_buildTime.setDate(QDate::fromString(QString(__DATE__).simplified(), "MMM d yyyy"));
    m_buildTime.setTime(QTime::fromString(QString(__TIME__), "hh:mm:ss"));
    m_fileTypesResDir = QDir(":/icons/filetypes/");
    for (const QFileInfo &ftFile : m_fileTypesResDir.entryInfoList(QDir::Files)) {
        m_fileTypesCache.insert(ftFile.baseName().toLower(),
                                QStringLiteral("qrc:/icons/filetypes/") + ftFile.fileName());
    }
    m_oauthManager = new SlackOAuthManager(&m_qnam, this);
    m_qnam.setTransferTimeout(15000);
    connect(m_oauthManager, &SlackOAuthManager::authenticated,
            this, &SlackClientThreadSpawner::onOAuthAuthenticated);
    connect(m_oauthManager, &SlackOAuthManager::authenticationFailed,
            this, [this](const QString &title, const QString &message, const QString &details) {
        showError(title, message, details);
        emit accessTokenFail(QString());
    });
    m_searchHistory = SlackConfig::instance()->searchHistory();
    m_searchResultsModel = new SearchMessagesModel(this, nullptr, QStringLiteral("SEARCH"));
    QQmlEngine::setObjectOwnership(m_searchResultsModel, QQmlEngine::CppOwnership);
    connect(m_searchResultsModel, &SearchMessagesModel::fetchMoreData,
            this, [this](const QString &query, int page) {
        if (m_activeSearchScope == AllWorkspaces) {
            return;
        }
        SlackTeamClient *client = slackClient(m_activeSearchTeamId);
        if (client == nullptr) {
            return;
        }
        QMetaObject::invokeMethod(client, "searchMessages", Qt::QueuedConnection,
                                  Q_ARG(QString, query),
                                  Q_ARG(int, page),
                                  Q_ARG(quint64, m_searchGeneration));
    });
    qCDebug(lcSlackClientThreadSpawner) << "build time" << m_buildTime;
}

SlackClientThreadSpawner::~SlackClientThreadSpawner()
{
    if (isRunning()) {
        quit();
        wait(3000);
    }
}

SlackTeamClient *SlackClientThreadSpawner::slackClient(const QString &teamId) {
    QMutexLocker lock(&m_teamsMutex);
    return m_knownTeams.value(teamId, nullptr);
}

SlackUser *SlackClientThreadSpawner::selfUser(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return nullptr;
    }
    return _slackClient->teamInfo()->selfUser();
}

UsersModel *SlackClientThreadSpawner::usersModel(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return nullptr;
    }
    return _slackClient->teamInfo()->users();
}

ChatsModel *SlackClientThreadSpawner::chatsModel(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return nullptr;
    }
    return _slackClient->teamInfo()->chats();
}

SlackTeamClient::ClientStatus SlackClientThreadSpawner::slackClientStatus(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return SlackTeamClient::UNDEFINED;
    }
    return _slackClient->getStatus();
}

QQmlObjectListModel<TeamInfo> *SlackClientThreadSpawner::teamsModel()
{
    return &m_teamsModel;
}

QString SlackClientThreadSpawner::lastTeam() const
{
    return m_lastTeam;
}

QStringList SlackClientThreadSpawner::searchHistory() const
{
    return m_searchHistory;
}

int SlackClientThreadSpawner::searchScope() const
{
    return m_searchScope;
}

void SlackClientThreadSpawner::setSearchScope(int scope)
{
    if (scope < CurrentWorkspace || scope > DirectMessages) {
        scope = CurrentWorkspace;
    }
    if (m_searchScope == scope) {
        return;
    }
    m_searchScope = scope;
    emit searchScopeChanged();
}

MessageListModel *SlackClientThreadSpawner::searchResultsModel() const
{
    return m_searchResultsModel;
}

void SlackClientThreadSpawner::recordSearchHistory(const QString &query)
{
    const QString cleaned = query.trimmed();
    if (cleaned.isEmpty()) {
        return;
    }
    for (int i = m_searchHistory.size() - 1; i >= 0; --i) {
        if (m_searchHistory.at(i).compare(cleaned, Qt::CaseInsensitive) == 0) {
            m_searchHistory.removeAt(i);
        }
    }
    m_searchHistory.prepend(cleaned);
    constexpr int kMaxSearchHistory = 20;
    while (m_searchHistory.size() > kMaxSearchHistory) {
        m_searchHistory.removeLast();
    }
    SlackConfig::instance()->setSearchHistory(m_searchHistory);
    emit searchHistoryChanged();
}

void SlackClientThreadSpawner::removeSearchHistoryItem(const QString &query)
{
    if (m_searchHistory.removeAll(query) > 0) {
        SlackConfig::instance()->setSearchHistory(m_searchHistory);
        emit searchHistoryChanged();
    }
}

void SlackClientThreadSpawner::clearSearchHistory()
{
    if (m_searchHistory.isEmpty()) {
        return;
    }
    m_searchHistory.clear();
    SlackConfig::instance()->setSearchHistory(m_searchHistory);
    emit searchHistoryChanged();
}

QString SlackClientThreadSpawner::buildScopedQuery(const QString &teamId, const QString &rawQuery,
                                                   SearchScope scope, const QString &channelId) const
{
    const QString trimmed = rawQuery.trimmed();
    if (trimmed.isEmpty()) {
        return trimmed;
    }
    if (scope == CurrentChannel && !channelId.isEmpty()) {
        static const QRegularExpression hasInModifier(QStringLiteral("(?:^|\\s)in:"),
                                                      QRegularExpression::CaseInsensitiveOption);
        if (!hasInModifier.match(trimmed).hasMatch()) {
            SlackTeamClient *client = nullptr;
            {
                QMutexLocker lock(&m_teamsMutex);
                client = m_knownTeams.value(teamId, nullptr);
            }
            Chat *chat = client ? client->getChannel(channelId) : nullptr;
            if (chat != nullptr && chat->type == ChatsModel::Conversation && !chat->user.isEmpty()) {
                return trimmed + QStringLiteral(" in:<@") + chat->user + QLatin1Char('>');
            }
            return trimmed + QStringLiteral(" in:<#") + channelId + QLatin1Char('>');
        }
    } else if (scope == DirectMessages) {
        static const QRegularExpression hasDmModifier(QStringLiteral("(?:^|\\s)is:dm(?:\\s|$)"),
                                                      QRegularExpression::CaseInsensitiveOption);
        if (!hasDmModifier.match(trimmed).hasMatch()) {
            return trimmed + QStringLiteral(" is:dm");
        }
    }
    return trimmed;
}

bool SlackClientThreadSpawner::isOnline()
{
    return slackClient(m_lastTeam) ? slackClient(m_lastTeam)->isOnline() : false;
}

void SlackClientThreadSpawner::startClient(const QString& teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "startClient", Qt::QueuedConnection);
}

void SlackClientThreadSpawner::testLogin(const QString& teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "testLogin", Qt::QueuedConnection);
}

void SlackClientThreadSpawner::setActiveWindow(const QString& teamId, const QString &windowId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "setActiveWindow", Qt::QueuedConnection,
                              Q_ARG(QString, windowId));
}


void SlackClientThreadSpawner::searchMessages(const QString &teamId, const QString &searchString, int page)
{
    Q_UNUSED(page);
    searchMessagesWithScope(teamId, searchString, m_searchScope, NavigationState::instance().currentChannelId());
}

void SlackClientThreadSpawner::searchMessagesWithScope(const QString &teamId, const QString &searchString,
                                                       int scope, const QString &channelId)
{
    const QString trimmed = searchString.trimmed();
    if (trimmed.isEmpty() || m_searchResultsModel == nullptr) {
        return;
    }

    int effectiveScope = (scope >= CurrentWorkspace && scope <= DirectMessages) ? scope : CurrentWorkspace;
    if (effectiveScope == CurrentChannel && channelId.isEmpty()) {
        effectiveScope = CurrentWorkspace;
    }
    setSearchScope(effectiveScope);
    recordSearchHistory(trimmed);

    ++m_searchGeneration;
    m_searchResultsModel->setSearchQuery(QString());
    m_searchResultsModel->clear();
    m_activeSearchDisplayQuery = trimmed;
    m_activeSearchScope = effectiveScope;
    m_activeSearchTotal = 0;
    m_activeSearchTeamId = teamId;

    if (effectiveScope == AllWorkspaces) {
        QList<SlackTeamClient *> clients;
        {
            QMutexLocker lock(&m_teamsMutex);
            for (SlackTeamClient *client : m_knownTeams.values()) {
                if (client != nullptr && !client->teamInfo()->teamToken().isEmpty()) {
                    clients.append(client);
                }
            }
        }
        if (clients.isEmpty()) {
            return;
        }
        m_searchResultsModel->setPaginationEnabled(false);
        m_searchResultsModel->setSearchQuery(trimmed);
        m_activeScopedQuery = trimmed;
        m_pendingSearchResponses = clients.size();
        emit searchStarted();
        for (SlackTeamClient *client : clients) {
            QMetaObject::invokeMethod(client, "searchMessages", Qt::QueuedConnection,
                                      Q_ARG(QString, trimmed),
                                      Q_ARG(int, 1),
                                      Q_ARG(quint64, m_searchGeneration));
        }
        return;
    }

    SlackTeamClient *_slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    const QString scopedQuery = buildScopedQuery(teamId, trimmed, static_cast<SearchScope>(effectiveScope), channelId);
    m_searchResultsModel->setPaginationEnabled(true);
    m_searchResultsModel->setSearchQuery(scopedQuery);
    m_activeScopedQuery = scopedQuery;
    m_pendingSearchResponses = 1;
    emit searchStarted();
    QMetaObject::invokeMethod(_slackClient, "searchMessages", Qt::QueuedConnection,
                              Q_ARG(QString, scopedQuery),
                              Q_ARG(int, 1),
                              Q_ARG(quint64, m_searchGeneration));
}

QStringList SlackClientThreadSpawner::getNickSuggestions(const QString& teamId, const QString &currentText, const int cursorPosition)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return {};
    }
    return _slackClient->getNickSuggestions(currentText, cursorPosition);
}

void SlackClientThreadSpawner::loadMessages(const QString& teamId, const QString &channelId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "loadMessages", Qt::QueuedConnection,
                              Q_ARG(QString, channelId));
}

void SlackClientThreadSpawner::loadBrowseableChannels(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "loadBrowseableChannels", Qt::QueuedConnection);
}

bool SlackClientThreadSpawner::isDevice() const
{
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    return true;
#else
    return false;
#endif
}

QString SlackClientThreadSpawner::lastChannel(const QString& teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return {};
    }
    return _slackClient->lastChannel();
}

QString SlackClientThreadSpawner::userName(const QString& teamId, const QString &userId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return {};
    }
    return _slackClient->userName(userId);
}

bool SlackClientThreadSpawner::handleAccessTokenReply(const QJsonObject &bootData)
{
    //qDebug().noquote() << "boot data:" <<QJsonDocument(bootData).toJson() << QThread::currentThread();
    QString _accessToken = bootData[QStringLiteral("api_token")].toString();
    if (_accessToken.isEmpty()) {
        qCWarning(lcSlackClientThreadSpawner) << "Missing access token";
        return false;
    }

    QString _teamId = bootData[QStringLiteral("team_id")].toString();
    if (_teamId.isEmpty()) {
        qCWarning(lcSlackClientThreadSpawner) << "Missing team id";
        return false;
    }
#if 0
    {
        QFile f(_teamId + "_boot.json");
        f.open(QFile::WriteOnly);
        f.write(QJsonDocument(bootData).toJson());
        f.close();
    }
#endif
    QString _userId = bootData[QStringLiteral("user_id")].toString();
    if (_userId.isEmpty()) {
        qCWarning(lcSlackClientThreadSpawner) << "Missing user id";
        return false;
    }

    QString _teamName = bootData[QStringLiteral("team_url")].toString();
    if (_teamName.isEmpty()) {
        qCWarning(lcSlackClientThreadSpawner) << "Missing team name";
        return false;
    }

    qCDebug(lcSlackClientThreadSpawner) << "Access token success" << _userId << _teamId << _teamName;

    setLastTeam(_teamId);
    QMetaObject::invokeMethod(m_threadExecutor, "connectToTeam", Qt::QueuedConnection,
                              Q_ARG(QString, _teamId),
                              Q_ARG(QString, _accessToken));
    return true;
}

void SlackClientThreadSpawner::createChat(const QString &teamId, const QString &channelName, bool isPrivate)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "createChat", Qt::QueuedConnection,
                              Q_ARG(QString, channelName),
                              Q_ARG(bool, isPrivate));
}

void SlackClientThreadSpawner::markChannel(const QString& teamId, ChatsModel::ChatType type, const QString &channelId, quint64 time)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "markChannel", Qt::QueuedConnection,
                              Q_ARG(ChatsModel::ChatType, type),
                              Q_ARG(QString, channelId),
                              Q_ARG(quint64, time));
}

void SlackClientThreadSpawner::setConversationStar(const QString &teamId, const QString &id, bool starred)
{
    if (auto *client = slackClient(teamId))
        QMetaObject::invokeMethod(client, [client, id, starred] { client->setConversationStar(id, starred); },
                                  Qt::QueuedConnection);
}

void SlackClientThreadSpawner::joinChannel(const QString& teamId, const QString &channelId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "joinChannel", Qt::QueuedConnection,
                              Q_ARG(QString, channelId));
}

void SlackClientThreadSpawner::leaveChannel(const QString& teamId, const QString &channelId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "leaveChannel", Qt::QueuedConnection,
                              Q_ARG(QString, channelId));
}

void SlackClientThreadSpawner::archiveChannel(const QString &teamId, const QString &channelId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "archiveChannel", Qt::QueuedConnection,
                              Q_ARG(QString, channelId));
}

void SlackClientThreadSpawner::leaveGroup(const QString& teamId, const QString &groupId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "leaveGroup", Qt::QueuedConnection,
                              Q_ARG(QString, groupId));
}

QString SlackClientThreadSpawner::getChannelName(const QString &teamId, const QString &channelId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return {};
    }
    return _slackClient->getChannelName(channelId);
}

QVariantList SlackClientThreadSpawner::activeHuddles(const QString &teamId)
{
    auto *client = slackClient(teamId);
    return client ? client->activeHuddles() : QVariantList{};
}

Chat* SlackClientThreadSpawner::getChannel(const QString &teamId, const QString &channelId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return nullptr;
    }
    return _slackClient->getChannel(channelId);
}

void SlackClientThreadSpawner::openChannelMention(const QString &teamId, const QString &channelId)
{
    if (Chat *channel = getChannel(teamId, channelId))
        emit channelOpenRequested(teamId, channel);
    else
        joinChannel(teamId, channelId);
}

QVariantMap SlackClientThreadSpawner::userGroupDetails(const QString &teamId, const QString &userGroupId)
{
    ChatsModel *chats = chatsModel(teamId);
    if (chats == nullptr || userGroupId.isEmpty()) {
        return {};
    }
    return chats->userGroupDetails(userGroupId);
}

void SlackClientThreadSpawner::requestUserGroupDetails(const QString &teamId, const QString &userGroupId)
{
    SlackTeamClient *client = slackClient(teamId);
    ChatsModel *chats = chatsModel(teamId);
    if (client == nullptr || chats == nullptr || userGroupId.isEmpty()) {
        emit userGroupDetailsLoaded(teamId, userGroupId);
        return;
    }
    const bool refreshGroups = !chats->hasUserGroup(userGroupId);
    QStringList missingChannelIds;
    for (const QString &cid : chats->userGroupChannelIds(userGroupId)) {
        if (!chats->hasChannel(cid) && !chats->hasUserGroupChannelMeta(cid)) {
            missingChannelIds.append(cid);
        }
    }
    QMetaObject::invokeMethod(client, "requestUserGroupDetails", Qt::QueuedConnection,
                              Q_ARG(QString, userGroupId),
                              Q_ARG(bool, refreshGroups),
                              Q_ARG(QStringList, missingChannelIds));
}

QString SlackClientThreadSpawner::teamDomain(const QString &teamId)
{
    SlackTeamClient *client = slackClient(teamId);
    return (client && client->teamInfo()) ? client->teamInfo()->domain() : QString();
}

QVariantMap SlackClientThreadSpawner::userPreferences(const QString &teamId) const
{
    if (teamId.isEmpty()) {
        return {};
    }
    if (!m_userPrefs.contains(teamId)) {
        QVariantMap stored;
        QSettings settings;
        settings.beginGroup(teamId);
        settings.beginGroup(QStringLiteral("userPrefs"));
        for (const QString &key : settings.childKeys()) {
            stored.insert(key, settings.value(key));
        }
        settings.endGroup();
        settings.endGroup();
        m_userPrefs.insert(teamId, stored);
    }
    return m_userPrefs.value(teamId);
}

void SlackClientThreadSpawner::requestUserPreferences(const QString &teamId)
{
    SlackTeamClient *client = slackClient(teamId);
    if (client == nullptr) {
        emit userPreferencesChanged(teamId, userPreferences(teamId), false);
        return;
    }
    QMetaObject::invokeMethod(client, "requestUserPreferences", Qt::QueuedConnection);
}

void SlackClientThreadSpawner::setUserPreference(const QString &teamId, const QString &key, const QVariant &value)
{
    if (teamId.isEmpty() || key.isEmpty()) {
        return;
    }
    QVariantMap current = userPreferences(teamId);
    current.insert(key, value);
    m_userPrefs.insert(teamId, current);

    QSettings settings;
    settings.beginGroup(teamId);
    settings.beginGroup(QStringLiteral("userPrefs"));
    settings.setValue(key, value);
    settings.endGroup();
    settings.endGroup();

    emit userPreferencesChanged(teamId, current, m_userPrefsSynced.contains(teamId));

    if (SlackTeamClient *client = slackClient(teamId)) {
        QMetaObject::invokeMethod(client, "setUserPreference", Qt::QueuedConnection,
                                  Q_ARG(QString, key),
                                  Q_ARG(QVariant, value));
    }
}

void SlackClientThreadSpawner::onUserPreferencesLoaded(const QString &teamId, const QVariantMap &prefs, bool syncedFromSlack)
{
    if (teamId.isEmpty()) {
        return;
    }
    QVariantMap merged = userPreferences(teamId);
    if (syncedFromSlack && !prefs.isEmpty()) {
        m_userPrefsSynced.insert(teamId);
        static const QStringList trackedKeys = {
            QStringLiteral("highlight_words"),
            QStringLiteral("mute_sounds"),
            QStringLiteral("dnd_enabled"),
            QStringLiteral("dnd_start_hour"),
            QStringLiteral("dnd_end_hour"),
            QStringLiteral("time24"),
            QStringLiteral("display_real_names_override"),
            QStringLiteral("show_typing"),
            QStringLiteral("expand_inline_imgs"),
            QStringLiteral("expand_non_media_attachments"),
            QStringLiteral("mark_msgs_read_immediately"),
            QStringLiteral("start_scroll_at_oldest"),
            QStringLiteral("sidebar_behavior"),
            QStringLiteral("all_unreads_sort_order"),
            QStringLiteral("locale"),
            QStringLiteral("enter_is_special_in_tbt"),
            QStringLiteral("push_everything"),
            QStringLiteral("push_dm_alert")
        };
        QSettings settings;
        settings.beginGroup(teamId);
        settings.beginGroup(QStringLiteral("userPrefs"));
        for (const QString &key : trackedKeys) {
            if (prefs.contains(key)) {
                merged.insert(key, prefs.value(key));
                settings.setValue(key, prefs.value(key));
            }
        }
        settings.endGroup();
        settings.endGroup();
        m_userPrefs.insert(teamId, merged);
    }
    emit userPreferencesChanged(teamId, merged, syncedFromSlack || m_userPrefsSynced.contains(teamId));
}

void SlackClientThreadSpawner::openSearchResult(const QString &teamId, const QString &channelId,
                                                const QString &messageTs, const QString &threadTs)
{
    if (teamId.isEmpty() || channelId.isEmpty()) {
        return;
    }
    if (Chat *channel = getChannel(teamId, channelId)) {
        emit messageJumpRequested(teamId, channel, messageTs, threadTs);
        return;
    }
    const QString key = teamId + QLatin1Char('|') + channelId;
    m_pendingJumps.insert(key, PendingJump{messageTs, threadTs});
    if (NavigationState::instance().teamId() != teamId) {
        emit workspaceSwitchRequested(teamId);
    }
    if (channelId.startsWith(QLatin1Char('D')) || channelId.startsWith(QLatin1Char('G'))) {
        openChat(teamId, QStringList(), channelId);
    } else {
        joinChannel(teamId, channelId);
    }
}

void SlackClientThreadSpawner::loadMessagesAround(const QString &teamId, const QString &channelId,
                                                  const QString &targetTs)
{
    SlackTeamClient *_slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "loadMessagesAround", Qt::QueuedConnection,
                              Q_ARG(QString, channelId),
                              Q_ARG(QString, targetTs));
}

void SlackClientThreadSpawner::dumpChannel(const QString &teamId, const QString &channelId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    MessageListModel* msgs =_chatsModel->messages(channelId);
    if (msgs != nullptr) {
        msgs->modelDump();
    }
}

QString SlackClientThreadSpawner::resourceForFileType(const QString &fileType, const QString& fileName)
{
    QString _lowerFt = fileType.toLower();
    if (_lowerFt == QStringLiteral("text")) {
        _lowerFt = QStringLiteral("txt");
    }

    auto it = m_fileTypesCache.constFind(_lowerFt);
    if (it != m_fileTypesCache.constEnd()) {
        return it.value();
    }

    const QString suffix = QFileInfo(fileName).suffix().toLower();
    if (!suffix.isEmpty()) {
        it = m_fileTypesCache.constFind(suffix);
        if (it != m_fileTypesCache.constEnd()) {
            return it.value();
        }
    }
    return QStringLiteral("qrc:/icons/filetypes/blank.svg");
}

QString SlackClientThreadSpawner::version() const
{
    return qApp->applicationVersion();
}

void SlackClientThreadSpawner::openMessageInSlack(const QString &teamId, const QString &channelId, const QString &ts)
{
    if (auto *client = slackClient(teamId); client && !channelId.isEmpty() && !ts.isEmpty())
        QMetaObject::invokeMethod(client, &SlackTeamClient::requestMessagePermalink, Qt::QueuedConnection, channelId, ts);
}

bool SlackClientThreadSpawner::openExternalUrl(const QString &url) const
{
    const QUrl parsed(url);
    if (!SlackSecurity::isSafeExternalUrl(parsed)) {
        qCWarning(lcSlackClientThreadSpawner) << "Blocked opening external URL with disallowed scheme:" << parsed.scheme();
        return false;
    }
    return QDesktopServices::openUrl(parsed);
}

QString SlackClientThreadSpawner::sanitizeFilename(const QString &name) const
{
    return SlackSecurity::sanitizeFilename(name);
}

void SlackClientThreadSpawner::startOAuthLogin(const QString &workspaceDomain)
{
    if (m_oauthManager) {
        m_oauthManager->startSignIn(workspaceDomain);
    }
}

void SlackClientThreadSpawner::signInWithSessionToken(const QString &token,
                                                      const QString &sessionCookie,
                                                      const QString &workspaceDomain)
{
    if (m_oauthManager) {
        m_oauthManager->signInWithSessionToken(token, sessionCookie, workspaceDomain);
    }
}

void SlackClientThreadSpawner::cancelOAuthLogin()
{
    if (m_oauthManager) {
        m_oauthManager->cancelSignIn();
    }
}

bool SlackClientThreadSpawner::handleOAuthRedirectUrl(const QUrl &url)
{
    return m_oauthManager ? m_oauthManager->handleRedirectUrl(url) : false;
}

void SlackClientThreadSpawner::onOAuthAuthenticated(const QString &userId,
                                                    const QString &teamId,
                                                    const QString &teamName,
                                                    const QString &accessToken,
                                                    const QString &sessionCookie,
                                                    const QString &refreshToken,
                                                    const QDateTime &expiresAt)
{
    if (slackClient(teamId) != nullptr) {
        showError(QStringLiteral("Slack login error"), QStringLiteral("Team already connected!"));
        return;
    }

    if (!refreshToken.isEmpty() || expiresAt.isValid() || !teamName.isEmpty() || !sessionCookie.isEmpty()) {
        QSettings settings;
        settings.beginGroup(teamId);
        if (!refreshToken.isEmpty())
            settings.setValue(QStringLiteral("refreshToken"), refreshToken);
        if (expiresAt.isValid())
            settings.setValue(QStringLiteral("tokenExpiresAt"), expiresAt);
        if (!teamName.isEmpty())
            settings.setValue(QStringLiteral("name"), teamName);
        if (!sessionCookie.isEmpty())
            settings.setValue(QStringLiteral("cookie"), sessionCookie);
        settings.endGroup();
    }

    setLastTeam(teamId);
    QMetaObject::invokeMethod(this->m_threadExecutor, "connectToTeam", Qt::QueuedConnection,
                              Q_ARG(QString, teamId),
                              Q_ARG(QString, accessToken),
                              Q_ARG(QString, sessionCookie));
    emit accessTokenSuccess(userId, teamId, teamName);
}

int SlackClientThreadSpawner::getTotalUnread(const QString &teamId, ChatsModel::ChatType type, bool personal)
{
    int total = 0;
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return 0;
    }
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return 0;
    }
    if (_chatsModel->rowCount() > 0) {
        for (int i = 0; i < _chatsModel->rowCount(); i++) {
            Chat* chat = _chatsModel->chat(i);
            if (chat == nullptr) {
                qCWarning(lcSlackClientThreadSpawner) << "Chat for not found";
                continue;
            }
            if (chat->type == type) {
                if (personal) {
                    total += chat->unreadCountPersonal;
                } else {
                    total += chat->unreadCountDisplay;
                }
            }
        }
    } else {
        total = _chatsModel->unreadsInNull(type, personal);
    }
    return total;
}

Chat *SlackClientThreadSpawner::getGeneralChannel(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return nullptr;
    }
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return nullptr;
    }
    return _chatsModel->generalChat();
}

void SlackClientThreadSpawner::postMessage(const QString& teamId, const QString &channelId,
                                           const QString& content, const QString &thread_ts,
                                           const QString &blocksJson, const QString &accentColor)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "postMessage", Qt::QueuedConnection,
                              Q_ARG(QString, channelId),
                              Q_ARG(QString, content),
                              Q_ARG(QString, thread_ts),
                              Q_ARG(QString, blocksJson),
                              Q_ARG(QString, accentColor));
}

void SlackClientThreadSpawner::updateMessage(const QString &teamId, const QString &channelId,
                                             const QString &content, const QString &slackTs,
                                             const QString &blocksJson)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "updateMessage", Qt::QueuedConnection,
                              Q_ARG(QString, channelId),
                              Q_ARG(QString, content),
                              Q_ARG(QString, slackTs),
                              Q_ARG(QString, blocksJson));
}

void SlackClientThreadSpawner::deleteMessage(const QString &teamId, const QString &channelId, const QString& slackTs)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "deleteMessage", Qt::QueuedConnection,
                              Q_ARG(QString, channelId),
                              Q_ARG(QString, slackTs));
}

void SlackClientThreadSpawner::postFile(const QString& teamId, const QString &channelId,
                                        const QString &filePath, const QString &title,
                                        const QString &comment, const QString &threadTs)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "postFile", Qt::QueuedConnection,
                              Q_ARG(QString, channelId),
                              Q_ARG(QString, filePath),
                              Q_ARG(QString, title),
                              Q_ARG(QString, comment),
                              Q_ARG(QString, threadTs));
}

void SlackClientThreadSpawner::deleteReaction(const QString& teamId, const QString &channelId, const QString& ts, const QString &reaction)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "deleteReaction", Qt::QueuedConnection,
                              Q_ARG(QString, channelId),
                              Q_ARG(QString, ts),
                              Q_ARG(QString, reaction));
}

static QString recentReactionsKey(const QString &teamId, const QString &channelId)
{
    return QStringLiteral("recentReactions/%1/%2").arg(teamId, channelId);
}

QStringList SlackClientThreadSpawner::recentReactions(const QString &teamId, const QString &channelId) const
{
    return QSettings().value(recentReactionsKey(teamId, channelId)).toStringList();
}

void SlackClientThreadSpawner::rememberReaction(const QString &teamId, const QString &channelId, const QString &name, quint64 eventTime)
{
    if (!eventTime)
        return;
    QSettings settings;
    const QString key = recentReactionsKey(teamId, channelId);
    const QString timesKey = key + QStringLiteral("/eventTimes");
    auto times = settings.value(timesKey).toMap();
    if (eventTime <= times.value(name).toULongLong())
        return;

    const auto previous = settings.value(key).toStringList();
    auto recent = previous;
    recent.removeAll(name);
    auto pos = std::find_if(recent.begin(), recent.end(), [&](const QString &other) {
        return times.value(other).toULongLong() < eventTime;
    });
    recent.insert(pos, name);
    times.insert(name, eventTime);
    if (recent.size() > 5)
        times.remove(recent.takeLast());
    settings.setValue(timesKey, times);
    if (recent != previous) {
        settings.setValue(key, recent);
        emit recentReactionsChanged(teamId, channelId, recent);
    }
}

void SlackClientThreadSpawner::addReaction(const QString& teamId, const QString &channelId,
                                           const QString &ts, const QString &reaction)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "addReaction", Qt::QueuedConnection,
                              Q_ARG(QString, channelId),
                              Q_ARG(QString, ts),
                              Q_ARG(QString, reaction));
}

inline bool SlackClientThreadSpawner::checkForPersonal(const QString& msg, SlackUser* selfUser) {
    return (selfUser != nullptr && (msg.contains(selfUser->userId())
                                    || msg.contains(selfUser->username())
                                    || msg.contains("<!here")
                                    || msg.contains("<!channel")
                                    || msg.contains("<!group")
                                    || msg.contains("<!everyone")));
}

void SlackClientThreadSpawner::onMessageReceived(Message *message)
{
    auto _slackClient = static_cast<SlackTeamClient*>(sender());

    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();

    if (_chatsModel == nullptr) {
        qCWarning(lcSlackClientThreadSpawner) << __PRETTY_FUNCTION__ << "No chats";
        delete message;
        return;
    }

    Chat* chat = _chatsModel->chat(message->channel_id);
    if (chat != nullptr && message->time > 0) {
        if (chat->type == ChatsModel::Conversation || chat->type == ChatsModel::MultiUserConversation)
            chat->isOpen = true;
        _chatsModel->touchChat(chat->id, message->time);
    }

    const bool isSelfMessage = !message->user_id.isEmpty()
                               && message->user_id == _slackClient->teamInfo()->selfId();
    if (chat != nullptr && !chat->id.isEmpty()) {
        if (isSelfMessage) {
            if (message->time > chat->lastRead()) {
                chat->hasUnreads = false;
                chat->unreadCount = 0;
                chat->unreadCountDisplay = 0;
                chat->unreadCountPersonal = 0;
                chat->setLastReadData(message->ts);
                _chatsModel->chatChanged(chat);
                emit channelCountersUpdated(_slackClient->teamInfo()->teamId(), chat->id,
                                            chat->unreadCountDisplay, chat->unreadCountPersonal);
            }
        } else if (message->time > chat->lastRead()
                   && message->subtype != QLatin1String("message_changed")
                   && message->subtype != QLatin1String("message_deleted")) {
            chat->hasUnreads = true;
            chat->unreadCount++;
            chat->unreadCountDisplay++;
            if (chat->type == ChatsModel::Conversation
                || checkForPersonal(message->text, _slackClient->teamInfo()->selfUser())) {
                chat->unreadCountPersonal++;
            }
            qCDebug(lcSlackClientThreadSpawner) << __PRETTY_FUNCTION__ << "unread counter" << chat->unreadCountDisplay << message->subtype;
            _chatsModel->chatChanged(chat);
            emit channelCountersUpdated(_slackClient->teamInfo()->teamId(), chat->id,
                                        chat->unreadCountDisplay, chat->unreadCountPersonal);
        }
    } else if (chat == nullptr && !message->channel_id.isEmpty()) {
        qCWarning(lcSlackClientThreadSpawner) << __PRETTY_FUNCTION__ << "Chat for channel ID" << message->channel_id << "not found";
        _chatsModel->increaseUnreadsInNull(message->channel_id,
                                           checkForPersonal(message->text, _slackClient->teamInfo()->selfUser()));
        emit channelCountersUpdated(_slackClient->teamInfo()->teamId(),
                                    message->channel_id,
                                    _chatsModel->unreadsInNullChannel(message->channel_id, false),
                                    _chatsModel->unreadsInNullChannel(message->channel_id, true));
    }
    MessageListModel *messages = _chatsModel->messages(message->channel_id);
    if (messages != nullptr) {
        messages->addMessage(message);
    } else {
        qCWarning(lcSlackClientThreadSpawner) << "No messages in chat" << message->channel_id;
        delete message;
    }
}

void SlackClientThreadSpawner::onMessagesReceived(const QString& channelId, const QList<Message*>& messages,
                                                  bool hasMore, const QString &threadTs)
{
    auto _slackClient = static_cast<SlackTeamClient*>(sender());

    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();

    if (_chatsModel == nullptr) {
        qCWarning(lcSlackClientThreadSpawner) << "No chats";
        qDeleteAll(messages);
        return;
    }
    MessageListModel *messagesModel = _chatsModel->messages(channelId);
    if (messagesModel == nullptr) {
        qCWarning(lcSlackClientThreadSpawner) << "No messages in chat" << channelId;
        qDeleteAll(messages);
        return;
    }
    Chat* _chat = _chatsModel->chat(channelId);
    quint64 _lastRead = 0;
    if (_chat != nullptr) {
        qCDebug(lcSlackClientThreadSpawner) << "Adding messages for chat" << _chat->name;
        _lastRead = _chat->lastRead();
    }

    quint64 newestTs = 0;
    for (const Message *message : messages) {
        if (message)
            newestTs = qMax(newestTs, qMax(message->time, message->latestReplyTime));
    }
    _chatsModel->touchChat(channelId, newestTs);
    messagesModel->addMessages(messages, hasMore, threadTs);
    qCDebug(lcSlackClientThreadSpawner) << "unread messages" << messagesModel->countUnread(_lastRead);
}

void SlackClientThreadSpawner::sendUserTyping(const QString &teamId, const QString &channelId, const QString &threadTs)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "sendUserTyping", Qt::QueuedConnection,
                              Q_ARG(QString, channelId), Q_ARG(QString, threadTs));
}

void SlackClientThreadSpawner::updateUserInfo(const QString &teamId, SlackUser *user)
{
    if (user == nullptr) {
        return;
    }
    QVariantMap fields;
    fields.insert(QStringLiteral("first_name"), user->firstName());
    fields.insert(QStringLiteral("last_name"), user->lastName());
    fields.insert(QStringLiteral("email"), user->email());
    fields.insert(QStringLiteral("status_text"), user->status());
    fields.insert(QStringLiteral("status_emoji"), user->statusEmoji());
    updateUserProfile(teamId, fields);
}

void SlackClientThreadSpawner::updateUserProfile(const QString &teamId, const QVariantMap &profileFields)
{
    SlackTeamClient *_slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "updateUserProfile", Qt::QueuedConnection,
                              Q_ARG(QVariantMap, profileFields));
}

void SlackClientThreadSpawner::updateUserStatus(const QString &teamId, const QString &statusText,
                                                const QString &statusEmoji, qint64 expiration)
{
    SlackTeamClient *_slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "updateUserStatus", Qt::QueuedConnection,
                              Q_ARG(QString, statusText),
                              Q_ARG(QString, statusEmoji),
                              Q_ARG(qint64, expiration));
}

void SlackClientThreadSpawner::updateUserAvatar(const QString &teamId, const QString &filePath, int cropSide, int cropX, int cropY)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "updateUserAvatar", Qt::QueuedConnection,
                              Q_ARG(QString, filePath),
                              Q_ARG(int, cropSide),
                              Q_ARG(int, cropX),
                              Q_ARG(int, cropY));
}

void SlackClientThreadSpawner::setPresence(const QString &teamId, bool isAway)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "setPresence", Qt::QueuedConnection,
                              Q_ARG(bool, isAway));
}

void SlackClientThreadSpawner::setDnD(const QString &teamId, int minutes)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "setDnD", Qt::QueuedConnection,
                              Q_ARG(int, minutes));
}

void SlackClientThreadSpawner::cancelDnD(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "cancelDnD", Qt::QueuedConnection);
}

void SlackClientThreadSpawner::onFileSharesReceived(const QList<FileShare *> &shares, int total, int page, int pages)
{
    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());

    TeamInfo* teamInfo = _slackClient->teamInfo();
    ChatsModel* _chatsModel = teamInfo->chats();

    if (_chatsModel == nullptr) {
        qCWarning(lcSlackClientThreadSpawner) << "No chats";
        qDeleteAll(shares);
        return;
    }
    FilesSharesModel* _filesShares = teamInfo->fileSharesModel();

    _filesShares->addFileShares(shares, total, page, pages);
}

void SlackClientThreadSpawner::deleteFile(const QString &teamId, const QString &fileId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "deleteFile", Qt::QueuedConnection, Q_ARG(QString, fileId));
}

void SlackClientThreadSpawner::clearSettingsAndRestartApp(bool clear)
{
    QSettings s;
    if (clear) {
        s.clear();
    }
    s.sync();
    qApp->setProperty("slaqRestartRequested", true);
    qApp->quit();
}

void SlackClientThreadSpawner::showError(const QString &errorDomain, const QString &errorMessage,
                                         const QString &errorDetails, int timeout)
{
    QJsonObject errorData;
    errorData["domain"] = errorDomain;
    errorData["error_str"] = errorMessage;
    errorData["details"] = errorDetails;
    errorData["timeout"] = timeout;
    emit error(errorData);
}

void SlackClientThreadSpawner::onMessageUpdated(Message *message, bool replace)
{
    DEBUG_BLOCK(lcSlackClientThreadSpawner);
    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        delete message;
        return;
    }
    MessageListModel *messages = _chatsModel->messages(message->channel_id);
    if (messages == nullptr) {
        qCWarning(lcSlackClientThreadSpawner) << "No messages in chat" << message->channel_id;
        delete message;
        return;
    }
    _chatsModel->touchChat(message->channel_id, message->latestReplyTime);
    messages->updateMessage(message, replace);
}

void SlackClientThreadSpawner::onMessageDeleted(const QString &channelId, quint64 ts)
{
    DEBUG_BLOCK(lcSlackClientThreadSpawner);
    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    MessageListModel *messages = _chatsModel->messages(channelId);
    if (messages == nullptr) {
        qCWarning(lcSlackClientThreadSpawner) << "No messages in chat" << channelId;
        return;
    }
    messages->deleteMessage(ts);
}

void SlackClientThreadSpawner::onChannelUpdated(Chat* chat)
{
    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }

    _chatsModel->chatChanged(chat);
    emit channelCountersUpdated(_slackClient->teamInfo()->teamId(), chat->id,
                                chat->unreadCountDisplay, chat->unreadCountPersonal);
}

void SlackClientThreadSpawner::onChannelJoined(Chat* chat)
{
    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    QString channelId = _chatsModel->addChat(chat);
    connect(chat->messagesModel.data(), &MessageListModel::fetchMoreMessages,
            _slackClient, &SlackTeamClient::loadMessages,
            static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::UniqueConnection));
    const QString teamId = _slackClient->teamInfo()->teamId();
    emit channelJoined(teamId, channelId);
    const QString jumpKey = teamId + QLatin1Char('|') + channelId;
    if (m_pendingJumps.contains(jumpKey)) {
        const PendingJump jump = m_pendingJumps.take(jumpKey);
        if (Chat *resolved = _chatsModel->chat(channelId)) {
            emit messageJumpRequested(teamId, resolved, jump.messageTs, jump.threadTs);
        }
    }
}

void SlackClientThreadSpawner::onChannelLeft(const QString &channelId)
{
    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    Chat* chat = _chatsModel->chat(channelId);
    if (chat == nullptr) {
        qCWarning(lcSlackClientThreadSpawner) << __PRETTY_FUNCTION__ << "Chat for channel ID" << channelId << "not found";
        return;
    }
    disconnect(chat->messagesModel.data(), &MessageListModel::fetchMoreMessages,
               _slackClient, &SlackTeamClient::loadMessages);
    chat->isOpen = false;
    _chatsModel->chatChanged(chat);
    emit channelLeft(_slackClient->teamInfo()->teamId(), channelId);
}

void SlackClientThreadSpawner::onSearchMessagesReceived(const QJsonArray& messages, int total,
                                                        const QString& query, int page, int pages,
                                                        quint64 generation)
{
    Q_UNUSED(query);
    qCDebug(lcSlackClientThreadSpawner) << "onSearchMessagesReceived thread" << QThread::currentThreadId()
                                        << "gen" << generation << "active" << m_searchGeneration;
    if (generation != 0 && generation != m_searchGeneration) {
        return;
    }
    if (m_searchResultsModel == nullptr) {
        return;
    }
    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    if (_slackClient == nullptr) {
        return;
    }

    TeamInfo* teamInfo = _slackClient->teamInfo();
    ChatsModel* _chatsModel = teamInfo ? teamInfo->chats() : nullptr;
    UsersModel* _usersModel = teamInfo ? teamInfo->users() : nullptr;
    if (_usersModel != nullptr) {
        connect(_usersModel, &UsersModel::dataChanged,
                m_searchResultsModel, &MessageListModel::usersModelChanged,
                Qt::UniqueConnection);
    }

    const QString responseTeamId = teamInfo ? teamInfo->teamId() : QString();
    if (m_activeSearchScope == AllWorkspaces) {
        m_activeSearchTotal += total;
        const QString teamPrefix = (teamInfo && !teamInfo->name().isEmpty())
                                       ? teamInfo->name()
                                       : responseTeamId;
        m_searchResultsModel->addSearchMessages(messages, page, _chatsModel, _usersModel,
                                                responseTeamId, teamPrefix, true);
        m_pendingSearchResponses = qMax(0, m_pendingSearchResponses - 1);
        qCDebug(lcSlackClientThreadSpawner) << "multi-workspace search ready, pending:" << m_pendingSearchResponses
                                            << "total:" << m_activeSearchTotal;
        emit searchResultsReady(m_activeSearchDisplayQuery, 1, 1, m_activeSearchTeamId,
                                m_activeSearchScope, m_activeSearchTotal, m_pendingSearchResponses > 0);
        return;
    }

    if (page == 1) {
        m_activeSearchTotal = total;
        m_searchResultsModel->preallocateTotal(total);
    }
    if (!m_searchResultsModel->searchPagesRetrieved().contains(page)) {
        m_searchResultsModel->addSearchMessages(messages, page, _chatsModel, _usersModel,
                                                responseTeamId, QString(), false);
    }
    m_pendingSearchResponses = 0;

    qCDebug(lcSlackClientThreadSpawner) << "search ready" << page << pages << "total:" << m_activeSearchTotal;
    emit searchResultsReady(m_activeSearchDisplayQuery, page, pages, responseTeamId,
                            m_activeSearchScope, m_activeSearchTotal, false);
}

void SlackClientThreadSpawner::openChat(const QString& teamId, const QStringList &userIds, const QString &channelId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "openChat", Qt::QueuedConnection,
                              Q_ARG(QStringList, userIds),
                              Q_ARG(QString, channelId));
}

void SlackClientThreadSpawner::closeChat(const QString& teamId, const QString &chatId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    QMetaObject::invokeMethod(_slackClient, "closeChat", Qt::QueuedConnection,
                              Q_ARG(QString, chatId));
}

void SlackClientThreadSpawner::onTeamInfoChanged(const QString &teamId)
{
    qCDebug(lcSlackClientThreadSpawner) << "updated team info for id" << teamId << QThread::currentThreadId();
}

SlackTeamClient* SlackClientThreadSpawner::createNewClientInstance(const QString &teamId,
                                                                   const QString &accessToken,
                                                                   const QString &sessionCookie) {
    SlackTeamClient* _slackClient = new SlackTeamClient(this, teamId, accessToken, sessionCookie);
    QQmlEngine::setObjectOwnership(_slackClient, QQmlEngine::CppOwnership);

    connect(_slackClient, &SlackTeamClient::messagePermalinkReady, this, &SlackClientThreadSpawner::openExternalUrl, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::ownReactionAdded, this, &SlackClientThreadSpawner::rememberReaction, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::huddlesChanged, this, &SlackClientThreadSpawner::huddlesChanged, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::desktopNotification, this, &SlackClientThreadSpawner::desktopNotification, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::testConnectionFail, this, &SlackClientThreadSpawner::testConnectionFail, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::testLoginSuccess, this, &SlackClientThreadSpawner::testLoginSuccess, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::testLoginFail, this, &SlackClientThreadSpawner::testLoginFail, Qt::QueuedConnection);

    connect(_slackClient, &SlackTeamClient::loadMessagesSuccess, this, &SlackClientThreadSpawner::loadMessagesSuccess, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::loadMessagesFail, this, &SlackClientThreadSpawner::loadMessagesFail, Qt::QueuedConnection);

    connect(_slackClient, &SlackTeamClient::initFail, this, &SlackClientThreadSpawner::initFail, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::initSuccess, this, &SlackClientThreadSpawner::initSuccess, Qt::QueuedConnection);

    connect(_slackClient, &SlackTeamClient::reconnectFail, this, &SlackClientThreadSpawner::reconnectFail, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::reconnectAccessTokenFail, this, &SlackClientThreadSpawner::reconnectAccessTokenFail, Qt::QueuedConnection);

    connect(_slackClient, &SlackTeamClient::messageReceived, this, &SlackClientThreadSpawner::onMessageReceived, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::messagesReceived, this, &SlackClientThreadSpawner::onMessagesReceived, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::messageDeleted, this, &SlackClientThreadSpawner::onMessageDeleted, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::messageUpdated, this, &SlackClientThreadSpawner::onMessageUpdated, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::channelUpdated, this, &SlackClientThreadSpawner::onChannelUpdated, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::channelJoined, this, &SlackClientThreadSpawner::onChannelJoined, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::channelLeft, this, &SlackClientThreadSpawner::onChannelLeft, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::searchMessagesReceived, this, &SlackClientThreadSpawner::onSearchMessagesReceived, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::fileSharesReceived, this, &SlackClientThreadSpawner::onFileSharesReceived, Qt::QueuedConnection);

    connect(_slackClient, &SlackTeamClient::postFileSuccess, this, &SlackClientThreadSpawner::postFileSuccess, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::postFileFail, this, &SlackClientThreadSpawner::postFileFail, Qt::QueuedConnection);

    connect(_slackClient, &SlackTeamClient::networkOff, this, &SlackClientThreadSpawner::networkOff, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::networkOn, this, &SlackClientThreadSpawner::networkOn, Qt::QueuedConnection);

    connect(_slackClient, &SlackTeamClient::reconnecting, this, &SlackClientThreadSpawner::reconnecting, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::disconnected, this, &SlackClientThreadSpawner::disconnected, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::connected, this, &SlackClientThreadSpawner::connected, Qt::QueuedConnection);

    connect(_slackClient, &SlackTeamClient::lastChannelChanged, this, &SlackClientThreadSpawner::lastChannelChanged, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::teamInfoChanged, this, &SlackClientThreadSpawner::onTeamInfoChanged, Qt::QueuedConnection);

    connect(_slackClient, &SlackTeamClient::isOnlineChanged, this, &SlackClientThreadSpawner::onOnlineChanged, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::userTyping, this, &SlackClientThreadSpawner::userTyping, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::usersDataChanged, this, &SlackClientThreadSpawner::onUsersDataChanged, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::conversationsDataChanged, this, &SlackClientThreadSpawner::onConversationsDataChanged, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::conversationMembersChanged, this, &SlackClientThreadSpawner::onConversationMembersChanged, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::usersPresenceChanged, this, &SlackClientThreadSpawner::onUsersPresenceChanged, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::badgeCountsUpdated, this, &SlackClientThreadSpawner::badgeCountsUpdated, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::userGroupDetailsLoaded, this, &SlackClientThreadSpawner::userGroupDetailsLoaded, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::userPreferencesLoaded, this, &SlackClientThreadSpawner::onUserPreferencesLoaded, Qt::QueuedConnection);
    connect(_slackClient, &SlackTeamClient::error, this, &SlackClientThreadSpawner::error, Qt::QueuedConnection);

    return _slackClient;
}

MessageListModel *SlackClientThreadSpawner::getSearchMessages(const QString& teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient != nullptr) {
        return _slackClient->teamInfo()->searches();
    }
    return nullptr;
}

FilesSharesModel *SlackClientThreadSpawner::getFilesSharesModel(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient != nullptr) {
        return _slackClient->teamInfo()->fileSharesModel();
    }
    return nullptr;
}

void SlackClientThreadSpawner::reconnectClient()
{
    QList<SlackTeamClient*> clients;
    {
        QMutexLocker lock(&m_teamsMutex);
        clients = m_knownTeams.values();
    }
    for (SlackTeamClient* _slackClient : clients) {
        QMetaObject::invokeMethod(_slackClient, "reconnectClient", Qt::QueuedConnection,
                                  Q_ARG(bool, true));
    }
}

void SlackClientThreadSpawner::connectToTeam(const QString &teamId,
                                             const QString &accessToken,
                                             const QString &sessionCookie)
{
    if (teamId.isEmpty()) {
        return;
    }
    SlackTeamClient* _slackClient = slackClient(teamId);

    if (_slackClient == nullptr) {
        _slackClient = createNewClientInstance(teamId, accessToken, sessionCookie);
        _slackClient->moveToThread(this);
        _slackClient->startConnections();
        QStringList keys;
        {
            QMutexLocker lock(&m_teamsMutex);
            m_knownTeams[teamId] = _slackClient;
            keys = m_knownTeams.keys();
        }
        SlackConfig::instance()->setTeams(keys);
    }
    _slackClient->startClient();
}

void SlackClientThreadSpawner::leaveTeam(const QString &teamId)
{
    if (thread() != QThread::currentThread()) {
        QMetaObject::invokeMethod(this, "leaveTeam", Qt::QueuedConnection, Q_ARG(QString, teamId));
        return;
    }

    qCDebug(lcSlackClientThreadSpawner) << "Leaving team" << teamId;
    if (teamId.isEmpty()) {
        return;
    }
    SlackTeamClient* _slackClient = nullptr;
    QString nextTeam;
    QStringList remainingKeys;
    {
        QMutexLocker lock(&m_teamsMutex);
        _slackClient = m_knownTeams.take(teamId);
        if (_slackClient == nullptr) {
            return;
        }
        if (!m_knownTeams.isEmpty()) {
            nextTeam = m_knownTeams.firstKey();
        }
        remainingKeys = m_knownTeams.keys();
    }

    if (m_lastTeam == teamId) {
        setLastTeam(nextTeam);
    }

    m_teamsModel.remove(_slackClient->teamInfo());

    _slackClient->setSaveOnDestroy(false);
    _slackClient->deleteLater();
    SlackConfig::instance()->removeTeam(teamId);
    SlackConfig::instance()->setTeams(remainingKeys);
    emit teamLeft(teamId);
}

void SlackClientThreadSpawner::setLastTeam(const QString &lastTeam)
{
    if (m_lastTeam == lastTeam)
        return;

    m_lastTeam = lastTeam;
    emit lastTeamChanged(m_lastTeam);
    qCDebug(lcSlackClientThreadSpawner) << "Setting last team" << lastTeam;

    m_settings.setValue(QStringLiteral("LastTeam"), m_lastTeam);
}

void SlackClientThreadSpawner::appendTeam(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return;
    }
    m_teamsModel.append(_slackClient->teamInfo());
}

void SlackClientThreadSpawner::onOnlineChanged(const QString &teamId)
{
    if (slackClient(teamId) != nullptr) {
        emit onlineChanged(slackClient(teamId)->isOnline());
    }
}

QString SlackClientThreadSpawner::setMediaSource(QObject *mediaPlayer, const QString &teamId,
                                                  const QString &url)
{
    auto *player = qobject_cast<QMediaPlayer *>(mediaPlayer);
    auto *client = slackClient(teamId);
    const QUrl mediaUrl(url);
    if (!player || !client || client->teamInfo()->teamToken().isEmpty())
        return tr("The workspace session is unavailable.");
    if (!SlackSecurity::isAllowedAuthUrl(mediaUrl))
        return tr("The attachment has no valid Slack download URL.");

    // MP4 metadata can be at the end. Give the decoder a seekable file and keep
    // the authenticated request in Qt Network, outside the multimedia backend.
    auto *file = new QTemporaryFile(player);
    if (!file->open()) {
        const QString error = file->errorString();
        delete file;
        return error;
    }
    QNetworkRequest request(mediaUrl);
    SlackSecurity::applySlackAuthHeaders(request, client->teamInfo()->teamToken(), client->teamInfo()->teamCookie());
    auto *reply = m_qnam.get(request);
    reply->setParent(file);
    auto drain = [reply, file] {
        const QByteArray bytes = reply->readAll();
        return file->write(bytes) == bytes.size();
    };
    connect(reply, &QIODevice::readyRead, file, [reply, drain] {
        if (!drain())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, file, [this, player, reply, file, drain] {
        QString error;
        if (reply->error() != QNetworkReply::NoError)
            error = reply->errorString();
        else if (!drain() || !file->flush())
            error = file->errorString();
        else if (!file->size() || reply->header(QNetworkRequest::ContentTypeHeader).toString()
                                         .startsWith(QStringLiteral("text/html"), Qt::CaseInsensitive))
            error = tr("Slack returned no video. Check that you can still access this attachment.");

        const QUrl local = error.isEmpty() ? QUrl::fromLocalFile(file->fileName()) : QUrl();
        file->close();
        reply->deleteLater();
        if (!error.isEmpty())
            file->deleteLater();
        emit attachmentVideoReady(player, local, error);
    });
    return {};
}

QString SlackClientThreadSpawner::teamToken(const QString &teamId)
{
    SlackTeamClient* _slackClient = slackClient(teamId);
    if (_slackClient == nullptr) {
        return QStringLiteral("");
    }
    return _slackClient->teamInfo()->teamToken();
}

void SlackClientThreadSpawner::onUsersDataChanged(const QList<QPointer<SlackUser>>& users, bool last) {
    DEBUG_BLOCK(lcSlackClientThreadSpawner);
    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    _slackClient->teamInfo()->addUsersData(users, last);
    //query conversations only when last batch of users gets loaded
    if (last) {
        emit usersModelChanged(_slackClient->teamInfo()->teamId(), _slackClient->teamInfo()->users());
        //QMetaObject::invokeMethod(_slackClient, "requestConversationsList", Qt::QueuedConnection, Q_ARG(QString, ""));
        connect(_slackClient->teamInfo()->fileSharesModel(), &FilesSharesModel::fetchMoreData,
                _slackClient, &SlackTeamClient::requestSharedFiles, Qt::QueuedConnection);
    }
}

void SlackClientThreadSpawner::onConversationsDataChanged(const QList<Chat*>& chats, bool last)
{
    DEBUG_BLOCK(lcSlackClientThreadSpawner);
    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    if (_slackClient == nullptr) {
        return;
    }
    TeamInfo* _teamInfo = _slackClient->teamInfo();
    _teamInfo->addConversationsData(chats, last);
    // request extra info about IM chats
    ChatsModel* chModel = _teamInfo->chats();
    bool hasOpenChats = false;
    for (Chat* chat : chats) {
        // chats list, comes from the conversations data might be already added
        // so, get chat instance from the model instead

        Chat* _chat = chModel->chat(chat->id);
        if (_chat == nullptr) {
            continue;
        }

        if (_chat->isOpen || _chat->type != ChatsModel::Channel) {
            hasOpenChats = true;
            if (!_chat->messagesModel.isNull()) {
                //reconnect in case of already connected
                disconnect(_chat->messagesModel.data(), &MessageListModel::fetchMoreMessages,
                           _slackClient, &SlackTeamClient::loadMessages);
                connect(_chat->messagesModel.data(), &MessageListModel::fetchMoreMessages,
                        _slackClient, &SlackTeamClient::loadMessages, Qt::QueuedConnection);
            }
        }
    }
    if (hasOpenChats) {
        emit channelCountersUpdated(_teamInfo->teamId(), QString(), 0, 0);
    }
    if (!m_pendingJumps.isEmpty()) {
        const QString teamId = _teamInfo->teamId();
        for (Chat *chat : chats) {
            const QString jumpKey = teamId + QLatin1Char('|') + chat->id;
            if (m_pendingJumps.contains(jumpKey)) {
                const PendingJump jump = m_pendingJumps.take(jumpKey);
                if (Chat *resolved = chModel->chat(chat->id)) {
                    emit messageJumpRequested(teamId, resolved, jump.messageTs, jump.threadTs);
                }
            }
        }
    }
    if (last) {
        if (_teamInfo->lastChannel().isEmpty()) {
            const QString fallbackChannel = _slackClient->lastChannel();
            if (!fallbackChannel.isEmpty()) {
                _teamInfo->setLastChannel(fallbackChannel);
            }
        }
        emit chatsModelChanged(_teamInfo->teamId(), _teamInfo->chats());
        connect(_teamInfo->searches(), &SearchMessagesModel::fetchMoreData,
                _slackClient, &SlackTeamClient::onFetchMoreSearchData, Qt::QueuedConnection);
    }
}

void SlackClientThreadSpawner::onConversationMembersChanged(const QString& channelId, const QStringList &members, bool last)
{
    DEBUG_BLOCK(lcSlackClientThreadSpawner);

    Q_UNUSED(last);

    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    _chatsModel->addMembers(channelId, members);
}

void SlackClientThreadSpawner::onUsersPresenceChanged(const QStringList &users, const QString& presence,
                                                      const QDateTime &snoozeEnds)
{
    DEBUG_BLOCK(lcSlackClientThreadSpawner);

    SlackTeamClient* _slackClient = static_cast<SlackTeamClient*>(sender());
    ChatsModel* _chatsModel = _slackClient->teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    _chatsModel->setPresence(users, presence, snoozeEnds);
}

void SlackClientThreadSpawner::run()
{
    m_threadExecutor = new ThreadExecutor(this);
    for (const QString& teamId : SlackConfig::instance()->teams()) {
        connectToTeam(teamId);
    }

    if (SlackConfig::instance()->teams().isEmpty()) {
        qCDebug(lcSlackClientThreadSpawner) << "teams empty";
        setLastTeam(QString());
    }

    //make sure signal will be delivered to QML
    QMetaObject::invokeMethod(this, "threadStarted", Qt::QueuedConnection);

    //updating teams model
    //make sure it runs in GUI thread
    QMetaObject::invokeMethod(qApp, [this] {
        QList<SlackTeamClient*> clients;
        {
            QMutexLocker lock(&m_teamsMutex);
            clients = m_knownTeams.values();
        }
        for (SlackTeamClient* _slackClient : clients) {
            m_teamsModel.append(_slackClient->teamInfo());
        }
    });

    // Start QT event loop for this thread
    this->exec();

    QList<SlackTeamClient*> remainingClients;
    {
        QMutexLocker lock(&m_teamsMutex);
        remainingClients = m_knownTeams.values();
        m_knownTeams.clear();
    }
    qDeleteAll(remainingClients);
    delete m_threadExecutor;
    m_threadExecutor = nullptr;

    qCDebug(lcSlackClientThreadSpawner) << "closed thread" << m_lastTeam;
}

void ThreadExecutor::connectToTeam(const QString &teamId,
                                   const QString &accessToken,
                                   const QString &sessionCookie)
{
    if (m_threadSpawner) {
        m_threadSpawner->connectToTeam(teamId, accessToken, sessionCookie);
        m_threadSpawner->testLogin(teamId);
        QMetaObject::invokeMethod(m_threadSpawner, "appendTeam", Qt::QueuedConnection, Q_ARG(QString, teamId));
    }
}
