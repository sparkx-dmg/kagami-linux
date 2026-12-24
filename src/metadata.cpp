// Metadata service — AniList GraphQL client.
#include "metadata.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

namespace {

const char *kGraphqlUrl = "https://graphql.anilist.co";
const int kRequestTimeoutMs = 15000;
const int kMaxRetries = 2;
const int kMaxSynopsisChars = 1200;
const int kMaxSynonyms = 12;
const int kMaxGenres = 10;
const int kMaxRelations = 20;
const int kMaxResultItems = 50;
const qint64 kMaxResponseBytes = 2LL * 1024 * 1024;

const char *kMediaFields =
    "id "
    "title { romaji english native } "
    "synonyms "
    "coverImage { extraLarge large } "
    "bannerImage "
    "description "
    "genres "
    "episodes "
    "seasonYear "
    "season "
    "status "
    "format "
    "averageScore "
    "popularity "
    "nextAiringEpisode { episode airingAt }";

const char *kRelationFields =
    "relations { edges { relationType node { id type format title { romaji english } } } }";

QString searchQuery() {
    return QString("query ($search: String, $page: Int) {"
                   " Page(page: $page, perPage: 24) {"
                   " media(search: $search, type: ANIME, sort: [SEARCH_MATCH, POPULARITY_DESC]) { %1 }"
                   " } }")
        .arg(QLatin1String(kMediaFields));
}

QString genreQuery() {
    return QString("query ($genres: [String], $perPage: Int) {"
                   " Page(page: 1, perPage: $perPage) {"
                   " media(genre_in: $genres, type: ANIME,"
                   " sort: [POPULARITY_DESC, SCORE_DESC], isAdult: false) { %1 }"
                   " } }")
        .arg(QLatin1String(kMediaFields));
}

QString tagQuery() {
    return QString("query ($tags: [String], $perPage: Int) {"
                   " Page(page: 1, perPage: $perPage) {"
                   " media(tag_in: $tags, minimumTagRank: 50, type: ANIME,"
                   " sort: [POPULARITY_DESC, SCORE_DESC], isAdult: false) { %1 }"
                   " } }")
        .arg(QLatin1String(kMediaFields));
}

QString newlyReleasedQuery() {
    return QString("query ($minStartDate: FuzzyDateInt, $maxStartDate: FuzzyDateInt, $perPage: Int) {"
                   " Page(page: 1, perPage: $perPage) {"
                   " media(type: ANIME, status_in: [RELEASING, FINISHED],"
                   " startDate_greater: $minStartDate, startDate_lesser: $maxStartDate,"
                   " format_not_in: [MUSIC, SPECIAL],"
                   " sort: [START_DATE_DESC, POPULARITY_DESC], isAdult: false) { %1 }"
                   " } }")
        .arg(QLatin1String(kMediaFields));
}

QString detailsQuery() {
    return QString("query ($id: Int) { Media(id: $id, type: ANIME) { %1 %2 } }")
        .arg(QLatin1String(kMediaFields), QLatin1String(kRelationFields));
}

QString trendingQuery() {
    return QString("query ($perPage: Int) {"
                   " Page(page: 1, perPage: $perPage) {"
                   " media(type: ANIME, sort: [TRENDING_DESC, POPULARITY_DESC], isAdult: false) { %1 }"
                   " } }")
        .arg(QLatin1String(kMediaFields));
}

QString seasonalQuery() {
    return QString("query ($season: MediaSeason, $year: Int, $perPage: Int) {"
                   " Page(page: 1, perPage: $perPage) {"
                   " media(season: $season, seasonYear: $year, type: ANIME,"
                   " sort: [POPULARITY_DESC], isAdult: false) { %1 }"
                   " } }")
        .arg(QLatin1String(kMediaFields));
}

bool isMostlyLatin(const QString &s) {
    int letters = 0;
    int latin = 0;
    for (QChar ch : s) {
        if (!ch.isLetter())
            continue;
        ++letters;
        if (ch.unicode() <= 0x024F)
            ++latin;
    }
    return letters > 0 && latin * 2 >= letters;
}

bool isTransientError(QNetworkReply::NetworkError err, int statusCode) {
    if (statusCode == 429 || statusCode == 500 || statusCode == 502
        || statusCode == 503 || statusCode == 504) {
        return true;
    }
    switch (err) {
    case QNetworkReply::TimeoutError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::RemoteHostClosedError:
    case QNetworkReply::SslHandshakeFailedError:
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::UnknownNetworkError:
        return true;
    default:
        return false;
    }
}

int parseRetryAfterSeconds(QNetworkReply *reply) {
    bool ok = false;
    const int seconds = reply->rawHeader("Retry-After").trimmed().toInt(&ok);
    return (ok && seconds > 0) ? seconds : 0;
}

QString capSynopsis(QString text) {
    if (text.size() <= kMaxSynopsisChars)
        return text;
    int cut = kMaxSynopsisChars - 1;
    const int lastSpace = text.lastIndexOf(QChar(' '), cut);
    if (lastSpace > kMaxSynopsisChars / 2)
        cut = lastSpace;
    text.truncate(cut);
    while (!text.isEmpty() && (text.back().isSpace() || text.back() == QChar(',') || text.back() == QChar(';')))
        text.chop(1);
    text += QChar(0x2026);
    return text;
}

QVariantList normalizeRelations(const QJsonObject &m) {
    QVariantList out;
    const QJsonArray edges = m.value("relations").toObject().value("edges").toArray();
    out.reserve(qMin(edges.size(), kMaxRelations));
    for (const auto &edgeVal : edges) {
        if (out.size() >= kMaxRelations)
            break;
        const QJsonObject edge = edgeVal.toObject();
        const QString relType = edge.value("relationType").toString();
        const QJsonObject node = edge.value("node").toObject();
        if (node.value("type").toString() != QLatin1String("ANIME"))
            continue;
        if (relType != QLatin1String("PREQUEL") && relType != QLatin1String("SEQUEL")
            && relType != QLatin1String("PARENT") && relType != QLatin1String("SIDE_STORY")
            && relType != QLatin1String("SPIN_OFF") && relType != QLatin1String("ALTERNATIVE")) {
            continue;
        }
        const int id = node.value("id").toInt();
        if (id <= 0)
            continue;
        const QJsonObject t = node.value("title").toObject();
        const QString romaji = t.value("romaji").toString();
        const QString english = t.value("english").toString();
        out << QVariantMap{
            {"id", id},
            {"anilistId", id},
            {"relationType", relType},
            {"format", node.value("format").toString()},
            {"titleRomaji", romaji},
            {"titleEnglish", english},
            {"displayTitle", !romaji.isEmpty() ? romaji : english},
        };
    }
    return out;
}

} // namespace

