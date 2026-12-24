// Database — SQLite local library, metadata cache, history, downloads, settings.
#include "database.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace {

bool execPrepared(QSqlQuery &query, const QString &what) {
    if (!query.exec()) {
        qWarning() << "Database:" << what << "failed:" << query.lastError().text();
        return false;
    }
    return true;
}

} // namespace

Database::Database(QObject *parent) : QObject(parent) {
    m_connectionName = QString("kagami_db_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    m_db = QSqlDatabase::addDatabase("QSQLITE", m_connectionName);
}

Database::~Database() {
    close();
    // Drop our handle before removeDatabase so Qt sees zero active references.
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connectionName);
}

bool Database::execRaw(const QString &sql) const {
    if (!m_db.isOpen())
        return false;
    QSqlQuery q(m_db);
    if (!q.exec(sql)) {
        qWarning() << "Database:" << sql.left(64) << "failed:" << q.lastError().text();
        return false;
    }
    return true;
}

bool Database::open(const QString &path) {
    close();
    m_path = path;
    QFileInfo info(path);
    if (!info.dir().exists())
        QDir().mkpath(info.absolutePath());

    m_db.setDatabaseName(path);
    if (!m_db.open()) {
        qWarning() << "Database: cannot open" << path << m_db.lastError().text();
        return false;
    }
    execRaw("PRAGMA foreign_keys = ON");
    execRaw("PRAGMA journal_mode = WAL");
    execRaw("PRAGMA synchronous = NORMAL");
    execRaw("PRAGMA busy_timeout = 5000");
    execRaw("PRAGMA cache_size = -2000");
    execRaw("PRAGMA wal_autocheckpoint = 100");
    execRaw("PRAGMA journal_size_limit = 4194304");
    execRaw("PRAGMA temp_store = MEMORY");
    execRaw("PRAGMA mmap_size = 0");
    return createTables() && migrate();
}

void Database::close() {
    if (m_db.isOpen()) {
        execRaw("PRAGMA optimize");
        execRaw("PRAGMA shrink_memory");
        m_db.close();
    }
}

void Database::shrinkMemory() {
    if (!m_db.isOpen())
        return;
    execRaw("PRAGMA wal_checkpoint(PASSIVE)");
    execRaw("PRAGMA shrink_memory");
}

bool Database::createTables() {
    return execRaw(
               "CREATE TABLE IF NOT EXISTS anime ("
               "anilist_id INTEGER PRIMARY KEY,"
               "title_romaji TEXT, title_english TEXT, native_title TEXT,"
               "synonyms TEXT, cover_url TEXT, cover_path TEXT, banner_url TEXT,"
               "synopsis TEXT, genres TEXT, season_year INTEGER DEFAULT 0,"
               "episode_count INTEGER DEFAULT 0, average_score INTEGER DEFAULT 0,"
               "popularity INTEGER DEFAULT 0, in_library INTEGER DEFAULT 0,"
               "updated_at TEXT)")
        && execRaw(
               "CREATE TABLE IF NOT EXISTS episode ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT,"
               "anime_id INTEGER NOT NULL, number INTEGER NOT NULL, title TEXT,"
               "UNIQUE(anime_id, number),"
               "FOREIGN KEY(anime_id) REFERENCES anime(anilist_id) ON DELETE CASCADE)")
        && execRaw(
               "CREATE TABLE IF NOT EXISTS file ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT,"
               "episode_id INTEGER NOT NULL, info_hash TEXT UNIQUE, file_index INTEGER DEFAULT 0,"
               "path TEXT, state TEXT, bytes_done INTEGER DEFAULT 0, bytes_total INTEGER DEFAULT 0,"
               "FOREIGN KEY(episode_id) REFERENCES episode(id) ON DELETE CASCADE)")
        && execRaw(
               "CREATE TABLE IF NOT EXISTS watch_progress ("
               "episode_id INTEGER PRIMARY KEY, position_ms INTEGER DEFAULT 0,"
               "duration_ms INTEGER DEFAULT 0, watched INTEGER DEFAULT 0,"
               "updated_at TEXT,"
               "FOREIGN KEY(episode_id) REFERENCES episode(id) ON DELETE CASCADE)")
        && execRaw(
               "CREATE TABLE IF NOT EXISTS search_history ("
               "query TEXT PRIMARY KEY, updated_at TEXT)")
        && execRaw(
               "CREATE TABLE IF NOT EXISTS feed_cache ("
               "key TEXT PRIMARY KEY, payload TEXT, updated_at TEXT)")
        && execRaw(
               "CREATE TABLE IF NOT EXISTS settings ("
               "key TEXT PRIMARY KEY, value TEXT)")
        && execRaw("CREATE INDEX IF NOT EXISTS idx_episode_anime ON episode(anime_id)")
        && execRaw("CREATE INDEX IF NOT EXISTS idx_file_episode ON file(episode_id)");
}

