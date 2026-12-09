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

MyTableWidget::MyTableWidget(QWidget *parent)
    : QTableWidget(parent)
{
    setAcceptDrops(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setDropIndicatorShown(false); // We'll draw our own
    mw = nullptr;
    dropIndicatorRow = -1; // for drop location highlighting
}

// returns true, if one of the items in the table is being edited (in which case,
//   we don't want keypresses to be hotkeys, we want them to go into the field being edited.
bool MyTableWidget::isEditing()
{
    return (state() == QTableWidget::EditingState);
}

// -----------------------------------------------
QString MyTableWidget::fullPathOfSelectedSong() {
    QString fullPath; // null string will be returned, if nothing was selected (call not meant for this table)

    QModelIndexList list = selectionModel()->selectedRows();
//    qDebug() << "list:" << list;

    if (list.count() == 1) {
        // if exactly one row selected...the call was meant for us
        int row = list.at(0).row(); // only 1 row can ever be selected, this is its number 0 - N-1
//        qDebug() << "row: " << row;

        fullPath = item(row, 4)->text();
    }
//    qDebug() << "fullPath: " << fullPath;
    return(fullPath);
}


void MyTableWidget::setMainWindow(void *m) {
    mw = m; // save it.  MainWindow will cast it
}

void MyTableWidget::paintEvent(QPaintEvent *event)
{
    QTableWidget::paintEvent(event);

    // Draw drop indicator if needed - only for writable targets
    if (dropIndicatorRow >= 0 && isWritableTarget()) {
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing, true);
        QPen pen(Qt::green, 3);
        painter.setPen(pen);

        int y = 0;
        if (dropIndicatorRow < rowCount()) {
            QRect rect = visualRect(model()->index(dropIndicatorRow, 0));
            y = rect.top();
        } else {
            // After last row
            if (rowCount() > 0) {
                QRect rect = visualRect(model()->index(rowCount()-1, 0));
                y = rect.bottom();
            } else {
                y = 0;
            }
        }
        painter.drawLine(0, y, viewport()->width(), y);
    }
}

// ================================================================================
//  Dark Table Widget persistent sorting order
// ================================================================================
//
// ------------------------------------------------
// we're doing this so we can keep track of the ordering, so we can make it persistent
//  this doesn't catch the user header clicks, though...
// void MyTableWidget::sortItems (int column, Qt::SortOrder order) {
//     // emit sort();
//     // qDebug() << "MyTableWidget::sortItems was called: " << column << order;

//     // if (sortOperations.size() >= maxSortOperations) {
//     //     // full
//     //     sortOperations.dequeue();  // throw away the head
//     // }
//     // sortOperations.enqueue(sortOperation(column, order)); // push new one into the FIFO

//     // // DEBUG: tell me what's in the FIFO now -----
//     // qDebug() << "*** updated sortOperations ***";
//     // for (const auto &item : sortOperations) {
//     //     qDebug() << "sortOperations sortItems: " << item.toString();
//     // }

//     QTableWidget::sortItems(column, order);
// }

// this catches the user header clicks -----
void MyTableWidget::onHeaderClicked(int column) {
    if (notSortableColumns.contains(column)) {
        // Sorting by this column is meaningless (see setColumnNotSortable).  Bail out BEFORE the
        //   FIFO below, so a stray click can't evict one of the user's real sorts.
        return;
    }

    QHeaderView *header = this->horizontalHeader();
    Qt::SortOrder order = header->sortIndicatorOrder();
    // qDebug() << "onHeaderClicked to sort: " << column << order;

    // push into the FIFO -----
    if (sortOperations.size() >= maxSortOperations) {
        // it's full, so kick one out
        sortOperations.remove(0);  // throw away the head (item 0)
    }

    // must delete any prior remembered sortOperations on that column, before
    //   we put in this one
    for (int i = 0; i < sortOperations.size(); i++) {
        if (sortOperations[i].column == column) {
            sortOperations.removeAt(i); // delete if the column matches
        }
    }

    sortOperations.append(sortOperation(column, order)); // push new one into the FIFO

    // DEBUG: tell me what's in the FIFO now -----
    QString allSortOperationsString = "";
    // qDebug() << "*** updated sortOperations ***";
    for (int i = 0; i < sortOperations.size(); i++) {
        allSortOperationsString += sortOperations[i].toString();

        if (i < sortOperations.size()-1) {
            allSortOperationsString += ";";
        }
    }

    // qDebug() << "onHeaderClicked allSortOperations =" << allSortOperationsString;
    emit newStableSort(allSortOperationsString); // asks MainWindow to persist it
}

