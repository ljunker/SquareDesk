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

#include "songmarkers.h"

class TestSongMarkers : public QObject
{
    Q_OBJECT

private slots:
    void toggleAddsThenRemoves();
    void toggleRemovesNearbyMarker();
    void toggleIgnoresPositionsOutsideTheSong();
    void nextSkipsMarkerAtCurrentPosition();
    void previousSkipsMarkerJustPassed();
    void noMarkersGiveMinusOne();
};

void TestSongMarkers::toggleAddsThenRemoves()
{
    markerSet m;
    QVERIFY(SongMarkers::toggle(m, 0.5f));
    QCOMPARE(m.size(), 1);
    QVERIFY(!SongMarkers::toggle(m, 0.5f));
    QVERIFY(m.isEmpty());
}

void TestSongMarkers::toggleRemovesNearbyMarker()
{
    markerSet m;
    SongMarkers::toggle(m, 0.5f);
    QVERIFY(!SongMarkers::toggle(m, 0.5005f));
    QVERIFY(m.isEmpty());
    SongMarkers::toggle(m, 0.5f);
    QVERIFY(SongMarkers::toggle(m, 0.51f)); // far enough away: a second marker
    QCOMPARE(m.size(), 2);
}

void TestSongMarkers::toggleIgnoresPositionsOutsideTheSong()
{
    markerSet m;
    QVERIFY(!SongMarkers::toggle(m, 1.5f));
    QVERIFY(!SongMarkers::toggle(m, -0.1f));
    QVERIFY(m.isEmpty());
}

void TestSongMarkers::nextSkipsMarkerAtCurrentPosition()
{
    markerSet m;
    SongMarkers::toggle(m, 0.2f);
    SongMarkers::toggle(m, 0.6f);
    QCOMPARE(SongMarkers::next(m, 0.0f), 0.2f);
    QCOMPARE(SongMarkers::next(m, 0.2f), 0.6f);
    QCOMPARE(SongMarkers::next(m, 0.6f), -1.0f);
}

void TestSongMarkers::previousSkipsMarkerJustPassed()
{
    markerSet m;
    SongMarkers::toggle(m, 0.2f);
    SongMarkers::toggle(m, 0.6f);
    QCOMPARE(SongMarkers::previous(m, 0.9f), 0.6f);
    QCOMPARE(SongMarkers::previous(m, 0.605f, 0.01f), 0.2f); // just after 0.6: go to the one before
    QCOMPARE(SongMarkers::previous(m, 0.2f), -1.0f);
}

void TestSongMarkers::noMarkersGiveMinusOne()
{
    markerSet m;
    QCOMPARE(SongMarkers::next(m, 0.5f), -1.0f);
    QCOMPARE(SongMarkers::previous(m, 0.5f), -1.0f);
    QCOMPARE(SongMarkers::nearby(m, 0.5f), -1.0f);
}

QTEST_APPLESS_MAIN(TestSongMarkers)
#include "tst_songmarkers.moc"
