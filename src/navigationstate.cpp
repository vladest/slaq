#include "navigationstate.h"
#include "QQmlObjectListModel.h"
#include "teaminfo.h"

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
