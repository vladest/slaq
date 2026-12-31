#include <QLoggingCategory>
#include <QUrl>
#include <QUrlQuery>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QSize>
#include <QStringList>
#include <QRegularExpression>
#include <QFile>
#include <QHttpMultiPart>
#include <QtNetwork/QNetworkInformation>

#include "slackclient.h"
#include "slacksecurity.h"
#include "imagescache.h"
#include "debugblock.h"

#include "MessagesModel.h"

Q_STATIC_LOGGING_CATEGORY(lcSlackTeamClient, "slaq.SlackTeamClient")

const QMap<QString, QString> SlackTeamClient::kSlackErrors = {
    //TODO: add more errors
    { "invalid_auth", "Some aspect of authentication cannot be validated. Either the provided token is invalid or the request originates from an IP address disallowed from making the request." },
    { "not_authed", "No authentication token provided." },
    { "not_admin", "Only admins can update the profile of another user. Some fields, like email may only be updated by an admin." },
    { "request_timeout", "The method was called via a POST request, but the POST data was either missing or truncated." },
    { "fatal_error", "The server could not complete your operation(s). It's possible some aspect of the operation succeeded before the error was raised." },
    { "name_taken", "A channel cannot be created with the given name." },
    { "no_channel", "Value passed for name was empty." },
    { "invalid_name", "Value passed for name was invalid." },
    { "account_inactive", "Authentication token is for a deleted user or workspace." },
    { "token_revoked", "Authentication token is for a deleted user or workspace or the app has been removed." },
    { "no_permission", "The workspace token used in this request does not have the permissions necessary to complete the request. Make sure your app is a member of the conversation it's attempting to post a message to." },
    { "user_is_bot", "This method cannot be called by a bot user." },
    { "org_login_required", "The workspace is undergoing an enterprise migration and will not be available until migration is complete." },
    { "channel_not_found", "Value passed for channel was invalid." },
    { "is_archived", "Channel has been archived." },
    { "already_reacted", "The specified item already has the user/reaction combination." },
    { "too_many_reactions", "The limit for reactions a person may add to the item has been reached." },
    { "no_reaction", "The specified item does not have the user/reaction combination." },
    { "invalid_name_specials", "Value passed for name contained unallowed special characters or upper case characters." },
    { "snooze_not_active", "Snooze is not active for this user and cannot be ended" },
    { "snooze_end_failed", "There was a problem setting the user's Do Not Disturb status" },
    { "too_long", "Do Not Disturb interval too long" },
    { "user_is_restricted", "Cannot join the channel by a restricted user or single channel guest." },
    { "file_not_found", "The file does not exist, or is not visible to the calling user." },
    { "file_deleted", "The file has already been deleted." },
    { "cant_delete_file", "Authenticated user does not have permission to delete this file." },
    { "user_not_found", "Value passed for user was invalid" },
    { "message_not_found", "No message exists with the requested timestamp." }
};

SlackTeamClient::SlackTeamClient(QObject *spawner, const QString &teamId, const QString &accessToken, const QString &sessionCookie, QObject *parent) :
    QObject(parent), activeWindow("init"), m_networkAccessible(true), m_spawner(spawner)
{
    DEBUG_BLOCK(lcSlackTeamClient);
    QQmlEngine::setObjectOwnership(&m_teamInfo, QQmlEngine::CppOwnership);
    m_teamInfo.setTeamId(teamId);
    config = SlackConfig::instance();
    config->loadTeamInfo(m_teamInfo);
    if (!accessToken.isEmpty()) {
        m_teamInfo.setTeamToken(accessToken);
    }
    if (!sessionCookie.isEmpty()) {
        m_teamInfo.setTeamCookie(sessionCookie);
    }
    if (!m_teamInfo.teamToken().isEmpty()) {
        config->saveTeamInfo(m_teamInfo);
    }
    setState(ClientStates::DISCONNECTED);
    m_presenceRequestTimer.setParent(this);
    m_presenceRequestTimer.setSingleShot(true);
    connect(&m_presenceRequestTimer, &QTimer::timeout, this, &SlackTeamClient::doPresenceRequest);
    qCDebug(lcSlackTeamClient) << "client ctor finished" << m_teamInfo.teamId() << m_teamInfo.name();
}

SlackTeamClient::~SlackTeamClient() {
    reconnectTimer->stop();
    if (auto *netInfo = QNetworkInformation::instance()) {
        disconnect(netInfo, &QNetworkInformation::reachabilityChanged, this, &SlackTeamClient::handleNetworkReachabilityChanged);
    }
    disconnect(reconnectTimer.data(), &QTimer::timeout, this, nullptr);

    disconnect(stream.data(), &SlackStream::connected, this, &SlackTeamClient::handleStreamStart);
    disconnect(stream.data(), &SlackStream::disconnected, this, &SlackTeamClient::handleStreamEnd);
    disconnect(stream.data(), &SlackStream::messageReceived, this, &SlackTeamClient::handleStreamMessage);

    disconnect(this, &SlackTeamClient::connected, this, &SlackTeamClient::isOnlineChanged);
    disconnect(this, &SlackTeamClient::initSuccess, this, &SlackTeamClient::isOnlineChanged);
    disconnect(this, &SlackTeamClient::disconnected, this, &SlackTeamClient::isOnlineChanged);
    if (m_saveOnDestroy) {
        config->saveTeamInfo(m_teamInfo);
    }
}

static QString starConversationId(const QJsonObject &item)
{
    const QString type = item.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("group"))
        return item.value(QStringLiteral("group")).toString(item.value(QStringLiteral("channel")).toString());
    if (type == QStringLiteral("channel") || type == QStringLiteral("im"))
        return item.value(QStringLiteral("channel")).toString();
    return {};
}

void SlackTeamClient::startConnections()
{
    networkAccessManager = new QNetworkAccessManager(this);
    networkAccessManager->setTransferTimeout(15000);

    stream = new SlackStream(this);
    reconnectTimer = new QTimer(this);
    reconnectTimer->setSingleShot(true);
    if (QNetworkInformation::loadDefaultBackend()) {
        if (auto *netInfo = QNetworkInformation::instance()) {
            m_networkAccessible = (netInfo->reachability() != QNetworkInformation::Reachability::Disconnected);
            connect(netInfo, &QNetworkInformation::reachabilityChanged, this, &SlackTeamClient::handleNetworkReachabilityChanged);
        }
    }
    connect(reconnectTimer.data(), &QTimer::timeout, this, [this] { reconnectClient(false); });

    connect(stream.data(), &SlackStream::connected, this, &SlackTeamClient::handleStreamStart);
    connect(stream.data(), &SlackStream::disconnected, this, &SlackTeamClient::handleStreamEnd);
    connect(stream.data(), &SlackStream::messageReceived, this, &SlackTeamClient::handleStreamMessage);

    connect(this, &SlackTeamClient::connected, this, &SlackTeamClient::isOnlineChanged);
    connect(this, &SlackTeamClient::initSuccess, this, &SlackTeamClient::isOnlineChanged);
    connect(this, &SlackTeamClient::disconnected, this, &SlackTeamClient::isOnlineChanged);
    m_teamInfo.createModels(this);
}

void SlackTeamClient::setActiveWindow(const QString& windowId)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    if (windowId == activeWindow) {
        return;
    }

    activeWindow = windowId;

    if (!windowId.isEmpty()) {
        m_teamInfo.setLastChannel(windowId);
        config->saveTeamInfo(m_teamInfo);
        emit lastChannelChanged(m_teamInfo.teamId());
    }
}

QString SlackTeamClient::getChannelName(const QString &channelId)
{
    ChatsModel* _chatsModel = teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return "";
    }
    Chat* _chat = _chatsModel->chat(channelId);
    if (_chat == nullptr) {
        return "";
    }
    return teamInfo()->chats()->chat(channelId)->name;
}

Chat *SlackTeamClient::getChannel(const QString &channelId)
{
    ChatsModel* _chatsModel = teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return nullptr;
    }
    return teamInfo()->chats()->chat(channelId);
}

void SlackTeamClient::handleNetworkReachabilityChanged(QNetworkInformation::Reachability reachability)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    qCDebug(lcSlackTeamClient) << "Network reachability changed" << reachability;
    const bool wasAccessible = m_networkAccessible;
    m_networkAccessible = (reachability != QNetworkInformation::Reachability::Disconnected);

    if (networkAccessManager) {
        networkAccessManager->clearConnectionCache();
    }

    if (m_networkAccessible) {
        emit networkOn(m_teamInfo.teamId());
        if (!wasAccessible || m_state == ClientStates::DISCONNECTED) {
            m_reconnectAttempt = 0;
            reconnectClient(true);
        }
    } else {
        reconnectTimer->stop();
        if (stream && stream->isConnected()) {
            stream->stopStream();
        }
        setState(ClientStates::DISCONNECTED);
        emit networkOff(m_teamInfo.teamId());
    }
}

void SlackTeamClient::scheduleReconnect()
{
    if (!m_networkAccessible || !reconnectTimer) {
        return;
    }
    static constexpr int kBackoffMs[] = { 2000, 5000, 10000, 20000, 30000 };
    const int idx = qBound(0, m_reconnectAttempt, static_cast<int>(std::size(kBackoffMs)) - 1);
    const int delayMs = kBackoffMs[idx];
    ++m_reconnectAttempt;
    qCDebug(lcSlackTeamClient) << "Scheduling reconnect in" << delayMs << "ms (attempt" << m_reconnectAttempt << ")";
    reconnectTimer->start(delayMs);
}

void SlackTeamClient::reconnectClient(bool force)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    if (!force && m_state != ClientStates::DISCONNECTED) {
        return;
    }

    reconnectTimer->stop();
    if (networkAccessManager) {
        networkAccessManager->clearConnectionCache();
    }
    if (force && stream && stream->isConnected()) {
        stream->stopStream();
    }

    qCDebug(lcSlackTeamClient) << "Reconnecting";
    setState(ClientStates::RECONNECTING);
    emit reconnecting(m_teamInfo.teamId());
    startClient();
}

void SlackTeamClient::handleStreamStart()
{
    DEBUG_BLOCK(lcSlackTeamClient)

    qCDebug(lcSlackTeamClient) << "Stream started";
    m_reconnectAttempt = 0;
    if (reconnectTimer) {
        reconnectTimer->stop();
    }
    setState(ClientStates::CONNECTED);
    if (m_status == INITED) {
        requestClientCounts();
        requestUsersList({}, true);
        if (ChatsModel *chats = m_teamInfo.chats()) {
            const QString lastCh = m_teamInfo.lastChannel();
            QMetaObject::invokeMethod(chats, [chats, lastCh] {
                chats->requestMissedMessages(lastCh);
            }, Qt::QueuedConnection);
        }
    }
    emit connected(m_teamInfo.teamId());
}

void SlackTeamClient::handleStreamEnd(){
    DEBUG_BLOCK(lcSlackTeamClient)
    ++m_huddleGeneration;
    m_huddleEventTimes.clear();
    m_pendingHuddles.clear();
    {
        QMutexLocker lock(&m_huddleMutex);
        m_huddles.clear();
    }
    emit huddlesChanged(m_teamInfo.teamId());
    qCDebug(lcSlackTeamClient) << "Stream ended";
    if (networkAccessManager) {
        networkAccessManager->clearConnectionCache();
    }
    setState(ClientStates::DISCONNECTED);
    emit reconnecting(m_teamInfo.teamId());
    scheduleReconnect();
}

void SlackTeamClient::handleStreamMessage(const QJsonObject& message)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    const QString& type = message.value(QStringLiteral("type")).toString();