bool Database::hasColumn(const QString &table, const QString &column) const {
    QSqlQuery q(m_db);
    if (!q.exec(QString("PRAGMA table_info(%1)").arg(table)))
        return false;
    while (q.next()) {
        if (q.value(1).toString() == column)
            return true;
    }
    return false;
}

bool Database::migrate() {
    bool ok = true;
    if (!hasColumn("anime", "banner_url"))
        ok = ok && execRaw("ALTER TABLE anime ADD COLUMN banner_url TEXT");
    if (!hasColumn("anime", "average_score"))
        ok = ok && execRaw("ALTER TABLE anime ADD COLUMN average_score INTEGER DEFAULT 0");
    if (!hasColumn("anime", "popularity"))
        ok = ok && execRaw("ALTER TABLE anime ADD COLUMN popularity INTEGER DEFAULT 0");
    if (!hasColumn("anime", "in_library"))
        ok = ok && execRaw("ALTER TABLE anime ADD COLUMN in_library INTEGER DEFAULT 0");
    return ok;
}

Database::Anime Database::readAnime(QSqlQuery &q) const {
    Anime a;
    a.anilistId = q.value(0).toInt();
    a.titleRomaji = q.value(1).toString();
    a.titleEnglish = q.value(2).toString();
    a.nativeTitle = q.value(3).toString();
    a.synonyms = q.value(4).toString().split("||", Qt::SkipEmptyParts);
    a.coverUrl = q.value(5).toString();
    a.coverPath = q.value(6).toString();
    a.bannerUrl = q.value(7).toString();
    a.synopsis = q.value(8).toString();
    a.genres = q.value(9).toString().split("||", Qt::SkipEmptyParts);
    a.seasonYear = q.value(10).toInt();
    a.episodeCount = q.value(11).toInt();
    a.averageScore = q.value(12).toInt();
    a.popularity = q.value(13).toInt();
    a.inLibrary = q.value(14).toInt() != 0;
    a.updatedAt = q.value(15).toString();
    return a;
}

