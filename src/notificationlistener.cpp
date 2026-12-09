#include <QLoggingCategory>
#include "notificationlistener.h"

#ifdef SLAQ_DESKTOP_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

Q_STATIC_LOGGING_CATEGORY(lcNotificationListener, "slaq.NotificationListener")

void NotificationListener::setEnabled(bool enabled)
{
    m_enabled = enabled;
    if (!enabled) {
        qDeleteAll(m_pending);
        m_pending.clear();
    }
}

void NotificationListener::setViewedConversation(const QStringList &conversation)
{
    m_viewed = conversation;
    qDeleteAll(m_pending.values(conversation));
    m_pending.remove(conversation);
}

void NotificationListener::forgetTeam(const QString &team)
{
    for (auto it = m_pending.begin(); it != m_pending.end();) {
        if (it.key().first() == team) {
            delete it.value();
            it = m_pending.erase(it);
        } else {
            ++it;
        }
    }
}

void NotificationListener::enqueue(const QString &team, const QString &channel,
                                   const QString &title, const QString &body)
{
    const QStringList conversation{team, channel};
    if (!m_enabled || conversation == m_viewed)
        return;

    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setTimerType(Qt::PreciseTimer);
    m_pending.insert(conversation, timer);
    connect(timer, &QTimer::timeout, this, [this, timer, conversation, title, body] {
        m_pending.remove(conversation, timer);
        timer->deleteLater();
        publish(title, body);
    });
    timer->start(qBound(0, m_delaySeconds, 60) * 1000);
}

void NotificationListener::publish(const QString &title, const QString &body)
{
#ifdef SLAQ_DESKTOP_DBUS
    const QString service = QStringLiteral("org.freedesktop.Notifications");
    auto request = QDBusMessage::createMethodCall(service, QStringLiteral("/org/freedesktop/Notifications"),
                                                  service, QStringLiteral("Notify"));
    const QVariantMap hints{{QStringLiteral("category"), QStringLiteral("im.received")},
                            {QStringLiteral("desktop-entry"), QStringLiteral("slaq")}};
    request << QStringLiteral("Slaq") << uint(0) << QStringLiteral("slaq") << title
            << body.toHtmlEscaped() << QStringList{} << hints << -1;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(request), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher] {
        const QDBusPendingReply<uint> reply = *watcher;
        if (reply.isError())
            qCWarning(lcNotificationListener) << "Desktop notification failed:" << reply.error().name();
        watcher->deleteLater();
    });
#else
    Q_UNUSED(title)
    Q_UNUSED(body)
#endif
}
