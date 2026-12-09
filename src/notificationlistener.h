#pragma once

#include <QObject>
#include <QMultiHash>
#include <QTimer>

class NotificationListener : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled)
    Q_PROPERTY(int delaySeconds MEMBER m_delaySeconds)
    Q_PROPERTY(QStringList viewedConversation READ viewedConversation WRITE setViewedConversation)

public:
    explicit NotificationListener(QObject *parent = nullptr) : QObject(parent) {}
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    QStringList viewedConversation() const { return m_viewed; }
    void setViewedConversation(const QStringList &conversation);
    Q_INVOKABLE void enqueue(const QString &team, const QString &channel,
                             const QString &title, const QString &body);
    Q_INVOKABLE void forgetTeam(const QString &team);

private:
    void publish(const QString &title, const QString &body);
    bool m_enabled = true;
    int m_delaySeconds = 3;
    QStringList m_viewed;
    QMultiHash<QStringList, QTimer *> m_pending;
};