void MyTableWidget::setOrderFromString(QString s) {
    // called from darkloadMusicList to set the sort order in the songTable
    // qDebug() << "setOrderFromString:" << s;

    // sortOperations.clear(); // NO, DON'T clear out the old here, do it only when told in initializeSortOrder() (when resetting)

    // string looks like: "c:2,so:0;c:1,so:0;c:3,so:0"
    const QStringList a = s.split(";");
    for (const auto &q : a) {
        sortOperation so(q);
        sortOperations.append(so);
        sortItems(so.column, so.sortOrder); // do the sorting of the table items
    }

}

void MyTableWidget::initializeSortOrder() {
    sortOperations.clear();
    emit newStableSort("");
}

// ------------------------------------------------------------------
// Bulk loading (issue #1770), see mytablewidget.h
void MyTableWidget::setBulkLoading(bool on)
{
    if (bulkLoading == on) {
        return;
    }
    bulkLoading = on;

    // Leaving bulk mode: the per-cell notifications were dropped, so send one that covers
    //   everything -- one accessibility rebuild instead of one per cell.
    if (!on && rowCount() > 0 && columnCount() > 0) {
        QTableWidget::dataChanged(model()->index(0, 0),
                                  model()->index(rowCount() - 1, columnCount() - 1));
    }
}

void MyTableWidget::dataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight,
                                const QList<int> &roles)
{
    if (bulkLoading) {
        return;
    }
    QTableWidget::dataChanged(topLeft, bottomRight, roles);
}

// ------------------------------------------------------------------
void MyTableWidget::setColumnNotSortable(int column)
{
    notSortableColumns.insert(column);
}

void MyTableWidget::setCornerMenu(QMenu *menu)
{
    cornerMenu = menu;

    // The button lives on the header's viewport rather than in a header item, because a header
    //   section can hold text and an icon but not a widget.  Its geometry is kept in step with
    //   section 0 below.
    cornerMenuColumn = 0;
    cornerMenuButton = new QToolButton(horizontalHeader()->viewport());
    cornerMenuButton->setObjectName("songTableCornerMenuButton");
    cornerMenuButton->setText(QString(QChar(0x2261)));  // IDENTICAL TO: three stacked bars, i.e. "columns"
    // Styled with a stylesheet, not setFont()/setFlat(): switching the theme unpolishes and
    //   repolishes every widget, which re-resolves its font, and Themes.qss gives every
    //   QToolButton a border and a gradient that would otherwise draw a raised button in the
    //   corner of the header.  An ID selector is used so this outranks that rule, which is
    //   keyed on the theme attribute (issue #1740).
    // The hover and pressed rules in Themes.qss only set background-color, so the button still
    //   lights up under the mouse -- it just has no outline of its own.
    // No background here: Themes.qss supplies it, keyed on the overHiddenColumn property set in
    //   positionCornerMenuButton().  Transparent normally, so the header section underneath shows
    //   through exactly as before; opaque once the button is pinned over a DIFFERENT column, or
    //   that column's text would read through the hamburger (issue #1744).
    cornerMenuButton->setStyleSheet(
        "QToolButton#songTableCornerMenuButton {"
        "  border: none;"
        "  font-size: 18px;"
        "  padding: 0px;"
        "}");
    cornerMenuButton->setToolTip("Choose which columns to show");
    cornerMenuButton->setCursor(Qt::ArrowCursor);
    cornerMenuButton->setFocusPolicy(Qt::NoFocus);
    cornerMenuButton->setAutoRaise(true);

    connect(cornerMenuButton, &QToolButton::clicked, this, [this]{
        if (cornerMenu) {
            cornerMenu->popup(cornerMenuButton->mapToGlobal(QPoint(0, cornerMenuButton->height())));
        }
    });

    // Follow section 0 wherever it goes: the user can resize the header, the window, or scroll it.
    connect(horizontalHeader(), &QHeaderView::sectionResized, this, [this]{ positionCornerMenuButton(); });
    connect(horizontalHeader(), &QHeaderView::geometriesChanged, this, [this]{ positionCornerMenuButton(); });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this]{ positionCornerMenuButton(); });

    positionCornerMenuButton();
    cornerMenuButton->show();
}