//    if (type != "pong" && type != "user_typing") {
//        qDebug() << "stream message type" << type;
//    }
    //qDebug().noquote() << QJsonDocument(message).toJson();

    if (type == QStringLiteral("message")) {
        parseMessageUpdate(message);
    } else if (type == "sh_room_join" || type == "sh_room_leave" || type == "sh_room_update"
               || type == "sh_room_start" || type == "ended_huddle_update") {
        const auto huddle = message.value("huddle").toObject();
        auto room = message.value("room").toObject();
        if (type == "ended_huddle_update") {
            room = huddle;
            room.insert("has_ended", true);
        }
        applyHuddle(room,
                    huddle.value("channel_id").toString(), message.value("event_ts").toString());
    } else if (type == QStringLiteral("group_marked") ||
               type == QStringLiteral("channel_marked") ||
               type == QStringLiteral("im_marked") ||
               type == QStringLiteral("mpim_marked")) {
        parseChannelMarkUpdate(message);
    } else if (type == QStringLiteral("im_created")
               || type == QStringLiteral("channel_created")) {
        createChannelIfNeeded(message.value(QStringLiteral("channel")).toObject());
    } else if (type == QStringLiteral("im_open") || type == QStringLiteral("mpim_open") ||
               type == QStringLiteral("channel_joined") ||
               type == QStringLiteral("group_joined")) {
        const QJsonValue& chan = message.value(QStringLiteral("channel"));
        const QString& channelId = chan.isString() ? chan.toString() : chan.toObject().value("id").toString();
        ChatsModel* _chatsModel = m_teamInfo.chats();
        if (_chatsModel == nullptr) {
            qCWarning(lcSlackTeamClient) << "Chats model not yet allocated";
            return;
        }
        Chat* _chat = _chatsModel->chat(channelId);
        if (_chat == nullptr) {
            qCWarning(lcSlackTeamClient) << __PRETTY_FUNCTION__ << "Chat for channel ID" << channelId << "not found";
            return;
        }
        //consider chat is opened
        _chat->isOpen = true;
        emit channelJoined(_chat);
    } else if (type == QStringLiteral("im_close")  || type == QStringLiteral("mpim_close")
               || type == QStringLiteral("channel_left") || type == QStringLiteral("group_left") ||
               type == QStringLiteral("group_close")) {
        emit channelLeft(message.value(QStringLiteral("channel")).toString());
    } else if (type == QStringLiteral("presence_change")) {
        parsePresenceChange(message);
    } else if (type == QStringLiteral("manual_presence_change")) {
        parsePresenceChange(message);
    } else if (type == QStringLiteral("desktop_notification")) {
        parseNotification(message);
    } else if (type == QStringLiteral("reaction_added") || type == QStringLiteral("reaction_removed")) {
        parseReactionUpdate(message);
    } else if (type == QStringLiteral("user_typing")) {
        const QString userId = message.value(QStringLiteral("user")).toString();
        if (!userId.isEmpty() && userId != m_teamInfo.selfId()) {
            const QString name = userName(userId);
            emit userTyping(m_teamInfo.teamId(), message.value(QStringLiteral("channel")).toString(),
                            name.isEmpty() ? userId : name, message.value(QStringLiteral("thread_ts")).toString());
        }
    } else if (type == QStringLiteral("user_interaction_changed") ||
               type == QStringLiteral("clear_megaphone_notification") ||
               type == "clear_mention_notification" || type == "huddle_invite_cancel" ||
               (type == "channel_updated" && message.value("updates").toObject().contains("properties"))) {
        // Slack UI acknowledgements and channel tab metadata.
        return;
    } else if (type == QStringLiteral("star_added") || type == QStringLiteral("star_removed")) {
        if (message.value(QStringLiteral("user")).toString() == m_teamInfo.selfId())
            applyConversationStar(starConversationId(message.value(QStringLiteral("item")).toObject()),
                                  type == QStringLiteral("star_added"));
    } else if (type == QStringLiteral("subteam_created") || type == QStringLiteral("subteam_updated")) {
        requestUserGroups();
    } else if (type == QStringLiteral("user_change") || type == "user_huddle_changed") {
        if (type == "user_huddle_changed")
            discoverHuddle(message.value("user").toObject().value("profile").toObject());
        QPointer<SlackTeamClient> self(this);
        QMetaObject::invokeMethod(qApp, [self, message] {
            if (self && self->m_teamInfo.users() != nullptr) {
                self->m_teamInfo.users()->updateUser(message.value(QStringLiteral("user")).toObject());
            }
        }, Qt::QueuedConnection);
    } else if (type == QStringLiteral("team_join")) {
        QPointer<SlackTeamClient> self(this);
        QMetaObject::invokeMethod(qApp, [self, message] {
            if (self && self->m_teamInfo.users() != nullptr) {
                self->m_teamInfo.users()->addUser(message.value(QStringLiteral("user")).toObject());
            }
        }, Qt::QueuedConnection);
    } else if (type == QStringLiteral("member_joined_channel")) {
        QStringList _members(message.value(QStringLiteral("user")).toString());
        qCDebug(lcSlackTeamClient) << "user joined to channel" << _members;
        emit conversationMembersChanged(message.value(QStringLiteral("channel")).toString(),
                                        _members, true);
    } else if (type == QStringLiteral("pong")) {
    } else if (type == QStringLiteral("hello")) {
        m_presenceRequestTimer.start(1000);
    } else if (type == QStringLiteral("emoji_changed")) {
        const QString& subtype = message.value(QStringLiteral("subtype")).toString();
        if (subtype == "add") {
            const QString& name = message.value(QStringLiteral("name")).toString();
            const QString& url = message.value(QStringLiteral("value")).toString();
            addTeamEmoji(name, url);
            ImagesCache::instance()->sendEmojisUpdated();
            m_teamInfo.setTeamsEmojisUpdated(true);
        }
    } else if (type == QStringLiteral("dnd_updated") || type == QStringLiteral("dnd_updated_user")) {
        parseUserDndChange(message);
    } else if (type == "error") {
        QJsonObject errorData;
        errorData["domain"] = "Slack RTM error";
        const QJsonObject& errObj = message.value("error").toObject();
        errorData["error_str"] = QString("%1. code: %2").arg(errObj.value("msg").toString()).
                arg(errObj.value("code").toInt());
        emit error(errorData);
    } else if (type == "file_shared") {
        const QString& fileId = message.value(QStringLiteral("file_id")).toString();
        requestSharedFileInfo(fileId);
    } else if (type == "file_deleted") {
        const QString& fileId = message.value(QStringLiteral("file_id")).toString();
        QPointer<SlackTeamClient> self(this);
        QMetaObject::invokeMethod(qApp, [self, fileId] {
            if (self && self->m_teamInfo.fileSharesModel() != nullptr) {
                self->m_teamInfo.fileSharesModel()->deleteFile(fileId);
            }
        }, Qt::QueuedConnection);
    } else if (type == "file_change") {
        const QString& fileId = message.value(QStringLiteral("file_id")).toString();
        requestSharedFileInfo(fileId);
    } else if (type == QStringLiteral("badge_counts_updated")) {
        parseBadgeCountsUpdate(message);
    } else if (type == QStringLiteral("activity")) {
        parseActivityUpdate(message);
    } else if (type == QStringLiteral("update_global_thread_state")
               || type == QStringLiteral("update_thread_state")) {
        parseThreadStateUpdate(message);
    } else if (type == QStringLiteral("thread_marked")
               || type == QStringLiteral("thread_subscribed")
               || type == QStringLiteral("thread_unsubscribed")) {
        // Thread subscription/read state acknowledgements; no separate UI state needed
    } else {
        qCDebug(lcSlackTeamClient) << "Unhandled event:" << type;
    }
}

QVariantList SlackTeamClient::activeHuddles() const
{
    QMutexLocker lock(&m_huddleMutex);
    QVariantList result;
    for (const auto &room : m_huddles)
        result.append(room);
    return result;
}

void SlackTeamClient::discoverHuddle(const QJsonObject &profile)
{
    const QString id = profile.value("huddle_state_call_id").toString();
    if (profile.value("huddle_state") != "in_a_huddle" || id.isEmpty()
        || m_huddleEventTimes.contains(id) || m_pendingHuddles.contains(id) || m_huddles.contains(id))
        return;
    m_pendingHuddles.insert(id);
    const int generation = m_huddleGeneration;
    auto *reply = executePost("huddles.get", QMap<QString, QString>{{"huddle_id", id}});
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, id] {
        reply->deleteLater();
        if (generation != m_huddleGeneration)
            return;
        m_pendingHuddles.remove(id);
        if (m_huddleEventTimes.contains(id))
            return; // A newer stream snapshot arrived while the lookup was pending.
        const auto data = QJsonDocument::fromJson(reply->readAll()).object();
        const auto room = data.value("huddle").toObject();
        if (data.value("ok").toBool() && room.value("id").toString() == id)
            applyHuddle(room, {}, {});
    });
}

void SlackTeamClient::applyHuddle(const QJsonObject &room, const QString &eventChannel, const QString &timestamp)
{
    const QString id = room.value("id").toString();
    if (id.isEmpty() || room.value("call_family").toString("huddle") != "huddle")
        return;
    if (!timestamp.isEmpty()) {
        if (timestamp <= m_huddleEventTimes.value(id))
            return;
        m_huddleEventTimes.insert(id, timestamp);
    }
    {
        QMutexLocker lock(&m_huddleMutex);
        if (room.value("has_ended").toBool() || room.value("date_end").toInteger() > 0) {
            if (!m_huddles.remove(id))
                return;
        } else {
            const auto previous = m_huddles.value(id);
            auto entry = previous;
            entry.insert("id", id);
            const auto channels = room.value("channels").toArray();
            QString channel = eventChannel;
            if (channel.isEmpty() && !channels.isEmpty())
                channel = channels.first().toString();
            if (!channel.isEmpty())
                entry.insert("channel", channel);
            for (const auto &key : {"name", "date_start", "created_by"})
                if (room.contains(key))
                    entry.insert(key, room.value(key).toVariant());
            if (room.value("participants").isArray()) {
                QStringList ids;
                for (const auto &user : room.value("participants").toArray())
                    if (!user.toString().isEmpty() && !ids.contains(user.toString()))
                        ids.append(user.toString());
                entry.insert("participants", ids);
            }
            // Construct the browser link only from a Slack workspace and conversation ID.
            static const QRegularExpression channelPattern(QStringLiteral("^[CDG][A-Z0-9]+$"));
            if (channelPattern.match(channel).hasMatch())
                entry.insert("link", QStringLiteral("https://app.slack.com/huddle/%1/%2").arg(m_teamInfo.teamId(), channel));
            if (previous == entry)
                return;
            m_huddles.insert(id, entry);
        }
    }
    emit huddlesChanged(m_teamInfo.teamId());
}

void SlackTeamClient::parseBadgeCountsUpdate(const QJsonObject &message)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    int unreadActivity = 0;
    int unreadMentions = 0;

    const QJsonObject activity = message.value(QStringLiteral("activity_v2")).toObject();
    if (!activity.isEmpty()) {
        for (auto it = activity.constBegin(); it != activity.constEnd(); ++it) {
            const int count = it.value().toInt(0);
            if (count <= 0) {
                continue;
            }
            unreadActivity += count;
            const QString &key = it.key();
            if (key == QLatin1String("at_user")
                || key == QLatin1String("at_channel")
                || key == QLatin1String("at_everyone")
                || key == QLatin1String("at_user_group")
                || key == QLatin1String("dm")
                || key == QLatin1String("keyword")
                || key == QLatin1String("thread_v2")
                || key == QLatin1String("message_reaction")) {
                unreadMentions += count;
            }
        }
    } else {
        unreadActivity += message.value(QStringLiteral("channels")).toInt(0);
        unreadActivity += message.value(QStringLiteral("groups")).toInt(0);
        unreadMentions += message.value(QStringLiteral("ims")).toInt(0);
        unreadMentions += message.value(QStringLiteral("mpims")).toInt(0);
        unreadActivity += unreadMentions;
    }

    if (unreadActivity > 0 || unreadMentions > 0) {
        qCDebug(lcSlackTeamClient) << "Badge counts updated for" << m_teamInfo.teamId()
                 << "activity:" << unreadActivity << "mentions:" << unreadMentions;
    }

    emit badgeCountsUpdated(m_teamInfo.teamId(), unreadActivity, unreadMentions);
}

void SlackTeamClient::parseActivityUpdate(const QJsonObject &message)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    const QJsonObject entry = message.value(QStringLiteral("entry")).toObject();
    if (entry.isEmpty()) {
        return;
    }

    const QJsonObject item = entry.value(QStringLiteral("item")).toObject();
    QString channelId;
    QString tsStr;

    const QJsonObject latestMsg = item.value(QStringLiteral("bundle_info")).toObject()
                                      .value(QStringLiteral("payload")).toObject()
                                      .value(QStringLiteral("dm_entry")).toObject()
                                      .value(QStringLiteral("latest_message")).toObject();
    if (!latestMsg.isEmpty()) {
        channelId = latestMsg.value(QStringLiteral("channel")).toString();
        tsStr = latestMsg.value(QStringLiteral("ts")).toString();
    } else {
        const QJsonObject itemMsg = item.value(QStringLiteral("message")).toObject();
        channelId = itemMsg.value(QStringLiteral("channel")).toString();
        tsStr = itemMsg.value(QStringLiteral("ts")).toString();
    }

    if (tsStr.isEmpty()) {
        tsStr = entry.value(QStringLiteral("feed_ts")).toString();
    }

    if (!channelId.isEmpty() && !tsStr.isEmpty()) {
        const quint64 ts = slackTsToInternalTs(tsStr);
        if (ts > 0) {
            QPointer<SlackTeamClient> self(this);
            QMetaObject::invokeMethod(qApp, [self, channelId, ts] {
                if (self && self->m_teamInfo.chats() != nullptr) {
                    self->m_teamInfo.chats()->touchChat(channelId, ts);
                }
            }, Qt::QueuedConnection);
        }
    }
}

void SlackTeamClient::parseThreadStateUpdate(const QJsonObject &message)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    const QJsonObject unreadByChannel = message.value(QStringLiteral("unread_count_by_channel")).toObject();
    const QJsonObject mentionByChannel = message.value(QStringLiteral("mention_count_by_channel")).toObject();
    if (unreadByChannel.isEmpty() && mentionByChannel.isEmpty()) {
        return;
    }

    QHash<QString, QPair<int, int>> channelUpdates; // channelId -> {unreads, mentions}
    for (auto it = unreadByChannel.constBegin(); it != unreadByChannel.constEnd(); ++it) {
        const int count = it.value().toInt(0);
        if (count > 0) {
            channelUpdates[it.key()].first = count;
        }
    }
    for (auto it = mentionByChannel.constBegin(); it != mentionByChannel.constEnd(); ++it) {
        const int count = it.value().toInt(0);
        if (count > 0) {
            channelUpdates[it.key()].second = count;
        }
    }
    if (channelUpdates.isEmpty()) {
        return;
    }

    QPointer<SlackTeamClient> self(this);
    QMetaObject::invokeMethod(qApp, [self, channelUpdates = std::move(channelUpdates)] {
        if (!self) {
            return;
        }
        ChatsModel *chats = self->m_teamInfo.chats();
        if (chats == nullptr) {
            return;
        }
        for (auto it = channelUpdates.constBegin(); it != channelUpdates.constEnd(); ++it) {
            Chat *chat = chats->chat(it.key());
            if (chat == nullptr) {
                continue;
            }
            const int threadUnreads = it.value().first;
            const int threadMentions = it.value().second;
            const bool newHasUnreads = chat->hasUnreads || threadUnreads > 0 || threadMentions > 0;
            const int newPersonal = qMax(chat->unreadCountPersonal, threadMentions);
            const int newDisplay = qMax(chat->unreadCountDisplay, qMax(threadUnreads, threadMentions));
            if (newHasUnreads != chat->hasUnreads
                || newPersonal != chat->unreadCountPersonal
                || newDisplay != chat->unreadCountDisplay) {
                chat->hasUnreads = newHasUnreads;
                chat->unreadCountPersonal = newPersonal;
                chat->unreadCountDisplay = newDisplay;
                emit self->channelUpdated(chat);
            }
        }
    }, Qt::QueuedConnection);
}

void SlackTeamClient::parseChannelMarkUpdate(const QJsonObject& message)
{
    DEBUG_BLOCK(lcSlackTeamClient);
    //qDebug().noquote() << "channel mark updated" << QJsonDocument(message).toJson();
    const QString& channelId = message.value(QStringLiteral("channel")).toString();
    ChatsModel* _chatsModel = m_teamInfo.chats();
    if (_chatsModel == nullptr) {
        qCWarning(lcSlackTeamClient) << "Chats model not yet allocated";
        return;
    }
    Chat* chat = _chatsModel->chat(channelId);
    if (chat == nullptr) {
        qCWarning(lcSlackTeamClient) << __PRETTY_FUNCTION__ << "Chat for channel ID" << channelId << "not found";
        return;
    }
    const int unreadCountDisplay = message.value(QStringLiteral("unread_count_display")).toInt(0);
    const int unreadCount = message.value(QStringLiteral("unread_count")).toInt(0);
    const QString lastReadTs = message.value(QStringLiteral("ts")).toString();
    QPointer<SlackTeamClient> self(this);
    QPointer<Chat> chatPtr(chat);
    QMetaObject::invokeMethod(qApp, [self, chatPtr, unreadCountDisplay, unreadCount, lastReadTs] {
        if (!self || !chatPtr) {
            return;
        }
        const bool hasUnreads = (unreadCountDisplay > 0 || unreadCount > 0);
        const bool tsChanged = !lastReadTs.isEmpty() && lastReadTs != chatPtr->lastReadTs();
        if (unreadCount != chatPtr->unreadCount || unreadCountDisplay != chatPtr->unreadCountDisplay
                || hasUnreads != chatPtr->hasUnreads || tsChanged) {
            qCDebug(lcSlackTeamClient) << __PRETTY_FUNCTION__ << "unread counter" << unreadCountDisplay;
            chatPtr->unreadCount = unreadCount;
            chatPtr->unreadCountDisplay = unreadCountDisplay;
            chatPtr->unreadCountPersonal = hasUnreads ? qMin(chatPtr->unreadCountPersonal, unreadCountDisplay) : 0;
            chatPtr->hasUnreads = hasUnreads;
            if (tsChanged) {
                chatPtr->setLastReadData(lastReadTs);
            }
            emit self->channelUpdated(chatPtr.data());
        }
    }, Qt::QueuedConnection);
}

