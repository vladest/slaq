#include <QLoggingCategory>
#include <QRegularExpression>
#include <algorithm>
#include "ChatsModel.h"
#include "searchmessagesmodel.h"

Q_STATIC_LOGGING_CATEGORY(lcSearchMessagesModel, "slaq.SearchMessagesModel")

namespace {

bool looksLikeSlackUserId(const QString &value)
{
    static const QRegularExpression re(QStringLiteral("^[UW][A-Z0-9]{6,}$"));
    return re.match(value).hasMatch();
}

QString formatMpimName(const QString &rawName)
{
    if (!rawName.startsWith(QLatin1String("mpdm-"))) {
        return rawName;
    }
    QString stripped = rawName.mid(5);
    const int lastDash = stripped.lastIndexOf(QLatin1Char('-'));
    if (lastDash > 0) {
        stripped = stripped.left(lastDash);
    }
    const QStringList members = stripped.split(QLatin1String("--"), Qt::SkipEmptyParts);
    return members.isEmpty() ? rawName : members.join(QStringLiteral(", "));
}

QString resolveSearchChannelLabel(Message *message,
                                  const QJsonObject &channelObj,
                                  ChatsModel *chatsModel,
                                  UsersModel *usersModel)
{
    const QString rawName = channelObj.value(QStringLiteral("name")).toString();

    if (chatsModel != nullptr && !message->channel_id.isEmpty()) {
        if (Chat *chat = chatsModel->chat(message->channel_id)) {
            if (chat->type == ChatsModel::Channel || chat->type == ChatsModel::Group) {
                const QString name = !chat->readableName.isEmpty() ? chat->readableName : chat->name;
                return name.isEmpty() ? QString() : (QStringLiteral("#") + name);
            }
            if (chat->type == ChatsModel::Conversation) {
                const QString peerUserId = !chat->user.isEmpty()
                                               ? chat->user
                                               : (looksLikeSlackUserId(rawName) ? rawName : QString());
                if (!peerUserId.isEmpty()) {
                    message->channelUserId = peerUserId;
                    if (usersModel != nullptr) {
                        if (SlackUser *u = usersModel->user(peerUserId)) {
                            const QString display = !u->fullName().isEmpty() ? u->fullName() : u->username();
                            if (!display.isEmpty()) {
                                return QStringLiteral("@") + display;
                            }
                        } else {
                            usersModel->createAndRequestInfo(peerUserId);
                        }
                    }
                }
                const QString fallback = !chat->readableName.isEmpty() ? chat->readableName : chat->name;
                if (!fallback.isEmpty() && !looksLikeSlackUserId(fallback)) {
                    return QStringLiteral("@") + fallback;
                }
                return QObject::tr("Direct message");
            }
            if (chat->type == ChatsModel::MultiUserConversation) {
                if (!chat->readableName.isEmpty()) {
                    return chat->readableName;
                }
                return formatMpimName(chat->name);
            }
        }
    }

    const bool isIm = channelObj.value(QStringLiteral("is_im")).toBool(false)
                      || message->channel_id.startsWith(QLatin1Char('D'));
    const bool isMpim = channelObj.value(QStringLiteral("is_mpim")).toBool(false)
                        || rawName.startsWith(QLatin1String("mpdm-"));

    if (isIm || looksLikeSlackUserId(rawName)) {
        if (looksLikeSlackUserId(rawName)) {
            message->channelUserId = rawName;
            if (usersModel != nullptr) {
                if (SlackUser *u = usersModel->user(rawName)) {
                    const QString display = !u->fullName().isEmpty() ? u->fullName() : u->username();
                    if (!display.isEmpty()) {
                        return QStringLiteral("@") + display;
                    }
                } else {
                    usersModel->createAndRequestInfo(rawName);
                }
            }
            return QObject::tr("Direct message");
        }
        return rawName.isEmpty() ? QObject::tr("Direct message") : (QStringLiteral("@") + rawName);
    }

    if (isMpim) {
        return formatMpimName(rawName);
    }

    return rawName.isEmpty() ? QString() : (QStringLiteral("#") + rawName);
}

} // namespace

