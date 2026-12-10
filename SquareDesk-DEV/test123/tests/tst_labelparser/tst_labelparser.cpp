// Unit tests for splitting filenames and label fields into label, number and title
//   (labelparser.h, issue #5).

#include "labelparser.h"

#include <QtTest>

Q_DECLARE_METATYPE(SongFilenameMatchingType)

class TestLabelParser : public QObject
{
    Q_OBJECT

private slots:
    void labelField_data();
    void labelField();

    void filename_data();
    void filename();

    void dashedLabelMaskRoundTrip();
};

void TestLabelParser::labelField_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<bool>("found");
    QTest::addColumn<QString>("label");
    QTest::addColumn<QString>("labelnum");
    QTest::addColumn<QString>("extra");

    // The examples from labelparser.h
    QTest::newRow("dash") << "RYL-220" << true << "RYL" << "220" << "";
    QTest::newRow("space") << "HH 1234" << true << "HH" << "1234" << "";
    QTest::newRow("letter suffix") << "Chaparral 117b" << true << "Chaparral" << "117" << "b";
    QTest::newRow("dashed label") << "4-Bar-B 6039" << true << "4-Bar-B" << "6039" << "";
    QTest::newRow("no number") << "Hoedown" << false << "Hoedown" << "" << "";

    QTest::newRow("dashed label keeps case") << "jay-bar-kay 12a" << true << "jay-bar-kay" << "12" << "a";
    QTest::newRow("dashed label alone") << "Circle-D" << false << "Circle-D" << "" << "";
    QTest::newRow("extra whitespace") << "  RIV   307 " << true << "RIV" << "307" << "";
    QTest::newRow("bare number is not a label") << "220" << false << "220" << "" << "";
    QTest::newRow("empty") << "   " << false << "" << "" << "";
}

void TestLabelParser::labelField()
{
    QFETCH(QString, input);
    QFETCH(bool, found);
    QString label, labelnum, extra;
    QCOMPARE(parseLabelFieldIntoParts(input, label, labelnum, extra), found);
    QTEST(label, "label");
    QTEST(labelnum, "labelnum");
    QTEST(extra, "extra");
}

