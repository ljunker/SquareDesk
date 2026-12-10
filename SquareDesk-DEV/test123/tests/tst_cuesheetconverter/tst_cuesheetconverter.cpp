// Unit tests for CuesheetConverter (cuesheetconverter.h, issue #1789).
//
//   For converting a whole folder of real cuesheets and reviewing the results side by side, use
//   the harness in ../../cuesheetconverter_test instead.

#include "cuesheetconverter.h"

#include <QtTest>

using namespace CuesheetConverter;

namespace {

// A small cuesheet the way a word processor might export it: bold headings, a highlighted
//   lyric line, and call lines in mixed case.
const char *kSource =
    "<html><body>"
    "<p><b>OPENER</b></p>"
    "<p>HEADS PROMENADE HALF way around</p>"
    "<p style='background-color:yellow'>i WALK THE line WITH YOU IN JANUARY</p>"
    "<p><b>FIGURE 1+2</b></p>"
    "<p>heads square thru four</p>"
    "</body></html>";

// The <BODY> of a converted cuesheet, which is where the interesting output is.
QString body(const QString &html)
{
    const int start = html.indexOf("<BODY>");
    const int end = html.indexOf("</BODY>");
    return (start < 0 || end < start) ? QString() : html.mid(start, end - start);
}

} // namespace

class TestCuesheetConverter : public QObject
{
    Q_OBJECT

private slots:
    void decode_data();
    void decode();

    void matchHeading_data();
    void matchHeading();

    void convertProducesNormalizedDocument();
    void convertFixesCase();
    void convertKeepsCaseWhenAsked();
    void convertTakesLabelFromFileName();
    void convertWarnsAboutMissingTitleAndLabel();
};

void TestCuesheetConverter::decode_data()
{
    QTest::addColumn<QByteArray>("bytes");
    QTest::addColumn<QString>("expected");

    QTest::newRow("ascii") << QByteArray("Rocky Top") << QStringLiteral("Rocky Top");
    QTest::newRow("utf-8") << QByteArray("caf\xc3\xa9") << QStringLiteral(u"café");
    QTest::newRow("windows-1252 fallback")
        << QByteArray("\x93quoted\x94 caf\xe9")
        << QStringLiteral(u"“quoted” café");
    QTest::newRow("empty") << QByteArray() << QString();
}

void TestCuesheetConverter::decode()
{
    QFETCH(QByteArray, bytes);
    QFETCH(QString, expected);
    QCOMPARE(CuesheetConverter::decode(bytes), expected);
}

void TestCuesheetConverter::matchHeading_data()
{
    QTest::addColumn<QString>("line");
    QTest::addColumn<bool>("matched");
    QTest::addColumn<QString>("heading");
    QTest::addColumn<QString>("rest");
    QTest::addColumn<int>("restStart");
    QTest::addColumn<bool>("callAfterCaps");

    QTest::newRow("plain") << "OPENER" << true << "OPENER" << "" << -1 << false;
    QTest::newRow("figure numbers") << "FIGURE 1+2" << true << "FIGURE 1+2" << "" << -1 << false;
    QTest::newRow("combined, mixed case")
        << "Opener - Middle Break - Closer" << true << "OPENER - MIDDLE BREAK - CLOSER" << "" << -1 << false;
    QTest::newRow("break lyrics") << "Break Lyrics" << true << "BREAK LYRICS" << "" << -1 << false;
    QTest::newRow("extra spaces") << "  middle   break  " << true << "MIDDLE BREAK" << "" << -1 << false;
    QTest::newRow("trailing parenthetical")
        << "FIGURE 1 (mainstream)" << true << "FIGURE 1" << "(mainstream)" << 9 << false;
    QTest::newRow("heading, colon, call") << "Open : Circle Left" << true << "OPEN" << "Circle Left" << 7 << false;
    QTest::newRow("caps heading then call")
        << "OPENER Circle Left" << true << "OPENER" << "Circle Left" << 7 << true;
    QTest::newRow("call that starts like a heading") << "Tag the line" << false << "" << "" << -1 << false;
    QTest::newRow("empty") << "" << false << "" << "" << -1 << false;
}

