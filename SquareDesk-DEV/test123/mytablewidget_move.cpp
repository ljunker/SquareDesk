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
        // qDebug() << "m.row()" << m.row();
    }

    std::sort(rows.begin(), rows.end()); // ascending sort intentionally

    if (rowsNumbersAreContiguous(rows) && rows.startsWith(0)) {
        // qDebug() << "At top AND contiguous!";
        return false;  // do nothing, if they are all at the top AND contiguous
    }

    // qDebug() << "***** MOVESELECTEDITEMS UP SORTED: " << rows;

    if (rows.count() == 0) {
        return false; // we didn't handle it
    } else if (rows.count() == 1) {
        // SINGLE ROW CASE  TODO: this can be folded into the MULTI case
        int row = list.at(0).row(); // only 1 row can ever be selected, this is its number 0 - N-1

        if (row == 0) {
            // we are already at the top
            return false; // we did what was requested, but no changes actually made
        }

        // swap the numbers
        QTableWidgetItem *theItem      = item(row,0);    // # column
        QTableWidgetItem *theItemAbove = item(row - 1,0);

        QString t = theItem->text();
        theItem->setText(theItemAbove->text());
        theItemAbove->setText(t);

        sortItems(0);  // resort, based on column 0 (the #)

        // return true;  // We did it! NOTE: FALL THROUGH TO BOTTOM
    } else {
        // MULTI ROW CASE
        // if we need to move 2,3, we move 2 up, so we get 2,1,3,4
        //  then we move 3 up to get 2,3,1,4
        for (const auto &row : std::as_const(rows)) {

            // qDebug() << "moving up: " << row;
            if (row == 0) {
                // we are already at the top
                // qDebug() << "already at the top: " << row;
                continue; // skip this one and do the next one
            }

            // swap the numbers
            QTableWidgetItem *theItem      = item(row,0);    // # column
            QTableWidgetItem *theItemAbove = item(row - 1,0);

            QString t = theItem->text();
            theItem->setText(theItemAbove->text());
            theItemAbove->setText(t);

            sortItems(0);  // resort, based on column 0 (the #), moving row "row" to the bottom
        }

    // NOTE: the rows we moved will still be selected
    // scrollToItem(item(rowCount()-1, 0));      // EnsureVisible for the last row in the table NO NEED TO SCROLL
    // return true; // we did it! // NOTE: FALL THROUGH TO BOTTOM
    }

    // NOTE: the rows we moved will still be selected
    // scrollToItem(item(rowCount()-1, 0));      // EnsureVisible for the last row in the table NO NEED TO SCROLL
    list = selectionModel()->selectedRows(); // update, because row order has changed
    int firstRow = list.at(0).row();
    scrollToItem(item(firstRow, 0));      // EnsureVisible for the last row in the table NO NEED TO SCROLL
    return true; // return true from single row and multi-row cases
}

