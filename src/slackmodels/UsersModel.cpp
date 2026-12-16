#include <QLoggingCategory>
#include "UsersModel.h"
#include "messageformatter.h"
#include <QDebug>
#include <QJsonObject>
#include <QJsonDocument>
#include <QQmlEngine>
#include <QDateTime>
#include <QJsonArray>
#include <QApplication>
#include <QThread>
#include <QTimer>
Q_STATIC_LOGGING_CATEGORY(lcSlackUser, "slaq.SlackUser")
Q_STATIC_LOGGING_CATEGORY(lcUsersModel, "slaq.UsersModel")

//user parse {
//    "color": "3c8c69",
//    "deleted": false,
//    "id": "U3SFDNEHY",
//    "is_admin": false,
//    "is_app_user": false,
//    "is_bot": false,
//    "is_owner": false,
//    "is_primary_owner": false,
//    "is_restricted": false,
//    "is_ultra_restricted": false,
//    "name": "tafuri",
//    "presence": "away",
//    "profile": {
//        "avatar_hash": "g225e85e1f2c",
//        "display_name": "tafuri",
//        "display_name_normalized": "tafuri",
//        "fields": null,
//        "first_name": "Sebastian",
//        "image_192": "https://secure.gravatar.com/avatar/225e85e1f2c0112175e4db9d1d2f6623.jpg?s=192&d=https%3A%2F%2Fcfr.slack-edge.com%2F7fa9%2Fimg%2Favatars%2Fava_0022-192.png",
//        "image_24": "https://secure.gravatar.com/avatar/225e85e1f2c0112175e4db9d1d2f6623.jpg?s=24&d=https%3A%2F%2Fcfr.slack-edge.com%2F66f9%2Fimg%2Favatars%2Fava_0022-24.png",
//        "image_32": "https://secure.gravatar.com/avatar/225e85e1f2c0112175e4db9d1d2f6623.jpg?s=32&d=https%3A%2F%2Fcfr.slack-edge.com%2F66f9%2Fimg%2Favatars%2Fava_0022-32.png",
//        "image_48": "https://secure.gravatar.com/avatar/225e85e1f2c0112175e4db9d1d2f6623.jpg?s=48&d=https%3A%2F%2Fcfr.slack-edge.com%2F66f9%2Fimg%2Favatars%2Fava_0022-48.png",
//        "image_512": "https://secure.gravatar.com/avatar/225e85e1f2c0112175e4db9d1d2f6623.jpg?s=512&d=https%3A%2F%2Fcfr.slack-edge.com%2F7fa9%2Fimg%2Favatars%2Fava_0022-512.png",
//        "image_72": "https://secure.gravatar.com/avatar/225e85e1f2c0112175e4db9d1d2f6623.jpg?s=72&d=https%3A%2F%2Fcfr.slack-edge.com%2F66f9%2Fimg%2Favatars%2Fava_0022-72.png",
//        "last_name": "Tafuri",
//        "phone": "",
//        "real_name": "Sebastian Tafuri",
//        "real_name_normalized": "Sebastian Tafuri",
//        "skype": "",
//        "status_emoji": "",
//        "status_expiration": 0,
//        "status_text": "",
//        "status_text_canonical": "",
//        "team": "T21Q22G66",
//        "title": ""
//    },
//    "real_name": "Sebastian Tafuri",
//    "team_id": "T21Q22G66",
//    "tz": "Europe/Amsterdam",
//    "tz_label": "Central European Summer Time",
//    "tz_offset": 7200,
//    "updated": 1504672036
//}

SlackUser::SlackUser(QObject *parent) : QObject(parent) {}

SlackUser::SlackUser(const SlackUser &copy, QObject *parent) : QObject(parent) {
    copyData(copy);
}

SlackUser::SlackUser(const QString &id, const QString &name, QObject *parent) : QObject(parent)
{
    m_userId = id;
    m_username = name;
}