bool Database::upsertAnime(const Anime &anime, bool preserveLibraryFlag) {
    if (!m_db.isOpen() || anime.anilistId <= 0)
        return false;
    QSqlQuery q(m_db);
    const QString libraryUpdate = preserveLibraryFlag ? "anime.in_library" : ":inLibrary";
    q.prepare(QString(
        "INSERT INTO anime (anilist_id, title_romaji, title_english, native_title,"
        " synonyms, cover_url, cover_path, banner_url, synopsis, genres, season_year,"
        " episode_count, average_score, popularity, in_library, updated_at)"
        " VALUES (:id, :romaji, :english, :native, :synonyms, :coverUrl,"
        " :coverPath, :bannerUrl, :synopsis, :genres, :seasonYear,"
        " :episodeCount, :averageScore, :popularity, :inLibrary, :updated)"
        " ON CONFLICT(anilist_id) DO UPDATE SET"
        " title_romaji = excluded.title_romaji,"
        " title_english = excluded.title_english,"
        " native_title = excluded.native_title,"
        " synonyms = excluded.synonyms,"
        " cover_url = excluded.cover_url,"
        " cover_path = CASE WHEN excluded.cover_path != '' THEN excluded.cover_path ELSE anime.cover_path END,"
        " banner_url = excluded.banner_url,"
        " synopsis = excluded.synopsis,"
        " genres = excluded.genres,"
        " season_year = excluded.season_year,"
        " episode_count = excluded.episode_count,"
        " average_score = excluded.average_score,"
        " popularity = excluded.popularity,"
        " in_library = %1,"
        " updated_at = excluded.updated_at")
                  .arg(libraryUpdate));
    q.bindValue(":id", anime.anilistId);
    q.bindValue(":romaji", anime.titleRomaji);
    q.bindValue(":english", anime.titleEnglish);
    q.bindValue(":native", anime.nativeTitle);
    q.bindValue(":synonyms", anime.synonyms.join("||"));
    q.bindValue(":coverUrl", anime.coverUrl);
    q.bindValue(":coverPath", anime.coverPath);
    q.bindValue(":bannerUrl", anime.bannerUrl);
    q.bindValue(":synopsis", anime.synopsis);
    q.bindValue(":genres", anime.genres.join("||"));
    q.bindValue(":seasonYear", anime.seasonYear);
    q.bindValue(":episodeCount", anime.episodeCount);
    q.bindValue(":averageScore", anime.averageScore);
    q.bindValue(":popularity", anime.popularity);
    q.bindValue(":inLibrary", anime.inLibrary ? 1 : 0);
    q.bindValue(":updated", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    if (!execPrepared(q, "upsert anime"))
        return false;
    return true;
}

bool Database::setInLibrary(int anilistId, bool saved) {
    if (!m_db.isOpen() || anilistId <= 0)
        return false;
    QSqlQuery q(m_db);
    q.prepare("UPDATE anime SET in_library = :saved, updated_at = :updated WHERE anilist_id = :id");
    q.bindValue(":saved", saved ? 1 : 0);
    q.bindValue(":updated", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    q.bindValue(":id", anilistId);
    if (!execPrepared(q, "set in library"))
        return false;
    return q.numRowsAffected() > 0;
}

QVector<Database::Anime> Database::allAnime() const {
    QVector<Anime> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT anilist_id, title_romaji, title_english, native_title, synonyms,"
        " cover_url, cover_path, banner_url, synopsis, genres, season_year,"
        " episode_count, average_score, popularity, in_library, updated_at"
        " FROM anime ORDER BY COALESCE(NULLIF(title_romaji, ''), title_english)");
    if (!execPrepared(q, "all anime"))
        return out;
    while (q.next())
        out << readAnime(q);
    q.finish();
    return out;
}

QVector<Database::Anime> Database::libraryAnime() const {
    QVector<Anime> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT anilist_id, title_romaji, title_english, native_title, synonyms,"
        " cover_url, cover_path, banner_url, synopsis, genres, season_year,"
        " episode_count, average_score, popularity, in_library, updated_at"
        " FROM anime WHERE in_library = 1 ORDER BY updated_at DESC");
    if (!execPrepared(q, "library anime"))
        return out;
    while (q.next())
        out << readAnime(q);
    q.finish();
    return out;
}

Database::Anime Database::animeByAnilistId(int anilistId) const {
    Anime a;
    if (!m_db.isOpen() || anilistId <= 0)
        return a;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT anilist_id, title_romaji, title_english, native_title, synonyms,"
        " cover_url, cover_path, banner_url, synopsis, genres, season_year,"
        " episode_count, average_score, popularity, in_library, updated_at"
        " FROM anime WHERE anilist_id = :id");
    q.bindValue(":id", anilistId);
    if (!execPrepared(q, "anime by anilist id") || !q.next())
        return a;
    return readAnime(q);
}

