#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <QPointer>
#include <QAbstractListModel>
#include <QSize>
#include <QJsonArray>
#include <QDateTime>

#include "UsersModel.h"
#include "MessagesModel.h"


class Chat;

class ChatsModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum ChatFields {
        Id,
        Type,
        Name,
        IsOpen,
        IsGeneral,
        LastRead,
        LastReadTs,
        UnreadCount,
        UnreadCountDisplay,
        UnreadCountPersonal,
        HasUnreads,
        MembersModel,
        MessagesModel,
        Presence,
        PresenceIcon,
        Section,
        LastUpdated,
        IsStarred,
        IsPrivate,
        DirectUser,
        LastActivitySeconds,
        SidebarVisible
    };

    enum ChatType {
        Channel,
        Group,
        Conversation,
        MultiUserConversation
    };
    Q_ENUM(ChatType)


    ChatsModel(const QString& selfId, QObject *parent = nullptr, UsersModel *networkUsers = nullptr);
    ~ChatsModel() override;

    int rowCount(const QModelIndex &/*parent*/ = QModelIndex()) const override { return m_chats.count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString addChat(Chat *chat);
    void removeChat(const QString &channelId);
    QString doAddChat(Chat *chat);
    void addChats(const QList<Chat *> &chats, bool last);
    void addMembers(const QString &channelId, const QStringList &members);

    bool hasChannel(const QString &id);

    Q_INVOKABLE MessageListModel *messages(const QString &id);
    UsersModel *members(const QString &id);
    Q_INVOKABLE SlackUser *mentionUser(const QString &id) { return m_networkUsers ? m_networkUsers->user(id).data() : nullptr; }
    UsersModel *users() { return m_networkUsers; }
    Chat* chat(const QString &id);
    Chat* chat(int row);
    Chat* generalChat();
    void chatChanged(Chat* chat, bool resort = false);
    void sortChats();
    void touchChat(const QString &channelId, quint64 ts);
    //only for IM aka Conversations chats
    void setPresence(const QStringList &users, const QString& presence, const QDateTime& snoozeEnds = QDateTime());
    void increaseUnreadsInNull(const QString &channelId, bool personal);
    int unreadsInNull(ChatsModel::ChatType type, bool personal);
    int unreadsInNullChannel(const QString &channelId, bool personal);

    void setStarredConversations(const QSet<QString> &ids);
    QStringList getChatIds() const;
    Q_INVOKABLE QString userGroupName(const QString &id) const;
    Q_INVOKABLE QString userGroupHandle(const QString &id) const;
    Q_INVOKABLE QVariantMap userGroupDetails(const QString &id);
    bool hasUserGroup(const QString &id) const { return m_userGroups.contains(id); }
    QStringList userGroupChannelIds(const QString &id) const;
    bool hasUserGroupChannelMeta(const QString &channelId) const { return m_userGroupChannelMeta.contains(channelId); }
    void setUserGroups(const QJsonArray &groups);
    void setUserGroupUsers(const QString &groupId, const QStringList &userIds);
    void setUserGroupChannelMeta(const QString &channelId, const QString &name,
                                 bool isPrivate, const QString &purpose, int memberCount);

signals:
    void userGroupsChanged();

public:

    void requestMissedMessages(const QString &lastChannel);
public slots:
    void onUsersDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QVector<int> &roles = QVector<int>());
private:
    bool isAppConversation(const Chat *chat) const;
    QString getSectionName(Chat *chat) const;
    void rebuildRowIndex();

