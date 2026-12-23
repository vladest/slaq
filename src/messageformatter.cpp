#include <QLoggingCategory>
#include "messageformatter.h"

#include <QRegularExpression>
#include <QFile>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QGuiApplication>
#include <QPalette>
#include <QUrlQuery>
#include "imagescache.h"
#include "slacksecurity.h"

#include "UsersModel.h"
#include "ChatsModel.h"

Q_STATIC_LOGGING_CATEGORY(lcMessageFormatter, "slaq.MessageFormatter")

QRegularExpression MessageFormatter::
m_emojiPattern(QRegularExpression(QStringLiteral(":([\\w\\+\\-]+):?:([skin-tone\\w\\+\\-]+)?:?[\\?\\.!]?")));
QRegularExpression MessageFormatter::
m_labelPattern(QStringLiteral(
    R"(<(.*?)>|(?<![\w/])@subteam\^(S[A-Z0-9]+)\b|(?<![\w/#])#([CG][A-Z0-9]{8,})(?![\w-])|`<(?<codeUrl>https?://[^<>|\s`]+)\|(?<codeLabel>[^<>|`\n]+)>`|&lt;(?<wrapped><)?(?<escapedUrl>(?:https?://|mailto:)(?:(?!&(?:lt|gt);)[^<>|\s])+)(?(wrapped)>)\s*\|\s*(?<escapedLabel>(?:(?!&(?:lt|gt);)[^<>\n])+?)&gt;|(?:```[\s\S]*?```|`[^`\n]*`|(?:https?://|www\.)[^\s<>]+)(*SKIP)(*F))"));
QRegularExpression MessageFormatter::
m_plainPattern(QRegularExpression(QStringLiteral("<([^>][a-z0-9]+:.*)>")));
QRegularExpression MessageFormatter::
m_mailtoPattern(QRegularExpression(QStringLiteral("<(mailto:[^\\|>]+)\\|([^>]+)>")));

MessageFormatter::MessageFormatter() :

    m_italicPattern(QRegularExpression(QStringLiteral("(^|\\s)_([^_]+)_(\\s|\\.|\\?|!|,|$)"))),
    m_boldPattern(QRegularExpression(QStringLiteral("(^|\\s)\\*([^\\*]+)\\*(\\s|\\.|\\?|!|,|$)"))),
    m_strikePattern(QRegularExpression(QStringLiteral("(^|\\s)~([^~]+)~(\\s|\\.|\\?|!|,|$)"))),
    m_codePattern(QRegularExpression(QStringLiteral("(^|\\s)`([^`]+)`(\\s|\\.|\\?|!|,|$)"))),
    m_codeBlockPattern(QRegularExpression(QStringLiteral("```(.*)```"))),
    m_variableLabelPattern(QRegularExpression(QStringLiteral("<!(here|channel|group|everyone)\\|([^>]+)>"))),
    m_variablePattern(QRegularExpression(QStringLiteral("<!(here|channel|group|everyone)>"))),
    m_channelPattern(QRegularExpression(QStringLiteral("<#([A-Z0-9]+)\\|([^>]+)>")))
{
    m_italicPattern.optimize();
    m_boldPattern.optimize();
    m_strikePattern.optimize();
    m_codePattern.optimize();
    m_codeBlockPattern.optimize();
    m_variableLabelPattern.optimize();
    m_variablePattern.optimize();
    m_channelPattern.optimize();
    m_codeBlockPattern.setPatternOptions(QRegularExpression::DotMatchesEverythingOption);
}

void MessageFormatter::replaceUserInfo(SlackUser* user, QString &message)
{
    if (user == nullptr) {
        qCWarning(lcMessageFormatter) << "no user for message";
        return;
    }
    const QRegularExpression userIdPattern(QStringLiteral("<@") + QRegularExpression::escape(user->userId()) + QStringLiteral("(\\|[^>]+)?>"));
    const QString displayName = QStringLiteral("<a href=\"slaq://user/%1\">@%2</a>")
                                    .arg(user->userId().toHtmlEscaped(), (user->fullName().isEmpty() ? user->username() : user->fullName()).toHtmlEscaped());
    message.replace(userIdPattern, displayName);
}

