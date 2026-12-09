#include <QLoggingCategory>
#include "FilesSharesModel.h"
#include "UsersModel.h"
#include "MessagesModel.h"

Q_STATIC_LOGGING_CATEGORY(lcFilesSharesModel, "slaq.FilesSharesModel")

FilesSharesModel::FilesSharesModel(QObject *parent,
                                         const QString &teamId) :
    QAbstractListModel(parent), m_teamId(teamId)
{
}

FilesSharesModel::~FilesSharesModel()
{
    qDeleteAll(m_fileShares);
    m_fileShares.clear();
    m_filesIds.clear();
}

void FilesSharesModel::addFileShares(const QList<FileShare *> &fshares, int total, int page, int pages)
{
    qCDebug(lcFilesSharesModel) << "Adding" << fshares.count() << "file shares";
    if (m_total != total) {
        m_total = total;
    }
    if (m_totalPages != pages) {
        m_totalPages = pages;
    }

    QList<FileShare *> _fileShares;
    QList<int> updatedRows;

    for (FileShare* fs : fshares) {
        int _row = m_filesIds.value(fs->m_id, -1);
        if (_row != -1 && _row < m_fileShares.size()) {
            FileShare *oldFs = m_fileShares.at(_row);
            m_fileShares.replace(_row, fs);
            if (oldFs != fs) {
                delete oldFs;
            }
            updatedRows.append(_row);
        } else {
            _fileShares.append(fs);
        }
    }

    for (int row : updatedRows) {
        QModelIndex index = QAbstractListModel::index(row, 0, QModelIndex());
        emit dataChanged(index, index);
    }

    if (!_fileShares.isEmpty()) {
        beginInsertRows(QModelIndex(), m_fileShares.size(), m_fileShares.size() + _fileShares.size() - 1);
        for (FileShare* fs : _fileShares) {
            m_fileShares.append(fs);
            m_filesIds.insert(fs->m_id, m_fileShares.size() - 1);
        }
        m_fetched = m_fileShares.size();
        endInsertRows();
    }

    m_lastPageFetched = page;
    m_pagesRetrieved.insert(page);
}

void FilesSharesModel::retreiveFilesFor(const QString &channel, const QString &user)
{
    m_channelId = channel;
    m_userId = user;
    if (m_fetched > 0) {
        beginResetModel();
        qDeleteAll(m_fileShares);
        m_fileShares.clear();
        m_filesIds.clear();
        m_total = 0;
        m_pagesRetrieved.clear();
        m_fetched = 0;
        endResetModel();
    }
    emit fetchMoreData(1, m_channelId, m_userId);
}

void FilesSharesModel::deleteFile(const QString &fileId)
{
    int _index = m_filesIds.value(fileId, -1);
    if (_index >= 0 && _index < m_fileShares.size()) {
        FileShare* _fshare = m_fileShares.at(_index);
        beginRemoveRows(QModelIndex(), _index, _index);
        m_fileShares.removeAt(_index);
        m_filesIds.clear();
        for (int i = 0; i < m_fileShares.size(); ++i) {
            m_filesIds.insert(m_fileShares.at(i)->m_id, i);
        }
        m_fetched = m_fileShares.size();
        endRemoveRows();
        delete _fshare;
    }
}

int FilesSharesModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    //qDebug() << "rowCount" << m_fetched << m_total;
    return m_fetched;
}

bool FilesSharesModel::canFetchMore(const QModelIndex &parent) const
{
    Q_UNUSED(parent)
    qCDebug(lcFilesSharesModel) << "called can fetch more" << m_fetched << m_total;
    return m_fetched < m_total;
}

void FilesSharesModel::fetchMore(const QModelIndex &parent)
{
    Q_UNUSED(parent);

    emit fetchMoreData(m_lastPageFetched+1, m_channelId, m_userId);
}


QVariant FilesSharesModel::data(const QModelIndex &index, int role) const
{
    const int row = index.row();
    if (row >= m_fileShares.count() || row < 0) {
        return QVariant();
    }

    switch (role) {
    case FileShareObject:
        return QVariant::fromValue(m_fileShares.at(row));
    default:
        qCWarning(lcFilesSharesModel) << "Invalid role" << role;
        return QVariant();
    }
}


QHash<int, QByteArray> FilesSharesModel::roleNames() const
{
    QHash<int, QByteArray> names;
    names[FileShareObject] = "FileShareObject";
    return names;
}
