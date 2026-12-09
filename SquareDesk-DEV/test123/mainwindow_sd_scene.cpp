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

// MainWindow, SD tab: the dancers in the square -- drawing them, animating them between
//   formations, working out groupness, and their colors, numbers and genders.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "utility.h"
#include <QGraphicsItemGroup>
#include <QGraphicsTextItem>
#include "common.h"
#include "../sdlib/database.h"
#include "sdformationutils.h"
#include <algorithm>  // for random_shuffle

#include "mainwindow_sd_internal.h"

// Only the drawing of the dancers uses these
static QBrush coupleColorBrushes[4] = { QBrush(COUPLE1COLOR),
                             QBrush(COUPLE2COLOR),
                             QBrush(COUPLE3COLOR),
                             QBrush(COUPLE4COLOR)
};
static QFont dancerLabelFont;

// remember for groupness and sequence check later
//
static struct dancer dancers[8];



static QGraphicsItemGroup *generateDancer(QGraphicsScene &sdscene, SDDancer &dancer, int number, bool boy)
{
    static QPen pen(Qt::black, 1.5, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);

    static double rectSize = 16;
    static QRectF rect(-rectSize/2, -rectSize/2, rectSize, rectSize);
    static QRectF directionRect(-2,-rectSize / 2 - 4,4,4);

    // Now we have 2 items, and we only show one of them, depending on gender.  This allows for dynamic changing of gender via menu.
    QGraphicsItem *boyItem = dynamic_cast<QGraphicsItem*>(sdscene.addRect(rect, pen, coupleColorBrushes[number]));
    QGraphicsItem *girlItem = dynamic_cast<QGraphicsItem*>(sdscene.addEllipse(rect, pen, coupleColorBrushes[number]));

// HEXAGON style:
    // QGraphicsPolygonItem *hex = new QGraphicsPolygonItem();
    QPolygonF hexagon;
    qreal side = rectSize/2;
    qreal dx = qSqrt(3)/2 * side;
    hexagon
        << QPointF(dx, -side/2)
        << QPointF(0, -side)
        << QPointF(-dx, -side/2)
        << QPointF(-dx, side/2)
        << QPointF(0, side)
        << QPointF(dx, side/2);
    // hex->setPolygon(hexagon);
    // hex->setPen(pen);
    QGraphicsItem *hexItem = dynamic_cast<QGraphicsItem*>(sdscene.addPolygon(hexagon, pen, coupleColorBrushes[number]));

    boyItem->setVisible(boy);
    girlItem->setVisible(!boy);
    hexItem->setVisible(false);  // always invisible to start

    QGraphicsRectItem *directionRectItem = sdscene.addRect(directionRect, pen, coupleColorBrushes[number]);

    QGraphicsTextItem *label = sdscene.addText(QString("  %1  ").arg(number + 1), // exactly 3 characters wide when numbers used (sets the hjust)
                                               dancerLabelFont);
    label->setDefaultTextColor(Qt::black);

    QRectF labelBounds(label->boundingRect());
    QTransform labelTransform;
    dancer.labelTranslateX =-(labelBounds.left() + labelBounds.width() / 2);
    dancer.labelTranslateY = -(labelBounds.top() + labelBounds.height() / 2);
    labelTransform.translate(dancer.labelTranslateX,
                             dancer.labelTranslateY);
    label->setTransform(labelTransform);

    QList<QGraphicsItem*> items;
    items.append(boyItem);
    items.append(girlItem);
    items.append(hexItem);

    items.append(directionRectItem);
    items.append(label);
    QGraphicsItemGroup *group = sdscene.createItemGroup(items);
    dancer.graphics = group;
    dancer.boyItem = boyItem;
    dancer.girlItem = girlItem;
    dancer.hexItem = hexItem;

    dancer.directionRectItem = directionRectItem;
    dancer.label = label;

    return group;
}

