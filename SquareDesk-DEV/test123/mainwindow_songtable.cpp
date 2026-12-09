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

// MainWindow: the song table -- columns and their visibility, sorting, selection,
//   search, title formatting, and the song table's context menu.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QAction>        // for the QActions customTreeWidgetMenuRequested() holds on to
#include <QMenu>
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "perftimer.h"
#include "tablenumberitem.h"
#include "tablelabelitem.h"
#include "songlistmodel.h"
#include "mytablewidget.h"

using namespace std;



// ----------------------------------------------------------------------
// songTable tells us when the user has finished resizing a column, and we persist the lot.
//   Same division of labour as handleNewSort(): the table knows the format, MainWindow owns the
//   preferences (issue #1744).
void MainWindow::handleNewColumnWidths(const QString &widthString)
{
    prefsManager.SetsongTableColumnWidths(widthString);
}

// ----------------------------------------------------------------------
void MainWindow::updateSongTableColumnView()
{
    QHeaderView *headerView = ui->songTable->horizontalHeader();

    // ORDER MATTERS: the header has to be configured BEFORE anything is hidden.
    //
    // QHeaderViewPrivate::hasAutoResizeSections() is
    //     stretchSections || stretchLastSection || contentsSections
    // -- setStretchLastSection() counts, contrary to what an earlier comment here claimed.  And
    //   setSectionHidden() branches on it:
    //
    //       if (!d->hasAutoResizeSections())
    //           resizeSection(logicalIndex, 0);   // zero it here and now
    //       ...
    //       if (d->hasAutoResizeSections())
    //           d->doDelayedResizeSections();     // or leave it to a delayed relayout
    //
    // The .ui ships with horizontalHeaderStretchLastSection = true.  With the hiding done first,
    //   the very first call took the auto-resize branch: sections were never zeroed, only a
    //   delayed relayout was posted -- and this same function then turned stretchLastSection off,
    //   so that relayout found no auto-resize sections and left every Interactive section at its
    //   stored size.  A column hidden at startup kept its full width, painting nothing, which is
    //   the blank column reported in issue #1744.  (Almost certainly also the "spurious blank
    //   column between Age and Album" seen in the attempts that were reverted.)
    //
    // Configuring the header first means stretchLastSection is already false by the time anything
    //   is hidden, so Qt takes the explicit resizeSection(col, 0) branch every time.
    headerView->setSectionResizeMode(kNumberCol, QHeaderView::Fixed);  // Audition: never user-resizable
    headerView->setSectionResizeMode(kTypeCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kLabelCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kTitleCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kLevelsCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kRecentCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kAgeCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kPitchCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kTempoCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kAlbumCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kAlbumArtistCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kComposerCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kCommentsCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kYearCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kDurationCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kArtistCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kRatingCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kDateAddedCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kDateLastPlayedCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kPlaylistNameCol, QHeaderView::Interactive);  // issue #1799
    headerView->setSectionResizeMode(kItemNumberCol, QHeaderView::Interactive);

    // Title used to be the Stretch section, sitting in the MIDDLE of the header, which is what
    //   made most of the dividers misbehave: Stretch absorbs every width change, so dragging a
    //   divider to its right slid the column sideways instead of resizing it.  There is no
    //   stretch in the header at all now -- songTable nominates Title as its "slack" column
    //   and recomputes it when the VIEWPORT width changes, which keeps the familiar feel while
    //   leaving every divider alone, because dragging one doesn't change the viewport.
    //   See MyTableWidget::updateSlackColumn().
    headerView->setStretchLastSection(false);

    // The .ui sets horizontalScrollBarPolicy to ScrollBarAlwaysOff, so the scrollbar was switched
    //   off outright -- not merely suppressed by the Stretch section, as issue #1744 assumed.
    //   With Stretch gone the columns can legitimately total more than the viewport, and scrolling
    //   is the honest answer rather than forcing them to shrink to fit.  ScrollPerPixel matches
    //   the Apple Music preview table in Preferences, which already works this way.
    ui->songTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    ui->songTable->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);

    // ---- only now is it safe to hide anything ----
    ui->songTable->setColumnHidden(kTypeCol,  !prefsManager.GetshowTypeColumn());   // issue #1776
    ui->songTable->setColumnHidden(kLabelCol, !prefsManager.GetshowLabelColumn());
    ui->songTable->setColumnHidden(kLevelsCol,!prefsManager.GetshowLevelsColumn());
    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_LEVELS, !prefsManager.GetshowLevelsColumn()); // as the View > Columns > Levels changes
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_LEVELS, !prefsManager.GetshowLevelsColumn()); //   so does visibility of the levels column in the playlists
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_LEVELS, !prefsManager.GetshowLevelsColumn());

    ui->songTable->setColumnHidden(kRecentCol,!prefsManager.GetshowRecentColumn());
    ui->songTable->setColumnHidden(kAgeCol,   !prefsManager.GetshowAgeColumn());
    ui->songTable->setColumnHidden(kPitchCol, !prefsManager.GetshowPitchColumn());

    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_PITCH, !prefsManager.GetshowPitchColumn()); // as the View > Columns > Pitch changes
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_PITCH, !prefsManager.GetshowPitchColumn()); //   so does visibility of the pitch column in the playlists
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_PITCH, !prefsManager.GetshowPitchColumn());

    ui->songTable->setColumnHidden(kTempoCol,!prefsManager.GetshowTempoColumn());

    // The Apple Music metadata columns (issue #1740, item 2).  No playlist-table counterpart:
    //   a palette slot shows a playlist, not the library, and these are library columns.
    ui->songTable->setColumnHidden(kAlbumCol,       !prefsManager.GetshowAlbumColumn());
    ui->songTable->setColumnHidden(kAlbumArtistCol, !prefsManager.GetshowAlbumArtistColumn());
    ui->songTable->setColumnHidden(kComposerCol,    !prefsManager.GetshowComposerColumn());
    ui->songTable->setColumnHidden(kCommentsCol,    !prefsManager.GetshowCommentsColumn());
    ui->songTable->setColumnHidden(kYearCol,        !prefsManager.GetshowYearColumn());
    ui->songTable->setColumnHidden(kDurationCol,    !prefsManager.GetshowDurationColumn());
    ui->songTable->setColumnHidden(kArtistCol,      !prefsManager.GetshowArtistColumn());
    ui->songTable->setColumnHidden(kRatingCol,      !prefsManager.GetshowRatingColumn());
    ui->songTable->setColumnHidden(kDateAddedCol,   !prefsManager.GetshowDateAddedColumn());
    ui->songTable->setColumnHidden(kDateLastPlayedCol, !prefsManager.GetshowDateLastPlayedColumn());
    ui->songTable->setColumnHidden(kPlaylistNameCol, !prefsManager.GetshowPlaylistNameColumn());  // issue #1799
    ui->songTable->setColumnHidden(kItemNumberCol,   !prefsManager.GetshowItemNumberColumn());
    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_TEMPO, !prefsManager.GetshowTempoColumn()); // as the View > Columns > Tempo changes
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_TEMPO, !prefsManager.GetshowTempoColumn()); //   so does visibility of the tempo column in the playlists
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_TEMPO, !prefsManager.GetshowTempoColumn());

    ui->songTable->horizontalHeaderItem(kNumberCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kLevelsCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kRecentCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kAgeCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kPitchCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kTempoCol)->setTextAlignment( Qt::AlignCenter );

    // Showing or hiding a column changes how much space is going spare, so Title has to be
    //   recomputed here as well as on window resize.
    ui->songTable->updateSlackColumn();
}

