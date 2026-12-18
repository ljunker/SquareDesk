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

#include <QFile>
#include <QMenu>
#include <QRegularExpression>
#include <QTime>
#include <QDateTime>
#include "globaldefines.h"
#include "svgClock.h"
#include "math.h"

// *** NOTE: To debug the svgClock, set DEBUGCLOCK in globaldefines.h

// -------------------------------------
// from: https://stackoverflow.com/questions/7537632/custom-look-svg-gui-widgets-in-qt-very-bad-performance
svgClock::svgClock(QWidget *parent) :
    QLabel(parent),
    firstUpdate(true)  // Initialize sleep/wake detection flag
{
    // TIMER LABEL HANDLING ---------------
    timerLabelCuesheet = nullptr;
    timerLabelSD = nullptr;
    timerLabelWarning = nullptr;
    currentTimerState = TIMERNOTEXPIRED;
    singingCallSection = "";
    // ------------------------------------

    sethourHandColor(QColor("#000"));
    setminuteHandColor(QColor("#000"));
    setsecondHandColor(QColor("#000"));
    setfaceColor(QColor(Qt::transparent));
    setnumberColor(QColor("#000"));
    settickColor(QColor("#000"));

    view.setStyleSheet("background: transparent; border: none");
    view.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);

    QFont  clockFont("Arial", 16);
    QBrush numberBrush(numberColor());

    QFont digitalTimeFont; // the system UI font, like the rest of the window
    digitalTimeFont.setPixelSize(17);
    digitalTimeFont.setWeight(QFont::DemiBold);
    QBrush digitalTimeBrush(digitalTimeColor());

//    QRect extent = this->geometry();
    double clockSize = 170;
    view.setFixedSize(clockSize, clockSize);
    QRect extent(0, 0, clockSize * 0.9, clockSize * 0.9);

    center = extent.center();
    radius = extent.width()/2.2;


    // NUMBERS ---------
    t12 = new QGraphicsSimpleTextItem("12");
    t12->setFont(clockFont);
    t12->setBrush(numberBrush);
    QRectF r12 = t12->boundingRect();
    t12->setPos(center - QPoint(0, radius) - r12.center() + QPoint(0, -3)); // 3 pixel correction
    scene.addItem(t12);

    t3 = new QGraphicsSimpleTextItem("3");
    t3->setFont(clockFont);
    t3->setBrush(numberBrush);
    QRectF r3 = t3->boundingRect();
    t3->setPos(center + QPoint(radius, 0) - r3.center());
    scene.addItem(t3);

    t6 = new QGraphicsSimpleTextItem("6");
    t6->setFont(clockFont);
    t6->setBrush(numberBrush);
    QRectF r6 = t6->boundingRect();
    t6->setPos(center + QPoint(0, radius) - r6.center() + QPoint(0, 3)); // 3 pixel correction
    scene.addItem(t6);

    t9 = new QGraphicsSimpleTextItem("9");
    t9->setFont(clockFont);
    t9->setBrush(numberBrush);
    QRectF r9 = t9->boundingRect();
    t9->setPos(center - QPoint(radius, 0) - r9.center());
    scene.addItem(t9);

    // the numbers stay (other code colors them) but are not shown: the long quarter-hour ticks say the same
    t12->setVisible(false);
    t3->setVisible(false);
    t6->setVisible(false);
    t9->setVisible(false);

    // TICKS -----------
#ifdef DEBUG_LIGHT_MODE
    QPen tickPen(tickColor(), 1, Qt::SolidLine);
#else
    QPen tickPen(QColor("#a0a0a0"), 1, Qt::SolidLine);
#endif

    // A calm face: a tick per hour, the quarter-hours longer, and no numbers (2026-12 refresh).
    for (int i = 0; i < 12; i++) {
        double tickRotationDegrees2 = 30.0 * i;
        double inner = (i % 3 == 0) ? 0.90 : 0.98;
        tick[i] = new QGraphicsLineItem(
            center.rx() + radius * inner * sin(M_PI * (tickRotationDegrees2 / 180.0)),
            center.ry() - radius * inner * cos(M_PI * (tickRotationDegrees2 / 180.0)),
            center.rx() + radius * 1.05 * sin(M_PI * (tickRotationDegrees2 / 180.0)),
            center.ry() - radius * 1.05 * cos(M_PI * (tickRotationDegrees2 / 180.0)));
        tick[i]->setPen(tickPen);
        scene.addItem(tick[i]);
    }

    // DIGITAL PART ------
    digitalTime = new QGraphicsSimpleTextItem("XX:YY");
    digitalTime->setFont(digitalTimeFont);
    digitalTime->setBrush(digitalTimeBrush);
    QRectF rD = digitalTime->boundingRect();
    digitalTime->setPos(center + QPoint(6, 25) - rD.center());
    scene.addItem(digitalTime);

    // CLOCK COLORING ----------
