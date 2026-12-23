#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QSettings>

class TeamInfo;

class SlackConfig : public QObject
{
    Q_OBJECT
public:

    QString userId();
    void setUserInfo(const QString &userId, const QString &teamId, const QString &teamName);
    void loadTeamInfo(TeamInfo& teamInfo);
    void saveTeamInfo(const TeamInfo& teamInfo);
    void removeTeam(const QString &teamId);

    static void clearWebViewCache();
    static SlackConfig *instance();

    Q_INVOKABLE QString teamId() const;
    Q_INVOKABLE QString teamName() const;
    Q_INVOKABLE bool hasUserInfo() const;

    QStringList teams();
    void setTeams(const QStringList& teams);
    QStringList searchHistory();
    void setSearchHistory(const QStringList &history);
    QString accessToken(const QString& teamId);
    QString sessionCookie(const QString& teamId);
    QString sessionCookieForToken(const QString& token);

private:
    explicit SlackConfig(QObject *parent = nullptr);

private:
    mutable QMutex m_mutex;
    QSettings m_settings;
    QString m_currentUserId;
    QString m_currentTeamId;
    QString m_currentTeamName;
    QHash<QString, QString> m_teamsTokens;
    QHash<QString, QString> m_teamsCookies;
};