int MainWindow::getSelectionRowForFilename(const QString &filePath)
{
    for (int i=0; i < ui->songTable->rowCount(); i++) {
        QString origPath = ui->songTable->item(i,kPathCol)->data(Qt::UserRole).toString();
        if (filePath == origPath)
            return i;
    }
    return -1;
}

void addStringToLastRowOfSongTable(QColor &textCol, MyTableWidget *songTable,
                                   QString str, int column)
{
    QTableWidgetItem *newTableItem;
    if (column == kNumberCol || column == kAgeCol || column == kPitchCol || column == kTempoCol) {
        newTableItem = new TableNumberItem( str.trimmed() );  // does sorting correctly for numbers
    } else if (column == kLabelCol) {
        newTableItem = new TableLabelItem( str.trimmed() );  // does sorting correctly for labels
    } else {
        newTableItem = new QTableWidgetItem( str.trimmed() );
    }
    newTableItem->setFlags(newTableItem->flags() & ~Qt::ItemIsEditable);      // not editable
    newTableItem->setForeground(textCol);
    if (column == kRecentCol || column == kAgeCol || column == kPitchCol || column == kTempoCol) {
        newTableItem->setTextAlignment(Qt::AlignCenter);
    }
    songTable->setItem(songTable->rowCount()-1, column, newTableItem);
}

QString getTitleColText(MyTableWidget *songTable, int row)
{
    return dynamic_cast<QLabel*>(songTable->cellWidget(row,kTitleCol))->text();
}

QString getTitleColTitle(MyTableWidget *songTable, int row)
{
    QString title = getTitleColText(songTable, row);

    title.replace(spanPrefixRemover, "\\1"); // remove <span style="color:#000000"> and </span> title string coloring

    int where = title.indexOf(title_tags_remover);
    if (where >= 0) {
        title.truncate(where);
    }

    title.replace("&quot;","\"").replace("&amp;","&").replace("&gt;",">").replace("&lt;","<");  // if filename contains HTML encoded chars, put originals back

    return title;
}

// --------------------------------------------------------------------------------
QString MainWindow::FormatTitlePlusTags(const QString &title, bool setTags, const QString &strtags, QString titleColor)
{
    // qDebug() << "FormatTitlePlusTags:" << title << setTags << strtags << titleColor;
    QString titlePlusTags(title.toHtmlEscaped());

    // if the titleColor is not explicitly specified (defaults to ""), do not add a <span> to specify color.
    // but if specified, surround the title with a span that specifies its color.
    if (titleColor != "") {
        titlePlusTags = QString("<span style=\"color: %1;\">").arg(titleColor) + titlePlusTags + QString("</span>");
//        qDebug() << "titlePlusTags: " << titlePlusTags;
    }

    if (setTags && !strtags.isEmpty() && ui->actionViewTags->isChecked())
    {
        titlePlusTags += "&nbsp;";
        QStringList tags = strtags.split(" ");
        for (const auto &tag : tags)
        {
            QString tagTrimmed(tag.trimmed());
            if (tagTrimmed.length() > 0)
            {
                QPair<QString,QString> color = songSettings.getColorForTag(tag);
//                QString prefix = title_tags_prefix.arg(color.first).arg(color.second);
                QString prefix = title_tags_prefix.arg(color.first, color.second);
                titlePlusTags +=  prefix + tag.toHtmlEscaped() + title_tags_suffix;
            }
        }
    }
    return titlePlusTags;
}