MetadataService::MetadataService(QObject *parent) : QObject(parent) {}

MetadataService::~MetadataService() {
    for (auto it = m_retryTimers.begin(); it != m_retryTimers.end(); ++it) {
        if (QTimer *timer = it.value()) {
            timer->stop();
            timer->disconnect(this);
        }
    }
    for (auto it = m_active.begin(); it != m_active.end(); ++it) {
        if (QNetworkReply *reply = it.value()) {
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
        }
    }
    m_active.clear();
    m_pending.clear();
}

QString MetadataService::currentSeasonName(int month) {
    if (month <= 3)
        return QStringLiteral("WINTER");
    if (month <= 6)
        return QStringLiteral("SPRING");
    if (month <= 9)
        return QStringLiteral("SUMMER");
    return QStringLiteral("FALL");
}

QString MetadataService::stripHtml(const QString &html) {
    static const QRegularExpression brRe(QStringLiteral("<br\\s*/?>"),
                                         QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression pCloseRe(QStringLiteral("</p>"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tagRe(QStringLiteral("<[^>]*>"));
    static const QRegularExpression blankLinesRe(QStringLiteral("\\n{3,}"));

    QString text = html;
    text.replace(brRe, QStringLiteral("\n"));
    text.replace(pCloseRe, QStringLiteral("\n\n"));
    text.remove(tagRe);
    text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    text.replace(QStringLiteral("&mdash;"), QStringLiteral("—"));
    text.replace(QStringLiteral("&ndash;"), QStringLiteral("–"));
    text.replace(QStringLiteral("&hellip;"), QStringLiteral("…"));
    text.replace(QStringLiteral("&ldquo;"), QStringLiteral("“"));
    text.replace(QStringLiteral("&rdquo;"), QStringLiteral("”"));
    text.replace(QStringLiteral("&lsquo;"), QStringLiteral("‘"));
    text.replace(QStringLiteral("&rsquo;"), QStringLiteral("’"));

    static const QRegularExpression hexEntity(QStringLiteral("&#x([0-9a-fA-F]+);"));
    QString decoded;
    qsizetype last = 0;
    auto itHex = hexEntity.globalMatch(text);
    while (itHex.hasNext()) {
        const auto m = itHex.next();
        decoded += text.mid(last, m.capturedStart() - last);
        bool ok = false;
        const uint cp = m.captured(1).toUInt(&ok, 16);
        if (ok && cp > 0 && cp <= 0x10FFFF) {
            const char32_t ch = static_cast<char32_t>(cp);
            decoded += QString::fromUcs4(&ch, 1);
        } else {
            decoded += m.captured(0);
        }
        last = m.capturedEnd();
    }
    decoded += text.mid(last);
    text = decoded;

    static const QRegularExpression decEntity(QStringLiteral("&#(\\d+);"));
    decoded.clear();
    last = 0;
    auto itDec = decEntity.globalMatch(text);
    while (itDec.hasNext()) {
        const auto m = itDec.next();
        decoded += text.mid(last, m.capturedStart() - last);
        bool ok = false;
        const uint cp = m.captured(1).toUInt(&ok, 10);
        if (ok && cp > 0 && cp <= 0x10FFFF) {
            const char32_t ch = static_cast<char32_t>(cp);
            decoded += QString::fromUcs4(&ch, 1);
        } else {
            decoded += m.captured(0);
        }
        last = m.capturedEnd();
    }
    decoded += text.mid(last);
    text = decoded;

    text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    text.replace(blankLinesRe, QStringLiteral("\n\n"));
    return text.trimmed();
}

QStringList MetadataService::buildSearchTitles(const QVariantMap &anime) {
    QStringList out;
    auto pushUnique = [&](const QString &raw) {
        const QString t = raw.trimmed();
        if (!t.isEmpty() && !out.contains(t, Qt::CaseInsensitive))
            out << t;
    };

    pushUnique(anime.value("titleRomaji").toString());
    pushUnique(anime.value("titleEnglish").toString());

    const QStringList synonyms = anime.value("synonyms").toStringList();
    for (const QString &s : synonyms) {
        if (isMostlyLatin(s))
            pushUnique(s);
    }

    if (out.isEmpty())
        pushUnique(anime.value("nativeTitle").toString());
    return out;
}

QStringList MetadataService::searchTitlesFor(const QVariantMap &anime) const {
    return buildSearchTitles(anime);
}

QVariantMap MetadataService::normalizeMedia(const QJsonObject &m, bool includeRelations) {
    const QJsonObject title = m.value("title").toObject();
    const QString romaji = title.value("romaji").toString();
    const QString english = title.value("english").toString();
    const QString nativeTitle = title.value("native").toString();

    const QJsonArray synArr = m.value("synonyms").toArray();
    QStringList synonyms;
    synonyms.reserve(qMin(synArr.size(), kMaxSynonyms));
    for (const auto &s : synArr) {
        if (synonyms.size() >= kMaxSynonyms)
            break;
        const QString text = s.toString().trimmed();
        if (!text.isEmpty())
            synonyms << text;
    }

    const QJsonArray genreArr = m.value("genres").toArray();
    QStringList genres;
    genres.reserve(qMin(genreArr.size(), kMaxGenres));
    for (const auto &g : genreArr) {
        if (genres.size() >= kMaxGenres)
            break;
        genres << g.toString();
    }

    const QJsonObject cover = m.value("coverImage").toObject();
    QString coverUrl = cover.value("large").toString();
    if (coverUrl.isEmpty())
        coverUrl = cover.value("extraLarge").toString();

    const QJsonObject next = m.value("nextAiringEpisode").toObject();
    const int nextEp = next.value("episode").toInt();
    const qint64 nextAiringAt = next.value("airingAt").toInteger();

    int episodes = m.value("episodes").toInt();
    if (episodes <= 0 && nextEp > 1)
        episodes = nextEp - 1;

    const QString synopsis = capSynopsis(stripHtml(m.value("description").toString()));
    const int id = m.value("id").toInt();

    QVariantMap out{
        {"id", id},
        {"anilistId", id},
        {"titleRomaji", romaji},
        {"titleEnglish", english},
        {"nativeTitle", nativeTitle},
        {"displayTitle", !romaji.isEmpty() ? romaji : english},
        {"synonyms", synonyms},
        {"coverUrl", coverUrl},
        {"coverLargeUrl", cover.value("extraLarge").toString()},
        {"bannerUrl", m.value("bannerImage").toString()},
        {"synopsis", synopsis},
        {"genres", genres},
        {"episodes", episodes},
        {"nextAiringEpisode", nextEp},
        {"nextAiringAt", static_cast<qreal>(nextAiringAt)},
        {"seasonYear", m.value("seasonYear").toInt()},
        {"season", m.value("season").toString()},
        {"status", m.value("status").toString()},
        {"format", m.value("format").toString()},
        {"averageScore", m.value("averageScore").toInt()},
        {"popularity", m.value("popularity").toInt()},
    };
    out["searchTitles"] = buildSearchTitles(out);
    if (includeRelations)
        out["related"] = normalizeRelations(m);
    return out;
}

void MetadataService::search(const QString &query) {
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        emit searchFinished({}, tr("Enter an anime title to search for."));
        return;
    }
    QJsonObject vars;
    vars["search"] = trimmed;
    vars["page"] = 1;
    sendRequest(RequestKind::Search, searchQuery(), vars);
}

void MetadataService::searchByGenre(const QString &genre, int perPage) {
    const QString trimmed = genre.trimmed();
    if (trimmed.isEmpty()) {
        emit searchFinished({}, tr("Enter a search query."));
        return;
    }
    QJsonObject vars;
    vars["genres"] = QJsonArray{trimmed};
    vars["perPage"] = qBound(1, perPage, 50);
    sendRequest(RequestKind::Search, genreQuery(), vars);
}

void MetadataService::searchByTag(const QString &tag, int perPage) {
    const QString trimmed = tag.trimmed();
    if (trimmed.isEmpty()) {
        emit searchFinished({}, tr("Enter a search query."));
        return;
    }
    QJsonObject vars;
    vars["tags"] = QJsonArray{trimmed};
    vars["perPage"] = qBound(1, perPage, 50);
    sendRequest(RequestKind::Search, tagQuery(), vars);
}

void MetadataService::fetchNewlyReleased(int perPage) {
    const QDate today = QDate::currentDate();
    const QDate since = today.addDays(-120);
    QJsonObject vars;
    vars["minStartDate"] = since.year() * 10000 + since.month() * 100 + since.day();
    vars["maxStartDate"] = today.year() * 10000 + today.month() * 100 + today.day();
    vars["perPage"] = qBound(1, perPage, 50);
    sendRequest(RequestKind::Search, newlyReleasedQuery(), vars);
}

void MetadataService::cancelSearch() {
    m_generations.insert(RequestKind::Search, m_generations.value(RequestKind::Search, 0) + 1);
    m_pending.remove(RequestKind::Search);
    if (QTimer *timer = m_retryTimers.value(RequestKind::Search))
        timer->stop();
    if (QNetworkReply *active = m_active.take(RequestKind::Search)) {
        active->disconnect(this);
        active->abort();
        active->deleteLater();
    }
}

void MetadataService::details(int anilistId) {
    if (anilistId <= 0) {
        emit detailsFetched({}, tr("Select an anime."));
        return;
    }
    QJsonObject vars;
    vars["id"] = anilistId;
    sendRequest(RequestKind::Details, detailsQuery(), vars);
}

void MetadataService::fetchTrending(int perPage) {
    QJsonObject vars;
    vars["perPage"] = qBound(1, perPage, 50);
    sendRequest(RequestKind::Trending, trendingQuery(), vars);
}

void MetadataService::fetchSeasonal(int perPage) {
    const QDate today = QDate::currentDate();
    QJsonObject vars;
    vars["season"] = currentSeasonName(today.month());
    vars["year"] = today.year();
    vars["perPage"] = qBound(1, perPage, 50);
    sendRequest(RequestKind::Seasonal, seasonalQuery(), vars);
}

void MetadataService::sendRequest(RequestKind kind, const QString &query, const QJsonObject &variables) {
    if (QNetworkReply *previous = m_active.take(kind)) {
        previous->disconnect(this);
        previous->abort();
        previous->deleteLater();
    }
    if (QTimer *timer = m_retryTimers.value(kind))
        timer->stop();

    PendingRequest req;
    req.query = query;
    req.variables = variables;
    req.retries = 0;
    req.generation = m_generations.value(kind, 0) + 1;
    m_generations.insert(kind, req.generation);
    m_pending.insert(kind, req);
    dispatchRequest(kind);
}

void MetadataService::dispatchRequest(RequestKind kind) {
    const PendingRequest pending = m_pending.value(kind);
    QJsonObject payload;
    payload["query"] = pending.query;
    payload["variables"] = pending.variables;

    QNetworkRequest request(QUrl(QString::fromLatin1(kGraphqlUrl)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", "Kagami/0.1 (Omarchy Linux)");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setTransferTimeout(kRequestTimeoutMs);

    const quint64 gen = pending.generation;
    QNetworkReply *reply = m_network.post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    m_active.insert(kind, reply);
    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
        if (received > kMaxResponseBytes || (total > 0 && total > kMaxResponseBytes))
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, kind, gen] { handleReply(reply, kind, gen); });
}

void MetadataService::emitFailure(RequestKind kind, const QString &message) {
    switch (kind) {
    case RequestKind::Search:
        emit searchFinished({}, message);
        break;
    case RequestKind::Details:
        emit detailsFetched({}, message);
        break;
    case RequestKind::Trending:
        emit trendingFetched({}, message);
        break;
    case RequestKind::Seasonal:
        emit seasonalFetched({}, message);
        break;
    }
}

void MetadataService::handleReply(QNetworkReply *reply, RequestKind kind, quint64 generation) {
    reply->deleteLater();
    if (m_generations.value(kind, 0) != generation)
        return;
    if (m_active.value(kind) == reply)
        m_active.remove(kind);

    const auto netErr = reply->error();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (netErr != QNetworkReply::NoError || statusCode != 200) {
        PendingRequest pending = m_pending.value(kind);
        const int retryAfterSec = (statusCode == 429) ? parseRetryAfterSeconds(reply) : 0;
        const bool waitTooLong = (statusCode == 429 && retryAfterSec > 5);
        if (!waitTooLong && isTransientError(netErr, statusCode) && pending.retries < kMaxRetries) {
            pending.retries += 1;
            m_pending.insert(kind, pending);
            int delayMs = (pending.retries == 1) ? 600 : 1500;
            if (retryAfterSec > 0)
                delayMs = qBound(500, qMin(retryAfterSec, 5) * 1000, 5000);
            QTimer *timer = m_retryTimers.value(kind);
            if (!timer) {
                timer = new QTimer(this);
                timer->setSingleShot(true);
                m_retryTimers.insert(kind, timer);
            }
            timer->disconnect(this);
            connect(timer, &QTimer::timeout, this, [this, kind, generation] {
                if (m_generations.value(kind, 0) == generation)
                    dispatchRequest(kind);
            });
            timer->start(delayMs);
            return;
        }

        m_pending.remove(kind);
        if (statusCode == 429) {
            emitFailure(kind, retryAfterSec > 0
                                  ? tr("AniList rate limit reached. Try again in %1s.").arg(retryAfterSec)
                                  : tr("AniList rate limit reached. Try again shortly."));
            return;
        }
        if (netErr == QNetworkReply::TimeoutError
            || netErr == QNetworkReply::OperationCanceledError) {
            emitFailure(kind, tr("AniList request timed out. Check your connection and retry."));
            return;
        }
        if (statusCode > 0 && statusCode != 200) {
            emitFailure(kind, tr("AniList returned HTTP %1.").arg(statusCode));
            return;
        }
        emitFailure(kind, tr("AniList request failed: %1").arg(reply->errorString()));
        return;
    }

    m_pending.remove(kind);
    QJsonDocument doc;
    {
        QByteArray raw = reply->read(kMaxResponseBytes + 1);
        if (raw.size() > kMaxResponseBytes) {
            emitFailure(kind, tr("Could not read the AniList response."));
            return;
        }
        doc = QJsonDocument::fromJson(raw);
    }
    if (!doc.isObject()) {
        emitFailure(kind, tr("Could not read the AniList response."));
        return;
    }

    const QJsonObject root = doc.object();
    if (root.value("errors").isArray()) {
        QStringList msgs;
        for (const auto &e : root.value("errors").toArray())
            msgs << e.toObject().value("message").toString();
        emitFailure(kind, tr("AniList error: %1").arg(msgs.join(", ")));
        return;
    }

    const QJsonObject dataObj = root.value("data").toObject();
    if (kind == RequestKind::Details) {
        if (!dataObj.value("Media").isObject()) {
            emitFailure(kind, tr("Unexpected AniList response shape."));
            return;
        }
        emit detailsFetched(normalizeMedia(dataObj.value("Media").toObject(), true), QString());
        return;
    }

    if (!dataObj.value("Page").isObject()) {
        emitFailure(kind, tr("Unexpected AniList response shape."));
        return;
    }

    const QJsonArray mediaArr = dataObj.value("Page").toObject().value("media").toArray();
    QVariantList results;
    results.reserve(qMin(mediaArr.size(), kMaxResultItems));
    for (const auto &v : mediaArr) {
        if (results.size() >= kMaxResultItems)
            break;
        if (v.isObject())
            results << normalizeMedia(v.toObject(), false);
    }

    if (kind == RequestKind::Search)
        emit searchFinished(results, QString());
    else if (kind == RequestKind::Trending)
        emit trendingFetched(results, QString());
    else if (kind == RequestKind::Seasonal)
        emit seasonalFetched(results, QString());
}