void move_dancers(QList<SDDancer> &sdpeople, double t)
{
    for (int dancerNum = 0; dancerNum < sdpeople.length(); dancerNum++)
    {
        QTransform transform;
        double dancer_x = sdpeople[dancerNum].getX(t);
        double dancer_y = sdpeople[dancerNum].getY(t);
        transform.translate( dancer_x * dancerGridSize,
                             dancer_y * dancerGridSize);
        transform.rotate(sdpeople[dancerNum].getDirection(t));
        sdpeople[dancerNum].graphics->setTransform(transform);

        // in two couple dancing, only couples 1 and 3 exist, others are invisible
        if (gTwoCouplesOnly && (dancerNum / 2) % 2 == 1) {
            sdpeople[dancerNum].graphics->setVisible(false);
        }

        // Gyrations to make sure that the text labels are always upright
        QTransform textTransform;
        textTransform.translate( -sdpeople[dancerNum].labelTranslateX,
                                 -sdpeople[dancerNum].labelTranslateY );
        textTransform.rotate( -sdpeople[dancerNum].getDirection(t));
        textTransform.translate( sdpeople[dancerNum].labelTranslateX,
                                 sdpeople[dancerNum].labelTranslateY );
        sdpeople[dancerNum].label->setTransform(textTransform); // Rotation(-sdpeople[dancerNum].direction);
    }
}


// SEQUENCE ---------
//    returns InOrder, if boys/girls are in order
//            OutOfOrder, otherwise
//            Unknown, if there is no defined ordering for this gender (e.g. dancers are colinear)
void MainWindow::inOrder(struct dancer dancers[])
{
    getDancerOrder(dancers, &boyOrder, &girlOrder);

}

// GROUPNESS --------
int MainWindow::groupNum(struct dancer dancers[], bool top, int coupleNum, int gender) {
//    qDebug() << "searching: " << top << coupleNum << gender;
    for (int i = 0; i < 8; i++) {
        if (!dancers[i].foundInThisRenderingPass) {
            continue;
        }
        if (dancers[i].coupleNum == coupleNum && dancers[i].gender == gender) {
            if (top) {
//                qDebug() << "found: " << dancers[i].topside;
                return(dancers[i].topside);
            } else {
//                qDebug() << "found: " << dancers[i].leftside;
                return(dancers[i].leftside);
            }
        }
    }
    return(-1);  // get rid of warning
}

bool MainWindow::sameGroup(int group1, int group2) {
//    qDebug() << "checking: " << group1 << group2;
    return (group1 == group2 && group1 != -1 && group2 != -1);
}