private:
    struct UserGroupInfo {
        QString id;
        QString name;
        QString handle;
        QString description;
        QStringList userIds;
        QStringList channelIds;
        int userCount { 0 };
        bool disabled { false };

        bool operator==(const UserGroupInfo &other) const {
            return id == other.id && name == other.name && handle == other.handle
                   && description == other.description && userIds == other.userIds
                   && channelIds == other.channelIds && userCount == other.userCount
                   && disabled == other.disabled;
        }
        bool operator!=(const UserGroupInfo &other) const { return !(*this == other); }
    };
    struct UserGroupChannelMeta {
        QString name;
        QString purpose;
        bool isPrivate { false };
        int memberCount { -1 };

        bool operator==(const UserGroupChannelMeta &other) const {
            return name == other.name && purpose == other.purpose
                   && isPrivate == other.isPrivate && memberCount == other.memberCount;
        }
        bool operator!=(const UserGroupChannelMeta &other) const { return !(*this == other); }
    };

    QSet<QString> m_starred;
    QHash<QString, UserGroupInfo> m_userGroups;
    QHash<QString, UserGroupChannelMeta> m_userGroupChannelMeta;
    QMap<QString, Chat*> m_chats;
    QStringList m_chatIds;
    QHash<QString, int> m_rowById;
    UsersModel *m_networkUsers;
    QString m_selfId; // its you
    QMap<QString, int> m_unreadNullChats; //keep unreads for still not created chats
    QMap<QString, int> m_unreadPersonalNullChats;
};

class Chat: public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    Q_PROPERTY(QString user MEMBER user CONSTANT)
    Q_PROPERTY(QString readableName MEMBER readableName CONSTANT)
    Q_PROPERTY(int memberCount MEMBER memberCount CONSTANT)
    Q_PROPERTY(QString purpose MEMBER purpose CONSTANT)
    Q_PROPERTY(QString topic MEMBER topic NOTIFY topicChanged)
    Q_PROPERTY(quint64 creationDate MEMBER creationDate CONSTANT)
    Q_PROPERTY(quint64 lastRead READ lastRead NOTIFY lastReadChanged)
    Q_PROPERTY(QString lastReadTs READ lastReadTs NOTIFY lastReadTsChanged)
    Q_PROPERTY(int unreadCount MEMBER unreadCount)
    Q_PROPERTY(int unreadCountDisplay MEMBER unreadCountDisplay)
    Q_PROPERTY(bool hasUnreads MEMBER hasUnreads)
    Q_PROPERTY(bool isOpen MEMBER isOpen)
    Q_PROPERTY(bool isPrivate MEMBER isPrivate CONSTANT)
    Q_PROPERTY(bool isGeneral MEMBER isGeneral CONSTANT)
    Q_PROPERTY(ChatsModel::ChatType type MEMBER type CONSTANT)

public:
    Chat(const QJsonObject &data, const ChatsModel::ChatType type = ChatsModel::Channel, QObject* parent = nullptr);
    Chat() = default;

    Q_INVOKABLE bool isChatEmpty() const;

    QString id;
    QPointer<SlackUser> directUser;
    QString presence;
    ChatsModel::ChatType type;
    QString name;
    QString user;
    QString readableName;
    QString topic;
    int memberCount = -1;
    QString purpose;
    quint64 creationDate { 0 };
    quint64 lastMessageTime { 0 };
    quint64 lastUpdated { 0 };
    bool isOpen = false;
    bool isPrivate = false;
    bool isGeneral = false;

    int unreadCount = 0;
    int unreadCountDisplay = 0;
    int unreadCountPersonal = 0; //used for broadcast or personal messages on channel
    bool hasUnreads = false;
    QPointer<UsersModel> membersModel;
    QPointer<MessageListModel> messagesModel;

    void setReadableName(const QString &selfId);
    void setData(const QJsonObject &data,  ChatsModel::ChatType type_ = ChatsModel::Channel);
    QString lastReadTs() const;
    quint64 lastRead() const;

private:
    void setLastReadTs(const QString &lastReadTs);
    void setLastRead(const quint64 &lastRead);

public slots:
    void setLastReadData(const QString &lastread);
signals:
    void lastReadTsChanged(QString lastReadTs);
    void lastReadChanged(quint64 lastRead);
    void topicChanged(QString topic);

private:
    QString m_lastReadTs;
    quint64 m_lastRead { 0 };
};