#define ARCPENSIZE (6.0)

    double arcRadius = 60;
    for (int i = 0; i < 60; i++) {
        QColor arcColor(Qt::red);
        // 6 degrees per: 1 open + 4 on + 1 open
        arc[i] = new QGraphicsArcItem(16, 15, 2 * arcRadius, 2 * arcRadius);
        arc[i]->setPen(QPen(arcColor, ARCPENSIZE, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));  // NOTE: arcColor is QColor
        arc[i]->setStartAngle(16.0 * (90.0 - 6 * i - 2.0));  // -2.0 centers the arc[0] at 12:00
        arc[i]->setSpanAngle(16.0 * 4);
        scene.addItem(arc[i]);
    }

    // CLUB EVENT RING ---------- (just inside the ticks; hidden until setClubEvent())
    double eventRadius = radius * 0.96;
    for (QGraphicsArcItem **eventArc : {&eventArcDone, &eventArcToGo}) {
        *eventArc = new QGraphicsArcItem(center.x() - eventRadius, center.y() - eventRadius, 2 * eventRadius, 2 * eventRadius);
        (*eventArc)->setVisible(false);
        scene.addItem(*eventArc);
    }

    // HANDS ------------
    double hourRotationDegrees = 0.0;
    double minuteRotationDegrees = 0.0;

//    QPen hourPen(QColor("#DB384A"), 4, Qt::SolidLine, Qt::RoundCap);
//    QPen hourPen(QColor("#606060"), 4, Qt::SolidLine, Qt::RoundCap);
//    QPen minutePen(QColor("#E0E0E0"), 2, Qt::SolidLine, Qt::RoundCap);
#ifdef DEBUG_LIGHT_MODE
    QPen hourPen(hourHandColor(), 5, Qt::SolidLine, Qt::RoundCap);
    QPen minutePen(minuteHandColor(), 3, Qt::SolidLine, Qt::RoundCap);
#else
    QPen hourPen(QColor("#A0A0A0"), 4, Qt::SolidLine, Qt::RoundCap);
    QPen minutePen(QColor("#D0D0D0"), 2, Qt::SolidLine, Qt::RoundCap);
#endif

#ifdef SHOWSECONDHAND
    double secondRotationDegrees = 0.0;
#endif
#ifdef DEBUG_LIGHT_MODE
    QPen secondPen(secondHandColor(), 1.2, Qt::SolidLine, Qt::RoundCap);
#else
    QPen secondPen(Qt::white, 1.2, Qt::SolidLine, Qt::RoundCap);
#endif

    lengthOfSecondHand = 0.85;
#ifdef SHOWSECONDHAND
    lengthOfShortSecondHand = 0.25;
#endif
    lengthOfMinuteHand = lengthOfSecondHand * (49.0/52.0);  // was: 46/52
    lengthOfHourHand   = lengthOfSecondHand * (32.0/52.0);

    hourHand = new QGraphicsLineItem(center.rx(),
                                     center.ry(),
                                     center.rx() + radius * lengthOfHourHand * sin(M_PI * (hourRotationDegrees/180.0)),
                                     center.ry() - radius * lengthOfHourHand * cos(M_PI * (hourRotationDegrees/180.0))
                                     );
    hourHand->setPen(hourPen);
    scene.addItem(hourHand);

    minuteHand = new QGraphicsLineItem(center.rx(),
                                       center.ry(),
                                       center.rx() + radius * lengthOfMinuteHand * sin(M_PI * (minuteRotationDegrees/180.0)),
                                       center.ry() - radius * lengthOfMinuteHand * cos(M_PI * (minuteRotationDegrees/180.0))
                                       );
    minuteHand->setPen(minutePen);
    scene.addItem(minuteHand);

