#include "appmessageparts.h"
#include "slacksecurity.h"

#include <QCoreApplication>
#include <QJsonArray>

namespace {
QString caption(const QJsonValue &value)
{
    return value.isString() ? value.toString() : value.toObject().value("text").toString();
}

class Parser
{
public:
    AppMessageParts result;
    bool needsFallback = false;

    void row(const QString &kind, const QString &text = {}, const QString &url = {})
    {
        result.rows.append(QVariantMap{{"kind", kind}, {"text", text}, {"url", url}});
    }

    void text(const QJsonValue &value, const QString &kind = {})
    {
        const QString content = caption(value);
        if (content.isEmpty())
            return;
        const bool formatted = value.toObject().value("type") == QStringLiteral("mrkdwn");
        row(kind.isEmpty() ? (formatted ? "mrkdwn" : "plain") : kind, content);
        result.replacesFallback = true;
    }

    void image(const QJsonObject &object)
    {
        const QString alt = object.value("alt_text").toString();
        const QUrl url(object.value("image_url").toString());
        if (url.scheme() == "https" && !url.host().isEmpty())
            row("image", alt, url.toString());
        else {
            text(alt);
            needsFallback = true;
        }
    }

    void appendChoice(QVariantList &items, const QString &label, const QUrl &url = {})
    {
        items.append(QVariantMap{{"text", label}, {"url", url.toString()}});
    }

    void actions(const QJsonArray &elements)
    {
        QVariantList items;
        for (const auto &value : elements) {
            const auto element = value.toObject();
            const QString type = element.value("type").toString();
            if (type == "image") {
                image(element);
                continue;
            }
            const bool confirmed = element.contains("confirm");
            if (type == "overflow" && !element.value("options").toArray().isEmpty()) {
                for (const auto &optionValue : element.value("options").toArray()) {
                    const auto option = optionValue.toObject();
                    const QUrl url(option.value("url").toString());
                    appendChoice(items, caption(option.value("text")),
                                 !confirmed && SlackSecurity::isSafeExternalUrl(url) ? url : QUrl());
                }
                continue;
            }
            const QUrl url(element.value("url").toString());
            const bool direct = type == "button" && !confirmed && SlackSecurity::isSafeExternalUrl(url);
            QString label = caption(element.value("text"));
            if (label.isEmpty())
                label = caption(element.value("placeholder"));
            if (label.isEmpty())
                label = direct ? url.toDisplayString() : QCoreApplication::translate("AppMessageParts", "View message");
            appendChoice(items, label, direct ? url : QUrl());
        }
        if (!items.isEmpty())
            result.rows.append(QVariantMap{{"kind", "actions"}, {"items", items}});
    }

    void block(const QJsonObject &object)
    {
        const QString type = object.value("type").toString();
        if (type == "section") {
            const auto sectionText = object.value("text");
            const auto accessory = object.value("accessory").toObject();
            const bool inlineOverflow = accessory.value("type") == QStringLiteral("overflow")
                                        && !caption(sectionText).isEmpty();
            text(sectionText);
            if (inlineOverflow) {
                Parser menu;
                menu.actions({accessory});
                auto section = result.rows.last().toMap();
                section.insert("choices", menu.result.rows.first().toMap().value("items"));
                result.rows.last() = section;
            }
            for (const auto &field : object.value("fields").toArray())
                text(field);
            if (!accessory.isEmpty() && !inlineOverflow)
                actions({accessory});
        } else if (type == "header") {
            text(object.value("text"), "header");
        } else if (type == "divider") {
            row("divider");
        } else if (type == "image") {
            text(object.value("title"));
            image(object);
        } else if (type == "actions") {
            actions(object.value("elements").toArray());
        } else if (type == "context") {
            Parser context;
            for (const auto &value : object.value("elements").toArray()) {
                const auto element = value.toObject();
                if (element.value("type") == QStringLiteral("image"))
                    context.image(element);
                else
                    context.text(element);
            }
            // Keep a context icon beside its caption when the row wraps.
            QVariantList items;
            for (qsizetype i = 0; i < context.result.rows.size(); ++i) {
                auto item = context.result.rows.at(i).toMap();
                if (item.value("kind") == QStringLiteral("image") && i + 1 < context.result.rows.size()) {
                    auto next = context.result.rows.at(i + 1).toMap();
                    if (next.value("kind") != QStringLiteral("image")) {
                        next.insert("url", item.value("url"));
                        next.insert("alt", item.value("text"));
                        item = next;
                        ++i;
                    }
                }
                items.append(item);
            }
            if (!items.isEmpty())
                result.rows.append(QVariantMap{{"kind", "context"}, {"items", items}});
            result.replacesFallback |= context.result.replacesFallback;
            needsFallback |= context.needsFallback;
        } else if (type == "markdown") {
            text(object.value("text"), "mrkdwn");
        } else {
            needsFallback = true;
        }
    }
};
}

AppMessageParts AppMessageParts::parse(const QJsonObject &message, const QUrl &previewUrl)
{
    Parser parser;
    bool hasRichTextFallback = false;
    for (const auto &value : message.value("blocks").toArray()) {
        const auto block = value.toObject();
        // Ordinary Slack messages generally include equivalent text and rich_text.
        if (block.value("type") == QStringLiteral("rich_text") && !message.value("text").toString().isEmpty()) {
            hasRichTextFallback = true;
            continue;
        }
        if (parser.result.rows.isEmpty() && block.value("type") == QStringLiteral("header")
            && SlackSecurity::isSafeExternalUrl(previewUrl)) {
            const QString title = caption(block.value("text"));
            if (!title.isEmpty()) {
                parser.row("linkedHeader", QStringLiteral("<a href=\"%1\">%2</a>")
                           .arg(previewUrl.toString(QUrl::FullyEncoded).toHtmlEscaped(), title.toHtmlEscaped()));
                parser.result.replacesFallback = true;
                continue;
            }
        }
        parser.block(block);
    }
    parser.actions(message.value("actions").toArray());
    if (parser.needsFallback) {
        parser.actions({QJsonObject{{"text", QCoreApplication::translate("AppMessageParts", "View message")}}});
        parser.result.replacesFallback = false;
    }
    if (hasRichTextFallback)
        parser.result.replacesFallback = false;
    return parser.result;
}
