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

#ifndef MAINWINDOW_CUESHEETS_INTERNAL_H
#define MAINWINDOW_CUESHEETS_INTERNAL_H

// Shared by the mainwindow_cuesheet*.cpp files.  Matching songs to cuesheets is in
//   mainwindow_cuesheets.cpp; the Levels column, ?call searches and finding a song's cuesheets
//   all use it.  This is a private header: only those files include it.

#include <QChar>
#include <QSet>
#include <QString>
#include <QStringList>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
class CuesheetWithRanking {
public:
    QString filename;
    QString name;
    int score;
};
#pragma clang diagnostic pop

bool CompareCuesheetWithRanking(CuesheetWithRanking *a, CuesheetWithRanking *b);

// Everything the match predicate needs to know about one leveled cuesheet,
// precomputed once so repeated matching stays cheap.
struct LeveledCuesheet {
    QString absoluteFilePath;
    QString completeBaseName;
    QString type;
    QChar category;
    int catalogNumber;
    QSet<QString> words;
};

// Same idea, for the song side of the comparison.
struct SongMatchInfo {
    QString origPath;
    bool isPatter;
    QString completeBaseName;
    int catalogNumber;
    QSet<QString> words;
};

// --- defined in mainwindow_cuesheets.cpp --------------------------------------------------

QStringList splitIntoWords(const QString &str1);
int compareSortedWordListsForRelevance(const QStringList &l1, const QStringList l2);
QChar levelNameToCategory(const QString &levelName);
LeveledCuesheet makeLeveledCuesheet(const QString &type, const QString &absoluteFilePath, QChar category);
bool cuesheetCouldMatchSong(const SongMatchInfo &song, const LeveledCuesheet &cuesheet);
QString orderCategories(const QString &levelsFound);

#endif // MAINWINDOW_CUESHEETS_INTERNAL_H
