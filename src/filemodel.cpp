/*

Hanghish
Copyright (C) 2015 Daniele Rogora

This file is part of Hangish.

Hangish is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Hangish is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Nome-Programma.  If not, see <http://www.gnu.org/licenses/>

*/

#include "filemodel.h"

#include <QStandardPaths>

FileModel::FileModel(QObject *parent) :
    QAbstractListModel(parent)
{
}

FileModel::~FileModel()
{
    qDeleteAll(fileList);
    fileList.clear();
}

QHash<int, QByteArray> FileModel::roleNames() const
{
    QHash<int, QByteArray> roles = QAbstractListModel::roleNames();
    roles.insert(NameRole, QByteArray("name"));
    roles.insert(PathRole, QByteArray("path"));
    roles.insert(SizeRole, QByteArray("size"));
    return roles;
}

int FileModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    return fileList.size();
}

void FileModel::searchFiles(const QString& path)
{
    QDir dir(path);
    QStringList accepted;
    accepted << "*.jpg"
             << "*.jpeg"
             << "*.png"
             << "*.gif";
    const QFileInfoList list = dir.entryInfoList(accepted, QDir::AllDirs | QDir::NoDot | QDir::NoSymLinks | QDir::Files, QDir::DirsFirst | QDir::Time);
    QList<FileInfo *> newFiles;
    newFiles.reserve(list.size());
    for (const QFileInfo &info : list) {
        if (info.fileName() == "..") {
            continue;
        }
        if (info.isFile()) {
            newFiles.append(new FileInfo(info.fileName(), info.absoluteFilePath(), static_cast<int>(info.size())));
        }
    }
    beginResetModel();
    qDeleteAll(fileList);
    fileList = std::move(newFiles);
    endResetModel();
}

QVariant FileModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= fileList.size()) {
        return QVariant();
    }
    FileInfo *fi = fileList.at(index.row());
    if (role == NameRole) {
        return QVariant::fromValue(fi->name);
    } else if (role == PathRole) {
        return QVariant::fromValue(fi->path);
    } else if (role == SizeRole) {
        return QVariant::fromValue(fi->size);
    }

    return QVariant();
}

QString FileModel::getSearchPath()
{
    QString res = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    return res;
}

void FileModel::setSearchPath(QString path)
{
    Q_UNUSED(path);
    refresh();
}

void FileModel::refresh()
{
    searchFiles(getSearchPath());
}
