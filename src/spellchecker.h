#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>

class SpellChecker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList languages READ languages NOTIFY languagesChanged)
    Q_PROPERTY(QStringList selectedLanguages READ selectedLanguages WRITE setSelectedLanguages NOTIFY selectionChanged)
    Q_PROPERTY(bool available READ available NOTIFY languagesChanged)
    Q_PROPERTY(bool refreshing READ refreshing NOTIFY refreshingChanged)

public:
    static SpellChecker *instance();
    QStringList languages() const { return m_languages; }
    QStringList selectedLanguages() const { return m_selected; }
    bool available() const { return m_available; }
    bool refreshing() const { return m_refreshing; }
    void setSelectedLanguages(const QStringList &languages);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString languageName(const QString &tag) const;

    // Runs on a worker with immutable copies of the draft and dictionary selection.
    static QVariantMap check(const QStringList &words, const QStringList &languages);

signals:
    void languagesChanged();
    void selectionChanged();
    void refreshingChanged();

private:
    SpellChecker();
    QStringList m_languages;
    QStringList m_selected;
    bool m_available = false;
    bool m_refreshing = false;
};
