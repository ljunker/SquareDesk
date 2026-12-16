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

// MyTableWidget: moving rows -- up, down, to the top or bottom, and removing them.


#include "QtCore/qmimedata.h"
#include "QtGui/qevent.h"
#include "QtWidgets/qapplication.h"
#include "QtWidgets/qlabel.h"
#include "globaldefines.h"
#include "songlistmodel.h"

#include "mytablewidget.h"
#include <QMenu>
#include <QToolButton>
#include <QHeaderView>
#include <QMap>
#include <QStyle>
#include <QScrollBar>
#include <QTimer>
#include <QDebug>
#include <QDrag>
#include <algorithm>
#include <utility>
#include <QPainter>
#include <QStyleOptionViewItem>
#include "songtitlelabel.h"
#include "dragicon.h"

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop
#include "ui_mainwindow.h"

#include "tablenumberitem.h"


bool rowsNumbersAreContiguous(const QList<int>& rowNumbers) {
    // Empty list is considered contiguous
    if (rowNumbers.isEmpty()) {
        return true;
    }

    // Create a sorted copy to check sequence
    QList<int> sorted = rowNumbers;
    std::sort(sorted.begin(), sorted.end());

    // Check if each number is exactly 1 more than the previous
    for (int i = 1; i < sorted.size(); ++i) {
        if (sorted[i] != sorted[i-1] + 1) {
            return false; // Gap found or duplicate number
        }
    }

    return true;
}

// -----------------------------------------------
bool MyTableWidget::moveSelectedItemsUp() {
    QModelIndexList list = selectionModel()->selectedRows();

    QList<int> rows;
    for (const auto &m : std::as_const(list)) {
        rows.append(m.row());
    }

    std::sort(rows.begin(), rows.end()); // ascending sort intentionally

    if (rowsNumbersAreContiguous(rows) && rows.startsWith(0)) {
        return false;  // do nothing, if they are all at the top AND contiguous
    }

    if (rows.isEmpty()) {
        return false; // we didn't handle it
    }

    // One row or many (the check above already returned if none can move):
    // if we need to move 2,3, we move 2 up, so we get 2,1,3,4
    //  then we move 3 up to get 2,3,1,4
    for (const auto &row : std::as_const(rows)) {

        if (row == 0) {
            // we are already at the top
            continue; // skip this one and do the next one
        }

        // swap the numbers
        QTableWidgetItem *theItem      = item(row,0);    // # column
        QTableWidgetItem *theItemAbove = item(row - 1,0);

        QString t = theItem->text();
        theItem->setText(theItemAbove->text());
        theItemAbove->setText(t);

        sortItems(0); // resort, based on column 0 (the #), moving row "row" up
    }

    // NOTE: the rows we moved will still be selected
    list = selectionModel()->selectedRows(); // update, because row order has changed
    int firstRow = list.at(0).row();
    scrollToItem(item(firstRow, 0));
    return true;
}

// -----------------------------------------------
bool MyTableWidget::moveSelectedItemsDown() {
    QModelIndexList list = selectionModel()->selectedRows();

    QList<int> rows;
    for (const auto &m : std::as_const(list)) {
        rows.append(m.row());
    }

    std::sort(rows.begin(), rows.end(), std::greater<int>()); // descending sort intentionally

    if (rowsNumbersAreContiguous(rows) && rows.startsWith(this->rowCount()-1)) {
        // use startsWith, because the order is DESCENDING here
        return false;  // do nothing, if they are all at the bottom AND contiguous
    }

    if (rows.isEmpty()) {
        return false; // we didn't handle it
    }

    // One row or many (the check above already returned if none can move):
    // if we need to move 1,2,3, we move 3 down, so we get 1,2,4,3
    //  then we move 2 down to get 1,4,2,3
    //  then we move 1 down to get 4,1,2,3, q.e.d.
    for (const auto &row : std::as_const(rows)) {
        if (row == rowCount()-1) {
            // we are already at the bottom
            continue; // skip this one and do the next one
        }

        // swap the numbers
        QTableWidgetItem *theItem      = item(row,0);    // # column
        QTableWidgetItem *theItemBelow = item(row + 1,0);

        QString t = theItem->text();
        theItem->setText(theItemBelow->text());
        theItemBelow->setText(t);

        sortItems(0); // resort, based on column 0 (the #), moving row "row" down
    }

    // NOTE: the rows we moved will still be selected
    list = selectionModel()->selectedRows(); // update, because row order has changed
    int firstRow = list.at(0).row();
    scrollToItem(item(firstRow, 0));
    return true;
}

// Gives the item in <row> the playlist number <newNumber> (1 or rowCount()), and shifts the
//   numbers of the items in between by one, so that sortItems(0) moves it to the top or bottom.
void MyTableWidget::renumberToEnd(int row, bool toTop)
{
    QTableWidgetItem *theItem1 = item(row,0);
    int currentNumberInt = theItem1->text().toInt(); // this is the playlist #

    for (int i=0; i<rowCount(); i++) {
        int playlistIndexInt = item(i, 0)->text().toInt();
        if (toTop && playlistIndexInt < currentNumberInt) {
            item(i, 0)->setText(QString::number(playlistIndexInt + 1));
        } else if (!toTop && playlistIndexInt > currentNumberInt) {
            item(i, 0)->setText(QString::number(playlistIndexInt - 1));
        }
    }

    theItem1->setText(QString::number(toTop ? 1 : rowCount()));
    sortItems(0);  // resort, based on column 0 (the #)
}

