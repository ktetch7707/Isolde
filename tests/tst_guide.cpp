#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>
#include "app/AppRegistry.h"
#include "home/ComponentSchema.h"
#include "home/HomeLayout.h"
#include "media/GuideAssets.h"
#include "media/GuideAtomicFile.h"
#include "media/GuideClock.h"
#include "media/GuideFeeds.h"
#include "media/GuidePlaylists.h"
#include "media/GuideRules.h"
#include "media/GuideStore.h"
#ifdef Q_OS_LINUX
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace
{
constexpr qint64 Now = 1793052000, Day = 86400;
QVariantMap
definition(const QString& id = "cartoons", int number = 101)
{
    return {{"schemaVersion", 1},
            {"id", id},
            {"name", "Cartoon Network"},
            {"number", number},
            {"clock", "real-time"},
            {"sequence", "seeded-shuffle"},
            {"seed", 42},
            {"timezone", "America/Los_Angeles"},
            {"rule", QVariantMap{{"field", "studio"}, {"op", "contains"}, {"value", "Cartoon Network"}}}};
}
QVariantList
media()
{
    QVariantList result;
    for (int i = 1; i <= 8; ++i)
        result.append(QVariantMap{{"mediaType", i % 2 ? "episode" : "movie"},
                                  {"mediaId", i},
                                  {"title", QString("Program %1").arg(i)},
                                  {"duration", 1800 + i * 60},
                                  {"studio", QStringList{"Cartoon Network"}},
                                  {"showtitle", i % 2 ? "Series A" : ""},
                                  {"season", 1},
                                  {"episode", i},
                                  {"year", 2000 + i},
                                  {"playcount", 0}});
    return result;
}
QByteArray
bytes(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}
QVariant
clockCursor(const QString& path)
{
    QVariant value;
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", "clock-cursor");
        db.setDatabaseName(path);
        db.setConnectOptions("QSQLITE_OPEN_READONLY");
        if (db.open())
        {
            QSqlQuery query(db);
            if (query.exec("SELECT cursor FROM channels WHERE id='cartoons'") && query.next())
                value = query.value(0);
        }
        db.close();
    }
    QSqlDatabase::removeDatabase("clock-cursor");
    return value;
}
} // namespace
class GuideTests final : public QObject
{
    Q_OBJECT
  private slots:
    void
    rulesAreBoundedAndMixedMediaMatches();
    void
    packagedGuideOptionsValidateOverlayAndLegacyBoundaries();
    void
    persistsSevenDaysAndTwelveHourOffset();
    void
    channelAndExtensionFailuresRollback();
    void
    rulesOnlyAffectUncommittedSlots();
    void
    nextUnwatchedUsesStrictKodiSnapshotAndPreservesCommittedSchedule();
    void
    targetedMissingMediaPreservesIntervals();
    void
    profileIsolationAndInvalidation();
    void
    lineupPreferencesSurviveRestart();
    void
    numberSwapIsRevisionedAtomicAndPreservesSchedules();
    void
    channelSchedulePolicyPersistsAndPrunesWithoutReplacingFuture();
    void
    selectedSlotRepairPreservesIntervalsAndRejectsStaleOrForeignChoices();
    void
    virtualClockPausesWhileProfileIsOff();
    void
    reviewedClockAdjustmentPreservesSchedulesAndSurvivesRestart();
    void
    unknownDatabaseIsNeverRewritten();
    void
    corruptKnownDatabaseIsNeverRewritten();
    void
    intervalOverlapRejectedAtDatabaseBoundary();
    void
    cancelledTransactionsAndInterruptedVirtualClock();
    void
    rollingMaintenancePreservesSlotsAndCatchesUpAfterLongOutage();
    void
    pvrGenerationIsAtomicAndPreservesUserOverrides();
    void
    regenerationRequiresCurrentReviewAndPreservesAiringProgram();
    void
    calendarPolicySurvivesDstAndPreservesCommittedSlots();
    void
    shorterRepairAndPortableSnapshotsAreAtomicAndRemapped();
    void
    feedImportPreservesSourceTimesAndRollsBackFailures();
    void
    artworkClockAndPlaylistBoundaries();
    void
    largeLineupRetainsTwentyThousandKodiIdentities();
    void
    killedScheduleWriterRecoversCommittedSlots();
};

void
GuideTests::killedScheduleWriterRecoversCommittedSlots()
{
#ifdef Q_OS_LINUX
    QTemporaryDir dir;
    const auto path = dir.filePath("interrupted.sqlite");
    QVariantList before;
    {
        GuideStore store(path);
        QVERIFY(store.createLocal(definition(), media(), Now, 1));
        before = store.programs("cartoons", Now, Now + Day, 1000);
    }
    const auto child = ::fork();
    QVERIFY(child >= 0);
    if (child == 0)
    {
        GuideStore store(path);
        int calls = 0;
        store.setCancellationCheck(
            [&calls]
            {
                if (++calls == 4)
                    ::kill(::getpid(), SIGKILL);
                return false;
            });
        const bool extended = store.extend("cartoons", Now + 2 * Day, 1);
        ::_exit(extended ? 2 : 3);
    }
    int status = 0;
    QElapsedTimer timer;
    timer.start();
    pid_t result = 0;
    while (timer.elapsed() < 5000 && (result = ::waitpid(child, &status, WNOHANG)) == 0)
        QTest::qWait(10);
    if (result == 0)
    {
        ::kill(child, SIGKILL);
        ::waitpid(child, &status, 0);
        QFAIL("Owned schedule writer exceeded its five-second interruption budget");
    }
    QCOMPARE(result, child);
    QVERIFY(WIFSIGNALED(status));
    QCOMPARE(WTERMSIG(status), SIGKILL);
    GuideStore recovered(path);
    QVERIFY(recovered.ready());
    QCOMPARE(recovered.programs("cartoons", Now, Now + 3 * Day, 1000), before);
    QCOMPARE(recovered.channel("cartoons").value("revision").toInt(), 1);
    QVERIFY(recovered.extend("cartoons", Now + 2 * Day, 1));
    QCOMPARE(recovered.programs("cartoons", Now, Now + Day, 1000), before);
    qInfo() << "T11 actual SIGKILL during uncommitted schedule extension recovered unchanged committed slots";
#endif
}