int MainWindow::whichGroup (struct dancer dancers[], bool top) {
    double minx, maxx, miny, maxy;
    minx = miny = 99;
    maxx = maxy = -99;
    for (int i = 0; i < 8; i++) {
        if (!dancers[i].foundInThisRenderingPass) {
            continue;
        }
        minx = fmin(minx, dancers[i].x);
        miny = fmin(miny, dancers[i].y);
        maxx = fmax(maxx, dancers[i].x);
        maxy = fmax(maxy, dancers[i].y);
    }
//    qDebug() << "min x/y = " << minx << miny << ", max x/y = " << maxx << maxy;
    double dividerx = (minx + maxx)/2.0;  // find midpoint dividers of formation
    double dividery = (miny + maxy)/2.0;
    for (int i = 0; i < 8; i++) {
        if (!dancers[i].foundInThisRenderingPass) {
            continue;
        }
        dancers[i].leftside = (dancers[i].x < dividerx ? 1 : (dancers[i].x > dividerx ? 0 : -1)); // 1 = left, 0 = right, -1 = i dunno
        dancers[i].topside = (dancers[i].y < dividery ? 1 : (dancers[i].y > dividery ? 0 : -1)); // 1 = top, 0 = bottom, -1 = i dunno
//        qDebug() << dancers[i].coupleNum + 1 << (dancers[i].gender == 1 ? "G" : "B") << dancers[i].x << dancers[i].y << dancers[i].topside << dancers[i].leftside;
    }

    int group = -1;
    if ( sameGroup(groupNum(dancers, top, 0, 0), groupNum(dancers, top, 0, 1)) &&
         sameGroup(groupNum(dancers, top, 1, 0), groupNum(dancers, top, 1, 1)) )
    {
        // 1B and 1G in same top group, and 2B and 2G in same top group, so
//        qDebug() << "PARTNER GROUP";
        group = 0;

    } else if ( sameGroup(groupNum(dancers, top, 0, 0), groupNum(dancers, top, 1, 1)) &&
                sameGroup(groupNum(dancers, top, 1, 0), groupNum(dancers, top, 2, 1)) )
    {
        // 1B and 2G in same top group, 2B and 3G in same top group, so
//        qDebug() << "RIGHT HAND LADY GROUP";
        group = 1;
    } else if ( sameGroup(groupNum(dancers, top, 0, 0), groupNum(dancers, top, 2, 1)) &&
                sameGroup(groupNum(dancers, top, 1, 0), groupNum(dancers, top, 3, 1)) )
    {
        // 1B and 3G in same top group, 2B and 4G in same top group, so
//        qDebug() << "OPPOSITE GROUP";
        group = 2;
    } else if ( sameGroup(groupNum(dancers, top, 0, 0), groupNum(dancers, top, 3, 1)) &&
                sameGroup(groupNum(dancers, top, 1, 0), groupNum(dancers, top, 0, 1)) )
    {
        // 1B and 4G in same top group, 2B and 1G in same top group, so
//        qDebug() << "CORNER GROUP";
        group = 3;
    } else {
//        qDebug() << "NO GROUP";
    }

//    qDebug() << "TOP GROUP = " << group;
    return(group);
}

