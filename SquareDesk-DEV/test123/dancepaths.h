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

// Where the files of a dance (Dance Arranger, SD tab) live, and the small parsers for them
//   (issue #36).  A dance is a folder <musicRoot>/sd/dances/<dance> with:
//     F1-name.txt .. F4-name.txt   frames (sequences); capital F = shown in the central widget,
//                                  small f = shown in the sidebar
//     deleted.txt                  archive of deleted sequences
//     sequenceUsed.csv             GOOD/BAD/UNRATED ratings, the last line for a sequence wins

#ifndef DANCEPATHS_H
#define DANCEPATHS_H

#include <QString>
#include <QPair>
#include <QStringList>

namespace DancePaths {
// The dance that is loaded when none was chosen yet.
inline const QString kDefaultDanceName = QStringLiteral("SampleDance");

// The values are stored as ints (sequenceStatus) and must not change.
enum SequenceStatus { Unrated = 0,
                      Good = 1,
                      Bad = 2 };

QString danceDir(const QString &musicRoot, const QString &dance);
// frameNumber is 1..4; central selects F (central widget) or f (sidebar)
QString frameFileName(int frameNumber, const QString &name, bool central);
QString frameFilePath(const QString &musicRoot, const QString &dance, int frameNumber, const QString &name, bool central);
QString deletedFilePath(const QString &musicRoot, const QString &dance);
QString sequencesUsedPath(const QString &musicRoot, const QString &dance);

// "F1-biggie.txt" -> {"1", "biggie", "central"}, "f3-hard.txt" -> {"3", "hard", "sidebar"};
//   an empty list if fileName is not a frame file name.
QStringList parseFrameFileName(const QString &fileName);

// Creates sequenceUsed.csv with its header line, if it does not exist yet.  False on error.
bool ensureSequencesUsedFile(const QString &path);
// One line of sequenceUsed.csv.  reason is a short code without commas ("NA" if none).
QString sequencesUsedLine(const QString &utcIsoTime, const QString &author, const QString &sequenceID,
                          SequenceStatus status, const QString &reason);
// "GOOD"/"BAD"/"UNRATED" -> status; anything else is Unrated, and *ok (if given) is false.
SequenceStatus statusFromString(const QString &s, bool *ok = nullptr);
QString statusToString(SequenceStatus status);

// The reasons offered when a sequence is marked BAD: {code, description}.
QList<QPair<QString, QString>> badReasons();

// One line of a frame file as the SD calls to send: the designator at the start in capitals
//   (HEADS, SIDES, ALL, CENTERS, ENDS), a trailing comma removed, and "A & B" split into two
//   calls (e.g. "Heads Lead Right & Veer Left").  Comment lines "( ... )" are one item.
QStringList frameLineToCalls(const QString &line);
} // namespace DancePaths

#endif // DANCEPATHS_H
