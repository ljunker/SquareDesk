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

#ifndef SVGCLOCK_H
#define SVGCLOCK_H

#include <QWidget>
#include <QLabel>

#include <QSvgRenderer>
#include <QGraphicsEllipseItem>
#include <QGraphicsSvgItem>

#include <QGraphicsView>
#include <QGraphicsScene>

#include <QMouseEvent>
#include <QPoint>
#include <QTimer>
#include <QDateTime>

#include "clickablelabel.h"
#include "typetracker.h"
#include "svgDial.h"  // for QGraphicsArcItem

#include "globaldefines.h"

// ---------
#define SHOWSECONDHAND
//#define SMOOTHROTATION

#define TIMERNOTEXPIRED     (0x00)
#define LONGTIPTIMEREXPIRED (0x01)
#define BREAKTIMEREXPIRED   (0x02)
#define THIRTYSECWARNING    (0x04)
#define LONGTIPTIMERSERIOUS (0x08) // 15 seconds after LONGTIPTIMEREXPIRED, when "LONG" starts to flash

// -----------------------------------
class svgClock : public QLabel
{
    Q_OBJECT
    QP_V(QColor, hourHandColor);
    QP_V(QColor, minuteHandColor);
    QP_V(QColor, secondHandColor);
    QP_V(QColor, tickColor);
    QP_V(QColor, numberColor);
    QP_V(QColor, digitalTimeColor);
    QP_V(QColor, faceColor); // the card behind the clock, for the plate under the digital time

public:
    explicit svgClock(QWidget *parent = 0);
    ~svgClock();

    void finishInit(); // color the ticks
    void setSegment(unsigned int hour, unsigned int minute, unsigned int second, unsigned int type);

    // A Patter-None-Patter pause shorter than this is still patter; longer is a break.
    void setPatterPauseSeconds(int seconds) { typeTracker.consolidateNSecondsOfNone = seconds; }

    // The club event going on now, as a thin ring around the outside of the face, in the club's
    //   color: the part already over solid, the rest faint (issue #39).  <start> and <end> are
    //   local times today (end before start: the event runs past midnight).
    void setClubEvent(const QTime &start, const QTime &end, const QColor &color);
    void clearClubEvent();

    void setColorForType(int type, QColor theColor);
    QColor colorForType[10];

    void setHidden(bool hidden);
    bool coloringIsHidden = false; // read by the constructor (via clearClockColoring()), before setHidden() is ever called

    void setTheme(QString s);
    
    // Sleep/wake handling methods
    void clearMissedMinutes(const QDateTime &lastTime, const QDateTime &currentTime);
    void updateClockDisplay();

//    int currentSongType; // TEST: setType()

    // TIMER LABEL HANDLING -------------
    bool tipLengthAlarm;
    bool breakLengthAlarm;

    bool patterLengthTimerEnabled;
    bool patterLength30secEnabled;
    int patterLengthAlarmMinutes;
    bool breakLengthTimerEnabled;
    int breakLengthAlarmMinutes;

    unsigned int currentTimerState;  // contains bits for the LONG TIP timer and the BREAK TIMER

    QString singingCallSection;

    bool editModeSD;
    clickableLabel *timerLabelWarning;
    clickableLabel *timerLabelCuesheet;
    QLabel *timerLabelSD; // intentionally not clickable

    void setTimerLabel(clickableLabel *theLabelCuesheet, QLabel *theLabelSD, clickableLabel *theLabelWarning);
    void setSDEditMode(bool e);
    void setSingingCallSection(QString s);
    void handleTimerLabels(); // do whatever is needed (called by updateClock())

    TypeTracker typeTracker;
    void resetPatter(void);
    void goToState(QString newStateName);
    // ------------------------------------

public slots:
    void customMenuRequested(QPoint pos);

private slots:
    void clearClockColoring();

signals:
    void newState(QString stateName); // INBREAK, INSINGER, etc.

private:
    QString currentThemeString;
    void updateClock();
    void updateColoring(const QTime &now); // the arcs, from typeTracker
    void updateClubEvent(const QTime &now);

    QDateTime coloringClearedAt; // "Clear clock coloring": nothing played before this is shown

    bool clubEventSet = false;
    QTime clubEventStart, clubEventEnd;
    QColor clubEventColor;

    void paintEvent(QPaintEvent *pe);
    void resizeEvent(QResizeEvent *re);

    QGraphicsView view;
    QGraphicsScene scene;

    QPoint center;
    double radius;

    QGraphicsSimpleTextItem *t12;
    QGraphicsSimpleTextItem *t3;
    QGraphicsSimpleTextItem *t6;
    QGraphicsSimpleTextItem *t9;

    QGraphicsSimpleTextItem *digitalTime;

    QGraphicsRectItem *digitalPlate = nullptr; // keeps the digital time readable when a hand crosses it

    QGraphicsLineItem *hourHand;
    QGraphicsLineItem *minuteHand;
    QGraphicsLineItem *secondHand;
    QGraphicsEllipseItem *secondDot;

    QGraphicsArcItem *arc[60];  // 60 of these pointers
    QGraphicsArcItem *eventArcDone = nullptr; // the club event ring: the part that is over
    QGraphicsArcItem *eventArcToGo = nullptr; //   and the part still to come
    QGraphicsLineItem *tick[12]; // one per hour; the four quarter-hours longer (they replaced the 12/3/6/9 numbers)
    QTimer secondTimer;

    double lengthOfHourHand, lengthOfMinuteHand, lengthOfSecondHand, lengthOfShortSecondHand;
    
    // Sleep/wake detection variables
    QDateTime lastUpdateTime;      // Track when updateClock was last called
    bool firstUpdate;              // Flag to handle the first update after startup
};

#endif // SVGCLOCK_H
