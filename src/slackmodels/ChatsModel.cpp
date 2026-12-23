#include <QLoggingCategory>
#include "ChatsModel.h"

#include <algorithm>
#include <QDebug>
#include <QJsonObject>
#include <QJsonDocument>
#include <QQmlEngine>
#include <QDateTime>
#include <QJsonArray>

Q_STATIC_LOGGING_CATEGORY(lcChat, "slaq.Chat")
Q_STATIC_LOGGING_CATEGORY(lcChatsModel, "slaq.ChatsModel")

ChatsModel::ChatsModel(const QString &selfId, QObject *parent, UsersModel *networkUsers) : QAbstractListModel(parent),
    m_networkUsers(networkUsers), m_selfId(selfId) {
    connect(m_networkUsers, &UsersModel::dataChanged, this, &ChatsModel::onUsersDataChanged);
}

ChatsModel::~ChatsModel()
{
    qDeleteAll(m_chats);
    m_chats.clear();
    m_chatIds.clear();
    m_rowById.clear();
}

QString ChatsModel::userGroupName(const QString &id) const
{
    const auto it = m_userGroups.constFind(id);
    if (it == m_userGroups.constEnd())
        return {};
    return !it->name.isEmpty() ? it->name : it->handle;
}

QString ChatsModel::userGroupHandle(const QString &id) const
{
    const auto it = m_userGroups.constFind(id);
    if (it == m_userGroups.constEnd())
        return {};
    return !it->handle.isEmpty() ? it->handle : it->name;
}

QStringList ChatsModel::userGroupChannelIds(const QString &id) const
{
    const auto it = m_userGroups.constFind(id);
    return it != m_userGroups.constEnd() ? it->channelIds : QStringList();
}

void ChatsModel::setUserGroups(const QJsonArray &groups)
{
    QHash<QString, UserGroupInfo> parsed;
    for (const auto &entry : groups) {
        const QJsonObject group = entry.toObject();
        const QString id = group.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            continue;
        UserGroupInfo info;
        info.id = id;
        info.handle = group.value(QStringLiteral("handle")).toString().trimmed();
        info.name = group.value(QStringLiteral("name")).toString().trimmed();
        if (info.name.isEmpty())
            info.name = info.handle;
        if (info.name.isEmpty())
            continue;
        info.description = group.value(QStringLiteral("description")).toString().trimmed();
        info.userCount = group.value(QStringLiteral("user_count")).toInt();
        info.disabled = group.value(QStringLiteral("date_delete")).toInt() > 0;

        if (group.contains(QStringLiteral("users"))) {
            const QJsonArray usersArr = group.value(QStringLiteral("users")).toArray();
            for (const QJsonValue &u : usersArr) {
                const QString uid = u.toString();
                if (!uid.isEmpty() && !info.userIds.contains(uid))
                    info.userIds.append(uid);
            }
        } else if (m_userGroups.contains(id)) {
            info.userIds = m_userGroups.value(id).userIds;
        }
        info.userCount = qMax(info.userCount, static_cast<int>(info.userIds.size()));

        const QJsonObject prefs = group.value(QStringLiteral("prefs")).toObject();
        const auto collectChannels = [&info](const QJsonArray &arr) {
            for (const QJsonValue &val : arr) {
                const QString cid = val.toString();
                if (!cid.isEmpty() && !info.channelIds.contains(cid))
                    info.channelIds.append(cid);
            }
        };
        collectChannels(prefs.value(QStringLiteral("channels")).toArray());
        collectChannels(prefs.value(QStringLiteral("groups")).toArray());

        parsed.insert(id, info);
    }
    if (parsed != m_userGroups) {
        m_userGroups.swap(parsed);
        emit userGroupsChanged();
    }
}

void ChatsModel::setUserGroupUsers(const QString &groupId, const QStringList &userIds)
{
    if (groupId.isEmpty())
        return;
    UserGroupInfo &info = m_userGroups[groupId];
    if (info.id.isEmpty())
        info.id = groupId;
    QStringList deduped;
    deduped.reserve(userIds.size());
    for (const QString &uid : userIds) {
        if (!uid.isEmpty() && !deduped.contains(uid))
            deduped.append(uid);
    }
    const int newCount = qMax(info.userCount, static_cast<int>(deduped.size()));
    if (info.userIds != deduped || info.userCount != newCount) {
        info.userIds = deduped;
        info.userCount = newCount;
        emit userGroupsChanged();
    }
}

