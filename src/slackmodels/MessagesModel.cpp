#include <QLoggingCategory>
#include <QDebug>
#include <QJsonObject>
#include <QJsonDocument>
#include <QQmlEngine>
#include <QDateTime>
#include <QJsonArray>
#include <QSet>
#include <QMutexLocker>
#include <QUrlQuery>
#include "UsersModel.h"
#include "ChatsModel.h"
#include "MessagesModel.h"
#include "messageformatter.h"
#include "imagescache.h"
#include "slacksecurity.h"
#include "debugblock.h"

Q_STATIC_LOGGING_CATEGORY(lcMessageListModel, "slaq.MessageListModel")
Q_STATIC_LOGGING_CATEGORY(lcReaction, "slaq.Reaction")

static const QRegularExpression &newUserPattern() {
    static const QRegularExpression re(QStringLiteral("<@([A-Z0-9]+)\\|([^>]+)>"));
    return re;
}

static const QRegularExpression &existingUserPattern() {
    static const QRegularExpression re(QStringLiteral("<@([A-Z0-9]+)>"));
    return re;
}

MessageListModel::MessageListModel(QObject *parent, UsersModel *usersModel, const QString &channelId, bool isThreadModel) : QAbstractListModel(parent),
    m_usersModel(usersModel), m_channelId(channelId), m_isThreadModel(isThreadModel) {
    if (m_usersModel != nullptr) {
        connect(m_usersModel, &UsersModel::dataChanged, this, &MessageListModel::usersModelChanged);
    }
}

MessageListModel::~MessageListModel()
{
    qDeleteAll(m_messages);
    m_messages.clear();
}

int MessageListModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);

    return m_messages.count();
}

QVariant MessageListModel::data(const QModelIndex &index, int role) const
{
    QMutexLocker locker(&m_modelMutex);

    int row = index.row();
    if (row >= m_messages.count() || row < 0) {
        qCWarning(lcMessageListModel) << "message Invalid row" << row;
        return QVariant();
    }

    Message* message = m_messages.at(row);
    if (message == nullptr) {
        qCWarning(lcMessageListModel) << "No message for row" << row;
        return QVariant();
    }

    switch(role) {
    case AppParts:
        return message->appMessage.rows;
    case MessageChannelId:
        return message->channel_id.isEmpty() ? m_channelId : message->channel_id;
    case MessageTeamId:
        return message->team_id;
    case Text:
        return message->appMessage.replacesFallback && message->huddleLinks.isEmpty() ? QString() : message->text;
    case Subtype:
        return message->subtype;
    case HuddleLinks:
        return message->huddleLinks;
    case OriginalText:
        return message->originalText;
    case User:
        if (message->user.isNull() && m_usersModel != nullptr) {
            locker.unlock();
            message->user = m_usersModel->user(message->user_id);
            if (message->user.isNull() && !message->user_id.isEmpty()) {
                m_usersModel->createAndRequestInfo(message->user_id);
            }
        }
        return QVariant::fromValue(message->user.data());
    case Time:
        return internalTsToDateTime(message->time);
    case DateString:
        return internalTsToDateTime(message->time).date().toString(QStringLiteral("MMM dd, yyyy"));
    case Timestamp:
        return message->time;
    case SlackTimestamp:
        return message->ts;
    case Attachments:
        return QVariant::fromValue(message->attachments);
    case Reactions:
        return QVariant::fromValue(message->reactions);
    case FileShares:
        return QVariant::fromValue(message->fileshares);
    case IsStarred:
        return QVariant::fromValue(message->isStarred);
    case IsChanged:
        return QVariant::fromValue(message->isChanged);
    case SearchChannelName:
        return message->channelName;
    case SearchUserName:
        return message->userName;
    case SearchPermalink:
        return message->permalink;
    case SameUser:
        return message->isSameUser;
    case TimeDiff:
        return message->timeDiffMs;
    case ThreadReplies: {
        for (QObject *rplyObj : message->replies) {
            ReplyField *rply = static_cast<ReplyField*>(rplyObj);
            if (rply->m_user.isNull() && !rply->m_userId.isEmpty() && m_usersModel != nullptr) {
                rply->m_user = m_usersModel->user(rply->m_userId);
            }
        }
        return QVariant::fromValue(message->replies);
    }
    case ThreadLatestReplyTime:
        return message->latestReplyTime ? internalTsToDateTime(message->latestReplyTime) : QDateTime();
    case ThreadReplyCount:
        return message->replyCount;
    case ThreadRepliesModel:
        return QVariant::fromValue(message->messageThread.data());
    case ThreadIsParentMessage:
        return isMessageThreadParent(message);
    case ThreadTs:
        return message->thread_ts;
    default:
        qCWarning(lcMessageListModel) << "Unhandled role" << role;
        return QVariant();
    }
}

void MessageListModel::updateReactionUsers(Message* message) {
    for (int i = message->reactions.size() - 1; i >= 0; --i) {
        QObject *r = message->reactions.at(i);
        Reaction* reaction = static_cast<Reaction*>(r);
        reaction->m_users.clear();
        for (const QString& userId : reaction->m_userIds) {
            ::SlackUser* user_ = m_usersModel ? m_usersModel->user(userId) : nullptr;
            if (user_ != nullptr) {
                reaction->m_users.append(user_->username());
            } else {
                reaction->m_users.append(userId);
            }
        }
        if (reaction->m_userIds.isEmpty()) {
            message->reactions.removeAt(i);
            reaction->deleteLater();
        } else {
            emit reaction->usersChanged();
        }
    }
}

bool MessageListModel::historyLoaded() const
{
    return m_historyLoaded;
}

void MessageListModel::setHistoryLoaded(bool historyLoaded)
{
    m_historyLoaded = historyLoaded;
}

bool MessageListModel::isThreadModel() const
{
    return m_isThreadModel;
}

MessageListModel *MessageListModel::createThread(Message *parentMessage)
{
    if (parentMessage != nullptr) {
        if (parentMessage->messageThread.isNull()) {
            parentMessage->thread_ts = parentMessage->ts;
            parentMessage->messageThread = QSharedPointer<MessageListModel>(new MessageListModel(parent(), m_usersModel, m_channelId, true));
            QQmlEngine::setObjectOwnership(parentMessage->messageThread.data(), QQmlEngine::CppOwnership);
            //parentMessage->messageThread->prependMessageToModel(parentMessage);

            if (!m_MessageThreads.contains(parentMessage->thread_ts)) {
                m_MessageThreads.insert(parentMessage->thread_ts, parentMessage->messageThread);
            }
            m_modelMutex.lock();
            int _index= m_messages.indexOf(parentMessage);
            m_modelMutex.unlock();
            if (_index >= 0) {
                QModelIndex modelIndex = index(_index);
                emit dataChanged(modelIndex, modelIndex, roleNames().keys().toVector());
            }
        }
        const int expectedReplies = parentMessage->replyCount;
        if (expectedReplies > parentMessage->messageThread->rowCount(QModelIndex()) - 1
            || parentMessage->messageThread->rowCount(QModelIndex()) == 0) {
            qCDebug(lcMessageListModel) << "requesting data for thread" << parentMessage->thread_ts;
            emit fetchMoreMessages(m_channelId, "", "", parentMessage->thread_ts);
        }
        return parentMessage->messageThread.data();
    }
    return nullptr;
}