void SlackUser::setData(const QJsonObject &data)
{
    //qDebug().noquote() << "user parse" << QJsonDocument(data).toJson();

    m_userId = data.value(QStringLiteral("id")).toString();
    const QJsonObject& profile = data.value(QStringLiteral("profile")).toObject();
    m_isBot = data.value(QStringLiteral("is_bot")).toBool()
        || data.value(QStringLiteral("is_app_user")).toBool()
        || !profile.value(QStringLiteral("bot_id")).toString().isEmpty()
        || m_userId == QStringLiteral("USLACKBOT");
    QString fullName = data.value(QStringLiteral("real_name")).toString();
    if (fullName.isEmpty())
        fullName = profile.value(QStringLiteral("real_name")).toString();
    setFullName(fullName);
    setUsername(data.value(QStringLiteral("name")).toString());
    QVariantMap details;
    for (const QString &field : {QStringLiteral("display_name"), QStringLiteral("title"), QStringLiteral("phone"),
                                 QStringLiteral("pronouns"), QStringLiteral("skype")}) {
        const QString value = profile.value(field).toString();
        if (!value.isEmpty())
            details.insert(field, value);
    }
    details.insert(QStringLiteral("timezone"), data.value(QStringLiteral("tz")).toString());
    QVariantList custom;
    const QJsonObject fields = profile.value(QStringLiteral("fields")).toObject();
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        const QJsonObject field = it.value().toObject();
        const QString value = field.value(QStringLiteral("value")).toString();
        if (!value.isEmpty())
            custom.append(QVariantMap{{QStringLiteral("label"), field.value(QStringLiteral("label")).toString()},
                                      {QStringLiteral("value"), value}});
    }
    details.insert(QStringLiteral("custom"), custom);
    if (m_profileDetails != details) {
        m_profileDetails = details;
        emit profileDetailsChanged();
    }
    QString avatar;
    for (const QString &size : {QStringLiteral("image_72"), QStringLiteral("image_192"),
                                QStringLiteral("image_512"), QStringLiteral("image_48"),
                                QStringLiteral("image_original"), QStringLiteral("image_24")}) {
        avatar = profile.value(size).toString();
        if (!avatar.isEmpty())
            break;
    }
    setAvatarUrl(QUrl(avatar));
    if (profile.contains(QStringLiteral("status_emoji")))
        setStatusEmoji(profile.value(QStringLiteral("status_emoji")).toString(QStringLiteral("")));
    if (profile.contains(QStringLiteral("status_text")))
        setStatus(profile.value(QStringLiteral("status_text")).toString(QStringLiteral("")));
    setFirstName(profile.value(QStringLiteral("first_name")).toString());
    setLastName(profile.value(QStringLiteral("last_name")).toString());
    setEmail(profile.value(QStringLiteral("email")).toString());
    m_color = QColor("#" + data.value(QStringLiteral("color")).toString());
    const QString presence = data.value(QStringLiteral("presence")).toString();
    if (presence == QStringLiteral("active"))
        setPresence(Active);
    else if (presence == QStringLiteral("away"))
        setPresence(Away);

    if (m_isBot) {
        if (data.value(QStringLiteral("deleted")).toBool()) {
            m_presence = Deleted;
        } else {
            m_presence = Active;
        }
        m_appId = data.value(QStringLiteral("app_id")).toString();
        m_botId = profile.value(QStringLiteral("bot_id")).toString();
    }
}

void SlackUser::copyData(const SlackUser &copy)
{
    setUserId(copy.m_userId);
    if (m_profileDetails != copy.m_profileDetails) {
        m_profileDetails = copy.m_profileDetails;
        emit profileDetailsChanged();
    }
    setFirstName(copy.m_firstName);
    setLastName(copy.m_lastName);
    if (!copy.m_appId.isEmpty()) {
        m_appId = copy.m_appId;
    }
    if (!copy.m_botId.isEmpty()) {
        m_botId = copy.m_botId;
    }
    if (!copy.m_username.isEmpty()) {
        setUsername(copy.m_username);
    }
    if (!copy.m_fullName.isEmpty()) {
        setFullName(copy.m_fullName);
    }
    if (!copy.m_avatarUrl.isEmpty()) {
        setAvatarUrl(copy.m_avatarUrl);
    }
    m_isBot = copy.m_isBot;
    if (!copy.m_statusEmoji.isNull()) {
        setStatusEmoji(copy.m_statusEmoji);
    }
    if (!copy.m_status.isNull()) {
        setStatus(copy.m_status);
    }
    if (!copy.m_email.isEmpty()) {
        setEmail(copy.m_email);
    }
    if (copy.m_color != m_color) {
        setColor(copy.m_color);
    }
    if (copy.m_presence != Unknown && copy.m_presence != m_presence) {
        setPresence(copy.m_presence);
    }
}