void MessageFormatter::replaceChannelInfo(ChatsModel *chatModel, QString &message)
{
    if (chatModel == nullptr) {
        qCWarning(lcMessageFormatter) << "no chat found for message" << message;
        return;
    }
    Chat* chat = nullptr;
    QRegularExpressionMatchIterator i = m_channelPattern.globalMatch(message);
    while (i.hasNext()) {
        QRegularExpressionMatch match = i.next();
        const QString& id = match.captured(1);
        if (!id.isEmpty()) {
            chat = chatModel->chat(id);
            if (chat != nullptr) {
                doReplaceChannelInfo(chat, message);
            } else {
                qCWarning(lcMessageFormatter) << "channel not found" << id;
            }
        }
    }
}

void MessageFormatter::doReplaceChannelInfo(Chat *chat, QString &message)
{
    const QRegularExpression channelIdPattern(QStringLiteral("<#") + QRegularExpression::escape(chat->id) + QStringLiteral("(\\|[^>]+)?>"));
    const QString displayName = QStringLiteral("<a href=\"slaq://channel/%1\">#%2</a>")
                                    .arg(chat->id.toHtmlEscaped(), chat->name.toHtmlEscaped());
    message.replace(channelIdPattern, displayName);
}

void MessageFormatter::replaceLinks(ChatsModel *chatModel, QString &message, QList<SlackUser *> *mentions,
                                    bool *missingChannel)
{
    if (!message.contains(QLatin1Char('<')) && !message.contains(QStringLiteral("&lt;"))
        && !message.contains(QLatin1Char('#')) && !message.contains(QStringLiteral("@subteam^"))) {
        return;
    }

    QString output;
    output.reserve(message.size() + 32);
    qsizetype lastPos = 0;

    auto appendEscapedSegment = [&output](QStringView seg) {
        for (const QChar ch : seg) {
            if (ch == QLatin1Char('<')) {
                output.append(QStringLiteral("&lt;"));
            } else if (ch == QLatin1Char('>')) {
                output.append(QStringLiteral("&gt;"));
            } else {
                output.append(ch);
            }
        }
    };

    QRegularExpressionMatchIterator i = m_labelPattern.globalMatch(message);
    while (i.hasNext()) {
        const QRegularExpressionMatch match = i.next();
        appendEscapedSegment(QStringView(message).mid(lastPos, match.capturedStart() - lastPos));
        lastPos = match.capturedEnd();

        // Some app attachments wrap an entire labeled Slack link in inline code.
        // Keep the code markers inside the anchor so the label retains its target.
        if (match.hasCaptured("codeUrl")) {
            QString url = match.captured("codeUrl").replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            if (SlackSecurity::isSafeExternalUrl(QUrl(url))) {
                output.append(QStringLiteral("<a href=\"%1\">`%2`</a>")
                              .arg(url.toHtmlEscaped(), match.captured("codeLabel").toHtmlEscaped()));
            } else {
                appendEscapedSegment(match.capturedView(0));
            }
            continue;
        }

        // Older messages can contain escaped Slack delimiters around a URL that
        // was itself auto-linked. Interpret only a complete external labeled link.
        if (match.hasCaptured("escapedUrl")) {
            const QString url = match.captured("escapedUrl").replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            const QString label = match.captured("escapedLabel").trimmed().replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            if (SlackSecurity::isSafeExternalUrl(QUrl(url)) && !label.isEmpty()) {
                output.append(QStringLiteral("<a href=\"%1\">%2</a>").arg(url.toHtmlEscaped(), label.toHtmlEscaped()));
            } else {
                appendEscapedSegment(match.capturedView(0));
            }
            continue;
        }

        const QStringView capture = match.capturedView(1);
        const bool bareChannel = match.hasCaptured(3);
        const QList<QStringView> hrefs = capture.split(u'|');
        QString link;
        QString displayName;
        if (hrefs.count() > 1) {
            link = hrefs.at(0).toString();
            displayName = hrefs.at(1).toString();
        } else {
            link = capture.toString();
            displayName = capture.toString();
        }

        constexpr QStringView groupPrefix = u"!subteam^";
        if (match.hasCaptured(2) || hrefs.first().startsWith(groupPrefix)) {
            const QString id = match.hasCaptured(2) ? match.captured(2)
                                                    : hrefs.first().sliced(groupPrefix.size()).toString();
            QString name = chatModel ? chatModel->userGroupName(id) : QString();
            if (name.isEmpty())
                name = hrefs.size() > 1 ? hrefs.at(1).toString() : id;
            if (!name.startsWith(u'@'))
                name.prepend(u'@');
            output.append(QStringLiteral("<a href=\"slaq://usergroup/%1\">%2</a>")
                              .arg(id.toHtmlEscaped(), name.toHtmlEscaped()));
            continue;
        }

        QString userId;
        if (capture.startsWith(u"@U") || capture.startsWith(u"@W")) {
            userId = hrefs.first().mid(1).toString();
        } else if (link.startsWith(QStringLiteral("slack://"), Qt::CaseInsensitive)) {
            const QUrl target(QString(link).replace(QStringLiteral("&amp;"), QStringLiteral("&")), QUrl::StrictMode);
            if (target.isValid() && target.authority() == QStringLiteral("user")
                && (target.path().isEmpty() || target.path() == QStringLiteral("/"))) {
                static const QRegularExpression userIdPattern(QStringLiteral("^[UW][A-Z0-9]+$"));
                const QString id = QUrlQuery(target).queryItemValue(QStringLiteral("id"));
                if (userIdPattern.match(id).hasMatch())
                    userId = id;
            }
        }

        bool validLink = false;
        if (bareChannel || capture.startsWith(u"#C") || capture.startsWith(u"#G")) {
            const QString id = bareChannel ? match.captured(3) : hrefs.first().mid(1).toString();
            const Chat *channel = chatModel ? chatModel->chat(id) : nullptr;
            if (!channel && missingChannel)
                *missingChannel = true;
            if (bareChannel && !channel) {
                output.append(match.capturedView(0));
                continue;
            }
            QString name = channel ? channel->name : QString();
            if (name.isEmpty())
                name = hrefs.size() > 1 ? hrefs.at(1).toString() : id;
            displayName = name.startsWith(u'#') ? name : QLatin1Char('#') + name;
            link = QStringLiteral("slaq://channel/%1").arg(id);
            validLink = true;
        } else if (!userId.isEmpty()) {
            SlackUser *user = chatModel ? chatModel->mentionUser(userId) : nullptr;
            QString name;
            if (user) {
                if (mentions && !mentions->contains(user))
                    mentions->append(user);
                name = user->fullName().isEmpty() ? user->username() : user->fullName();
            }
            if (name.isEmpty())
                name = hrefs.size() > 1 ? hrefs.at(1).toString() : userId;
            displayName = name.startsWith(u'@') ? name : QLatin1Char('@') + name;
            link = QStringLiteral("slaq://user/%1").arg(userId);
            validLink = true;
        } else if (capture.startsWith(u'!')) {
            const QString trgt = hrefs.at(0).mid(1).toString();
            link = QStringLiteral("slaq://target/%1").arg(trgt);
            if (hrefs.size() < 2) {
                displayName = QLatin1Char('@') + trgt;
            }
            validLink = true;
        } else {
            link = link.trimmed().replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            displayName = displayName.trimmed().replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            const QUrl parsed(link);
            if (SlackSecurity::isSafeExternalUrl(parsed)) {
                validLink = true;
            }
        }

        if (validLink) {
            output.append(QStringLiteral("<a href=\"%1\">%2</a>")
                              .arg(link.toHtmlEscaped(), displayName.toHtmlEscaped()));
        } else {
            appendEscapedSegment(match.capturedView(0));
        }
    }

    appendEscapedSegment(QStringView(message).mid(lastPos));
    message = std::move(output);
}