Message *MessageListModel::messageAt(int row)
{
    QMutexLocker locker(&m_modelMutex);
    if (row < 0 || row >= m_messages.count()) {
        return nullptr;
    }
    return m_messages.at(row);
}

quint64 MessageListModel::lastMessage() const
{
    QMutexLocker locker(&m_modelMutex);
    if (m_messages.isEmpty()) {
        return 0;
    }
    quint64 _lastMsgTs = m_messages.at(0)->time;
    for (int i = 0; i < m_messages.count(); i++) {
        Message* message = m_messages.at(i);
        if (::compareSlackTs(message->time, _lastMsgTs) > 0) {
            _lastMsgTs = message->time;
        }
        if (!message->messageThread.isNull() && message->messageThread.data() != this) {
            locker.unlock();
            quint64 _lastMsgTsThread = message->messageThread->lastMessage();
            if (::compareSlackTs(_lastMsgTsThread, _lastMsgTs) > 0) {
                _lastMsgTs = _lastMsgTsThread;
            }
            locker.relock();
        }
    }
    return _lastMsgTs;
}

Message *MessageListModel::message(const QString &ts)
{
    QMutexLocker locker(&m_modelMutex);
    for (int i = 0; i < m_messages.count(); i++) {
        Message* message = m_messages.at(i);
        if (message->ts == ts) {
            return message;
        }
        if (!message->messageThread.isNull() && message->messageThread.data() != this) {
            locker.unlock();
            Message* threadedMsg = message->messageThread->message(ts);
            if (threadedMsg != nullptr) {
                return threadedMsg;
            }
            locker.relock();
        }
    }
    return nullptr;
}

Message *MessageListModel::message(quint64 ts)
{
    QMutexLocker locker(&m_modelMutex);
    for (int i = 0; i < m_messages.count(); i++) {
        Message* message = m_messages.at(i);
        if (message->time == ts) {
            return message;
        }
        if (!message->messageThread.isNull() && message->messageThread.data() != this) {
            locker.unlock();
            Message* threadedMsg = message->messageThread->message(ts);
            if (threadedMsg != nullptr) {
                return threadedMsg;
            }
            locker.relock();
        }
    }
    return nullptr;
}

bool MessageListModel::deleteMessage(quint64 ts)
{
    int removeIdx = -1;
    Message *toDelete = nullptr;
    QList<QSharedPointer<MessageListModel>> subthreads;
    {
        QMutexLocker locker(&m_modelMutex);
        for (int i = 0; i < m_messages.count(); i++) {
            Message* message = m_messages.at(i);
            if (message->time == ts) {
                removeIdx = i;
                toDelete = message;
                break;
            }
            if (!message->messageThread.isNull() && message->messageThread.data() != this) {
                subthreads.append(message->messageThread);
            }
        }
    }
    if (removeIdx >= 0) {
        beginRemoveRows(QModelIndex(), removeIdx, removeIdx);
        {
            QMutexLocker locker(&m_modelMutex);
            if (removeIdx < m_messages.count() && m_messages.at(removeIdx) == toDelete) {
                m_messages.removeAt(removeIdx);
            }
        }
        endRemoveRows();
        delete toDelete;
        return true;
    }
    for (const auto &threadModel : subthreads) {
        if (threadModel->deleteMessage(ts)) {
            return true;
        }
    }
    return false;
}

void MessageListModel::clear()
{
    beginResetModel();
    QList<Message*> oldMsgs;
    {
        QMutexLocker locker(&m_modelMutex);
        oldMsgs.swap(m_messages);
    }
    qDeleteAll(oldMsgs);
    endResetModel();
}

void MessageListModel::appendMessageToModel(Message *message)
{
    const int row = m_messages.size();
    beginInsertRows(QModelIndex(), row, row);
    {
        QMutexLocker locker(&m_modelMutex);
        m_messages.append(message);
    }
    endInsertRows();
}

void MessageListModel::prependMessageToModel(Message *message)
{
    beginInsertRows(QModelIndex(), 0, 0);
    {
        QMutexLocker locker(&m_modelMutex);
        m_messages.prepend(message);
    }
    endInsertRows();
}

void MessageListModel::modelDump()
{
#ifdef SLAQ_DEBUG
    const QString safeChannel = SlackSecurity::sanitizeFilename(m_channelId, QStringLiteral("channel"));
    const QString fileName = QStringLiteral("dump_ch_%1.json").arg(safeChannel);
    QFile dumpFile(fileName);
    if (!dumpFile.open(QIODevice::WriteOnly)) {
        qCWarning(lcMessageListModel) << "Failed to open dump file:" << fileName;
        return;
    }
    SlackSecurity::restrictFilePermissions(fileName);
    QJsonArray msgArray;
    for (Message* msg : m_messages) {
        msgArray.append(msg->toJson());
    }
    dumpFile.write(QJsonDocument(msgArray).toJson());
    dumpFile.close();
#else
    qCDebug(lcMessageListModel) << "Channel dump disabled in release builds";
#endif
}

void MessageListModel::sortMessages(bool asc)
{
    if (m_messages.size() < 2) {
        return;
    }
    beginResetModel();
    m_modelMutex.lock();
    std::sort(m_messages.begin(), m_messages.end(), Message::compare);
    m_modelMutex.unlock();
    endResetModel();
}

void MessageListModel::refresh()
{
    beginResetModel();
    endResetModel();
}

void MessageListModel::replaceMessage(Message *oldmessage, Message *message)
{
    QMutexLocker locker(&m_modelMutex);
    int index = m_messages.indexOf(oldmessage);
    if (index >= 0 && index < m_messages.size()) {
        m_messages.replace(index, message);
    }
}

void MessageListModel::preprocessMessage(Message *message)
{
    if (message->user.isNull()
            || (!message->user.isNull() && (message->user_id != message->user->userId()))) {
        message->user = m_usersModel->user(message->user_id);
        if (message->user.isNull()) {
            qCWarning(lcMessageListModel) << "user is null for " << message->user_id << message->userName << m_usersModel->users().count();
            //try to construct user from message
            if (!message->user_id.isEmpty()) {
                QPointer<::SlackUser> _user = new ::SlackUser(message->user_id, message->userName, nullptr);
                QQmlEngine::setObjectOwnership(_user, QQmlEngine::CppOwnership);
                message->user = _user;
                m_usersModel->addUser(_user);
            }
        }
    }

    findNewUsers(message->text);
}

QString MessageListModel::firstMessageTs() const
{
    QMutexLocker locker(&m_modelMutex);
    if (!m_messages.isEmpty()) {
        return m_messages.last()->ts;
    }
    return "";
}