#ifdef SHOWSECONDHAND
    secondHand = new QGraphicsLineItem(center.rx() - radius * lengthOfShortSecondHand * sin(M_PI * (secondRotationDegrees/180.0)),
                                       center.ry() + radius * lengthOfShortSecondHand * cos(M_PI * (secondRotationDegrees/180.0)),
                                       center.rx() + radius * lengthOfSecondHand * sin(M_PI * (secondRotationDegrees/180.0)),
                                       center.ry() - radius * lengthOfSecondHand * cos(M_PI * (secondRotationDegrees/180.0))
                                       );
    secondHand->setPen(secondPen);
    scene.addItem(secondHand);
#endif

    double dotSize = 3;
    secondDot = new QGraphicsEllipseItem(center.rx() - dotSize, center.ry() - dotSize, 2.0 * dotSize, 2.0 * dotSize);
    secondDot->setPen(secondPen);
    secondDot->setBrush(QBrush(Qt::white));
    scene.addItem(secondDot);

    // the digital time sits on a small plate of the card's color, above the hands
    digitalPlate = new QGraphicsRectItem();
    digitalPlate->setPen(Qt::NoPen);
    digitalPlate->setZValue(10);
    scene.addItem(digitalPlate);
    digitalTime->setZValue(11);

    // ---------------------
    view.setDisabled(true);

    view.setScene(&scene);
    view.setParent(this, Qt::FramelessWindowHint);

    //    currentSongType = NONE; // TEST: not sure what the type is yet

    clearClockColoring();  // NOTE: do this only after the arc[] are initialized

    // UPDATE TO INITIAL TIME ------
    updateClock();

    // update once per second after now...
    connect(&this->secondTimer, &QTimer::timeout,
            this, [this]() {
                updateClock();
            });
#ifdef SHOWSECONDHAND
#ifdef SMOOTHROTATION
    secondTimer.start(100); // every 100ms
#else
    secondTimer.start(1000); // every second
#endif
#else

#ifdef DEBUGCLOCK
    secondTimer.start(1.0 * 1000); // every second
#else
    secondTimer.start(1.0 * 1000); // every 60 seconds
#endif

#endif

    // Initialize the last update time for sleep/wake detection
    lastUpdateTime = QDateTime::currentDateTime();
}