bool Database::saveFeedCache(const QString &key, const QString &json) {
    if (!m_db.isOpen() || key.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare(
        "INSERT INTO feed_cache (key, payload, updated_at) VALUES (:key, :payload, :updated)"
        " ON CONFLICT(key) DO UPDATE SET payload = excluded.payload, updated_at = excluded.updated_at");
    q.bindValue(":key", key);
    q.bindValue(":payload", json);
    q.bindValue(":updated", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    return execPrepared(q, "save feed cache");
}

QString Database::loadFeedCache(const QString &key) const {
    if (!m_db.isOpen() || key.isEmpty())
        return {};
    QSqlQuery q(m_db);
    q.prepare("SELECT payload FROM feed_cache WHERE key = :key");
    q.bindValue(":key", key);
    if (!execPrepared(q, "load feed cache") || !q.next()) {
        q.finish();
        return {};
    }
    const QString payload = q.value(0).toString();
    q.finish();
    return payload;
}

bool Database::upsertEpisode(Episode &ep) {
    if (!m_db.isOpen() || ep.animeId <= 0 || ep.number <= 0)
        return false;
    QSqlQuery q(m_db);
    q.prepare(
        "INSERT INTO episode (anime_id, number, title) VALUES (:anime, :number, :title)"
        " ON CONFLICT(anime_id, number) DO UPDATE SET title = excluded.title");
    q.bindValue(":anime", ep.animeId);
    q.bindValue(":number", ep.number);
    q.bindValue(":title", ep.title);
    if (!execPrepared(q, "upsert episode"))
        return false;
    QSqlQuery idq(m_db);
    idq.prepare("SELECT id FROM episode WHERE anime_id = :anime AND number = :number");
    idq.bindValue(":anime", ep.animeId);
    idq.bindValue(":number", ep.number);
    if (execPrepared(idq, "episode id lookup") && idq.next())
        ep.id = idq.value(0).toInt();
    return ep.id > 0;
}

bool Database::ensureEpisodes(int animeId, int count, const QString &titleTemplate) {
    if (!m_db.isOpen() || animeId <= 0 || count <= 0)
        return false;
    QSqlQuery existingQ(m_db);
    existingQ.prepare("SELECT number FROM episode WHERE anime_id = :aid");
    existingQ.bindValue(":aid", animeId);
    QSet<int> existing;
    if (execPrepared(existingQ, "existing episodes")) {
        while (existingQ.next())
            existing.insert(existingQ.value(0).toInt());
    }
    existingQ.finish();
    bool needInsert = false;
    for (int i = 1; i <= count; ++i) {
        if (!existing.contains(i)) {
            needInsert = true;
            break;
        }
    }
    if (!needInsert)
        return true;

    const bool inTx = m_db.transaction();
    QSqlQuery q(m_db);
    q.prepare("INSERT OR IGNORE INTO episode (anime_id, number, title) VALUES (:anime, :number, :title)");
    for (int i = 1; i <= count; ++i) {
        if (existing.contains(i))
            continue;
        q.bindValue(":anime", animeId);
        q.bindValue(":number", i);
        q.bindValue(":title", titleTemplate.arg(i));
        if (!q.exec()) {
            qWarning() << "Database: ensureEpisodes failed:" << q.lastError().text();
            q.finish();
            if (inTx)
                m_db.rollback();
            return false;
        }
    }
    q.finish();
    return inTx ? m_db.commit() : true;
}

QHash<int, Database::Progress> Database::progressForAnime(int animeId) const {
    QHash<int, Progress> out;
    if (!m_db.isOpen() || animeId <= 0)
        return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT wp.episode_id, wp.position_ms, wp.duration_ms, wp.watched, wp.updated_at"
              " FROM watch_progress wp"
              " JOIN episode e ON e.id = wp.episode_id"
              " WHERE e.anime_id = :aid");
    q.bindValue(":aid", animeId);
    if (!execPrepared(q, "progress for anime"))
        return out;
    while (q.next()) {
        Progress p;
        p.episodeId = q.value(0).toInt();
        p.positionMs = q.value(1).toLongLong();
        p.durationMs = q.value(2).toLongLong();
        p.watched = q.value(3).toInt() != 0;
        p.updatedAt = q.value(4).toString();
        out.insert(p.episodeId, p);
    }
    q.finish();
    return out;
}

QHash<int, QVector<Database::File>> Database::filesForAnime(int animeId) const {
    QHash<int, QVector<File>> out;
    if (!m_db.isOpen() || animeId <= 0)
        return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT f.id, f.episode_id, f.info_hash, f.file_index, f.path, f.state, f.bytes_done, f.bytes_total"
              " FROM file f"
              " JOIN episode e ON e.id = f.episode_id"
              " WHERE e.anime_id = :aid ORDER BY f.id");
    q.bindValue(":aid", animeId);
    if (!execPrepared(q, "files for anime"))
        return out;
    while (q.next()) {
        File f;
        f.id = q.value(0).toInt();
        f.episodeId = q.value(1).toInt();
        f.infoHash = q.value(2).toString();
        f.fileIndex = q.value(3).toInt();
        f.path = q.value(4).toString();
        f.state = q.value(5).toString();
        f.bytesDone = q.value(6).toLongLong();
        f.bytesTotal = q.value(7).toLongLong();
        out[f.episodeId].append(f);
    }
    q.finish();
    return out;
}

