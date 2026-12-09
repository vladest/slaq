#include <QLoggingCategory>
#include "searchmessagesmodel.h"

Q_STATIC_LOGGING_CATEGORY(lcSearchMessagesModel, "slaq.SearchMessagesModel")

SearchMessagesModel::SearchMessagesModel(QObject *parent,
                                         UsersModel *usersModel,
                                         const QString &channelId) :
    MessageListModel(parent, usersModel, channelId) {}

QList<int> SearchMessagesModel::searchPagesRetrieved() const
{
    return m_searchPagesRetrieved;
}

void SearchMessagesModel::addSearchMessages(const QJsonArray &messages, int page)
{
    qCDebug(lcSearchMessagesModel) << "Adding" << messages.count() << "search messages";
    QList<Message*> parsed;
    parsed.reserve(messages.count());

    for (const QJsonValue &messageData : messages) {
        const QJsonObject messageObject = messageData.toObject();
        if (messageObject.value(QStringLiteral("subtype")).toString() == "file_comment") {
            continue; //TODO: not yet supported
        }
        Message* message = new Message;
        message->setData(messageObject);
        if (message->user_id.isEmpty()) {
            qCWarning(lcSearchMessagesModel) << "user id is empty" << messageObject;
        }
        if (m_usersModel) {
            message->user = m_usersModel->user(message->user_id);
        }
        parsed.append(message);
    }

    if (!parsed.isEmpty()) {
        const int first = m_messages.count();
        const int last = first + parsed.count() - 1;
        beginInsertRows(QModelIndex(), first, last);
        {
            QMutexLocker locker(&m_modelMutex);
            m_messages.append(parsed);
        }
        endInsertRows();
    }
    m_lastPageFetched = page;
}

int SearchMessagesModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);

    return m_fetched;
}

void SearchMessagesModel::searchPageRetrieved(int page, int items)
{
    if (!m_searchPagesRetrieved.contains(page)) {
        m_searchPagesRetrieved.append(page);
        m_fetched += items;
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
    qCDebug(lcSearchMessagesModel) << "called can fetch more" << parent << m_fetched << m_total;
    return m_fetched < m_total;
}

void SearchMessagesModel::fetchMore(const QModelIndex &parent)
{
    Q_UNUSED(parent)
    qCDebug(lcSearchMessagesModel) << "called fetch more" << parent;
    emit fetchMoreData(m_searchQuery, m_lastPageFetched+1);
}