void ChatsModel::setUserGroupChannelMeta(const QString &channelId, const QString &name,
                                         bool isPrivate, const QString &purpose, int memberCount)
{
    if (channelId.isEmpty() || name.isEmpty())
        return;
    const UserGroupChannelMeta meta{name, purpose, isPrivate, memberCount};
    if (m_userGroupChannelMeta.value(channelId) != meta) {
        m_userGroupChannelMeta.insert(channelId, meta);
        emit userGroupsChanged();
    }
}

QVariantMap ChatsModel::userGroupDetails(const QString &id)
{
    QVariantMap out;
    out.insert(QStringLiteral("id"), id);
    const auto it = m_userGroups.constFind(id);
    if (it == m_userGroups.constEnd()) {
        out.insert(QStringLiteral("found"), false);
        out.insert(QStringLiteral("name"), id);
        out.insert(QStringLiteral("handle"), QString());
        out.insert(QStringLiteral("description"), QString());
        out.insert(QStringLiteral("disabled"), false);
        out.insert(QStringLiteral("userCount"), 0);
        out.insert(QStringLiteral("members"), QVariantList());
        out.insert(QStringLiteral("channels"), QVariantList());
        return out;
    }

    const UserGroupInfo &info = it.value();
    out.insert(QStringLiteral("found"), true);
    out.insert(QStringLiteral("name"), !info.name.isEmpty() ? info.name : info.handle);
    out.insert(QStringLiteral("handle"), info.handle);
    out.insert(QStringLiteral("description"), info.description);
    out.insert(QStringLiteral("disabled"), info.disabled);
    out.insert(QStringLiteral("userCount"), qMax(info.userCount, static_cast<int>(info.userIds.size())));

    QVariantList members;
    members.reserve(info.userIds.size());
    for (const QString &uid : info.userIds) {
        QPointer<SlackUser> user = m_networkUsers ? m_networkUsers->user(uid) : QPointer<SlackUser>();
        if (!user && m_networkUsers) {
            m_networkUsers->createAndRequestInfo(uid);
            user = m_networkUsers->user(uid);
        }
        QVariantMap m;
        m.insert(QStringLiteral("userId"), uid);
        m.insert(QStringLiteral("user"), QVariant::fromValue(user.data()));
        const QString fullName = user ? user->fullName().trimmed() : QString();
        const QString username = user ? user->username().trimmed() : QString();
        m.insert(QStringLiteral("displayName"), !fullName.isEmpty() ? fullName : (!username.isEmpty() ? username : uid));
        m.insert(QStringLiteral("username"), username);
        const QString title = user ? user->profileDetails().value(QStringLiteral("title")).toString().trimmed() : QString();
        m.insert(QStringLiteral("title"), title);
        m.insert(QStringLiteral("statusEmoji"), user ? user->statusEmoji() : QString());
        m.insert(QStringLiteral("isBot"), user ? user->isBot() : false);
        members.append(m);
    }
    std::sort(members.begin(), members.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("displayName")).toString()
            .compare(b.toMap().value(QStringLiteral("displayName")).toString(), Qt::CaseInsensitive) < 0;
    });
    out.insert(QStringLiteral("members"), members);

    QVariantList channels;
    channels.reserve(info.channelIds.size());
    for (const QString &cid : info.channelIds) {
        QVariantMap ch;
        ch.insert(QStringLiteral("id"), cid);
        if (Chat *chat = m_chats.value(cid, nullptr)) {
            const QString chName = !chat->readableName.isEmpty() ? chat->readableName : chat->name;
            ch.insert(QStringLiteral("name"), !chName.isEmpty() ? chName : cid);
            ch.insert(QStringLiteral("isPrivate"), chat->isPrivate || chat->type == Group);
            ch.insert(QStringLiteral("purpose"), chat->purpose.trimmed());
            ch.insert(QStringLiteral("memberCount"), chat->memberCount);
            ch.insert(QStringLiteral("joined"), chat->isOpen);
        } else if (m_userGroupChannelMeta.contains(cid)) {
            const UserGroupChannelMeta &meta = m_userGroupChannelMeta.value(cid);
            ch.insert(QStringLiteral("name"), meta.name);
            ch.insert(QStringLiteral("isPrivate"), meta.isPrivate);
            ch.insert(QStringLiteral("purpose"), meta.purpose);
            ch.insert(QStringLiteral("memberCount"), meta.memberCount);
            ch.insert(QStringLiteral("joined"), false);
        } else {
            ch.insert(QStringLiteral("name"), cid);
            ch.insert(QStringLiteral("isPrivate"), cid.startsWith(QLatin1Char('G')));
            ch.insert(QStringLiteral("purpose"), QString());
            ch.insert(QStringLiteral("memberCount"), -1);
            ch.insert(QStringLiteral("joined"), false);
        }
        channels.append(ch);
    }
    std::sort(channels.begin(), channels.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("name")).toString()
            .compare(b.toMap().value(QStringLiteral("name")).toString(), Qt::CaseInsensitive) < 0;
    });
    out.insert(QStringLiteral("channels"), channels);

    return out;
}