// ------------------------------------------------------------------
// Which columns are worth remembering a width for.  Fixed sections aren't user-resizable, and
//   the slack column is recomputed from the viewport width on every resize, so persisting either
//   would mean restoring a number that something else immediately overwrites.
bool MyTableWidget::isPersistableColumn(int column) const
{
    if (column < 0 || column >= columnCount() || column == slackColumn) {
        return false;
    }
    return horizontalHeader()->sectionResizeMode(column) != QHeaderView::Fixed;
}

QString MyTableWidget::columnWidthsToString() const
{
    // Start from what is already stored, and update only the columns we can actually read a
    //   width for.  A HIDDEN column reports columnWidth() == 0 -- Qt keeps its real width in a
    //   private hiddenSectionSize map -- so writing that straight out would quietly reset every
    //   hidden column to nothing the moment anything else was resized.
    QMap<int, int> widths;
    const QStringList existing = storedColumnWidths.split(",", Qt::SkipEmptyParts);
    for (const QString &entry : existing) {
        const QStringList parts = entry.split(":");
        if (parts.size() == 2) {
            bool okCol = false, okWidth = false;
            const int col = parts[0].toInt(&okCol);
            const int width = parts[1].toInt(&okWidth);
            if (okCol && okWidth) {
                widths.insert(col, width);
            }
        }
    }

    for (int c = 0; c < columnCount(); c++) {
        if (isPersistableColumn(c) && !isColumnHidden(c)) {
            widths.insert(c, columnWidth(c));
        }
    }

    QStringList out;
    for (auto it = widths.constBegin(); it != widths.constEnd(); ++it) {
        out << QString("%1:%2").arg(it.key()).arg(it.value());
    }
    return out.join(",");
}

void MyTableWidget::setColumnWidthsFromString(const QString &widthString)
{
    storedColumnWidths = widthString;
    persistColumnWidths = true;   // from here on, changes are worth saving

    const QStringList entries = widthString.split(",", Qt::SkipEmptyParts);
    for (const QString &entry : entries) {
        const QStringList parts = entry.split(":");
        if (parts.size() != 2) {
            continue;
        }
        bool okCol = false, okWidth = false;
        const int col = parts[0].toInt(&okCol);
        const int width = parts[1].toInt(&okWidth);
        if (!okCol || !okWidth || width <= 0 || !isPersistableColumn(col)) {
            continue;   // a stale entry for a column that no longer exists, or isn't ours to set
        }

        // Safe for hidden columns too: QHeaderView::resizeSection() on a hidden section just
        //   updates the size it will be restored to when shown.
        setColumnWidth(col, width);
    }

    updateSlackColumn();   // the slack column absorbs whatever that left over
}

void MyTableWidget::saveColumnWidths()
{
    if (!persistColumnWidths) {
        return;   // still starting up; don't overwrite what we haven't restored yet
    }

    const QString current = columnWidthsToString();
    if (current != storedColumnWidths) {
        storedColumnWidths = current;
        emit columnWidthsChanged(current);
    }
}

// ------------------------------------------------------------------
void MyTableWidget::setSlackColumn(int column, int minimumWidth)
{
    slackColumn = column;
    slackColumnMinimumWidth = minimumWidth;

    // Reflow when the user lets go of a divider -- see eventFilter() for why it has to be the
    //   release and not the resize.
    //
    // NOTE: the filter goes on the header's VIEWPORT, not on the header.  QHeaderView is a
    //   QAbstractScrollArea, so mouse events are delivered to its viewport and only then
    //   forwarded inward; a filter on the header itself never sees them.  (The corner menu
    //   button is parented to this same viewport, for the same reason.)
    horizontalHeader()->viewport()->installEventFilter(this);

    // Belt and braces for the case that prompted this: sectionHandleDoubleClicked is documented
    //   API and fires for a double-click on any Interactive divider, so the double-click path
    //   doesn't depend on getting event delivery exactly right.
    connect(horizontalHeader(), &QHeaderView::sectionHandleDoubleClicked, this, [this](int){
        QTimer::singleShot(0, this, [this]{ updateSlackColumn(); saveColumnWidths(); });
    });

    updateSlackColumn();
}