QVector<Database::Episode> Database::episodesForAnime(int animeId) const {
    QVector<Episode> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT id, anime_id, number, title FROM episode WHERE anime_id = :aid ORDER BY number");
    q.bindValue(":aid", animeId);
    if (!execPrepared(q, "episodes for anime"))
        return out;
    while (q.next()) {
        Episode e;
        e.id = q.value(0).toInt();
        e.animeId = q.value(1).toInt();
        e.number = q.value(2).toInt();
        e.title = q.value(3).toString();
        out << e;
    }
    q.finish();
    return out;
}

Database::Episode Database::episodeById(int id) const {
    Episode e;
    if (!m_db.isOpen())
        return e;
    QSqlQuery q(m_db);
    q.prepare("SELECT id, anime_id, number, title FROM episode WHERE id = :id");
    q.bindValue(":id", id);
    if (!execPrepared(q, "episode by id") || !q.next())
        return e;
    e.id = q.value(0).toInt();
    e.animeId = q.value(1).toInt();
    e.number = q.value(2).toInt();
    e.title = q.value(3).toString();
    return e;
}

bool Database::upsertFile(File &file) {
    if (!m_db.isOpen() || file.episodeId <= 0)
        return false;
    QSqlQuery q(m_db);
    if (file.infoHash.isEmpty()) {
        q.prepare(
            "INSERT INTO file (episode_id, info_hash, file_index, path, state, bytes_done, bytes_total)"
            " VALUES (:ep, :hash, :idx, :path, :state, :done, :total)");
    } else {
        q.prepare(
            "INSERT INTO file (episode_id, info_hash, file_index, path, state, bytes_done, bytes_total)"
            " VALUES (:ep, :hash, :idx, :path, :state, :done, :total)"
            " ON CONFLICT(info_hash) DO UPDATE SET"
            " episode_id = excluded.episode_id, file_index = excluded.file_index,"
            " path = excluded.path, state = excluded.state,"
            " bytes_done = excluded.bytes_done, bytes_total = excluded.bytes_total");
    }
    q.bindValue(":ep", file.episodeId);
    q.bindValue(":hash", file.infoHash);
    q.bindValue(":idx", file.fileIndex);
    q.bindValue(":path", file.path);
    q.bindValue(":state", file.state);
    q.bindValue(":done", file.bytesDone);
    q.bindValue(":total", file.bytesTotal);
    if (!execPrepared(q, "upsert file"))
        return false;
    if (file.id == 0) {
        if (!file.infoHash.isEmpty()) {
            QSqlQuery idq(m_db);
            idq.prepare("SELECT id FROM file WHERE info_hash = :hash");
            idq.bindValue(":hash", file.infoHash);
            if (execPrepared(idq, "file id lookup") && idq.next())
                file.id = idq.value(0).toInt();
        } else {
            file.id = q.lastInsertId().toInt();
        }
    }
    return true;
}

QVector<Database::File> Database::allFiles() const {
    QVector<File> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT id, episode_id, info_hash, file_index, path, state, bytes_done, bytes_total"
              " FROM file ORDER BY id DESC");
    if (!execPrepared(q, "all files"))
        return out;
    while (q.next()) {
        File f;
        f.id = q.value(0).toInt();
        f.episodeId = q.value(1).toInt();
        f.infoHash = q.value(2).toString();
        f.fileIndex = q.value(3).toInt();
        f.path = q.value(4).toString();
        f.state = q.value(5).toString();
        f.bytesDone = q.value(6).toLongLong();
        f.bytesTotal = q.value(7).toLongLong();
        out << f;
    }
    return out;
}