void ChatsModel::rebuildRowIndex()
{
    m_rowById.clear();
    m_rowById.reserve(m_chatIds.size());
    for (int i = 0; i < m_chatIds.size(); ++i) {
        m_rowById.insert(m_chatIds.at(i), i);
    }
}

bool ChatsModel::isAppConversation(const Chat *chat) const
{
    return chat->type == Conversation && (chat->user == QStringLiteral("USLACKBOT")
        || (chat->directUser && chat->directUser->isBot()));
}

QString ChatsModel::getSectionName(Chat* chat) const {
    if (isAppConversation(chat))
        return tr("Apps");
    if (m_starred.contains(chat->id))
        return tr("Starred");
    switch (chat->type) {
    case Channel:
    case Group:
        return tr("Channels");

    case Conversation:
        return tr("Direct messages");
    case MultiUserConversation:
        return tr("Group direct messages");
    }
    return tr("Other");
}

QStringList ChatsModel::getChatIds() const
{
    return m_chatIds;
}

void ChatsModel::requestMissedMessages(const QString& lastChannel)
{
    for (const QString& id : m_chats.keys()) {
        if (id == lastChannel) {
            MessageListModel* msgModel = messages(id);
            if (msgModel != nullptr)
                msgModel->requestMissedMessages();
        }
    }
}

void ChatsModel::onUsersDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QVector<int> &roles)
{
    Q_UNUSED(bottomRight)
    Q_UNUSED(roles)

    QVariant u = m_networkUsers->data(topLeft, UsersModel::UserObject);
    // From QVariant to QObject *
    QObject * obj = qvariant_cast<QObject *>(m_networkUsers->data(topLeft, UsersModel::UserObject));
    // from QObject* to myClass*
    SlackUser* user = qobject_cast<SlackUser *>(obj);
        if (user != nullptr) {
            bool anyUpdated = false;
            for (Chat *chat : m_chats.values()) {
                if (chat->type == Conversation || chat->type == MultiUserConversation) {
                    if (chat->user == user->userId()) {
                        chat->name = user->fullName().isEmpty() ? user->username() : user->fullName();
                        if (chat->type == Conversation)
                            chat->directUser = user;
                        if (chat->name.startsWith("mpdm")) {
                            chat->setReadableName(m_selfId);
                        }
                        int row = m_chatIds.indexOf(chat->id);
                        QModelIndex index = QAbstractListModel::index(row, 0,  QModelIndex());
                        emit dataChanged(index, index);
                        anyUpdated = true;
                    }
                }
            }
            if (anyUpdated) {
                sortChats();
            }
        } else {
        qCWarning(lcChatsModel) << "updating user not found";
    }
}