//TODO: investigate the following type
//user id is empty QJsonObject({"comment":{"comment":"Okay, now I'm interested here. Light can travel less than a meter in a single nanosecond. Is \"nanosecond latency\" meaning \"measured in nanoseconds\"?","created":1531158771,"id":"FcBLM50VKJ","is_intro":false,"timestamp":1531158771,"user":"U8JRJRKEF"},"file":{"channels":["C21PKDHSL"],"comments_count":2,"created":1531158641,"display_as_bot":false,"editable":false,"external_type":"","filetype":"png","groups":[],"id":"FBM54SBDJ","image_exif_rotation":1,"ims":[],"initial_comment":{"comment":"For example here's a point-to-point laser router with nanosecond latency","created":1531158641,"id":"FcBMBYPSSE","is_intro":true,"timestamp":1531158641,"user":"U4R43AVMM"},"is_external":false,"is_public":true,"mimetype":"image/png","mode":"hosted","name":"image.png","original_h":183,"original_w":276,"permalink":"https://cpplang.slack.com/files/U4R43AVMM/FBM54SBDJ/image.png","permalink_public":"https://slack-files.com/T21Q22G66-FBM54SBDJ-4703532276","pretty_type":"PNG","public_url_shared":false,"size":29293,"thumb_160":"https://files.slack.com/files-tmb/T21Q22G66-FBM54SBDJ-d21d39f46d/image_160.png","thumb_360":"https://files.slack.com/files-tmb/T21Q22G66-FBM54SBDJ-d21d39f46d/image_360.png","thumb_360_h":183,"thumb_360_w":276,"thumb_64":"https://files.slack.com/files-tmb/T21Q22G66-FBM54SBDJ-d21d39f46d/image_64.png","thumb_80":"https://files.slack.com/files-tmb/T21Q22G66-FBM54SBDJ-d21d39f46d/image_80.png","timestamp":1531158641,"title":"image.png","url_private":"https://files.slack.com/files-pri/T21Q22G66-FBM54SBDJ/image.png","url_private_download":"https://files.slack.com/files-pri/T21Q22G66-FBM54SBDJ/download/image.png","user":"U4R43AVMM","username":""},"is_intro":false,"subtype":"file_comment","text":"<@U8JRJRKEF> commented on <@U4R43AVMM>’s file <https://cpplang.slack.com/files/U4R43AVMM/FBM54SBDJ/image.png|image.png>: Okay, now I'm interested here. Light can travel less than a meter in a single nanosecond. Is \"nanosecond latency\" meaning \"measured in nanoseconds\"?","ts":"1531158771.000413","type":"message"})
//"{\"dnd_suppressed\":true,\"text\":\"... has snoozed notifications. Send one anyway? <slack-action:\\/\\/BSLACKBOT\\/dnd-override\\/420349555508\\/1534958531000100\\/359371993316\\/1534958531.000900|Send notification>\\u200b\",\"username\":\"slackbot\",\"is_ephemeral\":true,\"user\":\"USLACKBOT\",\"type\":\"message\",\"subtype\":\"bot_message\",\"ts\":\"1534958531.000900\",\"channel\":\"DCCA9GBEY\",\"event_ts\":\"1534958531.000200\"}"
void SlackTeamClient::parseMessageUpdate(const QJsonObject& message)
{
    DEBUG_BLOCK(lcSlackTeamClient);
    const QString& subtype = message.value(QStringLiteral("subtype")).toString();
    const QJsonValue& submessage = message.value(QStringLiteral("message"));
    //channel id missed in sub messages
    const QString& channel_id = message.value(QStringLiteral("channel")).toString();
    if (subtype == QLatin1String("message_deleted")) {
        const quint64 deleted_ts = slackTsToInternalTs(message.value(QStringLiteral("deleted_ts")).toString());
        emit messageDeleted(channel_id, deleted_ts);
        return;
    }
    if (subtype == QLatin1String("file_comment")) {
        return;
    }
    ChatsModel* _chatsModel = teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    Message* message_ = new Message;
    if (submessage.isUndefined()) {
        message_->setData(message);
    } else {
        message_->setData(submessage.toObject());
        message_->channel_id = channel_id;
        if (message_->subtype.isEmpty()) {
            message_->subtype = subtype;
        }
    }

    if (subtype == QLatin1String("message_changed") || subtype == QLatin1String("message_replied")) {
        message_->isChanged = true;
        emit messageUpdated(message_);
    } else {
        emit messageReceived(message_);
    }
}

void SlackTeamClient::parseReactionUpdate(const QJsonObject &message)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    //"{\"type\":\"reaction_added\",\"user\":\"U4NH7TD8D\",\"item\":{\"type\":\"message\",\"channel\":\"C09PZTN5S\",\"ts\":\"1525437188.000435\"},\"reaction\":\"slightly_smiling_face\",\"item_user\":\"U3ZC1RYJG\",\"event_ts\":\"1525437431.000236\",\"ts\":\"1525437431.000236\"}"
    //"{\"type\":\"reaction_removed\",\"user\":\"U4NH7TD8D\",\"item\":{\"type\":\"message\",\"channel\":\"C0CK10FA9\",\"ts\":\"1526478339.000316\"},\"reaction\":\"+1\",\"item_user\":\"U1WTHK18E\",\"event_ts\":\"1526736040.000047\",\"ts\":\"1526736040.000047\"}"
    const QJsonObject item = message.value(QStringLiteral("item")).toObject();
    const QString ts = item.value(QStringLiteral("ts")).toString();
    const QString channelid = item.value(QStringLiteral("channel")).toString();
    const QString reaction = message.value(QStringLiteral("reaction")).toString();
    const QString type = message.value(QStringLiteral("type")).toString();
    const QString userid = message.value(QStringLiteral("user")).toString();
    if (ts.isEmpty() || channelid.isEmpty() || reaction.isEmpty()) {
        return;
    }

    if (type == QLatin1String("reaction_added") && !userid.isEmpty() && userid == m_teamInfo.selfId()) {
        const QString eventTs = message.value(QStringLiteral("event_ts")).toString(
            message.value(QStringLiteral("ts")).toString());
        emit ownReactionAdded(m_teamInfo.teamId(), channelid, reaction, slackTsToInternalTs(eventTs));
    }

    QPointer<SlackTeamClient> self(this);
    QMetaObject::invokeMethod(qApp, [self, ts, channelid, reaction, type, userid] {
        if (!self) {
            return;
        }
        ChatsModel* _chatsModel = self->m_teamInfo.chats();
        if (_chatsModel == nullptr) {
            qCWarning(lcSlackTeamClient) << "parseReactionUpdate: no chats model";
            return;
        }
        // Reactions can arrive for conversations or history pages we haven't loaded.
        MessageListModel *messages = _chatsModel->messages(channelid);
        Message *m = messages ? messages->message(ts) : nullptr;
        if (!m)
            return;

        qCDebug(lcSlackTeamClient) << "found message at" << ts << "with reactions" << m->reactions.size();
        Reaction* r = nullptr;
        for (int i = 0; i < m->reactions.size(); i++) {
            Reaction* rea = static_cast<Reaction*>(m->reactions.at(i));
            if (rea != nullptr && rea->name() == reaction) {
                r = rea;
                break;
            }
        }
        if (type == QLatin1String("reaction_added")) {
            if (r == nullptr) {
                r = new Reaction;
                QQmlEngine::setObjectOwnership(r, QQmlEngine::CppOwnership);
                r->setEmojiInfo(ImagesCache::instance()->getEmojiInfo(reaction));
                r->setName(reaction);
                m->reactions.append(r);
            }
            if (!r->m_userIds.contains(userid)) {
                r->m_userIds << userid;
            }
        } else if (type == QLatin1String("reaction_removed")) {
            if (r == nullptr) {
                qCWarning(lcSlackTeamClient) << "reaction" << reaction << "not found for message on channel" << channelid << "time" << ts;
                return;
            }
            r->m_userIds.removeOne(userid);
        }
        messages->updateMessage(m, false);
    }, Qt::QueuedConnection);
}

void SlackTeamClient::parseUserDndChange(const QJsonObject& message) {
    const QString user = message.value("user").toString(m_teamInfo.selfId());
    const QJsonObject status = message.value("dnd_status").toObject();
    if (!status.contains("dnd_enabled") && !status.contains("snooze_enabled"))
        return;

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 start = status.value("next_dnd_start_ts").toInteger();
    const qint64 end = status.value("next_dnd_end_ts").toInteger();
    const bool scheduled = status.value("dnd_enabled").toBool()
                           && start <= now && (end == 0 || now < end);
    const bool snoozing = status.value("snooze_enabled").toBool();
    const qint64 until = qMax(scheduled ? end : 0, snoozing ? status.value("snooze_endtime").toInteger() : 0);
    emit usersPresenceChanged({user}, scheduled || snoozing ? QStringLiteral("dnd_on") : QStringLiteral("dnd_off"),
                              until > now ? QDateTime::fromSecsSinceEpoch(until) : QDateTime());
}

void SlackTeamClient::parsePresenceChange(const QJsonObject& message)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    //qDebug().noquote() << QJsonDocument(message).toJson() << force;

    QStringList _userIds;
    const QJsonValue& _userValue = message.value(QStringLiteral("user"));
    if (!_userValue.isUndefined()) {
        _userIds << _userValue.toString();
    } else {
        const QJsonValue& _usersValue = message.value(QStringLiteral("users"));
        if (!_usersValue.isUndefined()) {
            for (const auto& jsonUser : _usersValue.toArray()) {
                _userIds << jsonUser.toString();
            }
        }
    }
    //if no users mentioned, its for self user
    if (_userIds.isEmpty()) {
        _userIds << m_teamInfo.selfId();
    }

    const QString& presence = message.value(QStringLiteral("presence")).toString();
    //qWarning() << "presence" << presence << force;
    emit usersPresenceChanged(_userIds, presence);
}

void SlackTeamClient::parseNotification(const QJsonObject& message)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QString channel = message.value(QStringLiteral("subtitle")).toString();
    QString content = message.value(QStringLiteral("content")).toString();

    QString channelId = message.value(QStringLiteral("channel")).toString();
    QString title;

    if (channelId.startsWith(QLatin1Char('C')) || channelId.startsWith(QLatin1Char('G'))) {
        title = QString(tr("New message in %1")).arg(channel);
    } else if (channelId.startsWith("D")) {
        title = QString(tr("New message from %1")).arg(channel);
    } else {
        title = QString(tr("New message"));
    }

    emit desktopNotification(m_teamInfo.teamId(), channelId, title, content);
}

bool SlackTeamClient::isOk(const QNetworkReply *reply)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    if (!reply) {
        return false;
    }
    int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (statusCode / 100 == 2) {
        return true;
    } else {
        if (statusCode == 429) {
            qCDebug(lcSlackTeamClient) << "too many requests";
            for (const QByteArray &h : reply->rawHeaderList()) {
                qCDebug(lcSlackTeamClient) << h << reply->rawHeader(h);
            }
        }
        qCDebug(lcSlackTeamClient) << statusCode << reply->errorString() << reply;
        return false;
    }
}

bool SlackTeamClient::isError(QJsonObject &data)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    if (data.isEmpty()) {
        qCWarning(lcSlackTeamClient) << "No data received";
        return true;
    }

    bool ok = data.value(QStringLiteral("ok")).toBool(false);

    if (ok) {
        return false;
    }

    qCDebug(lcSlackTeamClient) << "error" << data;
    data["domain"] = "Slack error";
    const QString& sl_err = data.value("error").toString();
    data["error_str"] = kSlackErrors.value(sl_err);
    if (data.value("error_str").toString().isEmpty()) {
        data["error_str"] = sl_err;
    }
    emit error(data);
    return true;
}

QJsonObject SlackTeamClient::getResult(QNetworkReply *reply)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QJsonObject errorJson;
    if (!isOk(reply)) {
        qCWarning(lcSlackTeamClient) << "network error";
        errorJson["ok"] = false;
        errorJson["domain"] = "Network error";
        errorJson["error_str"] = reply->errorString() +
                QString(". HTTP code: %1").arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
        emit error(errorJson);
        return errorJson;
    }

    QJsonParseError error;
    const QByteArray& baData = reply->readAll();

    if (baData.isEmpty()) {
        qCWarning(lcSlackTeamClient) << "No data returned";
        return QJsonObject();
    }
    QJsonDocument document = QJsonDocument::fromJson(baData, &error);

    if (error.error != QJsonParseError::NoError) {
        return QJsonObject();
    }

    return document.object();
}

void SlackTeamClient::applyAuthHeaders(QNetworkRequest &request) const
{
    SlackSecurity::applySlackAuthHeaders(request, m_teamInfo.teamToken(), m_teamInfo.teamCookie());
}

QNetworkReply *SlackTeamClient::executeGet(const QString& method, const QMap<QString, QString>& params, const QVariant& attribute)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QUrlQuery query;

    foreach (const QString key, params.keys()) {
        query.addQueryItem(key, params.value(key));
    }

    QUrl url(QStringLiteral("https://slack.com/api/") + method);
    if (!query.isEmpty())
        url.setQuery(query);
    QNetworkRequest request(url);
    applyAuthHeaders(request);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QVariant(int(QNetworkRequest::AlwaysNetwork)));
    if (attribute.isValid()) {
        request.setAttribute(QNetworkRequest::User, attribute);
    }

    return networkAccessManager->get(request);
}

QNetworkReply *SlackTeamClient::executePost(const QString& method, const QByteArray &data)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QUrl url(QStringLiteral("https://slack.com/api/") + method);
    QNetworkRequest request(url);
    applyAuthHeaders(request);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json; charset=utf-8"));
    request.setHeader(QNetworkRequest::ContentLengthHeader, data.length());

    return networkAccessManager->post(request, data);
}

QNetworkReply *SlackTeamClient::executePost(const QString& method, const QMap<QString, QString> &data)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QUrlQuery query;

    foreach (const QString key, data.keys()) {
        query.addQueryItem(key, data.value(key));
    }

    QUrl params;
    params.setQuery(query);
    // replace '+' manually, since QUrl does not replacing it
    QByteArray body = params.toEncoded().replace('+', "%2B");
    body.remove(0, 1);

    QUrl url(QStringLiteral("https://slack.com/api/") + method);
    QNetworkRequest request(url);
    applyAuthHeaders(request);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    request.setHeader(QNetworkRequest::ContentLengthHeader, body.length());

    return networkAccessManager->post(request, body);
}