QString MessageListModel::latestMessageTs() const
{
    QMutexLocker locker(&m_modelMutex);
    if (m_messages.isEmpty()) {
        return QString();
    }
    return m_isThreadModel ? m_messages.last()->ts : m_messages.first()->ts;
}

int MessageListModel::countUnread(quint64 lastRead)
{
    if (lastRead == 0) {
        qCWarning(lcMessageListModel, "last read not defined!");
        return 0;
    }
    QMutexLocker locker(&m_modelMutex);
    int unread = 0;
    for (int i = 0; i < m_messages.count(); ++i) {
        const Message *msg = m_messages.at(i);
        if (msg == nullptr) {
            continue;
        }
        if (msg->time > lastRead) {
            ++unread;
        } else {
            break;
        }
    }
    return unread;
}

QVariantMap MessageListModel::latestEditableMessage(const QString &userId) const
{
    if (userId.isEmpty())
        return {};

    QMutexLocker locker(&m_modelMutex);
    const Message *latest = nullptr;
    for (const Message *msg : m_messages) {
        if (!msg || msg->user_id != userId || msg->ts.isEmpty()
            || (m_isThreadModel && !isMessageThreadChild(msg)))
            continue;
        if (!msg->subtype.isEmpty() && msg->subtype != "me_message"
            && msg->subtype != "file_share" && msg->subtype != "thread_broadcast")
            continue;
        if (!latest || msg->time > latest->time)
            latest = msg;
    }
    if (!latest)
        return {};
    return {{QStringLiteral("ts"), latest->ts}, {QStringLiteral("text"), latest->originalText}};
}

int MessageListModel::firstUnreadRow(const QString &lastReadTs) const
{
    if (lastReadTs.isEmpty() || lastReadTs == QLatin1String("0000000000.000000") || m_isThreadModel) {
        return -1;
    }
    const quint64 lastRead = slackTsToInternalTs(lastReadTs);
    if (lastRead == 0) {
        return -1;
    }
    QMutexLocker locker(&m_modelMutex);
    if (m_messages.isEmpty()) {
        return -1;
    }
    // m_messages is ordered newest-first (index 0 at the bottom in ListView.BottomToTop).
    // Walk upward from newest to find the chronologically oldest unread message.
    int firstUnread = -1;
    for (int i = 0; i < m_messages.count(); ++i) {
        const Message *msg = m_messages.at(i);
        if (msg == nullptr) {
            continue;
        }
        if (msg->time > lastRead) {
            firstUnread = i;
        } else {
            break;
        }
    }
    return firstUnread;
}

int MessageListModel::rowForTimestamp(const QString &slackTs) const
{
    if (slackTs.isEmpty()) {
        return -1;
    }
    const quint64 targetTime = slackTsToInternalTs(slackTs);
    QMutexLocker locker(&m_modelMutex);
    for (int i = 0; i < m_messages.count(); ++i) {
        const Message *msg = m_messages.at(i);
        if (msg == nullptr) {
            continue;
        }
        if (msg->ts == slackTs || (targetTime > 0 && msg->time == targetTime)) {
            return i;
        }
    }
    return -1;
}

void MessageListModel::usersModelChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QVector<int> &roles)
{
    Q_UNUSED(bottomRight) //TODO: ??
    if (roles.isEmpty()) {
        qCWarning(lcMessageListModel) << __PRETTY_FUNCTION__ << "roles are empty";
        return;
    }
    UsersModel *srcUsers = qobject_cast<UsersModel*>(sender());
    if (srcUsers == nullptr) {
        srcUsers = m_usersModel;
    }
    if (srcUsers == nullptr) {
        return;
    }
    ::SlackUser* _user = qvariant_cast<::SlackUser*>(srcUsers->data(topLeft, roles.at(0)));
    if (_user != nullptr) {
        //qWarning() << "USER CHANGED" << _user->userId() << _user->username();
        //got thru messages and inform about user gets changed
        for (int i = 0; i < m_messages.count(); i++) {
            QPointer<::SlackUser> user = m_messages.at(i)->user;
            QString _userId = m_messages.at(i)->user_id;
            if (_userId.isEmpty() && !user.isNull()) {
                _userId = user->isBot() ? user->botId() : user->userId();
            }
            if (_userId.isEmpty()) {
                continue;
            }
            if (_userId == _user->userId() || (_userId == _user->botId())) {
                QModelIndex modelIndex = index(i);
                emit dataChanged(modelIndex, modelIndex, QVector<int>() << User);
            }
            Message *msg = m_messages.at(i);
            if (!msg->channelUserId.isEmpty() && msg->channelUserId == _user->userId()) {
                const QString displayName = !_user->fullName().isEmpty() ? _user->fullName() : _user->username();
                if (!displayName.isEmpty()) {
                    msg->channelName = QStringLiteral("@") + displayName;
                    QModelIndex modelIndex = index(i);
                    emit dataChanged(modelIndex, modelIndex, QVector<int>() << SearchChannelName);
                }
            }
        }
    }
}

void MessageListModel::processChildMessage(Message* message) {
    Message* parent_msg = this->message(message->thread_ts);
    if (parent_msg != nullptr) {
        if (message->time > parent_msg->replySummaryThrough && !parent_msg->liveReplyTimes.contains(message->time)) {
            parent_msg->liveReplyTimes.insert(message->time);
            ++parent_msg->replyCount;
        }
        parent_msg->latestReplyTime = qMax(parent_msg->latestReplyTime, message->time);
        bool hasUser = false;
        for (QObject *rplyObj : parent_msg->replies) {
            if (static_cast<ReplyField*>(rplyObj)->m_userId == message->user_id) {
                hasUser = true;
                break;
            }
        }
        if (!hasUser && !message->user_id.isEmpty()) {
            ReplyField *rf = new ReplyField;
            rf->moveToThread(qApp->thread());
            QQmlEngine::setObjectOwnership(rf, QQmlEngine::CppOwnership);
            rf->m_userId = message->user_id;
            rf->m_ts = message->time;
            rf->m_user = m_usersModel ? m_usersModel->user(message->user_id) : nullptr;
            parent_msg->replies.append(rf);
        }
        m_modelMutex.lock();
        const int parentRow = m_messages.indexOf(parent_msg);
        m_modelMutex.unlock();
        if (parentRow >= 0) {
            const QModelIndex idx = index(parentRow);
            emit dataChanged(idx, idx, {ThreadReplies, ThreadReplyCount, ThreadLatestReplyTime, ThreadTs});
        }
    }

    QSharedPointer<MessageListModel> thrdModel = m_MessageThreads.value(message->thread_ts);
    if (thrdModel == nullptr) {
        //thread was not opened yet. Will fetch it on 1st open using conversations api
        delete message;
        return;
    }
    if (parent_msg != nullptr && parent_msg->messageThread.isNull()) {
        parent_msg->messageThread = thrdModel;
    }
    const QString threadTs = message->thread_ts;
    if (thrdModel->message(message->ts) == nullptr) {
        message->parentMessage = parent_msg;
        thrdModel->prependMessageToModel(message);
        thrdModel->sortMessages();
    } else {
        delete message;
    }
    if (!m_MessageThreads.contains(threadTs)) {
        m_MessageThreads.insert(threadTs, thrdModel);
    }
}

