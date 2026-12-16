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

#include <QTemporaryDir>
#include <QtTest>

#include "dancepaths.h"

using namespace DancePaths;

class TestDancePaths : public QObject
{
    Q_OBJECT

private slots:
    void paths();
    void parseFrameFileNames();
    void statusRoundTrip();
    void sequencesUsedFileGetsHeaderOnce();
    void sequencesUsedLineHasNoExtraCommas();
    void frameLinesBecomeCalls();
};

void TestDancePaths::paths()
{
    QCOMPARE(frameFilePath("/m", "Club", 2, "easy", true), QString("/m/sd/dances/Club/F2-easy.txt"));
    QCOMPARE(frameFilePath("/m", "Club", 3, "medium", false), QString("/m/sd/dances/Club/f3-medium.txt"));
    QCOMPARE(deletedFilePath("/m", "Club"), QString("/m/sd/dances/Club/deleted.txt"));
    QCOMPARE(sequencesUsedPath("/m", "Club"), QString("/m/sd/dances/Club/sequenceUsed.csv"));
}

void TestDancePaths::parseFrameFileNames()
{
    QCOMPARE(parseFrameFileName("F1-biggie.txt"), QStringList({"1", "biggie", "central"}));
    QCOMPARE(parseFrameFileName("f4-a-b.txt"), QStringList({"4", "a-b", "sidebar"}));
    QVERIFY(parseFrameFileName("deleted.txt").isEmpty());
    QVERIFY(parseFrameFileName("F1-biggie.csv").isEmpty());
}

void TestDancePaths::statusRoundTrip()
{
    for (SequenceStatus s : {Unrated, Good, Bad}) {
        bool ok = false;
        QCOMPARE(statusFromString(statusToString(s), &ok), s);
        QVERIFY(ok);
    }
    bool ok = true;
    QCOMPARE(statusFromString("MAYBE", &ok), Unrated);
    QVERIFY(!ok);
    QCOMPARE(int(Bad), 2); // stored as an int: the values must not change
}

void TestDancePaths::sequencesUsedFileGetsHeaderOnce()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("sequenceUsed.csv");
    QVERIFY(ensureSequencesUsedFile(path));
    QVERIFY(ensureSequencesUsedFile(path));
    QFile f(path);
    QVERIFY(f.open(QFile::ReadOnly));
    QCOMPARE(QString(f.readAll()), QString("datetime,userID,sequenceID,status,reason\n"));
}

void TestDancePaths::sequencesUsedLineHasNoExtraCommas()
{
    QCOMPARE(sequencesUsedLine("T", "7", "42", Bad, "too, hard"), QString("T,7,42,BAD,too; hard\n"));
    QCOMPARE(sequencesUsedLine("T", "7", "42", Good, ""), QString("T,7,42,GOOD,NA\n"));
}

void TestDancePaths::frameLinesBecomeCalls()
{
    QCOMPARE(frameLineToCalls("heads square thru 4,"), QStringList({"HEADS square thru 4"}));
    QCOMPARE(frameLineToCalls("Heads Lead Right & Veer Left"), QStringList({"HEADS Lead Right", "Veer Left"}));
    QCOMPARE(frameLineToCalls("( AL, HOME & more )"), QStringList({"( AL, HOME & more )"}));
    QCOMPARE(frameLineToCalls("all 8 circulate"), QStringList({"ALL 8 circulate"}));
}

QTEST_GUILESS_MAIN(TestDancePaths)
#include "tst_dancepaths.moc"