void
GuideTests::artworkClockAndPlaylistBoundaries()
{
    QTemporaryDir exportDir;
    const auto exportPath = exportDir.filePath("channel.json");
    QVERIFY(GuideAtomicFile::publish(exportPath, "original"));
    QVERIFY(!GuideAtomicFile::publish(exportPath, "replacement"));
    QCOMPARE(bytes(exportPath), QByteArray("original"));
    const auto cancelledPath = exportDir.filePath("cancelled.json");
    QVERIFY(!GuideAtomicFile::publish(cancelledPath,
                                      "cancelled",
                                      []
                                      {
                                          return false;
                                      }));
    QVERIFY(!QFileInfo::exists(cancelledPath));
    QTemporaryDir dir;
    QImage image(24, 24, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QByteArray png;
    QBuffer output(&png);
    output.open(QIODevice::WriteOnly);
    QVERIFY(image.save(&output, "PNG"));
    const auto logo = GuideAssets::name(png);
    QVERIFY(!logo.isEmpty());
    QVERIFY(GuideAssets::write(dir.path(), logo, png));
    QVERIFY(!GuideAssets::source(dir.path(), logo).isEmpty());
    QVERIFY(!GuideAssets::write(dir.path(), logo, png + "changed"));
    QVERIFY(GuideAssets::path(dir.path(), "../logo.png").isEmpty());
    auto def = definition();
    def["mediaKinds"] = QVariantList{"episode"};
    def["logo"] = logo;
    def["presentation"] = QVariantMap{{"surfaceColor", "#112233"}, {"artFit", "contain"}, {"labelSize", 24}};
    QVariantMap package{{"schemaVersion", 1},
                        {"definition", def},
                        {"assets", QVariantMap{{logo, QString::fromLatin1(png.toBase64())}}}};
    QString error;
    QVERIFY2(!GuideStore::portableDefinition(package, &error).isEmpty(), qPrintable(error));
    auto broken = package;
    broken["assets"] = QVariantMap{{logo, "invalid"}};
    QVERIFY(GuideStore::portableDefinition(broken).isEmpty());
    def["rule"] =
        QVariantMap{{"op", "any"},
                    {"rules",
                     QVariantList{QVariantMap{{"field", "genre"}, {"op", "contains"}, {"value", "Animation"}},
                                  QVariantMap{{"field", "studio"}, {"op", "is"}, {"value", "Cartoon Network"}}}}};
    const auto xsp = GuidePlaylists::encode(def, &error);
    QVERIFY2(!xsp.isEmpty(), qPrintable(error));
    QVERIFY(xsp.contains("<match>one</match>"));
    const auto decoded = GuidePlaylists::decode(xsp, definition("imported", 102), &error);
    QVERIFY2(!decoded.isEmpty(), qPrintable(error));
    QCOMPARE(decoded.value("rule"), def.value("rule"));
    QCOMPARE(decoded.value("mediaKinds"), def.value("mediaKinds"));
    auto mixed = def;
    mixed["mediaKinds"] = QVariantList{"movie", "episode"};
    QVERIFY(GuidePlaylists::encode(mixed, &error).isEmpty());
    QVERIFY(!error.isEmpty());
    QVERIFY(
        GuidePlaylists::decode("<!DOCTYPE smartplaylist [<!ENTITY x 'secret'>]><smartplaylist/>", definition(), &error)
            .isEmpty());
    auto limited = xsp;
    limited.replace("</smartplaylist>", "<limit>1</limit></smartplaylist>");
    QVERIFY(GuidePlaylists::decode(limited, definition(), &error).isEmpty());
    QVariantMap observed{{"schemaVersion", 1}, {"utc", Now}, {"monotonic", 1000000}, {"boot", "same-boot"}};
    QVERIFY(GuideClock::save(dir.path(), observed));
    auto current = observed;
    current["utc"] = Now + 12 * 3600;
    current["monotonic"] = 1000000LL + 12 * 3600 * 1000;
    QVERIFY(GuideClock::warning(dir.path(), current).isEmpty());
    current["utc"] = Now + 12 * 3600 + 600;
    QVERIFY(!GuideClock::warning(dir.path(), current).isEmpty());
    current["boot"] = "new-boot";
    current["utc"] = Now - 600;
    QVERIFY(!GuideClock::warning(dir.path(), current).isEmpty());
    GuideStore store(dir.filePath("guide.sqlite"));
    QVERIFY(store.createLocal(def, media(), Now, 1));
    const auto before = store.programs("cartoons", Now, Now + Day, 1000);
    auto changed = def;
    changed["timezone"] = "UTC";
    changed["clock"] = "pause-when-off";
    QVERIFY(store.updateRules(changed, media(), 1, Now + 600));
    QCOMPARE(store.broadcastTime("cartoons", Now + 600), Now + 600);
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), before);
}
void
GuideTests::largeLineupRetainsTwentyThousandKodiIdentities()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("scale.sqlite");
    {
        GuideStore store(path);
        for (int channel = 0; channel < 100; ++channel)
        {
            QVariantList items;
            for (int i = 0; i < 200; ++i)
                items.append(QVariantMap{{"mediaType", "episode"},
                                         {"mediaId", channel * 200 + i + 1},
                                         {"title", QString("Program %1").arg(channel * 200 + i + 1)},
                                         {"duration", 1800},
                                         {"source", "kodi"}});
            auto def = definition(QString("scale-%1").arg(channel), channel + 1);
            def["rule"] = QVariantMap{{"field", "source"}, {"op", "is"}, {"value", "kodi"}};
            QVERIFY2(store.createLocal(def, items, Now, 1), qPrintable(store.errorString()));
        }
    }
    QElapsedTimer timer;
    timer.start();
    GuideStore reopened(path);
    QVERIFY(reopened.ready());
    QCOMPARE(reopened.channels().size(), 100);
    int identities = 0;
    for (const auto& v : reopened.channels())
    {
        const auto id = v.toMap().value("id").toString();
        identities += reopened.candidateSnapshot(id).size();
        QVERIFY(!reopened.programs(id, Now, Now + 7200, 50).isEmpty());
    }
    QCOMPARE(identities, 20000);
    qInfo() << "T11 cached 100-channel / 20,000 Kodi identity store read (not graphical first paint), ms:"
            << timer.elapsed();
}

void
GuideTests::feedImportPreservesSourceTimesAndRollsBackFailures()
{
    const QByteArray playlist =
        "#EXTM3U\n#EXTINF:-1 tvg-id=\"news\" group-title=\"News\",Station\nhttps://example.test/live.m3u8\n#EXTINF:-1 "
        "tvg-id=\"empty\",No EPG\nrtsp://example.test/live\n";
    const auto stamp = [](qint64 value)
    {
        return QDateTime::fromSecsSinceEpoch(value, QTimeZone::utc()).toString("yyyyMMddHHmmss +0000").toUtf8();
    };
    const auto xml = QByteArray(
                         "<tv><channel id=\"news\"><display-name>Station</display-name></channel><programme "
                         "channel=\"news\" start=\"") +
                     stamp(Now - 600) + "\" stop=\"" + stamp(Now + 1200) + "\"><title>Current</title></programme></tv>";
    auto parsed = GuideFeeds::parse(playlist, xml, "my-source", Now);
    QVERIFY2(parsed.value("ok").toBool(), qPrintable(parsed.value("error").toString()));
    // A configured stream can be tuned and imported without any listings.
    const auto withoutListings = GuideFeeds::parse(playlist, {}, "my-source", Now);
    QVERIFY(withoutListings.value("ok").toBool());
    QVERIFY(withoutListings.value("listings").toMap().isEmpty());
    QCOMPARE(withoutListings.value("entries").toList().size(), 2);
    const auto entries = parsed.value("entries").toList();
    QCOMPARE(entries.size(), 2);
    QCOMPARE(entries.first().toMap().value("programs").toList().first().toMap().value("startUtc").toLongLong(),
             Now - 600);
    QTemporaryDir dir;
    GuideStore store(dir.filePath("guide.sqlite"));
    QVERIFY2(store.importPvr("my-source", entries, Now, {}), qPrintable(store.errorString()));
    const auto id = entries.first().toMap().value("definition").toMap().value("id").toString();
    QCOMPARE(store.tuneTarget(id, Now).value("launchKind").toString(), QString("guide_stream"));
    const auto empty = entries.last().toMap().value("definition").toMap().value("id").toString();
    QVERIFY(!store.tuneTarget(empty, Now).isEmpty());
    auto old = store.channel(id);
    QVERIFY(store.setMetadata(id, {{"name", "My station"}}, old.value("revision").toInt()));
    const auto before = store.programs(id, Now - 86400, Now + 86400);
    QVariantMap revisions;
    for (const auto& v : store.channels())
    {
        const auto channel = v.toMap();
        revisions[channel.value("id").toString()] = channel.value("revision");
    }
    store.failNextCommitForTest();
    QVERIFY(!store.importPvr("my-source", entries, Now, revisions));
    QCOMPARE(store.programs(id, Now - 86400, Now + 86400), before);
    QVERIFY(store.importPvr("my-source", entries, Now, revisions));
    QCOMPARE(store.channel(id).value("name").toString(), QString("My station"));
    revisions.clear();
    for (const auto& v : store.channels())
    {
        const auto channel = v.toMap();
        revisions[channel.value("id").toString()] = channel.value("revision");
    }
    store.failNextCommitForTest();
    QVERIFY(!store.setSourceEnabled("my-source", false, revisions));
    QVERIFY(!store.tuneTarget(id, Now).isEmpty());
    QVERIFY(store.setSourceEnabled("my-source", false, revisions));
    QVERIFY(store.tuneTarget(id, Now).isEmpty());
    QVERIFY(store.tuneTarget(empty, Now).isEmpty());
    QCOMPARE(store.programs(id, Now - 86400, Now + 86400), before);
    revisions.clear();
    for (const auto& v : store.channels())
    {
        const auto channel = v.toMap();
        revisions[channel.value("id").toString()] = channel.value("revision");
    }
    QVERIFY(store.importPvr("my-source", entries, Now, revisions));
    QVERIFY(store.tuneTarget(id, Now).isEmpty());
    QCOMPARE(store.diagnostics().value("channelCount").toInt(), 2);
    for (const auto& bad : QList<QByteArray>{xml.left(xml.size() - 5),
                                             QByteArray("<!DOCTYPE tv [<!ENTITY x 'bad'>]><tv/>"),
                                             QByteArray("<tv><programme channel='news' start='20261026120000' "
                                                        "stop='20261026130000'><title>x</title></programme></tv>")})
        QVERIFY(!GuideFeeds::parse(playlist, bad, "my-source", Now).value("ok").toBool());
    for (const auto& url : QStringList{"https://user:password@example.test/a",
                                       "file:///etc/passwd",
                                       "https://example.test/a|User-Agent=x",
                                       "plugin://addon/x",
                                       "https://example.test/a\n",
                                       "https://example.test/a?token=secret",
                                       "https://example.test/a?Access%5FToken=secret",
                                       "https://example.test/a?X-Amz-Signature=secret"})
        QVERIFY(!GuideFeeds::streamUrl(url));
    auto overlapping = xml;
    overlapping.replace(
        "</tv>",
        xml.mid(xml.indexOf("<programme"), xml.indexOf("</programme>") + 12 - xml.indexOf("<programme")) + "</tv>");
    QVERIFY(!GuideFeeds::parse(playlist, overlapping, "my-source", Now).value("ok").toBool());
    QCOMPARE(store.programs(id, Now - 86400, Now + 86400), before);
    QVERIFY(!GuideFeeds::parse(playlist + "#EXTINF:-1,Missing\n", xml, "my-source", Now).value("ok").toBool());
    QCOMPARE(GuideFeeds::xmlTime("20261026120000 +0530"), GuideFeeds::xmlTime("20261026063000 +0000"));
    auto numbered = playlist;
    numbered.replace("tvg-id=\"news\"", "tvg-id=\"news\" tvg-chno=\"750\"");
    QCOMPARE(GuideFeeds::parse(numbered, xml, "my-source", Now)
                 .value("entries")
                 .toList()
                 .first()
                 .toMap()
                 .value("definition")
                 .toMap()
                 .value("source")
                 .toMap()
                 .value("number")
                 .toInt(),
             750);
    numbered.replace("tvg-chno=\"750\"", "tvg-shift=\"2\"");
    QVERIFY(!GuideFeeds::parse(numbered, xml, "my-source", Now).value("ok").toBool());
}

