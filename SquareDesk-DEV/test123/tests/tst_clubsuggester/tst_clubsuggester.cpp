// Unit tests for suggesting Clubs from play history (clubsuggester.h, issue #1814).
//
//   For running the suggester against a real SquareDesk.sqlite3 and comparing its suggestions
//   with the clubs already there, use the harness in ../../clubsuggester_test instead.

#include "clubsuggester.h"

#include <QtTest>

namespace {

// One night of plays: `count` songs, `every` minutes apart, starting at `start` local time.
void addNight(QList<QDateTime> &plays, const QDate &date, const QTime &start, int count, int every)
{
    for (int i = 0; i < count; ++i) {
        plays << QDateTime(date, start).addSecs(qint64(i) * every * 60).toUTC();
    }
}

// `nights` nights, `stepDays` apart, from `first` on.
QList<QDateTime> series(const QDate &first, int nights, int stepDays, const QTime &start, int count, int every)
{
    QList<QDateTime> plays;
    for (int n = 0; n < nights; ++n) {
        addNight(plays, first.addDays(qint64(n) * stepDays), start, count, every);
    }
    return plays;
}

const QDate kWednesday(2025, 1, 8);
const QDate kTuesday(2025, 1, 7);
const QDate kAsOf(2025, 8, 1);

} // namespace

class TestClubSuggester : public QObject
{
    Q_OBJECT

private slots:
    void eventsSplitAtGaps();
    void eventsNeedEnoughPlays();
    void eventsIgnorePlayOrder();

    void noPlaysNoSuggestions();
    void weeklyClub();
    void biweeklyClub();
    void twoClubsOnDifferentDays();

    void matchExistingClubMarksCoveredSuggestion();

    void clubRuleSentence_data();
    void clubRuleSentence();
};

void TestClubSuggester::eventsSplitAtGaps()
{
    QList<QDateTime> plays;
    addNight(plays, kWednesday, QTime(14, 0), 7, 12);   // 14:00 .. 15:12
    addNight(plays, kWednesday, QTime(19, 0), 8, 10);   // 19:00 .. 20:10, long after the first

    const QList<SuggestedEvent> events = eventsFromPlays(plays, ClubSuggesterParams());
    QCOMPARE(events.size(), 2);

    QCOMPARE(events[0].date, kWednesday);
    QCOMPARE(events[0].start_minutes, 14 * 60);
    QCOMPARE(events[0].plays, 7);

    QCOMPARE(events[1].date, kWednesday);
    QCOMPARE(events[1].start_minutes, 19 * 60);
    QCOMPARE(events[1].plays, 8);
    QVERIFY(events[1].end_minutes >= 20 * 60 + 10);
}

void TestClubSuggester::eventsNeedEnoughPlays()
{
    QList<QDateTime> plays;
    addNight(plays, kWednesday, QTime(19, 0), 8, 10);             // an event
    addNight(plays, kWednesday.addDays(3), QTime(10, 0), 2, 5);   // two songs: not an event
    addNight(plays, kWednesday.addDays(4), QTime(10, 0), 8, 5);   // 35 minutes: too short

    const QList<SuggestedEvent> events = eventsFromPlays(plays, ClubSuggesterParams());
    QCOMPARE(events.size(), 1);
    QCOMPARE(events[0].date, kWednesday);
}

void TestClubSuggester::eventsIgnorePlayOrder()
{
    QList<QDateTime> plays = series(kWednesday, 4, 7, QTime(19, 30), 10, 12);
    QList<QDateTime> reversed(plays.crbegin(), plays.crend());

    const QList<SuggestedEvent> a = eventsFromPlays(plays, ClubSuggesterParams());
    const QList<SuggestedEvent> b = eventsFromPlays(reversed, ClubSuggesterParams());
    QCOMPARE(a.size(), 4);
    QCOMPARE(b.size(), a.size());
    for (int i = 0; i < a.size(); ++i) {
        QCOMPARE(b[i].date, a[i].date);
        QCOMPARE(b[i].start_minutes, a[i].start_minutes);
        QCOMPARE(b[i].plays, a[i].plays);
    }
}

void TestClubSuggester::noPlaysNoSuggestions()
{
    QVERIFY(suggestClubs({}, kAsOf).isEmpty());
}