void MessageListModel::addMessage(Message* message)
{
    preprocessMessage(message);
    updateReactionUsers(message);
    //check for thread
    if (isMessageThreadChild(message)) {
        processChildMessage(message);
    } else {
        // check if the message is parent thread
        if (m_MessageThreads.contains(message->ts) && message->messageThread == nullptr) {
            message->messageThread = m_MessageThreads.value(message->ts);
            //            message->messageThread->prependMessageToModel(message);
            //            message->messageThread->sortMessages();
        }
        m_modelMutex.lock();
        if (!m_messages.isEmpty()) {
            Message* prevMsg = m_messages.first();
            message->isSameUser = (prevMsg->user_id == message->user_id);
            message->timeDiffMs = internalTsDiff(prevMsg->time, message->time);
        }
        m_modelMutex.unlock();
        prependMessageToModel(message);
    }
}

void MessageListModel::updateMessage(Message *message, bool replace)
{
    if (message == nullptr) {
        return;
    }
    int _index_to_replace = -1;
    Message* oldmessage = nullptr;
    QSharedPointer<MessageListModel> targetThread;

    const bool _isChild = isMessageThreadChild(message);

    m_modelMutex.lock();
    if (replace) {
        for (int i = 0; i < m_messages.count(); i++) {
            Message* candidate = m_messages.at(i);
            if (_isChild && !isThreadModel()) {
                if (!candidate->messageThread.isNull() && candidate->thread_ts == message->thread_ts) {
                    targetThread = candidate->messageThread;
                    break;
                }
            } else if (candidate->time == message->time) {
                oldmessage = candidate;
                // Transfer ownership of child QObject lists from oldmessage when omitted in update,
                // so deleting oldmessage does not free objects now owned by message.
                message->messageThread = oldmessage->messageThread;
                if (message != oldmessage) {
                    if (message->attachments.isEmpty() && !oldmessage->attachments.isEmpty()) {
                        message->attachments.swap(oldmessage->attachments);
                    }
                    if (message->reactions.isEmpty() && !oldmessage->reactions.isEmpty()) {
                        message->reactions.swap(oldmessage->reactions);
                    }
                    if (message->fileshares.isEmpty() && !oldmessage->fileshares.isEmpty()) {
                        message->fileshares.swap(oldmessage->fileshares);
                    }
                    if (message->replies.isEmpty() && (!message->hasReplyCount || message->replyCount > 0)) {
                        message->replies.swap(oldmessage->replies);
                    }
                    if (!message->hasReplyCount) {
                        message->replyCount = qMax(message->replyCount, oldmessage->replyCount);
                        message->replySummaryThrough = qMax(message->replySummaryThrough, oldmessage->replySummaryThrough);
                        message->liveReplyTimes.swap(oldmessage->liveReplyTimes);
                    } else {
                        // A summary can arrive after a newer live reply, or omit latest_reply.
                        for (const auto ts : oldmessage->liveReplyTimes) {
                            if (ts > message->replySummaryThrough) {
                                message->liveReplyTimes.insert(ts);
                                if (message->replySummaryThrough) {
                                    ++message->replyCount;
                                    message->latestReplyTime = qMax(message->latestReplyTime, ts);
                                }
                            }
                        }
                    }
                    if (!message->latestReplyTime && message->replyCount > 0) {
                        message->latestReplyTime = oldmessage->latestReplyTime;
                    }
                    message->isSameUser = oldmessage->isSameUser;
                    message->timeDiffMs = oldmessage->timeDiffMs;
                }

                if (message->user.isNull()) {
                    message->user = m_usersModel->user(message->user_id);
                    if (message->user.isNull()) {
                        qCWarning(lcMessageListModel) << __PRETTY_FUNCTION__ << "user is null for " << message->user_id;
                    }
                }
                _index_to_replace = i;
                break;
            }
        }
    } else {
        _index_to_replace = m_messages.indexOf(message);
        if (_index_to_replace < 0 && _isChild && !isThreadModel()) {
            for (Message* msg : m_messages) {
                if (msg->thread_ts == message->thread_ts && msg->messageThread != nullptr) {
                    targetThread = msg->messageThread;
                    break;
                }
            }
        }
    }
    m_modelMutex.unlock();

    if (!targetThread.isNull()) {
        targetThread->updateMessage(message, replace);
        return;
    }

    if (_index_to_replace >= 0) {
        //qCDebug(lcMessageListModel) << "updating message:" << message->toJson() << message->user_id << oldmessage << _index_to_replace << replace;
        updateReactionUsers(message);
        Message *toDelete = nullptr;
        if (replace) {
            preprocessMessage(message);

            if (message->messageThread != nullptr) {
                //replace old parent message with new one in the thread
                message->messageThread->replaceMessage(oldmessage, message);
                message->messageThread->refresh();
            }
            if (message != oldmessage) {
                m_modelMutex.lock();
                m_messages.replace(_index_to_replace, message);
                m_modelMutex.unlock();
                toDelete = oldmessage;
            }
        }

        QModelIndex modelIndex = index(_index_to_replace);
        emit dataChanged(modelIndex, modelIndex, roleNames().keys().toVector());
        delete toDelete;
    } else if (replace) {
        delete message;
    }
}

void MessageListModel::findNewUsers(QString& message)
{
    //DEBUG_BLOCK

    QPointer<::SlackUser> user;
    QRegularExpressionMatchIterator i = newUserPattern().globalMatch(message);
    while (i.hasNext()) {
        QRegularExpressionMatch match = i.next();
        const QString& id = match.captured(1);
        user = m_usersModel->user(id);
        if (user.isNull()) {
            QString name = match.captured(2);
            user = new ::SlackUser(id, name, nullptr);
            QQmlEngine::setObjectOwnership(user, QQmlEngine::CppOwnership);
            if (QThread::currentThread() != qApp->thread()) {
                user->moveToThread(qApp->thread());
            }
            m_usersModel->addUser(user);
            //m_formatter.replaceUserInfo(user.data(), message);
        }
    }
    i = existingUserPattern().globalMatch(message);
    while (i.hasNext()) {
        QRegularExpressionMatch match = i.next();
        const QString& id = match.captured(1);
        user = m_usersModel->user(id);
//        if (!user.isNull()) {
//            m_formatter.replaceUserInfo(user.data(), message);
//        }
    }
}