QNetworkReply *SlackTeamClient::executePostWithFile(const QString& method, const QMap<QString, QString> &formdata,
                                                    QFile *file, const QString& fileFormData)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QHttpMultiPart *dataParts = new QHttpMultiPart(QHttpMultiPart::FormDataType);

    QHttpPart filePart;
    //set content type
    QFileInfo _fi(*file);
    const QString& ext = _fi.completeSuffix().toLower();
    if (ext == QLatin1String("gif")) {
        filePart.setHeader(QNetworkRequest::ContentTypeHeader, "image/gif");
    } else if (ext == QLatin1String("png")) {
        filePart.setHeader(QNetworkRequest::ContentTypeHeader, "image/png");
    } else if (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg")) {
        filePart.setHeader(QNetworkRequest::ContentTypeHeader, "image/jpeg");
    } else if (ext == QLatin1String("webp")) {
        filePart.setHeader(QNetworkRequest::ContentTypeHeader, "image/webp");
    } else if (ext == QLatin1String("mp4") || ext == QLatin1String("m4v")) {
        filePart.setHeader(QNetworkRequest::ContentTypeHeader, "video/mp4");
    } else if (ext == QLatin1String("mov")) {
        filePart.setHeader(QNetworkRequest::ContentTypeHeader, "video/quicktime");
    } else if (ext == QLatin1String("webm")) {
        filePart.setHeader(QNetworkRequest::ContentTypeHeader, "video/webm");
    } else if (ext == QLatin1String("mkv")) {
        filePart.setHeader(QNetworkRequest::ContentTypeHeader, "video/x-matroska");
    } else if (ext == QLatin1String("avi")) {
        filePart.setHeader(QNetworkRequest::ContentTypeHeader, "video/x-msvideo");
    }
    const QString safeName = SlackSecurity::sanitizeFilename(file->fileName());
    if (fileFormData.isEmpty()) {
        filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                           QStringLiteral("form-data; name=\"file\"; filename=\"%1\"").arg(safeName));
    } else {
        filePart.setHeader(QNetworkRequest::ContentDispositionHeader, fileFormData);
    }

    filePart.setBodyDevice(file);
    dataParts->append(filePart);

    foreach (const QString key, formdata.keys()) {
        QHttpPart data;
        data.setHeader(QNetworkRequest::ContentDispositionHeader, QStringLiteral("form-data; name=\"") +
                       key.toUtf8() + QLatin1Char('"'));
        data.setBody(formdata.value(key).toUtf8());
        dataParts->append(data);
    }

    QUrl url(QStringLiteral("https://slack.com/api/") + method);
    QNetworkRequest request(url);
    request.setTransferTimeout(120000);
    applyAuthHeaders(request);

    qCDebug(lcSlackTeamClient) << "POST" << url << dataParts;

    QNetworkReply *reply = networkAccessManager->post(request, dataParts);
    connect(reply, &QNetworkReply::finished, dataParts, &QObject::deleteLater);

    return reply;
}

void SlackTeamClient::testLogin()
{
    DEBUG_BLOCK(lcSlackTeamClient)

    if (!m_networkAccessible) {
        qCDebug(lcSlackTeamClient) << "Login failed no network";
        emit testConnectionFail(m_teamInfo.teamId());
        return;
    }

    if (m_teamInfo.teamToken().isEmpty()) {
        qCDebug(lcSlackTeamClient) << "Got empty token";
        emit testLoginFail(m_teamInfo.teamId());
        return;
    }

    if ((m_status == LOGGEDIN || m_status == INITED) && config->hasUserInfo()) {
        emit testLoginSuccess(config->userId(), config->teamId(), config->teamName());
        if (m_status == INITED) {
            emit initSuccess(m_teamInfo.teamId());
        }
        return;
    }

    if (m_state == CONNECTED && config->hasUserInfo()) {
        qCDebug(lcSlackTeamClient) << "Already logged in";
        handleTestLoginReply();
    } else {
        QNetworkReply *reply = executeGet("auth.test");
        connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleTestLoginReply);
    }
}

void SlackTeamClient::handleTestLoginReply()
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (reply != nullptr) {
        QJsonObject data = getResult(reply);
        reply->deleteLater();

        if (isError(data)) {
            qCWarning(lcSlackTeamClient) << "Test login failed";
            m_status = LOGINFAILED;
            emit testLoginFail(m_teamInfo.teamId());
            return;
        }
        //qDebug().noquote() << QJsonDocument(data).toJson();

        QString teamId = data.value(QStringLiteral("team_id")).toString();
        QString userId = data.value(QStringLiteral("user_id")).toString();
        QString teamName = data.value(QStringLiteral("team")).toString();
        qCDebug(lcSlackTeamClient) << "Login success" << userId << teamId << teamName;

        config->setUserInfo(userId, teamId, teamName);
    }
    requestTeamInfo();
    requestConversationsList(QString(), true);
    requestUserGroups();
    requestUsersList(QString());
    requestTeamEmojis();

    emit testLoginSuccess(config->userId(), config->teamId(), config->teamName());
    m_status = LOGGEDIN;
}

void SlackTeamClient::requestSharedFiles(int page, const QString& channelId, const QString& userId)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QMap<QString, QString> params;
    if (!channelId.isEmpty()) {
        params.insert(QStringLiteral("channel"), channelId);
    }
    if (!userId.isEmpty()) {
        params.insert(QStringLiteral("user"), userId);
    }
    params.insert(QStringLiteral("count"), QStringLiteral("100"));
    params.insert(QStringLiteral("page"), QString("%1").arg(page));

    QNetworkReply *reply = executeGet(QStringLiteral("files.list"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleTeamFilesReply);
}

void SlackTeamClient::requestSharedFileInfo(const QString &fileId)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QMap<QString, QString> params;
    params.insert(QStringLiteral("file"), fileId);

    QNetworkReply *reply = executeGet(QStringLiteral("files.info"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleTeamFilesReply);
}

void SlackTeamClient::handleTeamFilesReply()
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    QJsonObject data = getResult(reply);
    reply->deleteLater();

    if (isError(data)) {
        return;
    }
    UsersModel* _users = m_teamInfo.users();
    QList<FileShare*> _list;
    const QJsonObject& paging = data.value(QStringLiteral("paging")).toObject();
    //qDebug().noquote() << "paging" << QJsonDocument(paging).toJson();
    int _total = paging.value(QStringLiteral("total")).toInt(1);
    int _page = paging.value(QStringLiteral("page")).toInt(1);
    int _pages = paging.value(QStringLiteral("pages")).toInt(1);
    const QJsonValue& jsonfilesVal = data.value(QStringLiteral("files"));
    if (!jsonfilesVal.isUndefined()) {
        const QJsonArray& jsonfiles = jsonfilesVal.toArray();
        for (const QJsonValue& jsonfile : jsonfiles) {
            //qDebug().noquote() << "file share" << QJsonDocument(jsonfile.toObject()).toJson();
            FileShare* fileshare = new FileShare;
            fileshare->setData(jsonfile.toObject());
            QQmlEngine::setObjectOwnership(fileshare, QQmlEngine::CppOwnership);
            fileshare->moveToThread(qApp->thread());
            fileshare->m_user = _users ? _users->user(fileshare->m_userId) : nullptr;
            _list.append(fileshare);
        }
    } else {
        const QJsonValue& jsonfileVal = data.value(QStringLiteral("file"));
        if (!jsonfileVal.isUndefined()) {
            //qDebug().noquote() << "file share" << QJsonDocument(jsonfile.toObject()).toJson();
            FileShare* fileshare = new FileShare;
            fileshare->setData(jsonfileVal.toObject());
            QQmlEngine::setObjectOwnership(fileshare, QQmlEngine::CppOwnership);
            fileshare->moveToThread(qApp->thread());
            fileshare->m_user = _users ? _users->user(fileshare->m_userId) : nullptr;
            _list.append(fileshare);
        }
    }
    qCDebug(lcSlackTeamClient) << "file shares for team:" << _list.size() << _page << _pages << _total;
    emit fileSharesReceived(_list, _total, _page, _pages);
}

void SlackTeamClient::searchMessages(const QString &searchString, int page, quint64 generation)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QMap<QString, QString> params;
    params.insert(QStringLiteral("query"), searchString);
    params.insert(QStringLiteral("highlight"), QStringLiteral("false"));
    params.insert(QStringLiteral("sort"), QStringLiteral("timestamp"));
    params.insert(QStringLiteral("count"), QStringLiteral("100"));
    params.insert(QStringLiteral("page"), QString("%1").arg(page));

    QNetworkReply *reply = executeGet(QStringLiteral("search.messages"), params);
    reply->setProperty("searchGeneration", QVariant::fromValue(generation));
    reply->setProperty("searchQuery", searchString);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleSearchMessagesReply);
}

void SlackTeamClient::handleSearchMessagesReply()
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    const quint64 generation = reply ? reply->property("searchGeneration").toULongLong() : 0;
    const QString requestedQuery = reply ? reply->property("searchQuery").toString() : QString();
    QJsonObject data = getResult(reply);
    reply->deleteLater();

    if (isError(data)) {
        emit searchMessagesReceived(QJsonArray(), 0, requestedQuery, 1, 1, generation);
        return;
    }

    QString query = data.value(QStringLiteral("query")).toString();
    const QJsonObject& messages = data.value(QStringLiteral("messages")).toObject();
    const QJsonObject& paging = messages.value(QStringLiteral("paging")).toObject();
    int _total = messages.value(QStringLiteral("total")).toInt();
    int _page = paging.value(QStringLiteral("page")).toInt();
    int _pages = paging.value(QStringLiteral("pages")).toInt();
    emit searchMessagesReceived(messages.value(QStringLiteral("matches")).toArray(), _total, query, _page, _pages, generation);
}

void SlackTeamClient::startClient()
{
    DEBUG_BLOCK(lcSlackTeamClient)

    qCDebug(lcSlackTeamClient) << "Start init" << QThread::currentThread();
    QMap<QString, QString> params;
    params.insert(QStringLiteral("batch_presence_aware"), QStringLiteral("1"));
    params.insert(QStringLiteral("presence_sub"), QStringLiteral("true"));
    QNetworkReply *reply = executeGet(QStringLiteral("rtm.connect"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleStartReply);
}

void SlackTeamClient::handleStartReply()
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    const QString loadKey = reply ? reply->property("loadKey").toString() : QString();
    if (!loadKey.isEmpty()) {
        m_loadingMessages.remove(loadKey);
    }

    QJsonObject data = getResult(reply);
    reply->deleteLater();

    if (isError(data)) {
        qCDebug(lcSlackTeamClient) << "Start result error";
        setState(ClientStates::DISCONNECTED);
        emit disconnected(m_teamInfo.teamId());
        scheduleReconnect();

        if (data.isEmpty()) {
            emit initFail(m_teamInfo.teamId(), tr("No data received from server"));
        } else {
            qCDebug(lcSlackTeamClient) << "data error" << data;
            emit initFail(m_teamInfo.teamId(), tr("Wat"));
        }
        return;
    }

    m_teamInfo.parseSelfData(data.value("self").toObject());
    //subscribe on self presence events
    loadConversationStars();
    requestPresence(m_teamInfo.selfId());
    requestUserInfoById(m_teamInfo.selfId());

    QUrl url(data.value(QStringLiteral("url")).toString());
    stream->listen(url, m_teamInfo.teamCookie());
    m_status = STARTED;
    qCDebug(lcSlackTeamClient) << "connect success" << QThread::currentThread();
}

QStringList SlackTeamClient::getNickSuggestions(const QString &currentText, const int cursorPosition)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    int whitespaceAfter = currentText.indexOf(' ', cursorPosition, Qt::CaseInsensitive);
    if (whitespaceAfter < cursorPosition) {
        whitespaceAfter = currentText.length();
    }

    int whitespaceBefore = currentText.lastIndexOf(' ', cursorPosition - 1, Qt::CaseInsensitive);
    if (whitespaceBefore < 0) {
        whitespaceBefore = 0;
    } else {
        whitespaceBefore++;
    }

    QString relevant = currentText.mid(whitespaceBefore, whitespaceAfter- whitespaceBefore);
    if (relevant.startsWith("@")) {
        relevant.remove(0, 1);
    }

    QStringList nicks;
    for (QPointer<SlackUser> user : m_teamInfo.users()->users()) {
        const QString nick = user->username();
        if (!nick.isEmpty()) {
            if (relevant.isEmpty()) {
                nicks.append(nick);
            } else if (nick.contains(relevant, Qt::CaseInsensitive)) {
                nicks.append(nick);
            }
        }
    }

    return nicks;
}

ChatsModel *SlackTeamClient::currentChatsModel()
{
    DEBUG_BLOCK(lcSlackTeamClient);
    return m_teamInfo.chats();
}

bool SlackTeamClient::isOnline() const
{
    DEBUG_BLOCK(lcSlackTeamClient);
    return stream && stream->isConnected();
}

bool SlackTeamClient::isDevice() const
{
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    return true;
#else
    return false;
#endif
}

void SlackTeamClient::onFetchMoreSearchData(const QString &query, int page)
{
    searchMessages(query, page);
}

QString SlackTeamClient::lastChannel()
{
    DEBUG_BLOCK(lcSlackTeamClient)
    QString _lastChannel = m_teamInfo.lastChannel();
    if (_lastChannel.isEmpty()) {
        ChatsModel* _chatsModel = m_teamInfo.chats();
        if (_chatsModel != nullptr) {
            Chat* _generalChat = _chatsModel->generalChat();
            if (_generalChat != nullptr) {
                qCDebug(lcSlackTeamClient) << "taken general chat";
                _lastChannel = _generalChat->id;
            } else if (_chatsModel->rowCount() > 0){
                qCDebug(lcSlackTeamClient) << "taken 1st chat";
                _lastChannel = _chatsModel->chat(0)->id;
            }
        }
    } else {
        qCDebug(lcSlackTeamClient) << "taken last chat for team" << m_teamInfo.name();
    }

    qCDebug(lcSlackTeamClient) << "last channel" << _lastChannel;
    return _lastChannel;
}

QString SlackTeamClient::historyMethod(const ChatsModel::ChatType type)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    if (type == ChatsModel::Channel) {
        return QStringLiteral("conversations.history");
    } else if (type == ChatsModel::Group) {
        return QStringLiteral("groups.history");
    } else if (type == ChatsModel::MultiUserConversation) {
        return QStringLiteral("mpim.history");
    } else if (type == ChatsModel::Conversation) {
        return QStringLiteral("im.history");
    } else {
        return QStringLiteral("");
    }
}

void SlackTeamClient::publishConversationStars()
{
    auto *model = m_teamInfo.chats();
    QMetaObject::invokeMethod(model, [model, ids = m_conversationStars] {
        model->setStarredConversations(ids);
    }, Qt::QueuedConnection);
}

void SlackTeamClient::applyConversationStar(const QString &id, bool starred)
{
    if (id.isEmpty())
        return;
    if (m_loadingStarList)
        m_starChanges.insert(id, starred);
    if (m_conversationStars.contains(id) == starred)
        return;
    if (starred)
        m_conversationStars.insert(id);
    else
        m_conversationStars.remove(id);
    publishConversationStars();
}

void SlackTeamClient::loadConversationStars(const QString &cursor)
{
    if (cursor.isEmpty()) {
        ++m_starGeneration;
        m_loadingStars.clear();
        m_starChanges.clear();
        m_loadingStarList = true;
    }
    QMap<QString, QString> params{{QStringLiteral("limit"), QStringLiteral("200")}};
    if (!cursor.isEmpty())
        params.insert(QStringLiteral("cursor"), cursor);
    auto *reply = executeGet(QStringLiteral("stars.list"), params);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation = m_starGeneration] {
        const auto data = getResult(reply);
        reply->deleteLater();
        if (generation != m_starGeneration)
            return;
        if (!data.value(QStringLiteral("ok")).toBool()) {
            m_loadingStarList = false;
            return;
        }
        for (const auto &item : data.value(QStringLiteral("items")).toArray()) {
            const QString id = starConversationId(item.toObject());
            if (!id.isEmpty())
                m_loadingStars.insert(id);
        }
        const QString next = data.value(QStringLiteral("response_metadata")).toObject()
                                 .value(QStringLiteral("next_cursor")).toString();
        if (!next.isEmpty()) {
            loadConversationStars(next);
            return;
        }
        for (auto it = m_starChanges.cbegin(); it != m_starChanges.cend(); ++it) {
            if (it.value())
                m_loadingStars.insert(it.key());
            else
                m_loadingStars.remove(it.key());
        }
        m_loadingStarList = false;
        m_conversationStars = std::move(m_loadingStars);
        publishConversationStars();
    });
}

