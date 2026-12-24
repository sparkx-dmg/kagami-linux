#pragma once

#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QNetworkReply;
class QTimer;

// Metadata service: fetches trending, seasonal, search results, and full anime
// details (including relations and next airing episode) from AniList GraphQL.
// Tracks concurrent requests cleanly by kind and retries transient errors and
// HTTP 429 responses with backoff.
class MetadataService : public QObject {
    Q_OBJECT

public:
    enum class RequestKind { Search, Details, Trending, Seasonal };

    explicit MetadataService(QObject *parent = nullptr);
    ~MetadataService() override;

    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void searchByGenre(const QString &genre, int perPage = 24);
    Q_INVOKABLE void searchByTag(const QString &tag, int perPage = 24);
    Q_INVOKABLE void fetchNewlyReleased(int perPage = 24);
    Q_INVOKABLE void cancelSearch();
    Q_INVOKABLE void details(int anilistId);
    Q_INVOKABLE void fetchTrending(int perPage = 16);
    Q_INVOKABLE void fetchSeasonal(int perPage = 24);
    Q_INVOKABLE QStringList searchTitlesFor(const QVariantMap &anime) const;

    static QString stripHtml(const QString &html);
    static QString currentSeasonName(int month);
    static QStringList buildSearchTitles(const QVariantMap &anime);

signals:
    void searchFinished(const QVariantList &results, const QString &error);
    void detailsFetched(const QVariantMap &details, const QString &error);
    void trendingFetched(const QVariantList &results, const QString &error);
    void seasonalFetched(const QVariantList &results, const QString &error);

private:
    struct PendingRequest {
        QString query;
        QJsonObject variables;
        int retries = 0;
        quint64 generation = 0;
    };

    void sendRequest(RequestKind kind, const QString &query, const QJsonObject &variables);
    void dispatchRequest(RequestKind kind);
    void handleReply(QNetworkReply *reply, RequestKind kind, quint64 generation);
    void emitFailure(RequestKind kind, const QString &message);
    static QVariantMap normalizeMedia(const QJsonObject &m, bool includeRelations = false);

    QNetworkAccessManager m_network;
    QHash<RequestKind, QNetworkReply *> m_active;
    QHash<RequestKind, QTimer *> m_retryTimers;
    QHash<RequestKind, PendingRequest> m_pending;
    QHash<RequestKind, quint64> m_generations;
};
