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

#include "typetracker.h"

class TestTypeTracker : public QObject
{
    Q_OBJECT

private slots:
    void emptyHourIsUncolored();
    void minutesFollowTheSecondOfTheMinute();
    void newestTypeWinsInAMinute();
    void shortPauseInPatterIsPatter();
    void clearedColoringIgnoresOlderSeconds();
    void sleepEndsThePatter();
};

void TestTypeTracker::emptyHourIsUncolored()
{
    TypeTracker t;
    QList<int> types = t.typePerMinute(30);
    QCOMPARE(types.size(), 60);
    QCOMPARE(types.count(NONE), 60);
}

void TestTypeTracker::minutesFollowTheSecondOfTheMinute()
{
    // 10 seconds of patter, ending at second 5 of the current minute: seconds 0-5 are in this
    //   minute, the 4 before them in the previous one.
    TypeTracker t;
    t.addSeconds(PATTER, 10);
    QList<int> types = t.typePerMinute(5);
    QCOMPARE(types.at(0), PATTER);
    QCOMPARE(types.at(1), PATTER);
    QCOMPARE(types.at(2), NONE);

    // ending at second 59, all 10 are in the current minute
    types = t.typePerMinute(59);
    QCOMPARE(types.at(0), PATTER);
    QCOMPARE(types.at(1), NONE);
}

void TestTypeTracker::newestTypeWinsInAMinute()
{
    TypeTracker t;
    t.addSeconds(SINGING, 20);
    t.addSeconds(NONE, 70);       // a real break, not consolidated
    t.addSeconds(PATTER, 20);
    QList<int> types = t.typePerMinute(59); // the last 60 seconds: 20 patter, 40 none
    QCOMPARE(types.at(0), PATTER);
    QCOMPARE(types.at(1), SINGING); // 30 none + 20 singing + ...
}

void TestTypeTracker::shortPauseInPatterIsPatter()
{
    TypeTracker t;
    t.addSeconds(PATTER, 120);
    t.addSeconds(NONE, 30);       // shorter than consolidateNSecondsOfNone
    t.addSeconds(PATTER, 10);
    QCOMPARE(t.timeSegmentList.first().type, PATTER);
    QCOMPARE(t.timeSegmentList.first().length, 160);
    QCOMPARE(t.currentPatterLength(), 160);

    t.consolidateNSecondsOfNone = 20; // the preference: now the same pause is a break
    TypeTracker u;
    u.consolidateNSecondsOfNone = 20;
    u.addSeconds(PATTER, 120);
    u.addSeconds(NONE, 30);
    u.addSeconds(PATTER, 10);
    QCOMPARE(u.currentPatterLength(), 10);
}

void TestTypeTracker::clearedColoringIgnoresOlderSeconds()
{
    TypeTracker t;
    t.addSeconds(PATTER, 300);
    QList<int> types = t.typePerMinute(59, 60); // cleared a minute ago
    QCOMPARE(types.at(0), PATTER);
    QCOMPARE(types.count(NONE), 59);
}

void TestTypeTracker::sleepEndsThePatter()
{
    TypeTracker t;
    t.addSeconds(PATTER, 300);
    t.addSeconds(NONE, 2 * 3600); // asleep for two hours
    QCOMPARE(t.currentPatterLength(), -1);
    QCOMPARE(t.typePerMinute(0).count(NONE), 60);
}

QTEST_GUILESS_MAIN(TestTypeTracker)
#include "tst_typetracker.moc"
