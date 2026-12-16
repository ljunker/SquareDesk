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

#include <QSet>
#include <QtTest>

#include "flashcallpicker.h"

class TestFlashCallPicker : public QObject
{
    Q_OBJECT

private slots:
    void emptyListGivesNothing();
    void everyCallOncePerRound();
    void noRepeatAcrossRounds();
    void singleCall();
};

void TestFlashCallPicker::emptyListGivesNothing()
{
    FlashCallPicker picker;
    QVERIFY(picker.isEmpty());
    QCOMPARE(picker.current(), QString());
    picker.advance();
    QCOMPARE(picker.current(), QString());
}

void TestFlashCallPicker::everyCallOncePerRound()
{
    QRandomGenerator rng(42);
    FlashCallPicker picker(&rng);
    const QStringList calls{"Swing Thru", "Recycle", "Spin the Top", "Ferris Wheel", "Dixie Style"};
    picker.setCalls(calls);

    for (int round = 0; round < 20; round++) {
        QSet<QString> seen;
        for (int i = 0; i < calls.size(); i++) {
            seen.insert(picker.current());
            picker.advance();
        }
        QCOMPARE(seen.size(), calls.size());
    }
}

void TestFlashCallPicker::noRepeatAcrossRounds()
{
    for (quint32 seed = 0; seed < 200; seed++) {
        QRandomGenerator rng(seed);
        FlashCallPicker picker(&rng);
        picker.setCalls({"A", "B", "C"});
        QString previous = picker.current();
        for (int i = 0; i < 30; i++) {
            picker.advance();
            QVERIFY2(picker.current() != previous, qPrintable(QString("seed %1").arg(seed)));
            previous = picker.current();
        }
    }
}

void TestFlashCallPicker::singleCall()
{
    FlashCallPicker picker;
    picker.setCalls({"Hinge"});
    picker.advance();
    QCOMPARE(picker.current(), QString("Hinge"));
}

QTEST_GUILESS_MAIN(TestFlashCallPicker)
#include "tst_flashcallpicker.moc"
