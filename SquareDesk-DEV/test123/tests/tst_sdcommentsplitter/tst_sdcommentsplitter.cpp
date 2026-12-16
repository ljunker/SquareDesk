/****************************************************************************
**
** Copyright (C) 2016-2026 Mike Pogue, Dan Lyke
** Contact: mpogue @ zenstarstudio.com
**
** This file is part of the SquareDesk application.
**
** $SQUAREDESK_BEGIN_LICENSE$
**
** Commercial License Usage
** For commercial licensing terms and conditions, contact the authors via the
** email address above.
**
** GNU General Public License Usage
** This file may be used under the terms of the GNU
** General Public License version 2.0 or (at your option) the GNU General
** Public license version 3 or any later version approved by the KDE Free
** Qt Foundation. The licenses are as published by the Free Software
** Foundation and appear in the file LICENSE.GPL2 and LICENSE.GPL3
** included in the packaging of this file.
**
** $SQUAREDESK_END_LICENSE$
**
****************************************************************************/

#include <QtTest>

#include "sdcommentsplitter.h"

using namespace SDCommentSplitter;

class TestSDCommentSplitter : public QObject
{
    Q_OBJECT

private slots:
    void input_data();
    void input();
    void roundTrip_data();
    void roundTrip();
    void commasInsideCommentsAreKept();
};

void TestSDCommentSplitter::input_data()
{
    QTest::addColumn<QString>("in");
    QTest::addColumn<QStringList>("out");
    QTest::newRow("plain") << "Square Thru 4" << QStringList({"Square Thru 4"});
    QTest::newRow("standalone") << "( get ready )" << QStringList({"get ready", "nothing"});
    QTest::newRow("prefix") << "( zero ) Square Thru 4" << QStringList({"zero", "Square Thru 4"});
    QTest::newRow("suffix") << "Square Thru 4 ( to a box )" << QStringList({"|to a box|", "Square Thru 4"});
    QTest::newRow("braces") << "{ zero } Swing Thru" << QStringList({"zero", "Swing Thru"});
    QTest::newRow("prefix+suffix") << "( p ) HEADS Square Thru 4 ( s )" << QStringList({"p |s|", "HEADS Square Thru 4"});
}

void TestSDCommentSplitter::input()
{
    QFETCH(QString, in);
    QFETCH(QStringList, out);
    QCOMPARE(userInputToSD(in), out);
}

void TestSDCommentSplitter::roundTrip_data()
{
    QTest::addColumn<QString>("in");
    QTest::addColumn<QString>("shown");
    QTest::newRow("standalone") << "( get ready )" << "(get ready)";
    QTest::newRow("prefix") << "( zero ) Square Thru 4" << "(zero) Square Thru 4";
    QTest::newRow("suffix") << "Square Thru 4 ( to a box )" << "Square Thru 4 (to a box)";
    QTest::newRow("prefix+suffix") << "( p ) Square Thru 4 ( s )" << "(p) Square Thru 4 (s)";
}

void TestSDCommentSplitter::roundTrip()
{
    QFETCH(QString, in);
    QFETCH(QString, shown);
    const QStringList sd = userInputToSD(in);
    QCOMPARE(sd.size(), 2);
    QString call = sd[1];
    if (call == "nothing") {
        call = "Nothing";  // SD echoes it capitalized
    }
    QCOMPARE(sdToUserOutput(sd[0], call), shown);
}

void TestSDCommentSplitter::commasInsideCommentsAreKept()
{
    QCOMPARE(removeCommasOutsideComments("swing thru, boys run ( yes, really )"),
             QString("swing thru boys run ( yes, really )"));
    QCOMPARE(removeCommasOutsideComments("{a,b} c,d"), QString("{a,b} cd"));
    QCOMPARE(removeCommasOutsideComments("a, b (x, y)", "\n"), QString("a\n b (x, y)"));
}

QTEST_GUILESS_MAIN(TestSDCommentSplitter)
#include "tst_sdcommentsplitter.moc"