void TestLabelParser::filename_data()
{
    QTest::addColumn<SongFilenameMatchingType>("format");
    QTest::addColumn<QString>("input");
    QTest::addColumn<bool>("found");
    QTest::addColumn<QString>("label");
    QTest::addColumn<QString>("labelnum");
    QTest::addColumn<QString>("extra");
    QTest::addColumn<QString>("title");
    QTest::addColumn<QString>("shortTitle");

    const auto guess = SongFilenameBestGuess;
    QTest::newRow("guess: label first") << guess << "RIV 307 - Going to Ceili" << true
                                        << "RIV" << "307" << "" << "Going to Ceili" << "Going to Ceili";
    QTest::newRow("guess: number in title") << guess << "ARROW 946 - Studio 54" << true
                                            << "ARROW" << "946" << "" << "Studio 54" << "Studio 54";
    QTest::newRow("guess: title first") << guess << "Play It Cool - BS 2534a" << true
                                        << "BS" << "2534a" << "" << "Play It Cool" << "Play It Cool";
    QTest::newRow("guess: label with space") << guess << "Streets of London - New Beat 203a" << true
                                             << "New Beat" << "203a" << "" << "Streets of London" << "Streets of London";
    QTest::newRow("guess: suffix and parentheses") << guess << "SIR 705b - Papa Was A Rollin Stone (Instrumental)" << true
                                                   << "SIR" << "705" << "b"
                                                   << "Papa Was A Rollin Stone (Instrumental)"
                                                   << "Papa Was A Rollin Stone (Instrumental)";
    QTest::newRow("guess: B side") << guess << "RR 103B - Rocky Top" << true
                                   << "RR" << "103" << "B" << "Rocky Top" << "Rocky Top";
    QTest::newRow("guess: label glued to number") << guess << "A Summer Song - CHIC3002 (female vocals)" << true
                                                  << "CHIC" << "3002" << ""
                                                  << "A Summer Song (female vocals)" << "A Summer Song";
    QTest::newRow("guess: dash before number") << guess << "Paper Doll - Windsor-4936B" << true
                                               << "Windsor" << "4936B" << "" << "Paper Doll" << "Paper Doll";
    QTest::newRow("guess: no space before title") << guess << "ABC 123-Chicken Plucker" << true
                                                   << "ABC" << "123" << "" << "Chicken Plucker" << "Chicken Plucker";
    QTest::newRow("guess: dashed label") << guess << "4-Bar-B 6039 - Hoedown" << true
                                         << "4-Bar-B" << "6039" << "" << "Hoedown" << "Hoedown";
    QTest::newRow("guess: dashed label, lower case") << guess << "4-bar-b 123 - Chicken Plucker" << true
                                                     << "4-bar-b" << "123" << "" << "Chicken Plucker" << "Chicken Plucker";
    QTest::newRow("guess: Circle-D") << guess << "Circle-D 101 - Some Song" << true
                                     << "Circle-D" << "101" << "" << "Some Song" << "Some Song";
    // #1740: a bare number is not a label
    QTest::newRow("guess: track number") << guess << "7 - The Awe And Wonder Of Innocence" << true
                                         << "" << "" << "" << "The Awe And Wonder Of Innocence"
                                         << "The Awe And Wonder Of Innocence";
    QTest::newRow("guess: no dash at all") << guess << "Just A Title" << false
                                           << "" << "" << "" << "Just A Title" << "";

    const auto labelFirst = SongFilenameLabelDashName;
    QTest::newRow("label first") << labelFirst << "ESP 1041 - All Of Me" << true
                                 << "ESP" << "1041" << "" << "All Of Me" << "All Of Me";
    QTest::newRow("label first: dashed label") << labelFirst << "Circle-D 101 - Some Song" << true
                                               << "Circle-D" << "101" << "" << "Some Song" << "Some Song";

    const auto titleFirst = SongFilenameNameDashLabel;
    QTest::newRow("title first") << titleFirst << "Paper Doll - Windsor 4936B" << true
                                 << "Windsor" << "4936" << "B" << "Paper Doll" << "Paper Doll";
    QTest::newRow("title first: suffix") << titleFirst << "Strings Galore - Chaparral 117b" << true
                                         << "Chaparral" << "117" << "b" << "Strings Galore" << "Strings Galore";
    // The format says title first, so the dashed label on the left is the "title"; it must come
    //   back as typed, not as the internal stand-in ("FOURBARB 123").
    QTest::newRow("title first: dashed label on the left") << titleFirst << "4-bar-b 123 - Chicken Plucker" << true
                                                           << "Chicken Plucker" << "" << ""
                                                           << "4-bar-b 123" << "4-bar-b 123";
}

void TestLabelParser::filename()
{
    QFETCH(SongFilenameMatchingType, format);
    QFETCH(QString, input);
    QFETCH(bool, found);
    QString label, labelnum, extra, title, shortTitle;
    QCOMPARE(breakFilenameIntoParts(input, format, label, labelnum, extra, title, shortTitle), found);
    QTEST(label, "label");
    QTEST(labelnum, "labelnum");
    QTEST(extra, "extra");
    QTEST(title, "title");
    QTEST(shortTitle, "shortTitle");
}

void TestLabelParser::dashedLabelMaskRoundTrip()
{
    DashedLabelMask mask;
    const QString input = "4-BAR-B 12 and Jay-Bar-Kay 34 and circle-d 56";
    const QString masked = mask.apply(input);
    QVERIFY(!masked.contains('-'));
    QCOMPARE(mask.unmask(masked), input);

    DashedLabelMask unused;
    QCOMPARE(unused.unmask("FOURBARB 12"), QString("FOURBARB 12"));
}

QTEST_GUILESS_MAIN(TestLabelParser)
#include "tst_labelparser.moc"