void SlackTeamClient::setConversationStar(const QString &id, bool starred)
{
    auto *reply = executePost(starred ? QStringLiteral("stars.add") : QStringLiteral("stars.remove"),
                              {{QStringLiteral("channel"), id}});
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, starred] {
        auto data = getResult(reply);
        reply->deleteLater();
        const QString error = data.value(QStringLiteral("error")).toString();
        if (error == (starred ? QStringLiteral("already_starred") : QStringLiteral("not_starred"))
            || !isError(data))
            applyConversationStar(id, starred);
    });
}

void SlackTeamClient::joinChannel(const QString& channelId)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QMap<QString, QString> params;
    params.insert(QStringLiteral("channel"), channelId);

    QNetworkReply *reply = executePost(QStringLiteral("conversations.join"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::leaveChannel(const QString& channelId)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QMap<QString, QString> params;
    params.insert(QStringLiteral("channel"), channelId);

    QNetworkReply *reply = executePost(QStringLiteral("conversations.leave"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::archiveChannel(const QString &channelId)
{
    QMap<QString, QString> params;
    params.insert(QStringLiteral("channel"), channelId);

    QNetworkReply *reply = executePost(QStringLiteral("conversations.archive"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::openChat(const QStringList& userIds, const QString& channelId)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QMap<QString, QString> params;
    if (!channelId.isEmpty()) {
        //resume chat
        params.insert(QStringLiteral("channel"), channelId);
    } else {
        params.insert(QStringLiteral("users"), userIds.join(","));
    }
    params.insert(QStringLiteral("return_im"), "true");

    QNetworkReply *reply = executePost(QStringLiteral("conversations.open"), params);
    connect(reply, &QNetworkReply::finished, this, [this, reply, userIds] {
        QJsonObject data = getResult(reply);
        reply->deleteLater();
        if (isError(data)) {
            qCWarning(lcSlackTeamClient) << "Opening direct message failed:" << data.value("error").toString();
            return;
        }
        QJsonObject channel = data.value("channel").toObject();
        const QString id = channel.value("id").toString();
        if (id.isEmpty())
            return;
        if (!channel.contains("user") && userIds.size() == 1)
            channel.insert("user", userIds.first());
        QPointer<SlackTeamClient> self(this);
        QMetaObject::invokeMethod(qApp, [self, id, channel] {
            if (!self || !self->m_teamInfo.chats())
                return;
            ChatsModel *chats = self->m_teamInfo.chats();
            Chat *chat = chats->chat(id);
            if (!chat) {
                chat = new Chat(channel, id.startsWith('D') ? ChatsModel::Conversation
                                                            : ChatsModel::MultiUserConversation);
                QQmlEngine::setObjectOwnership(chat, QQmlEngine::CppOwnership);
                chats->addChat(chat);
            }
            chat->isOpen = true;
            emit self->channelJoined(chat);
        });
    });
}

void SlackTeamClient::handleCreateChatReply()
{
    DEBUG_BLOCK(lcSlackTeamClient)

    qCDebug(lcSlackTeamClient) << "create chat reply";
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    reply->deleteLater();
    QJsonObject data = getResult(reply);

    if (isError(data)) {
        qCDebug(lcSlackTeamClient) << "Chat open failed" << data;
        return;
    }

    createChannelIfNeeded(data.value("channel").toObject());
}

void SlackTeamClient::createChat(const QString& channelName, bool isPrivate)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QMap<QString, QString> params;
    params.insert(QStringLiteral("name"), channelName);
    params.insert(QStringLiteral("is_private"), isPrivate ? "true" : "false");

    QNetworkReply *reply = executePost(QStringLiteral("conversations.create"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCreateChatReply);
}

void SlackTeamClient::closeChat(const QString& chatId)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QMap<QString, QString> params;
    params.insert(QStringLiteral("channel"), chatId);

    QNetworkReply *reply = executePost(QStringLiteral("conversations.close"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::requestTeamInfo()
{
    if (m_teamInfo.domain().isEmpty() || m_teamInfo.name().isEmpty() || m_teamInfo.icons().isEmpty()) {
        QNetworkReply *reply = executeGet(QStringLiteral("team.info"));
        connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleTeamInfoReply);
    } else {
        handleTeamInfoReply();
    }
}

void SlackTeamClient::requestConversationsList(const QString& cursor, bool useUserConversations, bool browseOnly)
{
    if (browseOnly || m_teamInfo.chats() == nullptr || m_teamInfo.chats()->rowCount() == 0 || !cursor.isEmpty()) {
        QMap<QString, QString> params;
        params.insert(QStringLiteral("limit"), QStringLiteral("200"));
        params.insert(QStringLiteral("types"), browseOnly
                                                   ? QStringLiteral("public_channel")
                                                   : QStringLiteral("public_channel,private_channel,mpim,im"));
        params.insert(QStringLiteral("exclude_archived"), QStringLiteral("true"));
        if (!m_teamInfo.teamId().isEmpty()) {
            params.insert(QStringLiteral("team_id"), m_teamInfo.teamId());
        }
        if (!cursor.isEmpty()) {
            params.insert(QStringLiteral("cursor"), cursor);
        }
        const QString method = useUserConversations
                                   ? QStringLiteral("users.conversations")
                                   : QStringLiteral("conversations.list");
        QNetworkReply *reply = executeGet(method, params, useUserConversations);
        reply->setProperty("browseOnly", browseOnly);
        connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleConversationsListReply);
    } else {
        handleConversationsListReply();
    }
}

void SlackTeamClient::loadBrowseableChannels()
{
    if (m_browseableChannelsLoaded) {
        return;
    }
    m_browseableChannelsLoaded = true;
    requestConversationsList(QString(), false, true);
}

void SlackTeamClient::requestConversationMembers(const QString &channelId, const QString &cursor)
{
    QMap<QString, QString> params;
    params.insert(QStringLiteral("limit"), "1000");
    params.insert(QStringLiteral("channel"), channelId);
    if (!cursor.isEmpty()) {
        params.insert(QStringLiteral("cursor"), cursor);
    }
    QNetworkReply *reply = executeGet(QStringLiteral("conversations.members"), params, channelId);

    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleConversationMembersReply);
}

void SlackTeamClient::requestUserGroups()
{
    const auto generation = ++m_userGroupRequest;
    QNetworkReply *reply = executeGet(QStringLiteral("usergroups.list"),
                                      {{QStringLiteral("include_disabled"), QStringLiteral("true")},
                                       {QStringLiteral("include_users"), QStringLiteral("true")},
                                       {QStringLiteral("include_count"), QStringLiteral("true")},
                                       {QStringLiteral("team_id"), m_teamInfo.teamId()}});
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        const QJsonObject result = getResult(reply);
        reply->deleteLater();
        if (generation != m_userGroupRequest || !result.value(QStringLiteral("ok")).toBool())
            return;
        const auto groups = result.value(QStringLiteral("usergroups"));
        if (groups.isArray()) {
            ChatsModel *chats = m_teamInfo.chats();
            QMetaObject::invokeMethod(chats, [chats, groups] { chats->setUserGroups(groups.toArray()); },
                                      Qt::QueuedConnection);
        }
    });
}

void SlackTeamClient::requestUserGroupDetails(const QString &userGroupId, bool refreshGroups,
                                              const QStringList &missingChannelIds)
{
    if (userGroupId.isEmpty()) {
        return;
    }
    if (refreshGroups) {
        requestUserGroups();
    }

    QMap<QString, QString> params;
    params.insert(QStringLiteral("usergroup"), userGroupId);
    params.insert(QStringLiteral("include_disabled"), QStringLiteral("true"));
    if (!m_teamInfo.teamId().isEmpty()) {
        params.insert(QStringLiteral("team_id"), m_teamInfo.teamId());
    }
    QNetworkReply *reply = executeGet(QStringLiteral("usergroups.users.list"), params);
    connect(reply, &QNetworkReply::finished, this, [this, reply, userGroupId] {
        const QJsonObject result = getResult(reply);
        reply->deleteLater();
        if (result.value(QStringLiteral("ok")).toBool()) {
            QStringList userIds;
            const QJsonArray usersArr = result.value(QStringLiteral("users")).toArray();
            userIds.reserve(usersArr.size());
            for (const QJsonValue &val : usersArr) {
                const QString uid = val.toString();
                if (!uid.isEmpty()) {
                    userIds.append(uid);
                }
            }
            ChatsModel *chats = m_teamInfo.chats();
            if (chats != nullptr) {
                QMetaObject::invokeMethod(chats, [chats, userGroupId, userIds] {
                    chats->setUserGroupUsers(userGroupId, userIds);
                }, Qt::QueuedConnection);
            }
        }
        emit userGroupDetailsLoaded(m_teamInfo.teamId(), userGroupId);
    });

    for (const QString &channelId : missingChannelIds) {
        if (channelId.isEmpty()) {
            continue;
        }
        QMap<QString, QString> infoParams;
        infoParams.insert(QStringLiteral("channel"), channelId);
        infoParams.insert(QStringLiteral("include_num_members"), QStringLiteral("true"));
        QNetworkReply *chReply = executeGet(QStringLiteral("conversations.info"), infoParams);
        connect(chReply, &QNetworkReply::finished, this, [this, chReply, channelId] {
            const QJsonObject result = getResult(chReply);
            chReply->deleteLater();
            if (!result.value(QStringLiteral("ok")).toBool()) {
                return;
            }
            const QJsonObject chObj = result.value(QStringLiteral("channel")).toObject();
            const QString name = chObj.value(QStringLiteral("name")).toString();
            if (name.isEmpty()) {
                return;
            }
            const bool isPrivate = chObj.value(QStringLiteral("is_private")).toBool()
                                   || chObj.value(QStringLiteral("is_group")).toBool();
            const QString purpose = chObj.value(QStringLiteral("purpose")).toObject()
                                         .value(QStringLiteral("value")).toString().trimmed();
            const int memberCount = chObj.contains(QStringLiteral("num_members"))
                                        ? chObj.value(QStringLiteral("num_members")).toInt(-1)
                                        : -1;
            ChatsModel *chats = m_teamInfo.chats();
            if (chats != nullptr) {
                QMetaObject::invokeMethod(chats, [chats, channelId, name, isPrivate, purpose, memberCount] {
                    chats->setUserGroupChannelMeta(channelId, name, isPrivate, purpose, memberCount);
                }, Qt::QueuedConnection);
            }
        });
    }
}

void SlackTeamClient::requestUsersList(const QString& cursor, bool huddlesOnly)
{
    //qDebug() << __PRETTY_FUNCTION__ << m_teamInfo.users()->users().count() << "cursor" << cursor;
    if (huddlesOnly || m_teamInfo.users() == nullptr || !m_teamInfo.users()->usersFetched() || !cursor.isEmpty()) {
        QMap<QString, QString> params;
        params.insert(QStringLiteral("limit"), QStringLiteral("1000"));
        if (!m_teamInfo.teamId().isEmpty()) {
            params.insert(QStringLiteral("team_id"), m_teamInfo.teamId());
        }
        if (!cursor.isEmpty()) {
            params.insert(QStringLiteral("cursor"), cursor);
        }
        QNetworkReply *reply = executeGet(QStringLiteral("users.list"), params);
        reply->setProperty("huddlesOnly", huddlesOnly);
        reply->setProperty("huddleGeneration", m_huddleGeneration);
        connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleUsersListReply);
    } else {
        handleUsersListReply();
    }
}

void SlackTeamClient::requestTeamEmojis()
{
    if (m_teamInfo.teamsEmojisUpdated() == false) {
        QNetworkReply *reply = executeGet(QStringLiteral("emoji.list"));
        connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleTeamEmojisReply);
    }
}

void SlackTeamClient::requestPresence(const QString &userId)
{
    requestPresence(QStringList{userId});
}

void SlackTeamClient::requestPresence(const QStringList &userIds)
{
    QMetaObject::invokeMethod(this, [this, userIds] {
        const auto previousSize = m_presenceRequestIds.size();
        for (const QString &id : userIds) {
            if (!id.isEmpty())
                m_presenceRequestIds.insert(id);
        }
        if (m_presenceRequestIds.size() != previousSize && !m_presenceRequestTimer.isActive())
            m_presenceRequestTimer.start(1000);
    }, Qt::QueuedConnection);
}

//void SlackTeamClient::requestGroupsInfo(const QString &channelId)
//{
//    QMap<QString, QString> params;
//    params.insert(QStringLiteral("channel"), channelId);

//    QNetworkReply *reply = executeGet(QStringLiteral("channels.info"), params, channelId);

//    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleConversationInfoReply);
//}

void SlackTeamClient::requestChannelsInfo(const QString &channelId)
{
    QMap<QString, QString> params;
    params.insert(QStringLiteral("channel"), channelId);

    QNetworkReply *reply = executeGet(QStringLiteral("conversations.info"), params, channelId);

    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleChannelsInfoReply);
}

void SlackTeamClient::requestClientCounts()
{
    QMap<QString, QString> params;
    params.insert(QStringLiteral("thread_counts_by_channel"), QStringLiteral("false"));
    params.insert(QStringLiteral("org_wide_aware"), QStringLiteral("true"));
    QNetworkReply *reply = executePost(QStringLiteral("client.counts"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleClientCountsReply);
}

void SlackTeamClient::requestConversationInfo(const QString &channelId)
{
    QMap<QString, QString> params;
    params.insert(QStringLiteral("channel"), channelId);
    params.insert(QStringLiteral("include_num_members"), QStringLiteral("true"));

    QNetworkReply *reply = executeGet(QStringLiteral("conversations.info"), params, channelId);

    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleConversationInfoReply);
}

void SlackTeamClient::requestUserInfoById(const QString& userId)
{
    QMap<QString, QString> params;
    params.insert(QStringLiteral("user"), userId);
    QNetworkReply *reply = executeGet(QStringLiteral("users.info"), params);

    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleUsersInfoReply);
}

void SlackTeamClient::requestUserInfo(SlackUser *user)
{
    QMap<QString, QString> params;
    params.insert(QStringLiteral("user"), user->userId());
    QNetworkReply *reply = executeGet(QStringLiteral("users.info"), params);

    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleUsersInfoReply);
}

void SlackTeamClient::updateUserInfo(SlackUser *user)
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
    updateUserProfile(fields);
}