// ========================================================================================================================
void svgClock::updateClock() {
    QDateTime currentTime = QDateTime::currentDateTime();
    
    // Handle sleep/wake scenario - detect if we've missed significant time
    if (!firstUpdate) {
        qint64 secondsSinceLastUpdate = lastUpdateTime.secsTo(currentTime);
        
        // If more than 90 seconds have passed, we likely went to sleep
        // (allowing some buffer beyond the normal 1-second update interval)
        if (secondsSinceLastUpdate > 90) {
            clearMissedMinutes(lastUpdateTime, currentTime);
        }
    } else {
        firstUpdate = false;
    }
    
    lastUpdateTime = currentTime;
    
    // HANDS -----------
    QTime theTime = currentTime.time();

#ifdef DEBUG_LIGHT_MODE
    QPen hourPen(hourHandColor(), 5, Qt::SolidLine, Qt::RoundCap);
    QPen minutePen(minuteHandColor(), 3, Qt::SolidLine, Qt::RoundCap);
    QPen secondPen(secondHandColor(), 1.2, Qt::SolidLine, Qt::RoundCap);
    QPen tickPen(tickColor(), 1, Qt::SolidLine);

    QBrush numberBrush(numberColor());
    QBrush digitalTimeBrush(digitalTimeColor());

    hourHand->setPen(hourPen);
    minuteHand->setPen(minutePen);
    secondHand->setPen(secondPen);
    secondDot->setPen(Qt::NoPen);
    secondDot->setBrush(secondHandColor()); // the hub takes the second hand's color

    digitalTime->setBrush(digitalTimeBrush);

    t3->setBrush(numberBrush);
    t6->setBrush(numberBrush);
    t9->setBrush(numberBrush);
    t12->setBrush(numberBrush);

    // the ticks follow the theme's tickColor, too (they used to be colored once, in finishInit())
    if (tick[0]->pen().color() != tickColor()) {
        for (int i = 0; i < 12; i++) {
            QPen p(tickPen);
            p.setWidthF(i % 3 == 0 ? 2.0 : 1.2);
            p.setCapStyle(Qt::RoundCap);
            tick[i]->setPen(p);
        }
    }
#endif

#ifdef SMOOTHROTATION
    // seconds smoothly go round -----
    double hourRotationDegrees = 30.0 * (theTime.hour() + (theTime.minute()/60.0) + (theTime.second()/3600.0));
    double minuteRotationDegrees = 360 * ((theTime.minute()/60.0) + (theTime.second()/3600.0));
#ifdef SHOWSECONDHAND
    double secondRotationDegrees = 360 * ((theTime.second() + theTime.msec()/1000.0)/60.0);
#endif
#else

#ifdef DEBUGCLOCK
    // seconds tick one at a time -----
    double hourRotationDegrees = 30.0 * (theTime.minute() + (theTime.second()/60.0));
    double minuteRotationDegrees = 360 * ((theTime.second()/60.0));

//    minuteRotationDegrees = (theTime.second() % 4) * 90.0;
#else
    // seconds tick one at a time -----
    double hourRotationDegrees = 30.0 * (theTime.hour() + (theTime.minute()/60.0));
    double minuteRotationDegrees = 360 * ((theTime.minute()/60.0));
#endif

#ifdef SHOWSECONDHAND
    double secondRotationDegrees = 360 * ((theTime.second())/60.0);
#endif
#endif

    hourHand->setLine(center.rx(),
                                     center.ry(),
                                     center.rx() + radius * lengthOfHourHand * sin(M_PI * (hourRotationDegrees/180.0)),
                                     center.ry() - radius * lengthOfHourHand * cos(M_PI * (hourRotationDegrees/180.0))
                                     );

    minuteHand->setLine(center.rx(),
                                       center.ry(),
                                       center.rx() + radius * lengthOfMinuteHand * sin(M_PI * (minuteRotationDegrees/180.0)),
                                       center.ry() - radius * lengthOfMinuteHand * cos(M_PI * (minuteRotationDegrees/180.0))
                                       );

#ifdef SHOWSECONDHAND
    secondHand->setLine(center.rx() - radius * lengthOfShortSecondHand * sin(M_PI * (secondRotationDegrees/180.0)),
                                       center.ry() + radius * lengthOfShortSecondHand * cos(M_PI * (secondRotationDegrees/180.0)),
                                       center.rx() + radius * lengthOfSecondHand * sin(M_PI * (secondRotationDegrees/180.0)),
                                       center.ry() - radius * lengthOfSecondHand * cos(M_PI * (secondRotationDegrees/180.0))
                                       );
#endif

    // DIGITAL TIME ------
    QLocale myLocale;
    QString theLocaleTimeFormat = myLocale.timeFormat(QLocale::NarrowFormat);
    QString digitalTimeString = theTime.toString(theLocaleTimeFormat).replace(" AM", "").replace(" PM", ""); // Europe uses 24 hour time, US = 12 hr time (no AM/PM)
    digitalTime->setText(digitalTimeString);

    // now center it
    QRectF digitalTimeRect = digitalTime->boundingRect();
    digitalTime->setPos(center + QPoint(0, 34) - digitalTimeRect.center());
    if (digitalPlate != nullptr) {
        QRectF plate = digitalTime->sceneBoundingRect().adjusted(-5, 0, 5, 0);
        digitalPlate->setRect(plate);
        digitalPlate->setBrush(faceColor().isValid() ? faceColor() : QColor(Qt::transparent));
    }

    // CLOCK COLORING ----------------
    updateColoring(theTime);
    updateClubEvent(theTime);

    // TIMER LABEL HANDLING -----------
    handleTimerLabels();
}

svgClock::~svgClock()
{
}

// ------------------------------------
void svgClock::paintEvent(QPaintEvent *pe)
{
    Q_UNUSED(pe)
}

void svgClock::resizeEvent(QResizeEvent *re)
{
    QLabel::resizeEvent(re);
}

// ========================================================================================================================
// Handle sleep/wake scenario: nothing played while the computer was asleep, so the tracker gets
//   NONE for every second that was missed.  That clears the coloring of those minutes, and it
//   ends a patter that was going on (the patter and break timers see a break).
void svgClock::clearMissedMinutes(const QDateTime &lastTime, const QDateTime &currentTime) {
    qint64 missed = lastTime.secsTo(currentTime) - 1;
    if (missed > 0) {
        typeTracker.addSeconds(NONE, static_cast<int>(qMin<qint64>(missed, 3600)));
    }
    updateClockDisplay();
}

// ========================================================================================================================
// Update just the clock coloring without the full updateClock logic
void svgClock::updateClockDisplay() {
    updateColoring(QTime::currentTime());
}