// also sets leftGroup, topGroup, boyOrder, girlOrder in MainWindow object
void MainWindow::decode_formation_into_dancer_destinations(
        const QStringList &sdformation,
        QList<SDDancer> &sdpeople)
{
    int coupleNumber = -1;
    int girl = 0;

    double max_y = static_cast<double>(sdformation.length());
    if (sdformation.first() != "") {
        max_y += 1;  // When double clicking on sequence, there will be "waves" or "8 chain" as an extra entry at beginning
                     //   by compensating for this, the whole diagram will no longer shift downward.
                     //   Don't ask me why it's +1 instead of -1.
    }
    for (int dancerNum = 0; dancerNum < 8; ++dancerNum) {
        dancers[dancerNum].foundInThisRenderingPass = false;
    }

    // Assign each dancer a location based on the picture
    for (int y = 0; y < sdformation.length(); ++y)
    {
        int dancer_start_x = -1;
        bool draw = false;
        int direction = -1.0;

        for (int x = 0; x < sdformation[y].length(); ++x)
        {
            int ch = sdformation[y].at(x).unicode();
            switch (ch)
            {
            case '1' :
            case '2' :
            case '3' :
            case '4' :
                dancer_start_x = x;
                coupleNumber = ch - '1';
                break;
            case 'B':
                girl = 0;
                break;
            case 'G':
                girl = 1;
                break;
            case '<':
                draw = true;
                direction = 270;
                break;
            case '>':
                draw = true;
                direction = 90;
                break;
            case '^':
                draw = true;
                direction = 0;
                break;
            case 'V':
                draw = true;
                direction = 180;
                break;
            case ' ':
            case '.':
            case '\n':
                break;
            default:
                //qDebug() << "Unknown character in SD output" << ch;
                break;
            }
            if (draw)
            {
                if (direction == -1 || coupleNumber == -1)
                {
                    qDebug() << "Drawing state error";
                }
                else
                {
                    int dancerNum = coupleNumber * 2 + girl;
                    if (dancerNum > sdpeople.length())
                    {
                        qDebug() << "Drawing state error dancer count";
                    }
                    else
                    {
                        sdpeople[dancerNum].setDestination(dancer_start_x, y, static_cast<int>(direction) );
//                        QString gend = (girl == 1 ? "G" : "B");
//                        qDebug() << "Couple: " << coupleNumber + 1 << gend << ", x/y: " << dancer_start_x << "," << y;
                        dancers[dancerNum].foundInThisRenderingPass = true;
                        dancers[dancerNum].coupleNum = coupleNumber;
                        dancers[dancerNum].gender = girl;
                        dancers[dancerNum].x = dancer_start_x;
                        dancers[dancerNum].y = y;
                        dancers[dancerNum].leftside = 0;
                        dancers[dancerNum].topside = 0;
                    }
                }
                draw = false;
                direction = -1;
                coupleNumber = -1;

            }
        } /* end of for x */
    } /* end of for y */

//    qDebug() << "END";

    // group-ness check ------------------------
//    qDebug() << "CHECKING FOR LEFT GROUP ------";
    leftGroup = whichGroup(dancers, false);

//    qDebug() << "CHECKING FOR TOP GROUP ------";
    topGroup = whichGroup(dancers, true);

//    qDebug() << "------------------------------";

//    qDebug() << "Left Group: " << *lGroup;  // save for later display
//    qDebug() << "Top Group: " << *tGroup;

    // determine order/sequence of boys and girls, sets boyOrder, girlOrder
    inOrder(dancers);

//    qDebug() << "Boy order: " << *bOrder << ", Girl order: " << *gOrder;

    // -----------------------------------------

    // Now calculate the lowest common divisor for the X position and the scene bounds
    
    bool factors[4];
    double left_x = -1;

    // left_x = min(dancers.x)
    for (int dancerNum = 0; dancerNum < sdpeople.length(); dancerNum++)
    {
        if (!dancers[dancerNum].foundInThisRenderingPass) {
            continue;
        }
        int dancer_start_x = static_cast<int>(sdpeople[dancerNum].getX(1.0));
        if (left_x < 0 || dancer_start_x < left_x)
            left_x = dancer_start_x;
    }

    // calculate a lowest common divisor for X scaling
    for (size_t i = 0; i < sizeof(factors) / sizeof(*factors); ++i)
        factors[i] = true;
    int max_x = -1;

    for (int dancerNum = 0; dancerNum < sdpeople.length(); dancerNum++)
    {
        int dancer_start_x = static_cast<int>(sdpeople[dancerNum].getX(1) - left_x);
        if (dancer_start_x > max_x)
            max_x = dancer_start_x;

        for (size_t i = 0; i < sizeof(factors) / sizeof(*factors); ++i)
        {
            if (0 != (static_cast<unsigned long>(dancer_start_x) % (i + 3)))
            {
                factors[i] = false;
            }
        }
    }
    
    double lowest_factor = 2; // just default to something that won't suck too badly
    for (size_t i = 0; i < sizeof(factors) / sizeof(*factors); ++i)
    {
        if (factors[i])
        {
            lowest_factor = i + 3;
            break;
        }
    }

    max_x /= lowest_factor;
    
    for (int dancerNum = 0; dancerNum < sdpeople.length(); dancerNum++)
    {
        if (!dancers[dancerNum].foundInThisRenderingPass) {
            continue;
        }
        sdpeople[dancerNum].setDestinationScalingFactors(left_x, max_x, max_y, lowest_factor);
    }

}

void MainWindow::update_sd_animations()
{
    sd_animation_t_value += sd_animation_delta_t;
    if (sd_animation_t_value > 1.0)
        sd_animation_t_value = 1.0;
    move_dancers(sd_animation_people, sd_animation_t_value);
    if (sd_animation_t_value < 1.0)
    {
        QTimer::singleShot(static_cast<int>(sd_animation_msecs_per_frame), this, SLOT(update_sd_animations()));
        sd_animation_running = true;
    }
    else
    {
        sd_animation_running = false;
    }
}


