#ifndef YOUTUBEVIDEOURLPARSER_H
#define YOUTUBEVIDEOURLPARSER_H

#include <QDateTime>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QRegularExpression>
#include <QUrl>

class QNetworkAccessManager;
class QProcess;
class QTcpServer;
class QTcpSocket;
#ifdef SLAQ_HAS_QTWEBENGINE
class QWebEngineView;
#endif

class YoutubeVideoUrlParser : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool ytDlpAvailable READ ytDlpAvailable CONSTANT)
    Q_PROPERTY(bool webPlayerAvailable READ webPlayerAvailable CONSTANT)

public:
    explicit YoutubeVideoUrlParser(QObject *parent = nullptr);
    ~YoutubeVideoUrlParser() override;

    bool ytDlpAvailable() const { return !m_ytDlpPath.isEmpty(); }
    bool webPlayerAvailable() const;

public slots:
    void requestVideoUrl(const QString &videoId);
    QString parseVideoId(const QString &videoUrl) const;
    bool isYoutubeUrl(const QString &videoUrl) const;
    QUrl thumbnailUrl(const QString &videoId) const;
    bool openWebPlayer(const QString &videoId, const QString &title = QString());
    bool isNotExpired(const QString &videoId) const;
    int expiredIn(const QString &videoId) const;

signals:
    void urlParsed(const QString &videoId, const QUrl &playUrl);
    void urlError(const QString &videoId, const QString &errorMessage);

private:
    struct CachedStream {
        QUrl proxyUrl;
        QDateTime validUntil;
    };

    struct ProxyRoute {
        QUrl upstreamUrl;
        QMap<QByteArray, QByteArray> headers;
        QDateTime validUntil;
        bool isHls { false };
    };

    static bool isValidVideoId(const QString &videoId);
    static QString findWebKitHelperBinary();
    static QDateTime extractExpiry(const QUrl &url);
    static QString generateToken();

    bool ensureProxyServer();
    QUrl registerProxyRoute(const QUrl &upstreamUrl,
                            const QMap<QByteArray, QByteArray> &headers,
                            const QDateTime &validUntil,
                            const QString &ext,
                            bool isHls);
    void pruneExpiredRoutes();
    void handleProxyConnection();
    void serveProxyRequest(QTcpSocket *socket, const QByteArray &rawRequest);
    void dispatchProxyUpstream(QTcpSocket *socket,
                               const QByteArray &method,
                               const ProxyRoute &route,
                               const QByteArray &rangeHeader,
                               int attempt);
    void startYtDlpResolve(const QString &videoId, bool useFallbackClients);

    QString m_ytDlpPath;
    QString m_webKitHelperPath;
    QRegularExpression m_youtubeIdRegular;
    QRegularExpression m_youtubeIdShort;
    QRegularExpression m_youtubeIdEmbed;
    QRegularExpression m_youtubeIdShortsOrLive;

    QHash<QString, CachedStream> m_cache;
    QHash<QString, QPointer<QProcess>> m_inFlight;
    QPointer<QProcess> m_webPlayerProcess;
    QTcpServer *m_proxyServer { nullptr };
    QNetworkAccessManager *m_proxyNam { nullptr };
    QHash<QString, ProxyRoute> m_proxyRoutes;
#ifdef SLAQ_HAS_QTWEBENGINE
    QPointer<QWebEngineView> m_webEnginePlayer;
#endif
};

#endif // YOUTUBEVIDEOURLPARSER_H
