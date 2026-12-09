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

// MainWindow: filtering the song table by the search box and the current category.

#include "globaldefines.h"

#include <QSet>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "perftimer.h"
#include "songlistmodel.h"

#include <algorithm>
#include <string>

#include <dirent.h>     // directoryFingerprint() reads directories with readdir() directly:
#include <sys/stat.h>   //   see the measurements in its comment (Issue #1703)

bool filterContains(QString str, const QStringList &list)
{
    if (list.isEmpty())
        return true;
    //    // Make "it's" and "its" equivalent.
    //    str.replace("'","");

    str.replace(spanPrefixRemover, "\\1"); // remove <span style="color:#000000"> and </span> title string coloring

    int title_end = str.indexOf(title_tags_remover); // locate tags
    str.replace(title_tags_remover, " ");

    // A '/' in an Apple Music playlist name or title is shown as APPLE_MUSIC_SLASH_UNICODE, but
    //   the user will type a plain '/', so treat the two as the same character.  Folding toward
    //   '/' (on both sides) leaves the metadata columns, which keep their real '/', still
    //   matching too.  It swaps one QChar for one QChar, so title_end and index stay valid
    //   (issue #1778).
    const QChar appleMusicSlash(APPLE_MUSIC_SLASH_UNICODE);
    str.replace(appleMusicSlash, '/');

    int index = 0;

    if (title_end < 0) title_end = str.length();

    for (const auto &t : list)
    {
        QString filterWord(t);
        filterWord.replace(appleMusicSlash, '/'); // in case it was pasted in from a title
        bool tagsOnly(false);
        bool exclude(false);

        while (filterWord.length() > 0 &&
               ('#' == filterWord[0] ||
                '-' == filterWord[0]))
        {
            tagsOnly = ('#' == filterWord[0]);
            exclude = ('-' == filterWord[0]);
            filterWord.remove(0,1);
        }
        if (filterWord.length() == 0)
            continue;

        // Keywords can get matched in any order
        if (index > title_end)
            index = title_end;
        int i = str.indexOf(filterWord,
                            tagsOnly ? title_end : (exclude ? 0 : index),
                            Qt::CaseInsensitive);
        if (i < 0)
        {
            if (!exclude)
                return false;
        }
        else
        {
            if (exclude)
                return false;
        }
        if (!tagsOnly && !exclude)
            index = i + t.length();
    }
    return true;
}