SearchMessagesModel::SearchMessagesModel(QObject *parent,
                                         UsersModel *usersModel,
                                         const QString &channelId) :
    MessageListModel(parent, usersModel, channelId) {}

QList<int> SearchMessagesModel::searchPagesRetrieved() const
{
    return m_searchPagesRetrieved;
}

void SearchMessagesModel::setPaginationEnabled(bool enabled)
{
    m_paginationEnabled = enabled;
}

void SearchMessagesModel::addSearchMessages(const QJsonArray &messages,
                                            int page,
                                            ChatsModel *chatsModel,
                                            UsersModel *usersModel,
                                            const QString &teamId,
                                            const QString &teamNamePrefix,
                                            bool mergeSorted)
{
    qCDebug(lcSearchMessagesModel) << "Adding" << messages.count() << "search messages";
    UsersModel *effectiveUsers = usersModel != nullptr ? usersModel : m_usersModel;
    if (effectiveUsers != nullptr) {
        connect(effectiveUsers, &UsersModel::dataChanged,
                this, &MessageListModel::usersModelChanged, Qt::UniqueConnection);
    }

    QList<Message*> parsed;
    parsed.reserve(messages.count());

    for (const QJsonValue &messageData : messages) {
        const QJsonObject messageObject = messageData.toObject();
        if (messageObject.value(QStringLiteral("subtype")).toString() == "file_comment") {
            continue; //TODO: not yet supported
        }
        Message* message = new Message;
        message->setData(messageObject);
        if (!teamId.isEmpty()) {
            message->team_id = teamId;
        }
        if (message->user_id.isEmpty()) {
            qCWarning(lcSearchMessagesModel) << "user id is empty" << messageObject;
        }
        if (effectiveUsers != nullptr) {
            message->user = effectiveUsers->user(message->user_id);
        }
        const QJsonObject channelObj = messageObject.value(QStringLiteral("channel")).toObject();
        QString label = resolveSearchChannelLabel(message, channelObj, chatsModel, effectiveUsers);
        if (!teamNamePrefix.isEmpty()) {
            label = label.isEmpty()
                        ? teamNamePrefix
                        : (teamNamePrefix + QStringLiteral(" · ") + label);
        }
        message->channelName = label;
        parsed.append(message);
    }

    m_lastPageFetched = page;
    if (!m_searchPagesRetrieved.contains(page)) {
        m_searchPagesRetrieved.append(page);
    }
    m_fetched += messages.size();

    if (parsed.isEmpty()) {
        return;
    }

    if (mergeSorted && !m_messages.isEmpty()) {
        beginResetModel();
        {
            QMutexLocker locker(&m_modelMutex);
            m_messages.append(parsed);
            std::sort(m_messages.begin(), m_messages.end(), Message::compare);
        }
        endResetModel();
    } else {
        const int first = m_messages.count();
        const int last = first + parsed.count() - 1;
        beginInsertRows(QModelIndex(), first, last);
        {
            QMutexLocker locker(&m_modelMutex);
            m_messages.append(parsed);
        }
        endInsertRows();
    }
}

QString SearchMessagesModel::searchQuery() const
{
    return m_searchQuery;
}

void SearchMessagesModel::setSearchQuery(const QString &searchQuery)
{
    if (searchQuery != m_searchQuery) {
        m_searchPagesRetrieved.clear();
        m_searchQuery = searchQuery;
        m_fetched = 0;
        m_lastPageFetched = -1;
        m_total = 0;
    }
}

void SearchMessagesModel::preallocateTotal(int total)
{
    m_total = total;
}

bool SearchMessagesModel::canFetchMore(const QModelIndex &parent) const
{
    Q_UNUSED(parent)
    qCDebug(lcSearchMessagesModel) << "called can fetch more" << parent << m_fetched << m_total << m_paginationEnabled;
    return m_paginationEnabled && m_fetched < m_total;
}

void SearchMessagesModel::fetchMore(const QModelIndex &parent)
{
    Q_UNUSED(parent)
    if (!m_paginationEnabled) {
        return;
    }
    qCDebug(lcSearchMessagesModel) << "called fetch more" << parent;
    emit fetchMoreData(m_searchQuery, m_lastPageFetched + 1);
}