void SlackUser::setPresence(Presence value)
{
    if (value == Dnd) {
        setDnd(true);
        return;
    }
    const Presence previous = presence();
    m_presence = value;
    if (presence() != previous)
        emit presenceChanged();
}

SlackUser::Presence SlackUser::presence() const
{
    return m_dnd ? Dnd : m_presence;
}

void SlackUser::setDnd(bool enabled, const QDateTime &until)
{
    const Presence previous = presence();
    m_dnd = enabled;
    setSnoozeEnds(enabled ? until : QDateTime());
    if (presence() != previous)
        emit presenceChanged();
}

QString SlackUser::username() const
{
    //qDebug() << "username" << m_username << "for" << m_userId << this;
    return m_username;
}

QString SlackUser::fullName() const
{
    return m_fullName;
}

QUrl SlackUser::avatarUrl() const
{
    return m_avatarUrl;
}

bool SlackUser::isBot() const
{
    return m_isBot;
}

QString SlackUser::botId() const
{
    return m_botId;
}

bool SlackUser::selected() const
{
    return m_selected;
}

void SlackUser::setSelected(bool selected)
{
    m_selected = selected;
    emit selectedChanged(selected);
}

void SlackUser::setUserId(const QString &userId)
{
    m_userId = userId;
}

QString SlackUser::email() const
{
    return m_email;
}

void SlackUser::setEmail(const QString &email)
{
    m_email = email;
    emit emailChanged(email);
}

QString SlackUser::status() const
{
    return m_status;
}

void SlackUser::setStatus(const QString &status)
{
    m_status = status;
    MessageFormatter::replaceEmoji(m_status);
    emit statusChanged(status);
}

QString SlackUser::statusEmoji() const
{
    return m_statusEmoji;
}

void SlackUser::setStatusEmoji(const QString &statusEmoji)
{
    m_statusEmoji = statusEmoji;
    emit statusEmojiChanged(statusEmoji);
}

void SlackUser::setAvatarUrl(const QUrl &avatarUrl)
{
    m_avatarUrl = avatarUrl;
    emit avatarChanged(avatarUrl);
}

QString SlackUser::firstName() const
{
    return m_firstName;
}

QString SlackUser::lastName() const
{
    return m_lastName;
}

QDateTime SlackUser::snoozeEnds() const
{
    return m_snoozeEnds;
}

void SlackUser::setFirstName(const QString &firstName)
{
    if (m_firstName == firstName)
        return;

    m_firstName = firstName;
    emit firstNameChanged(m_firstName);
}

void SlackUser::setLastName(const QString &lastName)
{
    if (m_lastName == lastName)
        return;

    m_lastName = lastName;
    emit lastNameChanged(m_lastName);
}

void SlackUser::setUsername(QString username)
{
    if (m_username == username)
        return;

    m_username = username;
    emit usernameChanged(m_username);
}

void SlackUser::setColor(QColor color)
{
    if (m_color == color)
        return;

    m_color = color;
    emit colorChanged(m_color);
}

void SlackUser::setFullName(QString fullName)
{
    if (m_fullName == fullName)
        return;

    m_fullName = fullName;
    emit fullNameChanged(m_fullName);
}

QString SlackUser::fullName()
{
    return m_fullName;
}