// -----------------------------------------------
bool MyTableWidget::moveSelectedItemsDown() {
    QModelIndexList list = selectionModel()->selectedRows();

    QList<int> rows;
    for (const auto &m : std::as_const(list)) {
        rows.append(m.row());
        // qDebug() << "m.row()" << m.row();
    }

    std::sort(rows.begin(), rows.end(), std::greater<int>()); // descending sort intentionally

    // qDebug() << "this->rowCount()" << this->rowCount() << rowsNumbersAreContiguous(rows) << rows.endsWith(this->rowCount()-1);
    if (rowsNumbersAreContiguous(rows) && rows.startsWith(this->rowCount()-1)) {
        // use startsWith, because the order is DESCENDING here
        // qDebug() << "At bottom AND contiguous!";
        return false;  // do nothing, if they are all at the bottom AND contiguous
    }

    // qDebug() << "***** MOVESELECTEDITEMS DOWN SORTED: " << rows;

    if (rows.count() == 0) {
        return false; // we didn't handle it
    } else if (rows.count() == 1) {
        // SINGLE ROW CASE  TODO: this can be folded into the MULTI case
        int row = list.at(0).row(); // only 1 row can ever be selected, this is its number 0 - N-1

        if (row == rowCount()-1) {
            // we are already at the bottom
            return false; // we did what was requested, but no changes actually made
        }

        // swap the numbers
        QTableWidgetItem *theItem      = item(row,0);    // # column
        QTableWidgetItem *theItemBelow = item(row + 1,0);

        QString t = theItem->text();
        theItem->setText(theItemBelow->text());
        theItemBelow->setText(t);

        sortItems(0);  // resort, based on column 0 (the #)
        // return true;  // We did it! // FALL THROUGH TO BOTTOM
    } else {
        // MULTI ROW CASE
        // if we need to move 1,2,3, we move 3 down, so we get 1,2,4,3
        //  then we move 2 down to get 1,4,2,3
        //  then we move 1 down to get 4,1,2,3, q.e.d.
        for (const auto &row : std::as_const(rows)) {

            // qDebug() << "moving down: " << row;
            if (row == rowCount()-1) {
                // we are already at the bottom
                // qDebug() << "already at the bottom: " << row;
                continue; // skip this one and do the next one
            }

            // swap the numbers
            QTableWidgetItem *theItem      = item(row,0);    // # column
            QTableWidgetItem *theItemBelow = item(row + 1,0);

            QString t = theItem->text();
            theItem->setText(theItemBelow->text());
            theItemBelow->setText(t);

            sortItems(0);  // resort, based on column 0 (the #), moving row "row" to the bottom
    }

        // NOTE: the rows we moved will still be selected!
        // scrollToItem(item(rowCount()-1, 0));      // EnsureVisible for the last row in the table NO NEED TO SCROLL

        // return true; // we did it! // FALL THROUGH TO BOTTOM
    }

    // NOTE: the rows we moved will still be selected
    // scrollToItem(item(rowCount()-1, 0));      // EnsureVisible for the last row in the table NO NEED TO SCROLL
    list = selectionModel()->selectedRows(); // update, because row order has changed
    int firstRow = list.at(0).row();
    scrollToItem(item(firstRow, 0));      // EnsureVisible for the last row in the table NO NEED TO SCROLL
    return true; // return true from single row and multi-row cases
}

// -----------------------------------------------
bool MyTableWidget::moveSelectedItemsToTop() {
QModelIndexList list = selectionModel()->selectedRows();

QList<int> rows;
for (const auto &m : std::as_const(list)) {
    rows.append(m.row());
}

std::sort(rows.begin(), rows.end(), std::greater<int>()); // descending sort intentionally

// qDebug() << "***** MOVESELECTEDITEMSTOTOP SORTED: " << rows;

if (rows.count() == 0) {
    return false; // we didn't handle it
} else if (rows.count() == 1) {
    // SINGLE ROW CASE, as before  TODO: this can be folded into the MULTI case
    int row = list.at(0).row(); // only 1 row is selected, this is its number 0 - N-1

    if (row == 0) {
        // we are already at the top
        return false; // no need to scroll
    }

    // Iterate over the entire table, incrementing items BELOW this item

    // what's the number of THIS item?
    QTableWidgetItem *theItem1 = item(row,0);
    QString playlistIndexText1 = theItem1->text();  // this is the playlist #
    int currentNumberInt = playlistIndexText1.toInt();

    // iterate through the entire table, and if number is less than THIS item's number, increment it
    for (int i=0; i<rowCount(); i++) {
        QTableWidgetItem *theItem = item(i,0);
        QString playlistIndexText = theItem->text();  // this is the playlist #
        int playlistIndexInt = playlistIndexText.toInt();

        if (playlistIndexInt < currentNumberInt) {
            // if a # was less, increment it
            QString newIndex = QString::number(playlistIndexInt + 1);
            item(i,0)->setText(newIndex);
        }
    }

    theItem1->setText("1");  // this one becomes #1

    sortItems(0);  // resort, based on column 0 (the #)

    // NOTE: the rows we moved to the top will still be selected!
    scrollToItem(item(0, 0));      // EnsureVisible for the first row in the table

    ((MainWindow *)mw)->saveSlotNow(this);  // drag operations save and possibly update the songTable view immediately

    return true; // we did it!
} else {
    // MULTI ROW CASE
    int numMoved = 0;
    // if we need to move 2,3,4 we move 4 to the top, then we have 4,1,2,3 and numMoved = 1
    //  then we move 3 + numMoved = 4 (because it's now in the fourth row)
    //  etc.
    for (const auto &row : std::as_const(rows)) {

        int rowToMove = row + numMoved;
        // qDebug() << "moving to top: " << rowToMove;
        if (rowToMove == 0) {
            // we are already at the top
            // qDebug() << "already at the top: " << rowToMove;
            continue; // skip this one and do the next one (should not be one)
        }

        // Iterate over the entire songTable, incrementing items BELOW this item

        // what's the number of THIS item?
        QTableWidgetItem *theItem1 = item(rowToMove,0);
        QString playlistIndexText1 = theItem1->text();  // this is the playlist #
        int currentNumberInt = playlistIndexText1.toInt();

        // iterate through the entire table, and if number is greater than THIS item's number, decrement it
        for (int i=0; i<rowCount(); i++) {
            QTableWidgetItem *theItem = item(i,0);
            QString playlistIndexText = theItem->text();  // this is the playlist #
            int playlistIndexInt = playlistIndexText.toInt();

            if (playlistIndexInt < currentNumberInt) {
                // if a # was less, increment it
                QString newIndex = QString::number(playlistIndexInt + 1);
                item(i,0)->setText(newIndex);
            }
        }

        theItem1->setText("1");  // this one becomes #1

        sortItems(0);  // resort, based on column 0 (the #), moving row "row" to the bottom

        numMoved++;
    }

    // NOTE: the rows we moved to the top will still be selected!
    scrollToItem(item(0, 0));      // EnsureVisible for the first row in the table

    ((MainWindow *)mw)->saveSlotNow(this);  // drag operations save and possibly update the songTable view immediately

    return true; // we did it!
    }
}

