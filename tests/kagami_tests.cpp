#include <clocale>
#include <functional>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "database.h"
#include "imagecache.h"
#include "metadata.h"
#include "mpvitem.h"
#include "playerengine.h"
#include "sourceadapter.h"
#include "streamserver.h"
#include "theme.h"
#include "torrentengine.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

QQuickItem *item(QQuickItem *from, const QString &name) {
    if (!from)
        return nullptr;
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                   + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

QVariantMap sampleAnime(int id, const QString &romaji, const QString &english, int episodes = 12) {
    return QVariantMap{
        {"id", id},
        {"anilistId", id},
        {"titleRomaji", romaji},
        {"titleEnglish", english},
        {"nativeTitle", QStringLiteral("葬送のフリーレン")},
        {"synonyms", QStringList{"Frieren"}},
        {"coverUrl", QString()},
        {"bannerUrl", QString()},
        {"synopsis", QStringLiteral("An elf mage travels north after the hero party's quest.")},
        {"genres", QStringList{"Adventure", "Drama", "Fantasy"}},
        {"episodes", episodes},
        {"seasonYear", 2023},
        {"averageScore", 91},
        {"popularity", 500000},
        {"format", QStringLiteral("TV")},
    };
}

} // namespace

class AnimeTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        std::setlocale(LC_NUMERIC, "C");
        QQuickStyle::setStyle("Material");
        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
        qmlRegisterType<MpvItem>("Kagami", 1, 0, "MpvItem");
    }

    // ---- Database ----

    void databasePersistsLibraryHistoryAndSettings() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("kagami.db");

        {
            Database db;
            QVERIFY(db.open(dbPath));
            QVERIFY(db.isOpen());

            Database::Anime a;
            a.anilistId = 154587;
            a.titleRomaji = "Sousou no Frieren";
            a.titleEnglish = "Frieren: Beyond Journey's End";
            a.genres = {"Adventure", "Fantasy"};
            a.episodeCount = 28;
            a.seasonYear = 2023;
            a.averageScore = 91;
            a.inLibrary = false;
            QVERIFY(db.upsertAnime(a, true));

            // Caching must not add an item to the saved library.
            QCOMPARE(db.allAnime().size(), 1);
            QCOMPARE(db.libraryAnime().size(), 0);
            QVERIFY(db.setInLibrary(154587, true));
            QCOMPARE(db.libraryAnime().size(), 1);

            // Re-upserting metadata preserves in_library.
            a.averageScore = 92;
            a.inLibrary = false;
            QVERIFY(db.upsertAnime(a, true));
            QVERIFY(db.animeByAnilistId(154587).inLibrary);
            QCOMPARE(db.animeByAnilistId(154587).averageScore, 92);

            // Upserting the same episode twice is idempotent and yields the same id.
            Database::Episode ep1;
            ep1.animeId = 154587;
            ep1.number = 1;
            ep1.title = "Episode 1";
            QVERIFY(db.upsertEpisode(ep1));
            const int firstId = ep1.id;
            QVERIFY(firstId > 0);
            ep1.id = 0;
            ep1.title = "Episode 1 Updated";
            QVERIFY(db.upsertEpisode(ep1));
            QCOMPARE(ep1.id, firstId);

            Database::Progress p;
            p.episodeId = ep1.id;
            p.positionMs = 300000;
            p.durationMs = 1440000;
            p.watched = false;
            QVERIFY(db.upsertProgress(p));
            QCOMPARE(db.continueWatching().size(), 1);
            QCOMPARE(db.watchHistory().size(), 1);

            QVERIFY(db.markWatched(ep1.id, true));
            QCOMPARE(db.continueWatching().size(), 0);
            QCOMPARE(db.watchHistory().size(), 1);
            QVERIFY(db.watchHistory().first().watched);

            QVERIFY(db.addSearchQuery("Frieren"));
            QVERIFY(db.addSearchQuery("Cowboy Bebop"));
            QCOMPARE(db.recentSearches().first(), QString("Cowboy Bebop"));

            QVERIFY(db.setSetting("preferred_quality", "720p"));
            QCOMPARE(db.setting("preferred_quality"), QString("720p"));
        }

        // Reopen to confirm on-disk persistence.
        Database db2;
        QVERIFY(db2.open(dbPath));
        QCOMPARE(db2.libraryAnime().size(), 1);
        QCOMPARE(db2.watchHistory().size(), 1);
        QCOMPARE(db2.setting("preferred_quality"), QString("720p"));
    }

    // ---- Metadata & SourceAdapter ----

    void metadataHelpers() {
        QCOMPARE(MetadataService::stripHtml("<p>Hello <i>world</i>.<br>Line 2 &amp; more &#x2014; &ldquo;hi&rdquo;.</p>"),
                 QStringLiteral("Hello world.\nLine 2 & more — “hi”."));
        // Verify all 12 months map cleanly (including month 12 == FALL).
        QCOMPARE(MetadataService::currentSeasonName(1), QString("WINTER"));
        QCOMPARE(MetadataService::currentSeasonName(2), QString("WINTER"));
        QCOMPARE(MetadataService::currentSeasonName(3), QString("WINTER"));
        QCOMPARE(MetadataService::currentSeasonName(4), QString("SPRING"));
        QCOMPARE(MetadataService::currentSeasonName(5), QString("SPRING"));
        QCOMPARE(MetadataService::currentSeasonName(6), QString("SPRING"));
        QCOMPARE(MetadataService::currentSeasonName(7), QString("SUMMER"));
        QCOMPARE(MetadataService::currentSeasonName(8), QString("SUMMER"));
        QCOMPARE(MetadataService::currentSeasonName(9), QString("SUMMER"));
        QCOMPARE(MetadataService::currentSeasonName(10), QString("FALL"));
        QCOMPARE(MetadataService::currentSeasonName(11), QString("FALL"));
        QCOMPARE(MetadataService::currentSeasonName(12), QString("FALL"));

        const QStringList searchTitles = MetadataService::buildSearchTitles(QVariantMap{
            {"titleRomaji", QStringLiteral("Kusuriya no Hitorigoto 3rd Season")},
            {"titleEnglish", QStringLiteral("The Apothecary Diaries Season 3")},
            {"nativeTitle", QStringLiteral("薬屋のひとりごと")},
            {"synonyms", QStringList{QStringLiteral("The Apothecary Diaries"), QStringLiteral("薬屋")}},
        });
        QVERIFY(searchTitles.contains(QStringLiteral("Kusuriya no Hitorigoto 3rd Season")));
        QVERIFY(searchTitles.contains(QStringLiteral("The Apothecary Diaries Season 3")));
    }

    void databaseEnsureEpisodesFastAndIdempotent() {
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath("onepiece.db")));

        Database::Anime a;
        a.anilistId = 21;
        a.titleRomaji = "ONE PIECE";
        a.titleEnglish = "One Piece";
        a.episodeCount = 1180;
        QVERIFY(db.upsertAnime(a, true));

        QElapsedTimer timer;
        timer.start();
        QVERIFY(db.ensureEpisodes(21, 1180, QStringLiteral("Episode %1")));
        const qint64 elapsedMs = timer.elapsed();
        QVERIFY2(elapsedMs < 2000, qPrintable(QString("ensureEpisodes(1180) took %1 ms").arg(elapsedMs)));

        const auto firstPass = db.episodesForAnime(21);
        QCOMPARE(firstPass.size(), 1180);
        QCOMPARE(firstPass.first().number, 1);
        QCOMPARE(firstPass.at(499).number, 500);
        QCOMPARE(firstPass.last().number, 1180);

        const int id1 = firstPass.first().id;
        const int id1180 = firstPass.last().id;
        QVERIFY(db.ensureEpisodes(21, 1180, QStringLiteral("Episode %1")));
        const auto secondPass = db.episodesForAnime(21);
        QCOMPARE(secondPass.size(), 1180);
        QCOMPARE(secondPass.first().id, id1);
        QCOMPARE(secondPass.last().id, id1180);

        Database::Progress p;
        p.episodeId = id1180;
        p.positionMs = 120000;
        p.durationMs = 1440000;
        QVERIFY(db.upsertProgress(p));
        QCOMPARE(db.progressForAnime(21).size(), 1);
        QVERIFY(db.progressForAnime(21).contains(id1180));
        QCOMPARE(db.filesForAnime(21).size(), 0);
    }

    void sourceAdapterParsesNyaaFeed() {
        QCOMPARE(SourceAdapter::parseSizeBytes("1.5 GiB"), qint64(1610612736));
        QCOMPARE(SourceAdapter::parseSizeBytes("350 MiB"), qint64(367001600));

        const auto parsed = SourceAdapter::parseReleaseName(
            "[SubsPlease] Sousou no Frieren - 05 (1080p) [ABCDEF01].mkv");
        QCOMPARE(parsed.group, QString("SubsPlease"));
        QCOMPARE(parsed.episode, 5);
        QCOMPARE(parsed.resolution, QString("1080p"));
        QVERIFY(parsed.animeTitle.contains("Frieren"));

        // S03E09 must parse season 3 (not default to 1).
        const auto s3e9 = SourceAdapter::parseReleaseName(
            "[Group] Kusuriya no Hitorigoto S03E09 (1080p).mkv");
        QCOMPARE(s3e9.season, 3);
        QCOMPARE(s3e9.episode, 9);
        QVERIFY(s3e9.hasExplicitSeason);
        QVERIFY(!s3e9.isBatch);

        // "Season 3 - 09" must stay a single episode, not a batch.
        const auto seasonWord = SourceAdapter::parseReleaseName(
            "[Group] The Apothecary Diaries Season 3 - 09 (1080p).mkv");
        QCOMPARE(seasonWord.season, 3);
        QCOMPARE(seasonWord.episode, 9);
        QVERIFY(!seasonWord.isBatch);

        // "Seasons 01-02" must be detected as a batch.
        const auto multiSeasonBatch = SourceAdapter::parseReleaseName(
            "[Group] Some Show Seasons 01-02 Complete (1080p)");
        QVERIFY(multiSeasonBatch.isBatch);

        // Punctuation sanitization & query building for tricky titles.
        const QString sanitized = SourceAdapter::sanitizeSearchQuery(
            QStringLiteral("Kaguya-sama: Love Is War -Ultra Romantic-"));
        QVERIFY(!sanitized.contains(':'));
        QVERIFY(!sanitized.contains(QStringLiteral(" -")));
        const QStringList queries = SourceAdapter::buildSearchQueries(
            {QStringLiteral("Kaguya-sama: Love Is War -Ultra Romantic-")}, 1);
        QVERIFY(!queries.isEmpty());

        // Standard feed: wrong season, Movie/OAD/OVA, zero seeders, wrong episode rejected.
        const QByteArray xml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<rss version=\"2.0\" xmlns:nyaa=\"https://nyaa.si/xmlns/nyaa\">\n"
            "  <channel>\n"
            "    <item>\n"
            "      <title>[SubsPlease] Sousou no Frieren - 05 (1080p) [11111111].mkv</title>\n"
            "      <nyaa:seeders>120</nyaa:seeders>\n"
            "      <nyaa:leechers>10</nyaa:leechers>\n"
            "      <nyaa:size>1.4 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa</nyaa:infoHash>\n"
            "      <nyaa:trusted>Yes</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[DeadGroup] Sousou no Frieren - 05 (1080p) [22222222].mkv</title>\n"
            "      <nyaa:seeders>0</nyaa:seeders>\n"
            "      <nyaa:leechers>2</nyaa:leechers>\n"
            "      <nyaa:size>900 MiB</nyaa:size>\n"
            "      <nyaa:infoHash>bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb</nyaa:infoHash>\n"
            "      <nyaa:trusted>No</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[OtherGroup] Sousou no Frieren - 05 (720p) [33333333].mkv</title>\n"
            "      <nyaa:seeders>40</nyaa:seeders>\n"
            "      <nyaa:leechers>5</nyaa:leechers>\n"
            "      <nyaa:size>650 MiB</nyaa:size>\n"
            "      <nyaa:infoHash>cccccccccccccccccccccccccccccccccccccccc</nyaa:infoHash>\n"
            "      <nyaa:trusted>No</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[SubsPlease] Sousou no Frieren - 06 (1080p) [44444444].mkv</title>\n"
            "      <nyaa:seeders>300</nyaa:seeders>\n"
            "      <nyaa:leechers>10</nyaa:leechers>\n"
            "      <nyaa:size>1.4 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>dddddddddddddddddddddddddddddddddddddddd</nyaa:infoHash>\n"
            "      <nyaa:trusted>Yes</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[WrongSeason] Sousou no Frieren S2 - 05 (1080p) [55555555].mkv</title>\n"
            "      <nyaa:seeders>500</nyaa:seeders>\n"
            "      <nyaa:leechers>10</nyaa:leechers>\n"
            "      <nyaa:size>1.4 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee</nyaa:infoHash>\n"
            "      <nyaa:trusted>Yes</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[MovieGrp] Sousou no Frieren Movie - 05 (1080p) [66666666].mkv</title>\n"
            "      <nyaa:seeders>500</nyaa:seeders>\n"
            "      <nyaa:leechers>10</nyaa:leechers>\n"
            "      <nyaa:size>2.0 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>ffffffffffffffffffffffffffffffffffffffff</nyaa:infoHash>\n"
            "      <nyaa:trusted>Yes</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[OADGrp] Sousou no Frieren OAD - 05 (1080p) [77777777].mkv</title>\n"
            "      <nyaa:seeders>400</nyaa:seeders>\n"
            "      <nyaa:leechers>10</nyaa:leechers>\n"
            "      <nyaa:size>1.0 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>1111111111111111111111111111111111111111</nyaa:infoHash>\n"
            "      <nyaa:trusted>No</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[OVAGrp] Sousou no Frieren OVA - 05 (1080p) [88888888].mkv</title>\n"
            "      <nyaa:seeders>400</nyaa:seeders>\n"
            "      <nyaa:leechers>10</nyaa:leechers>\n"
            "      <nyaa:size>1.0 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>2222222222222222222222222222222222222222</nyaa:infoHash>\n"
            "      <nyaa:trusted>No</nyaa:trusted>\n"
            "    </item>\n"
            "  </channel>\n"
            "</rss>";

        QString err;
        const QVariantList results = SourceAdapter::parseRssFeed(
            xml, {"Sousou no Frieren", "Frieren"}, 5, "1080p", &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(results.size(), 2);
        QCOMPARE(results.first().toMap().value("group").toString(), QString("SubsPlease"));
        QVERIFY(results.first().toMap().value("trusted").toBool());
        QVERIFY(results.first().toMap().value("magnetLink").toString().startsWith("magnet:?xt=urn:btih:"));

        // Range 1100-1104 matched, and single-episode ranked above batch.
        const QByteArray rangeXml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<rss version=\"2.0\" xmlns:nyaa=\"https://nyaa.si/xmlns/nyaa\">\n"
            "  <channel>\n"
            "    <item>\n"
            "      <title>[BatchGrp] ONE PIECE 1100-1104 (1080p) [12345678].mkv</title>\n"
            "      <nyaa:seeders>900</nyaa:seeders>\n"
            "      <nyaa:leechers>10</nyaa:leechers>\n"
            "      <nyaa:size>5.0 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>3333333333333333333333333333333333333333</nyaa:infoHash>\n"
            "      <nyaa:trusted>Yes</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[SubsPlease] One Piece - 1102 (1080p) [87654321].mkv</title>\n"
            "      <nyaa:seeders>50</nyaa:seeders>\n"
            "      <nyaa:leechers>5</nyaa:leechers>\n"
            "      <nyaa:size>1.4 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>4444444444444444444444444444444444444444</nyaa:infoHash>\n"
            "      <nyaa:trusted>Yes</nyaa:trusted>\n"
            "    </item>\n"
            "  </channel>\n"
            "</rss>";
        const QVariantList rangeResults = SourceAdapter::parseRssFeed(
            rangeXml, {"ONE PIECE"}, 1102, "1080p", &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(rangeResults.size(), 2);
        QCOMPARE(rangeResults.first().toMap().value("group").toString(), QString("SubsPlease"));
        QVERIFY(!rangeResults.first().toMap().value("isBatch").toBool());
        QCOMPARE(rangeResults.last().toMap().value("group").toString(), QString("BatchGrp"));
        QVERIFY(rangeResults.last().toMap().value("isBatch").toBool());

        // Manual search keeps items even when title/season/movie checks would reject in auto mode.
        const QVariantList manualResults = SourceAdapter::parseRssFeedManual(
            xml, "Frieren Movie 05", 5, "1080p", &err);
        QVERIFY(err.isEmpty());
        QVERIFY(manualResults.size() >= 3);

        // HTML/challenge body surfaces an XML/block error cleanly.
        QString blockErr;
        SourceAdapter::parseRssFeed("<html><title>DDoS-Guard</title></html>", {"Frieren"}, 1, "1080p", &blockErr);
        QVERIFY(!blockErr.isEmpty());
    }

    void sourceAdapterClassifiesSubDubDualAudio() {
        const auto sub = SourceAdapter::parseReleaseName(
            "[SubsPlease] Frieren - 05 (1080p) [11111111].mkv");
        QVERIFY(sub.hasSub);
        QVERIFY(!sub.hasDub);
        QVERIFY(!sub.dualAudio);
        QCOMPARE(sub.audioLabel, QString("Sub"));

        const auto multiSub = SourceAdapter::parseReleaseName(
            "[Erai-raws] Kusuriya no Hitorigoto 3rd Season - 09 [1080p][Multiple Subtitle][ENG][POR-BR][SPA].mkv");
        QVERIFY(multiSub.hasSub);
        QVERIFY(!multiSub.hasDub);
        QVERIFY(!multiSub.dualAudio);
        QCOMPARE(multiSub.audioLabel, QString("Sub"));

        const auto dub = SourceAdapter::parseReleaseName(
            "[Group] Frieren - 05 (1080p) [ENG DUB].mkv");
        QVERIFY(!dub.hasSub);
        QVERIFY(dub.hasDub);
        QVERIFY(!dub.dualAudio);
        QCOMPARE(dub.audioLabel, QString("Dub"));

        const auto engOnly = SourceAdapter::parseReleaseName(
            "[Group] Frieren - 05 [1080p][ENG].mkv");
        QVERIFY(!engOnly.hasSub);
        QVERIFY(engOnly.hasDub);
        QCOMPARE(engOnly.audioLabel, QString("Dub"));

        const auto dual = SourceAdapter::parseReleaseName(
            "[EMBER] Frieren - 05 [1080p Dual Audio HEVC].mkv");
        QVERIFY(dual.hasSub);
        QVERIFY(dual.hasDub);
        QVERIFY(dual.dualAudio);
        QCOMPARE(dual.audioLabel, QString("Dual Audio"));

        const QByteArray xml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<rss version=\"2.0\" xmlns:nyaa=\"https://nyaa.si/xmlns/nyaa\">\n"
            "  <channel>\n"
            "    <item>\n"
            "      <title>[SubsPlease] Frieren - 05 (1080p) [11111111].mkv</title>\n"
            "      <nyaa:seeders>120</nyaa:seeders><nyaa:leechers>5</nyaa:leechers>\n"
            "      <nyaa:size>1.3 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa</nyaa:infoHash>\n"
            "      <nyaa:trusted>Yes</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[DubGrp] Frieren - 05 (720p) [Eng Dub].mkv</title>\n"
            "      <nyaa:seeders>40</nyaa:seeders><nyaa:leechers>2</nyaa:leechers>\n"
            "      <nyaa:size>430 MiB</nyaa:size>\n"
            "      <nyaa:infoHash>bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb</nyaa:infoHash>\n"
            "      <nyaa:trusted>No</nyaa:trusted>\n"
            "    </item>\n"
            "    <item>\n"
            "      <title>[DualGrp] Frieren - 05 (1080p Dual Audio).mkv</title>\n"
            "      <nyaa:seeders>90</nyaa:seeders><nyaa:leechers>3</nyaa:leechers>\n"
            "      <nyaa:size>1.1 GiB</nyaa:size>\n"
            "      <nyaa:infoHash>cccccccccccccccccccccccccccccccccccccccc</nyaa:infoHash>\n"
            "      <nyaa:trusted>No</nyaa:trusted>\n"
            "    </item>\n"
            "  </channel>\n"
            "</rss>";
        QString err;
        const QVariantList results = SourceAdapter::parseRssFeed(xml, {"Frieren"}, 5, "1080p", &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(results.size(), 3);
        bool sawSub = false, sawDub = false, sawDual = false;
        for (const QVariant &v : results) {
            const QVariantMap m = v.toMap();
            const QString label = m.value("audioLabel").toString();
            if (label == "Sub") {
                sawSub = m.value("hasSub").toBool() && !m.value("hasDub").toBool() && m.value("sizeText") == "1.3 GiB";
            } else if (label == "Dub") {
                sawDub = !m.value("hasSub").toBool() && m.value("hasDub").toBool() && m.value("sizeText") == "430 MiB";
            } else if (label == "Dual Audio") {
                sawDual = m.value("hasSub").toBool() && m.value("hasDub").toBool() && m.value("dualAudio").toBool() && m.value("sizeText") == "1.1 GiB";
            }
        }
        QVERIFY(sawSub && sawDub && sawDual);
    }

    void embeddedPlayerEngineDefaultsAndStub() {
        PlayerEngine player;
#ifdef HAVE_LIBMPV
        QVERIFY(player.isAvailable());
#else
        QVERIFY(!player.isAvailable());
#endif
        QCOMPARE(player.volume(), 100);
        QVERIFY(!player.muted());
        player.setVolume(150);
        QCOMPARE(player.volume(), 100);
        player.setVolume(-10);
        QCOMPARE(player.volume(), 0);
        player.setVolume(65);
        QCOMPARE(player.volume(), 65);
        player.setMuted(true);
        QVERIFY(player.muted());
        player.setAudioTrack(1);
        player.setSubtitleTrack(0);
        player.seekRelative(10000);

        // Empty URL must report an error and never enter playing().
        QSignalSpy errSpy(&player, &PlayerEngine::errorOccurred);
        player.play(QString());
        QVERIFY(!player.playing());
        QVERIFY(!player.error().isEmpty());
        QVERIFY(errSpy.count() >= 1);

        // Pending play before MpvItem attaches must not crash or spawn an external mpv process.
        player.play(QStringLiteral("/nonexistent/sample.mkv"), 0, QStringLiteral("Test"));
#ifdef HAVE_LIBMPV
        QVERIFY(player.playing());
#endif
        player.stop();
        QVERIFY(!player.playing());

        // MpvItem must stay unmirrored so libmpv FLIP_Y=0 frames render upright.
        MpvItem item;
        QVERIFY(!item.mirrorVertically());
    }

    void imageCacheDeduplicatesWritesAtomicallyAndPrunes() {
        QTemporaryDir dir;
        // Local tiny HTTP server serving a fake PNG (>64 bytes) and tracking hit counts.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        int pngHits = 0;
        int htmlHits = 0;
        const QByteArray fakePng = QByteArray("\x89PNG\r\n\x1a\n", 8) + QByteArray(256, 'A');
        const QByteArray fakeHtml = "<html><body>DDoS-Guard challenge page padding padding padding padding padding</body></html>";

        connect(&server, &QTcpServer::newConnection, [&] {
            while (QTcpSocket *sock = server.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, [&, sock] {
                    const QByteArray req = sock->readAll();
                    if (req.contains("/cover.png")) {
                        ++pngHits;
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: "
                                    + QByteArray::number(fakePng.size()) + "\r\nConnection: close\r\n\r\n"
                                    + fakePng);
                    } else {
                        ++htmlHits;
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: "
                                    + QByteArray::number(fakeHtml.size()) + "\r\nConnection: close\r\n\r\n"
                                    + fakeHtml);
                    }
                    sock->disconnectFromHost();
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });

        const QString base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        const QString coverUrl = base + "/cover.png";
        const QString htmlUrl = base + "/blocked.png";

        ImageCache cache(dir.path(), 512);
        // Local paths pass through immediately.
        QCOMPARE(cache.cachedUrl("file:///tmp/x.png"), QString("file:///tmp/x.png"));
        QCOMPARE(cache.cachedUrl("qrc:/kagami.svg"), QString("qrc:/kagami.svg"));

        QSignalSpy updatedSpy(&cache, &ImageCache::imagesUpdated);
        // Miss returns empty string and queues exactly one deduped download.
        QCOMPARE(cache.cachedUrl(coverUrl), QString());
        QCOMPARE(cache.cachedUrl(coverUrl), QString());
        QCOMPARE(cache.cachedUrl(coverUrl), QString());
        QTRY_VERIFY_WITH_TIMEOUT(updatedSpy.count() >= 1, 5000);
        QCOMPARE(pngHits, 1);

        const QString localUrl = cache.cachedUrl(coverUrl);
        QVERIFY(localUrl.startsWith("file://"));
        const QString localPath = cache.localPathFor(coverUrl);
        QVERIFY(QFileInfo::exists(localPath));
        QCOMPARE(QFileInfo(localPath).size(), qint64(fakePng.size()));

        // HTML responses must be rejected and never persisted as images.
        QCOMPARE(cache.cachedUrl(htmlUrl), QString());
        QTRY_VERIFY_WITH_TIMEOUT(htmlHits >= 1, 5000);
        QTest::qWait(250);
        QVERIFY(cache.localPathFor(htmlUrl).isEmpty());

        // Second ImageCache on the same directory hits disk immediately with zero HTTP fetch.
        {
            ImageCache reopened(dir.path(), 512);
            QCOMPARE(reopened.cachedUrl(coverUrl), localUrl);
            QCOMPARE(pngHits, 1);
        }

        // Prune enforces maxBytes cap cleanly.
        const QString secondFile = dir.filePath("old_extra.jpg");
        QVERIFY(write(secondFile, QByteArray(400, 'B')));
        cache.pruneNow();
        qint64 totalBytes = 0;
        for (const QFileInfo &fi : QDir(dir.path()).entryInfoList(QDir::Files))
            totalBytes += fi.size();
        QVERIFY2(totalBytes <= 512, qPrintable("Cache exceeded maxBytes after prune: " + QString::number(totalBytes)));
    }

    void imageCacheClearAndCacheBytes() {
        QTemporaryDir dir;
        ImageCache cache(dir.path(), 4096);
        QCOMPARE(cache.cacheBytes(), qint64(0));

        const QByteArray payload(512, 'Z');
        const QString cachedFile = dir.filePath("sample_cover.jpg");
        QVERIFY(write(cachedFile, payload));
        cache.pruneNow();
        QCOMPARE(cache.cacheBytes(), qint64(payload.size()));

        cache.clear();
        QCOMPARE(cache.cacheBytes(), qint64(0));
        QVERIFY(QDir(dir.path()).entryInfoList(QDir::Files).isEmpty());
    }

    // ---- StreamServer ----

    void streamServerServesRangesAndRejectsBadTokens() {
        QTemporaryDir dir;
        const QString videoPath = dir.filePath("sample.mp4");
        QVERIFY(write(videoPath, "0123456789ABCDEF"));

        StreamServer server;
        const QString urlStr = server.registerFile("ep1", videoPath);
        QVERIFY(!urlStr.isEmpty());
        const QUrl url(urlStr);

        auto httpReq = [&](const QUrl &u, const QByteArray &req) {
            QTcpSocket sock;
            QByteArray resp;
            bool closed = false;
            connect(&sock, &QTcpSocket::readyRead, [&] { resp += sock.readAll(); });
            connect(&sock, &QTcpSocket::disconnected, [&] { closed = true; });
            sock.connectToHost("127.0.0.1", u.port());
            if (!QTest::qWaitFor([&] { return sock.state() == QAbstractSocket::ConnectedState; }, 3000))
                return QByteArray();
            sock.write(req);
            sock.flush();
            const bool closedInTime = QTest::qWaitFor([&] { return closed; }, 3000);
            if (!closedInTime)
                return QByteArray();
            resp += sock.readAll();
            return resp;
        };

        // GET without Range returns 200 OK with full payload.
        {
            const QByteArray resp = httpReq(url, "GET " + url.path().toUtf8() + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            QVERIFY(resp.startsWith("HTTP/1.1 200 OK\r\n"));
            QVERIFY(resp.contains("Content-Length: 16\r\n"));
            QVERIFY(resp.endsWith("0123456789ABCDEF"));
        }

        // HEAD returns 200 OK with Content-Length and empty body without deadlocking.
        {
            const QByteArray resp = httpReq(url, "HEAD " + url.path().toUtf8() + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            QVERIFY(resp.startsWith("HTTP/1.1 200 OK\r\n"));
            QVERIFY(resp.contains("Content-Length: 16\r\n"));
            QVERIFY(resp.endsWith("\r\n\r\n"));
        }

        // Valid Range request returns 206 Partial Content with requested bytes.
        {
            const QByteArray resp = httpReq(url, "GET " + url.path().toUtf8()
                + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=2-5\r\n\r\n");
            QVERIFY(resp.startsWith("HTTP/1.1 206 Partial Content\r\n"));
            QVERIFY(resp.contains("Content-Range: bytes 2-5/16\r\n"));
            QVERIFY(resp.endsWith("2345"));
        }

        // Open-ended and suffix ranges.
        {
            const QByteArray openResp = httpReq(url, "GET " + url.path().toUtf8()
                + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=12-\r\n\r\n");
            QVERIFY(openResp.startsWith("HTTP/1.1 206 Partial Content\r\n"));
            QVERIFY(openResp.contains("Content-Range: bytes 12-15/16\r\n"));
            QVERIFY(openResp.endsWith("CDEF"));

            const QByteArray suffixResp = httpReq(url, "GET " + url.path().toUtf8()
                + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=-4\r\n\r\n");
            QVERIFY(suffixResp.startsWith("HTTP/1.1 206 Partial Content\r\n"));
            QVERIFY(suffixResp.contains("Content-Range: bytes 12-15/16\r\n"));
            QVERIFY(suffixResp.endsWith("CDEF"));
        }

        // Out-of-range returns 416 Range Not Satisfiable.
        {
            const QByteArray resp = httpReq(url, "GET " + url.path().toUtf8()
                + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=999-\r\n\r\n");
            QVERIFY(resp.startsWith("HTTP/1.1 416 Range Not Satisfiable\r\n"));
        }

        // Range request on a 0-byte file returns 416 Range Not Satisfiable (RFC 9110).
        {
            const QString emptyPath = dir.filePath("empty.mp4");
            QVERIFY(write(emptyPath, QByteArray()));
            const QString emptyUrlStr = server.registerFile("empty", emptyPath);
            QVERIFY(!emptyUrlStr.isEmpty());
            const QUrl emptyUrl(emptyUrlStr);
            const QByteArray resp = httpReq(emptyUrl, "GET " + emptyUrl.path().toUtf8()
                + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=0-0\r\n\r\n");
            QVERIFY(resp.startsWith("HTTP/1.1 416 Range Not Satisfiable\r\n"));
        }

        // Wrong token returns 403 Forbidden.
        {
            const QByteArray resp = httpReq(url, "GET /wrong-token/ep1 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            QVERIFY(resp.startsWith("HTTP/1.1 403 Forbidden\r\n"));
        }

        // Torrent stream waits asynchronously until missing pieces finish, and cleans up aborted waiters.
        {
            bool pieceReady = false;
            bool prioritised = false;
            server.setTorrentCallbacks(
                [&](const QString &, qint64, qint64) { return pieceReady; },
                [&](const QString &, qint64, qint64) { prioritised = true; });
            const QString torUrlStr = server.registerTorrentFile("tor1", videoPath, "AABBCC", 16);
            const QUrl torUrl(torUrlStr);

            // Disconnect cleanup: abort client while waiting on missing piece.
            {
                QTcpSocket doomed;
                doomed.connectToHost("127.0.0.1", torUrl.port());
                QTRY_VERIFY(doomed.state() == QAbstractSocket::ConnectedState);
                doomed.write("GET " + torUrl.path().toUtf8()
                             + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=0-3\r\n\r\n");
                doomed.flush();
                QTRY_VERIFY(prioritised);
                doomed.abort();
                QTest::qWait(50);
                server.notifyDataAvailable("AABBCC");
                QTest::qWait(30);
            }

            // cancelTorrentStreams unblocks a waiting socket promptly.
            {
                prioritised = false;
                QTcpSocket sock;
                bool closed = false;
                connect(&sock, &QTcpSocket::disconnected, [&] { closed = true; });
                sock.connectToHost("127.0.0.1", torUrl.port());
                QTRY_VERIFY(sock.state() == QAbstractSocket::ConnectedState);
                sock.write("GET " + torUrl.path().toUtf8()
                           + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=0-3\r\n\r\n");
                sock.flush();
                QTRY_VERIFY(prioritised);
                server.cancelTorrentStreams("AABBCC");
                QTRY_VERIFY(closed);
            }

            // Normal async missing-piece wait completes once piece becomes ready.
            prioritised = false;
            QTcpSocket sock;
            QByteArray resp;
            bool closed = false;
            connect(&sock, &QTcpSocket::readyRead, [&] { resp += sock.readAll(); });
            connect(&sock, &QTcpSocket::disconnected, [&] { closed = true; });
            sock.connectToHost("127.0.0.1", torUrl.port());
            QTRY_VERIFY(sock.state() == QAbstractSocket::ConnectedState);
            sock.write("GET " + torUrl.path().toUtf8()
                       + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=6-9\r\n\r\n");
            sock.flush();
            QTRY_VERIFY(prioritised);
            QVERIFY(!closed);
            QVERIFY(!resp.endsWith("6789"));

            pieceReady = true;
            server.notifyDataAvailable("AABBCC");
            QTRY_VERIFY(closed);
            resp += sock.readAll();
            QVERIFY(resp.startsWith("HTTP/1.1 206 Partial Content\r\n"));
            QVERIFY(resp.endsWith("6789"));
        }
    }

    void torrentPathSanitization() {
        QCOMPARE(TorrentEngine::sanitizeRelativePath("Show/Episode 01.mkv"), QString("Show/Episode 01.mkv"));
        QCOMPARE(TorrentEngine::sanitizeRelativePath("../escape.mkv"), QString());
        QCOMPARE(TorrentEngine::sanitizeRelativePath("a/../../evil.mkv"), QString());
        QCOMPARE(TorrentEngine::sanitizeRelativePath("/etc/passwd"), QString());
        QCOMPARE(TorrentEngine::extractInfoHash("magnet:?xt=urn:btih:abcdef1234567890&dn=test"),
                 QString("ABCDEF1234567890"));
        QCOMPARE(TorrentEngine::extractInfoHash("not-a-magnet"), QString());

        TorrentEngine engine;
#ifdef HAVE_LIBTORRENT
        QVERIFY(engine.isAvailable());
#else
        QVERIFY(!engine.isAvailable());
#endif
    }

    // ---- Backend ----

    void backendDefaultsAndPersistence() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        Backend backend(dbPath, false);

        QCOMPARE(backend.query(), QString());
        QCOMPARE(backend.trending().size(), 0);
        QCOMPARE(backend.seasonal().size(), 0);
        QCOMPARE(backend.searchResults().size(), 0);
        QCOMPARE(backend.library().size(), 0);
        QCOMPARE(backend.downloads().size(), 0);
        QCOMPARE(backend.continueWatching().size(), 0);
        QCOMPARE(backend.watchHistory().size(), 0);
        QVERIFY(!backend.loading());
        QVERIFY(!backend.homeLoading());
        QVERIFY(backend.error().isEmpty());
#ifdef HAVE_LIBTORRENT
        QVERIFY(backend.torrentAvailable());
#else
        QVERIFY(!backend.torrentAvailable());
#endif

        // Stream without selection reports an error.
        backend.streamEpisode();
        QVERIFY(!backend.error().isEmpty());
        backend.clearError();

        // Empty search reports an error.
        backend.setQuery("   ");
        backend.search();
        QVERIFY(!backend.error().isEmpty());
        backend.clearError();

        // Seeding details & toggling library syncs all lists (trending, seasonal, searchResults, currentAnime).
        const QVariantMap frieren = sampleAnime(154587, "Sousou no Frieren", "Frieren: Beyond Journey's End", 4);
        backend.applyTrendingForTest({frieren});
        backend.applySeasonalForTest({frieren});
        backend.applySearchResultsForTest({frieren});
        QCOMPARE(backend.trending().size(), 1);
        QCOMPARE(backend.searchResults().size(), 1);
        QCOMPARE(backend.library().size(), 0);

        backend.applyDetailsForTest(frieren);
        QCOMPARE(backend.currentEpisodes().size(), 4);
        QVERIFY(!backend.currentAnimeInLibrary());

        backend.toggleLibrary(154587);
        QVERIFY(backend.currentAnimeInLibrary());
        QCOMPARE(backend.library().size(), 1);
        QVERIFY(backend.trending().first().toMap().value("inLibrary").toBool());
        QVERIFY(backend.seasonal().first().toMap().value("inLibrary").toBool());
        QVERIFY(backend.searchResults().first().toMap().value("inLibrary").toBool());

        // >200 episodes accessible (no 200-episode cap).
        const QVariantMap onePiece = sampleAnime(21, "ONE PIECE", "One Piece", 1180);
        backend.applyDetailsForTest(onePiece);
        QCOMPARE(backend.currentEpisodes().size(), 1180);
        QCOMPARE(backend.totalEpisodes(), 1180);
        QVERIFY(backend.episodeRange().contains("1180"));

        // preparing state defaults and cancelPreparing resets cleanly.
        QVERIFY(!backend.preparing());
        QCOMPARE(backend.preparingProgress(), 0.0);
        backend.cancelPreparing();
        QVERIFY(!backend.preparing());

        // wifiOnly and settings persist across Backend instances.
        backend.setWifiOnly(false);
        backend.setPreferredQuality("720p");
        backend.setSeedAfterComplete(true);
        backend.setSubtitleLanguage("ja");
        QVERIFY(!backend.wifiOnly());
        {
            Backend reopened(dbPath, false);
            QVERIFY(!reopened.wifiOnly());
            QCOMPARE(reopened.preferredQuality(), QString("720p"));
            QVERIFY(reopened.seedAfterComplete());
            QCOMPARE(reopened.subtitleLanguage(), QString("ja"));
        }

        // Switching title language updates displayTitle immediately.
        backend.setTitleLanguage("english");
        QCOMPARE(backend.currentAnime().value("displayTitle").toString(),
                 QString("One Piece"));
        backend.setTitleLanguage("romaji");
        QCOMPARE(backend.currentAnime().value("displayTitle").toString(),
                 QString("ONE PIECE"));

        // Toggling watched populates watch history.
        const int ep1Id = backend.currentEpisodes().first().toMap().value("id").toInt();
        backend.toggleEpisodeWatched(ep1Id);
        QCOMPARE(backend.watchHistory().size(), 1);
        QVERIFY(backend.currentEpisodes().first().toMap().value("watched").toBool());
    }

    void backendGroupsSubAndDubQualities() {
        QTemporaryDir dir;
        Backend backend(dir.filePath("qual.db"), false);
        backend.setPreferredQuality("1080p");

        auto mkRel = [](const QString &group, const QString &res, const QString &sizeText, qint64 size,
                        int seeders, bool trusted, bool isBatch, bool hasSub, bool hasDub, bool dual,
                        const QString &label, const QString &hash) {
            return QVariantMap{
                {"title", QString("[%1] Show - 01 (%2) [%3]").arg(group, res, label)},
                {"group", group}, {"resolution", res}, {"sizeText", sizeText}, {"size", size},
                {"seeders", seeders}, {"trusted", trusted}, {"isBatch", isBatch}, {"confidence", 1.0},
                {"hasSub", hasSub}, {"hasDub", hasDub}, {"dualAudio", dual}, {"audioLabel", label},
                {"infoHash", hash}, {"magnetLink", "magnet:?xt=urn:btih:" + hash},
            };
        };

        backend.applyReleasesForTest({
            mkRel("Dual1080", "1080p", "1.1 GiB", 1181116006, 150, true, false, true, true, true, "Dual Audio", "1111111111111111111111111111111111111111"),
            mkRel("Sub1080", "1080p", "890 MiB", 933232640, 150, true, false, true, false, false, "Sub", "2222222222222222222222222222222222222222"),
            mkRel("Sub1080Alt", "1080p", "360 MiB", 377487360, 40, false, false, true, false, false, "Sub", "3333333333333333333333333333333333333333"),
            mkRel("Sub720", "720p", "430 MiB", 450887680, 80, true, false, true, false, false, "Sub", "4444444444444444444444444444444444444444"),
            mkRel("Dub720", "720p", "425 MiB", 445644800, 35, false, false, false, true, false, "Dub", "5555555555555555555555555555555555555555"),
            mkRel("Sub4K", "4K", "3.2 GiB", 3435973836LL, 25, false, false, true, false, false, "Sub", "6666666666666666666666666666666666666666"),
            mkRel("SubOther", "", "210 MiB", 220200960, 10, false, false, true, false, false, "Sub", "7777777777777777777777777777777777777777"),
        });

        const QVariantList subs = backend.subQualities();
        QCOMPARE(subs.size(), 4);
        QCOMPARE(subs[0].toMap().value("qualityLabel").toString(), QString("2160p"));
        QCOMPARE(subs[1].toMap().value("qualityLabel").toString(), QString("1080p"));
        // Pure sub preferred over dual-audio on tie-break in subQualities; altCount counts all 3 matching (Sub1080, Sub1080Alt, Dual1080).
        QCOMPARE(subs[1].toMap().value("group").toString(), QString("Sub1080"));
        QCOMPARE(subs[1].toMap().value("altCount").toInt(), 3);
        QCOMPARE(subs[1].toMap().value("sizeText").toString(), QString("890 MiB"));
        QVERIFY(subs[1].toMap().value("recommended").toBool());
        QCOMPARE(subs[2].toMap().value("qualityLabel").toString(), QString("720p"));
        QCOMPARE(subs[3].toMap().value("qualityLabel").toString(), QString("Other"));

        const QVariantList dubs = backend.dubQualities();
        QCOMPARE(dubs.size(), 2);
        QCOMPARE(dubs[0].toMap().value("qualityLabel").toString(), QString("1080p"));
        QCOMPARE(dubs[0].toMap().value("group").toString(), QString("Dual1080"));
        QVERIFY(dubs[0].toMap().value("dualAudio").toBool());
        QCOMPARE(dubs[0].toMap().value("sizeText").toString(), QString("1.1 GiB"));
        QCOMPARE(dubs[1].toMap().value("qualityLabel").toString(), QString("720p"));
        QCOMPARE(dubs[1].toMap().value("group").toString(), QString("Dub720"));

        // Switching preferredQuality updates recommended flag live.
        backend.setPreferredQuality("720p");
        QVERIFY(!backend.subQualities()[1].toMap().value("recommended").toBool());
        QVERIFY(backend.subQualities()[2].toMap().value("recommended").toBool());

        backend.closeReleaseSheet();
        QCOMPARE(backend.subQualities().size(), 0);
        QCOMPARE(backend.dubQualities().size(), 0);
    }

    void backendExposesLocalImageFieldsAndResetHomeError() {
        QTemporaryDir dir;
        Backend backend(dir.filePath("img.db"), false);
        QVariantMap anime = sampleAnime(77, "Frieren", "Frieren", 12);
        anime["coverUrl"] = QStringLiteral("qrc:/kagami.svg");
        anime["bannerUrl"] = QStringLiteral("qrc:/kagami.svg");
        backend.applyTrendingForTest({anime});
        const QVariantMap item = backend.trending().first().toMap();
        QCOMPARE(item.value("localCoverUrl").toString(), QString("qrc:/kagami.svg"));
        QCOMPARE(item.value("localBannerUrl").toString(), QString("qrc:/kagami.svg"));
        backend.resetHomeError();
        QVERIFY(backend.homeError().isEmpty());
    }

    void backendThemeGlassAndDiagnostics() {
        const bool hadEnvTheme = qEnvironmentVariableIsSet("OMARCHY_LOOK_THEME");
        const QByteArray prevEnvTheme = hadEnvTheme ? qgetenv("OMARCHY_LOOK_THEME") : QByteArray();
        qunsetenv("OMARCHY_LOOK_THEME");
        auto restoreEnv = qScopeGuard([&] {
            if (hadEnvTheme)
                qputenv("OMARCHY_LOOK_THEME", prevEnvTheme);
            else
                qunsetenv("OMARCHY_LOOK_THEME");
        });

        QTemporaryDir dir;
        const QString dbPath = dir.filePath("theme.db");
        {
            Backend backend(dbPath, false);
            QCOMPARE(backend.uiTheme(), QString("omarchy"));
            QVERIFY(backend.glassEffects());

            const QStringList presets{"graphite", "silver", "porcelain", "linen", "omarchy"};
            QSignalSpy themeSpy(&backend, &Backend::uiThemeChanged);
            for (const QString &preset : presets) {
                backend.setUiTheme(preset);
                QCOMPARE(backend.uiTheme(), preset);
                Backend reopened(dbPath, false);
                QCOMPARE(reopened.uiTheme(), preset);
            }
            QCOMPARE(themeSpy.count(), presets.size());

            // Case/whitespace normalization, legacy aliases, and invalid fallback to omarchy.
            backend.setUiTheme(QStringLiteral("  PORCELAIN  "));
            QCOMPARE(backend.uiTheme(), QString("porcelain"));
            backend.setUiTheme(QStringLiteral("obsidian"));
            QCOMPARE(backend.uiTheme(), QString("graphite"));
            backend.setUiTheme(QStringLiteral("aurora"));
            QCOMPARE(backend.uiTheme(), QString("graphite"));
            backend.setUiTheme(QStringLiteral("sakura"));
            QCOMPARE(backend.uiTheme(), QString("linen"));
            backend.setUiTheme(QStringLiteral("frost"));
            QCOMPARE(backend.uiTheme(), QString("porcelain"));
            backend.setUiTheme(QStringLiteral("unknown-theme"));
            QCOMPARE(backend.uiTheme(), QString("omarchy"));
            backend.setUiTheme(QStringLiteral(""));
            QCOMPARE(backend.uiTheme(), QString("omarchy"));

            // Persist a non-default preset and glassEffects toggle across reopen.
            QSignalSpy glassSpy(&backend, &Backend::glassEffectsChanged);
            backend.setUiTheme(QStringLiteral("silver"));
            backend.setGlassEffects(false);
            QVERIFY(!backend.glassEffects());
            QCOMPARE(glassSpy.count(), 1);
            // Setting the same value must not emit redundantly.
            backend.setGlassEffects(false);
            QCOMPARE(glassSpy.count(), 1);

            backend.refreshDiagnostics();
            QVERIFY(qIsFinite(backend.memoryUsageMb()));
            QVERIFY(backend.memoryUsageMb() >= 0.0);
            QVERIFY(backend.imageCacheBytes() >= 0);

            backend.clearImageCache();
            QCOMPARE(backend.imageCacheBytes(), qint64(0));
            QVERIFY(qIsFinite(backend.memoryUsageMb()));
            QVERIFY(backend.memoryUsageMb() >= 0.0);
        }

        Backend reopened(dbPath, false);
        QCOMPARE(reopened.uiTheme(), QString("silver"));
        QVERIFY(!reopened.glassEffects());
    }

    // ---- Theme ----

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    // ---- Translator ----

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    // ---- Catalogs ----

    void englishCatalogListsEveryString() {
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    // ---- Window ----

    void windowNavigatesByCursorAndKeyboard() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("ui.db"), false);
        backend.applyTrendingForTest({
            sampleAnime(1, "Sousou no Frieren", "Frieren", 28),
            sampleAnime(21, "ONE PIECE", "One Piece", 120),
        });
        backend.applySeasonalForTest({sampleAnime(2, "Dungeon Meshi", "Delicious in Dungeon", 24)});

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(1180, 780);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Verify lazy videoLoader stays inactive at startup (instant launch).
        auto *videoLoader = window->findChild<QObject *>("videoLoader");
        QVERIFY(videoLoader);
        QVERIFY(!videoLoader->property("active").toBool());
        QVERIFY(window->findChild<QObject *>("playerPage") != nullptr);

        // Verify navigation dock hides on Player page (index 5) and restores on Home.
        QQuickItem *navBar = item(window->contentItem(), "navBar");
        QVERIFY(navBar);
        QTRY_VERIFY(navBar->isVisible());
        QMetaObject::invokeMethod(window, "setStackTop", Q_ARG(QVariant, 5));
        QTRY_COMPARE(window->property("pageIndex").toInt(), 5);
        QTRY_VERIFY(!navBar->isVisible());
        QMetaObject::invokeMethod(window, "goBack");
        QTRY_COMPARE(window->property("pageIndex").toInt(), 0);
        QTRY_VERIFY(navBar->isVisible());

        // Verify Search page uses GridView poster grid.
        QQuickItem *searchList = window->findChild<QQuickItem *>("searchList");
        QVERIFY(searchList);
        QVERIFY(QString::fromLatin1(searchList->metaObject()->className()).contains("GridView"));

        // Verify Home hero spotlight and carousels have seeded data.
        QCOMPARE(window->property("heroItems").toList().size(), 2);
        QCOMPARE(backend.trending().size(), 2);
        QCOMPARE(backend.seasonal().size(), 1);

        // Verify desktop nav rail items have real height and respond to mouse clicks.
        auto clickTab = [&](const QString &name, int expectedPage) {
            QQuickItem *tab = item(window->contentItem(), name);
            QVERIFY2(tab, qPrintable("Missing tab: " + name));
            QTRY_VERIFY2(tab->height() >= 36, qPrintable(name + " height too small: " + QString::number(tab->height())));
            const QPoint center = tab->mapToScene(QPointF(tab->width() / 2, tab->height() / 2)).toPoint();
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center);
            QTRY_COMPARE(window->property("pageIndex").toInt(), expectedPage);
        };

        clickTab("navSearch", 1);
        clickTab("navLibrary", 4);
        clickTab("navDownloads", 3);
        clickTab("navSettings", 6);
        clickTab("navHome", 0);

        // Narrow window switches cleanly to bottom bar with clickable compact tabs.
        window->resize(760, 620);
        QTRY_VERIFY(!window->property("wideLayout").toBool());
        clickTab("navSearchCompact", 1);
        window->resize(1180, 780);
        QTRY_VERIFY(window->property("wideLayout").toBool());
        clickTab("navHome", 0);

        // Search placeholder and focus drop after Enter.
        QTest::keyClick(window, '2');
        QTRY_COMPARE(window->property("pageIndex").toInt(), 1);
        QQuickItem *queryField = item(window->contentItem(), "queryField");
        QVERIFY(queryField);
        QVERIFY(!queryField->property("placeholderText").toString().isEmpty());
        QTRY_VERIFY(queryField->hasActiveFocus());
        queryField->setProperty("text", QStringLiteral("Frieren"));
        QMetaObject::invokeMethod(queryField, "accepted");
        QTRY_VERIFY(!queryField->hasActiveFocus());
        QTRY_VERIFY(!window->property("typing").toBool());

        // Details pagination (>50 episodes visible & switchable, no 520px clip).
        backend.applyDetailsForTest(sampleAnime(21, "ONE PIECE", "One Piece", 120));
        QMetaObject::invokeMethod(window, "setStackTop", Q_ARG(QVariant, 2));
        QTRY_COMPARE(window->property("pageIndex").toInt(), 2);
        QCOMPARE(window->property("episodePageCount").toInt(), 3);
        QCOMPARE(window->property("visibleEpisodes").toList().size(), 50);
        QQuickItem *episodeList = item(window->contentItem(), "episodeList");
        QVERIFY(episodeList);
        QTRY_VERIFY2(episodeList->height() > 1000,
                     qPrintable("episodeList looks clipped: height=" + QString::number(episodeList->height())));
        QObject *detailsPageObj = episodeList;
        while (detailsPageObj && detailsPageObj->metaObject()->indexOfProperty("episodePage") < 0)
            detailsPageObj = detailsPageObj->parent();
        QVERIFY(detailsPageObj);
        detailsPageObj->setProperty("episodePage", 2);
        QTRY_COMPARE(window->property("visibleEpisodes").toList().size(), 20);

        // Release Sheet shows Sub & Dub sections with sizes, toggles all releases / manual search, closes cleanly.
        backend.applyReleasesForTest({
            QVariantMap{
                {"title", "[SubsPlease] One Piece - 101 (1080p).mkv"}, {"group", "SubsPlease"},
                {"resolution", "1080p"}, {"sizeText", "1.3 GiB"}, {"size", 1395864371LL},
                {"seeders", 140}, {"trusted", true}, {"isBatch", false}, {"confidence", 1.0},
                {"hasSub", true}, {"hasDub", false}, {"dualAudio", false}, {"audioLabel", "Sub"},
                {"infoHash", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"},
                {"magnetLink", "magnet:?xt=urn:btih:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"},
            },
            QVariantMap{
                {"title", "[DubGrp] One Piece - 101 (720p) [Eng Dub].mkv"}, {"group", "DubGrp"},
                {"resolution", "720p"}, {"sizeText", "430 MiB"}, {"size", 450887680LL},
                {"seeders", 35}, {"trusted", false}, {"isBatch", false}, {"confidence", 1.0},
                {"hasSub", false}, {"hasDub", true}, {"dualAudio", false}, {"audioLabel", "Dub"},
                {"infoHash", "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"},
                {"magnetLink", "magnet:?xt=urn:btih:bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"},
            },
        });
        auto *releaseSheet = window->findChild<QObject *>("releaseSheet");
        QVERIFY(releaseSheet);
        QMetaObject::invokeMethod(releaseSheet, "open");
        QTRY_VERIFY(releaseSheet->property("opened").toBool());
        QCOMPARE(releaseSheet->property("subQualities").toList().size(), 1);
        QCOMPARE(releaseSheet->property("dubQualities").toList().size(), 1);
        QVERIFY(window->findChild<QQuickItem *>("subSection") != nullptr);
        QVERIFY(window->findChild<QQuickItem *>("dubSection") != nullptr);
        QQuickItem *manualToggle = window->findChild<QQuickItem *>("manualSearchToggle");
        QVERIFY(manualToggle);
        QMetaObject::invokeMethod(manualToggle, "clicked");
        QQuickItem *manualField = nullptr;
        QTRY_VERIFY((manualField = window->findChild<QQuickItem *>("manualReleaseQuery")) != nullptr);
        manualField->forceActiveFocus();
        manualField->setProperty("text", QStringLiteral("One Piece 101"));
        QTRY_VERIFY(releaseSheet->property("manualTyping").toBool());
        QQuickItem *allToggle = window->findChild<QQuickItem *>("allReleasesToggle");
        QVERIFY(allToggle);
        QMetaObject::invokeMethod(allToggle, "clicked");
        QTRY_VERIFY(releaseSheet->property("showAllReleases").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!releaseSheet->property("visible").toBool());

        // Navigation stack: Home -> Details -> Settings -> Back -> Back.
        window->setProperty("navStack", QVariantList{0});
        QTRY_COMPARE(window->property("pageIndex").toInt(), 0);
        QMetaObject::invokeMethod(window, "setStackTop", Q_ARG(QVariant, 2));
        QTRY_COMPARE(window->property("pageIndex").toInt(), 2);
        QMetaObject::invokeMethod(window, "setStackTop", Q_ARG(QVariant, 6));
        QTRY_COMPARE(window->property("pageIndex").toInt(), 6);
        QMetaObject::invokeMethod(window, "goBack");
        QTRY_COMPARE(window->property("pageIndex").toInt(), 2);
        QMetaObject::invokeMethod(window, "goBack");
        QTRY_COMPARE(window->property("pageIndex").toInt(), 0);

        // Help popup opens on ? and closes on Escape.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // Keyboard shortcuts also navigate across pages; pressing 2 focuses search.
        QTest::keyClick(window, '2');
        QTRY_COMPARE(window->property("pageIndex").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!window->property("typing").toBool());
        QTest::keyClick(window, '3');
        QTRY_COMPARE(window->property("pageIndex").toInt(), 4);
        QTest::keyClick(window, '4');
        QTRY_COMPARE(window->property("pageIndex").toInt(), 3);
        QTest::keyClick(window, '5');
        QTRY_COMPARE(window->property("pageIndex").toInt(), 6);
        QTest::keyClick(window, '1');
        QTRY_COMPARE(window->property("pageIndex").toInt(), 0);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowThemeSwitchingAndGlassSurface() {
        const bool hadEnvTheme = qEnvironmentVariableIsSet("OMARCHY_LOOK_THEME");
        const QByteArray prevEnvTheme = hadEnvTheme ? qgetenv("OMARCHY_LOOK_THEME") : QByteArray();
        qunsetenv("OMARCHY_LOOK_THEME");
        auto restoreEnv = qScopeGuard([&] {
            if (hadEnvTheme)
                qputenv("OMARCHY_LOOK_THEME", prevEnvTheme);
            else
                qunsetenv("OMARCHY_LOOK_THEME");
        });

        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("glass.db"), false);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(1180, 780);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Ensure GlassSurface instances are present in the live QML tree.
        std::function<int(QQuickItem *)> countGlass = [&](QQuickItem *node) {
            if (!node)
                return 0;
            int count = QString::fromLatin1(node->metaObject()->className()).contains("GlassSurface") ? 1 : 0;
            for (auto *child : node->childItems())
                count += countGlass(child);
            return count;
        };
        QVERIFY2(countGlass(window->contentItem()) > 0, "Expected GlassSurface instances in Main.qml");

        // Open Settings and verify all 5 theme swatch tiles exist and switch live.
        QMetaObject::invokeMethod(window, "setStackTop", Q_ARG(QVariant, 6));
        QTRY_COMPARE(window->property("pageIndex").toInt(), 6);
        QTest::qWait(300);

        const QStringList presets{"graphite", "silver", "porcelain", "linen", "omarchy"};
        for (const QString &preset : presets) {
            QQuickItem *tile = item(window->contentItem(), "themeTile_" + preset);
            QVERIFY2(tile, qPrintable("Missing theme tile: " + preset));
            QTRY_VERIFY(tile->isVisible() && tile->width() > 0 && tile->height() > 0);
            const QPoint center = tile->mapToScene(QPointF(tile->width() / 2, tile->height() / 2)).toPoint();
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center);
            QTRY_COMPARE(backend.uiTheme(), preset);
            QTRY_COMPARE(window->property("isLight").toBool(), preset == "porcelain" || preset == "linen");
            QVERIFY(tile->property("active").toBool());
        }

        // Locate the Liquid Glass AppleSwitch in SettingsPage.
        QQuickItem *glassSwitch = item(window->contentItem(), "glassEffectsSwitch");
        QVERIFY2(glassSwitch, "Missing glassEffectsSwitch in SettingsPage");
        QTRY_VERIFY(glassSwitch->isVisible() && glassSwitch->width() > 0 && glassSwitch->height() > 0);
        QVERIFY(glassSwitch->property("checked").toBool());
        QVERIFY(window->property("glassEffects").toBool());

        const QPoint swCenter = glassSwitch->mapToScene(
            QPointF(glassSwitch->width() / 2, glassSwitch->height() / 2)).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, swCenter);
        QTRY_VERIFY(!backend.glassEffects());
        QTRY_VERIFY(!window->property("glassEffects").toBool());
        QTRY_VERIFY(!glassSwitch->property("checked").toBool());

        // Toggle back on in Porcelain light mode as well.
        QQuickItem *porcelainTile = item(window->contentItem(), "themeTile_porcelain");
        QVERIFY(porcelainTile);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          porcelainTile->mapToScene(QPointF(porcelainTile->width() / 2, porcelainTile->height() / 2)).toPoint());
        QTRY_VERIFY(window->property("isLight").toBool());
        const QPoint swCenter2 = glassSwitch->mapToScene(
            QPointF(glassSwitch->width() / 2, glassSwitch->height() / 2)).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, swCenter2);
        QTRY_VERIFY(backend.glassEffects());
        QTRY_VERIFY(window->property("glassEffects").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(AnimeTests)
#include "kagami_tests.moc"