void SlackTeamClient::updateUserProfile(const QVariantMap &profileFields)
{
    if (profileFields.isEmpty()) {
        return;
    }
    QJsonObject profile;
    static const QStringList stringKeys = {
        QStringLiteral("real_name"),
        QStringLiteral("first_name"),
        QStringLiteral("last_name"),
        QStringLiteral("display_name"),
        QStringLiteral("title"),
        QStringLiteral("phone"),
        QStringLiteral("pronouns"),
        QStringLiteral("status_text"),
        QStringLiteral("status_emoji")
    };
    for (const QString &key : stringKeys) {
        if (profileFields.contains(key)) {
            profile.insert(key, profileFields.value(key).toString());
        }
    }
    if (profileFields.contains(QStringLiteral("status_expiration"))) {
        profile.insert(QStringLiteral("status_expiration"),
                       static_cast<qint64>(profileFields.value(QStringLiteral("status_expiration")).toLongLong()));
    }

    QMap<QString, QString> params;
    params.insert(QStringLiteral("profile"), QString::fromUtf8(QJsonDocument(profile).toJson(QJsonDocument::Compact)));
    QNetworkReply *reply = executePost(QStringLiteral("users.profile.set"), params);
    connect(reply, &QNetworkReply::finished, this, [this, reply, profileFields] {
        QJsonObject result = getResult(reply);
        reply->deleteLater();
        if (!isError(result)) {
            QPointer<SlackTeamClient> self(this);
            QMetaObject::invokeMethod(qApp, [self, profileFields] {
                if (!self) {
                    return;
                }
                if (SlackUser *u = self->m_teamInfo.selfUser()) {
                    if (profileFields.contains(QStringLiteral("status_text"))) {
                        u->setStatus(profileFields.value(QStringLiteral("status_text")).toString());
                    }
                    if (profileFields.contains(QStringLiteral("status_emoji"))) {
                        u->setStatusEmoji(profileFields.value(QStringLiteral("status_emoji")).toString());
                    }
                    if (profileFields.contains(QStringLiteral("real_name"))) {
                        u->setFullName(profileFields.value(QStringLiteral("real_name")).toString());
                    }
                }
            }, Qt::QueuedConnection);
            if (!m_teamInfo.selfId().isEmpty()) {
                requestUserInfoById(m_teamInfo.selfId());
            }
        }
    });
}

void SlackTeamClient::updateUserStatus(const QString &statusText, const QString &statusEmoji, qint64 expiration)
{
    QVariantMap fields;
    fields.insert(QStringLiteral("status_text"), statusText);
    fields.insert(QStringLiteral("status_emoji"), statusEmoji);
    fields.insert(QStringLiteral("status_expiration"), expiration);
    updateUserProfile(fields);
}

void SlackTeamClient::requestUserPreferences()
{
    QNetworkReply *reply = executeGet(QStringLiteral("users.prefs.get"));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const QJsonObject result = getResult(reply);
        reply->deleteLater();
        if (result.value(QStringLiteral("ok")).toBool()) {
            const QVariantMap prefs = result.value(QStringLiteral("prefs")).toObject().toVariantMap();
            emit userPreferencesLoaded(m_teamInfo.teamId(), prefs, true);
        } else {
            emit userPreferencesLoaded(m_teamInfo.teamId(), QVariantMap(), false);
        }
    });
}

void SlackTeamClient::setUserPreference(const QString &key, const QVariant &value)
{
    if (key.isEmpty()) {
        return;
    }
    QString serialized;
    if (value.typeId() == QMetaType::Bool) {
        serialized = value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    } else {
        serialized = value.toString();
    }
    QMap<QString, QString> params;
    params.insert(QStringLiteral("name"), key);
    params.insert(QStringLiteral("value"), serialized);
    QNetworkReply *reply = executePost(QStringLiteral("users.prefs.set"), params);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, value] {
        const QJsonObject result = getResult(reply);
        reply->deleteLater();
        emit userPreferenceUpdated(m_teamInfo.teamId(), key, value, result.value(QStringLiteral("ok")).toBool());
    });
}

void SlackTeamClient::updateUserAvatar(const QString& filePath, int cropSide, int cropX, int cropY)
{
    QMap<QString, QString> data;

    if (cropSide > 0) {
        data.insert(QStringLiteral("crop_w"), QString("%1").arg(cropSide));
    }
    if (cropSide > 0) {
        data.insert(QStringLiteral("crop_x"), QString("%1").arg(cropX));
    }
    if (cropSide > 0) {
        data.insert(QStringLiteral("crop_y"), QString("%1").arg(cropY));
    }

    QFile *file = new QFile(QUrl(filePath).toLocalFile().isEmpty() ? filePath : QUrl(filePath).toLocalFile());
    if (!file->open(QFile::ReadOnly)) {
        qCWarning(lcSlackTeamClient) << "image file not readable" << file->fileName();
        delete file;
        emit postFileFail(m_teamInfo.teamId());
        return;
    }

    const QString safeName = SlackSecurity::sanitizeFilename(file->fileName());
    const QString _fileFormData = QStringLiteral("form-data; name=\"image\"; filename=\"%1\"").arg(safeName);
    QNetworkReply *reply = executePostWithFile(QStringLiteral("users.setPhoto"), data, file, _fileFormData);

    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handlePostFile);
    connect(reply, &QNetworkReply::finished, file, &QObject::deleteLater);
}

