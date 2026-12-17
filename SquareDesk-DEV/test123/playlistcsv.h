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

// The CSV format of SquareDesk playlists (.csv files in the playlists folder), without the
//   table widgets that show them, so that it can be unit tested (issue #5).
//
//   relpath,pitch,tempo
//   "/patter/RIV 307 - Going to Ceili.mp3",0,125
//   "/singing/ESP 1041 - All Of Me.mp3",-1,100%
//
// The path is relative to the music folder, always in double quotes, with any double quote
//   inside it doubled.  Pitch is in semitones, tempo in BPM or percent.

#ifndef PLAYLISTCSV_H
#define PLAYLISTCSV_H

#include <QList>
#include <QString>
#include <QStringList>
#include <QTextStream>

struct PlaylistCsvRow {
    QString path; // relative to the music folder (or absolute, in old playlists)
    QString pitch;
    QString tempo;

    bool operator==(const PlaylistCsvRow &other) const
    {
        return path == other.path && pitch == other.pitch && tempo == other.tempo;
    }
};

// Splits one CSV line into its fields.  Handles commas inside double quotes and doubled
//   double quotes.  A semicolon separates fields too, for files saved in locales that use it.
//   An empty LAST field is dropped ("a,b," gives 2 fields).
QStringList parseCsvLine(const QString &line);

// One row of a playlist file, without the line end.
QString playlistCsvLine(const PlaylistCsvRow &row);

// Writes a whole playlist: the header line, then one line per row.
void writePlaylistCsv(QTextStream &out, const QList<PlaylistCsvRow> &rows);

// Reads a whole playlist written by writePlaylistCsv() (or an older SquareDesk).  The first
//   line is the header and is skipped; blank lines and lines without exactly 3 fields are
//   skipped too.
QList<PlaylistCsvRow> readPlaylistCsv(QTextStream &in);

// A marker (separator) row of a playlist, which starts a new tip (issue #1547): its file name,
//   without folder and audio extension, holds 3 or more of = - _ + in a row.
bool isPlaylistMarkerPath(const QString &path);

#endif // PLAYLISTCSV_H
