// Unit tests for matching audio filenames to cuesheet filenames (cuesheetmatcher.h, issues #5
//   and #16).
//
//   The cases pin down today's scores, so that a change to the matcher shows exactly which
//   pairs it moves.  The Cuesheet Matching Debug dialog (Help menu) prints every step for a pair.

#include "cuesheetmatcher.h"

#include <QtTest>

namespace {

// A few entries of the label table, in the form the app loads it (lower-case name -> ID).
QMultiMap<QString, QString> labels()
{
    QMultiMap<QString, QString> m;
    m.insert("rhythm", "rr");
    m.insert("rhythm records", "rr");
    m.insert("riverboat", "riv");
    m.insert("elite", "esp");
    return m;
}

} // namespace

class TestCuesheetMatcher : public QObject
{
    Q_OBJECT

private slots:
    void score_data();
    void score();

    void letterSuffixScoresBelowExactMatch();
    void scoreIsSymmetricForExactMatches();
    void debugOutputDescribesSteps();
};

void TestCuesheetMatcher::score_data()
{
    QTest::addColumn<QString>("song");
    QTest::addColumn<QString>("cuesheet");
    QTest::addColumn<int>("expected");

    // Exact, after normalizing
    QTest::newRow("identical") << "ESP 1041 - All Of Me" << "ESP 1041 - All Of Me" << 100;
    QTest::newRow("case") << "esp 1041 - all of me" << "ESP 1041 - All Of Me" << 100;
    QTest::newRow("parentheses") << "RIV 307 - Going to Ceili (Patter)" << "RIV 307 - Going to Ceili" << 100;
    QTest::newRow("extra whitespace") << "RIV  307 -  Going to Ceili" << "RIV 307 - Going to Ceili" << 100;
    QTest::newRow("cuesheet .2") << "ESP 1041 - All Of Me" << "ESP 1041 - All Of Me.2" << 100;
    QTest::newRow("New Beat NB-") << "Only You - NB-303" << "Only You - NB 303" << 100;

    // Letter suffix on the label number (#16): matches, a little below an exact match
    QTest::newRow("B side, space") << "RR 103B - Rocky Top" << "RR 103 - Rocky Top" << 95;
    QTest::newRow("B side, no space") << "RR103B - Rocky Top" << "RR103 - Rocky Top" << 95;
    QTest::newRow("B side, space on one side") << "RR103B - Rocky Top" << "RR 103 - Rocky Top" << 89;
    QTest::newRow("lower-case suffix") << "RR 103b - Rocky Top" << "RR103 - Rocky Top" << 89;
    QTest::newRow("dash before suffix") << "RR 103-B - Rocky Top" << "RR 103 - Rocky Top" << 89;
    QTest::newRow("flip suffix") << "ESP 1041F - All Of Me" << "ESP 1041 - All Of Me" << 95;
    QTest::newRow("two-letter suffix") << "ESP 1041AB - All Of Me" << "ESP 1041 - All Of Me" << 95;
    QTest::newRow("suffix on cuesheet") << "RR 103 - Rocky Top" << "RR 103B - Rocky Top" << 95;
    QTest::newRow("suffix, reversed order") << "Rocky Top - RR 103B" << "RR 103 - Rocky Top" << 95;
    QTest::newRow("suffix, longer title") << "RR 103B - Rocky Top" << "RR 103 - Rocky Top Tennessee" << 71;
    QTest::newRow("suffix, label name") << "RR 103B - Rocky Top" << "Rhythm 103 - Rocky Top Tennessee" << 71;

    // Label numbers: dashes and leading zeros don't matter, other digits do
    QTest::newRow("dash between label and number") << "RR-103B - Rocky Top" << "RR 103 - Rocky Top" << 95;
    QTest::newRow("leading zero") << "RR 0103 - Rocky Top" << "RR 103 - Rocky Top" << 95;
    QTest::newRow("other number, same title") << "RR 104 - Rocky Top" << "RR 103 - Rocky Top" << 54;
    QTest::newRow("extra digit, same title") << "RR 1031 - Rocky Top" << "RR 103 - Rocky Top" << 54;

    // Word containment
    QTest::newRow("short words are ignored")
        << "RIV 426 - Lion Sleeps Tonight" << "RIV 426 - Lion Sleeps Tonight MS" << 95;
    QTest::newRow("typo in a word") << "RIV 426 - Lion Sleps Tonight" << "RIV 426 - Lion Sleeps Tonight" << 95;
    QTest::newRow("swapped letters") << "RIV 426 - Lion Sleeps Tonihgt" << "RIV 426 - Lion Sleeps Tonight" << 95;

    // Label and number, plus the title
    QTest::newRow("one more title word") << "RIV 426 - Lion Sleeps Tonight Remix" << "RIV 426 - Lion Sleeps Tonight" << 76;
    QTest::newRow("label name vs ID")
        << "Riverboat 426 - The Lion Sleeps Tonight" << "RIV 426 - Lion Sleeps Tonite Again" << 63;
    QTest::newRow("reversed order")
        << "Lion Sleeps Tonight - RIV 426" << "RIV 426 - Lion Sleeps Tonite Again" << 63;

    // No match
    QTest::newRow("different song") << "ESP 1041 - All Of Me" << "RIV 426 - Lion Sleeps Tonight" << 0;
    QTest::newRow("same number, other label") << "ESP 426 - Blue Moon" << "RIV 426 - Lion Sleeps Tonight" << 0;
    QTest::newRow("same label, other song") << "RR 103 - Rocky Top" << "RR 158 - Rocky Road" << 0;
}

void TestCuesheetMatcher::score()
{
    QFETCH(QString, song);
    QFETCH(QString, cuesheet);
    QFETCH(int, expected);
    QCOMPARE(cuesheetMatchScore(song, cuesheet, labels()), expected);
}

void TestCuesheetMatcher::letterSuffixScoresBelowExactMatch()
{
    const int exact = cuesheetMatchScore("RR 103 - Rocky Top", "RR 103 - Rocky Top", labels());
    const int suffix = cuesheetMatchScore("RR 103B - Rocky Top", "RR 103 - Rocky Top", labels());
    QVERIFY(suffix > 0);
    QVERIFY(suffix < exact);
}

void TestCuesheetMatcher::scoreIsSymmetricForExactMatches()
{
    QCOMPARE(cuesheetMatchScore("A - B C D", "a - b c d"), 100);
    QCOMPARE(cuesheetMatchScore("a - b c d", "A - B C D"), 100);
}

void TestCuesheetMatcher::debugOutputDescribesSteps()
{
    QStringList log;
    const int score = cuesheetMatchScore("RR 103B - Rocky Top", "RR 103 - Rocky Top", labels(), &log);
    QCOMPARE(score, 95);
    QVERIFY(!log.isEmpty());
    QVERIFY(log.first().contains("SCORING DEBUG"));
    QVERIFY(log.join('\n').contains("SCORE: 95"));

    // No log, same score.
    QCOMPARE(cuesheetMatchScore("RR 103B - Rocky Top", "RR 103 - Rocky Top", labels()), score);
}

QTEST_GUILESS_MAIN(TestCuesheetMatcher)
#include "tst_cuesheetmatcher.moc"