// -----------------------------------------------
bool MyTableWidget::moveSelectedItemsToBottom(bool scrollWhenDone) { // defaults to scrollWhenDone == true
    QModelIndexList list = selectionModel()->selectedRows();

    QList<int> rows;
    for (const auto &m : std::as_const(list)) {
        rows.append(m.row());
    }

    std::sort(rows.begin(), rows.end()); // ascending sort intentionally

    // qDebug() << "***** MOVESELECTEDITEMSTOBOTTOM SORTED: " << rows;

    if (rows.count() == 0) {
        return false; // we didn't handle it
    } else if (rows.count() == 1) {
        // SINGLE ROW CASE  TODO: this can be folded into the MULTI case
        int row = list.at(0).row(); // only 1 row is selected, this is its number 0 - N-1

        if (row == rowCount()-1) {
            // we are already at the bottom
            return false || !scrollWhenDone; // no need to scroll, except return true when we're removing the last row
        }

        // Iterate over the entire songTable, incrementing items BELOW this item

        // what's the number of THIS item?
        QTableWidgetItem *theItem1 = item(row,0);
        QString playlistIndexText1 = theItem1->text();  // this is the playlist #
        int currentNumberInt = playlistIndexText1.toInt();

        // iterate through the entire table, and if number is greater than THIS item's number, decrement it
        for (int i=0; i<rowCount(); i++) {
            QTableWidgetItem *theItem = item(i,0);
            QString playlistIndexText = theItem->text();  // this is the playlist #
            int playlistIndexInt = playlistIndexText.toInt();

            if (playlistIndexInt > currentNumberInt) {
                // if a # was less, decrement it
                QString newIndex = QString::number(playlistIndexInt - 1);
                item(i,0)->setText(newIndex);
            }
        }

        int theLastNumber = rowCount();
        theItem1->setText(QString::number(theLastNumber));  // this one becomes #<last>

        sortItems(0);  // resort, based on column 0 (the #)

        if (scrollWhenDone) {
            scrollToBottom();
        }

        ((MainWindow *)mw)->saveSlotNow(this);  // drag operations save and possibly update the songTable view immediately

        return true; // we did it!
    } else {
        // MULTI ROW CASE
        int numMoved = 0;
        // if we need to move 1,2,3, we move 1, then numMoved = 1
        //  then we move 2 - numMoved = 1 (because it's now in the first row)
        //  etc.
        for (const auto &row : std::as_const(rows)) {

            int rowToMove = row - numMoved;
            // qDebug() << "moving to bottom: " << rowToMove;
            if (rowToMove == rowCount()-1) {
                // we are already at the bottom
                // qDebug() << "already at the bottom: " << row;
                continue; // skip this one and do the next one (should not be one)
            }

            // Iterate over the entire songTable, incrementing items BELOW this item

            // what's the number of THIS item?
            QTableWidgetItem *theItem1 = item(rowToMove,0);
            QString playlistIndexText1 = theItem1->text();  // this is the playlist #
            int currentNumberInt = playlistIndexText1.toInt();

            // iterate through the entire table, and if number is greater than THIS item's number, decrement it
            for (int i=0; i<rowCount(); i++) {
                QTableWidgetItem *theItem = item(i,0);
                QString playlistIndexText = theItem->text();  // this is the playlist #
                int playlistIndexInt = playlistIndexText.toInt();

                if (playlistIndexInt > currentNumberInt) {
                    // if a # was less, decrement it
                    QString newIndex = QString::number(playlistIndexInt - 1);
                    item(i,0)->setText(newIndex);
                }
            }

            int theLastNumber = rowCount();
            theItem1->setText(QString::number(theLastNumber));  // this one becomes #<last>

            sortItems(0);  // resort, based on column 0 (the #), moving row "row" to the bottom

            numMoved++;
        }

        // NOTE: the rows we moved to the bottom will still be selected!
        scrollToItem(item(rowCount()-1, 0));      // EnsureVisible for the last row in the table

        ((MainWindow *)mw)->saveSlotNow(this);  // drag operations save and possibly update the songTable view immediately

        return true; // we did it!
    }
}