void MainWindow::titleLabelDoubleClicked(QMouseEvent * /* event */)
{
    int row = selectedSongRow();
    if (row >= 0) {
        on_songTable_itemDoubleClicked(ui->songTable->item(row, kPathCol));
    } else {
        // more than 1 row or no rows at all selected (BAD)
    }
}

void MainWindow::on_actionClear_Search_triggered()
{
    ui->search->setText("");
    ui->search->setFocus();  // When Clear Search is clicked (or ESC ESC), set focus to the search field, so that UP/DOWN works

    // on_clearSearchButton_clicked();
}

// ----------------------------------------------------------------------
int MainWindow::selectedSongRow()
{
    QItemSelectionModel *selectionModel = ui->songTable->selectionModel();
    QModelIndexList selected = selectionModel->selectedRows();
    int row = -1;

    if (selected.count() == 1) {
        // exactly 1 row was selected (good)
        QModelIndex index = selected.at(0);
        row = index.row();
    } // else more than 1 row or no rows, just return -1
    return row;
}

// Return the previous visible song row if just one selected, else -1
int MainWindow::previousVisibleSongRow()
{
    int row = selectedSongRow();
    if (row < 0) {
        // more than 1 row or no rows at all selected (BAD)
        return row;
    }

    // which is the next VISIBLE row?
    int lastVisibleRow = row;
    row = (row-1 < 0 ? 0 : row-1); // bump backwards by 1

    while (ui->songTable->isRowHidden(row) && row > 0) {
        // keep bumping backwards, until the previous VISIBLE row is found, or we're at the BEGINNING
        row = (row-1 < 0 ? 0 : row-1); // bump backwards by 1
    }
    if (ui->songTable->isRowHidden(row)) {
        // if we try to go past the beginning of the VISIBLE rows, stick at the first visible row (which
        //   was the last one we were on.  Well, that's not always true, but this is a quick and dirty
        //   solution.  If I go to a row, select it, and then filter all rows out, and hit one of the >>| buttons,
        //   hilarity will ensue.
        row = lastVisibleRow;
    }
    return row;
}

// Return the next visible song row if just one selected, else -1
int MainWindow::nextVisibleSongRow() {
    int row = selectedSongRow();
    if (row < 0) {
        return row;
    }

    int maxRow = ui->songTable->rowCount() - 1;

    // which is the next VISIBLE row?
    int lastVisibleRow = row;
    row = (maxRow < row+1 ? maxRow : row+1); // bump up by 1
    while (ui->songTable->isRowHidden(row) && row < maxRow) {
        // keep bumping, until the next VISIBLE row is found, or we're at the END
        row = (maxRow < row+1 ? maxRow : row+1); // bump up by 1
    }
    if (ui->songTable->isRowHidden(row)) {
        // if we try to go past the end of the VISIBLE rows, stick at the last visible row (which
        //   was the last one we were on.  Well, that's not always true, but this is a quick and dirty
        //   solution.  If I go to a row, select it, and then filter all rows out, and hit one of the >>| buttons,
        //   hilarity will ensue.
        row = lastVisibleRow;
    }

    return row;
}

void MainWindow::columnHeaderSorted(int logicalIndex, Qt::SortOrder order)
{
    Q_UNUSED(logicalIndex)
    Q_UNUSED(order)
    adjustFontSizes();  // when sort triangle is added, columns need to adjust width a bit...
}


void MainWindow::columnHeaderResized(int logicalIndex, int /* oldSize */, int newSize)
{
    Q_UNUSED(logicalIndex)
    Q_UNUSED(newSize)
}

void MainWindow::sortByDefaultSortOrder()
{
    // these must be in "backwards" order to get the right order, which
    //   is that Playlist is primary, then # (the position in that playlist), then Type, Title
    //   and Label.  Playlist and # are blank for Tracks, so Tracks sorts exactly as it did
    //   before they existed, while a playlist comes out in its own order (issue #1799).
    ui->songTable->initializeSortOrder(); // clear out the queue and start over

    ui->songTable->sortItems(kLabelCol);  // sort last by label/label #
    ui->songTable->sortItems(kTitleCol);  // sort by title in alphabetical order
    ui->songTable->sortItems(kTypeCol);   // sort by type (singing vs patter)
    ui->songTable->sortItems(kItemNumberCol);    // sort by position within the playlist
    ui->songTable->sortItems(kPlaylistNameCol);  // sort first by playlist
}

