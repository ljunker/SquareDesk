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

#ifndef CUESHEETMATCHER_H
#define CUESHEETMATCHER_H

#include <QMultiMap>
#include <QString>
#include <QStringList>

// How well an audio filename matches a cuesheet filename, from 0 (no match) to 100.
//
//   fn and cn are complete base names, e.g. "ESP 1041 - All Of Me" and "ESP 1041 - All Of Me.2".
//   labelName2labelID maps lower-case label names to lower-case label IDs ("rhythm" -> "rr"),
//   so that "Rhythm 103 - ..." matches "RR 103 - ...".
//
//   100       the names are the same once parenthesized text, whitespace, a trailing ".<digit>"
//             and New Beat's "NB-<num>" spelling are normalized
//    95, 90   one name contains all the words (of 3+ letters) of the other, fuzzily
//    36..89   label and label number match, plus a part for the title words
//     0       anything else, including scores of 35 or less
//
//   A letter suffix on the label number ("RR 103B" for a B side or a flip version) does not stop
//   a match with the plain number ("RR 103"); it scores a little below an exact match.
//
//   When debugOut is not null, every step of the scoring is appended to it, for the
//   Cuesheet Matching Debug dialog.
//
//   Thread-safe: buildCuesheetSearchIndex() calls it from several threads at once.
int cuesheetMatchScore(const QString &fn, const QString &cn,
                       const QMultiMap<QString, QString> &labelName2labelID = {},
                       QStringList *debugOut = nullptr);

#endif // CUESHEETMATCHER_H