void SlackTeamClient::setPresence(bool isAway)
{
    QMap<QString, QString> params;

    params.insert(QStringLiteral("presence"), isAway ? "away" : "auto");
    QNetworkReply *reply = executePost(QStringLiteral("users.setPresence"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::setDnD(int minutes)
{
    QMap<QString, QString> params;

    params.insert(QStringLiteral("num_minutes"), QString("%1").arg(minutes));
    QNetworkReply *reply = executePost(QStringLiteral("dnd.setSnooze"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::cancelDnD()
{
    QMap<QString, QString> params;
    QNetworkReply *reply = executePost(QStringLiteral("dnd.endSnooze"), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

QString SlackTeamClient::userName(const QString &userId) {
    if (teamInfo()->users() == nullptr) {
        return "";
    }

    SlackUser* user = teamInfo()->users()->user(userId);
    if (user == nullptr) {
        return "";
    }
    return user->username();
}

void SlackTeamClient::handleTeamInfoReply()
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (reply != nullptr) {
        QJsonObject data = getResult(reply);
        reply->deleteLater();

        if (isError(data)) {
            qCDebug(lcSlackTeamClient) << "Team info failed" << data;
        } else {
            m_teamInfo.parseTeamInfoData(data.value("team").toObject());
        }
    }
    config->saveTeamInfo(m_teamInfo);
    emit teamInfoChanged(m_teamInfo.teamId());
    qCDebug(lcSlackTeamClient) << __PRETTY_FUNCTION__ << "teaminfo:" << m_teamInfo.name() << m_teamInfo.teamId();
}

void SlackTeamClient::addTeamEmoji(const QString& name, const QString& url) {
    ImagesCache* imagesCache = ImagesCache::instance();
    EmojiInfo *einfo = new EmojiInfo;
    einfo->m_name = name;
    einfo->m_shortNames << name;
    einfo->m_image = url;
    einfo->m_imagesExist |= EmojiInfo::ImageSlackTeam;
    einfo->m_category = EmojiInfo::EmojiCategoryCustom;
    einfo->m_teamId = m_teamInfo.teamId();
    //qDebug() << "adding emoji" << einfo->m_shortNames << einfo->m_image << einfo->m_category;
    imagesCache->addEmoji(einfo);
}

void SlackTeamClient::requestDnDInfo(const QString &userId)
{
    QMap<QString, QString> params;
    params.insert(QStringLiteral("user"), userId);
    QNetworkReply *reply = executeGet(QStringLiteral("dnd.info"), params, userId);

    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleDnDInfoReply);
}

void SlackTeamClient::handleTeamEmojisReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    QJsonObject data = getResult(reply);
    reply->deleteLater();

    if (isError(data)) {
        qCDebug(lcSlackTeamClient) << "Team emoji failed";
    }

    ImagesCache* imagesCache = ImagesCache::instance();
    QJsonObject teamEmojisArr = data.value(QStringLiteral("emoji")).toObject();
    QList<QPair<QString, QString>> aliases;
    for (const QString &name : teamEmojisArr.keys()) {
        QString emoji_url = teamEmojisArr.value(name).toString();
        if (emoji_url.startsWith(QLatin1String("alias:"))) {
            aliases.append({name, emoji_url.mid(6)});
        } else if (!emoji_url.isEmpty()) {
            addTeamEmoji(name, emoji_url);
        }
    }
    for (const auto &alias : aliases) {
        imagesCache->addEmojiAlias(alias.first, alias.second);
    }
    imagesCache->sendEmojisUpdated();
    m_teamInfo.setTeamsEmojisUpdated(true);
}

void SlackTeamClient::loadMessages(const QString& channelId, const QString& latest,
                                   const QString& oldest, const QString &threadTs)
{
    DEBUG_BLOCK(lcSlackTeamClient);
    if (channelId.isEmpty()) {
        qCWarning(lcSlackTeamClient) << __PRETTY_FUNCTION__ << "Empty channel id";
        return;
    }
    QString _latest = latest;
    QString _oldest = oldest;
    ChatsModel* _chatsModel = teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    Chat* chat = _chatsModel->chat(channelId);
    if (chat == nullptr) {
        qCWarning(lcSlackTeamClient) << __PRETTY_FUNCTION__ << "Chat for channel ID" << channelId << "not found";
        return;
    }
    qCDebug(lcSlackTeamClient) << "Loading messages" << channelId << oldest << latest << sender() << chat->lastReadTs();

    // Fetch per-channel metadata/members lazily on first open rather than flooding startup.
    if (!m_fetchedChannelDetails.contains(channelId)) {
        m_fetchedChannelDetails.insert(channelId);
        requestConversationInfo(channelId);
        if (chat->type == ChatsModel::Group || chat->type == ChatsModel::MultiUserConversation) {
            requestConversationMembers(channelId, QString());
        }
    }

    if (_latest.isEmpty() && threadTs.isEmpty() && _oldest.isEmpty()) {
        MessageListModel* mesgs = _chatsModel->messages(channelId);
        //check if send from QML (sender == null)
        if (mesgs != nullptr && sender() == nullptr && mesgs->historyLoaded()) {
            // requested from QML with no timestamp and there is messages in the model
            // so emit that we already have messages
            // reduced number of requests when switching models
            emit loadMessagesSuccess(m_teamInfo.teamId(), channelId);
            return;
        }
        if (mesgs != nullptr) {
            _latest = mesgs->firstMessageTs();
        }
    }

    const QString loadKey = channelId + QLatin1Char('|') + _latest + QLatin1Char('|') + _oldest + QLatin1Char('|') + threadTs;
    if (m_loadingMessages.contains(loadKey)) {
        return;
    }
    m_loadingMessages.insert(loadKey);

    QMap<QString, QString> params;
    params.insert(QStringLiteral("channel"), channelId);
    const bool isInitialLoad = _latest.isEmpty() && _oldest.isEmpty() && threadTs.isEmpty();
    params.insert(QStringLiteral("limit"), isInitialLoad ? QStringLiteral("30") : QStringLiteral("50"));
    if (threadTs.isEmpty() == false) {
        params.insert(QStringLiteral("ts"), threadTs);
    }
    if (_latest.isEmpty() == false) {
        params.insert(QStringLiteral("latest"), _latest);
        params.insert(QStringLiteral("inclusive"), "0");
    }
    if (_oldest.isEmpty() == false) {
        params.insert(QStringLiteral("oldest"), _oldest);
    }

    QNetworkReply *reply = executeGet(threadTs.isEmpty() ? "conversations.history" :
                                                           "conversations.replies",
                                      params);
    reply->setProperty("threadTs", threadTs);
    reply->setProperty("channelId", channelId);
    reply->setProperty("loadKey", loadKey);

    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleLoadMessagesReply, Qt::QueuedConnection);
}

void SlackTeamClient::loadMessagesAround(const QString &channelId, const QString &targetTs)
{
    DEBUG_BLOCK(lcSlackTeamClient);
    if (channelId.isEmpty() || targetTs.isEmpty()) {
        return;
    }
    ChatsModel *chatsModel = teamInfo()->chats();
    if (chatsModel == nullptr) {
        return;
    }
    Chat *chat = chatsModel->chat(channelId);
    if (chat == nullptr) {
        qCWarning(lcSlackTeamClient) << __PRETTY_FUNCTION__ << "Chat for channel ID" << channelId << "not found";
        return;
    }

    MessageListModel *mesgs = chatsModel->messages(channelId);
    if (mesgs != nullptr && mesgs->rowForTimestamp(targetTs) >= 0) {
        emit loadMessagesSuccess(m_teamInfo.teamId(), channelId);
        return;
    }

    auto dispatchHistory = [this, &channelId](const QMap<QString, QString> &params,
                                              const QString &loadKey,
                                              bool isForwardSlice) {
        if (m_loadingMessages.contains(loadKey)) {
            return;
        }
        m_loadingMessages.insert(loadKey);
        QNetworkReply *reply = executeGet(QStringLiteral("conversations.history"), params);
        reply->setProperty("threadTs", QString());
        reply->setProperty("channelId", channelId);
        reply->setProperty("loadKey", loadKey);
        reply->setProperty("isForwardSlice", isForwardSlice);
        connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleLoadMessagesReply, Qt::QueuedConnection);
    };

    // Fetch the target message itself plus 24 older context messages
    QMap<QString, QString> beforeParams;
    beforeParams.insert(QStringLiteral("channel"), channelId);
    beforeParams.insert(QStringLiteral("latest"), targetTs);
    beforeParams.insert(QStringLiteral("inclusive"), QStringLiteral("1"));
    beforeParams.insert(QStringLiteral("limit"), QStringLiteral("25"));
    dispatchHistory(beforeParams, channelId + QStringLiteral("|around_before|") + targetTs, false);

    // Fetch up to 15 newer context messages right after the target message
    QMap<QString, QString> afterParams;
    afterParams.insert(QStringLiteral("channel"), channelId);
    afterParams.insert(QStringLiteral("oldest"), targetTs);
    afterParams.insert(QStringLiteral("inclusive"), QStringLiteral("0"));
    afterParams.insert(QStringLiteral("limit"), QStringLiteral("15"));
    dispatchHistory(afterParams, channelId + QStringLiteral("|around_after|") + targetTs, true);
}

void SlackTeamClient::handleLoadMessagesReply()
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    const QString loadKey = reply ? reply->property("loadKey").toString() : QString();
    if (!loadKey.isEmpty()) {
        m_loadingMessages.remove(loadKey);
    }

    QJsonObject data = getResult(reply);
    reply->deleteLater();

    if (isError(data)) {
        emit loadMessagesFail(m_teamInfo.teamId());
        return;
    }

    QJsonArray messageList = data.value(QStringLiteral("messages")).toArray();
    const bool isForwardSlice = reply->property("isForwardSlice").toBool();
    bool _hasMore = isForwardSlice ? true : data.value(QStringLiteral("has_more")).toBool(false);

    QString channelId = reply->property("channelId").toString();
    QString threadTs = reply->property("threadTs").toString();
    ChatsModel* _chatsModel = teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    if (!_chatsModel->hasChannel(channelId)) {
        qCWarning(lcSlackTeamClient) << __PRETTY_FUNCTION__ << "Team" << m_teamInfo.teamId() << "does not have channel" << channelId;
        return;
    }

    MessageListModel *messageModel = _chatsModel->messages(channelId);
    if (messageModel == nullptr) {
        emit loadMessagesFail(m_teamInfo.teamId());
        return;
    }
#if 0
        {
            QFile f("msglist_dumps_" + m_teamInfo.name() + "_" + channelId + ".json");
            if (f.open(QIODevice::Append)) {
                f.write(QJsonDocument(data).toJson());
                f.close();
            }
        }
#endif

    QList<Message*> _mlist;
    for (const QJsonValue &messageData : messageList) {
        const QJsonObject& messageObject = messageData.toObject();
        if (messageObject.value(QStringLiteral("subtype")).toString() == "file_comment") {
            continue;
        }
        Message* message = new Message;
        message->setData(messageObject);

        if (message->channel_id.isEmpty()) {
            message->channel_id = channelId;
        }
        _mlist.append(message);
    }
    emit messagesReceived(channelId, _mlist, _hasMore, threadTs);
    messageModel->setHistoryLoaded(true);

    Chat *loadedChat = _chatsModel->chat(channelId);
    qCDebug(lcSlackTeamClient) << "messages loaded for" << channelId << (loadedChat ? loadedChat->name : QString()) << m_teamInfo.teamId() << m_teamInfo.name() << _mlist.count() << "thread ts" << threadTs;
    emit loadMessagesSuccess(m_teamInfo.teamId(), channelId);
}

QString SlackTeamClient::markMethod(ChatsModel::ChatType type)
{
    Q_UNUSED(type);
    return QStringLiteral("conversations.mark");
}

SlackTeamClient::ClientStatus SlackTeamClient::getStatus() const
{
    return m_status.load();
}

void SlackTeamClient::sendUserTyping(const QString &channelId, const QString &threadTs)
{
    QJsonObject typingRequest;
    typingRequest.insert(QStringLiteral("type"), QJsonValue(QStringLiteral("typing")));
    typingRequest.insert(QStringLiteral("channel"), QJsonValue(channelId));
    if (!threadTs.isEmpty())
        typingRequest.insert(QStringLiteral("thread_ts"), threadTs);
    stream->sendMessage(typingRequest);
}

SlackTeamClient::ClientStates SlackTeamClient::getState() const
{
    return m_state.load();
}

void SlackTeamClient::setState(ClientStates state)
{
    if (m_state.exchange(state) != state) {
        emit stateChanged(m_teamInfo.teamId());
    }
}

TeamInfo *SlackTeamClient::teamInfo()
{
    return &m_teamInfo;
}

void SlackTeamClient::markChannel(ChatsModel::ChatType type, const QString& channelId, quint64 time)
{
    Q_UNUSED(time)
    DEBUG_BLOCK(lcSlackTeamClient);

    QString ts;
    QPointer<Chat> chatPtr;
    if (ChatsModel *chats = m_teamInfo.chats()) {
        if (Chat *chat = chats->chat(channelId)) {
            chatPtr = chat;
            if (chat->messagesModel) {
                ts = chat->messagesModel->latestMessageTs();
            }
            if (ts.isEmpty()) {
                ts = chat->lastReadTs();
            }
        }
    }
    if (ts.isEmpty()) {
        qCDebug(lcSlackTeamClient) << "Skipping conversations.mark for" << channelId << "- no message timestamp available yet";
        return;
    }

    if (chatPtr) {
        QPointer<SlackTeamClient> self(this);
        QMetaObject::invokeMethod(qApp, [self, chatPtr, ts] {
            if (!self || !chatPtr) {
                return;
            }
            const bool hadUnreads = chatPtr->hasUnreads || chatPtr->unreadCount > 0
                                    || chatPtr->unreadCountDisplay > 0 || chatPtr->unreadCountPersonal > 0;
            const bool tsChanged = (ts != chatPtr->lastReadTs());
            chatPtr->hasUnreads = false;
            chatPtr->unreadCount = 0;
            chatPtr->unreadCountDisplay = 0;
            chatPtr->unreadCountPersonal = 0;
            if (tsChanged) {
                chatPtr->setLastReadData(ts);
            }
            if (hadUnreads || tsChanged) {
                emit self->channelUpdated(chatPtr.data());
            }
        }, Qt::QueuedConnection);
    }

    QMap<QString, QString> params;
    params.insert(QStringLiteral("channel"), channelId);
    params.insert(QStringLiteral("ts"), ts);

    QNetworkReply *reply = executePost(markMethod(type), params);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::deleteReaction(const QString& channelId, const QString& ts, const QString& reaction)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QMap<QString, QString> data;
    data.insert(QStringLiteral("channel"), channelId);
    data.insert(QStringLiteral("name"), reaction);
    data.insert(QStringLiteral("timestamp"), ts);

    QNetworkReply *reply = executePost(QStringLiteral("reactions.remove"), data);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::requestMessagePermalink(const QString &channelId, const QString &ts)
{
    auto *reply = executeGet(QStringLiteral("chat.getPermalink"), {{"channel", channelId}, {"message_ts", ts}});
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        auto result = getResult(reply);
        reply->deleteLater();
        if (!isError(result)) {
            const QUrl permalink(result.value("permalink").toString());
            if (SlackSecurity::isAllowedAuthUrl(permalink))
                emit messagePermalinkReady(permalink.toString());
        }
    });
}

void SlackTeamClient::addReaction(const QString &channelId, const QString &ts,
                                  const QString &reaction)
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QMap<QString, QString> data;
    data.insert(QStringLiteral("channel"), channelId);
    data.insert(QStringLiteral("name"), reaction);
    data.insert(QStringLiteral("timestamp"), ts);
    QNetworkReply *reply = executePost(QStringLiteral("reactions.add"), data);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::postMessage(const QString& channelId, QString content, const QString &thread_ts,
                                  const QString &blocksJson, const QString &accentColor)
{
    DEBUG_BLOCK(lcSlackTeamClient);
    QMap<QString, QString> data;
    QNetworkReply *reply = nullptr;

    MessageFormatter::replaceTextEmoji(content);

    data.insert(QStringLiteral("channel"), channelId);
    if (!thread_ts.isEmpty()) {
        data.insert(QStringLiteral("thread_ts"), thread_ts);
    }

    if (content.startsWith("/me ")) {
        content.remove("/me ");
        data.insert(QStringLiteral("text"), content);
        reply = executePost(QStringLiteral("chat.meMessage"), data);
    } else if (!accentColor.isEmpty()) {
        QJsonObject att;
        att.insert(QStringLiteral("color"), accentColor);
        att.insert(QStringLiteral("text"), content);
        att.insert(QStringLiteral("mrkdwn_in"), QJsonArray{QStringLiteral("text")});
        data.insert(QStringLiteral("text"), QString());
        data.insert(QStringLiteral("attachments"),
                    QString::fromUtf8(QJsonDocument(QJsonArray{att}).toJson(QJsonDocument::Compact)));
        data.insert(QStringLiteral("as_user"), QStringLiteral("true"));
        data.insert(QStringLiteral("link_names"), QStringLiteral("1"));
        reply = executePost(QStringLiteral("chat.postMessage"), data);
    } else {
        data.insert(QStringLiteral("text"), content);
        if (!blocksJson.isEmpty()) {
            data.insert(QStringLiteral("blocks"), blocksJson);
        }
        data.insert(QStringLiteral("as_user"), QStringLiteral("true"));
        data.insert(QStringLiteral("link_names"), QStringLiteral("1"));
        reply = executePost(QStringLiteral("chat.postMessage"), data);
    }


    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::updateMessage(const QString &channelId, QString content, const QString &slackTs,
                                    const QString &blocksJson)
{
    DEBUG_BLOCK(lcSlackTeamClient);
    QMap<QString, QString> data;
    MessageFormatter::replaceTextEmoji(content);
    data.insert(QStringLiteral("channel"), channelId);
    data.insert(QStringLiteral("text"), content);
    if (!blocksJson.isEmpty()) {
        data.insert(QStringLiteral("blocks"), blocksJson);
    }
    data.insert(QStringLiteral("as_user"), QStringLiteral("true"));
    data.insert(QStringLiteral("link_names"), QStringLiteral("1"));
    data.insert(QStringLiteral("ts"), slackTs);

    QNetworkReply *reply = executePost(QStringLiteral("chat.update"), data);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::deleteMessage(const QString &channelId, const QString &slackTs)
{
    DEBUG_BLOCK(lcSlackTeamClient);
    QMap<QString, QString> data;
    data.insert(QStringLiteral("channel"), channelId);
    data.insert(QStringLiteral("ts"), slackTs);

    data.insert(QStringLiteral("as_user"), QStringLiteral("true"));

    QNetworkReply *reply = executePost(QStringLiteral("chat.delete"), data);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::handleConversationsListReply()
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    QList<Chat*> _chats;
    QString cursor;
    bool usedUserConversations = true;
    bool browseOnly = false;
    if (reply != nullptr) {
        usedUserConversations = reply->request().attribute(QNetworkRequest::User).toBool();
        browseOnly = reply->property("browseOnly").toBool();
        QJsonObject data = getResult(reply);
        reply->deleteLater();

        if (isError(data)) {
            qCWarning(lcSlackTeamClient) << (usedUserConversations ? "users.conversations" : "conversations.list")
                       << "failed:" << data;
            if (usedUserConversations && !browseOnly) {
                qCDebug(lcSlackTeamClient) << "Falling back to conversations.list";
                requestConversationsList(QString(), false, false);
                return;
            }
        }

        cursor = data.value("response_metadata").toObject().value("next_cursor").toString();
        const QJsonArray channels = data.value("channels").toArray();
        if (channels.isEmpty() && usedUserConversations && !browseOnly
            && (m_teamInfo.chats() == nullptr || m_teamInfo.chats()->rowCount() == 0)) {
            qCWarning(lcSlackTeamClient) << "users.conversations returned 0 channels; falling back to conversations.list";
            requestConversationsList(QString(), false, false);
            return;
        }

        for (const QJsonValue& chatValue : channels) {
            Chat* chat = new Chat();
            if (chat == nullptr) {
                qCWarning(lcSlackTeamClient) << __PRETTY_FUNCTION__ << "Error allocating memory for Chat";
                return;
            }
            const QJsonObject chatObj = chatValue.toObject();
            chat->setData(chatObj);
            if ((usedUserConversations || chat->type == ChatsModel::Conversation)
                && chatObj.value(QStringLiteral("is_open")).isUndefined()) {
                chat->isOpen = true;
            }
            QQmlEngine::setObjectOwnership(chat, QQmlEngine::CppOwnership);
            chat->moveToThread(qApp->thread());
            _chats.append(chat);
        }
    }

    QStringList presenceIds;
    for (Chat* chat : _chats) {
        if (chat->type == ChatsModel::Conversation && !chat->user.isEmpty()) {
            presenceIds.append(chat->user);
        }
    }
    emit conversationsDataChanged(_chats, cursor.isEmpty());
    // Subscribe to DM user presence over WebSocket (single lightweight frame)
    if (presenceIds.count() > 0) {
        requestPresence(presenceIds);
    }

    if (!cursor.isEmpty()) {
        requestConversationsList(cursor, usedUserConversations, browseOnly);
    } else if (!browseOnly) {
        requestClientCounts();
        if (m_status != INITED) {
            m_status = INITED;
            emit initSuccess(m_teamInfo.teamId());
        }
    }
}

void SlackTeamClient::handleUsersListReply()
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    QList<QPointer<SlackUser>> _users;
    QString cursor;
    if (reply != nullptr) {
        QJsonObject data = getResult(reply);
        if (isError(data)) {
            qCWarning(lcSlackTeamClient) << "users.list failed:" << data;
        }
        cursor = data.value("response_metadata").toObject().value("next_cursor").toString();
        //qDebug() << __PRETTY_FUNCTION__ << "result" << data;
        reply->deleteLater();
        const bool huddlesOnly = reply->property("huddlesOnly").toBool();
        const bool current = reply->property("huddleGeneration").toInt() == m_huddleGeneration;
        for (const QJsonValue& userValue : data.value("members").toArray()) {
            if (current)
                discoverHuddle(userValue.toObject().value("profile").toObject());
            if (huddlesOnly)
                continue;
            QPointer<SlackUser> user = new SlackUser;
            user->moveToThread(qApp->thread());
            QQmlEngine::setObjectOwnership(user, QQmlEngine::CppOwnership);
            user->setData(userValue.toObject());
            _users.append(user);
        }
        //qDebug() << "got" << _users.count() << "users";
        if (!cursor.isEmpty() && (current || !huddlesOnly))
            requestUsersList(cursor, huddlesOnly);
        if (huddlesOnly)
            return;
    }
    emit usersDataChanged(_users, cursor.isEmpty());
}

void SlackTeamClient::handleConversationMembersReply()
{
    DEBUG_BLOCK(lcSlackTeamClient);

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    const QJsonObject& data = getResult(reply);
    QString cursor = data.value("response_metadata").toObject().value("next_cursor").toString();
    //qDebug() << __PRETTY_FUNCTION__ << "result" << data;
    QString channelId = reply->request().attribute(QNetworkRequest::User).toString();
    //qDebug() << __PRETTY_FUNCTION__ << "channel id" << channelId;
    reply->deleteLater();
    QStringList _members;

    for (const QJsonValue& memberjson : data.value("members").toArray()) {
        _members.append(memberjson.toString());
    }

    emit conversationMembersChanged(channelId, _members, cursor.isEmpty());
    if (!cursor.isEmpty()) {
        requestConversationMembers(channelId, cursor);
    }
}

//used only for number of unread messages. rest info is inconsistent and cant be trusted
void SlackTeamClient::handleChannelsInfoReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    const QJsonObject& data = getResult(reply);
    //qDebug().noquote() << __PRETTY_FUNCTION__ << "result" << data;
    const QString& channelId = reply->request().attribute(QNetworkRequest::User).toString();
    //qDebug() << __PRETTY_FUNCTION__ << "channel id" << channelId;
    reply->deleteLater();
    ChatsModel* _chatsModel = teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }

    Chat* chat = _chatsModel->chat(channelId);
    if (chat != nullptr) {
        const QJsonValue& chatVal = data.value("channel");
        if (chatVal.isUndefined()) {
            qCWarning(lcSlackTeamClient) << "Channel info reply. Chat" << chat->name << "type is undefined";
            return;
        }
        const QJsonObject chatObj = chatVal.toObject();
        const int unreadDisplay = chatObj.value(QStringLiteral("unread_count_display")).toInt(0);
        const int unreadCount = chatObj.value(QStringLiteral("unread_count")).toInt(0);
        const QString lastRead = chatObj.value(QStringLiteral("last_read")).toString();
        QPointer<SlackTeamClient> self(this);
        QPointer<Chat> chatPtr(chat);
        //in GUI thread
        QMetaObject::invokeMethod(qApp, [self, chatPtr, unreadDisplay, unreadCount, lastRead] {
            if (!self || !chatPtr) {
                return;
            }
            chatPtr->unreadCountDisplay = unreadDisplay;
            chatPtr->unreadCount = unreadCount;
            chatPtr->hasUnreads = (unreadDisplay > 0 || unreadCount > 0 || chatPtr->unreadCountPersonal > 0);
            chatPtr->setLastReadData(lastRead);
            emit self->channelUpdated(chatPtr.data());
        });
    }
}