void initialize_scene(QGraphicsScene &sdscene, QList<SDDancer> &sdpeople,
                      QGraphicsTextItem *&graphicsTextItemSDStatusBarText,
                      QGraphicsTextItem *&graphicsTextItemSDLeftGroupText,
                      QGraphicsTextItem *&graphicsTextItemSDTopGroupText)
{
#if defined(Q_OS_MAC)
    dancerLabelFont = QFont("Arial", 12);
#else
    dancerLabelFont = QFont("Arial",8);
#endif

    QPen backgroundPen(Qt::black);
    QPen gridPen(Qt::black,0.25,Qt::DotLine);
    QPen axisPen(Qt::darkGray,0.5);
    QBrush backgroundBrush(QColor(240,240,240));

    QRectF backgroundRect(-halfBackgroundSize,
                          -halfBackgroundSize,
                          halfBackgroundSize * 2,
                          halfBackgroundSize * 2);
    sdscene.addRect(backgroundRect, backgroundPen, backgroundBrush);

    graphicsTextItemSDStatusBarText = sdscene.addText("", dancerLabelFont);
    QTransform statusBarTransform;
    statusBarTransform.translate(-halfBackgroundSize, -halfBackgroundSize);
    statusBarTransform.scale(2,2);
    graphicsTextItemSDStatusBarText->setTransform(statusBarTransform);

    // groupness labels
    graphicsTextItemSDLeftGroupText = sdscene.addText("", dancerLabelFont);
    QTransform statusBarTransform2;
    statusBarTransform2.translate(-halfBackgroundSize/8, halfBackgroundSize*7/8);
    graphicsTextItemSDLeftGroupText->setTransform(statusBarTransform2);

    graphicsTextItemSDTopGroupText = sdscene.addText("", dancerLabelFont);
    QTransform statusBarTransform3;
    statusBarTransform3.translate(-halfBackgroundSize, -halfBackgroundSize/8);
    graphicsTextItemSDTopGroupText->setTransform(statusBarTransform3);

    for (double x = -halfBackgroundSize + gridSize;
         x < halfBackgroundSize; x += gridSize)
    {
        QPen &pen(x == 0.0 ? axisPen : gridPen);
        sdscene.addLine(x, -halfBackgroundSize, x, halfBackgroundSize, pen);
        sdscene.addLine(-halfBackgroundSize, x, halfBackgroundSize, x, pen);
    }

    for (int i = 0; i < 4; ++i)
    {
        QTransform boyTransform;
        boyTransform.rotate(-90*i);
        boyTransform.translate(-20, 50);

        QTransform girlTransform;
        girlTransform.rotate(-90*i);
        girlTransform.translate(20, 50);

        SDDancer boy, girl;

        QGraphicsItemGroup *boyGroup = generateDancer(sdscene, boy, i, true);
        QGraphicsItemGroup *girlGroup = generateDancer(sdscene, girl, i, false);

        boyGroup->setTransform(boyTransform);
        girlGroup->setTransform(girlTransform);

        sdpeople.append(boy);
        sdpeople.append(girl);
    }
}

void MainWindow::reset_sd_dancer_locations() {
    decode_formation_into_dancer_destinations(initialDancerLocations, sd_animation_people); // also sets L/Tgroup and B/Gorder
    decode_formation_into_dancer_destinations(initialDancerLocations, sd_fixed_people);     // also sets L/Tgroup and B/Gorder
    // Easiest way to make sure dest and source are the same
    // FIX: Why is this done twice??
    decode_formation_into_dancer_destinations(initialDancerLocations, sd_animation_people); // also sets L/Tgroup and B/Gorder
    decode_formation_into_dancer_destinations(initialDancerLocations, sd_fixed_people);     // also sets L/Tgroup and B/Gorder

    set_sd_last_groupness(); // update groupness strings

    move_dancers(sd_animation_people, 1.0);
    move_dancers(sd_fixed_people, 1.0);
}