void MessageListModel::addMessages(const QList<Message*> &messages, bool hasMore,
                                   const QString& threadTs, bool isThread)
{
    DEBUG_BLOCK(lcMessageListModel);
    qCDebug(lcMessageListModel) << "Adding" << messages.count() << "messages" << QThread::currentThreadId() <<
                hasMore << threadTs << isThread;


    if (threadTs.isEmpty()) {
        m_hasMore = hasMore;
        // Deduplicate against already loaded messages and handle both contiguous appends/prepends
        // and out-of-order windows (e.g. jumping to an older search result).
        QList<Message*> _toAppend;
        QList<Message*> _toPrepend;
        QList<Message*> _toMerge;
        for (Message* message : messages) {
            if (message == nullptr) {
                continue;
            }
            if (this->message(message->ts) != nullptr) {
                delete message;
                continue;
            }
            if (m_messages.isEmpty()) {
                // conversations.replies returns thread messages oldest-first (ascending),
                // whereas conversations.history returns channel messages newest-first (descending).
                // Model stores newest at index 0 (ListView.BottomToTop displays oldest at top).
                if (isThread)
                    _toPrepend.append(message);
                else
                    _toAppend.append(message);
                continue;
            }
            const quint64 newestTime = m_messages.first()->time;
            const quint64 oldestTime = m_messages.last()->time;
            if (isThread) {
                if (message->time > newestTime)
                    _toPrepend.append(message);
                else if (message->time < oldestTime)
                    _toAppend.prepend(message);
                else
                    _toMerge.append(message);
            } else {
                if (message->time > newestTime)
                    _toPrepend.prepend(message);
                else if (message->time < oldestTime)
                    _toAppend.append(message);
                else
                    _toMerge.append(message);
            }
        }
        if (_toAppend.count() > 0) {
            beginInsertRows(QModelIndex(), m_messages.count(), m_messages.count() + _toAppend.count() - 1);
            for (Message* message : _toAppend) {
                updateReactionUsers(message);
                preprocessMessage(message);
                if (!m_messages.isEmpty()) {
                    Message* prevMsg = m_messages.last();
                    prevMsg->isSameUser = (prevMsg->user_id == message->user_id);
                    prevMsg->timeDiffMs = internalTsDiff(prevMsg->time,  message->time);
                }
                m_modelMutex.lock();
                m_messages.append(message);
                m_modelMutex.unlock();
            }
            endInsertRows();
        }
        if (_toPrepend.count() > 0) {
            beginInsertRows(QModelIndex(), 0, _toPrepend.count() - 1);
            for (Message* message : _toPrepend) {
                updateReactionUsers(message);
                preprocessMessage(message);
                if (!m_messages.isEmpty()) {
                    Message* prevMsg = m_messages.first();
                    message->isSameUser = (prevMsg->user_id == message->user_id);
                    message->timeDiffMs = internalTsDiff(prevMsg->time,  message->time);
                }
                m_modelMutex.lock();
                m_messages.prepend(message);
                m_modelMutex.unlock();
            }
            endInsertRows();
        }
        if (_toMerge.count() > 0) {
            beginResetModel();
            for (Message *message : _toMerge) {
                updateReactionUsers(message);
                preprocessMessage(message);
                m_modelMutex.lock();
                m_messages.append(message);
                m_modelMutex.unlock();
            }
            {
                QMutexLocker locker(&m_modelMutex);
                std::sort(m_messages.begin(), m_messages.end(), Message::compare);
                for (int i = 0; i < m_messages.count(); ++i) {
                    if (i + 1 < m_messages.count()) {
                        m_messages[i]->isSameUser = (m_messages[i]->user_id == m_messages[i + 1]->user_id);
                        m_messages[i]->timeDiffMs = internalTsDiff(m_messages[i + 1]->time, m_messages[i]->time);
                    } else {
                        m_messages[i]->isSameUser = false;
                        m_messages[i]->timeDiffMs = 0;
                    }
                }
            }
            endResetModel();
        }
    } else {
        Message* parentMsg = message(threadTs);
        if (parentMsg != nullptr) {
            // check if the message is parent thread
            if (m_MessageThreads.contains(parentMsg->ts) && parentMsg->messageThread == nullptr) {
                parentMsg->messageThread = m_MessageThreads.value(parentMsg->ts);
            }
            if (parentMsg->messageThread != nullptr) {
                parentMsg->messageThread->addMessages(messages, hasMore, "", true);
            }
        }
    }
}

bool MessageListModel::canFetchMore(const QModelIndex &parent) const
{
    Q_UNUSED(parent)
    return m_hasMore;
}

void MessageListModel::requestMissedMessages()
{
    if (m_messages.isEmpty()) {
        emit fetchMoreMessages(m_channelId, "", "", "");
    } else {
        qCDebug(lcMessageListModel) << "called fetch more" << m_messages.last()->ts << m_messages.first()->ts;
        emit fetchMoreMessages(m_channelId, "", m_messages.first()->ts, "");
    }
}

void MessageListModel::fetchMore(const QModelIndex &parent)
{
    Q_UNUSED(parent)
    // disable has more temporarily until new messages arrives with real status
    // to avoid duplicate requests
    m_hasMore = false;
    if (m_messages.isEmpty()) {
        emit fetchMoreMessages(m_channelId, "", "", "");
    } else {
        qCDebug(lcMessageListModel) << "called fetch more" << m_messages.last()->ts << m_messages.first()->ts;
        emit fetchMoreMessages(m_channelId, m_messages.last()->ts, "", "");
    }
}

QHash<int, QByteArray> MessageListModel::roleNames() const
{
    QHash<int, QByteArray> names;
    names[AppParts] = "AppParts";
    names[MessageChannelId] = "MessageChannelId";
    names[MessageTeamId] = "MessageTeamId";
    names[Text] = "Text";
    names[Subtype] = "Subtype";
    names[HuddleLinks] = "HuddleLinks";
    names[OriginalText] = "OriginalText";
    names[User] = "User";
    names[Time] = "Time";
    names[DateString] = "DateString";
    names[Timestamp] = "Timestamp";
    names[SlackTimestamp] = "SlackTimestamp";
    names[Attachments] = "Attachments";
    names[Reactions] = "Reactions";
    names[FileShares] = "FileShares";
    names[IsStarred] = "IsStarred";
    names[IsChanged] = "IsChanged";
    names[SameUser] = "SameUser";
    names[TimeDiff] = "TimeDiff";
    names[SearchChannelName] = "ChannelName";
    names[SearchUserName] = "UserName";
    names[SearchPermalink] = "Permalink";
    names[ThreadReplies] = "ThreadReplies";
    names[ThreadLatestReplyTime] = "ThreadLatestReplyTime";
    names[ThreadReplyCount] = "ThreadReplyCount";
    names[ThreadRepliesModel] = "ThreadRepliesModel";
    names[ThreadIsParentMessage] = "ThreadIsParentMessage";
    names[ThreadTs] = "ThreadTs";
    return names;
}

//    if (!channel.value(QStringLiteral("isOpen")).toBool()) {
//        if (channel.value(QStringLiteral("type")).toString() == QStringLiteral("im")) {
//            openChat(channelId);
//        }
//    }

static bool huddleEnded(const QJsonObject &room)
{
    return room.value(QStringLiteral("has_ended")).toBool()
        || room.value(QStringLiteral("date_end")).toInteger() > 0
        || room.value(QStringLiteral("was_missed")).toBool()
        || room.value(QStringLiteral("was_rejected")).toBool();
}