void MessageFormatter::replaceMarkdown(QString &message)
{
    message.replace(QStringLiteral("\n"), QStringLiteral("<br/>"));
    message.replace(m_italicPattern, QStringLiteral("\\1<i>\\2</i>\\3"));
    message.replace(m_boldPattern, QStringLiteral("\\1<b>\\2</b>\\3"));
    message.replace(m_strikePattern, QStringLiteral("\\1<s>\\2</s>\\3"));
}

void MessageFormatter::replaceEmoji(QString &message)
{
    if (!message.contains(QLatin1Char(':'))) {
        return;
    }
    ImagesCache* imageCache = ImagesCache::instance();

    QRegularExpressionMatchIterator i = m_emojiPattern.globalMatch(message);
    if (!i.isValid()) {
        qCWarning(lcMessageFormatter) << "error parsing emoji pattern:" << m_emojiPattern.errorString();
        return;
    }
    QString output;
    output.reserve(message.size());
    qsizetype lastPos = 0;
    bool changed = false;

    while (i.hasNext()) {
        const QRegularExpressionMatch match = i.next();
        const QString captured = match.captured(1);
        EmojiInfo* einfo = imageCache->getEmojiInfo(captured);
        if (einfo != nullptr) {
            output.append(QStringView(message).mid(lastPos, match.capturedStart() - lastPos));
            lastPos = match.capturedEnd();
            changed = true;
            if (!(einfo->imagesExist() & EmojiInfo::ImageSlackTeam)) {
                output.append(einfo->unified());
            } else {
                const QString escapedName = captured.toHtmlEscaped();
                output.append(QStringLiteral("<img src=\"image://emoji/%1\" alt=\"%1\" vertical-align=\"middle\" width=\"24\" height=\"24\" />")
                                  .arg(escapedName));
            }
        }
    }
    if (changed) {
        output.append(QStringView(message).mid(lastPos));
        message = std::move(output);
    }
}

