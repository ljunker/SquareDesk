// Unit tests for the evening planner (eveningplanner.h, issue #47): what it says about a plan,
//   the time model of a tip, and turning a playlist into tips and back.

#include "eveningplanner.h"

#include <QtTest>

namespace {

const qint64 kMinute = 60 * 1000;

// 2026-12-17 (a Thursday), 19:00 local time
QDateTime evening()
{
    return QDateTime(QDate(2026, 12, 17), QTime(19, 0));
}

PlannedSong patter(const QString &name, double bpm = 126.0)
{
    PlannedSong song;
    song.row = {"/patter/" + name + ".mp3", "0", "0"};
    song.kind = PlannedSong::Patter;
    song.durationMS = 3 * kMinute; // must not matter: patter is looped
    song.bpm = bpm;
    song.hasPlannerTag = true;
    return song;
}

PlannedSong singing(const QString &name, qint64 durationMS = 3 * kMinute + 30 * 1000,
                    const QDateTime &lastPlayedHere = QDateTime())
{
    PlannedSong song;
    song.row = {"/singing/" + name + ".mp3", "0", "100%"};
    song.kind = PlannedSong::Singing;
    song.durationMS = durationMS;
    song.lastPlayedHere = lastPlayedHere;
    song.hasPlannerTag = true;
    return song;
}

PlannedTip tip(const QList<PlannedSong> &songs, int number = 0)
{
    PlannedTip t;
    if (number > 0) {
        t.marker = {QString("/xtras/--- Tip %1 ---.mp3").arg(number), "0", "0"};
    }
    t.songs = songs;
    return t;
}

// The findings, one line each, so that a failing test shows all of them:
//   "W 1/0 Already in tip 1."  (W = warning, I = info; tip/song, -1 = none)
QStringList lines(const PlanSummary &summary)
{
    QStringList result;
    for (const PlanFinding &f : summary.findings) {
        result.append(QString("%1 %2/%3 %4")
                          .arg(f.severity == PlanFinding::Warning ? "W" : "I")
                          .arg(f.tip)
                          .arg(f.song)
                          .arg(f.text));
    }
    return result;
}

QStringList check(const QList<PlannedTip> &tips, qint64 budgetMS = 0)
{
    return lines(checkEveningPlan(tips, budgetMS, evening()));
}

} // namespace

class TestEveningPlanner : public QObject
{
    Q_OBJECT

private slots:
    void markerPath_data();
    void markerPath();

    void goodTipHasNoFindings();
    void recentSingingCalls_data();
    void recentSingingCalls();
    void recentPatterIsFine();
    void notInPool();
    void sameSongTwice();
    void tipStructure();

    void tipTime();
    void tipRunsOver();
    void shortBreak();
    void unknownSingingLength();
    void budget();

    void sameTempo();
    void unknownBpmEndsRun();

    void playlistRoundTrip();
    void songsBeforeFirstMarker();

    void tags();
    void kindForType();
    void bpmFromTempo();
    void songIndex();

    void compareWithPlays();
    void compareSongTwice();
    void tipsFromWhatWasPlayed();
    void windowForPlays();
};

void TestEveningPlanner::markerPath_data()
{
    QTest::addColumn<QString>("path");
    QTest::addColumn<bool>("marker");

    QTest::newRow("dashes") << "/xtras/--- Tip 1 ---.mp3" << true;
    QTest::newRow("equals, no extension") << "/xtras/=====" << true;
    QTest::newRow("underscores") << "/a/___.m4a" << true;
    QTest::newRow("plus") << "+++ break" << true;
    QTest::newRow("song") << "/patter/RIV 307 - Going to Ceili.mp3" << false;
    QTest::newRow("two dashes") << "/singing/ESP -- 1041.mp3" << false;
    QTest::newRow("dashes only in the folder") << "/---/song.mp3" << false;
}

void TestEveningPlanner::markerPath()
{
    QFETCH(QString, path);
    QFETCH(bool, marker);
    QCOMPARE(isPlaylistMarkerPath(path), marker);
}

void TestEveningPlanner::goodTipHasNoFindings()
{
    const PlanSummary summary = checkEveningPlan({tip({patter("A"), singing("B")}, 1)}, 0, evening());
    QCOMPARE(lines(summary), QStringList());
    QCOMPARE(summary.plannedMS, 15 * kMinute);
    QCOMPARE(summary.tipsThatFit, -1);
}

