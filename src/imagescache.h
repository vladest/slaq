#pragma once

#include <atomic>
#include <QObject>
#include <QUrl>
#include <QMap>
#include <QString>
#include <QImage>
#include <QDateTime>
#include <QMutexLocker>

#include "QQmlObjectListModel.h"
#include "emojiinfo.h"
#include "networkaccessmanager.h"

class ImagesCache : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString emojiFontFamily READ emojiFontFamily NOTIFY emojiFontFamilyChanged)
    Q_PROPERTY(bool databaseLoaded READ isImagesDatabaseLoaded NOTIFY emojisDatabaseReaded)

public:

    static ImagesCache* instance();
    virtual ~ImagesCache();

    bool isExist(const QString &id);
    bool isCached(const QString &id);
    QImage image(const QString &id, bool *willLoadAsync = nullptr, bool allowNetwork = true);
    bool isImagesDatabaseLoaded() const { return m_databaseLoaded.load(); }
    void parseSlackJson();
    Q_INVOKABLE QVariant getEmojisByCategory(int category, const QString &teamId);
    Q_INVOKABLE QVariant searchEmojis(const QString &query, const QString &teamId);
    Q_INVOKABLE QVariant getLastUsedEmojisModel(const QString &teamId);
    Q_INVOKABLE bool isCustomEmoji(const QString &name) const;
    QString emojiFontFamily() const;
    void setEmojiFontFamily(const QString &family);
    Q_INVOKABLE QString getEmojiByName(const QString& name) const;
    Q_INVOKABLE QString emojiLabel(const QString &label) const;
    Q_INVOKABLE QString getNameByEmoji(const QString& emoji) const;

    void addEmoji(EmojiInfo *einfo, bool visibleCategory = true);
    void sendEmojisUpdated();
    void addEmojiAlias(const QString &emojiName, const QString &emojiAlias);
    EmojiInfo* getEmojiInfo(const QString& name) const;

    QQmlObjectListModel<EmojiCategoryHolder>* emojiCategoriesModel();

public slots:
    void addLastUsedEmoji(const QString &teamId, const QString &emojiName);
    QStringList getLastUsedEmojisList(const QString &teamId);
    /**
     * @brief getEmojisTextsList
     * @return list of emoji's text representation
     */
    QStringList getEmojisTextsList();
    void setLastUsedEmojisList(const QString &teamId, const QStringList &emojis);
    EmojiInfo *getEmojiByText(const QString &txtEmoji);
signals:
    void imageLoaded(const QString &id);
    void requestImageViaHttp(const QString &id);
    void emojisDatabaseReaded();
    void emojisUpdated();
    void emojiFontFamilyChanged(const QString &emojiFontFamily);

private slots:
    void onImageRequestedViaHttp(const QString &id);
    void onImageRequestFinished();
    void checkImagesPresence();

private:
    explicit ImagesCache(QObject *parent = nullptr);
    QString cachePathForUrl(const QString &subdir, const QUrl &url) const;

private:
    QDateTime m_lastUpdate;
    NetworkAccessManager m_qnam;

    QString m_cache;
    QHash<QString, QImage> m_requestedImages;
    QHash<QString, EmojiInfo*> m_emojiList;
    QHash<QString, EmojiInfo*> m_emojiTextList;
    QHash<QString, QString> m_unifiedToShortName;
    QMultiMap<EmojiInfo::EmojiCategories, EmojiInfo *> m_emojiCategories;
    QSet<QString> m_iconsCached;
    QSet<QString> m_inFlightRequests;

    QList<QNetworkReply*> m_activeRequests;
    QMutex m_requestsListMutex;

    QQmlObjectListModel<EmojiCategoryHolder> m_EmojiCategoriesModel;
    bool m_cacheSlackImages { true };
    QMap<QString, QQmlObjectListModel<EmojiInfo>*> m_lastUsedEmojisModels;

    QString m_emojiFontFamily { QStringLiteral("Noto Color Emoji") };
    std::atomic<bool> m_databaseLoaded { false };
    mutable QMutex m_mutex;
};