Database::File Database::fileByInfoHash(const QString &infoHash) const {
    File f;
    if (!m_db.isOpen() || infoHash.isEmpty())
        return f;
    QSqlQuery q(m_db);
    q.prepare("SELECT id, episode_id, info_hash, file_index, path, state, bytes_done, bytes_total"
              " FROM file WHERE info_hash = :hash LIMIT 1");
    q.bindValue(":hash", infoHash);
    if (!execPrepared(q, "file by info hash") || !q.next())
        return f;
    f.id = q.value(0).toInt();
    f.episodeId = q.value(1).toInt();
    f.infoHash = q.value(2).toString();
    f.fileIndex = q.value(3).toInt();
    f.path = q.value(4).toString();
    f.state = q.value(5).toString();
    f.bytesDone = q.value(6).toLongLong();
    f.bytesTotal = q.value(7).toLongLong();
    return f;
}

bool Database::updateFileState(const QString &infoHash, const QString &state,
                               qint64 bytesDone, qint64 bytesTotal) {
    if (!m_db.isOpen() || infoHash.isEmpty())
        return false;
    QSqlQuery q(m_db);
    QString sql = "UPDATE file SET state = :state";
    if (bytesDone >= 0)
        sql += ", bytes_done = :done";
    if (bytesTotal >= 0)
        sql += ", bytes_total = :total";
    sql += " WHERE info_hash = :hash";
    q.prepare(sql);
    q.bindValue(":state", state);
    q.bindValue(":hash", infoHash);
    if (bytesDone >= 0)
        q.bindValue(":done", bytesDone);
    if (bytesTotal >= 0)
        q.bindValue(":total", bytesTotal);
    return execPrepared(q, "update file state");
}

bool Database::removeFileByInfoHash(const QString &infoHash) {
    if (!m_db.isOpen() || infoHash.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM file WHERE info_hash = :hash");
    q.bindValue(":hash", infoHash);
    return execPrepared(q, "remove file by info hash");
}

bool Database::upsertProgress(const Progress &p) {
    if (!m_db.isOpen() || p.episodeId <= 0)
        return false;
    QSqlQuery q(m_db);
    q.prepare(
        "INSERT INTO watch_progress (episode_id, position_ms, duration_ms, watched, updated_at)"
        " VALUES (:ep, :pos, :dur, :watched, :updated)"
        " ON CONFLICT(episode_id) DO UPDATE SET"
        " position_ms = excluded.position_ms, duration_ms = excluded.duration_ms,"
        " watched = excluded.watched, updated_at = excluded.updated_at");
    q.bindValue(":ep", p.episodeId);
    q.bindValue(":pos", p.positionMs);
    q.bindValue(":dur", p.durationMs);
    q.bindValue(":watched", p.watched ? 1 : 0);
    q.bindValue(":updated", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    return execPrepared(q, "upsert progress");
}

Database::Progress Database::progressForEpisode(int episodeId) const {
    Progress p;
    p.episodeId = episodeId;
    if (!m_db.isOpen() || episodeId <= 0)
        return p;
    QSqlQuery q(m_db);
    q.prepare("SELECT position_ms, duration_ms, watched, updated_at"
              " FROM watch_progress WHERE episode_id = :ep");
    q.bindValue(":ep", episodeId);
    if (!execPrepared(q, "progress for episode") || !q.next())
        return p;
    p.positionMs = q.value(0).toLongLong();
    p.durationMs = q.value(1).toLongLong();
    p.watched = q.value(2).toInt() != 0;
    p.updatedAt = q.value(3).toString();
    return p;
}

bool Database::markWatched(int episodeId, bool watched) {
    Progress p = progressForEpisode(episodeId);
    p.episodeId = episodeId;
    p.watched = watched;
    if (watched && p.durationMs > 0)
        p.positionMs = p.durationMs;
    else if (!watched && p.durationMs > 0 && p.positionMs >= static_cast<qint64>(p.durationMs * 0.9))
        p.positionMs = 0;
    return upsertProgress(p);
}

bool Database::removeProgress(int episodeId) {
    if (!m_db.isOpen())
        return false;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM watch_progress WHERE episode_id = :ep");
    q.bindValue(":ep", episodeId);
    return execPrepared(q, "remove progress");
}

QVector<Database::HistoryEntry> Database::continueWatching(int limit) const {
    QVector<HistoryEntry> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT wp.episode_id, e.anime_id, a.title_romaji, a.title_english, a.cover_url,"
        " e.number, e.title, wp.position_ms, wp.duration_ms, wp.watched, wp.updated_at"
        " FROM watch_progress wp"
        " JOIN episode e ON e.id = wp.episode_id"
        " JOIN anime a ON a.anilist_id = e.anime_id"
        " WHERE wp.watched = 0 AND wp.position_ms > 0"
        " ORDER BY wp.updated_at DESC, wp.rowid DESC"
        " LIMIT :limit");
    q.bindValue(":limit", limit);
    if (!execPrepared(q, "continue watching"))
        return out;
    while (q.next()) {
        HistoryEntry h;
        h.episodeId = q.value(0).toInt();
        h.animeId = q.value(1).toInt();
        h.titleRomaji = q.value(2).toString();
        h.titleEnglish = q.value(3).toString();
        h.coverUrl = q.value(4).toString();
        h.episodeNumber = q.value(5).toInt();
        h.episodeTitle = q.value(6).toString();
        h.positionMs = q.value(7).toLongLong();
        h.durationMs = q.value(8).toLongLong();
        h.watched = q.value(9).toInt() != 0;
        h.updatedAt = q.value(10).toString();
        out << h;
    }
    q.finish();
    return out;
}

QVector<Database::HistoryEntry> Database::watchHistory(int limit) const {
    QVector<HistoryEntry> out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT wp.episode_id, e.anime_id, a.title_romaji, a.title_english, a.cover_url,"
        " e.number, e.title, wp.position_ms, wp.duration_ms, wp.watched, wp.updated_at"
        " FROM watch_progress wp"
        " JOIN episode e ON e.id = wp.episode_id"
        " JOIN anime a ON a.anilist_id = e.anime_id"
        " ORDER BY wp.updated_at DESC, wp.rowid DESC"
        " LIMIT :limit");
    q.bindValue(":limit", limit);
    if (!execPrepared(q, "watch history"))
        return out;
    while (q.next()) {
        HistoryEntry h;
        h.episodeId = q.value(0).toInt();
        h.animeId = q.value(1).toInt();
        h.titleRomaji = q.value(2).toString();
        h.titleEnglish = q.value(3).toString();
        h.coverUrl = q.value(4).toString();
        h.episodeNumber = q.value(5).toInt();
        h.episodeTitle = q.value(6).toString();
        h.positionMs = q.value(7).toLongLong();
        h.durationMs = q.value(8).toLongLong();
        h.watched = q.value(9).toInt() != 0;
        h.updatedAt = q.value(10).toString();
        out << h;
    }
    q.finish();
    return out;
}