void TestCuesheetConverter::matchHeading()
{
    QFETCH(QString, line);
    QFETCH(bool, matched);
    QFETCH(QString, heading);
    QFETCH(QString, rest);
    QFETCH(int, restStart);
    QFETCH(bool, callAfterCaps);

    const HeadingMatch m = CuesheetConverter::matchHeading(line);
    QCOMPARE(m.matched, matched);
    QCOMPARE(m.heading, heading);
    QCOMPARE(m.rest, rest);
    QCOMPARE(m.restStart, restStart);
    QCOMPARE(m.callAfterCaps, callAfterCaps);
}

void TestCuesheetConverter::convertProducesNormalizedDocument()
{
    const Result r = convert(QString::fromUtf8(kSource), Mode::Auto, "1.2.3");

    QVERIFY(r.html.startsWith("<!DOCTYPE html>"));
    QVERIFY(r.html.contains("<!-- squaredesk:version = 1.2.3 -->"));
    QVERIFY(r.html.contains("<STYLE>"));
    for (const char *cls : {".title", ".label", ".artist", ".hdr", ".lyrics", ".lyrics2", ".lyrics3", ".bold"}) {
        QVERIFY2(r.html.contains(cls), cls);
    }

    const QString b = body(r.html);
    QVERIFY(!b.isEmpty());
    QVERIFY(b.contains("<SPAN class=\"hdr\">OPENER</SPAN>"));
    QVERIFY(b.contains("<SPAN class=\"hdr\">FIGURE 1 &amp; 2</SPAN>"));
    QCOMPARE(b.count("class=\"lyrics\""), 1);
    QCOMPARE(r.info, QStringLiteral("2 sections, 1 lyric lines"));
}

void TestCuesheetConverter::convertFixesCase()
{
    const QString b = body(convert(QString::fromUtf8(kSource), Mode::Auto, "1.2.3", true).html);

    // Calls: Every Word Capitalized, but the "who" words stay ALL CAPS.
    QVERIFY(b.contains("HEADS Promenade Half Way Around"));
    QVERIFY(b.contains("HEADS Square Thru Four"));
    // Lyrics: sentence case, keeping "I" and month names.
    QVERIFY(b.contains("<SPAN class=\"lyrics\">I walk the line with you in January</SPAN>"));
}

void TestCuesheetConverter::convertKeepsCaseWhenAsked()
{
    const QString b = body(convert(QString::fromUtf8(kSource), Mode::Auto, "1.2.3", false).html);

    QVERIFY(b.contains("HEADS PROMENADE HALF way around"));
    QVERIFY(b.contains("heads square thru four"));
    QVERIFY(b.contains("<SPAN class=\"lyrics\">i WALK THE line WITH YOU IN JANUARY</SPAN>"));
}

void TestCuesheetConverter::convertTakesLabelFromFileName()
{
    const Result r = convert(QString::fromUtf8(kSource), Mode::Auto, "1.2.3", true,
                             "EUR 1022 - We Could Be In Love.html");

    QVERIFY(body(r.html).contains("<SPAN class=\"label\">(EUR 1022)</SPAN>"));
    QVERIFY(!r.warnings.contains("No label number found."));
}

void TestCuesheetConverter::convertWarnsAboutMissingTitleAndLabel()
{
    const Result r = convert(QString::fromUtf8(kSource), Mode::Auto, "1.2.3");

    QVERIFY(r.warnings.contains("No title found."));
    QVERIFY(r.warnings.contains("No label number found."));
}

// QTextDocument, which the converter parses with, needs a QGuiApplication: QTEST_MAIN makes one
//   because this test links QtGui but not QtWidgets.
QTEST_MAIN(TestCuesheetConverter)

#include "tst_cuesheetconverter.moc"
