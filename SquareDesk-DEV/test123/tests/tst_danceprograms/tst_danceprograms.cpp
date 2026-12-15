// Unit tests for the built-in dance program tables (danceprograms.h, issue #5).
//
//   The tables are hand-maintained copies of the Callerlab lists.  These tests catch the
//   typos that are easy to make when editing them: a missing number, a duplicate, and timing
//   entries whose names no longer match the teaching order exactly (findTimingForCall() in
//   mainwindow_calllist.cpp relies on an exact match for the 2026 programs, issue #1717).

#include "danceprograms.h"

#include <QtTest>

namespace {

QStringList entries(const char **program)
{
    QStringList list;
    for (int i = 0; program[i] != nullptr; ++i) {
        list << QString::fromUtf8(program[i]);
    }
    return list;
}

// "1.a, Circle Left/Right (...)" -> "Circle Left/Right (...)"
QString callName(const QString &entry)
{
    return entry.section(',', 1).trimmed();
}

const QRegularExpression kEntry("^\\s*\\d+(\\.[0-9a-z]+)*, \\S");

} // namespace

class TestDancePrograms : public QObject
{
    Q_OBJECT

private slots:
    void entriesAreNumberCommaName_data() { addPrograms(); }
    void entriesAreNumberCommaName();
    void entriesAreUnique_data() { addPrograms(); }
    void entriesAreUnique();

    void timingProgramsAreKnown();
    void timingNamesMatchTeachingOrder_data();
    void timingNamesMatchTeachingOrder();

private:
    static void addPrograms();
};

void TestDancePrograms::addPrograms()
{
    QTest::addColumn<void *>("program");
    QTest::addColumn<int>("minimumSize");
    QTest::addColumn<bool>("current"); // a 2026 program, see danceprograms.h
    QTest::newRow("basic1") << (void *)danceprogram_basic1 << 40 << false;
    QTest::newRow("basic2") << (void *)danceprogram_basic2 << 15 << false;
    QTest::newRow("SSD") << (void *)danceprogram_SSD << 60 << false;
    QTest::newRow("mainstream") << (void *)danceprogram_mainstream << 20 << false;
    QTest::newRow("plus") << (void *)danceprogram_plus << 20 << false;
    QTest::newRow("a1") << (void *)danceprogram_a1 << 40 << false;
    QTest::newRow("a2") << (void *)danceprogram_a2 << 40 << false;
    QTest::newRow("mainstream26") << (void *)danceprogram_mainstream26 << 60 << true;
    QTest::newRow("plus26") << (void *)danceprogram_plus26 << 40 << true;
    QTest::newRow("a1_26") << (void *)danceprogram_a1_26 << 30 << true;
    QTest::newRow("a2_26") << (void *)danceprogram_a2_26 << 40 << true;
    QTest::newRow("c1") << (void *)danceprogram_c1 << 60 << true;
}

void TestDancePrograms::entriesAreNumberCommaName()
{
    QFETCH(void *, program);
    QFETCH(int, minimumSize);
    const QStringList list = entries(static_cast<const char **>(program));
    QVERIFY(list.size() >= minimumSize);
    for (const QString &entry : list) {
        QVERIFY2(kEntry.match(entry).hasMatch(), qPrintable(entry));
    }
}

// The deprecated lists are copies of older Callerlab documents, repeats included (SSD lists
//   Backtrack under both Promenade and Turn Back; the 2018 Mainstream list numbers Fold and
//   Cross Fold both 14).  Those only must not repeat a whole entry; the 2026 programs must not
//   repeat a number or a call either.
void TestDancePrograms::entriesAreUnique()
{
    QFETCH(void *, program);
    QFETCH(bool, current);
    QSet<QString> seenEntries;
    QSet<QString> seenNumbers;
    QSet<QString> seenNames;
    for (const QString &entry : entries(static_cast<const char **>(program))) {
        QVERIFY2(!seenEntries.contains(entry.trimmed()), qPrintable("duplicate entry: " + entry));
        seenEntries.insert(entry.trimmed());
        if (!current) {
            continue;
        }
        const QString number = entry.section(',', 0, 0).trimmed();
        QVERIFY2(!seenNumbers.contains(number), qPrintable("duplicate number: " + entry));
        QVERIFY2(!seenNames.contains(callName(entry)), qPrintable("duplicate call: " + entry));
        seenNumbers.insert(number);
        seenNames.insert(callName(entry));
    }
}

void TestDancePrograms::timingProgramsAreKnown()
{
    const QStringList known = {"b1", "b2", "ms", "plus", "a1", "a2", "ms26", "plus26"};
    int count = 0;
    for (int i = 0; danceprogram_callinfo[i].name != nullptr; ++i, ++count) {
        const auto &info = danceprogram_callinfo[i];
        QVERIFY2(info.program != nullptr, info.name);
        QVERIFY2(known.contains(QString::fromLatin1(info.program)), info.name);
        QVERIFY2(QByteArray(info.name).trimmed().size() > 0, info.program);
    }
    QVERIFY(count > 300);
}

void TestDancePrograms::timingNamesMatchTeachingOrder_data()
{
    QTest::addColumn<QString>("timingProgram");
    QTest::addColumn<void *>("teachingOrder");
    QTest::newRow("ms26") << "ms26" << (void *)danceprogram_mainstream26;
    QTest::newRow("plus26") << "plus26" << (void *)danceprogram_plus26;
}

void TestDancePrograms::timingNamesMatchTeachingOrder()
{
    QFETCH(QString, timingProgram);
    QFETCH(void *, teachingOrder);

    QSet<QString> names;
    for (const QString &entry : entries(static_cast<const char **>(teachingOrder))) {
        names.insert(callName(entry));
    }

    int checked = 0;
    for (int i = 0; danceprogram_callinfo[i].name != nullptr; ++i) {
        const auto &info = danceprogram_callinfo[i];
        if (timingProgram != QLatin1String(info.program)) {
            continue;
        }
        QVERIFY2(names.contains(QString::fromUtf8(info.name)),
                 qPrintable(QString("timing entry \"%1\" is not in the teaching order").arg(info.name)));
        ++checked;
    }
    QVERIFY(checked > 0);
}

QTEST_GUILESS_MAIN(TestDancePrograms)
#include "tst_danceprograms.moc"
