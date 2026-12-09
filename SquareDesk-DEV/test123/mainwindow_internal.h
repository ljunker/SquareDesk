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

#ifndef MAINWINDOW_INTERNAL_H
#define MAINWINDOW_INTERNAL_H

// Shared by the mainwindow_*.cpp files, which together implement MainWindow.
//
// MainWindow's member functions are spread over many files by topic (see the table in
//   mainwindow.h).  The globals and free helper functions below are used by more than one of
//   those files, so they are declared here, once, instead of with an extern in each file.
//   This is a private header: only MainWindow's own .cpp files include it.

#include <QColor>
#include <QRegularExpression>
#include <QString>

class flexible_audio;
class MyTableWidget;
class MySlider;
class QLayout;
class QSlider;
class QWidget;

// --- defined in mainwindow.cpp ------------------------------------------------------------

extern flexible_audio *cBass;                  // the audio engine

extern QString title_tags_prefix;              // HTML around each tag in a song title
extern QString title_tags_suffix;
extern QRegularExpression title_tags_remover;  // strips those tags off again
extern QRegularExpression spanPrefixRemover;   // strips the color <span> off a title

// The three top-level items of the tree on the Music tab (issue #1751)
extern const char *kCharStarStringTracks;
extern const char *kCharStarStringPlaylists;
extern const char *kCharStarStringAppleMusic;

bool isChildWidgetOfAnyLayout(QLayout *layout, QWidget *widget);
void setVisibleWidgetsInLayout(QLayout *layout, bool visible);
bool isVisibleWidgetsInLayout(QLayout *layout);

// --- defined in mainwindow_playback.cpp ---------------------------------------------------

int voltageLevelForVolumeSlider(int value);
void InitializeSeekBar(MySlider *seekBar);
void SetSeekBarPositionWithoutValueChanged(QSlider *seekBar, int currentPos_i);
void SetSeekBarNoSongLoaded(QSlider *seekBar);
int KnobToSlider(int knobValue);
int SliderToKnob(int sliderValue);

// --- defined in mainwindow_songtable.cpp --------------------------------------------------

void addStringToLastRowOfSongTable(QColor &textCol, MyTableWidget *songTable,
                                   QString str, int column);
QString getTitleColText(MyTableWidget *songTable, int row);
QString getTitleColTitle(MyTableWidget *songTable, int row);

#endif // MAINWINDOW_INTERNAL_H