// -----------------------------------------------
bool MyTableWidget::moveSelectedItemsToTop()
{
    QModelIndexList list = selectionModel()->selectedRows();

    QList<int> rows;
    for (const auto &m : std::as_const(list)) {
        rows.append(m.row());
    }

    std::sort(rows.begin(), rows.end(), std::greater<int>()); // descending sort intentionally

    if (rows.isEmpty()) {
        return false; // we didn't handle it
    }

    // One row or many: if we need to move 2,3,4 we move 4 to the top, then we have 4,1,2,3
    //   and numMoved = 1, then we move 3 + numMoved = 4 (because it's now in the fourth row), etc.
    int numMoved = 0;
    bool anythingMoved = false;
    for (const auto &row : std::as_const(rows)) {
        int rowToMove = row + numMoved;
        numMoved++;
        if (rowToMove == 0) {
            continue; // already at the top
        }
        renumberToEnd(rowToMove, true);
        anythingMoved = true;
    }

    if (!anythingMoved) {
        return false; // the one selected row was already at the top, no need to scroll
    }

    // NOTE: the rows we moved to the top will still be selected!
    scrollToItem(item(0, 0));      // EnsureVisible for the first row in the table

    ((MainWindow *)mw)->saveSlotNow(this);  // drag operations save and possibly update the songTable view immediately

    return true; // we did it!
}

// -----------------------------------------------
bool MyTableWidget::moveSelectedItemsToBottom(bool scrollWhenDone) { // defaults to scrollWhenDone == true
    QModelIndexList list = selectionModel()->selectedRows();

    QList<int> rows;
    for (const auto &m : std::as_const(list)) {
        rows.append(m.row());
    }

    std::sort(rows.begin(), rows.end()); // ascending sort intentionally

    if (rows.isEmpty()) {
        return false; // we didn't handle it
    }

    // One row or many: if we need to move 1,2,3, we move 1, then numMoved = 1,
    //   then we move 2 - numMoved = 1 (because it's now in the first row), etc.
    int numMoved = 0;
    bool anythingMoved = false;
    for (const auto &row : std::as_const(rows)) {
        int rowToMove = row - numMoved;
        numMoved++;
        if (rowToMove == rowCount() - 1) {
            continue; // already at the bottom
        }
        renumberToEnd(rowToMove, false);
        anythingMoved = true;
    }

    if (!anythingMoved) {
        // the one selected row was already at the bottom: no need to scroll, but return true
        //   when we're removing the last row (removeSelectedItems)
        return !scrollWhenDone;
    }

    // NOTE: the rows we moved to the bottom will still be selected!
    if (scrollWhenDone) {
        scrollToItem(item(rowCount()-1, 0));      // EnsureVisible for the last row in the table
    }

    ((MainWindow *)mw)->saveSlotNow(this); // drag operations save and possibly update the songTable view immediately

    return true; // we did it!
}

// -----------------------------------------------
bool MyTableWidget::removeSelectedItems() {
    QModelIndexList list = selectionModel()->selectedRows();

    QList<int> rows;
    for (const auto &m : std::as_const(list)) {
        rows.append(m.row());
    }

    std::sort(rows.begin(), rows.end(), std::greater<int>()); // descending sort

    if (rows.isEmpty()) {
        return false;  // not meant for us, go try a different playlist slot
    }

    // One row or many: starting with the lowest row in the list, going UP, move each one to
    //   the bottom and remove it there.
    for (const auto &row : std::as_const(rows)) {
        if (row != rowCount() - 1) {
            renumberToEnd(row, false);
        }
        removeRow(rowCount() - 1);
    }

    // Select the row that took the place of the first row removed or, if the last rows of the
    //   table were removed, the new last row.
    int firstRowAffected = std::min(rows.last(), rowCount() - 1);
    if (firstRowAffected >= 0) {
        setCurrentIndex(model()->index(firstRowAffected, 0));
        scrollToItem(item(firstRowAffected, 0));
    }

    ((MainWindow *)mw)->saveSlotNow(this); // drag operations save and possibly update the songTable view immediately

    return true; // yeah, we handled this
}

// -----------------------------------------------
void MyTableWidget::moveSelectionUp() {
    QModelIndexList list = selectionModel()->selectedRows();

    if (list.count() != 1) {
        // if it's zero or >= 2 return
        return; // we did nothing, this was not meant for us
    }

    int row = list.at(0).row(); // only 1 row can ever be selected, this is its number 0 - N-1

    if (row == 0) {
        // we are already at the top
        return; // we did what was requested
    }

    selectRow(row - 1);
}

// -----------------------------------------------
void MyTableWidget::moveSelectionDown() {
    QModelIndexList list = selectionModel()->selectedRows();

    if (list.count() != 1) {
        // if it's zero or >= 2 return
        return; // we did nothing, this was not meant for us
    }

    int row = list.at(0).row(); // only 1 row can ever be selected, this is its number 0 - N-1

    if (row == rowCount() - 1) {
        // we are already at the top
        return; // we did what was requested
    }

    selectRow(row + 1);
}

// -----------------------------------------------
void MyTableWidget::moveSelectionToTop() {
    QModelIndexList list = selectionModel()->selectedRows();

    if (list.count() != 1) {
        // if it's zero or >= 2 return
        return; // we did nothing, this was not meant for us
    }

    int row = list.at(0).row(); // only 1 row can ever be selected, this is its number 0 - N-1

    if (row == 0) {
        // we are already at the top
        return; // we did what was requested
    }

    selectRow(0);
}

// -----------------------------------------------
void MyTableWidget::moveSelectionToBottom() {
    QModelIndexList list = selectionModel()->selectedRows();

    if (list.count() != 1) {
        // if it's zero or >= 2 return
        return; // we did nothing, this was not meant for us
    }

    int row = list.at(0).row(); // only 1 row can ever be selected, this is its number 0 - N-1

    if (row == rowCount() - 1) {
        // we are already at the bottom
        return; // we did what was requested
    }

    selectRow(rowCount() - 1);
}