void
GuideTests::calendarPolicySurvivesDstAndPreservesCommittedSlots()
{
    {
        QTemporaryDir dir;
        GuideStore store(dir.filePath("cooldown-retry.sqlite"));
        auto def = definition();
        def["timezone"] = "UTC";
        def["schedule"] = QVariantMap{{"cooldownSeconds", 900}};
        auto item = media().first().toMap();
        item["duration"] = 600;
        QVERIFY(store.createLocal(def, {item}, Now, 1));
        const auto programs = store.programs("cartoons", Now, Now + 3600, 10);
        QVERIFY(programs.size() >= 3);
        QCOMPARE(programs[1].toMap().value("status").toString(), QString("unavailable"));
        QCOMPARE(programs[1].toMap().value("endUtc").toLongLong(), Now + 1500);
        QCOMPARE(programs[2].toMap().value("status").toString(), QString("ready"));
    }
    auto def = definition();
    def["rule"] = QVariantMap{{"field", "mediaType"}, {"op", "is"}, {"value", "episode"}};
    {
        QTemporaryDir dir;
        GuideStore store(dir.filePath("cooldown-only.sqlite"));
        auto plain = def;
        plain["timezone"] = "UTC";
        plain["schedule"] = QVariantMap{{"cooldownSeconds", 0}};
        auto items = media();
        for (auto& v : items)
        {
            auto item = v.toMap();
            item["duration"] = 3600;
            v = item;
        }
        const auto late = QDateTime::fromString("2026-10-26T23:50:00Z", Qt::ISODate).toSecsSinceEpoch();
        QVERIFY2(store.createLocal(plain, items, late, 1), qPrintable(store.errorString()));
        const auto first = store.programs("cartoons", late, late + 1, 1).first().toMap();
        QCOMPARE(first.value("endUtc").toLongLong() - first.value("startUtc").toLongLong(), qint64(3600));
        QCOMPARE(first.value("status").toString(), QString("ready"));
    }
    const QVariantMap block{{"name", "Movie hour"},
                            {"days", QVariantList{1, 2, 3, 4, 5, 6, 7}},
                            {"startMinute", 60},
                            {"endMinute", 120},
                            {"rule", QVariantMap{{"field", "mediaType"}, {"op", "is"}, {"value", "movie"}}}};
    auto later = block;
    later["startMinute"] = 120;
    later["endMinute"] = 180;
    auto overlapping = block;
    overlapping["startMinute"] = 150;
    overlapping["endMinute"] = 210;
    QString blockError;
    QVERIFY(GuideRules::validateChannelScheduleBlocks({}, &blockError));
    QVERIFY(GuideRules::validateChannelScheduleBlocks({block, later}, &blockError));
    QVERIFY(!GuideRules::validateChannelScheduleBlocks({block, later, overlapping}, &blockError));
    QVERIFY(!blockError.isEmpty());
    QVERIFY(!GuideRules::validateChannelSchedule({{"schedule", "invalid"}}, &blockError));
    QVERIFY(!GuideRules::validateChannelSchedule(
        {{"schedule", QVariantMap{{"blocks", "invalid"}}}}, &blockError));
    QVERIFY(!GuideRules::validateChannelSchedule(
        {{"schedule", QVariantMap{{"cooldownSeconds", -1}}}}, &blockError));
    def["schedule"] = QVariantMap{{"blocks", QVariantList{block}}, {"cooldownSeconds", 3600}};
    QString error;
    QVERIFY2(!ComponentSchema::guideChannel(def, &error).isEmpty(), qPrintable(error));
    auto invalid = def;
    auto policy = def.value("schedule").toMap();
    policy["blocks"] = QVariantList{block, block};
    invalid["schedule"] = policy;
    QVERIFY(ComponentSchema::guideChannel(invalid).isEmpty());
    auto items = media();
    for (auto& v : items)
    {
        auto item = v.toMap();
        item["duration"] = 600;
        v = item;
    }
    for (const auto& stamp : QStringList{"2026-03-08T08:00:00Z", "2026-11-01T07:00:00Z"})
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("calendar.sqlite");
        const auto start = QDateTime::fromString(stamp, Qt::ISODate).toSecsSinceEpoch();
        QVariantList before;
        {
            GuideStore store(path);
            QVERIFY2(store.createLocal(def, items, start, 1), qPrintable(store.errorString()));
            before = store.programs("cartoons", start, start + Day, 1000);
            QVERIFY(!before.isEmpty());
            qint64 end = start;
            QMap<QString, qint64> last;
            for (const auto& v : before)
            {
                const auto slot = v.toMap();
                const auto begin = slot.value("startUtc").toLongLong();
                QCOMPARE(begin, end);
                end = slot.value("endUtc").toLongLong();
                QVERIFY(end > begin);
                const auto window = GuideRules::calendarWindow(def, begin);
                QVERIFY(end <= window.value("nextUtc").toLongLong());
                if (slot.value("status") != "ready")
                    continue;
                const auto item = items[slot.value("mediaId").toInt() - 1].toMap();
                QVERIFY(GuideRules::matches(window.value("rule").toMap(), item));
                const auto key = slot.value("mediaType").toString() + QString::number(slot.value("mediaId").toInt());
                if (last.contains(key))
                    QVERIFY(begin - last.value(key) >= 3600);
                last[key] = end;
            }
            QVERIFY(end >= start + Day);
            store.failNextCommitForTest();
            QVERIFY(!store.extend("cartoons", start + 2 * Day, 1));
            QCOMPARE(store.programs("cartoons", start, start + Day, 1000), before);
        }
        GuideStore reopened(path);
        QVERIFY(reopened.ready());
        QCOMPARE(reopened.programs("cartoons", start, start + Day, 1000), before);
        QVERIFY(reopened.extend("cartoons", start + 2 * Day, 1));
        QCOMPARE(reopened.programs("cartoons", start, start + Day, 1000), before);
    }
}

void
GuideTests::shorterRepairAndPortableSnapshotsAreAtomicAndRemapped()
{
    QTemporaryDir dir;
    GuideStore store(dir.filePath("source.sqlite"));
    auto items = media();
    for (auto& v : items)
    {
        auto item = v.toMap();
        item["duration"] = 1800;
        v = item;
    }
    auto shortItem = items.last().toMap();
    shortItem["duration"] = 600;
    items.last() = shortItem;
    QVERIFY(store.createLocal(definition(), items, Now, 1));
    const auto original = store.programs("cartoons", Now, Now + Day, 1000);
    QVariantMap selected;
    for (const auto& v : original)
    {
        const auto slot = v.toMap();
        if (slot.value("endUtc").toLongLong() - slot.value("startUtc").toLongLong() == 1800)
        {
            selected = slot;
            break;
        }
    }
    QVERIFY(!selected.isEmpty());
    const auto id = selected.value("id").toString();
    QVERIFY(store.repairPreview("cartoons", id, 1, Now, 0, true).value("fitInterval").toBool());
    store.failNextCommitForTest();
    QVERIFY(!store.repairSlot("cartoons", id, "movie", 8, 1, true));
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), original);
    QVERIFY(store.repairSlot("cartoons", id, "movie", 8, 1, true));
    const auto after = store.programs("cartoons", Now, Now + Day, 1000);
    QCOMPARE(after.size(), original.size() + 1);
    for (const auto& v : original)
    {
        const auto slot = v.toMap();
        if (slot.value("id") == id)
            continue;
        QVERIFY(after.contains(v));
    }
    const auto repaired =
        store.programs("cartoons", selected.value("startUtc").toLongLong(), selected.value("endUtc").toLongLong(), 10);
    QCOMPARE(repaired.size(), 2);
    QCOMPARE(repaired[0].toMap().value("id").toString(), id);
    QCOMPARE(repaired[1].toMap().value("status").toString(), QString("unavailable"));
    QCOMPARE(repaired[1].toMap().value("endUtc"), selected.value("endUtc"));
    const auto package = store.portableChannel("cartoons", true);
    QString error;
    QVERIFY2(!GuideStore::portableDefinition(package, &error).isEmpty(), qPrintable(error));
    QVERIFY(!QJsonDocument::fromVariant(package).toJson().contains("path"));
    auto imported = definition("imported", 202);
    auto remapped = items;
    for (auto& v : remapped)
    {
        auto item = v.toMap();
        item["mediaId"] = item.value("mediaId").toInt() + 100;
        v = item;
    }
    GuideStore destination(dir.filePath("destination.sqlite"));
    destination.failNextCommitForTest();
    QVERIFY(!destination.createLocal(imported, remapped, Now, 1, package));
    QVERIFY(destination.channels().isEmpty());
    QVERIFY2(destination.createLocal(imported, remapped, Now, 1, package), qPrintable(destination.errorString()));
    const auto restored = destination.programs("imported", Now, Now + Day, 1000);
    QCOMPARE(restored.size(), after.size());
    for (int i = 0; i < after.size(); ++i)
    {
        const auto a = after[i].toMap(), b = restored[i].toMap();
        for (const auto& key : QStringList{"startUtc", "endUtc", "title", "status", "mediaType"})
            QCOMPARE(a.value(key), b.value(key));
        QCOMPARE(b.value("mediaId").toInt(), a.value("mediaId").toInt() + 100);
    }
    auto malformed = package;
    auto packageSlots = package.value("slots").toList();
    packageSlots.append(packageSlots.first());
    malformed["slots"] = packageSlots;
    QVERIFY(GuideStore::portableDefinition(malformed).isEmpty());
    auto missing = remapped;
    missing.removeLast();
    auto other = imported;
    other["id"] = "missing";
    other["number"] = 203;
    QVERIFY(!destination.createLocal(other, missing, Now, 1, package));
    QCOMPARE(destination.channels().size(), 1);
    auto replacement = items.last().toMap();
    replacement["mediaId"] = 109;
    replacement["title"] = "Replacement short";
    missing.append(replacement);
    QVariantMap mapping;
    for (const auto& v : package.value("items").toList())
    {
        const auto item = v.toMap();
        mapping[item.value("mediaType").toString() + ":" + item.value("mediaId").toString()] =
            QVariantMap{{"mediaType", item.value("duration").toInt() == 600 ? "movie" : "episode"},
                        {"mediaId", item.value("duration").toInt() == 600 ? 109 : 101}};
    }
    destination.failNextCommitForTest();
    QVERIFY(!destination.createLocal(other, missing, Now, 1, package, mapping));
    QCOMPARE(destination.channels().size(), 1);
    QVERIFY2(destination.createLocal(other, missing, Now, 1, package, mapping), qPrintable(destination.errorString()));
    const auto explicitlyMapped = destination.programs("missing", Now, Now + Day, 1000);
    QCOMPARE(explicitlyMapped.size(), after.size());
    for (int i = 0; i < after.size(); ++i)
    {
        QCOMPARE(explicitlyMapped[i].toMap().value("startUtc"), after[i].toMap().value("startUtc"));
        QCOMPARE(explicitlyMapped[i].toMap().value("endUtc"), after[i].toMap().value("endUtc"));
        QCOMPARE(explicitlyMapped[i].toMap().value("mediaId").toInt(),
                 after[i].toMap().value("mediaId").toInt() == 8 ? 109 : 101);
    }
    auto changedRules = definition("changed-rules", 204);
    changedRules["rule"] = QVariantMap{{"field", "duration"}, {"op", "after"}, {"value", 0}};
    QVERIFY2(destination.createLocal(changedRules, remapped, Now, 1, package), qPrintable(destination.errorString()));
    QCOMPARE(destination.definition("changed-rules").value("rule"), changedRules.value("rule"));
    const auto changedSlots = destination.programs("changed-rules", Now, Now + Day, 1000);
    QCOMPARE(changedSlots.size(), after.size());
    for (int i = 0; i < after.size(); ++i)
    {
        QCOMPARE(changedSlots[i].toMap().value("startUtc"), after[i].toMap().value("startUtc"));
        QCOMPARE(changedSlots[i].toMap().value("endUtc"), after[i].toMap().value("endUtc"));
    }
}