void SlackUser::setSnoozeEnds(const QDateTime &snoozeEnds)
{
    if (m_snoozeEnds == snoozeEnds)
        return;
    m_snoozeEnds = snoozeEnds;
    qint64 _msecs = QDateTime::currentDateTime().msecsTo(snoozeEnds);
    if (_msecs > 0) {
        QTimer::singleShot(_msecs, this, [this, snoozeEnds] {
            if (m_snoozeEnds != snoozeEnds)
                return;
            qCDebug(lcSlackUser) << "User DnD timer expired" << username();
            setDnd(false);
        });
    }
    emit snoozeEndsChanged(snoozeEnds);
}

QColor SlackUser::color() const
{
    return m_color;
}

UsersModel::UsersModel(QObject *parent) : QAbstractListModel(parent)
{}

UsersModel::~UsersModel() {
    qDeleteAll(m_users);
    m_users.clear();
    m_userIds.clear();
}

QVariant UsersModel::data(const QModelIndex &index, int role) const
{
    const int row = index.row();
    if (row >= m_users.count() || row < 0) {
        //qWarning() << "users invalid row" << row;
        return QVariant();
    }

    SlackUser *u = m_users.value(m_userIds.at(row)).data();
    switch (role) {
    case UserObject:
        return QVariant::fromValue(u);
    case UserName:
        return u ? u->username() : QString();
    case FullName:
        return u ? u->fullName() : QString();
    default:
        qCWarning(lcUsersModel) << "Invalid role" << role;
        return QVariant();
    }
}

QHash<int, QByteArray> UsersModel::roleNames() const
{
    QHash<int, QByteArray> names;
    names[UserObject] = "UserObject";
    names[UserName] = "UserName";
    names[FullName] = "FullName";
    return names;

}

QPointer<SlackUser> UsersModel::updateUser(const QJsonObject &userData)
{
    const QString& userId = userData.value(QStringLiteral("id")).toString();
    QPointer<SlackUser> _user = m_users.value(userId);
    if (_user.isNull()) {
        qCWarning(lcUsersModel) << "no user found for" << userId << "adding new one";
        addUser(userData);
        _user = m_users.value(userId);
    } else {
        const QString previousBotId = _user->botId();
        _user->setData(userData);
        if (!previousBotId.isEmpty() && previousBotId != _user->botId())
            m_botUserIds.remove(previousBotId);
        if (!_user->botId().isEmpty())
            m_botUserIds.insert(_user->botId(), userId);
    }
    if (_user.isNull()) {
        qCWarning(lcUsersModel) << "still no user found for" << userId;
        return _user;
    }
    int row = m_userIds.indexOf(userId);
    QModelIndex index = QAbstractListModel::index(row, 0,  QModelIndex());
    emit dataChanged(index, index, roleNames().keys().toVector());
    //qDebug() << "updated user" << _user->userId() << _user->username();// << _user;
    return _user;
}

void UsersModel::addUser(SlackUser *user)
{
    if (user == nullptr) {
        return;
    }
    user->moveToThread(qApp->thread());
    const QString key = user->userId().isEmpty() ? user->botId() : user->userId();
    if (!user->botId().isEmpty())
        m_botUserIds.insert(user->botId(), key);
    int row = m_userIds.indexOf(key);
    if (row >= 0) {
        QPointer<SlackUser> existing = m_users.value(key);
        if (!existing.isNull() && existing.data() != user) {
            if (existing->username().isEmpty() && !user->username().isEmpty()) {
                existing->copyData(*user);
            }
            user->deleteLater();
        } else {
            m_users.insert(key, user);
        }
        QModelIndex index = QAbstractListModel::index(row, 0, QModelIndex());
        emit dataChanged(index, index, roleNames().keys().toVector());
    } else {
        const int insertRow = m_userIds.count();
        beginInsertRows(QModelIndex(), insertRow, insertRow);
        m_userIds.append(key);
        m_users.insert(key, user);
        endInsertRows();
        if (user->username().isEmpty()) {
            emit requestUserInfo(user);
        }
    }
}

void UsersModel::addUser(const QJsonObject &userData)
{
    SlackUser *user = new SlackUser;
    user->setData(userData);
    QQmlEngine::setObjectOwnership(user, QQmlEngine::CppOwnership);
    addUser(user);
}