void MainWindow::SetAnimationSpeed(AnimationSpeed speed)
{
    switch (speed)
    {
    case AnimationSpeedSlow :
        sd_animation_delta_t = .05;
        sd_animation_msecs_per_frame = 50;
        break;
    case AnimationSpeedMedium:
        sd_animation_delta_t = .1;
        sd_animation_msecs_per_frame = 50;
        break;
    case AnimationSpeedFast:
        sd_animation_delta_t = .2;
        sd_animation_msecs_per_frame = 50;
        break;
        
    case AnimationSpeedOff:
//    default:  // all enums are explicit, no need for default
        sd_animation_delta_t = 1;
        sd_animation_msecs_per_frame = 0;
    }

    if (sd_animation_msecs_per_frame <= 0)
        sd_animation_msecs_per_frame = 1;
    if (sd_animation_msecs_per_frame >= 1000)
        sd_animation_msecs_per_frame = 1;
    if (sd_animation_delta_t < .01)
        sd_animation_delta_t = .01;
    if (sd_animation_delta_t > 1)
        sd_animation_delta_t = 1;
            
//    qDebug() << "Animation speed: " << speed << " :" << sd_animation_delta_t << "/" << sd_animation_msecs_per_frame;
}

// ------------------------------
void SDDancer::setColor(const QColor &color)
{
    pen1 = QPen(QColor(0,0,0), 1.5, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);

    QGraphicsRectItem* rectItem = dynamic_cast<QGraphicsRectItem*>(boyItem);
    rectItem->setBrush(QBrush(color));
    rectItem->setPen(pen1);

    QGraphicsEllipseItem* ellipseItem = dynamic_cast<QGraphicsEllipseItem*>(girlItem);
    ellipseItem->setBrush(QBrush(color));
    ellipseItem->setPen(pen1);

    QGraphicsPolygonItem* polygonItem = dynamic_cast<QGraphicsPolygonItem*>(hexItem);
    polygonItem->setBrush(QBrush(color));
    polygonItem->setPen(pen1);

    directionRectItem->setBrush(QBrush(color));
    directionRectItem->setPen(pen1);
}

// ------------------------------
// Set colors for "Tam-like" dancers
void SDDancer::setColors(const QColor &baseColor, const QColor &outlineColor)
{
    pen1 = QPen(outlineColor, 1.5, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);

    QGraphicsRectItem* rectItem = dynamic_cast<QGraphicsRectItem*>(boyItem);
    rectItem->setBrush(QBrush(baseColor));
    rectItem->setPen(pen1);

    QGraphicsEllipseItem* ellipseItem = dynamic_cast<QGraphicsEllipseItem*>(girlItem);
    ellipseItem->setBrush(QBrush(baseColor));
    ellipseItem->setPen(pen1);

    QGraphicsPolygonItem* polygonItem = dynamic_cast<QGraphicsPolygonItem*>(hexItem);
    polygonItem->setBrush(QBrush(baseColor));
    polygonItem->setPen(pen1);

    directionRectItem->setBrush(QBrush(outlineColor)); // note that nose is filled with outline color
    directionRectItem->setPen(pen1);
}