static QString huddleSummary(const QJsonObject &room)
{
    QString status;
    if (room.value(QStringLiteral("was_missed")).toBool())
        status = MessageListModel::tr("Missed huddle");
    else if (room.value(QStringLiteral("was_rejected")).toBool())
        status = MessageListModel::tr("Huddle declined");
    else if (huddleEnded(room))
        status = MessageListModel::tr("Huddle ended");
    else if (room.value(QStringLiteral("date_start")).toInteger() > 0)
        status = MessageListModel::tr("Huddle started");
    else
        status = MessageListModel::tr("Huddle");

    QStringList details;
    const QString creator = room.value(QStringLiteral("created_by")).toString();
    static const QRegularExpression userId(QStringLiteral("^[UW][A-Z0-9]+$"));
    if (userId.match(creator).hasMatch())
        details << MessageListModel::tr("Started by %1").arg(QStringLiteral("<@%1>").arg(creator));

    const QJsonValue history = room.value(QStringLiteral("participant_history"));
    const QJsonValue current = room.value(QStringLiteral("participants"));
    if (history.isArray() || (current.isArray() && !huddleEnded(room))) {
        QSet<QString> people;
        for (const auto &list : {history.toArray(), current.toArray()}) {
            for (const auto &participant : list) {
                const QString id = participant.toString();
                if (!id.isEmpty())
                    people.insert(id);
            }
        }
        const int count = people.size();
        if (history.isArray())
            details << (count == 1 ? MessageListModel::tr("1 participant")
                                   : MessageListModel::tr("%1 participants").arg(count));
        else
            details << (count == 1 ? MessageListModel::tr("1 person in the huddle")
                                   : MessageListModel::tr("%1 people in the huddle").arg(count));
    }
    return details.isEmpty() ? status : status + QStringLiteral(" — ") + details.join(QStringLiteral(" · "));
}