void TestEveningPlanner::recentSingingCalls_data()
{
    QTest::addColumn<QDateTime>("lastPlayed");
    QTest::addColumn<QStringList>("findings");

    const QDateTime e = evening();
    QTest::newRow("never") << QDateTime() << QStringList();
    QTest::newRow("27 days ago") << e.addDays(-27)
                                 << QStringList{"W 0/1 Played here 27 days ago (2026-11-20)."};
    QTest::newRow("28 days ago is not recent") << e.addDays(-28) << QStringList();
    QTest::newRow("yesterday") << e.addDays(-1).addSecs(3 * 3600) << QStringList{"W 0/1 Played here yesterday."};
    QTest::newRow("earlier today") << e.addSecs(-3600) << QStringList{"W 0/1 Played here earlier today."};
    QTest::newRow("at the evening itself") << e.addSecs(1800) << QStringList();
}

void TestEveningPlanner::recentSingingCalls()
{
    QFETCH(QDateTime, lastPlayed);
    QFETCH(QStringList, findings);
    QCOMPARE(check({tip({patter("A"), singing("B", 3 * kMinute, lastPlayed)}, 1)}), findings);
}

void TestEveningPlanner::recentPatterIsFine()
{
    PlannedSong p = patter("A");
    p.lastPlayedHere = evening().addDays(-7);
    QCOMPARE(check({tip({p, singing("B")}, 1)}), QStringList());
}

void TestEveningPlanner::notInPool()
{
    PlannedSong s = singing("B");
    s.hasPlannerTag = false;
    QCOMPARE(check({tip({patter("A"), s}, 1)}),
             QStringList{"W 0/1 Not in the planner pool: the song lacks the planner tag."});
}

void TestEveningPlanner::sameSongTwice()
{
    QCOMPARE(check({tip({patter("A"), singing("B")}, 1), tip({patter("C"), singing("B")}, 2)}),
             QStringList{"W 1/1 Already in tip 1."});
    QCOMPARE(check({tip({patter("A"), singing("B"), singing("B")}, 1)}),
             QStringList({"W 0/2 Twice in this tip.", "I 0/-1 2 singing calls.", "I 0/-1 Only 1:00 of break."}));
}

void TestEveningPlanner::tipStructure()
{
    QCOMPARE(check({tip({}, 1), tip({singing("B")}, 2), tip({patter("A")}, 3)}),
             QStringList({"I 0/-1 Empty tip.", "I 1/-1 No patter.", "I 2/-1 No singing call."}));
}

void TestEveningPlanner::tipTime()
{
    // 7 minutes of patter (not the file's 3) + the singing call's length; no break counted
    QCOMPARE(tipContentMS(tip({patter("A"), singing("B", 4 * kMinute)})), 11 * kMinute);

    PlannedTip longPatter = tip({patter("A"), singing("B", 4 * kMinute)});
    longPatter.patterMinutes = 8;
    QCOMPARE(tipContentMS(longPatter), 12 * kMinute);

    QCOMPARE(tipContentMS(tip({singing("B", 4 * kMinute)})), 4 * kMinute); // no patter, no patter time
    QCOMPARE(tipContentMS(tip({})), qint64(0));

    PlannerParams params;
    params.patterMinutes = 8;
    QCOMPARE(tipContentMS(tip({patter("A"), singing("B", 4 * kMinute)}), params), 12 * kMinute);
}

void TestEveningPlanner::tipRunsOver()
{
    PlannedTip t = tip({patter("A"), singing("B", 8 * kMinute)}, 1);
    t.patterMinutes = 8;
    const PlanSummary summary = checkEveningPlan({t}, 0, evening());
    QCOMPARE(lines(summary), QStringList{"W 0/-1 Runs 1:00 over its 15 minutes."});
    QCOMPARE(summary.plannedMS, 16 * kMinute); // the tip takes longer than its slot
}

void TestEveningPlanner::shortBreak()
{
    QCOMPARE(check({tip({patter("A"), singing("B", 6 * kMinute + 30 * 1000)}, 1)}),
             QStringList{"I 0/-1 Only 1:30 of break."});
    QCOMPARE(check({tip({patter("A"), singing("B", 6 * kMinute)}, 1)}), QStringList()); // exactly 2 minutes
}