// -----------------------------------------------
bool MyTableWidget::removeSelectedItems() {
    QModelIndexList list = selectionModel()->selectedRows();

    QList<int> rows;
    for (const auto &m : std::as_const(list)) {
        rows.append(m.row());
    }

    std::sort(rows.begin(), rows.end(), std::greater<int>()); // descending sort

    // qDebug() << "***** REMOVE SORTED: " << rows;

    if (rows.count() == 0) {
        return false;  // not meant for us, go try a different playlist slot
    } else if (rows.count() == 1) {
        // SINGLE ROW CASE    TODO: this can be folded into the MULTI case
        // OK, remember the row number, because we're going to restore it at the end...
        int row = list.at(0).row(); // only 1 row can ever be selected, this is its number 0 - N-1

        if (moveSelectedItemsToBottom(false)) { // do NOT scroll to the bottom

            // if this call was meant for us, then we can remove the row; otherwise, ignore
            removeRow(rowCount()-1);      // and remove the last row

            if (row > rowCount()-1) {
                // if we were removing the LAST row, we want to select the second-to-last row now
                //   any other row, and we just redo the selection to that row
                row = rowCount()-1;
            }

            // qDebug() << "SELECTING AND SCROLLING TO ROW:" << row;
            // qDebug() << "BEFORE selected rows: " << selectionModel()->selectedRows() << row;
            // selectRow(row);    // select it
            setCurrentIndex(model()->index(row, 0));
            scrollToItem(item(row-1, 0)); // EnsureVisible for the row that was deleted, OR last row in table
            // qDebug() << "AFTER selected rows: " << selectionModel()->selectedRows() << row;
        }

        ((MainWindow *)mw)->saveSlotNow(this);  // drag operations save and possibly update the songTable view immediately

        return true;
    } else {
        // MULTI ROW CASE
        // now delete, starting with the lowest down row in the list, going UP
        for (const auto &row : std::as_const(rows)) {
            // qDebug() << "REMOVING ROW:" << row;

            // what's the number of THIS item?
            QTableWidgetItem *theItem1 = item(row,0);
            QString playlistIndexText1 = theItem1->text();  // this is the playlist #
            int currentNumberInt = playlistIndexText1.toInt();

            // iterate through the entire table, and if number is greater than THIS item's number, decrement it
            for (int i=0; i<rowCount(); i++) {
                QTableWidgetItem *theItem = item(i,0);
                QString playlistIndexText = theItem->text();  // this is the playlist #
                int playlistIndexInt = playlistIndexText.toInt();

                if (playlistIndexInt > currentNumberInt) {
                    // if a # was less, decrement it
                    QString newIndex = QString::number(playlistIndexInt - 1);
                    item(i,0)->setText(newIndex);
                }
            }

            int theLastNumber = rowCount();
            theItem1->setText(QString::number(theLastNumber));  // this one becomes #<last>

            sortItems(0);  // resort, based on column 0 (the #), which moves row to the bottom

            removeRow(rowCount()-1);      // and remove the last row
        }

        int firstrowaffected = rows.at(rows.count()-1);
        // qDebug() << "firstrowaffected: " << firstrowaffected;
        setCurrentIndex(model()->index(firstrowaffected, 0));
        scrollToItem(item(firstrowaffected, 0));     // EnsureVisible for the first row in the table

        // selectRow(0); // we are done deleting all the rows, so select first row (what would be better?)
        // scrollToItem(item(0, 0));     // EnsureVisible for the first row in the table

        ((MainWindow *)mw)->saveSlotNow(this);  // drag operations save and possibly update the songTable view immediately

        return true; // yeah, we handled this
    }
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