QVariant ChatsModel::data(const QModelIndex &index, int role) const
{
    const int row = index.row();
    if (row >= m_chatIds.count() || row < 0) {
        return QVariant();
    }
    Chat* chat = m_chats.value(m_chatIds.at(row));
    if (chat == nullptr) {
        qCWarning(lcChatsModel) << __PRETTY_FUNCTION__ << "Chat for channel ID" << m_chatIds[row] << "not found";
        return QVariant();
    }
    switch (role) {
    case Id:
        return chat->id;
    case Type:
        return chat->type;
    case Name:
        return chat->readableName.isEmpty() ? chat->name : chat->readableName;
    case DirectUser:
        return QVariant::fromValue(chat->directUser.data());
    case IsPrivate:
        return chat->isPrivate || chat->type == Group;
    case IsStarred:
        return m_starred.contains(chat->id);
    case SidebarVisible:
        if (!chat->isOpen)
            return false;
        if (chat->type != Conversation && chat->type != MultiUserConversation)
            return true;
        return isAppConversation(chat) || m_starred.contains(chat->id)
               || chat->lastMessageTime > 0 || data(index, HasUnreads).toBool();
    case IsOpen:
        return chat->isOpen;
    case IsGeneral:
        return chat->isGeneral;
    case LastRead:
        return chat->lastRead();
    case LastReadTs:
        return chat->lastReadTs();
    case UnreadCountDisplay:
        return chat->unreadCountDisplay;
    case UnreadCountPersonal:
        return chat->unreadCountPersonal;
    case UnreadCount:
        return chat->unreadCount;
    case HasUnreads:
        return chat->hasUnreads || chat->unreadCountDisplay > 0 || chat->unreadCount > 0 || chat->unreadCountPersonal > 0;
    case Presence:
        return chat->directUser ? chat->directUser->presence() : SlackUser::Unknown;
    case PresenceIcon: {
        if (chat->type == ChatsModel::Channel
                || chat->type == ChatsModel::Group
                || chat->type == ChatsModel::MultiUserConversation) {
            return "qrc:/icons/group-icon.png";
        }
        if (chat->type == ChatsModel::Conversation) {
            if (!chat->directUser) {
                return "qrc:/icons/offline-icon.png";
            }
            SlackUser::Presence presence = chat->directUser->presence();
            if (presence == SlackUser::Away) {
                return "qrc:/icons/away-icon.png";
            }
            if (presence == SlackUser::Dnd) {
                return "qrc:/icons/dnd-icon.png";
            }
            if (presence == SlackUser::Active) {
                return "qrc:/icons/active-icon.png";
            }
            return "qrc:/icons/offline-icon.png";
        }
        break;
    }
    case MembersModel:
        return QVariant::fromValue(chat->membersModel.data());
    case MessagesModel:
        return QVariant::fromValue(chat->messagesModel.data());
    case Section:
        return getSectionName(chat);
    case LastActivitySeconds:
        // When Slack omits latest, a fully read conversation's read cursor
        // is our best activity estimate. Keep unknown conversations visible.
        if (chat->lastMessageTime)
            return qMax(chat->lastMessageTime, chat->lastRead()) >> 32;
        return data(index, HasUnreads).toBool() ? quint64(0) : chat->lastRead() >> 32;
    case LastUpdated:
        return chat->lastUpdated;
    default:
        qCWarning(lcChatsModel) << "Invalid role" << role;
        break;
    }

    return QVariant();
}

QHash<int, QByteArray> ChatsModel::roleNames() const
{
    QHash<int, QByteArray> names;
    names[Id] = "Id";
    names[Type] = "Type";
    names[Name] = "Name";
    names[DirectUser] = "DirectUser";
    names[IsPrivate] = "IsPrivate";
    names[IsStarred] = "IsStarred";
    names[SidebarVisible] = "SidebarVisible";
    names[IsOpen] = "IsOpen";
    names[IsGeneral] = "IsGeneral";
    names[LastRead] = "LastRead";
    names[LastReadTs] = "LastReadTs";
    names[UnreadCount] = "UnreadCount";
    names[UnreadCountDisplay] = "UnreadCountDisplay";
    names[UnreadCountPersonal] = "UnreadCountPersonal";
    names[HasUnreads] = "HasUnreads";
    names[MembersModel] = "MembersModel";
    names[MessagesModel] = "MessagesModel";
    names[Presence] = "Presence";
    names[PresenceIcon] = "PresenceIcon";
    names[Section] = "Section";
    names[LastActivitySeconds] = "LastActivitySeconds";
    names[LastUpdated] = "LastUpdated";
    return names;

}

QString ChatsModel::addChat(Chat* chat)
{
    qCDebug(lcChatsModel) << "adding chat" << chat->id << m_chatIds.contains(chat->id) << m_chats.count() << QThread::currentThread();
    if (m_chatIds.contains(chat->id)) {
        //replace chat
        if (chat->membersModel.isNull()) {
            chat->membersModel = new UsersModel(this);
            QQmlEngine::setObjectOwnership(chat->membersModel, QQmlEngine::CppOwnership);
        }
        if (chat->messagesModel.isNull()) {
            chat->messagesModel = new MessageListModel(this, m_networkUsers, chat->id);
            QQmlEngine::setObjectOwnership(chat->messagesModel, QQmlEngine::CppOwnership);
        }

        if (chat->type == Conversation && !chat->user.isEmpty())
            chat->directUser = m_networkUsers->user(chat->user);
        chatChanged(chat, true);
    } else {
        beginInsertRows(QModelIndex(), m_chats.count(), m_chats.count());
        doAddChat(chat);
        endInsertRows();
        sortChats();
    }
    return chat->id;
}

void ChatsModel::removeChat(const QString &channelId)
{
    int row = m_rowById.value(channelId, -1);
    if (row < 0) {
        qCWarning(lcChatsModel) << "Channel ID not found" << channelId;
        return;
    }
    Chat *removed = m_chats.value(channelId, nullptr);
    beginRemoveRows(QModelIndex(), row, row);
    m_chats.remove(channelId);
    m_chatIds.removeAt(row);
    rebuildRowIndex();
    endRemoveRows();
    if (removed != nullptr) {
        removed->deleteLater();
    }
}

