#pragma once

#include <atomic>
#include <qqmlengine.h>
#include <qquickimageprovider.h>
#include <QDebug>
#include <QImage>
#include <QThreadPool>
#include <QPointer>
#include "imagescache.h"

class AsyncImageResponse : public QQuickImageResponse, public QRunnable
{
public:
    AsyncImageResponse(const QString &id, const QSize &requestedSize, QThreadPool *pool);

    QQuickTextureFactory *textureFactory() const override;

    void run() override;

public slots:
    void onImageLoaded(const QString& id);
private:
    void complete();

    QString m_id;
    QSize m_requestedSize;
    QImage m_image;
    QPointer<ImagesCache> m_imageCache;
    QThreadPool *m_pool { nullptr };
    std::atomic<bool> m_fromHttpCallback { false };
    std::atomic<bool> m_finished { false };
};

class EmojiProvider : public QQuickAsyncImageProvider
{
public:
    EmojiProvider();
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    QThreadPool m_pool;
};

