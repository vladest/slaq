#pragma once

#include <QJsonObject>
#include <QVariantList>

// Presentation data shared by message blocks and legacy attachment actions.
struct AppMessageParts
{
    QVariantList rows;
    bool replacesFallback = false;

    static AppMessageParts parse(const QJsonObject &message);
};
