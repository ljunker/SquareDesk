// Unit tests for turning SD's text output into sequence lines, pictures and resolve hints
//   (sdoutputparser.h, issues #5 and #6).

#include "sdoutputparser.h"

#include <QSignalSpy>
#include <QtTest>

namespace {

// Everything the parser emits, as one readable log line per signal.
class Recorder
{
public:
    explicit Recorder(SDOutputParser &parser)
    {
        QObject::connect(&parser, &SDOutputParser::availableCall, [this](const QString &s) { log << "available: " + s; });
        QObject::connect(&parser, &SDOutputParser::resolveTextChanged, [this](const QString &s) { log << "resolve: " + s; });
        QObject::connect(&parser, &SDOutputParser::outputCleared, [this]() { log << "cleared"; });
        QObject::connect(&parser, &SDOutputParser::sequenceRestarted, [this]() { log << "restarted"; });
        QObject::connect(&parser, &SDOutputParser::moveAdded, [this](int n, const QString &s) {
            log << QString("move %1: %2").arg(n).arg(s);
        });
        QObject::connect(&parser, &SDOutputParser::moveContinued, [this](int n, const QString &s) {
            log << QString("continued %1: %2").arg(n).arg(s);
        });
        QObject::connect(&parser, &SDOutputParser::outputLine, [this](const QString &s) { log << "output: " + s; });
    }
    QStringList take() { QStringList l = log; log.clear(); return l; }
    QStringList log;
};

} // namespace

class TestSDOutputParser : public QObject
{
    Q_OBJECT

private slots:
    void startup();
    void sequenceLines();
    void fromSquaredSet();
    void picture();
    void resolveHint();
    void abbreviateResolve_data();
    void abbreviateResolve();
    void noMatches();
    void subsidiaryCallContinuation();
    void availableCalls();
    void undoRestartsNumbering();
    void reset();
};

void TestSDOutputParser::startup()
{
    SDOutputParser p;
    Recorder r(p);
    QCOMPARE(p.lastLine(), -1);
    p.addLine("SD -- square dance caller's helper.", false);
    p.addLine("", false);                                   // blank lines are dropped
    p.addLine("Sd 39.45 : db39.45 : uiSquareDesk-1.0.3", false);
    QCOMPARE(r.take(), (QStringList{"cleared", "output: SD -- square dance caller's helper.", "restarted"}));
    QCOMPARE(p.lastLine(), 0);
    QCOMPARE(p.lastNonEmptyLine(), 0);
}

void TestSDOutputParser::sequenceLines()
{
    SDOutputParser p;
    Recorder r(p);
    p.addLine("  1:   heads square thru 4\n", false);
    p.addLine("2: swing thru", false);
    p.addLine("3:", false);                                 // the prompt for the next call: no move
    QCOMPARE(r.take(), (QStringList{"move 1: heads square thru 4", "output: 1:   heads square thru 4",
                                    "move 2: swing thru", "output: 2: swing thru",
                                    "output: 3:"}));
    QCOMPARE(p.lastLine(), 3);
    QCOMPARE(p.lastNonEmptyLine(), 2);
}

void TestSDOutputParser::fromSquaredSet()
{
    SDOutputParser p;
    Recorder r(p);
    p.addLine("1: from squared set", false);
    QCOMPARE(r.take(), (QStringList{"move 1: just as they are", "output: 1:   just as they are"}));
}

void TestSDOutputParser::picture()
{
    SDOutputParser p;
    Recorder r(p);
    p.addLine("1: heads start", false);
    r.take();

    p.addLine("   3GV  3BV", true);
    p.addLine("", true);
    p.addLine("4B>          2G<", true);
    QCOMPARE(r.take(), (QStringList{"resolve: ", "resolve: ", "resolve: "}));  // pictures clear the resolve label
    // Not trimmed: the spaces are where the dancers stand.
    QCOMPARE(p.formation(), (QStringList{"   3GV  3BV", "", "4B>          2G<"}));

    // The next picture replaces the last one, not appends to it.
    p.addLine("2: square thru 4", false);
    p.addLine("  1B^  1G^", true);
    QCOMPARE(p.formation(), (QStringList{"  1B^  1G^"}));

    p.setFormation({"x"});
    QCOMPARE(p.formation(), (QStringList{"x"}));
}