static void setPeopleColoringScheme(QList<SDDancer> &sdpeople, const QString &colorScheme)
{
    // New colors are: "Normal", "Mental Image", "Sight", "Randomize"
    if (colorScheme == "Normal" || colorScheme == "Color only") {
        sdpeople[COUPLE1 * 2 + 0].setColor(COUPLE1COLOR);
        sdpeople[COUPLE1 * 2 + 1].setColor(COUPLE1COLOR);
        sdpeople[COUPLE2 * 2 + 0].setColor(COUPLE2COLOR);
        sdpeople[COUPLE2 * 2 + 1].setColor(COUPLE2COLOR);
        sdpeople[COUPLE3 * 2 + 0].setColor(COUPLE3COLOR);
        sdpeople[COUPLE3 * 2 + 1].setColor(COUPLE3COLOR);
        sdpeople[COUPLE4 * 2 + 0].setColor(COUPLE4COLOR);
        sdpeople[COUPLE4 * 2 + 1].setColor(COUPLE4COLOR);
    } else if (colorScheme == "Mental Image") {
        sdpeople[COUPLE1 * 2 + 0].setColor(COUPLE1COLOR);
        sdpeople[COUPLE1 * 2 + 1].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE2 * 2 + 0].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE2 * 2 + 1].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE3 * 2 + 0].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE3 * 2 + 1].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE4 * 2 + 0].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE4 * 2 + 1].setColor(GREYCOUPLECOLOR);
    } else if (colorScheme == "Sight") {
        // Sight
        sdpeople[COUPLE1 * 2 + 0].setColor(COUPLE1COLOR);
        sdpeople[COUPLE1 * 2 + 1].setColor(COUPLE1COLOR);
        sdpeople[COUPLE2 * 2 + 0].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE2 * 2 + 1].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE3 * 2 + 0].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE3 * 2 + 1].setColor(GREYCOUPLECOLOR);
        sdpeople[COUPLE4 * 2 + 0].setColor(COUPLE4COLOR);
        sdpeople[COUPLE4 * 2 + 1].setColor(COUPLE4COLOR);
    } else if (colorScheme == "Tam") {
        // Sight
        sdpeople[COUPLE1 * 2 + 0].setColors(TAM_COUPLE1COLOR, TAM_COUPLE1OUTLINECOLOR);
        sdpeople[COUPLE1 * 2 + 1].setColors(TAM_COUPLE1COLOR, TAM_COUPLE1OUTLINECOLOR);
        sdpeople[COUPLE2 * 2 + 0].setColors(TAM_COUPLE2COLOR, TAM_COUPLE2OUTLINECOLOR);
        sdpeople[COUPLE2 * 2 + 1].setColors(TAM_COUPLE2COLOR, TAM_COUPLE2OUTLINECOLOR);
        sdpeople[COUPLE3 * 2 + 0].setColors(TAM_COUPLE3COLOR, TAM_COUPLE3OUTLINECOLOR);
        sdpeople[COUPLE3 * 2 + 1].setColors(TAM_COUPLE3COLOR, TAM_COUPLE3OUTLINECOLOR);
        sdpeople[COUPLE4 * 2 + 0].setColors(TAM_COUPLE4COLOR, TAM_COUPLE4OUTLINECOLOR);
        sdpeople[COUPLE4 * 2 + 1].setColors(TAM_COUPLE4COLOR, TAM_COUPLE4OUTLINECOLOR);
    } else {
        // Randomize
        // Random, or Random Color only (every time we get here, we get new colors!
        QColor randomColors[8] = {RANDOMCOLOR1, RANDOMCOLOR2, RANDOMCOLOR3, RANDOMCOLOR4,
                   RANDOMCOLOR5, RANDOMCOLOR6, RANDOMCOLOR7, RANDOMCOLOR8};
        int indexes[8] ={0,1,2,3,4,5,6,7};

        std::shuffle(std::begin(indexes), std::end(indexes), std::mt19937(std::random_device()())); // >= C++17

        sdpeople[COUPLE1 * 2 + 0].setColor(randomColors[indexes[0]]);
        sdpeople[COUPLE1 * 2 + 1].setColor(randomColors[indexes[1]]);
        sdpeople[COUPLE2 * 2 + 0].setColor(randomColors[indexes[2]]);
        sdpeople[COUPLE2 * 2 + 1].setColor(randomColors[indexes[3]]);
        sdpeople[COUPLE3 * 2 + 0].setColor(randomColors[indexes[4]]);
        sdpeople[COUPLE3 * 2 + 1].setColor(randomColors[indexes[5]]);
        sdpeople[COUPLE4 * 2 + 0].setColor(randomColors[indexes[6]]);
        sdpeople[COUPLE4 * 2 + 1].setColor(randomColors[indexes[7]]);
    }
}