void TestEveningPlanner::unknownSingingLength()
{
    const PlanSummary summary = checkEveningPlan({tip({patter("A"), singing("B", 0)}, 1)}, 0, evening());
    QCOMPARE(summary.assumedDurations, 1);
    QCOMPARE(lines(summary),
             QStringList{"I -1/-1 1 singing call of unknown length counted as 4 minutes each."});
    QCOMPARE(tipContentMS(tip({patter("A"), singing("B", 0)})), 11 * kMinute);
}

void TestEveningPlanner::budget()
{
    const QList<PlannedTip> three = {tip({patter("A", 120), singing("B")}, 1),
                                     tip({patter("C", 126), singing("D")}, 2),
                                     tip({patter("E", 132), singing("F")}, 3)};

    PlanSummary summary = checkEveningPlan(three, 30 * kMinute, evening());
    QCOMPARE(summary.tipsThatFit, 2);
    QCOMPARE(lines(summary), QStringList{"W -1/-1 The plan takes 0:45 h, the evening has 0:30 h."});

    summary = checkEveningPlan(three, 45 * kMinute, evening());
    QCOMPARE(lines(summary), QStringList());

    summary = checkEveningPlan(three, 150 * kMinute, evening());
    QCOMPARE(summary.tipsThatFit, 10);
    QCOMPARE(lines(summary), QStringList{"I -1/-1 Room for 7 more tips."});

    summary = checkEveningPlan(three, 60 * kMinute, evening());
    QCOMPARE(lines(summary), QStringList{"I -1/-1 Room for 1 more tip."});

    QCOMPARE(check({}, 0), QStringList());
}

void TestEveningPlanner::sameTempo()
{
    const QList<PlannedTip> tips = {tip({patter("A", 126), singing("B")}, 1),
                                    tip({patter("C", 127), singing("D")}, 2),
                                    tip({patter("E", 128), singing("F")}, 3),
                                    tip({patter("G", 120), singing("H")}, 4),
                                    tip({patter("I", 121), singing("J")}, 5)};
    QCOMPARE(check(tips), QStringList{"I 0/-1 Tips 1-3 all have patter at about 127 BPM."});

    // two in a row are fine
    QCOMPARE(check(tips.mid(1, 3)), QStringList());
}

void TestEveningPlanner::unknownBpmEndsRun()
{
    const QList<PlannedTip> tips = {tip({patter("A", 126), singing("B")}, 1),
                                    tip({patter("C", 0), singing("D")}, 2),
                                    tip({patter("E", 126), singing("F")}, 3),
                                    tip({patter("G", 126), singing("H")}, 4)};
    const PlanSummary summary = checkEveningPlan(tips, 0, evening());
    QCOMPARE(summary.unknownBpm, 1);
    QCOMPARE(lines(summary), QStringList{"I -1/-1 1 patter without a BPM, left out of the tempo check."});
}

void TestEveningPlanner::playlistRoundTrip()
{
    const QList<PlaylistCsvRow> rows = {
        {"/xtras/--- Tip 1 ---.mp3", "0", "0"},
        {"/patter/A.mp3", "0", "125"},
        {"/singing/B.mp3", "-1", "100%"},
        {"/xtras/--- Tip 2 ---.mp3", "0", "0"},
        {"/xtras/--- Tip 3 ---.mp3", "0", "0"},
        {"/patter/C.mp3", "1", "128"},
    };
    const auto songFor = [](const PlaylistCsvRow &row) {
        PlannedSong song;
        song.kind = row.path.startsWith("/patter/") ? PlannedSong::Patter : PlannedSong::Singing;
        song.row = {"overwritten", "x", "x"};
        return song;
    };

    const QList<PlannedTip> tips = tipsFromPlaylistRows(rows, songFor);
    QCOMPARE(tips.size(), 3);
    QCOMPARE(tips[0].marker, rows[0]);
    QCOMPARE(tips[0].songs.size(), 2);
    QCOMPARE(tips[0].songs[0].kind, PlannedSong::Patter);
    QCOMPARE(tips[0].songs[1].kind, PlannedSong::Singing);
    QCOMPARE(tips[0].songs[1].row, rows[2]); // the row is the playlist's, not songFor's
    QCOMPARE(tips[1].songs.size(), 0);
    QCOMPARE(tips[2].songs.size(), 1);

    QCOMPARE(playlistRowsFromTips(tips), rows);
}

