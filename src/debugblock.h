#pragma once

#include <QLoggingCategory>
#include <QElapsedTimer>
#include <QThread>

struct DebugHelperClass {
    DebugHelperClass(const QLoggingCategory &category, QString funcInfo)
        : m_category(category), m_funcInfo(funcInfo) {
        m_timer.start();
    }

    ~DebugHelperClass() {
        if (m_timer.elapsed() > 50) {
            qCDebug(m_category).noquote() << "\t" << m_funcInfo << m_timer.elapsed() << "ms";
        }
    }

    void tick(int line) {
        qCDebug(m_category).noquote() << '=' << m_funcInfo << ":" << line << "\t" << m_timer.elapsed() << "ms";
    }

    const QLoggingCategory &m_category;
    QString m_funcInfo;
    QElapsedTimer m_timer;
};

#ifdef SLAQ_DEBUG
#define DEBUG_BLOCK(category) DebugHelperClass debugHelper__Block(category(), __PRETTY_FUNCTION__);
#define DEBUG_TICK debugHelper__Block.tick(__LINE__);
#else
#define DEBUG_BLOCK(category)
#define DEBUG_TICK
#endif