// static
void MainWindow::setPeopleNumberingScheme(QList<SDDancer> &sdpeople, const QString &numberScheme)
{
    // New numbers are: "None", "Numbers", "Names"
    bool showDancerLabels = (numberScheme != "None");

    if (numberScheme == "None") {
        // None/Invisible
    } else if (numberScheme == "Numbers"){
        // Numbers
        for (int dancerNum = 0; dancerNum < sdpeople.length(); ++dancerNum)
        {
            sdpeople[dancerNum].label->setPlainText("  " + QString::number(1 + dancerNum/2) + "  ");
        }
    } else {
        // Names
        for (int dancerNum = 0; dancerNum < sdpeople.length(); ++dancerNum)
        {
            QString dancerName;
            switch (dancerNum) {
                case 0: dancerName = ui->boy1->text(); break;
                case 1: dancerName = ui->girl1->text(); break;
                case 2: dancerName = ui->boy2->text(); break;
                case 3: dancerName = ui->girl2->text(); break;
                case 4: dancerName = ui->boy3->text(); break;
                case 5: dancerName = ui->girl3->text(); break;
                case 6: dancerName = ui->boy4->text(); break;
                case 7: dancerName = ui->girl4->text(); break;
                default: break;
            }
            sdpeople[dancerNum].label->setPlainText((dancerName + "   ").left(3));
        }
    }

    for (int dancerNum = 0; dancerNum < sdpeople.length(); ++dancerNum)
    {
        sdpeople[dancerNum].label->setVisible(showDancerLabels);
    }


}

static void setPeopleGenderingScheme(QList<SDDancer> &sdpeople, const QString &genderScheme)
{
    // New genders are: "Normal", "Arky (reversed)", "Randomize", "None (hex)"
    for (int dancerNum = 0; dancerNum < sdpeople.length(); ++dancerNum)
    {
        if (genderScheme == "Normal") {
            sdpeople[dancerNum].boyItem->setVisible(dancerNum % 2 == 0);   // even dancer nums are boys
            sdpeople[dancerNum].girlItem->setVisible(dancerNum % 2 == 1);  // odd dancer nums are girls
            sdpeople[dancerNum].hexItem->setVisible(false);
        } else if (genderScheme == "Arky (reversed)") {
            sdpeople[dancerNum].boyItem->setVisible(dancerNum % 2 == 1);   // even dancer nums are girls
            sdpeople[dancerNum].girlItem->setVisible(dancerNum % 2 == 0);  // odd dancer nums are girls
            sdpeople[dancerNum].hexItem->setVisible(false);
        } else if (genderScheme == "Randomize") {
            bool randBoyGirl = rand() > (RAND_MAX / 2); // 50% boy, 50% girl; persistent until next Randomize
            sdpeople[dancerNum].boyItem->setVisible(randBoyGirl);
            sdpeople[dancerNum].girlItem->setVisible(!randBoyGirl);
            sdpeople[dancerNum].hexItem->setVisible(false); // not doing genderless dancers yet
        } else if (genderScheme == "None (hex)") {
            sdpeople[dancerNum].boyItem->setVisible(false);   // even dancer nums are girls
            sdpeople[dancerNum].girlItem->setVisible(false);  // odd dancer nums are girls
            sdpeople[dancerNum].hexItem->setVisible(true);    // show genderless checkers
        }
    }
}

void MainWindow::setSDCoupleColoringScheme(const QString &colorScheme)
{
    setPeopleColoringScheme(sd_animation_people, colorScheme);
    setPeopleColoringScheme(sd_fixed_people, colorScheme);
    prefsManager.SetSDColoringScheme(colorScheme);  // remember it
}

void MainWindow::setSDCoupleNumberingScheme(const QString &numberScheme)
{
//    qDebug() << "setSDCoupleNumberingScheme: " << numberScheme;
    setPeopleNumberingScheme(sd_animation_people, numberScheme);
    setPeopleNumberingScheme(sd_fixed_people, numberScheme);
    prefsManager.SetSDNumberingScheme(numberScheme);  // remember it
}

void MainWindow::setSDCoupleGenderingScheme(const QString &genderScheme)
{
//    qDebug() << "setSDCoupleGenderingScheme: " << genderScheme;
    setPeopleGenderingScheme(sd_animation_people, genderScheme);
    setPeopleGenderingScheme(sd_fixed_people, genderScheme);
    prefsManager.SetSDGenderingScheme(genderScheme);  // remember it
}
