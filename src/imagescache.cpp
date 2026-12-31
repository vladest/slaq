#include <QRegularExpression>
#include <QLoggingCategory>
#include "imagescache.h"
#include "slacksecurity.h"

#include <algorithm>
#include <QBuffer>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QQmlEngine>

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>
#include <QThread>
#include <QSettings>

#include <QtNetwork/QNetworkReply>
#include <QMutableListIterator>

#include <QImageReader>

Q_STATIC_LOGGING_CATEGORY(lcImagesCache, "slaq.ImagesCache")

static const QString slackImagesSubdir = QStringLiteral("slack_images_cache");
static const QString slackImagesPrefix = QStringLiteral("slack/");
static const QString slackTeamImagesPrefix = QStringLiteral("slack_team/");

ImagesCache::ImagesCache(QObject *parent) : QObject(parent)
{
    m_cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/images");
    QDir iconsCacheDir(m_cache + QDir::separator() + slackImagesSubdir);
    if (!iconsCacheDir.exists()) {
        iconsCacheDir.mkpath(iconsCacheDir.path());
    }
    QDir teamsEmojisCacheDir(m_cache + QDir::separator() + QStringLiteral("teams_emojis"));
    if (!teamsEmojisCacheDir.exists()) {
        teamsEmojisCacheDir.mkpath(teamsEmojisCacheDir.path());
    }

    // emoji categories names taken from
    // https://raw.githubusercontent.com/iamcal/emoji-data/master/categories.json
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategorySmileys,
                                                           QStringLiteral("😀"), tr("Smileys"),
                                                           QStringLiteral("Smileys & Emotion"), true ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategoryPeople,
                                                           QStringLiteral("👋"), tr("People"),
                                                           QStringLiteral("People & Body"), true ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategoryNature,
                                                           QStringLiteral("🐶"), tr("Nature"),
                                                           QStringLiteral("Animals & Nature"), true ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategoryFoodAndDrink,
                                                           QStringLiteral("🥂"), tr("Food & Drink"),
                                                           QStringLiteral("Food & Drink"), true ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategoryActivity,
                                                           QStringLiteral("🏈"), tr("Activity"),
                                                           QStringLiteral("Activities"), true ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategoryTravelAndPlaces,
                                                           QStringLiteral("✈️"), tr("Travel & Places"),
                                                           QStringLiteral("Travel & Places"), true ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategoryObjects,
                                                           QStringLiteral("🔦"), tr("Objects"),
                                                           QStringLiteral("Objects"), true ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategorySymbols,
                                                           QStringLiteral("©️"), tr("Symbols"),
                                                           QStringLiteral("Symbols"), true ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategoryFlags,
                                                           QStringLiteral("🏴"), tr("Flags"),
                                                           QStringLiteral("Flags"), true ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategorySkinTone,
                                                           QStringLiteral(""), tr(""),
                                                           QStringLiteral("Component"), false ));
    m_EmojiCategoriesModel.append(new EmojiCategoryHolder( EmojiInfo::EmojiCategoryCustom,
                                                           QStringLiteral("⭐"), tr("Custom"),
                                                           QStringLiteral(""), true ));
    QSettings settings;
    m_cacheSlackImages = settings.value(QStringLiteral("cacheSlackImages"), true).toBool();
    m_qnam.setTransferTimeout(15000);
    QThread *thread = QThread::create([this]{
        parseSlackJson();
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();

    connect(this, &ImagesCache::requestImageViaHttp, this, &ImagesCache::onImageRequestedViaHttp,
            Qt::QueuedConnection);
}

ImagesCache::~ImagesCache()
{
    QSet<EmojiInfo *> uniqueEmojis;
    {
        QMutexLocker locker(&m_mutex);
        for (EmojiInfo *ei : m_emojiList) {
            if (ei) {
                uniqueEmojis.insert(ei);
            }
        }
        m_emojiList.clear();
        m_emojiTextList.clear();
        m_emojiCategories.clear();
        m_unifiedToShortName.clear();
    }
    qDeleteAll(uniqueEmojis);
}

QString ImagesCache::cachePathForUrl(const QString &subdir, const QUrl &url) const
{
    const QByteArray digest = QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex();
    return m_cache + QDir::separator() + subdir + QDir::separator() + QString::fromLatin1(digest);
}

QQmlObjectListModel<EmojiCategoryHolder>* ImagesCache::emojiCategoriesModel()
{
    return &m_EmojiCategoriesModel;
}

ImagesCache *ImagesCache::instance()
{
    static ImagesCache imageCache;
    return &imageCache;
}

bool ImagesCache::isExist(const QString &id)
{
    QMutexLocker locker(&m_mutex);
    return m_emojiList.contains(id);
}

bool ImagesCache::isCached(const QString& id)
{
    QMutexLocker locker(&m_mutex);
    EmojiInfo *info = m_emojiList.value(id, nullptr);
    return info != nullptr && info->cached();
}

// supposed to be run in non-gui thread
QImage ImagesCache::image(const QString &id, bool *willLoadAsync, bool allowNetwork)
{
    if (willLoadAsync != nullptr) {
        *willLoadAsync = false;
    }

    QImage image_;
    QString path_;
    QString cacheKey_;
    bool cached_ = false;
    EmojiInfo* einfo = nullptr;

    if (id.startsWith(slackImagesPrefix)) {
        if (!m_cacheSlackImages) {
            QMutexLocker locker(&m_mutex);
            if (m_requestedImages.contains(id)) {
                image_ = m_requestedImages.take(id);
            } else if (allowNetwork) {
                locker.unlock();
                if (willLoadAsync != nullptr) {
                    *willLoadAsync = true;
                }
                emit requestImageViaHttp(id);
            }
            return image_;
        }
        QString iconPath = id;
        iconPath.remove(0, slackImagesPrefix.size());
        if (iconPath.isEmpty()) {
            qCWarning(lcImagesCache) << "Empty id" << id;
            return image_;
        }
        const QUrl iconUrl(iconPath);
        if (!SlackSecurity::isSafeRemoteImageUrl(iconUrl)) {
            qCWarning(lcImagesCache) << "Blocked unsafe remote image URL:" << iconUrl.scheme() << iconUrl.host();
            return image_;
        }

        path_ = cachePathForUrl(slackImagesSubdir, iconUrl);
        cacheKey_ = QFileInfo(path_).fileName();

        QMutexLocker locker(&m_mutex);
        cached_ = m_iconsCached.contains(cacheKey_);
    } else if (id.startsWith(slackTeamImagesPrefix)) {
        if (!m_cacheSlackImages) {
            QMutexLocker locker(&m_mutex);
            if (m_requestedImages.contains(id)) {
                image_ = m_requestedImages.take(id);
            } else if (allowNetwork) {
                locker.unlock();
                if (willLoadAsync != nullptr) {
                    *willLoadAsync = true;
                }
                emit requestImageViaHttp(id);
            }
            return image_;
        }
        QString iconPath = id;
        iconPath.remove(0, slackTeamImagesPrefix.size());
        if (iconPath.isEmpty()) {
            qCWarning(lcImagesCache) << "Empty id" << id;
            return image_;
        }
        const QUrl iconUrl(iconPath);

        path_ = cachePathForUrl(slackImagesSubdir, iconUrl);
        cacheKey_ = QFileInfo(path_).fileName();

        QMutexLocker locker(&m_mutex);
        cached_ = m_iconsCached.contains(cacheKey_);
    } else {
        einfo = getEmojiInfo(id);
        if (einfo == nullptr) {
            return image_;
        }
        // Only custom Slack team emojis are loaded as images; standard emojis render via Unicode font.
        if (!(einfo->imagesExist() & EmojiInfo::ImageSlackTeam)) {
            return image_;
        }
        const QUrl emojiUrl(einfo->image());
        if (!SlackSecurity::isSafeRemoteImageUrl(emojiUrl)) {
            qCWarning(lcImagesCache) << "Blocked unsafe custom emoji URL:" << emojiUrl.scheme() << emojiUrl.host();
            return image_;
        }
        path_ = cachePathForUrl(QStringLiteral("teams_emojis"), emojiUrl);
        cached_ = einfo->cached();
    }

    if (!cached_) {
        cached_ = QFile::exists(path_);
    }

    if (cached_) {
        QImageReader imgReader(path_);
        // sometimes image file extension does not correspond with its content
        // so detect image by content only
        imgReader.setDecideFormatFromContent(true);
        image_ = imgReader.read();
        if (image_.isNull()) {
            qCWarning(lcImagesCache) << "Error loading image" << path_ << imgReader.errorString() << id;
        }
    } else if (allowNetwork) {
        if (willLoadAsync != nullptr) {
            *willLoadAsync = true;
        }
        emit requestImageViaHttp(id);
    }

    if (id.startsWith(slackImagesPrefix) || id.startsWith(slackTeamImagesPrefix)) {
        if (cached_ && !cacheKey_.isEmpty()) {
            QMutexLocker locker(&m_mutex);
            m_iconsCached.insert(cacheKey_);
        }
    } else if (einfo != nullptr) {
        einfo->setCached(cached_);
    }
    return image_;
}

void ImagesCache::onImageRequestedViaHttp(const QString &id)
{
    QUrl url;
    bool requireRemoteImageCheck = true;
    if (id.startsWith(slackImagesPrefix)) {
        QString iconPath = id;
        iconPath.remove(0, slackImagesPrefix.size());
        url.setUrl(iconPath);
    } else if (id.startsWith(slackTeamImagesPrefix)) {
        QString iconPath = id;
        iconPath.remove(0, slackTeamImagesPrefix.size());
        iconPath.prepend(QStringLiteral("team://"));
        url.setUrl(iconPath);
        requireRemoteImageCheck = false; // Validated by NetworkAccessManager::createRequest
    } else {
        EmojiInfo* einfo = getEmojiInfo(id);
        if (einfo == nullptr || !(einfo->imagesExist() & EmojiInfo::ImageSlackTeam)) {
            emit imageLoaded(id);
            return;
        }
        url.setUrl(einfo->image());
    }
    if (!url.isValid() || url.isEmpty() ||
        (requireRemoteImageCheck && !SlackSecurity::isSafeRemoteImageUrl(url))) {
        qCWarning(lcImagesCache) << "Blocked image HTTP request for URL:" << url.scheme() << url.host();
        emit imageLoaded(id);
        return;
    }

    {
        QMutexLocker lock(&m_requestsListMutex);
        if (m_inFlightRequests.contains(id)) {
            return;
        }
        m_inFlightRequests.insert(id);
    }

    QNetworkRequest req_(url);
    req_.setAttribute(QNetworkRequest::User, QVariant(id));
    req_.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = m_qnam.get(req_);
    {
        QMutexLocker lock(&m_requestsListMutex);
        m_activeRequests.append(reply);
    }
    connect(reply, &QNetworkReply::finished, this, &ImagesCache::onImageRequestFinished);
}

void ImagesCache::parseSlackJson()
{
    QFile emojiFile(QStringLiteral(":/data/emojis-slack.json"));
    if (!emojiFile.open(QIODevice::ReadOnly)) {
        qCWarning(lcImagesCache) << "Failed to open emojis-slack file for reading";
        return;
    }
    const QJsonArray emojisArray = QJsonDocument::fromJson(emojiFile.readAll()).array();
    if (emojisArray.isEmpty()) {
        qCWarning(lcImagesCache) << "Failed to parse emojis file";
        return;
    }

    QList<EmojiInfo *> parsedEmojis;
    QHash<QString, EmojiInfo *> parsedTextList;
    QHash<QString, QString> parsedUnifiedMap;
    parsedEmojis.reserve(emojisArray.size());

    for (const QJsonValue& value: emojisArray) {
        QJsonObject obj = value.toObject();
        if (!obj.isEmpty()) {
            EmojiInfo* einfo = new EmojiInfo;
            einfo->m_name = obj.value(QStringLiteral("name")).toString();
            const QStringList s_ = obj.value(QStringLiteral("unified")).toString().split(QStringLiteral("-"), Qt::SkipEmptyParts);

            // parse unified unicode to unicode chars sequences, representing different symbols
            for (const QString& s: s_) {
                char32_t i_unicode = static_cast<char32_t>(s.toUInt(nullptr, 16));
                einfo->m_unified += QString::fromUcs4(&i_unicode, 1);
            }

            einfo->m_nonqualified = obj.value(QStringLiteral("non_qualified")).toString();
            einfo->m_image = obj.value(QStringLiteral("image")).toString();
            const QString primaryShortName = obj.value(QStringLiteral("short_name")).toString();
            if (!primaryShortName.isEmpty()) {
                einfo->m_shortNames << primaryShortName;
            }
            for (const auto& snvalue : obj.value(QStringLiteral("short_names")).toArray()) {
                const QString sn = snvalue.toString();
                if (!sn.isEmpty() && !einfo->m_shortNames.contains(sn)) {
                    einfo->m_shortNames << sn;
                }
            }
            einfo->m_text = obj.value(QStringLiteral("text")).toString();
            if (!einfo->m_text.isEmpty()) {
                parsedTextList[einfo->m_text] = einfo;
            }
            for (const auto& tvalue : obj.value(QStringLiteral("texts")).toArray()) {
                const QString txt = tvalue.toString();
                if (!txt.isEmpty() && !einfo->m_texts.contains(txt)) {
                    einfo->m_texts << txt;
                    parsedTextList[txt] = einfo;
                }
            }
            const QString& emCat = obj.value(QStringLiteral("category")).toString();

            bool matchedCategory = false;
            for (EmojiCategoryHolder* ech : m_EmojiCategoriesModel) {
                if (emCat == ech->dbName()) {
                    einfo->m_category = ech->category();
                    matchedCategory = true;
                    break;
                }
            }
            if (!matchedCategory) {
                if (emCat == QLatin1String("Skin Tones")) {
                    einfo->m_category = EmojiInfo::EmojiCategorySkinTone;
                } else if (emCat == QLatin1String("Smileys & People")) {
                    einfo->m_category = EmojiInfo::EmojiCategoryPeople;
                }
            }
            einfo->m_sortOrder = obj.value(QStringLiteral("sort_order")).toInt();
            QQmlEngine::setObjectOwnership(einfo, QQmlEngine::CppOwnership);
            if (qApp != nullptr && einfo->thread() != qApp->thread()) {
                einfo->moveToThread(qApp->thread());
            }
            if (!einfo->m_unified.isEmpty() && !einfo->m_shortNames.isEmpty()) {
                parsedUnifiedMap.insert(einfo->m_unified, einfo->m_shortNames.constFirst());
            }
            parsedEmojis.append(einfo);
        }
    }
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = parsedTextList.constBegin(); it != parsedTextList.constEnd(); ++it) {
            m_emojiTextList.insert(it.key(), it.value());
        }
        for (auto it = parsedUnifiedMap.constBegin(); it != parsedUnifiedMap.constEnd(); ++it) {
            m_unifiedToShortName.insert(it.key(), it.value());
        }
        for (EmojiInfo *einfo : parsedEmojis) {
            const bool visibleCategory = !(einfo->category().testFlag(EmojiInfo::EmojiCategorySkinTone));
            if (visibleCategory) {
                m_emojiCategories.insert(einfo->m_category, einfo);
            }
            for (const QString &key : einfo->m_shortNames) {
                m_emojiList.insert(key, einfo);
            }
        }
        qCDebug(lcImagesCache) << "readed" << m_emojiList.count() << "emoji icons";
    }
    m_databaseLoaded.store(true);
    QMetaObject::invokeMethod(this, "emojisDatabaseReaded", Qt::QueuedConnection);
}