void SlackTeamClient::handleClientCountsReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (reply == nullptr) {
        return;
    }
    QJsonObject data = getResult(reply);
    reply->deleteLater();
    if (isError(data)) {
        qCDebug(lcSlackTeamClient) << "client.counts unavailable:" << data.value(QStringLiteral("error")).toString();
        return;
    }

    struct ChannelCountInfo {
        QString id;
        QString lastRead;
        QString latest;
        QString updated;
        bool hasUnreads { false };
        int mentionCount { 0 };
        int dmCount { 0 };
        bool isIm { false };
    };

    QVector<ChannelCountInfo> entries;
    auto collectArray = [&entries](const QJsonArray &arr, bool isIm) {
        entries.reserve(entries.size() + arr.size());
        for (const QJsonValue &val : arr) {
            const QJsonObject obj = val.toObject();
            const QString id = obj.value(QStringLiteral("id")).toString();
            if (id.isEmpty()) {
                continue;
            }
            ChannelCountInfo info;
            info.id = id;
            info.lastRead = obj.value(QStringLiteral("last_read")).toString();
            const auto latest = obj.value(QStringLiteral("latest"));
            info.latest = latest.toString(latest.toObject().value(QStringLiteral("ts")).toString());
            info.updated = obj.value(QStringLiteral("updated")).toVariant().toString();
            info.hasUnreads = obj.value(QStringLiteral("has_unreads")).toBool(false);
            info.mentionCount = obj.value(QStringLiteral("mention_count")).toInt(0);
            info.dmCount = obj.value(QStringLiteral("dm_count")).toInt(0);
            info.isIm = isIm;
            entries.append(info);
        }
    };

    collectArray(data.value(QStringLiteral("channels")).toArray(), false);
    collectArray(data.value(QStringLiteral("mpims")).toArray(), false);
    collectArray(data.value(QStringLiteral("ims")).toArray(), true);

    if (entries.isEmpty()) {
        return;
    }

    QPointer<SlackTeamClient> self(this);
    QMetaObject::invokeMethod(qApp, [self, entries = std::move(entries)] {
        if (!self) {
            return;
        }
        ChatsModel *chats = self->m_teamInfo.chats();
        if (chats == nullptr) {
            return;
        }
        bool anyOrderChanged = false;
        for (const ChannelCountInfo &info : entries) {
            Chat *chat = chats->chat(info.id);
            if (chat == nullptr) {
                continue;
            }
            bool changed = false;
            if (!info.lastRead.isEmpty() && info.lastRead != QLatin1String("0000000000.000000")
                && info.lastRead != chat->lastReadTs()) {
                chat->setLastReadData(info.lastRead);
                changed = true;
            }
            const quint64 latest = slackTsToInternalTs(info.latest);
            if (latest > chat->lastMessageTime) {
                chat->lastMessageTime = latest;
                changed = true;
            }
            quint64 updated = latest;
            if (!updated && !info.updated.isEmpty()) {
                const quint64 raw = info.updated.toULongLong();
                updated = raw > 100000000000ULL ? (raw / 1000ULL) << 32
                                                  : slackTsToInternalTs(info.updated);
            }
            if (updated > chat->lastUpdated) {
                chat->lastUpdated = updated;
                anyOrderChanged = true;
                changed = true;
            }
            if (info.isIm) {
                const int dmUnreads = info.dmCount > 0 ? info.dmCount : info.mentionCount;
                const bool hasUnreads = info.hasUnreads || dmUnreads > 0;
                if (chat->hasUnreads != hasUnreads || chat->unreadCountDisplay != dmUnreads
                    || chat->unreadCountPersonal != dmUnreads || chat->unreadCount != dmUnreads) {
                    chat->hasUnreads = hasUnreads;
                    chat->unreadCountDisplay = dmUnreads;
                    chat->unreadCount = dmUnreads;
                    chat->unreadCountPersonal = dmUnreads;
                    changed = true;
                }
            } else {
                const int countHint = qMax(info.mentionCount, info.dmCount);
                const bool hasUnreads = info.hasUnreads || countHint > 0;
                const int newDisplay = countHint > 0
                                           ? qMax(chat->unreadCountDisplay, countHint)
                                           : (hasUnreads ? chat->unreadCountDisplay : 0);
                const int newCount = countHint > 0
                                         ? qMax(chat->unreadCount, countHint)
                                         : (hasUnreads ? chat->unreadCount : 0);
                if (chat->hasUnreads != hasUnreads || chat->unreadCountPersonal != countHint
                    || chat->unreadCountDisplay != newDisplay || chat->unreadCount != newCount) {
                    chat->hasUnreads = hasUnreads;
                    chat->unreadCountPersonal = countHint;
                    chat->unreadCountDisplay = newDisplay;
                    chat->unreadCount = newCount;
                    changed = true;
                }
            }
            if (changed) {
                chats->chatChanged(chat);
            }
        }
        if (anyOrderChanged) {
            chats->sortChats();
        }
    }, Qt::QueuedConnection);
}

void SlackTeamClient::doPresenceRequest()
{
    if (stream && stream->isConnected() && !m_presenceRequestIds.isEmpty()) {
        QJsonObject presenceRequest;
        presenceRequest.insert(QStringLiteral("type"), QJsonValue(QStringLiteral("presence_sub")));
        presenceRequest.insert(QStringLiteral("ids"), QJsonValue(QJsonArray::fromStringList(m_presenceRequestIds.values())));
        stream->sendMessage(presenceRequest);
    }
}

void SlackTeamClient::handleConversationInfoReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    const QJsonObject& data = getResult(reply);
    //qDebug().noquote() << __PRETTY_FUNCTION__ << "result" << data;
    const QString& channelId = reply->request().attribute(QNetworkRequest::User).toString();
    //qDebug() << __PRETTY_FUNCTION__ << "channel id" << channelId;
    reply->deleteLater();
    ChatsModel* _chatsModel = teamInfo()->chats();
    if (_chatsModel == nullptr) {
        return;
    }
    Chat* chat = _chatsModel->chat(channelId);
    if (chat != nullptr) {
        QJsonValue chatVal = data.value("channel");
        if (chatVal.isUndefined())
            chatVal = data.value("group");
        if (chatVal.isUndefined()) {
            qCWarning(lcSlackTeamClient) << "Chat" << chat->name << "type is undefined";
            return;
        }

        QPointer<SlackTeamClient> self(this);
        QPointer<Chat> chatPtr(chat);
        const QJsonObject chatObj = chatVal.toObject();
        //in GUI thread
        QMetaObject::invokeMethod(qApp, [self, chatPtr, chatObj] {
            if (!self || !chatPtr) {
                return;
            }
            chatPtr->setData(chatObj);
            emit self->channelUpdated(chatPtr.data());
        });
    }
}

void SlackTeamClient::handleDnDInfoReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    QJsonObject data = getResult(reply);
    //qDebug().noquote() << __PRETTY_FUNCTION__ << "result" << data;
    const QString& userId = reply->request().attribute(QNetworkRequest::User).toString();
    //qDebug() << __PRETTY_FUNCTION__ << "channel id" << channelId;
    reply->deleteLater();
    if (!isError(data) && userId == m_teamInfo.selfId())
        parseUserDndChange({{"user", userId}, {"dnd_status", data}});
}

void SlackTeamClient::handleUsersInfoReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    QJsonObject data = getResult(reply);
    //qDebug().noquote() << __PRETTY_FUNCTION__ << "result" << data;
    reply->deleteLater();
    // invoke on the main thread but dnd info must be requested from this thread
    // after user gets updated
    if (!isError(data)) {
        QPointer<SlackTeamClient> self(this);
        QMetaObject::invokeMethod(qApp, [self, data] {
            if (!self || self->m_teamInfo.users() == nullptr) {
                return;
            }
            const QJsonObject& userObj = data.value(QStringLiteral("user")).toObject();
            QPointer<SlackUser> _user = self->m_teamInfo.users()->updateUser(userObj);
            if (!_user.isNull()) {
                const QString& userId = _user->userId();
                if (_user->presence() == SlackUser::Unknown) {
                    self->requestPresence(userId);
                }
                QMetaObject::invokeMethod(self.data(), [self, userId] {
                    if (self && self->m_teamInfo.selfId() == userId) {
                        self->requestDnDInfo(self->m_teamInfo.selfId());
                    }
                }, Qt::QueuedConnection);
            }
        }, Qt::QueuedConnection);
    }
}

void SlackTeamClient::createChannelIfNeeded(const QJsonObject &channel)
{
    const QString& channelId = channel.value("id").toString();
    if (channel.value("is_im").toBool())
        requestPresence(channel.value("user").toString());

    ChatsModel* _chatsModel = m_teamInfo.chats();
    if (_chatsModel == nullptr) {
        qCWarning(lcSlackTeamClient) << "Chats model not yet allocated";
        return;
    }
    Chat* _chat = _chatsModel->chat(channelId);
    if (_chat == nullptr) {
        _chat = new Chat();
        _chat->moveToThread(qApp->thread());
        QQmlEngine::setObjectOwnership(_chat, QQmlEngine::CppOwnership);
        QPointer<ChatsModel> chatsPtr(_chatsModel);
        // invoke on the main thread
        QMetaObject::invokeMethod(qApp, [chatsPtr, _chat, channel] {
            if (!chatsPtr) {
                delete _chat;
                return;
            }
            _chat->setData(channel);
            chatsPtr->addChat(_chat);
        });
    }
}

void SlackTeamClient::handleCommonReply()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    QJsonObject data = getResult(reply);
    const bool error = isError(data);
    if (error) {
        qCWarning(lcSlackTeamClient) << "Common reply error:" << data;
    }
    reply->deleteLater();
}

void SlackTeamClient::postFile(const QString& channelId, const QString& filePath,
                            const QString& title, const QString& comment, const QString &threadTs)
{
    DEBUG_BLOCK(lcSlackTeamClient);

    const QString localPath = QUrl(filePath).toLocalFile().isEmpty() ? filePath : QUrl(filePath).toLocalFile();
    const QFileInfo fi(localPath);
    if (!fi.exists() || !fi.isFile() || !fi.isReadable()) {
        qCWarning(lcSlackTeamClient) << "file not readable:" << localPath;
        emit postFileFail(m_teamInfo.teamId());
        return;
    }

    const QString safeName = SlackSecurity::sanitizeFilename(fi.fileName());
    const qint64 fileSize = fi.size();
    const QString effectiveTitle = title.isEmpty() ? safeName : title;

    QMap<QString, QString> urlParams;
    urlParams.insert(QStringLiteral("filename"), safeName);
    urlParams.insert(QStringLiteral("length"), QString::number(fileSize));

    QNetworkReply *urlReply = executeGet(QStringLiteral("files.getUploadURLExternal"), urlParams);
    connect(urlReply, &QNetworkReply::finished, this,
            [this, urlReply, channelId, localPath, safeName, effectiveTitle, comment, threadTs]() {
        const QJsonObject urlData = getResult(urlReply);
        urlReply->deleteLater();

        if (!urlData.value(QStringLiteral("ok")).toBool(false)) {
            // Fallback to legacy files.upload if external upload endpoint is unavailable
            QMap<QString, QString> legacyData;
            legacyData.insert(QStringLiteral("channels"), channelId);
            if (!effectiveTitle.isEmpty()) {
                legacyData.insert(QStringLiteral("title"), effectiveTitle);
            }
            if (!comment.isEmpty()) {
                legacyData.insert(QStringLiteral("initial_comment"), comment);
            }
            if (!threadTs.isEmpty()) {
                legacyData.insert(QStringLiteral("thread_ts"), threadTs);
            }
            QFile *legacyFile = new QFile(localPath);
            if (!legacyFile->open(QFile::ReadOnly)) {
                delete legacyFile;
                emit postFileFail(m_teamInfo.teamId());
                return;
            }
            QNetworkReply *legacyReply = executePostWithFile(QStringLiteral("files.upload"), legacyData, legacyFile);
            connect(legacyReply, &QNetworkReply::finished, this, &SlackTeamClient::handlePostFile);
            connect(legacyReply, &QNetworkReply::finished, legacyFile, &QObject::deleteLater);
            return;
        }

        const QUrl uploadUrl(urlData.value(QStringLiteral("upload_url")).toString());
        const QString fileId = urlData.value(QStringLiteral("file_id")).toString();
        if (!SlackSecurity::isAllowedAuthUrl(uploadUrl) || fileId.isEmpty()) {
            qCWarning(lcSlackTeamClient) << "Invalid Slack upload URL or file_id";
            emit postFileFail(m_teamInfo.teamId());
            return;
        }

        QFile *file = new QFile(localPath);
        if (!file->open(QFile::ReadOnly)) {
            qCWarning(lcSlackTeamClient) << "file not readable for upload:" << localPath;
            delete file;
            emit postFileFail(m_teamInfo.teamId());
            return;
        }

        QNetworkRequest uploadReq(uploadUrl);
        uploadReq.setTransferTimeout(120000);
        uploadReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
        uploadReq.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));
        uploadReq.setHeader(QNetworkRequest::ContentLengthHeader, file->size());

        QNetworkReply *uploadReply = networkAccessManager->post(uploadReq, file);
        connect(uploadReply, &QNetworkReply::finished, file, &QObject::deleteLater);
        connect(uploadReply, &QNetworkReply::finished, this,
                [this, uploadReply, channelId, fileId, effectiveTitle, comment, threadTs]() {
            const bool ok = (uploadReply->error() == QNetworkReply::NoError);
            uploadReply->deleteLater();
            if (!ok) {
                qCWarning(lcSlackTeamClient) << "External file upload failed:" << uploadReply->errorString();
                emit postFileFail(m_teamInfo.teamId());
                return;
            }

            QJsonObject fileEntry;
            fileEntry.insert(QStringLiteral("id"), fileId);
            fileEntry.insert(QStringLiteral("title"), effectiveTitle);

            QMap<QString, QString> completeData;
            completeData.insert(QStringLiteral("files"),
                                QString::fromUtf8(QJsonDocument(QJsonArray{fileEntry}).toJson(QJsonDocument::Compact)));
            completeData.insert(QStringLiteral("channel_id"), channelId);
            if (!comment.isEmpty()) {
                completeData.insert(QStringLiteral("initial_comment"), comment);
            }
            if (!threadTs.isEmpty()) {
                completeData.insert(QStringLiteral("thread_ts"), threadTs);
            }
            QNetworkReply *completeReply = executePost(QStringLiteral("files.completeUploadExternal"), completeData);
            connect(completeReply, &QNetworkReply::finished, this, &SlackTeamClient::handlePostFile);
        });
    });
}

void SlackTeamClient::deleteFile(const QString &fileId)
{
    QMap<QString, QString> data;
    data.insert(QStringLiteral("file"), fileId);
    QNetworkReply *reply = executePost(QStringLiteral("files.delete"), data);
    connect(reply, &QNetworkReply::finished, this, &SlackTeamClient::handleCommonReply);
}

void SlackTeamClient::handlePostFile()
{
    DEBUG_BLOCK(lcSlackTeamClient)

    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    const QString loadKey = reply ? reply->property("loadKey").toString() : QString();
    if (!loadKey.isEmpty()) {
        m_loadingMessages.remove(loadKey);
    }

    QJsonObject data = getResult(reply);
    qCDebug(lcSlackTeamClient) << "Post file result" << data;

    if (isError(data)) {
        emit postFileFail(m_teamInfo.teamId());
    } else {
        emit postFileSuccess(m_teamInfo.teamId());
    }

    reply->deleteLater();
}