void UsersModel::addUsers(const QList<QPointer<SlackUser>>& users, bool last)
{
    m_addingUsers = true;
    QList<QPair<QString, QPointer<SlackUser>>> newEntries;
    QList<int> updatedRows;

    for (QPointer<SlackUser> user : users) {
        if (user.isNull()) {
            continue;
        }
        const QString key = user->userId().isEmpty() ? user->botId() : user->userId();
        if (!user->botId().isEmpty())
            m_botUserIds.insert(user->botId(), key);
        if (m_users.contains(key)) {
            QPointer<SlackUser> existing = m_users.value(key);
            if (!existing.isNull() && existing.data() != user.data()) {
                if (existing->username().isEmpty() && !user->username().isEmpty()) {
                    existing->copyData(*user);
                    const int row = m_userIds.indexOf(key);
                    if (row >= 0) {
                        updatedRows.append(row);
                    }
                }
                user->deleteLater();
            }
            continue;
        }
        newEntries.append({key, user});
    }

    if (!newEntries.isEmpty()) {
        const int startRow = m_userIds.count();
        beginInsertRows(QModelIndex(), startRow, startRow + newEntries.count() - 1);
        for (const auto &entry : newEntries) {
            if (!m_users.contains(entry.first)) {
                m_users.insert(entry.first, entry.second);
                m_userIds.append(entry.first);
            } else if (!entry.second.isNull()) {
                entry.second->deleteLater();
            }
        }
        endInsertRows();
    }

    const QVector<int> allRoles = roleNames().keys().toVector();
    for (int row : updatedRows) {
        const QModelIndex idx = QAbstractListModel::index(row, 0, QModelIndex());
        emit dataChanged(idx, idx, allRoles);
    }

    if (last) {
        m_addingUsers = false;
        qCDebug(lcUsersModel) << "added users" << m_userIds.count() << m_users.count();
    }
}

QPointer<SlackUser> UsersModel::user(const QString &id)
{
    // Conversations reference U IDs while legacy bot messages can reference B IDs.
    const auto bot = m_botUserIds.constFind(id);
    if (bot != m_botUserIds.constEnd())
        return m_users.value(bot.value());
    createAndRequestInfo(id);
    return m_users.value(id);
}

void UsersModel::createAndRequestInfo(const QString &id)
{
//    if (m_addingUsers) {
//        qWarning() << "NOT ALL USERS ADDED!";
//    }
    if (!m_users.contains(id)) {
        QPointer<SlackUser> _user = new SlackUser;
        QQmlEngine::setObjectOwnership(_user, QQmlEngine::CppOwnership);
        _user->setUserId(id);
        addUser(_user);
    }
}

QStringList UsersModel::selectedUserIds()
{
    QStringList _list;
    for (QPointer<SlackUser> user : m_users){
        if (user->selected()) {
            _list.append(user->userId());
        }
    }
    return _list;
}

bool UsersModel::isSelected() const
{
    for (QPointer<SlackUser> user : m_users){
        if (user->selected()) {
            return true;
        }
    }
    return false;
}

void UsersModel::setSelected(int index)
{
    if (index < 0 || index >= m_userIds.size()) {
        return;
    }
    const QString _id = m_userIds.at(index);
    QPointer<SlackUser> u = m_users.value(_id);
    if (u.isNull()) {
        return;
    }
    u->setSelected(!u->selected());
    m_selected = isSelected();
    emit selectedChanged(m_selected);
}

void UsersModel::clearSelections()
{
    for (const QString& userId : m_userIds) {
        QPointer<SlackUser> user = m_users.value(userId);
        if (!user.isNull()) {
            user->setSelected(false);
        } else {
            qCWarning(lcUsersModel) << "null user in the model" << userId;
        }
    }
    m_selected = false;
    emit selectedChanged(m_selected);
}

bool UsersModel::usersFetched() const
{
    return m_usersFetched;
}

void UsersModel::setUsersFetched(bool usersFetched)
{
    m_usersFetched = usersFetched;
}

bool UsersModel::selected() const
{
    return m_selected;
}

QMap<QString, QPointer<SlackUser> > UsersModel::users() const
{
    return m_users;
}