void MessageFormatter::replaceTextEmoji(QString &message)
{
    ImagesCache* ic = ImagesCache::instance();
    const QStringList& textsList = ic->getEmojisTextsList();
    for (const QString& txt : textsList) {
        int _emInd = message.indexOf(txt);
        while (_emInd >= 0) {
            // check for url scheme at that index
            if (txt == ":/" && message.size() > (_emInd + 2) && message.at(_emInd + 2) == QLatin1Char('/')) {
                _emInd = message.indexOf(txt, _emInd + 1);
                continue;
            }
            EmojiInfo* ei = ic->getEmojiByText(txt);
            if (ei) {
                message = message.replace(_emInd, txt.size(), ei->unified());
            }
            _emInd = message.indexOf(txt, _emInd + 1);
        }
    }
}

void MessageFormatter::replaceAll(ChatsModel *chat, QString &message)
{
    //replaceLinks(message); //must be 1st
    replaceChannelInfo(chat, message);
    replaceTargetInfo(message);
    replaceMarkdown(message);
    replaceEmoji(message);
}

void MessageFormatter::replaceTargetInfo(QString &message)
{
    message.replace(m_variableLabelPattern, QStringLiteral("<a href=\"slaq://target/\\1\">\\2</a>"));
    message.replace(m_variablePattern, QStringLiteral("<a href=\"slaq://target/\\1\">@\\1</a>"));
}

void MessageFormatter::replaceSpecialCharacters(QString &message)
{
    message.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    message.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    message.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
}