void TestEveningPlanner::songsBeforeFirstMarker()
{
    const QList<PlaylistCsvRow> rows = {
        {"/patter/A.mp3", "0", "0"},
        {"/xtras/=== Tip ===.mp3", "0", "0"},
        {"/singing/B.mp3", "0", "0"},
    };
    const QList<PlannedTip> tips = tipsFromPlaylistRows(rows, nullptr);
    QCOMPARE(tips.size(), 2);
    QVERIFY(tips[0].marker.path.isEmpty());
    QCOMPARE(tips[0].songs.size(), 1);
    QCOMPARE(tips[0].songs[0].kind, PlannedSong::Other); // no songFor: nothing known
    QCOMPARE(playlistRowsFromTips(tips), rows);
}

void TestEveningPlanner::tags()
{
    QVERIFY(tagsContain("planner fast", "planner"));
    QVERIFY(tagsContain("fast  Planner", "planner"));   // case, double space
    QVERIFY(tagsContain("planner", " planner "));
    QVERIFY(!tagsContain("planners fast", "planner"));  // whole tags only
    QVERIFY(!tagsContain("", "planner"));
    QVERIFY(!tagsContain("planner", ""));
}

void TestEveningPlanner::kindForType()
{
    const QStringList patter = {"patter"};
    const QStringList singing = {"singing", "singing calls"};
    QCOMPARE(plannedKindForType("patter", patter, singing), PlannedSong::Patter);
    QCOMPARE(plannedKindForType("Singing", patter, singing), PlannedSong::Singing);
    QCOMPARE(plannedKindForType("singing calls", patter, singing), PlannedSong::Singing);
    QCOMPARE(plannedKindForType("vocals", patter, singing), PlannedSong::Other);
    QCOMPARE(plannedKindForType("", patter, {""}), PlannedSong::Other); // an empty type name matches nothing
}

void TestEveningPlanner::bpmFromTempo()
{
    QCOMPARE(plannedBpm(126, false), 126.0);
    QCOMPARE(plannedBpm(100, true), 0.0);
    QCOMPARE(plannedBpm(0, false), 0.0);
}

void TestEveningPlanner::songIndex()
{
    PlannerSongIndex index;
    PlannedSong untagged = singing("Z");
    untagged.hasPlannerTag = false;
    PlannedSong vocal = singing("V");
    vocal.kind = PlannedSong::Other;
    index.add(singing("b"));
    index.add(untagged);
    index.add(vocal);
    index.add(patter("C"));
    index.add(singing("A"));
    index.sortPool();

    QCOMPARE(index.pool, QStringList({"/patter/C.mp3", "/singing/A.mp3", "/singing/b.mp3", "/singing/V.mp3"}));

    // a playlist row keeps its own pitch and tempo
    const PlannedSong a = index.songFor({"/singing/A.mp3", "-2", "98%"});
    QCOMPARE(a.kind, PlannedSong::Singing);
    QVERIFY(a.hasPlannerTag);
    QCOMPARE(a.row, PlaylistCsvRow({"/singing/A.mp3", "-2", "98%"}));

    const PlannedSong gone = index.songFor({"/singing/gone.mp3", "0", "0"});
    QCOMPARE(gone.kind, PlannedSong::Other);
    QVERIFY(!gone.hasPlannerTag);
    QCOMPARE(gone.row.path, QString("/singing/gone.mp3"));
}

static QList<PlayedSong> plays(const QStringList &paths)
{
    QList<PlayedSong> result;
    QDateTime when = evening();
    for (const QString &path : paths) {
        result.append({path, when});
        when = when.addSecs(300);
    }
    return result;
}

