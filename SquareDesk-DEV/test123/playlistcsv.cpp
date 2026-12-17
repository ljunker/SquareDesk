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

#include "playlistcsv.h"

#include "playlist_constants.h"

#include <QRegularExpression>

// Adapted from: https://github.com/hnaohiro/qt-csv/blob/master/csv.cpp
// Adapted from: https://github.com/hnaohiro/qt-csv/blob/master/csv.cpp
QStringList parseCsvLine(const QString &string)
{
    enum State { Normal,
                 Quote } state = Normal;
    QStringList fields;
    QString value;

    for (int i = 0; i < string.size(); i++)
    {
        QChar current = string.at(i);

        // Normal state
        if (state == Normal)
        {
            // Comma
            if (current == ',' || current == ';') // semicolon may be used in non-en_us locales
            {
                // Save field
                fields.append(value);
                value.clear();
            }

            // Double-quote
            else if (current == '"')
                state = Quote;

            // Other character
            else
                value += current;
        }

        // In-quote state
        else if (state == Quote)
        {
            // Another double-quote
            if (current == '"')
            {
                if (i + 1 < string.size())
                {
                    QChar next = string.at(i + 1);

                    // A double double-quote?
                    if (next == '"')
                    {
                        value += '"';
                        i++;
                    } else
                        state = Normal;
                }
            }

            // Other character
            else
                value += current;
        }
    }
    if (!value.isEmpty())
        fields.append(value);

    return fields;
}

QString playlistCsvLine(const PlaylistCsvRow &row)
{
    QString path = row.path;
    path.replace("\"", "\"\""); // a QUOTE in the path becomes a DOUBLE QUOTE in CSV
    return "\"" + path + "\"," + row.pitch + "," + row.tempo;
}

void writePlaylistCsv(QTextStream &out, const QList<PlaylistCsvRow> &rows)
{
    out << CSV_HEADER_STRING << Qt::endl; // NOTE: This is a RELATIVE PATH, and "relpath" is used to detect that.
    for (const PlaylistCsvRow &row : rows) {
        out << playlistCsvLine(row) << Qt::endl;
    }
}

QList<PlaylistCsvRow> readPlaylistCsv(QTextStream &in)
{
    QList<PlaylistCsvRow> rows;
    in.readLine(); // the header, should be "relpath,pitch,tempo"
    while (!in.atEnd()) {
        const QString line = in.readLine();
        if (line.isEmpty()) {
            continue;
        }
        const QStringList fields = parseCsvLine(line);
        if (fields.length() != 3) {
            continue; // skip lines that don't have exactly 3 fields
        }
        rows.append({fields[0], fields[1], fields[2]});
    }
    return rows;
}

bool isPlaylistMarkerPath(const QString &path)
{
    static const QRegularExpression dotMusicSuffix(SUPPORTED_AUDIO_EXTENSIONS_REGEX,
                                                   QRegularExpression::CaseInsensitiveOption);
    QString shortTitle = path.split('/').last();
    shortTitle.replace(dotMusicSuffix, "");

    static const QRegularExpression markerPattern("[=\\-_+]{3,}");
    return markerPattern.match(shortTitle).hasMatch();
}