void TestClubSuggester::weeklyClub()
{
    // Every Wednesday for 30 weeks, 12 songs from 7:30 PM.
    const QList<ClubSuggestion> s = suggestClubs(series(kWednesday, 30, 7, QTime(19, 30), 12, 12), kAsOf);
    QCOMPARE(s.size(), 1);

    const ClubSuggestion &club = s.first();
    QVERIFY(club.checked);
    QCOMPARE(club.events.size(), 30);
    QCOMPARE(club.plays, 360);
    QCOMPARE(club.club.id, -1);
    QVERIFY(!club.club.name.isEmpty());

    QCOMPARE(club.club.rules.size(), 1);
    const ClubRule &rule = club.club.rules.first();
    QCOMPARE(rule.kind, int(ClubRule::Weekly));
    QCOMPARE(rule.weekday, 3);
    QCOMPARE(rule.since, kWednesday);
    QVERIFY(!rule.until.isValid());   // still meets as of kAsOf
    // The times are rounded out to the quarter hour around the plays.
    QVERIFY(rule.start_minutes <= 19 * 60 + 30);
    QVERIFY(rule.end_minutes >= 21 * 60 + 42);
    QCOMPARE(rule.start_minutes % 15, 0);
    QCOMPARE(rule.end_minutes % 15, 0);
}

void TestClubSuggester::biweeklyClub()
{
    // Every other Tuesday for 30 weeks.
    const QList<ClubSuggestion> s = suggestClubs(series(kTuesday, 15, 14, QTime(14, 0), 8, 10), kAsOf);
    QCOMPARE(s.size(), 1);
    QCOMPARE(s.first().club.rules.size(), 1);

    const ClubRule &rule = s.first().club.rules.first();
    QCOMPARE(rule.kind, int(ClubRule::Biweekly));
    QCOMPARE(rule.weekday, 2);
    QCOMPARE(rule.since, kTuesday);
}

void TestClubSuggester::twoClubsOnDifferentDays()
{
    QList<QDateTime> plays = series(kWednesday, 30, 7, QTime(19, 30), 12, 12);
    plays += series(kTuesday, 30, 7, QTime(14, 0), 8, 10);

    const QList<ClubSuggestion> s = suggestClubs(plays, kAsOf);
    QCOMPARE(s.size(), 2);

    QSet<int> weekdays;
    for (const ClubSuggestion &club : s) {
        QCOMPARE(club.club.rules.size(), 1);
        weekdays.insert(club.club.rules.first().weekday);
    }
    QCOMPARE(weekdays, QSet<int>({2, 3}));
}

void TestClubSuggester::matchExistingClubMarksCoveredSuggestion()
{
    QList<ClubSuggestion> s = suggestClubs(series(kWednesday, 30, 7, QTime(19, 30), 12, 12), kAsOf);
    QCOMPARE(s.size(), 1);

    ClubRule existingRule;
    existingRule.kind = ClubRule::Weekly;
    existingRule.weekday = 3;
    existingRule.start_minutes = 19 * 60 + 15;
    existingRule.end_minutes = 22 * 60;
    existingRule.since = QDate(2024, 1, 1);

    ClubInfo existing;
    existing.name = "Wednesday Club";
    existing.id = 7;
    existing.rules << existingRule;

    matchExistingClubs(s, {existing}, kAsOf);

    QCOMPARE(s.first().existingClubId, 7);
    QCOMPARE(s.first().existingClubName, QStringLiteral("Wednesday Club"));
    QCOMPARE(s.first().existingShare, 1.0);
    QVERIFY(!s.first().checked);   // already covered, so not suggested again
}

void TestClubSuggester::clubRuleSentence_data()
{
    QTest::addColumn<int>("kind");
    QTest::addColumn<int>("weekday");
    QTest::addColumn<int>("nth");
    QTest::addColumn<QDate>("since");
    QTest::addColumn<QDate>("until");
    QTest::addColumn<QString>("expected");

    QTest::newRow("weekly, open-ended")
        << int(ClubRule::Weekly) << 3 << 1 << QDate(2019, 10, 2) << QDate()
        << "Every week on Wed from 6:15 PM to 9:30 PM, since Oct 2, 2019, no end";
    QTest::newRow("biweekly")
        << int(ClubRule::Biweekly) << 2 << 1 << QDate(2025, 1, 7) << QDate()
        << "Every other week on Tue from 6:15 PM to 9:30 PM, since Jan 7, 2025, no end";
}

void TestClubSuggester::clubRuleSentence()
{
    QFETCH(int, kind);
    QFETCH(int, weekday);
    QFETCH(int, nth);
    QFETCH(QDate, since);
    QFETCH(QDate, until);
    QFETCH(QString, expected);

    ClubRule rule;
    rule.kind = kind;
    rule.weekday = weekday;
    rule.nth = nth;
    rule.start_minutes = 18 * 60 + 15;
    rule.end_minutes = 21 * 60 + 30;
    rule.since = since;
    rule.until = until;

    QCOMPARE(::clubRuleSentence(rule), expected);
}

QTEST_GUILESS_MAIN(TestClubSuggester)

#include "tst_clubsuggester.moc"
