#include "spellchecker.h"

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QLocale>
#include <QProcess>
#include <QSettings>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrentRun>
#include <optional>

namespace {
const QString settingsKey = QStringLiteral("spelling/languages");

std::optional<QString> runEnchant(const QString &program, const QStringList &args, const QByteArray &input = {})
{
    QProcess process;
    process.start(program, args);
    if (!process.waitForStarted(2000))
        return {};
    if (!input.isEmpty())
        process.write(input);
    process.closeWriteChannel();
    if (!process.waitForFinished(5000)) {
        process.kill();
        process.waitForFinished();
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return {};
    return QString::fromUtf8(process.readAllStandardOutput());
}
}

SpellChecker *SpellChecker::instance()
{
    static auto *checker = new SpellChecker;
    return checker;
}

SpellChecker::SpellChecker() : QObject(QCoreApplication::instance())
{
    refresh();
}

void SpellChecker::refresh()
{
    if (m_refreshing)
        return;
    m_refreshing = true;
    emit refreshingChanged();
    auto *watcher = new QFutureWatcher<std::optional<QString>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const auto output = watcher->result();
        watcher->deleteLater();
        QStringList tags;
        if (output) {
            for (const QString &line : output->split('\n', Qt::SkipEmptyParts)) {
                const QString tag = line.section(' ', 0, 0).trimmed();
                if (!tag.isEmpty())
                    tags.append(tag);
            }
        }
        tags.removeDuplicates();
        tags.sort();
        m_languages = tags;
        m_available = output.has_value();
        QStringList selected;
        QSettings settings;
        if (settings.contains(settingsKey)) {
            for (const auto &tag : settings.value(settingsKey).toStringList())
                if (tags.contains(tag))
                    selected.append(tag);
        } else {
            const QString locale = QLocale::system().name();
            for (const auto &tag : {locale, locale.section('_', 0, 0), QStringLiteral("en")}) {
                if (tags.contains(tag)) {
                    selected.append(tag);
                    break;
                }
            }
        }
        m_selected = selected;
        m_refreshing = false;
        emit languagesChanged();
        emit selectionChanged();
        emit refreshingChanged();
    });
    watcher->setFuture(QtConcurrent::run([]() -> std::optional<QString> {
        if (QStandardPaths::findExecutable("enchant-2").isEmpty())
            return {};
        return runEnchant("enchant-lsmod-2", {"-list-dicts"});
    }));
}

void SpellChecker::setSelectedLanguages(const QStringList &languages)
{
    QStringList selected;
    for (const auto &tag : m_languages)
        if (languages.contains(tag))
            selected.append(tag);
    if (m_selected == selected)
        return;
    m_selected = selected;
    QSettings().setValue(settingsKey, m_selected);
    emit selectionChanged();
}

QString SpellChecker::languageName(const QString &tag) const
{
    const QLocale locale(tag.section('-', 0, 0));
    const QString name = locale.nativeLanguageName();
    return name.isEmpty() || locale.language() == QLocale::C ? tag : tr("%1 (%2)").arg(name, tag);
}

QVariantMap SpellChecker::check(const QStringList &words, const QStringList &languages)
{
    if (words.isEmpty() || languages.isEmpty())
        return {};
    QStringList pending = words;
    QHash<QString, QString> suggestions;
    for (const QString &language : languages) {
        QByteArray input;
        for (const auto &word : pending)
            input += '^' + word.toUtf8() + '\n';
        const auto output = runEnchant("enchant-2", {"-a", "-d", language}, input);
        if (!output)
            return {};
        QSet<QString> misspelled;
        for (const QString &line : output->split('\n')) {
            if (!line.startsWith("& ") && !line.startsWith("# "))
                continue;
            const QString word = line.section(' ', 1, 1);
            misspelled.insert(word);
            const auto separator = line.indexOf(": ");
            if (separator >= 0 && !suggestions.contains(word))
                suggestions.insert(word, line.mid(separator + 2).section(", ", 0, 0).trimmed());
        }
        pending.removeIf([&](const QString &word) { return !misspelled.contains(word); });
        if (pending.isEmpty())
            return {};
    }
    for (const auto &word : pending)
        if (!suggestions.value(word).isEmpty())
            return {{"before", word}, {"after", suggestions.value(word)}, {"spelling", true}};
    return {};
}