void TestEveningPlanner::compareWithPlays()
{
    const QList<PlannedTip> plan = {tip({patter("A"), singing("B")}, 1), tip({patter("C"), singing("D")}, 2)};
    const PlanComparison c = comparePlanWithPlays(plan, plays({"/patter/A.mp3", "/singing/B.mp3", "/patter/X.mp3",
                                                               "/singing/D.mp3", "/singing/Y.mp3"}));
    QCOMPARE(c.played, (QList<QList<bool>>{{true, true}, {false, true}}));
    QCOMPARE(c.plannedSongs, 4);
    QCOMPARE(c.playedPlanned, 3);
    QCOMPARE(c.unplanned.size(), 2);
    QCOMPARE(c.unplanned[0].path, QString("/patter/X.mp3"));
    QCOMPARE(c.unplanned[1].path, QString("/singing/Y.mp3"));

    QCOMPARE(comparePlanWithPlays(plan, {}).playedPlanned, 0); // nothing played (yet)
}

void TestEveningPlanner::compareSongTwice()
{
    // planned once, played twice: the second play is unplanned
    PlanComparison c = comparePlanWithPlays({tip({patter("A")}, 1)}, plays({"/patter/A.mp3", "/singing/B.mp3", "/patter/A.mp3"}));
    QCOMPARE(c.played, (QList<QList<bool>>{{true}}));
    QCOMPARE(c.unplanned.size(), 2);
    QCOMPARE(c.unplanned[0].path, QString("/singing/B.mp3"));
    QCOMPARE(c.unplanned[1].path, QString("/patter/A.mp3"));
    QCOMPARE(c.unplanned[1].when, evening().addSecs(600));

    // loaded twice in a row: one play
    c = comparePlanWithPlays({tip({patter("A")}, 1)}, plays({"/patter/A.mp3", "/patter/A.mp3"}));
    QCOMPARE(c.played, (QList<QList<bool>>{{true}}));
    QVERIFY(c.unplanned.isEmpty());

    // planned twice, played once: the first one in the plan counts
    c = comparePlanWithPlays({tip({patter("A")}, 1), tip({patter("A")}, 2)}, plays({"/patter/A.mp3"}));
    QCOMPARE(c.played, (QList<QList<bool>>{{true}, {false}}));
    QVERIFY(c.unplanned.isEmpty());
}

void TestEveningPlanner::tipsFromWhatWasPlayed()
{
    const auto songFor = [](const PlaylistCsvRow &row) {
        PlannedSong song;
        song.row = {row.path, "1", "125"};
        song.kind = row.path.startsWith("/patter/")    ? PlannedSong::Patter
                    : row.path.startsWith("/singing/") ? PlannedSong::Singing
                                                       : PlannedSong::Other;
        return song;
    };
    const auto marker = [](int n) { return QString("/xtras/--- Tip %1 ---.mp3").arg(n); };

    const QList<PlannedTip> tips = tipsFromPlays(plays({"/xtras/Warmup.mp3", "/patter/A.mp3", "/patter/A.mp3",
                                                        "/patter/B.mp3", "/singing/C.mp3", "/patter/D.mp3",
                                                        "/singing/E.mp3", "/singing/F.mp3", "/patter/G.mp3"}),
                                                 songFor, marker);
    QStringList shape;
    for (const PlannedTip &t : tips) {
        QStringList names;
        for (const PlannedSong &s : t.songs) {
            names.append(QFileInfo(s.row.path).completeBaseName());
        }
        shape.append(QFileInfo(t.marker.path).completeBaseName() + ": " + names.join(" "));
    }
    QCOMPARE(shape, QStringList({"--- Tip 1 ---: Warmup A B C", "--- Tip 2 ---: D E F", "--- Tip 3 ---: G"}));
    QCOMPARE(tips[0].songs[1].row, PlaylistCsvRow({"/patter/A.mp3", "1", "125"})); // pitch and tempo from songFor

    QVERIFY(tipsFromPlays({}, songFor, marker).isEmpty());
}

void TestEveningPlanner::windowForPlays()
{
    QDateTime from, to;
    playWindow(evening(), 150 * kMinute, from, to);
    QCOMPARE(from, QDateTime(QDate(2026, 12, 17), QTime(18, 0)));
    QCOMPARE(to, QDateTime(QDate(2026, 12, 17), QTime(23, 30)));

    playWindow(QDateTime(QDate(2026, 12, 17), QTime(0, 0)), 0, from, to);
    QCOMPARE(from, QDateTime(QDate(2026, 12, 17), QTime(0, 0)));
    QCOMPARE(to, QDateTime(QDate(2026, 12, 18), QTime(0, 0)));
}

QTEST_GUILESS_MAIN(TestEveningPlanner)
#include "tst_eveningplanner.moc"
