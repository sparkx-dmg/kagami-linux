// Source adapter — Nyaa.si RSS release index.
#include "sourceadapter.h"

#include <QDomDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <cmath>
#include <iterator>

namespace {

const char *kNyaaHost = "nyaa.si";
const char *kNyaaRssUrl = "https://nyaa.si/";
const int kRequestTimeoutMs = 8000;
const int kMaxRetriesPerQuery = 1;
const int kMaxQueries = 4;
const int kMaxParallelQueries = 3;
const int kGracePeriodMs = 650;
const qint64 kPreconnectCooldownMs = 30 * 1000;
const int kMaxCacheEntries = 24;
const qint64 kCacheTtlMs = 5 * 60 * 1000;
const int kMaxReleasesKept = 36;
const qint64 kMaxRssBytes = 2LL * 1024 * 1024;
const char *kHtmlBlockedMarker = "__HTML_BLOCKED__";

const QStringList &defaultTrackers() {
    static const QStringList trackers{
        "http://nyaa.tracker.wf:7777/announce",
        "udp://open.stealth.si:80/announce",
        "udp://tracker.opentrackr.org:1337/announce",
        "udp://exodus.desync.com:6969/announce",
        "udp://tracker.torrent.eu.org:451/announce",
    };
    return trackers;
}

QString extractGroup(const QString &name) {
    static const QRegularExpression leading(R"(^\s*\[([^\]]+)\])");
    if (auto m = leading.match(name); m.hasMatch())
        return m.captured(1).trimmed();
    static const QRegularExpression paren(R"(^\s*\(([^)]+)\))");
    if (auto m = paren.match(name); m.hasMatch())
        return m.captured(1).trimmed();
    return {};
}

QString extractResolution(const QString &name) {
    static const QRegularExpression re(R"((2160|1440|1080|720|480|360)p)",
                                       QRegularExpression::CaseInsensitiveOption);
    if (auto m = re.match(name); m.hasMatch())
        return m.captured(1) + "p";
    return {};
}

const QRegularExpression &multiSeasonRegex() {
    // Matches multi-season packs ("Seasons 01-02", "Season 1-2", "Season 1~2", "S01-S02")
    // without falsely matching "Season 3 - 09" (season 3, episode 9).
    static const QRegularExpression re(
        R"(\b(?:seasons\s*0?\d{1,2}\s*[\-–~～]\s*(?:s\s*)?0?\d{1,2}|season\s*0?\d{1,2}(?:\s*[\-–~～]\s*s\s*0?\d{1,2}|\s*[~～]\s*0?\d{1,2}|[\-–]0?\d{1,2})|s\s*0?\d{1,2}\s*[\-–~～]\s*s\s*0?\d{1,2})\b)",
        QRegularExpression::CaseInsensitiveOption);
    return re;
}

int extractSeasonFromText(const QString &name) {
    // Do not treat multi-season packs (e.g. "Seasons 01-02") as a single season number.
    QString scrubbed = name;
    scrubbed.remove(multiSeasonRegex());

    static const QRegularExpression ordinal(
        R"(\b(\d{1,2})(?:st|nd|rd|th)\s+season\b)",
        QRegularExpression::CaseInsensitiveOption);
    if (auto m = ordinal.match(scrubbed); m.hasMatch()) {
        const int s = m.captured(1).toInt();
        if (s >= 1 && s <= 30)
            return s;
    }

    static const QRegularExpression seasonWord(
        R"(\bseason\s*0?(\d{1,2})\b)",
        QRegularExpression::CaseInsensitiveOption);
    if (auto m = seasonWord.match(scrubbed); m.hasMatch()) {
        const int s = m.captured(1).toInt();
        if (s >= 1 && s <= 30)
            return s;
    }

    // Matches S03E09, S2E05, S02, S3 (note: no \b required between Sxx and Eyy).
    static const QRegularExpression sCode(
        R"(\bs0?(\d{1,2})(?=\s*e\d{1,4}\b|\b))",
        QRegularExpression::CaseInsensitiveOption);
    if (auto m = sCode.match(scrubbed); m.hasMatch()) {
        const int s = m.captured(1).toInt();
        if (s >= 1 && s <= 30)
            return s;
    }
    return 0;
}

bool detectMultiSeasonBatch(const QString &name) {
    return multiSeasonRegex().match(name).hasMatch();
}

bool detectBatch(const QString &name) {
    static const QRegularExpression word(
        R"(\b(?:batch|complete|full\s+series)\b)",
        QRegularExpression::CaseInsensitiveOption);
    return word.match(name).hasMatch() || detectMultiSeasonBatch(name);
}

bool detectSpecialOrMovie(const QString &name) {
    static const QRegularExpression word(
        R"(\b(?:movie|film|ova|oad|ona|special|ncop|nced|trailer|pv|recap|picture\s+drama|mini\s+anime|chibi|ost|soundtrack)\b)",
        QRegularExpression::CaseInsensitiveOption);
    return word.match(name).hasMatch();
}

void detectAudioInfo(const QString &name, bool *hasSubOut, bool *hasDubOut,
                     bool *dualAudioOut, QString *audioLabelOut) {
    static const QRegularExpression dualRe(
        R"(\b(?:dual[\s\-_]?audio|multi[\s\-_]?audio|web[\-\s]?dl\s+dual|eng(?:lish)?\s*\+\s*(?:jpn|jap|japanese)|(?:jpn|jap|japanese)\s*\+\s*eng(?:lish)?|ja\s*\+\s*en|en\s*\+\s*ja)\b|[\(\[]dual[\)\]])",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression dubRe(
        R"(\b(?:eng(?:lish)?[\s\-_]?dub(?:bed)?|dubbed|dub)\b|[\(\[]dub[\)\]])",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression subRe(
        R"(\b(?:multi[\s\-_]?subs?|multiple\s+subtitles?|eng(?:lish)?[\s\-_]?subs?|subbed|subs|sub)\b|[\(\[]sub(?:s)?[\)\]])",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression engTagRe(
        R"([\(\[]eng(?:lish)?[\)\]])",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression otherLangTagRe(
        R"([\(\[](?:por[\-\s]?br|spa[\-\s]?la|spa|ara|fre|ger|ita|rus|ind|tha|vie|chi|zho|kor|pol|tur|dut|nld|jpn)[\)\]])",
        QRegularExpression::CaseInsensitiveOption);

    const bool hasDual = dualRe.match(name).hasMatch();
    const bool hasDubMarker = dubRe.match(name).hasMatch();
    const bool hasSubMarker = subRe.match(name).hasMatch();
    const bool hasEngOnlyTag = engTagRe.match(name).hasMatch()
                               && !hasSubMarker
                               && !otherLangTagRe.match(name).hasMatch();

    if (hasDual || (hasDubMarker && hasSubMarker)) {
        *hasSubOut = true;
        *hasDubOut = true;
        *dualAudioOut = true;
        *audioLabelOut = QStringLiteral("Dual Audio");
    } else if (hasDubMarker || hasEngOnlyTag) {
        *hasSubOut = false;
        *hasDubOut = true;
        *dualAudioOut = false;
        *audioLabelOut = QStringLiteral("Dub");
    } else {
        *hasSubOut = true;
        *hasDubOut = false;
        *dualAudioOut = false;
        *audioLabelOut = QStringLiteral("Sub");
    }
}

bool isYearRange(int a, int b) {
    return a >= 1900 && a <= 2100 && b >= 1900 && b <= 2100 && (b - a) <= 15;
}

bool isPrecededByNonEpisodeLabel(const QString &text, qsizetype startPos) {
    static const QRegularExpression labelRe(
        R"((?:\b(?:season|seasons|part|cour|vol|volume|movie|film|s)\s*\.?\s*)$)",
        QRegularExpression::CaseInsensitiveOption);
    const qsizetype lookback = qMax<qsizetype>(0, startPos - 16);
    const QString prefix = text.mid(lookback, startPos - lookback);
    return labelRe.match(prefix).hasMatch();
}

bool extractSingleEpisodeFromSegment(const QString &segment, int *epOut) {
    static const QRegularExpression resRe(R"(\b(?:2160|1440|1080|720|480|360)p\b)",
                                          QRegularExpression::CaseInsensitiveOption);
    QString cleaned = segment;
    cleaned.remove(resRe);
    cleaned = cleaned.trimmed();
    if (cleaned.isEmpty())
        return false;

    static const QRegularExpression labeled(
        R"((?:\bS\d{1,2}E|\bEP(?:ISODE)?\s*|\bE)(\d{1,4})(?:v\d+)?\b)",
        QRegularExpression::CaseInsensitiveOption);
    if (auto m = labeled.match(cleaned); m.hasMatch()) {
        const int ep = m.captured(1).toInt();
        if (ep > 0 && ep <= 3000) {
            *epOut = ep;
            return true;
        }
    }

    // Check dashed episodes (e.g. " - 09", " - 2026 - 09"); prefer the last non-year match.
    static const QRegularExpression dashed(R"(\s[\-–—]\s*(\d{1,4})(?:v\d+)?\b)");
    int lastNonYear = 0;
    int lastAny = 0;
    auto it = dashed.globalMatch(cleaned);
    while (it.hasNext()) {
        const auto m = it.next();
        const int ep = m.captured(1).toInt();
        if (ep <= 0 || ep > 3000)
            continue;
        if (isPrecededByNonEpisodeLabel(cleaned, m.capturedStart(1)))
            continue;
        lastAny = ep;
        if (!(ep >= 1950 && ep <= 2099))
            lastNonYear = ep;
    }
    if (lastNonYear > 0) {
        *epOut = lastNonYear;
        return true;
    }
    if (lastAny > 0 && lastAny < 1950) {
        *epOut = lastAny;
        return true;
    }

    static const QRegularExpression trailing(R"(\s(\d{1,4})(?:v\d+)?$)");
    if (auto m = trailing.match(cleaned); m.hasMatch()) {
        const int ep = m.captured(1).toInt();
        const bool isYear = (ep >= 1950 && ep <= 2099);
        if (ep > 0 && ep <= 3000 && !isYear
            && !isPrecededByNonEpisodeLabel(cleaned, m.capturedStart(1))) {
            *epOut = ep;
            return true;
        }
    }
    return false;
}

void extractEpisodeRange(const QString &name, int *startOut, int *endOut, bool *batchOut) {
    *startOut = 0;
    *endOut = 0;

    // Strip multi-season labels like "Seasons 01-02" before scanning episode ranges.
    QString rangeInput = name;
    rangeInput.remove(multiSeasonRegex());
    // Strip resolutions and codec specs so e.g. 720-1080 or x264-10bit never trigger.
    static const QRegularExpression resRe(R"(\b(?:2160|1440|1080|720|480|360)p\b)",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression dateRe(R"(\b\d{4}-\d{2}-\d{2}\b)");
    rangeInput.remove(resRe);
    rangeInput.remove(dateRe);

    // 1) Tilde ranges (01 ~ 12, 01~12) and tight hyphen/en-dash ranges (01-10, 1100-1104, 01-02v2).
    static const QRegularExpression tightOrTildeRange(
        R"((?:^|[\s\(\[eE])(\d{1,4})(?:v\d+)?(?:\s*[~～]\s*|[\-–])(\d{1,4})(?:v\d+)?(?:[\s\)\]\.]|$))");
    auto it = tightOrTildeRange.globalMatch(rangeInput);
    while (it.hasNext()) {
        const auto m = it.next();
        const int a = m.captured(1).toInt();
        const int b = m.captured(2).toInt();
        if (b <= a || a <= 0 || b > 3000)
            continue;
        if (isYearRange(a, b))
            continue;
        if (isPrecededByNonEpisodeLabel(rangeInput, m.capturedStart(1)))
            continue;
        *startOut = a;
        *endOut = b;
        *batchOut = true;
        return;
    }

    // 2) Spaced hyphen ranges only inside brackets/parens or after EP/dash (avoids "Season 3 - 09").
    static const QRegularExpression bracketedSpacedRange(
        R"((?:[\(\[]|\bEP(?:ISODE)?\s*|\s[\-–—]\s*)(\d{1,4})(?:v\d+)?\s+[\-–—]\s+(\d{1,4})(?:v\d+)?(?:[\)\]]|\s|$))",
        QRegularExpression::CaseInsensitiveOption);
    auto it2 = bracketedSpacedRange.globalMatch(rangeInput);
    while (it2.hasNext()) {
        const auto m = it2.next();
        const int a = m.captured(1).toInt();
        const int b = m.captured(2).toInt();
        if (b <= a || a <= 0 || b > 3000)
            continue;
        if (isYearRange(a, b))
            continue;
        if (isPrecededByNonEpisodeLabel(rangeInput, m.capturedStart(1)))
            continue;
        *startOut = a;
        *endOut = b;
        *batchOut = true;
        return;
    }

    static const QRegularExpression leadGroupRe(R"(^\s*\[[^\]]*\]\s*)");
    static const QRegularExpression extRe(R"(\.(?:mkv|mp4|avi|webm)$)",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression bracketRe(R"(\[[^\]]*\])");
    static const QRegularExpression parenRe(R"(\([^)]*\))");

    QString cleaned = name;
    cleaned.remove(leadGroupRe);
    cleaned.remove(extRe);
    cleaned.remove(bracketRe);
    cleaned.remove(parenRe);
    cleaned = cleaned.trimmed();

    // For dual-title releases separated by '|', inspect the primary segment first.
    const QStringList segments = cleaned.split('|', Qt::SkipEmptyParts);
    for (const QString &seg : segments) {
        if (extractSingleEpisodeFromSegment(seg, startOut))
            return;
    }
    extractSingleEpisodeFromSegment(cleaned, startOut);
}

QString normaliseTitle(const QString &title) {
    static const QRegularExpression aposRe(QStringLiteral("['’`´]"));
    static const QRegularExpression nonWordRe(QStringLiteral("[^\\p{L}\\p{N}\\s]"),
                                              QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression spacesRe(QStringLiteral("\\s+"));
    QString t = title.toLower();
    // Collapse straight/curly apostrophes before replacing punctuation with spaces
    // so "Journey's" and "Journeys" normalize identically.
    t.remove(aposRe);
    t.replace(nonWordRe, QStringLiteral(" "));
    t.replace(spacesRe, QStringLiteral(" "));
    return t.trimmed();
}

QString stripSeasonSuffix(const QString &title) {
    static const QRegularExpression ordSeasonRe(R"(\b\d{1,2}(?:st|nd|rd|th)\s+season\b)",
                                                QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression wordSeasonRe(R"(\b(?:season|s)\s*0?\d{1,2}\b)",
                                                 QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression spacesRe(R"(\s+)");
    QString t = title;
    t.remove(ordSeasonRe);
    t.remove(wordSeasonRe);
    t.replace(spacesRe, QStringLiteral(" "));
    return t.trimmed();
}

bool wantsSpecialOrMovie(const QStringList &titles) {
    for (const QString &t : titles) {
        if (detectSpecialOrMovie(t))
            return true;
    }
    return false;
}

bool queryContainsEpisode(const QString &query, int episode) {
    if (episode <= 0)
        return false;
    const QString epStr = QString::number(episode);
    const QRegularExpression re(
        QStringLiteral("(?:\\b0?%1\\b|e0?%1\\b|ep\\s*0?%1\\b)").arg(QRegularExpression::escape(epStr)),
        QRegularExpression::CaseInsensitiveOption);
    return re.match(query).hasMatch();
}

QByteArray sanitizeXmlBytes(const QByteArray &raw) {
    QByteArray out;
    out.reserve(raw.size());
    for (char ch : raw) {
        const auto b = static_cast<unsigned char>(ch);
        if (b < 0x20 && b != 0x09 && b != 0x0A && b != 0x0D)
            continue;
        out.append(ch);
    }
    return out;
}

bool isHtmlChallenge(const QByteArray &data) {
    const QByteArray head = data.left(1024).trimmed().toLower();
    if (head.startsWith("<!doctype html") || head.startsWith("<html"))
        return true;
    return head.contains("ddos-guard") || head.contains("checking your browser");
}

bool isTransientNetworkError(QNetworkReply::NetworkError err, int httpStatus) {
    if (httpStatus == 429 || httpStatus == 500 || httpStatus == 502
        || httpStatus == 503 || httpStatus == 504) {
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

int parseRetryAfterMs(QNetworkReply *reply, int defaultMs) {
    const QByteArray raw = reply->rawHeader("Retry-After").trimmed();
    bool ok = false;
    const int seconds = raw.toInt(&ok);
    if (ok && seconds > 0)
        return qBound(500, qMin(seconds, 5) * 1000, 5000);
    return defaultMs;
}

QString toggleSeasonSyntax(const QString &query) {
    static const QRegularExpression ordinal(
        R"(\b(\d{1,2})(?:st|nd|rd|th)\s+season\b)",
        QRegularExpression::CaseInsensitiveOption);
    if (auto m = ordinal.match(query); m.hasMatch()) {
        QString out = query;
        out.replace(m.capturedStart(), m.capturedLength(),
                    QStringLiteral("Season %1").arg(m.captured(1).toInt()));
        return out;
    }

    static const QRegularExpression word(
        R"(\bseason\s*0?(\d{1,2})\b)",
        QRegularExpression::CaseInsensitiveOption);
    if (auto m = word.match(query); m.hasMatch()) {
        const int n = m.captured(1).toInt();
        const QString suffix = (n % 100 >= 11 && n % 100 <= 13) ? QStringLiteral("th")
            : (n % 10 == 1) ? QStringLiteral("st")
            : (n % 10 == 2) ? QStringLiteral("nd")
            : (n % 10 == 3) ? QStringLiteral("rd")
                            : QStringLiteral("th");
        QString out = query;
        out.replace(m.capturedStart(), m.capturedLength(),
                    QStringLiteral("%1%2 Season").arg(n).arg(suffix));
        return out;
    }
    return {};
}

QString buildSxeQuery(const QString &title, int episode) {
    if (episode <= 0 || episode >= 100)
        return {};
    int season = extractSeasonFromText(title);
    if (season <= 0)
        season = 1;
    const QString base = SourceAdapter::sanitizeSearchQuery(stripSeasonSuffix(title));
    if (base.isEmpty())
        return {};
    return QStringLiteral("%1 S%2E%3")
        .arg(base)
        .arg(season, 2, 10, QChar('0'))
        .arg(episode, 2, 10, QChar('0'));
}

QString formatEpisodeSuffix(int episode, bool padTwo) {
    if (episode <= 0)
        return {};
    return padTwo ? QStringLiteral("%1").arg(episode, 2, 10, QChar('0'))
                  : QString::number(episode);
}

QString stripReleaseNoiseForFallback(const QString &fullTitle) {
    static const QRegularExpression leadGroupRe(R"(^\s*\[[^\]]*\]\s*)");
    static const QRegularExpression extRe(R"(\.(?:mkv|mp4|avi|webm)$)",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression resRe(R"(\b(?:2160|1440|1080|720|480|360)p\b)",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression codecRe(
        R"(\b(?:web[\-\s]?dl|webrip|bdrip|bluray|remux|hevc|avc|h\.?264|h\.?265|x264|x265|aac|flac|opus|multisub|multi[\-\s]?subs?|dual[\-\s]?audio|english\s+dub)\b)",
        QRegularExpression::CaseInsensitiveOption);
    QString s = fullTitle;
    s.remove(leadGroupRe);
    s.remove(extRe);
    s.remove(resRe);
    s.remove(codecRe);
    return s;
}

} // namespace

SourceAdapter::SourceAdapter(QObject *parent) : QObject(parent) {
    m_clock.start();
    m_finishGraceTimer.setSingleShot(true);
    m_finishGraceTimer.setInterval(kGracePeriodMs);
    connect(&m_finishGraceTimer, &QTimer::timeout, this, [this] {
        if (!m_loading || m_mergedByHash.isEmpty())
            return;
        abortInFlight();
        finishMerged();
    });
}

SourceAdapter::~SourceAdapter() {
    abortInFlight();
}

void SourceAdapter::preconnect() {
    const qint64 nowMs = m_clock.elapsed();
    if (m_lastPreconnectMs >= 0 && (nowMs - m_lastPreconnectMs) < kPreconnectCooldownMs)
        return;
    m_lastPreconnectMs = nowMs;
    m_network.connectToHostEncrypted(QString::fromLatin1(kNyaaHost), 443);
}

void SourceAdapter::setLoading(bool loading) {
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void SourceAdapter::setError(const QString &error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void SourceAdapter::abortInFlight() {
    ++m_generation;
    m_finishGraceTimer.stop();
    const QSet<QTimer *> timers = std::move(m_retryTimers);
    m_retryTimers.clear();
    for (QTimer *t : timers) {
        t->stop();
        t->disconnect(this);
        t->deleteLater();
    }
    const QHash<QNetworkReply *, InFlightRequest> active = std::move(m_inFlight);
    m_inFlight.clear();
    for (auto it = active.constBegin(); it != active.constEnd(); ++it) {
        QNetworkReply *reply = it.key();
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void SourceAdapter::cancel() {
    abortInFlight();
    m_pendingQueries.clear();
    m_originalTitles.clear();
    m_currentCacheKey.clear();
    m_mergedByHash.clear();
    m_nextQueryIndex = 0;
    setLoading(false);
}

QString SourceAdapter::makeCacheKey(const QStringList &titles, int episode,
                                    const QString &preferredResolution) {
    QStringList norm;
    norm.reserve(titles.size());
    for (const QString &t : titles)
        norm << t.trimmed().toLower();
    return QStringLiteral("%1|%2|%3").arg(norm.join(QChar('\x1f'))).arg(episode).arg(preferredResolution.trimmed().toLower());
}

void SourceAdapter::pruneCache(qint64 nowMs, bool evictForInsert) {
    for (auto it = m_cache.begin(); it != m_cache.end();) {
        if (nowMs - it.value().storedAtMs >= kCacheTtlMs)
            it = m_cache.erase(it);
        else
            ++it;
    }
    if (!evictForInsert)
        return;
    while (m_cache.size() >= kMaxCacheEntries) {
        auto oldest = m_cache.begin();
        for (auto it = std::next(oldest); it != m_cache.end(); ++it) {
            if (it.value().order < oldest.value().order)
                oldest = it;
        }
        m_cache.erase(oldest);
    }
}

bool SourceAdapter::lookupCache(const QString &key, QVariantList *outResults) {
    const qint64 nowMs = m_clock.elapsed();
    auto it = m_cache.find(key);
    if (it == m_cache.end()) {
        pruneCache(nowMs);
        return false;
    }
    if (nowMs - it.value().storedAtMs >= kCacheTtlMs) {
        m_cache.erase(it);
        return false;
    }
    it.value().order = ++m_cacheSeq;
    *outResults = it.value().results;
    return true;
}

void SourceAdapter::storeCache(const QString &key, const QVariantList &results) {
    if (key.isEmpty() || results.isEmpty())
        return;
    const qint64 nowMs = m_clock.elapsed();
    if (auto existing = m_cache.find(key); existing != m_cache.end()) {
        existing.value() = CacheEntry{results, nowMs, ++m_cacheSeq};
        return;
    }
    pruneCache(nowMs, true);
    m_cache.insert(key, CacheEntry{results, nowMs, ++m_cacheSeq});
}

QVariantList SourceAdapter::capReleases(QVariantList sorted) {
    if (sorted.size() <= kMaxReleasesKept)
        return sorted;

    QVariantList kept;
    kept.reserve(kMaxReleasesKept);
    QSet<int> used;
    used.reserve(kMaxReleasesKept);

    // Guarantee top Sub, Dub, and Dual-Audio candidates per resolution survive capping.
    QSet<QString> seenBuckets;
    for (int i = 0; i < sorted.size() && kept.size() < kMaxReleasesKept; ++i) {
        const QVariantMap m = sorted.at(i).toMap();
        const QString bucket = m.value("audioLabel").toString() + QLatin1Char('|')
                               + m.value("resolution").toString();
        if (!seenBuckets.contains(bucket)) {
            seenBuckets.insert(bucket);
            kept << sorted.at(i);
            used.insert(i);
        }
    }
    for (int i = 0; i < sorted.size() && kept.size() < kMaxReleasesKept; ++i) {
        if (!used.contains(i))
            kept << sorted.at(i);
    }
    return kept;
}

int SourceAdapter::extractExpectedSeason(const QStringList &titles) {
    for (const QString &t : titles) {
        const int s = extractSeasonFromText(t);
        if (s > 0)
            return s;
    }
    return 1;
}

int SourceAdapter::resolutionRank(const QString &resolution, const QString &preferred) {
    static const QStringList order{"2160p", "1440p", "1080p", "720p", "480p", "360p"};
    int prefIndex = order.indexOf(preferred);
    int resIndex = order.indexOf(resolution);
    if (prefIndex < 0)
        prefIndex = 2; // 1080p default
    if (resIndex < 0)
        return 999;
    return qAbs(resIndex - prefIndex);
}

void SourceAdapter::sortReleases(QVariantList &list, const QString &preferredResolution) {
    std::sort(list.begin(), list.end(),
              [&preferredResolution](const QVariant &a, const QVariant &b) {
                  const QVariantMap ma = a.toMap();
                  const QVariantMap mb = b.toMap();
                  // Always rank single-episode releases ahead of multi-episode batches.
                  const bool batchA = ma.value("isBatch").toBool();
                  const bool batchB = mb.value("isBatch").toBool();
                  if (batchA != batchB)
                      return !batchA;
                  const bool exactA = ma.value("confidence").toReal() >= 0.7;
                  const bool exactB = mb.value("confidence").toReal() >= 0.7;
                  if (exactA != exactB)
                      return exactA;
                  const int rankA = resolutionRank(ma.value("resolution").toString(), preferredResolution);
                  const int rankB = resolutionRank(mb.value("resolution").toString(), preferredResolution);
                  if (rankA != rankB)
                      return rankA < rankB;
                  if (ma.value("trusted").toBool() != mb.value("trusted").toBool())
                      return ma.value("trusted").toBool();
                  return ma.value("seeders").toInt() > mb.value("seeders").toInt();
              });
}

qint64 SourceAdapter::parseSizeBytes(const QString &text) {
    static const QRegularExpression re(R"(^\s*([0-9]+(?:\.[0-9]+)?)\s*([KMGT]?i?B)?\s*$)",
                                       QRegularExpression::CaseInsensitiveOption);
    auto m = re.match(text);
    if (!m.hasMatch())
        return 0;
    const double number = m.captured(1).toDouble();
    const QString unit = m.captured(2).toUpper();
    double factor = 1.0;
    if (unit == "KIB")
        factor = 1024.0;
    else if (unit == "MIB")
        factor = 1024.0 * 1024.0;
    else if (unit == "GIB")
        factor = 1024.0 * 1024.0 * 1024.0;
    else if (unit == "TIB")
        factor = 1024.0 * 1024.0 * 1024.0 * 1024.0;
    else if (unit == "KB")
        factor = 1000.0;
    else if (unit == "MB")
        factor = 1000.0 * 1000.0;
    else if (unit == "GB")
        factor = 1000.0 * 1000.0 * 1000.0;
    else if (unit == "TB")
        factor = 1000.0 * 1000.0 * 1000.0 * 1000.0;
    return static_cast<qint64>(std::llround(number * factor));
}

QString SourceAdapter::buildMagnetLink(const QString &infoHash, const QString &displayName) {
    const QString hash = infoHash.trimmed();
    if (hash.isEmpty())
        return {};
    QUrlQuery query;
    query.addQueryItem("xt", "urn:btih:" + hash);
    if (!displayName.isEmpty())
        query.addQueryItem("dn", displayName);
    for (const QString &tracker : defaultTrackers())
        query.addQueryItem("tr", tracker);
    return "magnet:?" + query.toString(QUrl::FullyEncoded);
}

QString SourceAdapter::sanitizeSearchQuery(const QString &raw) {
    static const QRegularExpression curlyAposRe(QStringLiteral("[’`´]"));
    static const QRegularExpression curlyQuoteRe(QStringLiteral("[“”]"));
    static const QRegularExpression typDashRe(QStringLiteral("[–—]"));
    static const QRegularExpression bracketsRe(QStringLiteral("[\\[\\]\\(\\)\\{\\}【】「」『』]"));
    static const QRegularExpression syntaxCharsRe(QStringLiteral("[:;/\\\\|!?~*^<>\"+=#]"));
    static const QRegularExpression leadHyphenRe(QStringLiteral("(^|\\s)-+"));
    static const QRegularExpression trailHyphenRe(QStringLiteral("-+(\\s|$)"));
    static const QRegularExpression leadAposRe(QStringLiteral("(^|\\s)'+"));
    static const QRegularExpression trailAposRe(QStringLiteral("'+(\\s|$)"));
    static const QRegularExpression spacesRe(QStringLiteral("\\s+"));

    QString q = raw;
    // Normalize curly quotes and typographic dashes.
    q.replace(curlyAposRe, QStringLiteral("'"));
    q.replace(curlyQuoteRe, QStringLiteral(" "));
    q.replace(typDashRe, QStringLiteral(" "));

    // Strip Nyaa syntax characters and brackets while preserving inner words (e.g. 【推しの子】).
    q.remove(bracketsRe);
    q.replace(syntaxCharsRe, QStringLiteral(" "));

    // Leading hyphens before words act as NOT exclusions in Nyaa search
    // (e.g. "-Ultra Romantic-" excludes "Ultra"), so strip non-intra-word hyphens.
    q.replace(leadHyphenRe, QStringLiteral("\\1 "));
    q.replace(trailHyphenRe, QStringLiteral(" \\1"));

    // Strip stray/trailing apostrophes (e.g. "Gintama'") while keeping "JoJo's".
    q.replace(leadAposRe, QStringLiteral("\\1 "));
    q.replace(trailAposRe, QStringLiteral(" \\1"));

    q.replace(spacesRe, QStringLiteral(" "));
    return q.trimmed();
}

QStringList SourceAdapter::buildSearchQueries(const QStringList &titles, int episode) {
    QStringList sanitized;
    for (const QString &t : titles) {
        const QString clean = sanitizeSearchQuery(t);
        if (!clean.isEmpty() && !sanitized.contains(clean, Qt::CaseInsensitive))
            sanitized << clean;
    }

    QStringList queries;
    auto pushQuery = [&](const QString &q) {
        const QString trimmed = q.trimmed();
        if (trimmed.isEmpty() || queries.size() >= kMaxQueries)
            return;
        if (!queries.contains(trimmed, Qt::CaseInsensitive))
            queries << trimmed;
    };

    const QString epPad = formatEpisodeSuffix(episode, true);
    const QString epPlain = formatEpisodeSuffix(episode, false);

    // 1) Primary sanitized title with zero-padded episode (hits SubsPlease/Erai-raws sub releases).
    if (!sanitized.isEmpty())
        pushQuery(epPad.isEmpty() ? sanitized.first() : (sanitized.first() + ' ' + epPad));

    // 2) SxxEyy variant (hits Yameii dub & VARYG/ToonsHub/Cytox dual-audio releases on Nyaa).
    for (const QString &t : sanitized) {
        const QString sxe = buildSxeQuery(t, episode);
        if (!sxe.isEmpty()) {
            pushQuery(sxe);
            break;
        }
    }

    // 3) Secondary sanitized title (alternate English/romaji name).
    if (sanitized.size() >= 2)
        pushQuery(epPad.isEmpty() ? sanitized.at(1) : (sanitized.at(1) + ' ' + epPad));

    // 4) Season-syntax alternate (e.g. "3rd Season" <-> "Season 3").
    for (const QString &t : sanitized) {
        const QString altSeason = toggleSeasonSyntax(t);
        if (!altSeason.isEmpty())
            pushQuery(epPad.isEmpty() ? altSeason : (altSeason + ' ' + epPad));
    }

    // 5) Third sanitized title (e.g. clean synonym).
    if (sanitized.size() >= 3)
        pushQuery(epPad.isEmpty() ? sanitized.at(2) : (sanitized.at(2) + ' ' + epPad));

    // 6) Unpadded single-digit episode fallback (catches releases missed by padded token search).
    if (!sanitized.isEmpty() && episode > 0 && episode < 10)
        pushQuery(sanitized.first() + ' ' + epPlain);

    return queries;
}

void SourceAdapter::search(const QStringList &titles, int episode,
                           const QString &preferredResolution) {
    QStringList cleanTitles;
    cleanTitles.reserve(titles.size());
    for (const QString &t : titles) {
        const QString trimmed = t.trimmed();
        if (!trimmed.isEmpty() && !cleanTitles.contains(trimmed, Qt::CaseInsensitive))
            cleanTitles << trimmed;
    }
    if (cleanTitles.isEmpty()) {
        setError(tr("No anime titles to search for."));
        emit releasesFound({}, m_error);
        return;
    }

    const QString prefRes = preferredResolution.isEmpty() ? QStringLiteral("1080p") : preferredResolution;
    const QString cacheKey = makeCacheKey(cleanTitles, episode, prefRes);

    abortInFlight();

    QVariantList cached;
    if (lookupCache(cacheKey, &cached)) {
        m_mergedByHash.clear();
        m_originalTitles.clear();
        m_currentCacheKey.clear();
        m_pendingQueries.clear();
        m_nextQueryIndex = 0;
        setLoading(false);
        setError(QString());
        emit releasesFound(cached, QString());
        return;
    }

    m_manualMode = false;
    m_originalTitles = cleanTitles;
    m_pendingQueries = buildSearchQueries(cleanTitles, episode);
    if (m_pendingQueries.isEmpty()) {
        setError(tr("No anime titles to search for."));
        emit releasesFound({}, m_error);
        return;
    }

    m_currentCacheKey = cacheKey;
    m_nextQueryIndex = 0;
    m_pendingEpisode = episode;
    m_pendingPreferredResolution = prefRes;
    m_mergedByHash.clear();
    m_lastError.clear();
    setLoading(true);
    setError(QString());

    // Fan out the top queries concurrently over HTTP/2 so Sub + Dub/Dual-Audio
    // resolve in ~1 round-trip instead of 4 sequential round-trips.
    const int initialBatch = qMin(kMaxParallelQueries, static_cast<int>(m_pendingQueries.size()));
    for (int i = 0; i < initialBatch; ++i)
        launchQuery(m_pendingQueries.at(m_nextQueryIndex++), 0);
}

void SourceAdapter::searchManual(const QString &rawQuery, int episode,
                                 const QString &preferredResolution) {
    const QString trimmed = rawQuery.trimmed();
    if (trimmed.isEmpty()) {
        setError(tr("Enter a search query."));
        emit releasesFound({}, m_error);
        return;
    }

    abortInFlight();

    QString query = trimmed;
    if (episode > 0 && !queryContainsEpisode(trimmed, episode))
        query += ' ' + formatEpisodeSuffix(episode, true);

    m_manualMode = true;
    m_currentCacheKey.clear();
    m_originalTitles = QStringList{trimmed};
    m_pendingQueries = QStringList{query};
    m_nextQueryIndex = 1;
    m_pendingEpisode = episode;
    m_pendingPreferredResolution = preferredResolution.isEmpty() ? QStringLiteral("1080p") : preferredResolution;
    m_mergedByHash.clear();
    m_lastError.clear();
    setLoading(true);
    setError(QString());
    launchQuery(query, 0);
}

bool SourceAdapter::hasPreferredSubResult() const {
    for (auto it = m_mergedByHash.constBegin(); it != m_mergedByHash.constEnd(); ++it) {
        const QVariantMap &m = it.value();
        if (m.value("isBatch").toBool())
            continue;
        if (m.value("confidence").toReal() < 0.7)
            continue;
        if (m.value("hasSub").toBool()
            && resolutionRank(m.value("resolution").toString(), m_pendingPreferredResolution) == 0
            && m.value("seeders").toInt() >= 1) {
            return true;
        }
    }
    return false;
}

bool SourceAdapter::hasStrongResults() const {
    if (m_manualMode || m_mergedByHash.isEmpty())
        return false;
    bool hasPreferredSub = false;
    bool hasStrongDub = false;
    for (auto it = m_mergedByHash.constBegin(); it != m_mergedByHash.constEnd(); ++it) {
        const QVariantMap &m = it.value();
        if (m.value("isBatch").toBool())
            continue;
        if (m.value("confidence").toReal() < 0.7)
            continue;
        if (m.value("hasSub").toBool()
            && resolutionRank(m.value("resolution").toString(), m_pendingPreferredResolution) == 0
            && m.value("seeders").toInt() >= 10) {
            hasPreferredSub = true;
        }
        if (m.value("hasDub").toBool() && m.value("seeders").toInt() >= 1)
            hasStrongDub = true;
    }
    return hasPreferredSub && hasStrongDub;
}

void SourceAdapter::finishMerged() {
    const QString cacheKey = m_currentCacheKey;
    const bool manual = m_manualMode;
    m_finishGraceTimer.stop();
    m_pendingQueries.clear();
    m_originalTitles.clear();
    m_currentCacheKey.clear();
    m_nextQueryIndex = 0;
    setLoading(false);
    if (m_mergedByHash.isEmpty() && !m_lastError.isEmpty()) {
        m_mergedByHash.clear();
        setError(m_lastError);
        emit releasesFound({}, m_lastError);
        return;
    }
    QVariantList results;
    results.reserve(m_mergedByHash.size());
    for (auto it = m_mergedByHash.begin(); it != m_mergedByHash.end(); ++it)
        results << std::move(it.value());
    m_mergedByHash.clear();
    m_mergedByHash.squeeze();
    sortReleases(results, m_pendingPreferredResolution);
    results = capReleases(std::move(results));
    if (!manual && !results.isEmpty())
        storeCache(cacheKey, results);
    emit releasesFound(results, QString());
}

void SourceAdapter::scheduleRetry(const QString &query, int retries, int delayMs) {
    const quint64 generation = m_generation;
    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    m_retryTimers.insert(timer);
    connect(timer, &QTimer::timeout, this, [this, timer, query, retries, generation] {
        m_retryTimers.remove(timer);
        timer->deleteLater();
        if (generation != m_generation || !m_loading)
            return;
        launchQuery(query, retries);
    });
    timer->start(delayMs);
}

void SourceAdapter::maybeFinishOrWait() {
    if (hasStrongResults()) {
        abortInFlight();
        finishMerged();
        return;
    }
    if (m_inFlight.isEmpty() && m_retryTimers.isEmpty()) {
        if (m_mergedByHash.isEmpty() && m_nextQueryIndex < m_pendingQueries.size()) {
            launchQuery(m_pendingQueries.at(m_nextQueryIndex++), 0);
            return;
        }
        finishMerged();
        return;
    }
    // Once preferred-resolution Sub results have arrived, give companion Dub/alt
    // queries a short grace window so one slow alias never blocks the sheet.
    if (!m_manualMode && hasPreferredSubResult() && !m_finishGraceTimer.isActive())
        m_finishGraceTimer.start();
}

void SourceAdapter::launchQuery(const QString &query, int retries) {
    QUrlQuery items;
    items.addQueryItem("page", "rss");
    items.addQueryItem("q", query);
    items.addQueryItem("c", "1_2");

    QUrl url(QString::fromLatin1(kNyaaRssUrl));
    url.setQuery(items.toString(QUrl::FullyEncoded), QUrl::StrictMode);

    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Kagami/0.1 (Omarchy Linux)");
    request.setRawHeader("Accept", "application/rss+xml, application/xml, text/xml;q=0.9, */*;q=0.8");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);
    request.setTransferTimeout(kRequestTimeoutMs);

    const quint64 generation = m_generation;
    QNetworkReply *reply = m_network.get(request);
    m_inFlight.insert(reply, InFlightRequest{query, retries});
    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
        if (received > kMaxRssBytes || (total > 0 && total > kMaxRssBytes))
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, generation] { handleReply(reply, generation); });
}

void SourceAdapter::handleReply(QNetworkReply *reply, quint64 generation) {
    reply->deleteLater();
    if (generation != m_generation)
        return;
    const auto inFlightIt = m_inFlight.find(reply);
    if (inFlightIt == m_inFlight.end())
        return;
    const InFlightRequest req = inFlightIt.value();
    m_inFlight.erase(inFlightIt);

    const auto netErr = reply->error();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (netErr != QNetworkReply::NoError || statusCode != 200) {
        if (isTransientNetworkError(netErr, statusCode) && req.retries < kMaxRetriesPerQuery) {
            const int defaultBackoff = 400;
            const int delayMs = (statusCode == 429)
                                    ? parseRetryAfterMs(reply, defaultBackoff)
                                    : defaultBackoff;
            scheduleRetry(req.query, req.retries + 1, delayMs);
            return;
        }

        if (statusCode == 429) {
            m_lastError = tr("Nyaa.si rate limit reached. Try again shortly.");
        } else if (statusCode == 403) {
            m_lastError = tr("Nyaa.si temporarily blocked the request. Try again shortly.");
        } else if (netErr == QNetworkReply::TimeoutError
                   || netErr == QNetworkReply::OperationCanceledError) {
            m_lastError = tr("Nyaa.si request timed out. Check your connection and retry.");
        } else if (statusCode > 0 && statusCode != 200) {
            m_lastError = tr("Nyaa.si returned HTTP %1.").arg(statusCode);
        } else {
            m_lastError = tr("Nyaa.si request failed: %1").arg(reply->errorString());
        }
        maybeFinishOrWait();
        return;
    }

    QVariantList results;
    QString parseError;
    {
        QByteArray payload = reply->read(kMaxRssBytes + 1);
        if (payload.size() > kMaxRssBytes) {
            m_lastError = tr("Could not parse the Nyaa.si feed.");
            maybeFinishOrWait();
            return;
        }
        results = parseRssFeedImpl(
            payload, m_originalTitles, m_pendingEpisode,
            m_pendingPreferredResolution, m_manualMode, &parseError);
    }
    if (!parseError.isEmpty()) {
        if (parseError == QLatin1String(kHtmlBlockedMarker)) {
            m_lastError = tr("Nyaa.si temporarily blocked the request. Try again shortly.");
            if (m_mergedByHash.isEmpty()) {
                abortInFlight();
                finishMerged();
                return;
            }
        } else {
            m_lastError = tr("Could not parse the Nyaa.si feed.");
        }
        maybeFinishOrWait();
        return;
    }

    for (const auto &v : results) {
        const QVariantMap m = v.toMap();
        const QString hash = m.value("infoHash").toString().toUpper();
        if (hash.isEmpty())
            continue;
        const auto existing = m_mergedByHash.constFind(hash);
        if (existing == m_mergedByHash.constEnd()
            || m.value("confidence").toReal() > existing.value().value("confidence").toReal()
            || (qFuzzyCompare(m.value("confidence").toReal(), existing.value().value("confidence").toReal())
                && m.value("seeders").toInt() > existing.value().value("seeders").toInt())) {
            m_mergedByHash.insert(hash, m);
        }
    }
    maybeFinishOrWait();
}

QVariantList SourceAdapter::parseRssFeed(const QByteArray &xml, const QStringList &titles,
                                         int episode, const QString &preferredResolution,
                                         QString *errorOut) {
    return parseRssFeedImpl(xml, titles, episode, preferredResolution, false, errorOut);
}

QVariantList SourceAdapter::parseRssFeedManual(const QByteArray &xml, const QString &rawQuery,
                                               int episode, const QString &preferredResolution,
                                               QString *errorOut) {
    return parseRssFeedImpl(xml, QStringList{rawQuery}, episode, preferredResolution, true, errorOut);
}

QVariantList SourceAdapter::parseRssFeedImpl(const QByteArray &xml, const QStringList &titles,
                                             int episode, const QString &preferredResolution,
                                             bool manualMode, QString *errorOut) {
    if (isHtmlChallenge(xml)) {
        if (errorOut)
            *errorOut = QString::fromLatin1(kHtmlBlockedMarker);
        return {};
    }

    QDomDocument doc;
    {
        const QByteArray cleanXml = sanitizeXmlBytes(xml);
        const auto parseResult = doc.setContent(cleanXml, QDomDocument::ParseOption::UseNamespaceProcessing);
        if (!parseResult) {
            if (errorOut)
                *errorOut = parseResult.errorMessage;
            return {};
        }
    }

    const int expectedSeason = extractExpectedSeason(titles);
    const bool allowSpecial = wantsSpecialOrMovie(titles);
    QStringList normBaseTitles;
    if (expectedSeason > 1) {
        normBaseTitles.reserve(titles.size());
        for (const QString &t : titles) {
            const QString base = normaliseTitle(stripSeasonSuffix(t));
            if (!base.isEmpty() && !normBaseTitles.contains(base))
                normBaseTitles << base;
        }
    }

    const QDomNodeList items = doc.elementsByTagName("item");
    QVariantList filtered;
    filtered.reserve(qMin(items.size(), kMaxReleasesKept));
    for (int i = 0; i < items.size(); ++i) {
        const QDomElement item = items.at(i).toElement();
        if (item.isNull())
            continue;
        Release r = parseItem(item);
        if (r.infoHash.isEmpty() || r.seeders <= 0)
            continue;

        if (!manualMode) {
            // Reject movies, OVAs, OADs, and specials when searching a regular episode.
            if (episode > 0 && r.isSpecialOrMovie && !allowSpecial)
                continue;
            // Reject explicit wrong seasons (e.g. S02E05 when searching Season 1).
            if (r.hasExplicitSeason && r.season != expectedSeason)
                continue;
            // When searching Season 2+, reject bare unlabelled base titles (which are Season 1).
            if (expectedSeason > 1 && !r.hasExplicitSeason) {
                const QString normRel = normaliseTitle(r.animeTitle);
                if (normBaseTitles.contains(normRel))
                    continue;
            }
            // Match single episode or range containing the requested episode.
            if (episode > 0) {
                if (r.episodeEnd > r.episode) {
                    if (episode < r.episode || episode > r.episodeEnd)
                        continue;
                } else if (r.episode > 0 && r.episode != episode) {
                    continue;
                } else if (r.episode == 0) {
                    // Only permit unnumbered entries for movies/specials queried as episode 1.
                    if (!(allowSpecial && episode == 1 && !r.isBatch))
                        continue;
                }
            }
        }

        r.confidence = scoreMatch(r, titles, episode);
        if (!manualMode && r.confidence < 0.25)
            continue;

        filtered << QVariantMap{
            {"title", r.title},
            {"group", r.group},
            {"animeTitle", r.animeTitle},
            {"season", r.season},
            {"episode", r.episode},
            {"episodeEnd", r.episodeEnd},
            {"isBatch", r.isBatch},
            {"resolution", r.resolution},
            {"sizeText", r.sizeText},
            {"size", static_cast<qreal>(r.size)},
            {"seeders", r.seeders},
            {"leechers", r.leechers},
            {"trusted", r.trusted},
            {"hasSub", r.hasSub},
            {"hasDub", r.hasDub},
            {"dualAudio", r.dualAudio},
            {"audioLabel", r.audioLabel},
            {"infoHash", r.infoHash},
            {"magnetLink", r.magnetLink},
            {"confidence", r.confidence},
        };
    }

    sortReleases(filtered, preferredResolution);
    return capReleases(std::move(filtered));
}

SourceAdapter::Release SourceAdapter::parseItem(const QDomElement &item) {
    Release r;
    r.title = item.firstChildElement("title").text().trimmed();
    if (r.title.isEmpty())
        return r;

    auto findText = [&](const QString &prefixed, const QString &local) -> QString {
        QDomElement el = item.firstChildElement(prefixed);
        if (el.isNull())
            el = item.firstChildElement(local);
        if (!el.isNull())
            return el.text().trimmed();
        for (QDomNode child = item.firstChild(); !child.isNull(); child = child.nextSibling()) {
            const QDomElement e = child.toElement();
            if (!e.isNull() && (e.localName() == local || e.tagName() == prefixed))
                return e.text().trimmed();
        }
        return {};
    };

    r.seeders = findText("nyaa:seeders", "seeders").toInt();
    r.leechers = findText("nyaa:leechers", "leechers").toInt();
    r.sizeText = findText("nyaa:size", "size");
    r.size = parseSizeBytes(r.sizeText);
    r.infoHash = findText("nyaa:infoHash", "infoHash").toUpper();
    const QString trusted = findText("nyaa:trusted", "trusted").toLower();
    r.trusted = (trusted == "yes" || trusted == "1" || trusted == "true");
    r.magnetLink = buildMagnetLink(r.infoHash, r.title);

    const Release parsed = parseReleaseName(r.title);
    r.group = parsed.group;
    r.animeTitle = parsed.animeTitle;
    r.season = parsed.season;
    r.hasExplicitSeason = parsed.hasExplicitSeason;
    r.episode = parsed.episode;
    r.episodeEnd = parsed.episodeEnd;
    r.isBatch = parsed.isBatch;
    r.isSpecialOrMovie = parsed.isSpecialOrMovie;
    r.hasSub = parsed.hasSub;
    r.hasDub = parsed.hasDub;
    r.dualAudio = parsed.dualAudio;
    r.audioLabel = parsed.audioLabel;
    r.resolution = parsed.resolution;
    return r;
}

SourceAdapter::Release SourceAdapter::parseReleaseName(const QString &name) {
    Release r;
    r.title = name;
    r.group = extractGroup(name);
    r.resolution = extractResolution(name);
    r.isBatch = detectBatch(name);
    r.isSpecialOrMovie = detectSpecialOrMovie(name);
    detectAudioInfo(name, &r.hasSub, &r.hasDub, &r.dualAudio, &r.audioLabel);
    extractEpisodeRange(name, &r.episode, &r.episodeEnd, &r.isBatch);
    const int season = extractSeasonFromText(name);
    r.hasExplicitSeason = (season > 0);
    r.season = season > 0 ? season : 1;

    static const QRegularExpression leadGroupRe(R"(^\s*\[[^\]]*\]\s*)");
    static const QRegularExpression extRe(R"(\.(?:mkv|mp4|avi|webm)$)",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression bracketRe(R"(\[[^\]]*\])");
    static const QRegularExpression parenRe(R"(\([^)]*\))");
    static const QRegularExpression pipeTailRe(R"(\|.*$)");
    static const QRegularExpression dashEpTailRe(R"(\s[\-–—]\s*\d{1,4}(?:v\d+)?\b.*$)");
    static const QRegularExpression rangeTailRe(R"(\s\d{1,4}\s*[\-–~]\s*\d{1,4}.*$)");
    static const QRegularExpression sxeTailRe(R"(\bS\d{1,2}E\d{1,4}.*$)",
                                              QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression resRe(R"(\b(?:2160|1440|1080|720|480|360)p\b)",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression trailEpRe(R"(\s\d{1,4}(?:v\d+)?$)");
    static const QRegularExpression trailDashRe(R"([\-–—]\s*$)");

    QString title = name;
    title.remove(leadGroupRe);
    title.remove(extRe);
    title.remove(bracketRe);
    title.remove(parenRe);
    title.remove(pipeTailRe);
    title.remove(dashEpTailRe);
    title.remove(rangeTailRe);
    title.remove(sxeTailRe);
    title.remove(resRe);
    title.remove(trailEpRe);
    title.remove(trailDashRe);
    r.animeTitle = title.trimmed();
    return r;
}

qreal SourceAdapter::scoreMatch(const Release &release, const QStringList &titles, int episode) {
    const QString normRelease = normaliseTitle(release.animeTitle);
    const QString normFullFallback = normaliseTitle(stripReleaseNoiseForFallback(release.title));
    qreal best = 0;

    for (const QString &t : titles) {
        const QString normTitle = normaliseTitle(t);
        if (normTitle.isEmpty())
            continue;
        if (!normRelease.isEmpty()) {
            if (normRelease == normTitle
                || normRelease.contains(normTitle)
                || normTitle.contains(normRelease)) {
                best = qMax(best, 0.8);
                continue;
            }
            const QStringList rWords = normRelease.split(' ', Qt::SkipEmptyParts);
            const QStringList tWords = normTitle.split(' ', Qt::SkipEmptyParts);
            int common = 0;
            for (const auto &w : tWords) {
                if (w.size() >= 2 && rWords.contains(w))
                    ++common;
            }
            if (!tWords.isEmpty())
                best = qMax(best, 0.65 * common / tWords.size());
        }

        // Catch dual-title releases like "English Title S03E09 (Romaji Title 3rd Season)".
        if (best < 0.7 && !normFullFallback.isEmpty() && normFullFallback.contains(normTitle))
            best = qMax(best, 0.72);
    }

    if (episode > 0) {
        if (release.episode == episode && release.episodeEnd == 0)
            best = qMin(1.0, best + 0.2);
        else if (release.episodeEnd > release.episode
                 && episode >= release.episode && episode <= release.episodeEnd)
            best = qMin(1.0, best + 0.05);
        else if (release.episode > 0 && release.episode != episode)
            best *= 0.2;
    }

    if (release.isBatch)
        best *= 0.85;
    return qMin(1.0, best);
}