QString ChatsModel::doAddChat(Chat *chat)
{
//    qDebug() << type;
    //qDebug() << __PRETTY_FUNCTION__ << chat->id << chat->type << chat->name;

    chat->membersModel = new UsersModel(this);
    chat->messagesModel = new MessageListModel(this, m_networkUsers, chat->id);
    QQmlEngine::setObjectOwnership(chat->membersModel, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(chat->messagesModel, QQmlEngine::CppOwnership);


    if (chat->type == Conversation) {
        QPointer<SlackUser> _user = m_networkUsers->user(chat->user);
        if (!_user.isNull()) {
            chat->directUser = _user;
            chat->membersModel->addUser(_user);
            chat->name = _user->fullName().isEmpty() ? _user->username() : _user->fullName();
        }
    }

    if (chat->name.startsWith("mpdm")) {
        chat->setReadableName(m_selfId);
    }
    //check if there is unreads arrived before chat appears
    if (m_unreadNullChats.contains(chat->id)) {
        chat->unreadCountDisplay += m_unreadNullChats.value(chat->id);
        m_unreadNullChats.remove(chat->id);
    }
    if (m_chats.contains(chat->id)) {
        m_chats.value(chat->id)->deleteLater();
    } else {
        m_rowById.insert(chat->id, m_chatIds.size());
        m_chatIds.append(chat->id);
    }
    m_chats.insert(chat->id, chat);
    return chat->id;
}

void ChatsModel::addChats(const QList<Chat*>& chats, bool last)
{
    qCDebug(lcChatsModel) << __PRETTY_FUNCTION__ << chats.count() << last;
    QList<Chat*> _chats;
    for (Chat *chat : chats) {
        if (!m_chats.contains(chat->id)) {
            _chats.append(chat);
        } else if (m_chats.value(chat->id) != chat) {
            chat->deleteLater();
        }
    }
    if (_chats.isEmpty()) {
        qCWarning(lcChatsModel) << "no new chats";
        return;
    }
    qCDebug(lcChatsModel) << __PRETTY_FUNCTION__ << "adding new chats:" << _chats.count();
    beginInsertRows(QModelIndex(), m_chats.count(), m_chats.count() + _chats.count() - 1);
    for (Chat *chat : _chats) {
        doAddChat(chat);
    }
    endInsertRows();
    sortChats();
}

void ChatsModel::addMembers(const QString &channelId, const QStringList &members)
{
    Chat* _chat = chat(channelId);
    if (_chat == nullptr) {
        return;
    }
    for (const QString &userId : members) {
        QPointer<SlackUser> user = m_networkUsers->user(userId);
        if (!user.isNull()) {
            _chat->membersModel->addUser(user);
        } else {
            qCWarning(lcChatsModel) << "user not found for ID" << userId;
        }

    }
    if (_chat->type == Conversation || _chat->name.startsWith("mpdm")) {
        _chat->setReadableName(m_selfId);
    }
    chatChanged(_chat, true);
}

bool ChatsModel::hasChannel(const QString &id)
{
    return m_chatIds.contains(id);
}

MessageListModel *ChatsModel::messages(const QString &id)
{
    if (m_chats.contains(id)) {
        return m_chats.value(id)->messagesModel;
    }
    return nullptr;
}

UsersModel *ChatsModel::members(const QString &id)
{
    if (m_chats.contains(id)) {
        return m_chats.value(id)->membersModel;
    }
    return nullptr;
}

Chat* ChatsModel::chat(const QString &id) {
    if (id.isEmpty())
        return nullptr;
    return m_chats.value(id, nullptr);
}

Chat* ChatsModel::chat(int row)
{
    if (row < 0 || row >= m_chatIds.size())
        return nullptr;
    return m_chats.value(m_chatIds.at(row), nullptr);
}

Chat *ChatsModel::generalChat()
{
    for(Chat* chat : m_chats.values()) {
        if (chat->isGeneral) {
            return chat;
        }
    }
    return nullptr;
}

void ChatsModel::chatChanged(Chat *chat, bool resort)
{
    if (chat == nullptr || chat->id.isEmpty()) {
        return;
    }
    int row = m_rowById.value(chat->id, -1);
    if (row < 0) {
        return;
    }
    //check if new chat instance to replace then delete old one
    if (m_chats.value(chat->id) != chat) {
        chat->lastMessageTime = qMax(chat->lastMessageTime, m_chats.value(chat->id)->lastMessageTime);
        m_chats.value(chat->id)->deleteLater();
    }
    m_chats[chat->id] = chat;
    Q_ASSERT_X(m_chats.size() == m_chatIds.size(), "ChatsModel::chatChanged", "m_chats.size() and m_chatIds.size() should be equal");
    QModelIndex index = QAbstractListModel::index(row, 0,  QModelIndex());
    emit dataChanged(index, index);
    if (resort) {
        sortChats();
    }
}

void ChatsModel::setStarredConversations(const QSet<QString> &ids)
{
    if (ids == m_starred)
        return;
    const auto changed = (ids - m_starred) | (m_starred - ids);
    m_starred = ids;
    sortChats();
    for (const QString &id : changed) {
        const int row = m_rowById.value(id, -1);
        if (row >= 0)
            emit dataChanged(index(row), index(row), {Section, IsStarred, SidebarVisible});
    }
}

void ChatsModel::sortChats()
{
    if (m_chatIds.size() <= 1) {
        return;
    }

    QStringList sortedIds = m_chatIds;
    std::stable_sort(sortedIds.begin(), sortedIds.end(), [this](const QString &lhsId, const QString &rhsId) {
        const Chat *lhs = m_chats.value(lhsId, nullptr);
        const Chat *rhs = m_chats.value(rhsId, nullptr);
        if (lhs == rhs) {
            return false;
        }
        if (lhs == nullptr) {
            return false;
        }
        if (rhs == nullptr) {
            return true;
        }

        if (isAppConversation(lhs) != isAppConversation(rhs))
            return isAppConversation(rhs);
        if (m_starred.contains(lhsId) != m_starred.contains(rhsId))
            return m_starred.contains(lhsId);

        const bool lhsIsChannel = (lhs->type == ChatsModel::Channel || lhs->type == ChatsModel::Group);
        const bool rhsIsChannel = (rhs->type == ChatsModel::Channel || rhs->type == ChatsModel::Group);
        if (lhsIsChannel != rhsIsChannel) {
            return lhsIsChannel;
        }

        if (!m_starred.contains(lhsId) && lhs->type != rhs->type && !lhsIsChannel)
            return lhs->type == Conversation;

        const QString lhsName = lhs->readableName.isEmpty() ? lhs->name : lhs->readableName;
        const QString rhsName = rhs->readableName.isEmpty() ? rhs->name : rhs->readableName;

        if (lhsIsChannel) {
            return lhsName.compare(rhsName, Qt::CaseInsensitive) < 0;
        }

        if (lhs->lastUpdated != rhs->lastUpdated) {
            return lhs->lastUpdated > rhs->lastUpdated;
        }
        return lhsName.compare(rhsName, Qt::CaseInsensitive) < 0;
    });

    if (sortedIds == m_chatIds) {
        return;
    }

    emit layoutAboutToBeChanged();
    const QModelIndexList oldPersistent = persistentIndexList();
    QHash<QString, int> newRowById;
    newRowById.reserve(sortedIds.size());
    for (int i = 0; i < sortedIds.size(); ++i) {
        newRowById.insert(sortedIds.at(i), i);
    }

    QModelIndexList newPersistent;
    newPersistent.reserve(oldPersistent.size());
    for (const QModelIndex &oldIdx : oldPersistent) {
        if (oldIdx.isValid() && oldIdx.row() >= 0 && oldIdx.row() < m_chatIds.size()) {
            const int newRow = newRowById.value(m_chatIds.at(oldIdx.row()), -1);
            newPersistent.append(newRow >= 0 ? createIndex(newRow, oldIdx.column()) : QModelIndex());
        } else {
            newPersistent.append(QModelIndex());
        }
    }

    m_chatIds = std::move(sortedIds);
    m_rowById = std::move(newRowById);
    changePersistentIndexList(oldPersistent, newPersistent);
    emit layoutChanged();
}

void ChatsModel::touchChat(const QString &channelId, quint64 ts)
{
    if (channelId.isEmpty() || ts == 0) {
        return;
    }
    Chat *c = chat(channelId);
    if (!c || ts <= c->lastMessageTime)
        return;
    const bool resort = ts > c->lastUpdated;
    c->lastMessageTime = ts;
    c->lastUpdated = qMax(c->lastUpdated, ts);
    const QModelIndex idx = index(m_rowById.value(channelId));
    emit dataChanged(idx, idx, {LastUpdated, LastActivitySeconds, SidebarVisible});
    if (resort)
        sortChats();
}

void ChatsModel::setPresence(const QStringList &users, const QString &presence,
                             const QDateTime &snoozeEnds)
{
    if (presence != "active" && presence != "away" && presence != "dnd_on" && presence != "dnd_off")
        return;
    QSet<QString> changed;
    for (const QString &id : users) {
        if (id.isEmpty())
            continue;
        auto user = m_networkUsers->user(id);
        if (!user)
            continue;
        const auto previous = user->presence();
        if (presence == "active" || presence == "away")
            user->setPresence(presence == "active" ? SlackUser::Active : SlackUser::Away);
        else
            user->setDnd(presence == "dnd_on", snoozeEnds);
        if (previous != user->presence())
            changed.insert(user->userId());
    }
    for (const Chat *chat : m_chats) {
        if (chat->type == Conversation && changed.contains(chat->user)) {
            const QModelIndex row = index(m_rowById.value(chat->id));
            emit dataChanged(row, row, {Presence, PresenceIcon});
        }
    }
}

void ChatsModel::increaseUnreadsInNull(const QString &channelId, bool personal)
{
    if (personal) {
        m_unreadPersonalNullChats[channelId] = m_unreadPersonalNullChats.value(channelId, 0) + 1;
    } else {
        m_unreadNullChats[channelId] = m_unreadNullChats.value(channelId, 0) + 1;
    }
}

int ChatsModel::unreadsInNull(ChatsModel::ChatType type, bool personal)
{
    int _total = 0;
    if (personal) {
        for (const QString& id : m_unreadPersonalNullChats.keys()) {
            if (type == Channel && id.startsWith("C")) {
                _total += m_unreadPersonalNullChats.value(id);
            }
        }
        return _total;
    }

    for (const QString& id : m_unreadNullChats.keys()) {
        if (type == Channel && id.startsWith("C")) {
            _total += m_unreadNullChats.value(id);
        } else if ((type == Group || type == MultiUserConversation) && id.startsWith("G")) {
            _total += m_unreadNullChats.value(id);
        } else if (type == Conversation && id.startsWith("D")) {
            _total += m_unreadNullChats.value(id);
        }
    }
    return _total;
}

int ChatsModel::unreadsInNullChannel(const QString &channelId, bool personal)
{
    if (personal) {
        return m_unreadPersonalNullChats.value(channelId, 0);
    }
    return m_unreadNullChats.value(channelId, 0);
}

bool Chat::isChatEmpty() const
{
    if (messagesModel.isNull()) {
        qCWarning(lcChat) << "messages model is null";
        return true;
    }
    return (messagesModel->rowCount(QModelIndex()) <= 0);
}

Chat::Chat(const QJsonObject &data, const ChatsModel::ChatType type_, QObject *parent) : QObject (parent)
{
    setData(data, type_);
    //qDebug() << "new chat" << name << id << type;
}

void Chat::setReadableName(const QString& selfId) {
    QStringList _users;
    if (membersModel != nullptr) {
        for (QPointer<SlackUser> user : membersModel->users()) {
            if (user->userId() != selfId) {
                if (!user->fullName().isEmpty()) {
                    _users << user->fullName();
                } else if (!user->username().isEmpty()) {
                    _users << user->username();
                } else {
                    _users << user->userId();
                }
            }
        }
    }
    if (_users.isEmpty() && name.startsWith(QLatin1String("mpdm-"))) {
        QString stripped = name.mid(5);
        const qsizetype lastDash = stripped.lastIndexOf(QLatin1Char('-'));
        if (lastDash > 0) {
            stripped = stripped.left(lastDash);
        }
        _users = stripped.split(QLatin1String("--"), Qt::SkipEmptyParts);
    }
    readableName = _users.join(QStringLiteral(", "));
}

void Chat::setLastReadData(const QString& lastread) {
    if (!lastread.isEmpty() && lastread != "0000000000.000000") {
        setLastReadTs(lastread);
        setLastRead(slackTsToInternalTs(m_lastReadTs));
        if (m_lastRead > lastUpdated) {
            lastUpdated = m_lastRead;
        }
    }
}
void Chat::setData(const QJsonObject &data, const ChatsModel::ChatType type_)
{
    id = data.value(QStringLiteral("id")).toString();
    type = type_;
    if (data.value(QStringLiteral("is_mpim")).toBool(false)) {
        type = ChatsModel::MultiUserConversation;
    } else if (data.value(QStringLiteral("is_group")).toBool(false)) {
        type = ChatsModel::Group;
    } else if (data.value(QStringLiteral("is_channel")).toBool(false)) {
        type = ChatsModel::Channel;
    } else if (data.value(QStringLiteral("is_im")).toBool(false)) {
        type = ChatsModel::Conversation;
    }

    memberCount = data.value(QStringLiteral("num_members")).toInt(memberCount);
    isGeneral = data.value(QStringLiteral("is_general")).toBool(false);
    if (name.isEmpty())
        name = data.value(QStringLiteral("name")).toString(name);
    presence = QStringLiteral("none");
    const QJsonValue& isOpenVal = data.value(QStringLiteral("is_open"));
    if (!isOpenVal.isUndefined())
        isOpen = isOpenVal.toBool();
    else {
        const QJsonValue& isMemberVal = data.value(QStringLiteral("is_member"));
        if (!isMemberVal.isUndefined())
            isOpen = isMemberVal.toBool();
    }

    //qDebug() << "chat is open" << name << isOpen;
    user = data.value("user").toString();

    if (name.isEmpty() && isOpen) {
        qCWarning(lcChat).noquote() << __PRETTY_FUNCTION__ << "Chat opened but without name:" << data;
    }

    const QJsonValue& isPrivateVal = data.value(QStringLiteral("is_private"));
    if (!isPrivateVal.isUndefined())
        isPrivate = isPrivateVal.toBool(false);

    setLastReadData(data.value(QStringLiteral("last_read")).toString());

//    if (type == ChatsModel::Channel)
//        qDebug() << __PRETTY_FUNCTION__ << "last read" << lastReadTs << lastRead;
    const QJsonValue createdVal = data.value(QStringLiteral("created"));
    if (createdVal.isDouble()) {
        const quint64 createdSecs = static_cast<quint64>(createdVal.toDouble(0.0));
        creationDate = (createdSecs << 32);
    } else if (createdVal.isString()) {
        creationDate = slackTsToInternalTs(createdVal.toString());
    }
    if (creationDate > lastUpdated) {
        lastUpdated = creationDate;
    }

    const QJsonValue updatedVal = data.value(QStringLiteral("updated"));
    if (updatedVal.isDouble() || updatedVal.isString()) {
        const quint64 rawUpd = updatedVal.isDouble()
                                   ? static_cast<quint64>(updatedVal.toDouble(0.0))
                                   : updatedVal.toString().toULongLong();
        if (rawUpd > 0) {
            const quint64 updSecs = rawUpd > 100000000000ULL ? (rawUpd / 1000ULL) : rawUpd;
            const quint64 updUsecs = rawUpd > 100000000000ULL ? ((rawUpd % 1000ULL) * 1000ULL) : 0ULL;
            const quint64 updTs = (updSecs << 32) | updUsecs;
            if (updTs > lastUpdated) {
                lastUpdated = updTs;
            }
        }
    }

    const QString latestTsStr = data.value(QStringLiteral("latest")).toString(
        data.value(QStringLiteral("latest")).toObject().value(QStringLiteral("ts")).toString());
    if (!latestTsStr.isEmpty()) {
        const quint64 latestTs = slackTsToInternalTs(latestTsStr);
        lastMessageTime = qMax(lastMessageTime, latestTs);
        if (latestTs > lastUpdated) {
            lastUpdated = latestTs;
        }
    }
    const QJsonValue unreadDispVal = data.value(QStringLiteral("unread_count_display"));
    const QJsonValue unreadCntVal = data.value(QStringLiteral("unread_count"));
    if (!unreadDispVal.isUndefined()) {
        unreadCountDisplay = unreadDispVal.toInt();
    }
    if (!unreadCntVal.isUndefined()) {
        unreadCount = unreadCntVal.toInt();
    }
    const QJsonValue hasUnreadsVal = data.value(QStringLiteral("has_unreads"));
    if (!hasUnreadsVal.isUndefined()) {
        hasUnreads = hasUnreadsVal.toBool(false);
    } else if (!unreadDispVal.isUndefined() || !unreadCntVal.isUndefined()) {
        hasUnreads = (unreadCountDisplay > 0 || unreadCount > 0 || unreadCountPersonal > 0);
    }
    if (unreadCount > 0 || unreadCountDisplay > 0) {
        qCWarning(lcChat) << "unread count for" << name << unreadCount << unreadCountDisplay;
    }
    const QString& _topic = data.value(QStringLiteral("topic")).toObject().value(QStringLiteral("value")).toString();
    if (topic != _topic) {
        topic = _topic;
        emit topicChanged(topic);
    }
    purpose = data.value(QStringLiteral("purpose")).toObject().value(QStringLiteral("value")).toString();
}

QString Chat::lastReadTs() const
{
    return m_lastReadTs;
}

quint64 Chat::lastRead() const
{
    return m_lastRead;
}

void Chat::setLastReadTs(const QString &lastReadTs)
{
    m_lastReadTs = lastReadTs;
    emit lastReadTsChanged(m_lastReadTs);
}

void Chat::setLastRead(const quint64 &lastRead)
{
    m_lastRead = lastRead;
    emit lastReadChanged(m_lastRead);
}

