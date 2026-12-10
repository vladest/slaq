#include "navigationstate.h"
#include "QQmlObjectListModel.h"
#include "teaminfo.h"

#include <QTimer>
#include <chrono>

NavigationState::NavigationState() : m_currentTime(QDateTime::currentDateTime())
{
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        m_currentTime = QDateTime::currentDateTime();
        emit currentTimeChanged();
    });
    timer->start(std::chrono::minutes(1));
}

NavigationState &NavigationState::instance()
{
    static NavigationState state;
    return state;
}

void NavigationState::setTeamsModel(QQmlObjectListModel<TeamInfo> *teams)
{
    if (m_teams)
        disconnect(m_teams, nullptr, this, nullptr);
    m_teams = teams;
    if (teams) {
        connect(teams, &QAbstractItemModel::rowsInserted, this, &NavigationState::refreshWorkspace);
        connect(teams, &QAbstractItemModel::rowsRemoved, this, &NavigationState::refreshWorkspace);
        connect(teams, &QAbstractItemModel::rowsMoved, this, &NavigationState::refreshWorkspace);
        connect(teams, &QAbstractItemModel::modelReset, this, &NavigationState::refreshWorkspace);
        connect(teams, &QAbstractItemModel::dataChanged, this, &NavigationState::refreshWorkspace);
    }
    refreshWorkspace();
}

void NavigationState::setWorkspaceIndex(int index)
{
    m_workspaceIndex = index;
    refreshWorkspace();
}

void NavigationState::refreshWorkspace()
{
    const auto *team = m_teams ? m_teams->at(m_workspaceIndex) : nullptr;
    selectTeam(team ? team->teamId() : QString(), team ? team->name() : QString());
}

QString NavigationState::channelForTeam(const QString &team) const
{
    return m_channels.value(team).current;
}

QString NavigationState::lastReplyTime(const QDateTime &replyTime, const QDateTime &now) const
{
    if (replyTime.isValid() == false) {
        return "";
    }
    const auto days = replyTime.daysTo(now);
    const auto minutes = replyTime.secsTo(now) / 60;
    const auto hours = minutes / 60;
    QString age;
    if (days > 1) {
        age = tr("%1 days ago").arg(days);
    } else if (days == 1) {
        age = tr("yesterday");
    } else if (hours > 0) {
        age = hours == 1 ? tr("1 hour ago") : tr("%1 hours ago").arg(hours);
    } else if (minutes > 0) {
        age = minutes == 1 ? tr("1 minute ago") : tr("%1 minutes ago").arg(minutes);
    } else {
        age = tr("just now");
    }
    return QString("%1 (%2)").arg(replyTime.toString("yyyy-MM-dd HH:mm")).arg(age);
}

void NavigationState::selectTeam(const QString &id, const QString &name)
{
    const bool switched = id != m_teamId;
    const bool renamed = name != m_teamName;
    m_teamId = id;
    m_teamName = name;
    if (switched)
        emit teamChanged();
    if (renamed)
        emit teamNameChanged();
    if (switched)
        emit channelChanged();
}

void NavigationState::selectChannel(const QString &team, const QString &channel)
{
    if (team.isEmpty() || channel.isEmpty())
        return;
    auto &selection = m_channels[team];
    if (selection.current == channel)
        return;
    selection.previous = selection.current;
    selection.current = channel;
    if (m_teamId == team)
        emit channelChanged();
}

void NavigationState::removeTeam(const QString &id)
{
    m_channels.remove(id);
    if (id == m_teamId)
        selectTeam({}, {});
}