bool Database::addSearchQuery(const QString &query) {
    const QString trimmed = query.trimmed();
    if (!m_db.isOpen() || trimmed.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare(
        "INSERT INTO search_history (query, updated_at) VALUES (:q, :updated)"
        " ON CONFLICT(query) DO UPDATE SET updated_at = excluded.updated_at");
    q.bindValue(":q", trimmed);
    q.bindValue(":updated", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    return execPrepared(q, "add search query");
}

QStringList Database::recentSearches(int limit) const {
    QStringList out;
    if (!m_db.isOpen())
        return out;
    QSqlQuery q(m_db);
    q.prepare("SELECT query FROM search_history ORDER BY updated_at DESC, rowid DESC LIMIT :limit");
    q.bindValue(":limit", limit);
    if (!execPrepared(q, "recent searches"))
        return out;
    while (q.next())
        out << q.value(0).toString();
    return out;
}

bool Database::clearSearchHistory() {
    return execRaw("DELETE FROM search_history");
}

bool Database::setSetting(const QString &key, const QString &value) {
    if (!m_db.isOpen() || key.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare(
        "INSERT INTO settings (key, value) VALUES (:k, :v)"
        " ON CONFLICT(key) DO UPDATE SET value = excluded.value");
    q.bindValue(":k", key);
    q.bindValue(":v", value);
    return execPrepared(q, "set setting");
}

QString Database::setting(const QString &key, const QString &fallback) const {
    if (!m_db.isOpen() || key.isEmpty())
        return fallback;
    QSqlQuery q(m_db);
    q.prepare("SELECT value FROM settings WHERE key = :k");
    q.bindValue(":k", key);
    if (!execPrepared(q, "read setting") || !q.next())
        return fallback;
    return q.value(0).toString();
}