// Issue #1799.  The default sort above only applies when no sort order has been saved yet, or
//   after Reset Sort Order, so everyone who already had a saved order would never see a playlist
//   in its own order.  Once, and only once, put # and Playlist on the end of the saved order --
//   the end is the PRIMARY key in this stable-sort queue -- the same as the default does.  The
//   one-shot flag is what lets a user who later sorts those two away keep that choice.
// Must run before the first loadMusicList(), which is what applies the saved order.
void MainWindow::migrateSortOrderForPlaylistColumns()
{
    if (prefsManager.GetsortOrderHasPlaylistColumns()) {
        return; // already done
    }

    const QString saved = prefsManager.GetcurrentSortOrder();
    if (!saved.isEmpty()) {
        // e.g. "c:2,so:0;c:3,so:0;c:1,so:0" -- see sortOperation in mytablewidget.h
        QStringList ops;
        for (const QString &op : saved.split(";", Qt::SkipEmptyParts)) {
            static const QRegularExpression wellFormed("^c:\\d+,so:\\d+$");
            if (!wellFormed.match(op).hasMatch()) {
                continue; // malformed, and sortOperation(QString) would index past the end
            }
            const int col = sortOperation(op).column;
            if (col != kItemNumberCol && col != kPlaylistNameCol) {
                ops.append(op);
            }
        }
        ops.append(sortOperation(kItemNumberCol, Qt::AscendingOrder).toString());
        ops.append(sortOperation(kPlaylistNameCol, Qt::AscendingOrder).toString());

        // The queue holds at most 7 (MyTableWidget::maxSortOperations), so drop the oldest, i.e.
        //   least significant, sorts if adding these two went over.
        while (ops.size() > 7) {
            ops.removeFirst();
        }
        prefsManager.SetcurrentSortOrder(ops.join(";"));
    }
    // An empty saved order needs nothing: loadMusicList() will use the default sort, which
    //   already includes them.

    prefsManager.SetsortOrderHasPlaylistColumns(true);
}