void ImagesCache::onImageRequestFinished()
{
    QNetworkReply *reply = static_cast<QNetworkReply *>(sender());
    const QString id = reply->request().attribute(QNetworkRequest::User).toString();
    reply->deleteLater();
    {
        QMutexLocker lock(&m_requestsListMutex);
        m_activeRequests.removeOne(reply);
        if (!id.isEmpty()) {
            m_inFlightRequests.remove(id);
        }
    }

    auto notifyDone = [this, &id]() {
        if (!id.isEmpty()) {
            emit imageLoaded(id);
        }
    };

    if (reply->error() != QNetworkReply::NoError) {
        qCDebug(lcImagesCache) << "Error request images data" << reply->error() << reply->url().host();
        notifyDone();
        return;
    }

    const QByteArray arr = reply->readAll();
    if (id.isEmpty() || arr.isEmpty() || arr.size() > (32 * 1024 * 1024)) {
        qCWarning(lcImagesCache) << "Rejected empty or oversized image payload for" << id;
        notifyDone();
        return;
    }

    // Validate image content before caching to disk
    QBuffer buffer;
    buffer.setData(arr);
    buffer.open(QIODevice::ReadOnly);
    QImageReader validator(&buffer);
    validator.setDecideFormatFromContent(true);
    if (!validator.canRead()) {
        qCWarning(lcImagesCache) << "Rejected non-image response for" << id << validator.errorString();
        notifyDone();
        return;
    }

    QFile f;
    QString cacheKey;
    EmojiInfo *customEmoji = nullptr;
    if (id.startsWith(slackImagesPrefix) || id.startsWith(slackTeamImagesPrefix)) {
        if (!m_cacheSlackImages) {
            QImage img = validator.read();
            if (!img.isNull()) {
                QMutexLocker locker(&m_mutex);
                m_requestedImages.insert(id, img);
            }
            notifyDone();
            return;
        }
        QString iconPath = id;
        iconPath.remove(0, id.startsWith(slackImagesPrefix) ? slackImagesPrefix.size() : slackTeamImagesPrefix.size());
        const QUrl url(iconPath);
        const QString filePath = cachePathForUrl(slackImagesSubdir, url);
        cacheKey = QFileInfo(filePath).fileName();
        f.setFileName(filePath);
    } else {
        customEmoji = getEmojiInfo(id);
        if (customEmoji == nullptr || !(customEmoji->imagesExist().testFlag(EmojiInfo::ImageSlackTeam))) {
            qCWarning(lcImagesCache) << "custom emoji id is not found" << id;
            notifyDone();
            return;
        }
        const QUrl url(customEmoji->image());
        f.setFileName(cachePathForUrl(QStringLiteral("teams_emojis"), url));
    }

    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(arr);
        f.close();
        if (!cacheKey.isEmpty()) {
            QMutexLocker locker(&m_mutex);
            m_iconsCached.insert(cacheKey);
        } else if (customEmoji != nullptr) {
            customEmoji->setCached(true);
        }
    } else {
        qCWarning(lcImagesCache) << "Failed to write cached image" << f.fileName() << f.errorString();
    }
    notifyDone();
}