void TestSDOutputParser::resolveHint()
{
    SDOutputParser p;
    Recorder r(p);
    p.addLine("resolve is:", false);
    p.addLine("left allemande  (at home)", false);
    p.addLine("right and left grand", false);             // only the first line after "resolve is:"
    QCOMPARE(r.take(), (QStringList{"output: resolve is:",
                                    "resolve: AL, HOME", "output: AL, HOME",
                                    "output: right and left grand"}));

    p.addLine("resolve is:", false);
    p.clearPendingResolve();
    p.addLine("left allemande", false);
    QCOMPARE(r.take(), (QStringList{"output: resolve is:", "output: left allemande"}));
}

void TestSDOutputParser::abbreviateResolve_data()
{
    QTest::addColumn<QString>("in");
    QTest::addColumn<QString>("out");
    QTest::newRow("canned promenade") << "promenade  (1/8 promenade, or couples 1/2 circulate, bend"
                                      << "prom or COUPLES 1/2 circ, BTL, HOME";
    QTest::newRow("canned reverse") << "reverse promenade  (1/8 promenade, or couples 1/2"
                                    << "rev prom or COUPLES 1/2 circ, BTL, HOME";
    QTest::newRow("RLG") << "right and left grand  (at home)" << "RLG, HOME";
    QTest::newRow("parentheses") << "promenade  (1/2 promenade)" << "prom, 1/2 prom";
    QTest::newRow("unchanged") << "swing thru" << "swing thru";
}

void TestSDOutputParser::abbreviateResolve()
{
    QFETCH(QString, in);
    QFETCH(QString, out);
    QCOMPARE(SDOutputParser::abbreviateResolve(in), out);
}

void TestSDOutputParser::noMatches()
{
    SDOutputParser p;
    Recorder r(p);
    p.addLine("(no matches)", false);
    QCOMPARE(r.take(), (QStringList{"resolve: (no matches)", "output: (no matches)"}));
}

void TestSDOutputParser::subsidiaryCallContinuation()
{
    SDOutputParser p;
    Recorder r(p);
    p.addLine("4: swing thru [but", false);
    p.addLine("   cast off 3/4]", false);
    p.addLine("   something else", false);                  // only one continuation line
    QCOMPARE(r.take(), (QStringList{"move 4: swing thru [but", "output: 4: swing thru [but",
                                    "continued 4: cast off 3/4]", "output: cast off 3/4]",
                                    "output: something else"}));
}

void TestSDOutputParser::availableCalls()
{
    SDOutputParser p;
    Recorder r(p);
    p.beginAvailableCalls();
    p.addLine("swing thru", false);
    p.addLine("  exit from the program ", false);
    p.addLine("1: not a move here", false);
    p.endAvailableCalls();
    p.addLine("1: heads start", false);
    QCOMPARE(r.take(), (QStringList{"available: swing thru", "available: 1: not a move here",
                                    "move 1: heads start", "output: 1: heads start"}));
}

void TestSDOutputParser::undoRestartsNumbering()
{
    SDOutputParser p;
    Recorder r(p);
    p.addLine("1: heads start", false);
    p.addLine("2: swing thru", false);
    p.addLine("3: boys run", false);
    QCOMPARE(p.lastNonEmptyLine(), 3);

    p.addLine("Sd 39.45 : db39.45 : uiSquareDesk-1.0.3", false);   // undo refreshes from line 1
    QCOMPARE(p.lastLine(), 0);
    QCOMPARE(p.lastNonEmptyLine(), 0);
    p.addLine("1: heads start", false);
    p.addLine("2: swing thru", false);
    QCOMPARE(p.lastNonEmptyLine(), 2);

    p.setLastNonEmptyLine(7);
    QCOMPARE(p.lastNonEmptyLine(), 7);
}

void TestSDOutputParser::reset()
{
    SDOutputParser p;
    p.addLine("2: swing thru [but", false);
    p.addLine("x", true);
    p.beginAvailableCalls();
    p.reset();
    QCOMPARE(p.lastLine(), -1);
    QCOMPARE(p.lastNonEmptyLine(), 0);
    QVERIFY(p.formation().isEmpty());

    Recorder r(p);
    p.addLine("cast off 3/4]", false);   // no continuation and no available call after a reset
    QCOMPARE(r.take(), (QStringList{"output: cast off 3/4]"}));
}

QTEST_GUILESS_MAIN(TestSDOutputParser)
#include "tst_sdoutputparser.moc"
