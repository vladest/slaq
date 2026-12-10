#pragma once

#include <QDateTime>
#include <QObject>
#include <QHash>
#include <QString>
#include <QPointer>

class TeamInfo;
template<class T> class QQmlObjectListModel;

class NavigationState final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QDateTime currentTime READ currentTime NOTIFY currentTimeChanged)
    Q_PROPERTY(QString teamId READ teamId NOTIFY teamChanged)
    Q_PROPERTY(QString teamName READ teamName NOTIFY teamNameChanged)
    Q_PROPERTY(QString currentChannelId READ currentChannelId NOTIFY channelChanged)
    Q_PROPERTY(QString previousChannelId READ previousChannelId NOTIFY channelChanged)

public:
    static NavigationState &instance();
    QDateTime currentTime() const { return m_currentTime; }
    QString teamId() const { return m_teamId; }
    QString teamName() const { return m_teamName; }
    QString currentChannelId() const { return channelForTeam(m_teamId); }
    QString previousChannelId() const { return m_channels.value(m_teamId).previous; }

    void setTeamsModel(QQmlObjectListModel<TeamInfo> *teams);
    Q_INVOKABLE void setWorkspaceIndex(int index);
    Q_INVOKABLE void selectChannel(const QString &team, const QString &channel);
    Q_INVOKABLE QString channelForTeam(const QString &team) const;
    Q_INVOKABLE QString lastReplyTime(const QDateTime &replyTime, const QDateTime &now) const;
    void removeTeam(const QString &id);

signals:
    void currentTimeChanged();
    void teamChanged();
    void teamNameChanged();
    void channelChanged();

private:
    NavigationState();
    QDateTime m_currentTime;
    void refreshWorkspace();
    void selectTeam(const QString &id, const QString &name);
    QPointer<QQmlObjectListModel<TeamInfo>> m_teams;
    int m_workspaceIndex = -1;
    struct Channels {
        QString current;
        QString previous;
    };
    QHash<QString, Channels> m_channels;
    QString m_teamId;
    QString m_teamName;
};