// Colors arc[minute] by the type played in that minute during the last hour.  The colors come
//   from typeTracker, which also runs the patter and break timers, so the two always agree
//   (a short pause in a patter is patter on the clock as well).
void svgClock::updateColoring(const QTime &now)
{
    if (coloringIsHidden) {
        return;
    }
#ifndef DEBUGCLOCK
    int startMinute = now.minute();
#else
    int startMinute = now.second();
#endif
    int maxSecondsAgo = 3600;
    if (coloringClearedAt.isValid()) {
        maxSecondsAgo = static_cast<int>(qMin<qint64>(3600, coloringClearedAt.secsTo(QDateTime::currentDateTime())));
    }
    QList<int> types = typeTracker.typePerMinute(now.second(), maxSecondsAgo);

    for (int i = 0; i < 60; i++) {
        int currentMinute = (startMinute - i + 60) % 60;
        if (arc[currentMinute] == nullptr) {
            continue;
        }
        int type = types.at(i);
        if (type != NONE) {
            arc[currentMinute]->setPen(QPen(colorForType[type], ARCPENSIZE, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
            arc[currentMinute]->setVisible(true);
        } else {
            arc[currentMinute]->setVisible(false);
        }
    }
}

void svgClock::setClubEvent(const QTime &start, const QTime &end, const QColor &color)
{
    clubEventSet = true;
    clubEventStart = start;
    clubEventEnd = end;
    clubEventColor = color;
    updateClubEvent(QTime::currentTime());
}

void svgClock::clearClubEvent()
{
    clubEventSet = false;
    updateClubEvent(QTime::currentTime());
}

// The ring is on the 12 hour dial (where the hour hand points), so an event of up to 12 hours fits.
void svgClock::updateClubEvent(const QTime &now)
{
    if (eventArcDone == nullptr || eventArcToGo == nullptr) {
        return;
    }
    if (!clubEventSet) {
        eventArcDone->setVisible(false);
        eventArcToGo->setVisible(false);
        return;
    }

    auto minutesOfDay = [](const QTime &t) { return t.hour() * 60 + t.minute(); };
    int start = minutesOfDay(clubEventStart);
    int length = (minutesOfDay(clubEventEnd) - start + 24 * 60) % (24 * 60);
    length = qMin(length, 12 * 60);
    int done = (minutesOfDay(now) - start + 24 * 60) % (24 * 60);
    done = qBound(0, done, length);

    // QGraphicsArcItem angles: 1/16 degree, counterclockwise from 3 o'clock.  One minute is
    //   0.5 degree on the 12 hour dial; 12 o'clock is 90 degrees.
    auto angleOf = [](int minuteOfDay) { return 90.0 - 0.5 * (minuteOfDay % (12 * 60)); };
    eventArcDone->setStartAngle(static_cast<int>(16.0 * angleOf(start)));
    eventArcDone->setSpanAngle(static_cast<int>(-16.0 * 0.5 * done));
    eventArcToGo->setStartAngle(static_cast<int>(16.0 * angleOf(start + done)));
    eventArcToGo->setSpanAngle(static_cast<int>(-16.0 * 0.5 * (length - done)));

    QColor faint(clubEventColor);
    faint.setAlpha(70);
    eventArcDone->setPen(QPen(clubEventColor, 2.5, Qt::SolidLine, Qt::FlatCap));
    eventArcToGo->setPen(QPen(faint, 2.5, Qt::SolidLine, Qt::FlatCap));
    eventArcDone->setVisible(done > 0);
    eventArcToGo->setVisible(length - done > 0);
}

// CLOCK COLORING ------
void svgClock::setSegment(unsigned int hour, unsigned int minute, unsigned int second, unsigned int type)
{
    // The coloring comes from typeTracker (updateColoring()), which remembers the last hour.
    Q_UNUSED(hour)
    Q_UNUSED(minute)
    Q_UNUSED(second)
    typeTracker.addSecond(type);  // NOTE: THIS clock needs to call typeTracker here, because analogClock no longer does it
    // typeTracker.printState("svgClock::setSegment():"); // DEBUG
}

void svgClock::setColorForType(int type, QColor theColor) {
    colorForType[type] = theColor;
}

void svgClock::setHidden(bool hidden) {
    coloringIsHidden = hidden;
}

void svgClock::clearClockColoring() {
    coloringClearedAt = QDateTime::currentDateTime(); // the timers keep what they know; only the coloring forgets
    updateClock(); // immediately update the clock coloring
}

void svgClock::setTheme(QString s) {
    currentThemeString = s;
}

void svgClock::customMenuRequested(QPoint pos){
    Q_UNUSED(pos)

    QMenu *menu = new QMenu(this);

    menu->setProperty("theme", currentThemeString);

    QAction action1("Clear clock coloring", this);
    connect(&action1, SIGNAL(triggered()), this, SLOT(clearClockColoring()));
    menu -> addAction(&action1);

    menu->popup(QCursor::pos());
    menu->exec();

    delete(menu);
}

void svgClock::finishInit() {
    // TICKS -----------
#ifdef DEBUG_LIGHT_MODE
    QPen tickPen(tickColor(), 1, Qt::SolidLine);
#else
    QPen tickPen(QColor("#a0a0a0"), 1, Qt::SolidLine);
#endif

    for (int i = 0; i < 12; i++) {
        QPen p(tickPen);
        p.setWidthF(i % 3 == 0 ? 2.0 : 1.2);
        p.setCapStyle(Qt::RoundCap);
        tick[i]->setPen(p); // set the colors as per QSS
    }
}

// TIMER LABEL HANDLING ---------------------------
void svgClock::handleTimerLabels()
{

    // Check for LONG PATTER ALARM
    int patterLengthSecs = typeTracker.currentPatterLength();
    unsigned int secs = patterLengthSecs;
    unsigned int mm = (unsigned int)(secs/60);
    unsigned int ss = secs - 60*mm;

// BREAK timer is a count-down timer to 00:00 (end of break)
//   but it keeps on counting

// DEBUG: change to 1 seconds per minute of patter, just for debugging
//#define DEBUGCLOCK
#ifdef DEBUGCLOCK
#define SECSPERMIN  1
#else
#define SECSPERMIN  60
#endif

    int breakLengthSecs = typeTracker.currentBreakLength();
    int b_secs = breakLengthAlarmMinutes*SECSPERMIN - breakLengthSecs;  // seconds to go in the break; to debug, change 60 to 5
    int b_mm = abs(b_secs/SECSPERMIN);
    int b_ss = abs(b_secs) - SECSPERMIN*abs(b_mm);  // always positive


    // To debug, change 60 to 5
    int maxPatterLength = patterLengthAlarmMinutes * SECSPERMIN; // the user's preference for MAX PATTER LENGTH (converted to seconds)
    int maxBreakLength = breakLengthAlarmMinutes * SECSPERMIN;  // the user's preference for MAX BREAK LENGTH (converted to seconds)

    // DDD(maxPatterLength)
    // DDD(maxBreakLength)

    currentTimerState = TIMERNOTEXPIRED;  // clear clear
    if (timerLabelSD != nullptr && timerLabelCuesheet != nullptr && timerLabelWarning != nullptr) {
        if (patterLengthSecs == -1 || !patterLengthTimerEnabled) {
            // if not patter, or the patter timer is disabled
            if (breakLengthSecs == -1 || !breakLengthTimerEnabled) {
                // AND if also it's not break or the break timer is disabled
                //timerLabel->setVisible(false);  // make the timerLabel disappear
                // it's either a singing call, or we're stopped.  Leave it VISIBLE.

                // setTimerLabelColor("red");  // set all 3 labels to red, only if they are not already red (to save CPU cycles)

                goToState("IN_SINGER");

                if (singingCallSection != "") {
                    timerLabelSD->setVisible(!editModeSD);  // make the timerLabelSD appear if we're NOT in editing mode
                    timerLabelSD->setText(singingCallSection);

                    timerLabelCuesheet->setVisible(true);  // make the timerLabelCuesheet appear
                    timerLabelCuesheet->setText(singingCallSection);

                    timerLabelWarning->setVisible(true);  // make the timerLabelWarning appear
                    timerLabelWarning->setText(singingCallSection);
                    update(); // FIX: IS THIS NEEDED?
                } else {
                    timerLabelCuesheet->setText("");
                    timerLabelSD->setText("");
                    timerLabelWarning->setText("");

                    // if (timerLabelCuesheet->text() != "") {
                    //     timerLabelCuesheet->setText("");
                    //     timerLabelWarning->setText("");
                    // }
                    // if (timerLabelSD->text() != "") {
                    //     timerLabelSD->setText("");
                    // }
                }
            } else if (breakLengthSecs < maxBreakLength && typeTracker.timeSegmentList.length()>=2 && typeTracker.timeSegmentList.at(0).type == NONE) {
                // it is for sure a BREAK, the break timer is enabled, and it's under the break time limit,
                //   and we played something before the break, and we're currently in state NONE (NOTE: can't use patter or singing calls or extras as break music)
                timerLabelWarning->setVisible(true);
                timerLabelWarning->setText(QString("") + QString("%1").arg(b_mm, 2, 10, QChar('0')) + ":" + QString("%1").arg(b_ss, 2, 10, QChar('0')));

                timerLabelSD->setVisible(!editModeSD); // make it visible if we are NOT in edit mode
                timerLabelSD->setText(QString("") + QString("%1").arg(b_mm, 2, 10, QChar('0')) + ":" + QString("%1").arg(b_ss, 2, 10, QChar('0')));

                timerLabelCuesheet->setVisible(true);
                timerLabelCuesheet->setText(QString("") + QString("%1").arg(b_mm, 2, 10, QChar('0')) + ":" + QString("%1").arg(b_ss, 2, 10, QChar('0')));

                // if (darkmode) {
                //     setTimerLabelColor("#8080FF");
                // } else {
                //     setTimerLabelColor("blue");
                // }

                goToState("IN_BREAK");

                currentTimerState &= ~LONGTIPTIMEREXPIRED;  // clear
                currentTimerState &= ~BREAKTIMEREXPIRED;  // clear
            } else if (typeTracker.timeSegmentList.length()>=2 && typeTracker.timeSegmentList.at(0).type == NONE) {
                // the break has expired.  We played something before the break, and we're currently in NONE state.
                // timerLabel->setVisible(true);
                timerLabelCuesheet->setVisible(true);
                timerLabelWarning->setVisible(true);
                timerLabelSD->setVisible(!editModeSD); // make it visible if SD is NOT in edit mode

                // setTimerLabelColor("red"); // turns red when break is over
#ifdef DEBUG_LIGHT_MODE
                goToState("BREAK_OVER");
#endif \
    // alternate the time (negative now), and "END BREAK"
                if (b_ss % 2 == 0) {
                    // timerLabel->setText("End BRK");
                    timerLabelWarning->setText("End BRK");
                    timerLabelSD->setText("End BRK");
                    timerLabelCuesheet->setText("End BRK");
                } else {
                    QString newtext = QString("-") + QString("%1").arg(b_mm, 2, 10, QChar('0')) + ":" + QString("%1").arg(b_ss, 2, 10, QChar('0'));
                    timerLabelWarning->setText(newtext);
                    timerLabelSD->setText(newtext);
                    timerLabelCuesheet->setText(newtext);
                }
                currentTimerState &= ~LONGTIPTIMEREXPIRED;  // clear
                currentTimerState |= BREAKTIMEREXPIRED;  // set
                // on this transition MainWindow plays the end-of-break sound and, if the user wants
                //   that, starts the next song (on_UIUpdateTimerTick)
            } else {
                // either we have 1 state known (e.g. NONE for 3600 secs), OR
                //   we are not in None state right now, and we know what we're doing (e.g. playing Extras or Singers as break music)
                timerLabelCuesheet->setText("");
                timerLabelWarning->setText("");
                timerLabelSD->setText("");
            }
        } else if (patterLengthSecs < maxPatterLength) {
            // UNDER THE TIME LIMIT
            // timerLabel->setVisible(true);
            // timerLabel->setText(QString("") + QString("%1").arg(mm, 2, 10, QChar('0')) + ":" + QString("%1").arg(ss, 2, 10, QChar('0')));

            QString newtext = QString("") + QString("%1").arg(mm, 2, 10, QChar('0')) + ":" + QString("%1").arg(ss, 2, 10, QChar('0'));

            timerLabelWarning->setVisible(true);
            timerLabelWarning->setText(newtext);

            timerLabelSD->setVisible(!editModeSD); // make visible if SD is NOT in edit mode
            timerLabelSD->setText(newtext);

            timerLabelCuesheet->setVisible(true);
            timerLabelCuesheet->setText(newtext);

            // if (darkmode) {
            //     setTimerLabelColor("#D0D0D0");
            // } else {
            //     setTimerLabelColor("black");
            // }

            goToState("IN_PATTER");

            currentTimerState &= ~LONGTIPTIMEREXPIRED;  // clear
            currentTimerState &= ~BREAKTIMEREXPIRED;    // clear

#ifdef DEBUGCLOCK
            qDebug() << "30 sec warning: " << patterLengthSecs << maxPatterLength-30;
#endif
            if (patterLengthSecs > maxPatterLength-30) {
                currentTimerState |= THIRTYSECWARNING;  // set
            }

        } else if (patterLengthSecs < maxPatterLength + 15) { // it will be red for 15 seconds, before also starting to flash "LONG TIP"
            // OVER THE TIME LIMIT, so make the time-in-patter RED.
            // DDD(patterLengthSecs)
            // DDD(maxPatterLength+15)
            QString newtext = QString("") + QString("%1").arg(mm, 2, 10, QChar('0')) + ":" + QString("%1").arg(ss, 2, 10, QChar('0'));

            timerLabelWarning->setVisible(true);
            timerLabelWarning->setText(newtext);

            timerLabelSD->setVisible(!editModeSD); // make it visible if SD is NOT in edit mode
            timerLabelSD->setText(newtext);

            timerLabelCuesheet->setVisible(true);
            timerLabelCuesheet->setText(newtext);

            goToState("PATTER_OVER");

            currentTimerState |= LONGTIPTIMEREXPIRED;  // set
            currentTimerState &= ~BREAKTIMEREXPIRED;    // clear
            // on this transition MainWindow plays the long tip sound the user chose
        } else {
            // DDD(patterLengthSecs)
            // DDD(maxPatterLength+15)
            // REALLY OVER THE TIME LIMIT!!  So, flash "LONG TIP" alternately with the time-in-patter.

            timerLabelCuesheet->setVisible(true);
            timerLabelWarning->setVisible(true);
            timerLabelSD->setVisible(!editModeSD); // make visible if SD is NOT in edit mode

            goToState("LONG_PATTER");

            if (ss % 2 == 0) {
                timerLabelWarning->setText("LONG");
                timerLabelSD->setText("LONG");
                timerLabelCuesheet->setText("LONG");
            } else {
                QString newtext = QString("") + QString("%1").arg(mm, 2, 10, QChar('0')) + ":" + QString("%1").arg(ss, 2, 10, QChar('0'));
                timerLabelWarning->setText(newtext);
                timerLabelSD->setText(newtext);
                timerLabelCuesheet->setText(newtext);
            }
            // on the transition to LONGTIPTIMERSERIOUS MainWindow plays the second, more insistent
            //   reminder, if the user wants one
            currentTimerState |= LONGTIPTIMEREXPIRED;  // set
            currentTimerState |= LONGTIPTIMERSERIOUS; // set
            currentTimerState &= ~BREAKTIMEREXPIRED;    // clear
        }
    }

    update();  // for future reference, only call update() when absolutely needed.  Most widgets will call update() automatically when
    //   something changes on them.
}

// --------------------------------------------------------------------------
// svgClock wants the 3 or 4 important labels to change color ---------------
// newStateName: { IN_BREAK, BREAK_OVER, IN_SINGER, IN_PATTER, PATTER_OVER, LONG_PATTER }
void svgClock::goToState(QString newStateName) {
#ifdef DEBUGCLOCK
        qDebug() << "svgClock::goToState" << newStateName;
#endif
    emit newState(newStateName);
}

// -------------------------------------------------------------------------
void svgClock::setSDEditMode(bool e) {
    editModeSD = e; // tell the analog clock whether we're in SD edit or playback mode
}

// -------------------------------------------------------------------------
void svgClock::setTimerLabel(clickableLabel *theCuesheetLabel, QLabel *theSDLabel, clickableLabel *theWarningLabel)
{
    timerLabelSD = theSDLabel;
    timerLabelSD->setText("STL");
    timerLabelSD->setVisible(true);

    timerLabelCuesheet = theCuesheetLabel;
    timerLabelCuesheet->setText("STL");
    timerLabelCuesheet->setVisible(true);

    timerLabelWarning = theWarningLabel;
        timerLabelWarning->setText("STL");
        timerLabelCuesheet->setVisible(true);
}

// -------------------------------------------------------------------------
void svgClock::resetPatter(void)
{
    timerLabelSD->setText("00:00");
    timerLabelCuesheet->setText("00:00");
    timerLabelWarning->setText("00:00");

    typeTracker.addStop();
}

// -------------------------------------------------------------------------
void svgClock::setSingingCallSection(QString s)
{
    singingCallSection = s;
}