// --------------------------------------------------------------------------------
void MainWindow::filterMusic()
{
    // qDebug() << "filterMusic()" << typeSearch << labelSearch << titleSearch << searchAllFields;

    PerfTimer t("filterMusic", __LINE__);
    t.start(__LINE__);

    //    static QRegularExpression rx("(\\ |\\,|\\.|\\:|\\t\\')"); //RegEx for ' ' or ',' or '.' or ':' or '\t', includes ' to handle the "it's" case.
    // static QRegularExpression rx("(\\ |\\,|\\.|\\:|\\t)"); //RegEx for ' ' or ',' or '.' or ':' or '\t', does NOT include ' now
    static QRegularExpression rx("(\\ |\\,|\\:|\\t)"); //RegEx for ' ' or ',' or '.' or ':' or '\t', does NOT include ' or . now

    QStringList label = labelSearch.split(rx);
    QStringList type  = typeSearch.split(rx);
    QStringList title = titleSearch.split(rx);

    //    qDebug() << "filterMusic: title: " << title;
    ui->songTable->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);  // DO NOT SET height of rows (for now)

    ui->songTable->setSortingEnabled(false);

    // The Apple Music metadata columns take part in the search too, but only the ones that are
    //   actually SHOWING (issue #1740, item 4).  Searching a hidden column would produce matches
    //   with no visible explanation -- "why is this row here?" -- and it makes View > Columns do
    //   useful double duty: turning a column on is also how you start searching it.
    // Artist joined the list in issue #1793; it arrived with #1744 after this list was written.
    //   Rating (stars), Date Added and Date Last Played (locale dates) are left out on purpose:
    //   typed text can't match stars, and digits in a date would match label-number searches all
    //   over the place.
    // Playlist joined in issue #1799, when a playlist row's Type (SquareDesk or Apple Music) stopped
    //   carrying the playlist's name; turning the column on is how a playlist name stays
    //   searchable.  # is left out for the same reason as the dates: its digits would match label
    //   numbers.
    // Worked out once here rather than per row.
    QList<int> searchableMetaCols;
    for (int col : { kAlbumCol, kAlbumArtistCol, kArtistCol, kComposerCol, kCommentsCol, kYearCol, kDurationCol,
                     kPlaylistNameCol }) {
        if (!ui->songTable->isColumnHidden(col)) {
            searchableMetaCols.append(col);
        }
    }

    // ?call search (Issue #1598): the songs with a cuesheet containing the phrase are worked
    //   out once here (from the in-memory indexes, no disk or fuzzy matching), not per row.
    //   A bare "?" shows everything, just like an empty search field.
    QSet<QString> cuesheetSearchSongs;
    bool filterByCuesheets = cuesheetSearchMode && !cuesheetSearchPhrase.isEmpty();
    if (filterByCuesheets) {
        cuesheetSearchSongs = songsWithCuesheetsContaining(cuesheetSearchPhrase);
    }

    int initialRowCount = ui->songTable->rowCount();
    int rowsVisible = initialRowCount;
    int firstVisibleRow = -1;
    for (int i=0; i<ui->songTable->rowCount(); i++) {
        if (cuesheetSearchMode) {
            bool show = !filterByCuesheets ||
                        cuesheetSearchSongs.contains(ui->songTable->item(i, kPathCol)->data(Qt::UserRole).toString());
            ui->songTable->setRowHidden(i, !show);
            rowsVisible -= (show ? 0 : 1);
            if (show && firstVisibleRow == -1) {
                firstVisibleRow = i;
            }
            continue;
        }

//        QString songTitle = getTitleColText(ui->songTable, i);
        QString songTitle = dynamic_cast<QLabel*>(ui->songTable->cellWidget(i, kTitleCol))->text();

        QString songType = ui->songTable->item(i,kTypeCol)->text();
        QString songLabel = ui->songTable->item(i,kLabelCol)->text();

        bool show = true;

        // if (!filterContains(songLabel,label)
        //     || !filterContains(songType, type)
        //     || !filterContains(songTitle, title))
        // {
        //     show = false;
        // }

        // qDebug() << "filter: " << searchAllFields << songTitle << title << filterContains(songTitle, title);
        // show = (searchAllFields
        //           ? filterContains(songLabel,label) || filterContains(songType, type) || filterContains(songTitle, title)
        //           : !(!filterContains(songLabel,label) || !filterContains(songType, type) || !filterContains(songTitle, title))
        //             );

        if (!searchAllFields) {
            if (!filterContains(songLabel,label) || !filterContains(songType, type) || !filterContains(songTitle, title))
            {
                show = false;
            }
        } else {
            // search all fields with a single word, e.g. "foo",
            // in this case, the titleSearch variable contains the thing to search for
            if (!filterContains(songLabel,title) && !filterContains(songType, title) && !filterContains(songTitle, title)) {
                show = false;

                // ...and the visible Apple Music columns count as "all fields" too.  Only
                //   reached when the three original fields already missed, so this costs nothing
                //   for a row that has already matched.
                for (int col : std::as_const(searchableMetaCols)) {
                    QTableWidgetItem *item = ui->songTable->item(i, col);
                    if (item && !item->text().isEmpty() && filterContains(item->text(), title)) {
                        show = true;
                        break;
                    }
                }
            }
        }

        ui->songTable->setRowHidden(i, !show);
        rowsVisible -= (show ? 0 : 1); // decrement row count, if hidden
        if (show && firstVisibleRow == -1) {
            firstVisibleRow = i;
        }
    }
    ui->songTable->setSortingEnabled(true);

    t.elapsed(__LINE__);

    // qDebug() << "filterMusic::firstVisibleRow: " << firstVisibleRow;

    // When nothing is filtered out (e.g. the search field was just cleared with its "X"), keep the
    //   song that was already highlighted, and scroll back to it, instead of jumping to row 0
    //   (issue #1787).  That's the "search to find it, clear to see it in context" case.  While a
    //   search is actually narrowing the list, the first match is highlighted as before, so that
    //   Enter/UP/DOWN work straight from the search field.
    QModelIndexList selectedRows = ui->songTable->selectionModel()->selectedRows();
    if (rowsVisible == initialRowCount && !selectedRows.isEmpty()) {
        // The rows were only just un-hidden, and the table would normally lay itself out (and
        //   resize its scrollbar) later; until then the scrollbar still has the old, filtered-down
        //   range, so a scrollTo() gets clamped to the top.  Deferring with QTimer::singleShot(0)
        //   is NOT enough (it runs before the table's own delayed layout), so force the layout now.
        ui->songTable->doItemsLayout();
        ui->songTable->scrollTo(selectedRows.first(), QAbstractItemView::PositionAtCenter);
    } else if (rowsVisible > 0) {
        // qDebug() << "good select row!" << firstVisibleRow;
        ui->songTable->selectRow(firstVisibleRow);
    }
    ui->search->setFocus();  // restore focus after selectRow

    t.stop(__LINE__);
}