bool MyTableWidget::eventFilter(QObject *watched, QEvent *event)
{
    // Any width change that isn't a window resize would otherwise leave a blank strip on the
    //   right: narrowing a column by dragging its divider, and double-clicking a divider to size
    //   a column to its contents (issue #1744).  Both should hand the freed space to the slack
    //   column, the way the window getting wider does.
    //
    // This deliberately hooks the mouse RELEASE rather than QHeaderView::sectionResized.  Doing
    //   it on every resize would grow the slack column in the middle of a drag, which shoves the
    //   column under the mouse sideways -- precisely the QHeaderView::Stretch behavior this whole
    //   change exists to get rid of.  Waiting for the release lets the divider track the mouse
    //   honestly, and only then takes up the slack.
    //
    // A release also arrives after a double-click's resize-to-contents, so one hook covers both.
    //   It is posted rather than called directly because QHeaderView does some of its resizing
    //   after delivering the event.
    if (watched == horizontalHeader()->viewport() && event->type() == QEvent::MouseButtonRelease) {
        QTimer::singleShot(0, this, [this]{ updateSlackColumn(); saveColumnWidths(); });
    }

    return QTableWidget::eventFilter(watched, event);
}

void MyTableWidget::resizeEvent(QResizeEvent *event)
{
    QTableWidget::resizeEvent(event);

    // Width only.  Getting taller doesn't change how much horizontal space is going spare, and
    //   recomputing on every vertical resize would just be noise.
    if (event->oldSize().width() != event->size().width()) {
        updateSlackColumn();
    }
}

void MyTableWidget::updateSlackColumn()
{
    if (slackColumn < 0 || slackColumn >= columnCount() || isColumnHidden(slackColumn)) {
        return;  // feature off, or the slack column isn't currently on screen
    }
    if (inSlackColumnResize) {
        return;  // resizeSection() below can re-enter via geometriesChanged
    }

    QHeaderView *hh = horizontalHeader();

    int widthOfEverythingElse = 0;
    for (int c = 0; c < columnCount(); c++) {
        if (c != slackColumn && !isColumnHidden(c)) {
            widthOfEverythingElse += hh->sectionSize(c);
        }
    }

    // Below the minimum we stop shrinking and let the horizontal scrollbar do its job, rather
    //   than squeezing the slack column down to nothing.
    int newWidth = qMax(viewport()->width() - widthOfEverythingElse,
                        qMax(slackColumnMinimumWidth, hh->minimumSectionSize()));

    if (newWidth == hh->sectionSize(slackColumn)) {
        return;  // nothing to do.  Also what stops a queued resize from ping-ponging.
    }

    inSlackColumnResize = true;
    hh->resizeSection(slackColumn, newWidth);
    inSlackColumnResize = false;
}

// ------------------------------------------------------------------
void MyTableWidget::positionCornerMenuButton()
{
    if (!cornerMenuButton) {
        return;
    }

    QHeaderView *header = horizontalHeader();
    const int sectionX = header->sectionViewportPosition(cornerMenuColumn);
    const int w = header->sectionSize(cornerMenuColumn);

    // The button is a child of the header's VIEWPORT, which does not itself scroll -- the header
    //   scrolls its sections underneath it -- so where the button sits is entirely up to us.
    //
    // Clamping to the left edge is what pins it: once the view scrolls far enough that section 0
    //   has gone, sectionViewportPosition() turns negative and the button used to ride off the
    //   left with it, taking the only route to the column menu with it.  Now it stops at 0 and
    //   stays reachable, like a spreadsheet's corner box (issue #1744).
    const bool pinnedOverAnotherColumn = (sectionX < 0);
    const int  x = qMax(0, sectionX);

    cornerMenuButton->setGeometry(x, 0, w, header->height());
    cornerMenuButton->setVisible(w > 0);   // hidden if that column is ever hidden

    // Repolish only on a change: this runs on every scrolled pixel.
    if (cornerMenuButton->property("overHiddenColumn").toBool() != pinnedOverAnotherColumn) {
        cornerMenuButton->setProperty("overHiddenColumn", pinnedOverAnotherColumn);
        cornerMenuButton->style()->unpolish(cornerMenuButton);
        cornerMenuButton->style()->polish(cornerMenuButton);
    }
}
