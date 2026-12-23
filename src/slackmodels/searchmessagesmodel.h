#pragma once

#include <QObject>
#include "MessagesModel.h"

class ChatsModel;

class SearchMessagesModel : public MessageListModel
{
    Q_OBJECT
public:
    SearchMessagesModel(QObject *parent, UsersModel *usersModel, const QString& channelId);

    QList<int> searchPagesRetrieved() const;
    QString searchQuery() const;
    void setSearchQuery(const QString &searchQuery);
    void setPaginationEnabled(bool enabled);
    void preallocateTotal(int total);
    void addSearchMessages(const QJsonArray &messages,
                           int page,
                           ChatsModel *chatsModel = nullptr,
                           UsersModel *usersModel = nullptr,
                           const QString &teamId = QString(),
                           const QString &teamNamePrefix = QString(),
                           bool mergeSorted = false);

protected:
    bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

signals:
    void fetchMoreData(const QString& query, int page);

private:
    QString m_searchQuery;
    QList<int> m_searchPagesRetrieved;
    int m_fetched { 0 };
    int m_lastPageFetched { -1 };
    int m_total { 0 };
    bool m_paginationEnabled { true };
};