void MainWindow::on_actionViewTags_toggled(bool checked)
{
    // qDebug() << "VIEW TAGS TOGGLED, and isChecked:" << ui->actionViewTags->isChecked() << checked;

    // prefsManager.SetshowSongTags(ui->actionViewTags->isChecked());
    prefsManager.SetshowSongTags(checked);

    if (!doNotCallLoadMusicList) { // I hate this, but I can't change the signature of actionViewTags or ThemeToggled, or they won't match
        refreshAllPlaylists(); // tags changed, so update the playlist views based on ui->actionViewTags->isChecked()
        loadMusicList(nullptr, currentTypeFilter, true, false); // just refresh whatever is showing
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Issue #1776.  Hiding Type only hides the column: its items are still there, so the type
//   filters and the Type sort, which read item(row, kTypeCol), work exactly as before.
void MainWindow::on_actionType_toggled(bool checked)
{
    ui->actionType->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showTypeColumn setting is persistent across restarts of the application
    prefsManager.SetshowTypeColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionLabel_toggled(bool checked)
{
    ui->actionLabel->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showRecentColumn setting is persistent across restarts of the application
    prefsManager.SetshowLabelColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionLevels_toggled(bool checked)
{
    ui->actionLevels->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showLevelsColumn setting is persistent across restarts of the application
    prefsManager.SetshowLevelsColumn(checked);

    if (checked && !songLevelsComputed) {
        // first time Levels has been turned on this session -- pay the (one-time) cost now
        computeSongLevels();
        songLevelsComputed = true;
        refreshLevelsColumnDisplay();
    }

    updateSongTableColumnView();
}

void MainWindow::on_actionRecent_toggled(bool checked)
{
    ui->actionRecent->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showRecentColumn setting is persistent across restarts of the application
    prefsManager.SetshowRecentColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionAlbum_toggled(bool checked)
{
    ui->actionAlbum->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAlbumColumn setting is persistent across restarts of the application
    prefsManager.SetshowAlbumColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionAlbumArtist_toggled(bool checked)
{
    ui->actionAlbumArtist->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAlbumArtistColumn setting is persistent across restarts of the application
    prefsManager.SetshowAlbumArtistColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionComposer_toggled(bool checked)
{
    ui->actionComposer->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showComposerColumn setting is persistent across restarts of the application
    prefsManager.SetshowComposerColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionComments_toggled(bool checked)
{
    ui->actionComments->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showCommentsColumn setting is persistent across restarts of the application
    prefsManager.SetshowCommentsColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionYear_toggled(bool checked)
{
    ui->actionYear->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showYearColumn setting is persistent across restarts of the application
    prefsManager.SetshowYearColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionDuration_toggled(bool checked)
{
    ui->actionDuration->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showDurationColumn setting is persistent across restarts of the application
    prefsManager.SetshowDurationColumn(checked);

    updateSongTableColumnView();

    if (checked) {
        // NOT VISIBLE -> VISIBLE.  updateSongTableColumnView() only shows and hides columns; it
        //   never touches cell contents.  While the column was off, loadMusicList() didn't
        //   open any audio files, so the Duration cells of songs in the Music Directory are still
        //   empty (issue #1753).  Fill them in now.  A loadMusicList() reload would do it too,
        //   but it costs far more than the read itself and would throw away the selection and the
        //   scroll position, on what is only a column toggle.
        // NOTE: must come after SetshowDurationColumn() above, which is what unlocks the read.
        fillDurationColumn();
    }
}

void MainWindow::on_actionArtist_toggled(bool checked)
{
    ui->actionArtist->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showArtistColumn setting is persistent across restarts of the application
    prefsManager.SetshowArtistColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionRating_toggled(bool checked)
{
    ui->actionRating->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showRatingColumn setting is persistent across restarts of the application
    prefsManager.SetshowRatingColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionDateAdded_toggled(bool checked)
{
    ui->actionDateAdded->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showDateAddedColumn setting is persistent across restarts of the application
    prefsManager.SetshowDateAddedColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionDateLastPlayed_toggled(bool checked)
{
    ui->actionDateLastPlayed->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showDateLastPlayedColumn setting is persistent across restarts of the application
    prefsManager.SetshowDateLastPlayedColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionPlaylistName_toggled(bool checked)
{
    ui->actionPlaylistName->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showPlaylistNameColumn setting is persistent across restarts of the application
    prefsManager.SetshowPlaylistNameColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionItemNumber_toggled(bool checked)
{
    ui->actionItemNumber->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showItemNumberColumn setting is persistent across restarts of the application
    prefsManager.SetshowItemNumberColumn(checked);

    updateSongTableColumnView();
}

// Turns off every column below the FIRST separator in the Columns menu, i.e. the whole optional
//   metadata block, leaving the usual Label/Levels/Recent/Age/Pitch/Tempo group alone.
//
// Deliberately driven by the menu's own structure rather than a hardcoded list of actions: a
//   metadata column added to that section later is then reset by this too, with no second place
//   to remember to update.  Unchecking each action fires its own on_action*_toggled(), which is
//   what persists the preference and updates the table.
void MainWindow::on_actionResetColumnVisibility_triggered()
{
    const QList<QAction *> actions = ui->menuColumns->actions();

    bool pastFirstSeparator = false;
    for (QAction *action : actions) {
        if (action->isSeparator()) {
            pastFirstSeparator = true;
            continue;
        }
        if (pastFirstSeparator && action->isCheckable()) {
            action->setChecked(false);   // no-op, and no signal, if it is already off
        }
    }

    // Playlist and # sit at the TOP of the menu, above that separator, because that is where
    //   they are in the table -- but they are off by default too, since most people don't use
    //   Apple Music, so Reset turns them off as well (issue #1799).
    ui->actionPlaylistName->setChecked(false);
    ui->actionItemNumber->setChecked(false);
}

void MainWindow::on_actionAge_toggled(bool checked)
{
    ui->actionAge->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAgeColumn setting is persistent across restarts of the application
    prefsManager.SetshowAgeColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionPitch_toggled(bool checked)
{
    ui->actionPitch->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAgeColumn setting is persistent across restarts of the application
    prefsManager.SetshowPitchColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionTempo_toggled(bool checked)
{
    ui->actionTempo->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAgeColumn setting is persistent across restarts of the application
    prefsManager.SetshowTempoColumn(checked);

    updateSongTableColumnView();
}

// For improving as well as measuring performance of long songTable operations
// The hide() really gets most of the benefit:
//
//                                          no hide()   with hide()
// loadMusicList                             129ms      112ms
// finishLoadingPlaylist (50 items list)    3227ms     1154ms
// clear playlist                           2119ms      147ms
//
// I also now disable signals on songTable, which will stop itemChanged from being called.
//   I saw one crash where it looked like itemChanged was being called recursively at app startup
//   time, and hopefully this will ensure that it can't happen again.  Plus, it should speed up
//   app startup time.
void MainWindow::startLongSongTableOperation(QString s) {
    Q_UNUSED(s)
}

void MainWindow::stopLongSongTableOperation(QString s) {
    Q_UNUSED(s)
}

QString MainWindow::filepath2SongCategoryName(QString MP3Filename) const
{
    // returns the category name (as a string).  patter, hoedown -> "patter", as per user prefs

    // delete the <path to musicDir> from the front of the pathname.  This used to compile a
    //   fresh QRegularExpression("^" + musicRootPath) on every call, which is both slow (this
    //   is called once per row when filling a palette slot, issue #1695) and wrong if
    //   musicRootPath happens to contain regex metacharacters.
    if (MP3Filename.startsWith(musicRootPath)) {
        MP3Filename.remove(0, musicRootPath.length());
    }
    QStringList parts = MP3Filename.split("/");

    if (parts.length() <= 1) {
        return("unknown");
    } else {
        QString folderTypename = parts[1].toLower();
        if (songTypeNamesForPatter.contains(folderTypename)) {
            return("patter");
        } else if (songTypeNamesForSinging.contains(folderTypename)) {
            return("singing");
        } else if (songTypeNamesForCalled.contains(folderTypename)) {
            return("called");
        } else if (songTypeNamesForExtras.contains(folderTypename)) {
            return("extras");
        } else {
            return(folderTypename);
        }
    }
}

void MainWindow::on_search_textChanged(const QString &s)
{
    // ?call search (Issue #1598): "?recycle" shows only songs that have a cuesheet containing
    //   "recycle". Checked BEFORE the ':' split below, so that "?l:ssd" works too. Only when
    //   it's turned on in Preferences; otherwise a leading '?' is just ordinary search text.
    cuesheetSearchMode = prefsManager.GetenableCuesheetSearch() && s.startsWith(u'?');
    if (cuesheetSearchMode) {
        cuesheetSearchPhrase = s.mid(1).toLower().simplified(); // normalized the same way as the cuesheet text
        filterMusic();
        return;
    }

    QStringList pieces = s.split(u':'); // use ":" to delimit type:label:title search fields
    int count = pieces.length();

    // qDebug() << pieces.length() << count << pieces;

    // EXAMPLES:
    //    foo = search for types OR labels OR titles containing 'foo'
    //    s::foo = search for singing calls containing 'foo' (NOTE the double colon, because "label" is blank
    //    s:riv = search for singing calls from Riverboat
    //    :riv:world = search for anything (patter or singing etc.) from Riverboat containing 'world'
    //    p:riv:bar  = search for patter from riverboat containing 'bar'

    switch (count) {
        case 0:
            // e.g. ""
            typeSearch = "";
            labelSearch = "";
            titleSearch = "";
            searchAllFields = true;  // search is OR, not AND (really doesn't matter here)
            break;
        case 1:
            // e.g. "foo" = search ALL 3 fields for "foo"
            typeSearch = "";
            labelSearch = "";
            titleSearch = pieces[0];
            searchAllFields = true;  // search is OR, not AND
            break;
        case 2:
            // e.g. "p:riv" = search for "patter" records from "Riverboat"
            typeSearch = pieces[0];
            labelSearch = pieces[1];
            titleSearch = "";
            searchAllFields = false;  // search is OR, not AND
            break;
        default: // 3 or more (only look at first 3 pieces, if 4 or more)
            // e.g. "p:riv:hello" = search for "patter" records from "Riverboat" where the title contains "hello"
            typeSearch = pieces[0];
            labelSearch = pieces[1];
            titleSearch = pieces[2];
            searchAllFields = false;  // search is OR, not AND
            break;
    }

    filterMusic();
}

void MainWindow::on_songTable_itemDoubleClicked(QTableWidgetItem *item)
{
    PerfTimer t("on_songTable_itemDoubleClicked", __LINE__);
    t.start(__LINE__);

    on_stopButton_clicked();  // if we're loading a new MP3 file, stop current playback
    saveCurrentSongSettings();

    t.elapsed(__LINE__);

    int row = item->row();
    QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();

    currentSongPlaylistTable = nullptr; // CMDK for songTable not implemented right now
    currentSongPlaylistRow = -1;

    QString songTitle = getTitleColTitle(ui->songTable, row);
    // FIX:  This should grab the title from the MP3 metadata in the file itself instead.

    QString songType = ui->songTable->item(row,kTypeCol)->text().toLower();
    QString songLabel = ui->songTable->item(row,kLabelCol)->text().toLower();

    // these must be up here to get the correct values...
    QString pitch = ui->songTable->item(row,kPitchCol)->text();
    QString tempo = ui->songTable->item(row,kTempoCol)->text();
    QString number = ui->songTable->item(row, kNumberCol)->text();

    targetPitch = pitch;  // save this string, and set pitch slider AFTER base BPM has been figured out
    targetTempo = tempo;  // save this string, and set tempo slider AFTER base BPM has been figured out
    targetNumber = number; // save this, because tempo changes when this is set are playlist modifications, too
    playlistPitchTempoForPath = "";  // the songTable's pitch/tempo are the DB's, which loadSettingsForSong() applies

    //    qDebug() << "on_songTable_itemDoubleClicked: " << songTitle << songType << songLabel << pitch << tempo;

    t.elapsed(__LINE__);

    loadMP3File(pathToMP3, songTitle, songType, songLabel);

    t.elapsed(__LINE__);

    // set the LOADED flag -----
    for (int slot = 0; slot < 3; slot++) {
        MyTableWidget *tables[] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};
        MyTableWidget *table = tables[slot];
        for (int i = 0; i < table->rowCount(); i++) {
            if (table->item(i, COLUMN_LOADED)->text() == "1") {
                // clear the arrows out of the other tables
                QString currentTitleTextWithoutArrow = table->item(i, 1)->text().replace(editingArrowStart, "");
                table->item(i, 1)->setText(currentTitleTextWithoutArrow);

                QFont currentFont = table->item(i, COLUMN_NUMBER)->font(); // font goes to neutral (not bold or italic, and normal size) for NOT-loaded items
                currentFont.setBold(false);
                currentFont.setItalic(false);
//                    currentFont.setPointSize(currentFont.pointSize() - 1);
                table->item(i, COLUMN_NUMBER)->setFont(currentFont);
                // For COLUMN_TITLE, we need to modify the QLabel widget's HTML (issue #1547)
                QLabel *titleLabel = dynamic_cast<QLabel*>(table->cellWidget(i, COLUMN_TITLE));
                if (titleLabel) {
                    QString html = titleLabel->text();
                    // Remove <b><i> tags if present
                    html.replace(QRegularExpression("</?b>"), "");
                    html.replace(QRegularExpression("</?i>"), "");
                    titleLabel->setText(html);
                }
                if (table->item(i, COLUMN_LEVELS)) table->item(i, COLUMN_LEVELS)->setFont(currentFont);
                table->item(i, COLUMN_PITCH)->setFont(currentFont);
                table->item(i, COLUMN_TEMPO)->setFont(currentFont);
            }
            table->item(i, COLUMN_LOADED)->setText(""); // clear out the old table
        }
    }

    sourceForLoadedSong = ui->songTable; // THIS is where we got the currently loaded song (this is the NEW table)

    // these must be down here, to set the correct values...
    int pitchInt = pitch.toInt();
    ui->pitchSlider->setValue(pitchInt);

    // on_pitchSlider_valueChanged(pitchInt); // manually call this, in case the setValue() line doesn't call valueChanged() when the value set is
        //   exactly the same as the previous value.  This will ensure that cBass->setPitch() gets called (right now) on the new stream.

    if (ui->actionAutostart_playback->isChecked()) {
        on_playButton_clicked();
    }

//    sourceForLoadedSong = ui->songTable; // THIS is where we got the currently loaded song

    t.elapsed(__LINE__);
}

void MainWindow::on_songTable_itemSelectionChanged()
{
    ui->playlist1Table->blockSignals(true);
    ui->playlist2Table->blockSignals(true);
    ui->playlist3Table->blockSignals(true);

    ui->playlist1Table->clearSelection();
    ui->playlist2Table->clearSelection();
    ui->playlist3Table->clearSelection();

    ui->playlist1Table->blockSignals(false);
    ui->playlist2Table->blockSignals(false);
    ui->playlist3Table->blockSignals(false);
}

// ======================================================
void MainWindow::on_songTable_customContextMenuRequested(const QPoint &pos)
{
    Q_UNUSED(pos)
    QStringList currentTags;

    // qDebug() << "***** on_songTable_customContextMenuRequested";

    // ------------------------------------------------------------------------------------
    // we already know that we have at LEAST one row selected (because it's a context menu)
    //  let's find the row numbers
    QList<int> selectedRows = songTableSelectedVisibleRows();
    int rowCount = selectedRows.count();
    // qDebug() << "rows selected: " << selectedRows;

    QString plural;
    if (rowCount <= 1) {
        plural = "track";
    } else {
        plural = QString::number(rowCount) + " tracks";
    }

    // ------------------------------------------------------------------------------------
    QMenu menu(this);

    menu.setProperty("theme", currentThemeString);

    // DDD(relPathInSlot[0])
    // DDD(relPathInSlot[1])
    // DDD(relPathInSlot[2])

    // examples of relPathInSlot:
    // Local Playlist in a slot :: relPathInSlot[0]  =  "CPSD/2024/CPSD_2024.07.11"
    // Track Filter in a slot :: relPathInSlot[1]  =  "/tracks/patter"
    // Untitled Playlist (e.g. Apple Music just loaded into a slot, or nothing in a slot) :: relPathInSlot[2]  =  ""

    // ADD TO BOTTOM OF SLOT {1,2,3} = allows multiple selections
    QString actionString;

    if (!ui->action0paletteSlots->isChecked()) {
        QString rp0 = relPathInSlot[0];
        if (rp0 == "") {
            // "Untitled playlist" (also could have been just imported from Apple Music)
            actionString = "Add " + plural + " to BOTTOM of 'Untitled playlist' in slot #1";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); });
        } else if (rp0.startsWith("/tracks/")) {
            // Track filter, e.g. "/tracks/patter"
            actionString = "Track filter '" + rp0.replace("/tracks/", "") + "' in slot #1 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); })->setEnabled(false);  // it's there, but grey it out
        } else if (rp0.startsWith("/Apple Music/")) {
            // Track filter, e.g. "/Apple Music/Second Playlist"
            actionString = "Apple Playlist '" + rp0.replace("/Apple Music/", "") + "' in slot #1 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); })->setEnabled(false);  // it's there, but grey it out
        } else {
            // Local playlist, e.g. "CPSD/2025/CPSD_2024.12.23"
            actionString = "Add " + plural + " to BOTTOM of playlist '" + rp0 + "'";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); });
        }
    }

    if (!ui->action0paletteSlots->isChecked() && !ui->action1paletteSlots->isChecked()) {
        QString rp1 = relPathInSlot[1];
        if (rp1 == "") {
            // "Untitled playlist" (also could have been just imported from Apple Music)
            actionString = "Add " + plural + " to BOTTOM of 'Untitled playlist' in slot #2";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(1); });
        } else if (rp1.startsWith("/tracks/")) {
            // Track filter, e.g. "/tracks/patter"
            actionString = "Track filter '" + rp1.replace("/tracks/", "") + "' in slot #2 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(1); })->setEnabled(false);  // it's there, but grey it out
        } else if (rp1.startsWith("/Apple Music/")) {
            // Apple Music filter, e.g. "/Apple Music/Second Playlist"
            actionString = "Apple Playlist '" + rp1.replace("/Apple Music/", "") + "' in slot #2 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); })->setEnabled(false);  // it's there, but grey it out
        } else {
            // Local playlist, e.g. "CPSD/2025/CPSD_2024.12.23"
            actionString = "Add " + plural + " to BOTTOM of playlist '" + rp1 + "'";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(1); });
        }
    }

    if (!ui->action0paletteSlots->isChecked() && !ui->action1paletteSlots->isChecked() && !ui->action2paletteSlots->isChecked()) {
        QString rp2 = relPathInSlot[2];
        if (rp2 == "") {
            // "Untitled playlist" (also could have been just imported from Apple Music)
            actionString = "Add " + plural + " to BOTTOM of 'Untitled playlist' in slot #3";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(2); });
        } else if (rp2.startsWith("/tracks/")) {
            // Track filter, e.g. "/tracks/patter"
            actionString = "Track filter '" + rp2.replace("/tracks/", "") + "' in slot #3 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(2); })->setEnabled(false);  // it's there, but grey it out
        } else if (rp2.startsWith("/Apple Music/")) {
            // Apple Music filter, e.g. "/Apple Music/Second Playlist"
            actionString = "Apple Playlist '" + rp2.replace("/Apple Music/", "") + "' in slot #3 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); })->setEnabled(false);  // it's there, but grey it out
        } else {
            // Local playlist, e.g. "CPSD/2025/CPSD_2024.12.23"
            actionString = "Add " + plural + " to BOTTOM of playlist '" + rp2 + "'";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(2); });
        }
    }

#if defined(Q_OS_MAC)
    if (rowCount == 1) {
        QString pathToMP3 = ui->songTable->item(selectedRows[0],kPathCol)->data(Qt::UserRole).toString();

        QFileInfo f(pathToMP3);

        if (f.exists()) {
            // REVEAL STUFF ==============
            // can only reveal a single file or cuesheet in Finder
            menu.addSeparator();
            menu.addAction( "Reveal Audio File in Finder",       this, SLOT (revealInFinder()) );

            QString cuesheetPath;
            SongSetting settings1;
            if (songSettings.loadSettings(pathToMP3, settings1)) {
                // qDebug() << "here are the settings: " << settings1;
                cuesheetPath = settings1.getCuesheetName();
                if (cuesheetPath != "")  {
                    menu.addAction( "Reveal Current Cuesheet in Finder",
                                    [this, cuesheetPath]() {
                                        showInFinderOrExplorer(cuesheetPath);
                                    }
                                    );
                    menu.addAction( "Load Cuesheets",
                                    [this, pathToMP3, cuesheetPath]() {
                                        maybeLoadCuesheets(pathToMP3, cuesheetPath);
                                    }
                                    );
                }
            }
            // SECTIONS STUFF ============
            // just do ONE
            menu.addSeparator();
            menu.addAction("Calculate Section Info for this song...",
                           this, [this, pathToMP3]{ EstimateSectionsForThisSong(pathToMP3); });
            menu.addAction("Remove Section info for this song....",
                           this, [this, pathToMP3]{ RemoveSectionsForThisSong(pathToMP3);   });
        } else {
            // REVEAL STUFF for a file that doesn't exist ==============
            // can only reveal a single file or cuesheet in Finder
            menu.addSeparator();
            menu.addAction( "Reveal Enclosing Folder in Finder",       this, SLOT (revealInFinder()) );
        }
    } else {
        // MORE THAN ONE
        // REVEAL (can't do) =========
        //
        // SECTIONS STUFF ============
        // allows multiple selections
        menu.addSeparator();
        menu.addAction("Calculate Section Info for these " + QString::number(rowCount) + " songs...",
                       this, [this, selectedRows]{ EstimateSectionsForTheseSongs(selectedRows); });
        menu.addAction("Remove Section info for these " + QString::number(rowCount) + " songs....",
                       this, [this, selectedRows]{ RemoveSectionsForTheseSongs(selectedRows);   });
    }
#endif

#if defined(Q_OS_LINUX)
            menu.addAction ( "Open containing folder" , this , SLOT (revealInFinder()) );
#endif

    if (rowCount == 1) {

        QString pathToMP3 = ui->songTable->item(selectedRows[0], kPathCol)->data(Qt::UserRole).toString(); // only one row, so one MP3 file

        // just one track selected, so we can do Tags stuff with it (that we can't do with multiple selected tracks)
        // TAGS STUFF ==================
        menu.addSeparator();
        menu.addAction( "Edit Tags...", this, SLOT (editTags()) ); // text editor for tags


        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        if (settings.isSetTags())
        {
            QString curTagString = settings.getTags();
            // currentTags = settings.getTags().split(" ");
            currentTags = curTagString.split(" ");

            // if the song has some tags, offer to Remove them
            if (currentTags.count() > 1 || currentTags[0] != "") {
                // for some reason, count == 1 is one tag that is an empty string, means there are zero tags
                // but sometimes, like when we manually do Edit Tags, there's no empty string.
                // thus the need for that counterintuitive if clause above.
                menu.addAction( "Remove all Tags from this song", this, [this] {
                    this->removeAllTagsFromSong();
                    refreshAllPlaylists();
                });
            }

        }

        // and the PULLDOWN MENU WITH CHECKBOXES for editing tags
        QMenu *tagsMenu(new QMenu("Tags", this));
        QHash<QString,QPair<QString,QString>> tagColors(songSettings.getTagColors()); // we don't use the colors
        QStringList tags(tagColors.keys()); // we use these keys (the names of the tags)
        tags.sort(Qt::CaseInsensitive);

        for (const auto &tagUntrimmed : tags)
        {
            QString tag(tagUntrimmed.trimmed());

            if (tag.length() <= 0)
                continue;

            bool set = false;
            for (const auto &t : currentTags)
            {
                // if (t.compare(tag, Qt::CaseInsensitive) == 0)
                if (t.compare(tag) == 0)
                {
                    set = true;
                }
            }
            QAction *action(new QAction(tag));
            action->setCheckable(true);
            action->setChecked(set);
            connect(action, &QAction::triggered,
                    [this, set, tag]()
                    {
                        this->changeTagOnCurrentSongSelection(tag, !set);
                        refreshAllPlaylists();
                    });
            tagsMenu->addAction(action);
        }
        menu.addMenu(tagsMenu);
    } else if (rowCount > 1) {
        // more than one row in songTable has been selected -- bulk tag operations (#1782)
        QStringList selectedPaths;
        for (int i = 0; i < rowCount; i++) {
            selectedPaths.append(ui->songTable->item(selectedRows[i], kPathCol)->data(Qt::UserRole).toString());
        }
        addMultiSongTagActions(&menu, selectedPaths);
    }

    // DO IT ==========
    menu.popup(QCursor::pos());
    menu.exec();

    // DDD(relPathInSlot[0])
    // DDD(relPathInSlot[1])
    // DDD(relPathInSlot[2])

    return;
}

// ---------------------------------------------
// SORT Persistence
//
void MainWindow::handleNewSort(QString newSortString) {
    // qDebug() << "handleNewSort:" << newSortString;
    prefsManager.SetcurrentSortOrder(newSortString); // persist it
}
