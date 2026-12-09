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

#ifndef MAINWINDOW_SD_INTERNAL_H
#define MAINWINDOW_SD_INTERNAL_H

// Shared by the mainwindow_sd*.cpp files, which together implement the SD tab.
//   This is a private header: only those files include it.

#include <QHash>
#include <QString>
#include <QStringList>

#include "../sdlib/database.h"   // dance_level

//#define NO_TIMING_INFO 1

// Columns of tableWidgetCurrentSequence
inline constexpr int kColCurrentSequenceCall = 0;
inline constexpr int kColCurrentSequenceFormation = 1;

#ifndef NO_TIMING_INFO
inline constexpr int kColCurrentSequenceTiming = 2;
#include "sdsequencecalllabel.h"
#endif

// Sizes, in pixels
inline constexpr double dancerGridSize = 16;
inline constexpr double backgroundSquareCount = 8;
inline constexpr double gridSize = 32;
inline constexpr double halfBackgroundSize = gridSize * backgroundSquareCount / 2;
inline constexpr double currentSequenceIconSize = 64;
inline constexpr double sdListIconSize = 128;

// Text that sd prints or expects
inline constexpr const char *str_exit_from_the_program = "exit from the program";
inline constexpr const char *str_abort_this_sequence = "abort this sequence";
inline constexpr const char *str_square_your_sets = "square your sets";
inline constexpr const char *strBracketsSubsidiaryCall = "[SUBSIDIARY CALL]";
inline constexpr const char *strLTAnythingGT = "<ANYTHING>";
inline constexpr const char *str_undo_last_call = "undo last call";

// Marks a sequence table row whose call can be clicked
inline const QString stringClickableCall("clickable call!");

// --- helpers -----------------------------------------------------------------------------

class QGraphicsScene;
class QGraphicsTextItem;
class QRegularExpression;
class SDDancer;

// defined in mainwindow_sd_scene.cpp
void move_dancers(QList<SDDancer> &sdpeople, double t);
void initialize_scene(QGraphicsScene &sdscene, QList<SDDancer> &sdpeople,
                      QGraphicsTextItem *&graphicsTextItemSDStatusBarText,
                      QGraphicsTextItem *&graphicsTextItemSDLeftGroupText,
                      QGraphicsTextItem *&graphicsTextItemSDTopGroupText);

// defined in mainwindow_sd_calls.cpp
QString toCamelCase(const QString &s);
extern QRegularExpression who;   // the "who" at the start of a call: "Heads", "Center 4", ...

// --- state, defined in mainwindow_sd.cpp --------------------------------------------------

extern int initialTableWidgetCurrentSequenceDefaultSectionSize;
extern QStringList initialDancerLocations;
extern bool gTwoCouplesOnly;

// Human-readable name for each dance_level, as shown in the UI and persisted
// in the preferences.
extern QHash<dance_level, QString> sdLevelEnumsToStrings;

#endif // MAINWINDOW_SD_INTERNAL_H
