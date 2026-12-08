#include "emojiprovider.h"

EmojiProvider::EmojiProvider()
{
    m_pool.setMaxThreadCount(QThread::idealThreadCount());
}

QQuickImageResponse *EmojiProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    AsyncImageResponse *response = new AsyncImageResponse(id, requestedSize, &m_pool);
    m_pool.start(response);
    return response;
}

AsyncImageResponse::AsyncImageResponse(const QString &id, const QSize &requestedSize, QThreadPool *pool)
    : m_id(id), m_requestedSize(requestedSize), m_imageCache(ImagesCache::instance()), m_pool(pool)
{
    setAutoDelete(false);
    connect(m_imageCache, &ImagesCache::imageLoaded, this, &AsyncImageResponse::onImageLoaded, Qt::QueuedConnection);
}

QQuickTextureFactory *AsyncImageResponse::textureFactory() const
{
    return QQuickTextureFactory::textureFactoryForImage(m_image);
}

void AsyncImageResponse::complete()
{
    if (!m_finished.exchange(true)) {
        emit finished();
    }
}

void AsyncImageResponse::run()
{
    if (m_imageCache.isNull()) {
        complete();
        return;
    }

    const bool isHttpRetry = m_fromHttpCallback.load();
    bool willLoadAsync = false;
    m_image = m_imageCache->image(m_id, &willLoadAsync, !isHttpRetry);

    if (!m_image.isNull()) {
        if (m_requestedSize.isValid()) {
            m_image = m_image.scaled(m_requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        complete();
    } else if (isHttpRetry || !willLoadAsync) {
        complete();
    }
}

void AsyncImageResponse::onImageLoaded(const QString &id)
{
    if (id != m_id || m_finished.load()) {
        return;
    }
    if (!m_imageCache.isNull()) {
        disconnect(m_imageCache, &ImagesCache::imageLoaded, this, &AsyncImageResponse::onImageLoaded);
    }
    m_fromHttpCallback.store(true);
    if (m_pool != nullptr) {
        m_pool->start(this);
    } else {
        complete();
    }
}