void ImagesCache::checkImagesPresence()
{
    QThread *thread = QThread::create([this]{
        QDir iconsCacheDir(m_cache + QDir::separator() + slackImagesSubdir);
        if (!iconsCacheDir.exists()) {
            iconsCacheDir.mkpath(iconsCacheDir.path());
        }
        QSet<QString> existingIcons;
        for (const QFileInfo& fi : iconsCacheDir.entryInfoList(QDir::Files)) {
            if (fi.size() > 0) {
                existingIcons.insert(fi.fileName());
            }
        }
        {
            QMutexLocker locker(&m_mutex);
            m_iconsCached.unite(existingIcons);
        }

        QDir teamsEmojisCacheDir(m_cache + QDir::separator() + QStringLiteral("teams_emojis"));
        if (!teamsEmojisCacheDir.exists()) {
            teamsEmojisCacheDir.mkpath(teamsEmojisCacheDir.path());
        }

        QSet<QString> existingEmojis;
        for (const QFileInfo &fi : teamsEmojisCacheDir.entryInfoList(QDir::Files)) {
            if (fi.size() > 0) {
                existingEmojis.insert(fi.fileName());
            }
        }
        QList<EmojiInfo *> vals;
        {
            QMutexLocker locker(&m_mutex);
            vals = m_emojiList.values();
        }
        for (EmojiInfo *ei: vals) {
            if (ei->imagesExist().testFlag(EmojiInfo::ImageSlackTeam)) {
                const QString expectedName = QFileInfo(cachePathForUrl(QStringLiteral("teams_emojis"), QUrl(ei->image()))).fileName();
                ei->setCached(existingEmojis.contains(expectedName));
            }
        }
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void ImagesCache::addEmojiAlias(const QString& emojiName, const QString& emojiAlias)
{
    QMutexLocker locker(&m_mutex);
    EmojiInfo* einfo = m_emojiList.value(emojiAlias, nullptr);
    if (einfo == nullptr) {
        return;
    }
    if (!einfo->m_shortNames.contains(emojiName)) {
        einfo->m_shortNames << emojiName;
    }
    m_emojiList[emojiName] = einfo;
}

EmojiInfo* ImagesCache::getEmojiInfo(const QString &name) const
{
    QString clean = name;
    if (clean.startsWith(QLatin1Char(':')) && clean.endsWith(QLatin1Char(':')) && clean.size() > 2) {
        clean = clean.mid(1, clean.size() - 2);
    }
    QMutexLocker locker(&m_mutex);
    EmojiInfo *info = m_emojiList.value(clean, nullptr);
    if (info == nullptr) {
        const qsizetype toneIndex = clean.indexOf(QLatin1String("::"));
        if (toneIndex != -1) {
            info = m_emojiList.value(clean.left(toneIndex), nullptr);
        }
    }
    return info;
}

bool ImagesCache::isCustomEmoji(const QString &name) const
{
    EmojiInfo *info = getEmojiInfo(name);
    return info != nullptr && info->imagesExist().testFlag(EmojiInfo::ImageSlackTeam);
}

void ImagesCache::addEmoji(EmojiInfo *einfo, bool visibleCategory)
{
    if (einfo == nullptr) {
        return;
    }
    QQmlEngine::setObjectOwnership(einfo, QQmlEngine::CppOwnership);
    if (qApp != nullptr && einfo->thread() != qApp->thread()) {
        einfo->moveToThread(qApp->thread());
    }
    QMutexLocker locker(&m_mutex);
    if (visibleCategory) {
        m_emojiCategories.insert(einfo->m_category, einfo);
    }
    if (!einfo->m_unified.isEmpty() && !einfo->m_shortNames.isEmpty()) {
        m_unifiedToShortName.insert(einfo->m_unified, einfo->m_shortNames.constFirst());
    }
    for (const QString& key : einfo->m_shortNames) {
        m_emojiList[key] = einfo;
    }
}

void ImagesCache::sendEmojisUpdated()
{
    QMetaObject::invokeMethod(this, "emojisUpdated", Qt::QueuedConnection);
}

// parameter set as int due to Qt bug:
// https://bugreports.qt.io/browse/QTBUG-58454
QVariant ImagesCache::getEmojisByCategory(int category, const QString &teamId)
{
    QList<EmojiInfo*> emojis;
    {
        QMutexLocker locker(&m_mutex);
        const auto cat = static_cast<EmojiInfo::EmojiCategories>(category);
        for (EmojiInfo *einfo : m_emojiCategories.values(cat)) {
            if (einfo->teamId().isEmpty() || einfo->teamId() == teamId) {
                emojis.append(einfo);
            }
        }
    }
    if (category == EmojiInfo::EmojiCategoryCustom) {
        std::sort(emojis.begin(), emojis.end(), [](const EmojiInfo *a, const EmojiInfo *b) {
            return a->name().compare(b->name(), Qt::CaseInsensitive) < 0;
        });
    } else {
        std::sort(emojis.begin(), emojis.end(), [](const EmojiInfo *a, const EmojiInfo *b) {
            return a->sortOrder() < b->sortOrder();
        });
    }
    QList<QObject*> dataList;
    dataList.reserve(emojis.size());
    for (EmojiInfo *einfo : emojis) {
        dataList.append(static_cast<QObject*>(einfo));
    }

    return QVariant::fromValue(dataList);
}

QVariant ImagesCache::searchEmojis(const QString &query, const QString &teamId)
{
    const QString needle = query.trimmed().toLower();
    if (needle.isEmpty()) {
        return QVariant::fromValue(QList<QObject*>());
    }

    QList<EmojiInfo*> matches;
    QSet<EmojiInfo*> seen;
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_emojiCategories.constBegin(); it != m_emojiCategories.constEnd(); ++it) {
            EmojiInfo *einfo = it.value();
            if (einfo == nullptr || seen.contains(einfo)) {
                continue;
            }
            if (!einfo->teamId().isEmpty() && einfo->teamId() != teamId) {
                continue;
            }
            bool matched = einfo->name().toLower().contains(needle);
            if (!matched) {
                for (const QString &sn : einfo->shortNames()) {
                    if (sn.toLower().contains(needle)) {
                        matched = true;
                        break;
                    }
                }
            }
            if (matched) {
                seen.insert(einfo);
                matches.append(einfo);
            }
        }
    }

    std::sort(matches.begin(), matches.end(), [&needle](const EmojiInfo *a, const EmojiInfo *b) {
        const QString aSn = a->shortNames().isEmpty() ? a->name().toLower() : a->shortNames().constFirst().toLower();
        const QString bSn = b->shortNames().isEmpty() ? b->name().toLower() : b->shortNames().constFirst().toLower();
        const bool aExact = (aSn == needle);
        const bool bExact = (bSn == needle);
        if (aExact != bExact)
            return aExact;
        const bool aStarts = aSn.startsWith(needle);
        const bool bStarts = bSn.startsWith(needle);
        if (aStarts != bStarts)
            return aStarts;
        return aSn < bSn;
    });

    QList<QObject*> dataList;
    dataList.reserve(matches.size());
    for (EmojiInfo *einfo : matches) {
        dataList.append(static_cast<QObject*>(einfo));
    }
    return QVariant::fromValue(dataList);
}

void ImagesCache::addLastUsedEmoji(const QString &teamId, const QString &emojiName)
{
    static constexpr int kMaxLastUsedEmojis = 30;
    EmojiInfo* ei = getEmojiInfo(emojiName);
    if (ei != nullptr) {
        QQmlObjectListModel<EmojiInfo>* _list = m_lastUsedEmojisModels.value(teamId);
        if (_list == nullptr) {
            _list = new QQmlObjectListModel<EmojiInfo>(this);
            _list->moveToThread(qApp->thread());
            m_lastUsedEmojisModels.insert(teamId, _list);
        }
        if (!_list->contains(ei)) {
            if (_list->size() >= kMaxLastUsedEmojis) {
                _list->remove(0);
            }
            _list->append(ei);
        }
    }
}

void ImagesCache::setLastUsedEmojisList(const QString &teamId, const QStringList& emojis)
{
    QMetaObject::invokeMethod(qApp, [this, teamId, emojis] {
        QQmlObjectListModel<EmojiInfo>* _list = m_lastUsedEmojisModels.value(teamId);
        if (_list == nullptr) {
            _list = new QQmlObjectListModel<EmojiInfo>(this);
            m_lastUsedEmojisModels.insert(teamId, _list);
        }
        for (const QString& emoji : emojis) {
            EmojiInfo* ei = getEmojiInfo(emoji);
            if (ei != nullptr && !_list->contains(ei)) {
                _list->append(ei);
            }
        }
    }, Qt::QueuedConnection);
}

QStringList ImagesCache::getLastUsedEmojisList(const QString &teamId)
{
    QStringList _emojis;
    QQmlObjectListModel<EmojiInfo>* _list = m_lastUsedEmojisModels.value(teamId, nullptr);
    if (_list != nullptr) {
        for (EmojiInfo* ei : *_list) {
            if (!ei->shortNames().isEmpty()) {
                _emojis.append(ei->shortNames().at(0));
            }
        }
    }
    return _emojis;
}

QStringList ImagesCache::getEmojisTextsList()
{
    QMutexLocker locker(&m_mutex);
    return m_emojiTextList.keys();
}

EmojiInfo* ImagesCache::getEmojiByText(const QString& txtEmoji)
{
    QMutexLocker locker(&m_mutex);
    return m_emojiTextList.value(txtEmoji, nullptr);
}

QVariant ImagesCache::getLastUsedEmojisModel(const QString &teamId)
{
    if (!m_lastUsedEmojisModels.contains(teamId)) {
        QQmlObjectListModel<EmojiInfo>* _list = new QQmlObjectListModel<EmojiInfo>(this);
        m_lastUsedEmojisModels.insert(teamId, _list);
        _list->moveToThread(qApp->thread());
    }
    return QVariant::fromValue(m_lastUsedEmojisModels.value(teamId));
}

QString ImagesCache::emojiFontFamily() const
{
    return m_emojiFontFamily;
}

void ImagesCache::setEmojiFontFamily(const QString &family)
{
    if (family.isEmpty() || m_emojiFontFamily == family) {
        return;
    }
    m_emojiFontFamily = family;
    emit emojiFontFamilyChanged(m_emojiFontFamily);
}

QString ImagesCache::getEmojiByName(const QString &name) const
{
    EmojiInfo *ei = getEmojiInfo(name);
    if (ei != nullptr) {
        return ei->unified();
    }
    return QStringLiteral("");
}

QString ImagesCache::emojiLabel(const QString &label) const
{
    static const QRegularExpression shortcode(QStringLiteral(R"(:([a-zA-Z0-9_+-]+):)"));
    QString result;
    qsizetype offset = 0;
    auto matches = shortcode.globalMatch(label);
    while (matches.hasNext()) {
        const auto match = matches.next();
        const QString name = match.captured(1);
        const EmojiInfo *emoji = getEmojiInfo(name);
        if (!emoji)
            continue;
        result += label.mid(offset, match.capturedStart() - offset).toHtmlEscaped();
        if (emoji->imagesExist().testFlag(EmojiInfo::ImageSlackTeam))
            result += QStringLiteral("<img src='image://emoji/%1' width='18' height='18' alt=':%1:'>").arg(name);
        else
            result += emoji->unified().toHtmlEscaped();
        offset = match.capturedEnd();
    }
    return result + label.mid(offset).toHtmlEscaped();
}

QString ImagesCache::getNameByEmoji(const QString &emoji) const
{
    QString clean = emoji;
    if (clean.startsWith(QLatin1Char(':')) && clean.endsWith(QLatin1Char(':')) && clean.size() > 2) {
        clean = clean.mid(1, clean.size() - 2);
    }

    QMutexLocker locker(&m_mutex);
    if (EmojiInfo *direct = m_emojiList.value(clean, nullptr)) {
        if (!direct->shortNames().isEmpty()) {
            return direct->shortNames().constFirst();
        }
    }

    auto unifiedIt = m_unifiedToShortName.constFind(clean);
    if (unifiedIt != m_unifiedToShortName.constEnd()) {
        return unifiedIt.value();
    }
    return QStringLiteral("");
}
