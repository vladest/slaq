#include <QLoggingCategory>
#include <QDebug>
#include <QDir>
#include <QMutexLocker>
#include <QStandardPaths>

#include "slackconfig.h"
#include "slacksecurity.h"
#include "teaminfo.h"
#include "imagescache.h"

Q_STATIC_LOGGING_CATEGORY(lcSlackConfig, "slaq.SlackConfig")

SlackConfig::SlackConfig(QObject *parent) :
    QObject(parent), m_settings(this), m_currentUserId()
{
    SlackSecurity::restrictFilePermissions(m_settings.fileName());
}

QString SlackConfig::userId()
{
    QMutexLocker locker(&m_mutex);
    return m_currentUserId;
}

QString SlackConfig::teamId() const
{
    QMutexLocker locker(&m_mutex);
    return m_currentTeamId;
}

QString SlackConfig::teamName() const
{
    QMutexLocker locker(&m_mutex);
    return m_currentTeamName;
}

bool SlackConfig::hasUserInfo() const
{
    QMutexLocker locker(&m_mutex);
    return !m_currentUserId.isEmpty()
           && !m_currentTeamId.isEmpty()
           && !m_currentTeamName.isEmpty();
}

void SlackConfig::setUserInfo(const QString &userId, const QString &teamId, const QString &teamName)
{
    QMutexLocker locker(&m_mutex);
    m_currentUserId = userId;
    m_currentTeamId = teamId;
    m_currentTeamName = teamName;
}

void SlackConfig::loadTeamInfo(TeamInfo &teamInfo)
{
    QStringList lastUsedEmojis;
    QString teamKey;
    {
        QMutexLocker locker(&m_mutex);
        m_settings.beginGroup(teamInfo.teamId());
        if (teamInfo.teamId().isEmpty()) {
            teamInfo.setTeamId(m_settings.value(QStringLiteral("id")).toString());
        }
        if (teamInfo.name().isEmpty()) {
            teamInfo.setName(m_settings.value(QStringLiteral("name")).toString());
        }
        if (teamInfo.icons().isEmpty()) {
            teamInfo.setIcons(m_settings.value(QStringLiteral("icons")).toStringList());
        }
        if (teamInfo.teamToken().isEmpty()) {
            teamInfo.setTeamToken(m_settings.value(QStringLiteral("token")).toString());
        }
        if (teamInfo.teamCookie().isEmpty()) {
            teamInfo.setTeamCookie(m_settings.value(QStringLiteral("cookie")).toString());
        }
        if (teamInfo.lastChannel().isEmpty()) {
            teamInfo.setLastChannel(m_settings.value(QStringLiteral("lastChannel")).toString());
        }
        lastUsedEmojis = m_settings.value(QStringLiteral("lastUsedEmojis")).toStringList();
        m_settings.endGroup();

        teamKey = teamInfo.teamId();
        m_teamsTokens[teamKey] = teamInfo.teamToken();
        m_teamsCookies[teamKey] = teamInfo.teamCookie();
    }
    ImagesCache::instance()->setLastUsedEmojisList(teamKey, lastUsedEmojis);
}

void SlackConfig::saveTeamInfo(const TeamInfo &teamInfo)
{
    if (teamInfo.teamId().isEmpty()) {
        qCWarning(lcSlackConfig) << "team id EMPTY!!!!!";
        return;
    }
    const QStringList lastUsed = ImagesCache::instance()->getLastUsedEmojisList(teamInfo.teamId());
    QMutexLocker locker(&m_mutex);
    m_settings.beginGroup(teamInfo.teamId());
    m_settings.setValue(QStringLiteral("id"), teamInfo.teamId());
    m_settings.setValue(QStringLiteral("name"), teamInfo.name());
    m_settings.setValue(QStringLiteral("icons"), teamInfo.icons());
    m_settings.setValue(QStringLiteral("token"), teamInfo.teamToken());
    if (!teamInfo.teamCookie().isEmpty()) {
        m_settings.setValue(QStringLiteral("cookie"), teamInfo.teamCookie());
    }
    m_settings.setValue(QStringLiteral("lastChannel"), teamInfo.lastChannel());
    m_settings.setValue(QStringLiteral("lastUsedEmojis"), lastUsed);
    m_settings.endGroup();
    m_settings.sync();
    SlackSecurity::restrictFilePermissions(m_settings.fileName());

    m_teamsTokens[teamInfo.teamId()] = teamInfo.teamToken();
    m_teamsCookies[teamInfo.teamId()] = teamInfo.teamCookie();
}

void SlackConfig::removeTeam(const QString &teamId)
{
    if (teamId.isEmpty()) {
        return;
    }
    QMutexLocker locker(&m_mutex);
    m_settings.remove(teamId);
    m_settings.sync();
    m_teamsTokens.remove(teamId);
    m_teamsCookies.remove(teamId);
}

QStringList SlackConfig::teams()
{
    QMutexLocker locker(&m_mutex);
    return m_settings.value(QStringLiteral("teamsList")).toStringList();
}

void SlackConfig::setTeams(const QStringList &teams)
{
    QMutexLocker locker(&m_mutex);
    m_settings.setValue(QStringLiteral("teamsList"), teams);
    m_settings.sync();
    SlackSecurity::restrictFilePermissions(m_settings.fileName());
}

QStringList SlackConfig::searchHistory()
{
    QMutexLocker locker(&m_mutex);
    return m_settings.value(QStringLiteral("searchHistory")).toStringList();
}

void SlackConfig::setSearchHistory(const QStringList &history)
{
    QMutexLocker locker(&m_mutex);
    m_settings.setValue(QStringLiteral("searchHistory"), history);
    m_settings.sync();
    SlackSecurity::restrictFilePermissions(m_settings.fileName());
}

QString SlackConfig::accessToken(const QString &teamId)
{
    QMutexLocker locker(&m_mutex);
    return m_teamsTokens.value(teamId);
}

QString SlackConfig::sessionCookie(const QString &teamId)
{
    QMutexLocker locker(&m_mutex);
    return m_teamsCookies.value(teamId);
}

QString SlackConfig::sessionCookieForToken(const QString &token)
{
    if (token.isEmpty())
        return QString();
    QMutexLocker locker(&m_mutex);
    const QString teamId = m_teamsTokens.key(token);
    return teamId.isEmpty() ? QString() : m_teamsCookies.value(teamId);
}

void SlackConfig::clearWebViewCache()
{
    QStringList dataPaths = QStandardPaths::standardLocations(QStandardPaths::AppLocalDataLocation);

    if (!dataPaths.isEmpty()) {
        QDir webData(QDir(dataPaths.at(0)).filePath(QStringLiteral(".QtWebKit")));
        if (webData.exists()) {
            webData.removeRecursively();
        }
    }
}

SlackConfig *SlackConfig::instance()
{
    static SlackConfig slackConfig;
    return &slackConfig;
}