static QStringList messageHuddleLinks(const QString &text, const QJsonObject &room)
{
    QStringList links;
    static const QRegularExpression pathPattern(QStringLiteral(
        R"(^/huddle/(?:[TE][A-Z0-9]+/)?[CDG][A-Z0-9]+/?$)"));
    auto addLink = [&links](const QString &value) {
        const QUrl url(value, QUrl::StrictMode);
        if (url.isValid() && url.scheme() == QStringLiteral("https")
            && url.authority() == QStringLiteral("app.slack.com")
            && pathPattern.match(url.path()).hasMatch() && !links.contains(value)) {
            links.append(value);
        }
    };

    if (!room.isEmpty() && !huddleEnded(room))
        addLink(room.value(QStringLiteral("huddle_link")).toString());

    if (!text.contains(QStringLiteral("app.slack.com/huddle/"), Qt::CaseInsensitive))
        return links;

    // Consume the entire Slack link so its display label cannot become a join target.
    static const QRegularExpression targets(QStringLiteral(
        R"rx(<([^<>|]+)(?:\|[^<>]*)?>|(?:^|[\s(\[])(https://[^\s<>]+))rx"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression trailingPunctuation(QStringLiteral(R"([.,!?:;)\]]+$)"));
    auto matches = targets.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        QString target = match.captured(1);
        if (target.isEmpty())
            target = match.captured(2).remove(trailingPunctuation);
        addLink(target.replace(QStringLiteral("&amp;"), QStringLiteral("&")));
    }
    return links;
}

void Message::setData(const QJsonObject &data)
{
    //qDebug() << "message" << data;
    type = data.value(QStringLiteral("type")).toString();
    ts = data.value(QStringLiteral("ts")).toString();
    time = slackTsToInternalTs(ts);
    const QJsonValue thread_ = data.value(QStringLiteral("thread_ts"));
    if (!thread_.isUndefined()) {
        thread_ts = thread_.toString();
    }
    isChanged = !data.value(QStringLiteral("edited")).isUndefined();
    //    qDebug() << ts << time;
    //    Q_ASSERT(time.isValid());

    text = data.value(QStringLiteral("text")).toString();
    originalText = text;
    appMessage = AppMessageParts::parse(data);
    const QJsonObject room = data.value(QStringLiteral("room")).toObject();
    huddleLinks = messageHuddleLinks(text, room);
    const QJsonValue chan_ = data.value(QStringLiteral("channel"));
    if (chan_.isString()) {
        channel_id = chan_.toString();
    } else if (chan_.isObject()) {
        const QJsonObject& chanObj = chan_.toObject();
        channel_id = chanObj.value(QStringLiteral("id")).toString();
        channelName = chanObj.value(QStringLiteral("name")).toString();
    }
    user_id = data.value(QStringLiteral("user")).toString();
    subtype = data.value(QStringLiteral("subtype")).toString();
    if (subtype == QStringLiteral("huddle_thread")
        || room.value(QStringLiteral("call_family")).toString() == QStringLiteral("huddle")) {
        const QString summary = huddleSummary(room);
        text = text.trimmed().isEmpty() ? summary : summary + QLatin1Char('\n') + text;
    }
    //search results
    userName = data.value(QStringLiteral("username")).toString();
    permalink = QUrl(data.value(QStringLiteral("permalink")).toString());
    if (thread_ts.isEmpty() && permalink.isValid()) {
        const QString permalinkThreadTs = QUrlQuery(permalink).queryItemValue(QStringLiteral("thread_ts"));
        if (!permalinkThreadTs.isEmpty()) {
            thread_ts = permalinkThreadTs;
        }
    }
    if (user_id.isEmpty()) {
        const QString& subtype = data.value(QStringLiteral("subtype")).toString(QStringLiteral("default"));
        if (subtype == QStringLiteral("bot_message")) {
            user_id = data.value(QStringLiteral("bot_id")).toString();
        }
    }

    const QJsonValue count = data.value(QStringLiteral("reply_count"));
    hasReplyCount = count.isDouble();
    replyCount = count.toInt(0);
    latestReplyTime = slackTsToInternalTs(data.value(QStringLiteral("latest_reply")).toString());

    const QJsonArray repliesArr = data.value(QStringLiteral("replies")).toArray();
    if (!repliesArr.isEmpty()) {
        QSet<quint64> replyTimes;
        for (const QJsonValue &repliesValue : repliesArr) {
            const auto reply = repliesValue.toObject();
            const auto replyTime = slackTsToInternalTs(reply.value(QStringLiteral("ts")).toString());
            if (!replyTime || replyTime == time || replyTimes.contains(replyTime))
                continue;
            replyTimes.insert(replyTime);
            ReplyField *msgReply = new ReplyField;
            msgReply->moveToThread(qApp->thread());
            msgReply->setData(reply);
            latestReplyTime = qMax(latestReplyTime, msgReply->m_ts);
            QQmlEngine::setObjectOwnership(msgReply, QQmlEngine::CppOwnership);
            replies.append(msgReply);
        }
        if (!hasReplyCount)
            replyCount = replyTimes.size();
    } else {
        const QJsonArray replyUsersArr = data.value(QStringLiteral("reply_users")).toArray();
        for (const QJsonValue &userVal : replyUsersArr) {
            const QString uid = userVal.toString();
            if (uid.isEmpty()) {
                continue;
            }
            ReplyField *msgReply = new ReplyField;
            msgReply->moveToThread(qApp->thread());
            msgReply->m_userId = uid;
            msgReply->m_ts = latestReplyTime;
            QQmlEngine::setObjectOwnership(msgReply, QQmlEngine::CppOwnership);
            replies.append(msgReply);
        }
    }
    replySummaryThrough = latestReplyTime;

    for (const QJsonValue &reactionValue : data.value("reactions").toArray()) {
        Reaction *reaction = new Reaction;
        reaction->moveToThread(qApp->thread());
        reaction->setData(reactionValue.toObject());
        QQmlEngine::setObjectOwnership(reaction, QQmlEngine::CppOwnership);
        reactions.append(reaction);
    }

    for (const QJsonValue &attachmentValue : data.value(QStringLiteral("attachments")).toArray()) {
        Attachment* attachment = new Attachment;
        attachment->setData(attachmentValue.toObject());
        QQmlEngine::setObjectOwnership(attachment, QQmlEngine::CppOwnership);
        attachments.append(attachment);
    }
    const QJsonValue& filesArrayValue = data.value(QStringLiteral("files"));

    //sometimes messages dont have subtype, but have "files" array
    if (subtype == QStringLiteral("file_share") || filesArrayValue.isUndefined() == false) {
        //qDebug().noquote() << "file share json:" << QJsonDocument(data).toJson();
        if (filesArrayValue.isUndefined()) {
            const QJsonValue& fileValue = data.value(QStringLiteral("file"));
            if (!fileValue.isUndefined()) {
                FileShare* fileshare = new FileShare;
                fileshare->setData(fileValue.toObject());
                QQmlEngine::setObjectOwnership(fileshare, QQmlEngine::CppOwnership);
                fileshares.append(fileshare);
            }
        } else {
            for (const QJsonValue &filesValue : filesArrayValue.toArray()) {
                FileShare* fileshare = new FileShare;
                fileshare->setData(filesValue.toObject());
                QQmlEngine::setObjectOwnership(fileshare, QQmlEngine::CppOwnership);
                fileshares.append(fileshare);
            }
        }
    }
}

Attachment::Attachment(QObject *parent): QObject(parent) {}

Attachment::~Attachment()
{
    qDeleteAll(fields);
}

void Attachment::setData(const QJsonObject &data)
{
    //qDebug().noquote() << "attach:" << QJsonDocument(data).toJson();
    titleLink = QUrl(data.value(QStringLiteral("title_link")).toString());
    title = data.value(QStringLiteral("title")).toString();
    plainTitle = title;
    pretext = data.value(QStringLiteral("pretext")).toString();
    text = data.value(QStringLiteral("text")).toString();
    fallback = data.value(QStringLiteral("fallback")).toString();
    from_url = QUrl(data.value(QStringLiteral("from_url")).toString());
    original_url = QUrl(data.value(QStringLiteral("original_url")).toString());
    if (titleLink.isEmpty())
        titleLink = SlackSecurity::isSafeExternalUrl(from_url) ? from_url : original_url;
    appMessage = AppMessageParts::parse(data, titleLink);
    if (!appMessage.replacesFallback && title.isEmpty() && text.isEmpty() && data.value("fields").toArray().isEmpty())
        text = fallback;

    author_name = data.value(QStringLiteral("author_name")).toString();
    hasExplicitAuthor = !author_name.isEmpty();
    author_link = QUrl(data.value(QStringLiteral("author_link")).toString());
    author_icon = QUrl(data.value(QStringLiteral("author_icon")).toString());
    thumb_url = QUrl(data.value(QStringLiteral("thumb_url")).toString());
    thumb_size = QSize(data.value("thumb_width").toInt(), data.value("thumb_height").toInt());
    footer = data.value(QStringLiteral("footer")).toString();
    footer_icon = QUrl(data.value(QStringLiteral("footer_icon")).toString());
    m_isAnimated = data.value(QStringLiteral("is_animated")).toBool(false);
    service_name = data.value(QStringLiteral("service_name")).toString();
    service_url = QUrl(data.value(QStringLiteral("service_url")).toString());
    service_icon = QUrl(data.value(QStringLiteral("service_icon")).toString());
    video_html = data.value(QStringLiteral("video_html")).toString();
    video_html_size = QSize(data.value("video_html_width").toInt(), data.value("video_html_height").toInt());

    if (author_name.isEmpty()) {
        //try service name instead
        author_name = service_name;
    }
    if (author_icon.isEmpty()) {
        author_icon = service_icon;
    }
    if (!author_link.isEmpty() && SlackSecurity::isSafeExternalUrl(author_link)) {
        author_name = QStringLiteral("<%1|%2>").arg(author_link.toString(), author_name);
    }
    if (!title.isEmpty() && SlackSecurity::isSafeExternalUrl(titleLink)) {
        title = QStringLiteral("<%1|%2>").arg(titleLink.toString(), title);
    }


    imageSize = QSize(data.value("image_width").toInt(), data.value("image_height").toInt());
    imageUrl = QUrl(data.value("image_url").toString());
    ts = QDateTime::fromSecsSinceEpoch(data.value(QStringLiteral("ts")).toInt());

    color = data.value(QStringLiteral("color")).toString();
    hasCustomColor = !color.isEmpty();
    if (color.isEmpty()) {
        color = QStringLiteral("theme");
    } else if (color == QStringLiteral("good")) {
        color = QStringLiteral("#6CC644");
    } else if (color == QStringLiteral("warning")) {
        color = QStringLiteral("#E67E22");
    } else if (color == QStringLiteral("danger")) {
        color = QStringLiteral("#D00000");
    } else if (!color.startsWith("#")) {
        color = "#" + color;
    }


    foreach (const QJsonValue &fieldValue, data.value(QStringLiteral("fields")).toArray()) {
        AttachmentField* field = new AttachmentField;
        QQmlEngine::setObjectOwnership(field, QQmlEngine::CppOwnership);
        field->setData((fieldValue.toObject()));
        fields.append(field);
    }
}

Reaction::Reaction(QObject *parent) : QObject(parent) {}

void Reaction::setData(const QJsonObject &data)
{
    //qDebug().noquote() << "reaction" << QJsonDocument(data).toJson();
    m_name = data.value(QStringLiteral("name")).toString();
    //get rid of "skin-tone"
    //TODO: adopt of skin tones
    int toneIndex = m_name.indexOf("::");
    if (toneIndex != -1) {
        m_name.truncate(toneIndex);
    }
    m_emojiInfo = ImagesCache::instance()->getEmojiInfo(m_name);
    if (m_emojiInfo == nullptr) {
        qCWarning(lcReaction) << "Cant find emoji info for name" << m_name;
    }

    const QJsonArray usersList = data[QStringLiteral("users")].toArray();
    for (const QJsonValue &usersValue : usersList) {
        m_userIds.append(usersValue.toString());
    }
}

QString Reaction::name() const
{
    return m_name;
}

EmojiInfo *Reaction::getEmojiInfo() const
{
    return m_emojiInfo;
}

void Reaction::setEmojiInfo(EmojiInfo *emojiInfo)
{
    m_emojiInfo = emojiInfo;
}

void Reaction::setName(const QString &name)
{
    m_name = name;
}

void Reaction::appendUser(const QString &userName)
{
    m_users.append(userName);
    emit usersChanged();
}

AttachmentField::AttachmentField(QObject *parent): QObject(parent) {}

void AttachmentField::setData(const QJsonObject &data)
{
    m_title = data.value(QStringLiteral("title")).toString();
    m_value = data.value(QStringLiteral("value")).toString();
    m_isShort = data.value(QStringLiteral("short")).toBool();
}

FileShare::FileShare(QObject *parent) : QObject (parent) {}

FileShare::~FileShare()
{
    qDeleteAll(m_reactions);
    m_reactions.clear();
}

bool FileShare::isHeifImage() const
{
    return m_mimetype.startsWith("image/heic", Qt::CaseInsensitive)
        || m_mimetype.startsWith("image/heif", Qt::CaseInsensitive)
        || m_filetype.compare("heic", Qt::CaseInsensitive) == 0
        || m_filetype.compare("heif", Qt::CaseInsensitive) == 0
        || m_name.endsWith(".heic", Qt::CaseInsensitive)
        || m_name.endsWith(".heif", Qt::CaseInsensitive);
}

void FileShare::setData(const QJsonObject &data)
{
    m_id = data.value(QStringLiteral("id")).toString();
    m_created = QDateTime::fromSecsSinceEpoch(data.value(QStringLiteral("created")).toInt());
    m_name = data.value(QStringLiteral("name")).toString();
    m_userId = data.value(QStringLiteral("user")).toString();
    m_title = data.value(QStringLiteral("title")).toString();
    m_mimetype = data.value(QStringLiteral("mimetype")).toString();
    m_filetype = data.value(QStringLiteral("filetype")).toString();
    m_pretty_type = data.value(QStringLiteral("pretty_type")).toString();
    const QString& _mode = data.value(QStringLiteral("mode")).toString();
    if (_mode == "hosted") {
        m_mode = Hosted;
    } if (_mode == "external") {
        m_mode = External;
    } if (_mode == "snippet") {
        m_mode = Snipped;
    } if (_mode == "post") {
        m_mode = Post;
    }
    m_editable = data.value(QStringLiteral("external_type")).toBool(true);
    m_is_external = data.value(QStringLiteral("external_type")).toBool(false);
    m_external_type = data.value(QStringLiteral("external_type")).toString();
    m_username = data.value(QStringLiteral("username")).toString();
    m_size = (quint64)data.value(QStringLiteral("size")).toInt(0);
    m_url_private = QUrl(data.value(QStringLiteral("url_private")).toString());
    m_url_private_download = QUrl(data.value(QStringLiteral("url_private_download")).toString());
    m_imagePreviewUrl.clear();
    for (int width : {2048, 1920, 1600, 1280, 1024, 960, 800, 720, 480, 360, 160, 80, 64}) {
        const QString preview = data.value(QStringLiteral("thumb_%1").arg(width)).toString();
        if (!preview.isEmpty()) {
            m_imagePreviewUrl = QUrl(preview);
            break;
        }
    }
    m_thumb_video = QUrl(data.value(QStringLiteral("thumb_video")).toString());
    m_thumb_64 = QUrl(data.value(QStringLiteral("thumb_64")).toString());
    m_thumb_80 = QUrl(data.value(QStringLiteral("thumb_80")).toString());
    m_thumb_360 = QUrl(data.value(QStringLiteral("thumb_360")).toString());
    m_thumb_360_gif = QUrl(data.value(QStringLiteral("thumb_360_gif")).toString());
    m_thumb_360_size = QSize(data.value(QStringLiteral("thumb_360_w")).toInt(100),
                             data.value(QStringLiteral("thumb_360_h")).toInt(100));
    m_thumb_480 = QUrl(data.value(QStringLiteral("thumb_480")).toString());
    m_thumb_480_size = QSize(data.value(QStringLiteral("thumb_480_w")).toInt(100),
                             data.value(QStringLiteral("thumb_480_h")).toInt(100));
    m_original_size = QSize(data.value(QStringLiteral("original_w")).toInt(100),
                            data.value(QStringLiteral("original_h")).toInt(100));
    m_thumb_160 = QUrl(data.value(QStringLiteral("thumb_160")).toString());
    m_permalink = QUrl(data.value(QStringLiteral("permalink")).toString());
    m_permalink_public = QUrl(data.value(QStringLiteral("permalink_public")).toString());
    m_edit_link = QUrl(data.value(QStringLiteral("edit_link")).toString());
    m_preview = data.value(QStringLiteral("preview")).toString();
    m_preview_highlight = data.value(QStringLiteral("preview_highlight")).toString();
    m_lines = data.value(QStringLiteral("lines")).toInt(0);
    m_lines_more = data.value(QStringLiteral("lines_more")).toInt(0);
    m_is_public = data.value(QStringLiteral("is_public")).toBool(true);
    m_public_url_shared = data.value(QStringLiteral("public_url_shared")).toBool(true);
    m_display_as_bot = data.value(QStringLiteral("display_as_bot")).toBool(false);
    foreach (const QJsonValue &channelValue, data.value(QStringLiteral("channels")).toArray()) {
        m_channels << channelValue.toString();
    }
    foreach (const QJsonValue &groupValue, data.value(QStringLiteral("groups")).toArray()) {
        m_groups << groupValue.toString();
    }
    foreach (const QJsonValue &imValue, data.value(QStringLiteral("ims")).toArray()) {
        m_ims << imValue.toString();
    }
    m_initial_comment = data.value(QStringLiteral("initial_comment")).toString();
    m_num_stars = data.value(QStringLiteral("num_stars")).toInt(0);
    m_is_starred = data.value(QStringLiteral("is_starred")).toBool(false);
    foreach (const QJsonValue &pinnedlValue, data.value(QStringLiteral("pinned_to")).toArray()) {
        m_pinned_to << pinnedlValue.toString();
    }

    for (const QJsonValue &reactionValue : data.value("reactions").toArray()) {
        Reaction *reaction = new Reaction;
        reaction->moveToThread(qApp->thread());
        reaction->setData(reactionValue.toObject());
        QQmlEngine::setObjectOwnership(reaction, QQmlEngine::CppOwnership);
        m_reactions.append(reaction);
    }
    m_comments_count = data.value(QStringLiteral("m_comments_count")).toInt(0);
}

ReplyField::ReplyField(QObject *parent): QObject(parent) {}

void ReplyField::setData(const QJsonObject &data)
{
    m_userId = data.value(QStringLiteral("user")).toString();
    m_ts = slackTsToInternalTs(data.value(QStringLiteral("ts")).toString());
}