void
GuideTests::packagedGuideOptionsValidateOverlayAndLegacyBoundaries()
{
    QFile file(QFINDTESTDATA("../config/studio-defaults.json"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto document = QJsonDocument::fromJson(file.readAll()).object();
    const auto packaged = document.value("guide").toObject().toVariantMap();
    QString error;
    QVERIFY2(!ComponentSchema::guideOptions(packaged, &error).isEmpty(), qPrintable(error));
    auto legacy = packaged;
    for (const auto& key : QStringList{"surface", "overlayWidth", "overlayHeight", "overlayRows", "overlayPosition"})
        legacy.remove(key);
    QVERIFY2(!ComponentSchema::guideOptions(legacy, &error).isEmpty(), qPrintable(error));
    for (const auto& value : QVariantList{64, 101, 95.5, true, QString("95")})
    {
        auto invalid = packaged;
        invalid["overlayWidth"] = value;
        QVERIFY(ComponentSchema::guideOptions(invalid).isEmpty());
    }
    for (const auto& key : QStringList{"surface", "overlayPosition"})
    {
        auto invalid = packaged;
        invalid[key] = "unsupported";
        QVERIFY(ComponentSchema::guideOptions(invalid).isEmpty());
    }
    auto unknown = packaged;
    unknown["executableLayout"] = "script";
    QVERIFY(ComponentSchema::guideOptions(unknown).isEmpty());
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout normal(&registry);
    QVERIFY(normal.load(QFINDTESTDATA("../config/default-home-layout.json"), dir.filePath("normal-profile.json")));
    QVERIFY(!normal.studioOptions().isEmpty());
    const auto localDefaults = dir.filePath("default-home-layout.json");
    QVERIFY(QFile::copy(QFINDTESTDATA("../config/default-home-layout.json"), localDefaults));
    auto custom = document;
    custom["guide"] = QJsonObject::fromVariantMap(legacy);
    const auto legacyBytes = QJsonDocument(custom).toJson(QJsonDocument::Compact);
    QVERIFY(legacyBytes.size() <= 128 * 1024);
    const auto customPath = dir.filePath("studio-defaults.json");
    {
        QFile output(customPath);
        QVERIFY(output.open(QIODevice::WriteOnly));
        QCOMPARE(output.write(legacyBytes), legacyBytes.size());
    }
    QVERIFY(QFile::exists(":/config/studio-defaults.json"));
    HomeLayout compatible(&registry);
    QVERIFY(compatible.load(localDefaults, dir.filePath("legacy-profile.json")));
    const auto resolved = compatible.studioOptions();
    QVERIFY(!resolved.isEmpty());
    for (const auto& key : QStringList{"surface", "overlayWidth", "overlayHeight", "overlayRows", "overlayPosition"})
        QCOMPARE(resolved.value("guide").toMap().value(key), packaged.value(key));
    QCOMPARE(bytes(customPath), legacyBytes);
    QVERIFY(!QFile::exists(dir.filePath("legacy-profile.json")));
}
void
GuideTests::rulesAreBoundedAndMixedMediaMatches()
{
    auto def = definition();
    QString error;
    QVERIFY2(!ComponentSchema::guideChannel(def, &error).isEmpty(), qPrintable(error));
    for (const auto& field : QStringList{"schemaVersion", "number", "seed"})
    {
        auto bad = def;
        bad[field] = "1";
        QVERIFY(ComponentSchema::guideChannel(bad).isEmpty());
    }
    for (const auto& field : QStringList{"clock", "sequence", "timezone"})
    {
        auto bad = def;
        bad[field] = "unknown";
        QVERIFY(ComponentSchema::guideChannel(bad).isEmpty());
    }
    auto bad = def;
    bad["exec"] = "anything";
    QVERIFY(ComponentSchema::guideChannel(bad).isEmpty());
    bad = def;
    bad["id"] = "../other";
    QVERIFY(ComponentSchema::guideChannel(bad).isEmpty());
    bad = def;
    bad["mediaKinds"] = QVariantList{"movie", "movie"};
    QVERIFY(ComponentSchema::guideChannel(bad).isEmpty());
    bad["mediaKinds"] = "movie";
    QVERIFY(ComponentSchema::guideChannel(bad).isEmpty());
    bad = def;
    bad["owner"] = "unknown";
    QVERIFY(ComponentSchema::guideChannel(bad).isEmpty());
    QVariantMap condition{
        {"op", "all"},
        {"rules",
         QVariantList{
             def.value("rule"),
             QVariantMap{{"op", "any"},
                         {"rules",
                          QVariantList{QVariantMap{{"field", "mediaType"}, {"op", "is"}, {"value", "movie"}},
                                       QVariantMap{{"field", "mediaType"}, {"op", "is"}, {"value", "episode"}}}}},
             QVariantMap{{"op", "not"},
                         {"rules", QVariantList{QVariantMap{{"field", "year"}, {"op", "before"}, {"value", 2000}}}}}}}};
    QVERIFY(!ComponentSchema::guideRule(condition).isEmpty());
    for (const auto& item : media())
        QVERIFY(GuideRules::matches(condition, item.toMap()));
    auto excluded = media().first().toMap();
    excluded["year"] = 1990;
    QVERIFY(!GuideRules::matches(condition, excluded));
    QVariantMap missing{{"field", "genre"}, {"op", "missing"}};
    QVERIFY(GuideRules::matches(missing, excluded));
    auto negative = QVariantMap{{"field", "genre"}, {"op", "is-not"}, {"value", "Horror"}};
    QVERIFY(!GuideRules::matches(negative, excluded)); // missing metadata is not guessed
    auto range = QVariantMap{{"field", "year"}, {"op", "in-range"}, {"value", QVariantList{2001, 2005}}};
    QVERIFY(!ComponentSchema::guideRule(range).isEmpty());
    QVERIFY(GuideRules::matches(range, media().first().toMap()));
    range["value"] = QVariantList{2005, 2001};
    QVERIFY(ComponentSchema::guideRule(range).isEmpty());
    auto deep = missing;
    for (int i = 0; i < 10; ++i)
        deep = {{"op", "not"}, {"rules", QVariantList{deep}}};
    QVERIFY(ComponentSchema::guideRule(deep).isEmpty());
    QVariantList wide;
    for (int i = 0; i < 33; ++i)
        wide.append(missing);
    QVERIFY(ComponentSchema::guideRule({{"op", "any"}, {"rules", wide}}).isEmpty());
}
void
GuideTests::persistsSevenDaysAndTwelveHourOffset()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("guide.sqlite");
    QVariantList baseline;
    QVariantMap target;
    {
        GuideStore store(path);
        QVERIFY2(store.ready(), qPrintable(store.errorString()));
        QVERIFY2(store.createLocal(definition(), media(), Now), qPrintable(store.errorString()));
        baseline = store.programs("cartoons", Now, Now + 7 * Day, 1000);
        QVERIFY(baseline.size() > 200);
        target = store.tuneTarget("cartoons", Now + 12 * 3600 + 351);
        QVERIFY(!target.isEmpty());
        QCOMPARE(target.value("offsetSeconds").toLongLong(),
                 Now + 12 * 3600 + 351 - target.value("startUtc").toLongLong());
        QVERIFY(target.value("offsetSeconds").toLongLong() <
                target.value("endUtc").toLongLong() - target.value("startUtc").toLongLong());
        for (int i = 1; i < baseline.size(); ++i)
            QCOMPARE(baseline[i - 1].toMap().value("endUtc"), baseline[i].toMap().value("startUtc"));
        const auto boundary = baseline.first().toMap().value("endUtc").toLongLong();
        QCOMPARE(store.tuneTarget("cartoons", boundary).value("id"), baseline[1].toMap().value("id"));
    }
    for (int restart = 0; restart < 3; ++restart)
    {
        GuideStore store(path);
        QVERIFY(store.ready());
        QCOMPARE(store.programs("cartoons", Now, Now + 7 * Day, 1000), baseline);
        QCOMPARE(store.tuneTarget("cartoons", Now + 12 * 3600 + 351), target);
        QVERIFY(store.extend("cartoons", Now + 8 * Day, 1));
        QCOMPARE(store.programs("cartoons", Now, Now + 7 * Day, 1000), baseline);
    }
}
void
GuideTests::channelAndExtensionFailuresRollback()
{
    QTemporaryDir dir;
    GuideStore store(dir.filePath("guide.sqlite"));
    store.failNextCommitForTest();
    QVERIFY(!store.createLocal(definition(), media(), Now));
    QVERIFY(store.channels().isEmpty());
    QVERIFY(store.programs("cartoons", Now, Now + Day).isEmpty());
    QVERIFY(store.createLocal(definition(), media(), Now, 1));
    const auto baseline = store.programs("cartoons", Now, Now + 3 * Day, 1000);
    store.failNextCommitForTest();
    QVERIFY(!store.extend("cartoons", Now + 3 * Day, 1));
    QCOMPARE(store.programs("cartoons", Now, Now + 3 * Day, 1000), baseline);
    QVERIFY(store.extend("cartoons", Now + 3 * Day, 1));
    QVERIFY(store.programs("cartoons", Now, Now + 3 * Day, 1000).size() > baseline.size());
    QVERIFY(!store.createLocal(definition("duplicate-number"), media(), Now));
    QCOMPARE(store.channels().size(), 1);
    auto invalid = media();
    auto item = invalid.first().toMap();
    item["duration"] = 0;
    invalid[0] = item;
    QVERIFY(!store.createLocal(definition("bad", 102), invalid, Now));
    QCOMPARE(store.channels().size(), 1);
    QVERIFY(!store.extend("cartoons", Now + 100 * Day, 1));
}
void
GuideTests::rulesOnlyAffectUncommittedSlots()
{
    QTemporaryDir dir;
    GuideStore store(dir.filePath("guide.sqlite"));
    QVERIFY(store.createLocal(definition(), media(), Now, 1));
    const auto baseline = store.programs("cartoons", Now, Now + Day, 1000);
    auto def = definition();
    def["rule"] = QVariantMap{{"field", "mediaType"}, {"op", "is"}, {"value", "movie"}};
    QVERIFY(store.updateRules(def, media(), 1));
    QVERIFY(!store.updateRules(def, media(), 1)); // stale editor
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), baseline);
    QVERIFY(store.extend("cartoons", Now + 2 * Day, 2));
    const auto boundary = baseline.last().toMap().value("endUtc").toLongLong();
    for (const auto& v : store.programs("cartoons", boundary, Now + 2 * Day, 1000))
        QCOMPARE(v.toMap().value("mediaType").toString(), QString("movie"));
}
void
GuideTests::nextUnwatchedUsesStrictKodiSnapshotAndPreservesCommittedSchedule()
{
    auto def = definition();
    def["sequence"] = "next-unwatched";
    QVariantList candidates;
    const QVariantList states{0, 0, 1, QVariant(), false, QString("0"), -1};
    for (int i = 0; i < states.size(); ++i)
    {
        auto item = media().first().toMap();
        item["mediaId"] = i + 1;
        item["duration"] = 3600;
        item["episode"] = 2 - i;
        item["showtitle"] = "Series";
        if (states[i].isValid())
            item["playcount"] = states[i];
        else
            item.remove("playcount");
        candidates.append(item);
    }
    QTemporaryDir dir;
    const auto path = dir.filePath("guide.sqlite");
    QVariantList committed;
    {
        GuideStore store(path);
        QVERIFY(store.createLocal(def, candidates, Now, 1));
        committed = store.programs("cartoons", Now, Now + Day, 1000);
        QCOMPARE(committed.size(), 24);
        for (int i = 0; i < committed.size(); ++i)
            QCOMPARE(committed[i].toMap().value("mediaId").toInt(), i % 2 ? 1 : 2);
        auto watched = candidates;
        for (auto& value : watched)
        {
            auto item = value.toMap();
            item["playcount"] = 1;
            value = item;
        }
        const auto channels = store.channels();
        auto empty = def;
        empty["id"] = "all-watched";
        empty["number"] = 102;
        QVERIFY(!store.createLocal(empty, watched, Now));
        QCOMPARE(store.channels(), channels);
        QVERIFY(!store.updateRules(def, watched, 1));
        QCOMPARE(store.channels(), channels);
        QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), committed);
        auto refreshed = candidates;
        auto first = refreshed[0].toMap();
        first["playcount"] = 1;
        refreshed[0] = first;
        auto third = refreshed[2].toMap();
        third["playcount"] = 0;
        third["episode"] = 0;
        refreshed[2] = third;
        QVERIFY(store.updateRules(def, refreshed, 1));
        QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), committed);
        QVERIFY(store.extend("cartoons", Now + 2 * Day, 2));
        const auto later = store.programs("cartoons", Now + Day, Now + 2 * Day, 1000);
        QCOMPARE(later.size(), 24);
        for (int i = 0; i < later.size(); ++i)
            QCOMPARE(later[i].toMap().value("mediaId").toInt(), i % 2 ? 2 : 3);
    }
    GuideStore reopened(path);
    QCOMPARE(reopened.programs("cartoons", Now, Now + Day, 1000), committed);
    QCOMPARE(reopened.tuneTarget("cartoons", Now + Day).value("mediaId").toInt(), 3);
}
void
GuideTests::reviewedClockAdjustmentPreservesSchedulesAndSurvivesRestart()
{
    const qint64 wall = QDateTime(QDate(2026, 3, 8), QTime(9, 30), QTimeZone::UTC)
                            .toSecsSinceEpoch(); // LA spring gap, UTC remains continuous.
    for (const auto& offset : QVariantList{true, QString("3600"), 1.5, 31 * 86400 + 1, -31 * 86400 - 1})
    {
        auto invalid = definition();
        invalid["clockOffsetSeconds"] = offset;
        QVERIFY(ComponentSchema::guideChannel(invalid).isEmpty());
    }
    {
        auto invalid = definition();
        invalid["clock"] = "pause-when-off";
        invalid["clockOffsetSeconds"] = 1;
        QVERIFY(ComponentSchema::guideChannel(invalid).isEmpty());
    }
    {
        QTemporaryDir dir;
        GuideStore store(dir.filePath("initial.sqlite"));
        auto shifted = definition();
        shifted["clockOffsetSeconds"] = 3600;
        QVERIFY(store.createLocal(shifted, media(), wall, 1));
        QVERIFY(store.tuneTarget("cartoons", wall).value("startUtc").toLongLong() == wall + 3600);
        QCOMPARE(store.broadcastTime("cartoons", wall), wall + 3600);
    }
    for (int mode = 0; mode < 3; ++mode)
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("guide.sqlite");
        auto def = definition();
        if (mode)
            def["clock"] = "pause-when-off";
        QVariantList committed, savedCandidates;
        QVariantMap applied;
        {
            GuideStore store(path);
            QVERIFY(store.createLocal(def, media(), wall, 2));
            if (mode == 2)
                QVERIFY(store.setActive(false, wall + 30));
            const auto baseline = store.channels();
            committed = store.programs("cartoons", wall, wall + 2 * Day, 1000);
            savedCandidates = store.candidateSnapshot("cartoons");
            const auto cursor = clockCursor(path);
            QVERIFY(cursor.isValid());
            QVERIFY(store.clockAdjustmentPreview("missing", 3600, 1, wall + 60).isEmpty());
            QVERIFY(store.clockAdjustmentPreview("cartoons", 0, 1, wall + 60).isEmpty());
            QVERIFY(store.clockAdjustmentPreview("cartoons", 31 * Day + 1, 1, wall + 60).isEmpty());
            QVERIFY(store.clockAdjustmentPreview("cartoons", -3600, 1, wall + 60).isEmpty());
            QVERIFY(store.clockAdjustmentPreview("cartoons", 3600, 2147483647, wall + 60).isEmpty());
            const auto review = store.clockAdjustmentPreview("cartoons", 3600, 1, wall + 60);
            QVERIFY(!review.isEmpty());
            QCOMPARE(store.channels(), baseline);
            for (const auto& key : QStringList{"channelId", "title", "programId", "toClockUtc", "active"})
            {
                auto tampered = review;
                tampered[key] = QString("tampered");
                QVERIFY(!store.adjustClock(tampered, wall + 90));
                QCOMPARE(store.channels(), baseline);
            }
            QVERIFY(!store.adjustClock(review, wall + 661));
            QVERIFY(!store.adjustClock(review, wall + 59));
            QCOMPARE(store.channels(), baseline);
            store.failNextCommitForTest();
            QVERIFY(!store.adjustClock(review, wall + 90));
            QCOMPARE(store.channels(), baseline);
            if (mode == 1)
                QVERIFY(store.setActive(
                    true, wall + 90)); // Normal checkpoint between review and apply is not a stale review.
            QVERIFY(store.adjustClock(review, wall + 120));
            const auto expected = wall + (mode == 2 ? 30 : 120) + 3600;
            QCOMPARE(store.broadcastTime("cartoons", wall + 120), expected);
            QCOMPARE(store.programs("cartoons", wall, wall + 2 * Day, 1000), committed);
            QCOMPARE(store.candidateSnapshot("cartoons"), savedCandidates);
            QCOMPARE(clockCursor(path), cursor);
            applied = store.channel("cartoons");
            QCOMPARE(applied.value("revision").toInt(), 2);
            QVERIFY(!store.adjustClock(review, wall + 121));
            if (!mode)
            {
                auto bypass = store.definition("cartoons");
                bypass["clockOffsetSeconds"] = 7200;
                QVERIFY(!store.updateRules(bypass, media(), 2));
            }
        }
        GuideStore reopened(path);
        QCOMPARE(reopened.channel("cartoons"), applied);
        QCOMPARE(reopened.programs("cartoons", wall, wall + 2 * Day, 1000), committed);
        QCOMPARE(reopened.candidateSnapshot("cartoons"), savedCandidates);
        QCOMPARE(reopened.broadcastTime("cartoons", wall + 120), wall + (mode == 2 ? 30 : 120) + 3600);
    }
}
void
GuideTests::targetedMissingMediaPreservesIntervals()
{
    QTemporaryDir dir;
    GuideStore store(dir.filePath("guide.sqlite"));
    QVERIFY(store.createLocal(definition(), media(), Now, 1));
    const auto baseline = store.programs("cartoons", Now, Now + Day, 1000);
    const auto missing = baseline.first().toMap();
    const auto candidates = store.candidateSnapshot("cartoons");
    store.failNextCommitForTest();
    QVERIFY(!store.markUnavailable(missing.value("mediaType").toString(), missing.value("mediaId").toInt()));
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), baseline);
    QCOMPARE(store.candidateSnapshot("cartoons"), candidates);
    QVERIFY(store.markUnavailable(missing.value("mediaType").toString(), missing.value("mediaId").toInt()));
    const auto repaired = store.programs("cartoons", Now, Now + Day, 1000);
    QCOMPARE(baseline.size(), repaired.size());
    for (int i = 0; i < baseline.size(); ++i)
    {
        auto original = baseline[i].toMap();
        if (original.value("mediaType") == missing.value("mediaType") &&
            original.value("mediaId") == missing.value("mediaId"))
            original["status"] = "unavailable";
        QCOMPARE(repaired[i].toMap(), original);
    }
    QVERIFY(store.tuneTarget("cartoons", missing.value("startUtc").toLongLong()).isEmpty());
    const auto boundary = baseline.last().toMap().value("endUtc").toLongLong();
    QVERIFY(store.extend("cartoons", Now + 2 * Day, 2));
    for (const auto& v : store.programs("cartoons", boundary, Now + 2 * Day, 1000))
    {
        const auto item = v.toMap();
        QVERIFY(item.value("mediaType") != missing.value("mediaType") ||
                item.value("mediaId") != missing.value("mediaId"));
    }
}
void
GuideTests::profileIsolationAndInvalidation()
{
    QTemporaryDir dir;
    GuideStore a(dir.filePath("a/guide.sqlite")), b(dir.filePath("b/guide.sqlite"));
    QVERIFY(a.createLocal(definition(), media(), Now, 1));
    QVERIFY(b.channels().isEmpty());
    QVERIFY(b.createLocal(definition(), media(), Now + Day, 1));
    a.invalidate();
    QVERIFY(a.channels().isEmpty());
    QVERIFY(!a.extend("cartoons", Now + 2 * Day, 1));
    QVERIFY(!a.createLocal(definition("late", 102), media(), Now));
    QVERIFY(!b.channels().isEmpty());
    GuideStore reopened(dir.filePath("a/guide.sqlite"));
    QCOMPARE(reopened.channels().size(), 1);
}
void
GuideTests::lineupPreferencesSurviveRestart()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("guide.sqlite");
    {
        GuideStore store(path);
        QVERIFY(store.createLocal(definition(), media(), Now, 1));
        QVERIFY(store.createLocal(definition("second", 102), media(), Now, 1));
        QVERIFY(store.setPreferences("cartoons", {{"favorite", true}, {"hidden", true}}, 1));
        QVERIFY(!store.setPreferences("cartoons", {{"favorite", false}}, 1));
        const QVariantMap revisions{{"cartoons", 2}, {"second", 1}};
        QVERIFY(!store.reorder({"cartoons", "cartoons"}, revisions));
        store.failNextCommitForTest();
        QVERIFY(!store.reorder({"second", "cartoons"}, revisions));
        QCOMPARE(store.channels().first().toMap().value("id").toString(), QString("cartoons"));
        QVERIFY(store.reorder({"second", "cartoons"}, revisions));
        QVERIFY(!store.reorder({"cartoons", "second"}, revisions));
        QVERIFY(store.tuneTarget("cartoons", Now).isEmpty());
    }
    GuideStore store(path);
    const auto list = store.channels();
    QCOMPARE(list.size(), 2);
    QCOMPARE(list.first().toMap().value("id").toString(), QString("second"));
    QVERIFY(list.last().toMap().value("favorite").toBool());
    QVERIFY(list.last().toMap().value("hidden").toBool());
    const auto revision = list.first().toMap().value("revision").toInt();
    store.failNextCommitForTest();
    QVERIFY(!store.remove("second", revision));
    QCOMPARE(store.channels().size(), 2);
    QVERIFY(store.remove("second", revision));
    QCOMPARE(store.channels().size(), 1);
    QVERIFY(store.programs("second", Now, Now + Day).isEmpty());
}
void
GuideTests::numberSwapIsRevisionedAtomicAndPreservesSchedules()
{
    QTemporaryDir dir;
    GuideStore store(dir.filePath("guide.sqlite"));
    QVERIFY(store.createLocal(definition(), media(), Now, 1));
    QVERIFY(store.createLocal(definition("second", 102), media(), Now, 1));
    const auto channels = store.channels(), first = store.programs("cartoons", Now, Now + Day, 1000),
               second = store.programs("second", Now, Now + Day, 1000);
    const QVariantMap review{{"cartoons", 1}, {"second", 1}};
    QVERIFY(!store.swapNumbers("cartoons", "second", {{"cartoons", 1}, {"second", 2}}));
    QCOMPARE(store.channels(), channels);
    store.failNextCommitForTest();
    QVERIFY(!store.swapNumbers("cartoons", "second", review));
    QCOMPARE(store.channels(), channels);
    QVERIFY(store.swapNumbers("cartoons", "second", review));
    QCOMPARE(store.channel("cartoons").value("number").toInt(), 102);
    QCOMPARE(store.channel("second").value("number").toInt(), 101);
    QCOMPARE(store.channel("cartoons").value("revision").toInt(), 2);
    QCOMPARE(store.channel("second").value("revision").toInt(), 2);
    QVERIFY(!store.swapNumbers("cartoons", "second", review));
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), first);
    QCOMPARE(store.programs("second", Now, Now + Day, 1000), second);
}
void
GuideTests::channelSchedulePolicyPersistsAndPrunesWithoutReplacingFuture()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("policy.sqlite");
    auto def = definition();
    def["horizonDays"] = 3;
    def["retentionDays"] = 0;
    QVariantList future;
    {
        GuideStore store(path);
        QVERIFY(store.createLocal(def, media(), Now));
        QCOMPARE(store.definition("cartoons"), def);
        QVERIFY(store.channel("cartoons").value("generatedThroughUtc").toLongLong() >= Now + 3 * Day);
        future = store.programs("cartoons", Now + Day, Now + 3 * Day, 1000);
    }
    GuideStore store(path);
    QVERIFY(store.ready());
    QCOMPARE(store.definition("cartoons"), def);
    def["horizonDays"] = 1;
    QVERIFY(store.updateRules(def, media(), 1));
    QVERIFY(store.maintain("cartoons", Now + Day, 2));
    QCOMPARE(store.programs("cartoons", Now + Day, Now + 3 * Day, 1000),
             future); // reducing horizon preserves committed future
    for (const auto& slot : store.programs("cartoons", Now, Now + Day, 1000))
        QVERIFY(slot.toMap().value("endUtc").toLongLong() > Now + Day);
    const auto saved = store.channels();
    for (const auto& value : QVariantList{0, 32, true, 1.5})
    {
        auto invalid = def;
        invalid["horizonDays"] = value;
        QVERIFY(!store.updateRules(invalid, media(), 2));
        QCOMPARE(store.channels(), saved);
    }
    for (const auto& value : QVariantList{-1, 8, true, 1.5})
    {
        auto invalid = def;
        invalid["retentionDays"] = value;
        QVERIFY(!store.updateRules(invalid, media(), 2));
        QCOMPARE(store.channels(), saved);
    }
    auto legacy = definition("legacy", 102);
    QVERIFY(store.createLocal(legacy, media(), Now));
    QCOMPARE(store.definition("legacy"), legacy);
    QVERIFY(store.channel("legacy").value("generatedThroughUtc").toLongLong() >= Now + 7 * Day);
    QVERIFY(store.maintain("legacy", Now + 3 * Day, 1));
    const auto retained = store.programs("legacy", Now, Now + 3 * Day, 1000);
    QVERIFY(!retained.isEmpty());
    for (const auto& slot : retained)
        QVERIFY(slot.toMap().value("endUtc").toLongLong() > Now + Day); // legacy two-day history
}
void
GuideTests::selectedSlotRepairPreservesIntervalsAndRejectsStaleOrForeignChoices()
{
    QTemporaryDir dir;
    GuideStore store(dir.filePath("repair.sqlite"));
    auto candidates = media();
    for (int i = 0; i < candidates.size(); ++i)
    {
        auto item = candidates[i].toMap();
        item["duration"] = i == 7 ? 1900 : 1800;
        candidates[i] = item;
    }
    QVERIFY(store.createLocal(definition(), candidates, Now, 1));
    const auto schedule = store.programs("cartoons", Now, Now + Day, 1000);
    int index = 0;
    while (schedule[index].toMap().value("endUtc").toLongLong() -
               schedule[index].toMap().value("startUtc").toLongLong() !=
           1800)
        ++index;
    const auto slot = schedule[index].toMap();
    const auto id = slot.value("id").toString();
    const auto review = store.repairPreview("cartoons", id, 1, Now);
    QVERIFY(!review.isEmpty());
    QCOMPARE(review.value("incompatibleCount").toInt(), 1);
    const auto alternatives = review.value("alternatives").toList();
    QVERIFY(!alternatives.isEmpty());
    QVariantMap replacement;
    for (const auto& value : alternatives)
    {
        const auto item = value.toMap();
        if (item.value("mediaId") != slot.value("mediaId"))
        {
            replacement = item;
            break;
        }
    }
    QVERIFY(!replacement.isEmpty());
    const auto state = store.channel("cartoons");
    const auto savedCandidates = store.candidateSnapshot("cartoons");
    QVERIFY(!store.repairSlot("cartoons", id, "movie", 99999, 1));
    QVERIFY(!store.repairSlot("cartoons", id, "movie", 8, 1));
    store.failNextCommitForTest();
    QVERIFY(!store.repairSlot(
        "cartoons", id, replacement.value("mediaType").toString(), replacement.value("mediaId").toInt(), 1));
    QCOMPARE(store.channel("cartoons"), state);
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), schedule);
    QVERIFY(store.repairSlot(
        "cartoons", id, replacement.value("mediaType").toString(), replacement.value("mediaId").toInt(), 1));
    auto expected = schedule;
    auto changed = slot;
    for (const auto& key : QStringList{"mediaType", "mediaId", "title"})
        changed[key] = replacement.value(key);
    changed["status"] = "ready";
    expected[index] = changed;
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), expected);
    QCOMPARE(store.candidateSnapshot("cartoons"), savedCandidates);
    QVERIFY(!store.repairSlot("cartoons", id, QString(), 0, 1));
    QVERIFY(store.repairPreview("cartoons", id, 1, Now).isEmpty());
    QVERIFY(store.repairSlot("cartoons", id, QString(), 0, 2));
    changed["status"] = "unavailable";
    expected[index] = changed;
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), expected);
    auto finalState = store.channel("cartoons");
    finalState["revision"] = state.value("revision");
    QCOMPARE(finalState, state);
}
void
GuideTests::virtualClockPausesWhileProfileIsOff()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("guide.sqlite");
    auto def = definition();
    def["clock"] = "pause-when-off";
    QVariantMap paused;
    {
        GuideStore store(path);
        QVERIFY(store.createLocal(def, media(), Now));
        paused = store.tuneTarget("cartoons", Now + 800);
        QVERIFY(store.setActive(false, Now + 800));
        paused["displayEndUtc"] = paused.value("endUtc").toLongLong() + 12 * 3600 -
                                  800; // wall projection shifts while broadcast clock is paused
        QCOMPARE(store.tuneTarget("cartoons", Now + 12 * 3600), paused);
    }
    GuideStore store(path);
    QCOMPARE(store.tuneTarget("cartoons", Now + 12 * 3600), paused);
    QVERIFY(store.setActive(true, Now + 12 * 3600));
    QCOMPARE(store.tuneTarget("cartoons", Now + 12 * 3600), paused);
    QCOMPARE(store.tuneTarget("cartoons", Now + 12 * 3600 + 10).value("offsetSeconds").toLongLong(),
             paused.value("offsetSeconds").toLongLong() + 10);
    QVERIFY(!store.setActive(false, Now - 1));
}
void
GuideTests::unknownDatabaseIsNeverRewritten()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("unknown.sqlite");
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", "unknown-guide");
        db.setDatabaseName(path);
        QVERIFY(db.open());
        {
            QSqlQuery q(db);
            QVERIFY(q.exec("CREATE TABLE personal_data (value TEXT)"));
            QVERIFY(q.exec("PRAGMA user_version=77"));
        }
        db.close();
    }
    QSqlDatabase::removeDatabase("unknown-guide");
    const auto before = bytes(path);
    QVERIFY(!before.isEmpty());
    {
        GuideStore store(path);
        QVERIFY(!store.ready());
        QVERIFY(!store.errorString().isEmpty());
    }
    QCOMPARE(bytes(path), before);
}
void
GuideTests::corruptKnownDatabaseIsNeverRewritten()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("corrupt.sqlite");
    {
        GuideStore store(path);
        QVERIFY(store.createLocal(definition(), media(), Now, 1));
    }
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", "corrupt-guide");
        db.setDatabaseName(path);
        QVERIFY(db.open());
        {
            QSqlQuery q(db);
            QVERIFY(q.exec("UPDATE channels SET definition='{}'"));
            QVERIFY(q.exec("PRAGMA wal_checkpoint(TRUNCATE)"));
        }
        db.close();
    }
    QSqlDatabase::removeDatabase("corrupt-guide");
    const auto before = bytes(path);
    QVERIFY(!before.isEmpty());
    {
        GuideStore store(path);
        QVERIFY(!store.ready());
        QVERIFY(store.errorString().contains("preserved"));
    }
    QCOMPARE(bytes(path), before);
}
void
GuideTests::cancelledTransactionsAndInterruptedVirtualClock()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("guide.sqlite");
    auto def = definition();
    def["clock"] = "pause-when-off";
    {
        GuideStore store(path);
        store.setCancellationCheck(
            []
            {
                return true;
            });
        QVERIFY(!store.createLocal(def, media(), Now));
        QVERIFY(store.channels().isEmpty());
        store.setCancellationCheck({});
        QVERIFY(store.createLocal(def, media(), Now));
        QVERIFY(store.setActive(true, Now + 800)); // durable checkpoint; simulate crash without shutdown checkpoint
        QVERIFY(store.setMetadata("cartoons", {{"name", "Renamed"}, {"number", 202}}, 1));
        QCOMPARE(store.channel("cartoons").value("name").toString(), QString("Renamed"));
        QVERIFY(!store.setMetadata("cartoons", {{"name", "Stale"}}, 1));
        QVERIFY(!store.setMetadata("cartoons", {{"number", true}}, 2));
    }
    GuideStore reopened(path);
    QVERIFY(reopened.resumeClocks(Now + 12 * 3600));
    const auto target = reopened.tuneTarget("cartoons", Now + 12 * 3600);
    QCOMPARE(target.value("clockUtc").toLongLong(), Now + 800);
    QCOMPARE(reopened.channel("cartoons").value("number").toInt(), 202);
}
void
GuideTests::intervalOverlapRejectedAtDatabaseBoundary()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("guide.sqlite");
    GuideStore store(path);
    QVERIFY(store.createLocal(definition(), media(), Now, 1));
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", "overlap-guide");
        db.setDatabaseName(path);
        QVERIFY(db.open());
        {
            QSqlQuery q(db);
            q.prepare("INSERT INTO slots VALUES('intruder','cartoons','movie',1,'Overlap',?,?,'ready')");
            q.addBindValue(Now + 1);
            q.addBindValue(Now + 20);
            QVERIFY(!q.exec());
            QVERIFY(q.lastError().text().contains("overlapping"));
        }
        db.close();
    }
    QSqlDatabase::removeDatabase("overlap-guide");
}
void
GuideTests::rollingMaintenancePreservesSlotsAndCatchesUpAfterLongOutage()
{
    QTemporaryDir dir;
    GuideStore store(dir.filePath("guide.sqlite"));
    QVERIFY(store.createLocal(definition(), media(), Now));
    const auto committed = store.programs("cartoons", Now + 5 * Day, Now + 7 * Day, 1000);
    QVERIFY(store.maintain("cartoons", Now + 5 * Day, 1));
    QCOMPARE(store.programs("cartoons", Now + 5 * Day, Now + 7 * Day, 1000), committed);
    QVERIFY(!store.tuneTarget("cartoons", Now + 11 * Day).isEmpty());
    QVERIFY(store.programs("cartoons", Now, Now + 2 * Day).isEmpty());
    const auto future = store.programs("cartoons", Now + 5 * Day, Now + 12 * Day, 1000);
    store.failNextCommitForTest();
    QVERIFY(!store.maintain("cartoons", Now + 6 * Day, 1));
    QCOMPARE(store.programs("cartoons", Now + 5 * Day, Now + 12 * Day, 1000), future);
    QVERIFY(!store.maintain("cartoons", Now + 6 * Day, 2));
    // A year offline must not materialize a year's missing historical slots.
    QVERIFY2(store.maintain("cartoons", Now + 400 * Day, 1), qPrintable(store.errorString()));
    QVERIFY(!store.tuneTarget("cartoons", Now + 400 * Day + 723).isEmpty());
    QVERIFY(!store.tuneTarget("cartoons", Now + 406 * Day).isEmpty());
    const auto first = store.programs("cartoons", Now + 398 * Day, Now + 407 * Day, 1000);
    QVERIFY(!first.isEmpty());
    QVERIFY(first.size() < 1000);
    QVERIFY(store.maintain("cartoons", Now + 400 * Day, 1));
    QCOMPARE(store.programs("cartoons", Now + 398 * Day, Now + 407 * Day, 1000), first);
    auto paused = definition("paused", 102);
    paused["clock"] = "pause-when-off";
    QVERIFY(store.createLocal(paused, media(), Now, 1));
    QVERIFY(store.setActive(false, Now + 700));
    QVERIFY(store.maintain("paused", Now + 400 * Day, 1));
    QCOMPARE(store.tuneTarget("paused", Now + 400 * Day).value("clockUtc").toLongLong(), Now + 700);
}
void
GuideTests::pvrGenerationIsAtomicAndPreservesUserOverrides()
{
    QTemporaryDir dir;
    GuideStore store(dir.filePath("guide.sqlite"));
    const auto entry = [](int kodi, int unique, int number)
    {
        const auto id = "pvr-" + QString::fromLatin1(
                                     QCryptographicHash::hash(QByteArray("kodi-pvr:9:") + QByteArray::number(unique),
                                                              QCryptographicHash::Sha256)
                                         .toHex());
        const QVariantMap def{{"schemaVersion", 1},
                              {"id", id},
                              {"name", QString("PVR %1").arg(unique)},
                              {"number", number},
                              {"owner", "kodi-pvr"},
                              {"source",
                               QVariantMap{{"instance", "kodi-pvr"},
                                           {"channelId", kodi},
                                           {"clientId", 9},
                                           {"uniqueId", unique},
                                           {"number", number}}},
                              {"sourceAvailable", true},
                              {"refreshedUtc", Now}};
        return QVariantMap{
            {"definition", def},
            {"programs",
             QVariantList{QVariantMap{
                 {"broadcastId", "a"}, {"title", "Source program"}, {"startUtc", Now - 600}, {"endUtc", Now + 1200}}}}};
    };
    auto first = entry(11, 101, 1), second = entry(12, 102, 2);
    second["programs"] = QVariantList();
    const auto firstId = first.value("definition").toMap().value("id").toString(),
               secondId = second.value("definition").toMap().value("id").toString();
    store.failNextCommitForTest();
    QVERIFY(!store.importPvr("kodi-pvr", {first, second}, Now, {}));
    QVERIFY(store.channels().isEmpty());
    QVERIFY2(store.importPvr("kodi-pvr", {first, second}, Now, {}), qPrintable(store.errorString()));
    QCOMPARE(store.tuneTarget(firstId, Now).value("launchKind").toString(), QString("kodi_pvr"));
    QVERIFY(
        store.clockAdjustmentPreview(firstId, 60, 1, Now).isEmpty()); // Imported source time cannot be shifted locally.
    QVERIFY(!store.tuneTarget(secondId, Now).isEmpty());
    QVERIFY(store.programs(secondId, Now, Now + 1).isEmpty()); // no EPG still tunable
    const auto baseline = store.programs(firstId, Now - 600, Now + 1200);
    QVERIFY(store.setMetadata(firstId,
                              {{"name", "My station"},
                               {"number", 42},
                               {"groups", QVariantList{QString("Favorites")}},
                               {"description", "My station notes"}},
                              1));
    QVERIFY(store.setPreferences(firstId, {{"favorite", true}}, 2));
    auto invalid = first;
    auto bad = invalid.value("programs").toList();
    bad.append(bad.first());
    invalid["programs"] = bad;
    const QVariantMap revisions{{firstId, 3}, {secondId, 1}};
    QVERIFY(!store.importPvr("kodi-pvr", {invalid, second}, Now, revisions));
    QCOMPARE(store.programs(firstId, Now - 600, Now + 1200), baseline);
    auto changed = first.value("definition").toMap();
    auto source = changed.value("source").toMap();
    source["channelId"] = 99;
    changed["source"] = source;
    first["definition"] = changed;
    auto recreatedPrograms = first.value("programs").toList();
    auto recreatedProgram = recreatedPrograms[0].toMap();
    recreatedProgram["broadcastId"] = "new-kodi-database-id";
    recreatedPrograms[0] = recreatedProgram;
    first["programs"] = recreatedPrograms;
    QVERIFY(store.importPvr("kodi-pvr", {first}, Now, revisions));
    const auto updated = store.channel(firstId);
    QCOMPARE(updated.value("name").toString(), QString("My station"));
    QCOMPARE(updated.value("number").toInt(), 42);
    QVERIFY(updated.value("favorite").toBool());
    QCOMPARE(updated.value("groups").toList(), QVariantList{QString("Favorites")});
    QCOMPARE(updated.value("description").toString(), QString("My station notes"));
    QCOMPARE(store.tuneTarget(firstId, Now).value("mediaId").toInt(), 99);
    auto remapped = baseline;
    for (auto& v : remapped)
    {
        auto p = v.toMap();
        p["mediaId"] = 99;
        v = p;
    }
    QCOMPARE(store.programs(firstId, Now - 600, Now + 1200), remapped); // stable source broadcast IDs/times
    QVERIFY(!store.channel(secondId).value("sourceAvailable").toBool());
    QVERIFY(store.tuneTarget(secondId, Now).isEmpty());
    QVERIFY(!store.importPvr("kodi-pvr", {first, second}, Now, revisions)); // stale preview
    const QVariantMap current{{firstId, 4}, {secondId, 2}};
    QVERIFY(store.importPvr("kodi-pvr", {first, second}, Now, current));
    QVERIFY(!store.tuneTarget(secondId, Now).isEmpty());
    QVERIFY(!store.maintain(firstId, Now, 5)); // source is its only scheduler
}
void
GuideTests::regenerationRequiresCurrentReviewAndPreservesAiringProgram()
{
    QTemporaryDir dir;
    GuideStore store(dir.filePath("guide.sqlite"));
    QVERIFY(store.createLocal(definition(), media(), Now, 1));
    const auto original = store.programs("cartoons", Now, Now + Day, 1000);
    const auto airing = original.first().toMap();
    auto def = definition();
    def["rule"] = QVariantMap{{"field", "mediaType"}, {"op", "is"}, {"value", "movie"}};
    QVERIFY(store.updateRules(def, media(), 1));
    const auto review = store.regenerationPreview("cartoons", Now + 100);
    QVERIFY(!review.isEmpty());
    QCOMPARE(review.value("fromUtc"), airing.value("endUtc"));
    store.failNextCommitForTest();
    QVERIFY(!store.regenerate("cartoons", review, Now + 101));
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), original);
    QVERIFY(!store.regenerate("cartoons", review, airing.value("endUtc").toLongLong() + 1));
    QCOMPARE(store.programs("cartoons", Now, Now + Day, 1000), original);
    QVERIFY2(store.regenerate("cartoons", review, Now + 102), qPrintable(store.errorString()));
    const auto replaced = store.programs("cartoons", Now, Now + Day, 1000);
    QCOMPARE(replaced.first().toMap(), airing);
    for (int i = 1; i < replaced.size(); ++i)
    {
        QCOMPARE(replaced[i].toMap().value("mediaType").toString(), QString("movie"));
        QCOMPARE(replaced[i - 1].toMap().value("endUtc"), replaced[i].toMap().value("startUtc"));
    }
    QVERIFY(replaced[1].toMap().value("id") != original[1].toMap().value("id"));
    QVERIFY(!store.regenerate("cartoons", review, Now + 103)); // accepted review cannot be reused
    QCOMPARE(store.candidateSnapshot("cartoons").size(), 4);
    QCOMPARE(store.definition("cartoons"), def);
}
QTEST_GUILESS_MAIN(GuideTests)
#include "tst_guide.moc"
