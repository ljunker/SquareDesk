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

// MainWindow, SD tab: the current sequence -- undo/redo, comments, copy and paste
//   (text and HTML), its context menus, and loading, saving and printing sequences.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "utility.h"
#include "addcommentdialog.h"
#include <QGraphicsTextItem>
#include <QClipboard>
#include <QtSvg/QSvgGenerator>
#include "../sdlib/database.h"
#include <algorithm>  // for random_shuffle

#include "mainwindow_sd_internal.h"



void MainWindow::select_all_sd_current_sequence()
{
    for (int row = 0; row < ui->tableWidgetCurrentSequence->rowCount(); ++row)
    {
        for (int col = 0; col < ui->tableWidgetCurrentSequence->columnCount(); ++col)
        {
            QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,col);
            if (item != nullptr) {
                item->setSelected(true);
            }
        }
    }    
}

void MainWindow::undo_last_sd_action()
{
    bool inSDEditMode = ui->lineEditSDInput->isVisible(); // if we're in UNLOCK/EDIT mode

    if (inSDEditMode) {
        sdthread->do_user_input(str_undo_last_call);
        sdthread->do_user_input("refresh");
        sd_redo_stack->did_an_undo();

        ui->lineEditSDInput->setFocus();
    }
}

void MainWindow::redo_last_sd_action()
{
    bool inSDEditMode = ui->lineEditSDInput->isVisible(); // if we're in UNLOCK/EDIT mode

    if (inSDEditMode) {
        int redoRow = ui->tableWidgetCurrentSequence->rowCount() - 1;
        if (redoRow < 0) redoRow = 0;
        QStringList redoCommands(sd_redo_stack->get_redo_commands());
        sd_redo_stack->set_doing_user_input();
        for (auto redoCommand : redoCommands)
        {
            if (!redoCommand.startsWith("<")) {
                ui->lineEditSDInput->setText(redoCommand);
                submit_lineEditSDInput_contents_to_sd();
    //            sdthread->do_user_input(redoCommand);
            }
        }
        sd_redo_stack->clear_doing_user_input();
        sd_redo_stack->discard_redo_commands();

        ui->lineEditSDInput->setFocus();
    }
}

void MainWindow::undo_sd_to_row()
{
    while (--sdUndoToLine)
    {
        // qDebug() << "UNDO -----";
        undo_last_sd_action();
    }
}

void MainWindow::paste_to_tableWidgetCurrentSequence() {

    const QClipboard *clipboard = QApplication::clipboard();
    const QMimeData *mimeData = clipboard->mimeData();

    QString theText;
    if (mimeData->hasHtml() && !mimeData->hasText()) {
//        qDebug() << "TRYING TO CONVERT HTML TO TXT" << mimeData;
    // if there is HTML (and NOT Plain Text), try to convert HTML to plain text...
    static QRegularExpression htmlTags("<.*>", QRegularExpression::InvertedGreedinessOption); // <...>
    theText = mimeData->html().replace(htmlTags, "");  // delete HTML tags and let's try that
    } else if (mimeData->hasText()) {
//        qDebug() << "WE HAVE TEXT DATA:" << mimeData;
        theText = mimeData->text();
    } else {
        qDebug() << "ERROR: CANNOT UNDERSTAND CLIPBOARD DATA"; // error? warning?
        return;
    }

    static QRegularExpression comments("\\(.*\\)", QRegularExpression::InvertedGreedinessOption); // (...) anywhere in the line
    static QRegularExpression singleLineComments("^\\(.*\\)$", QRegularExpression::InvertedGreedinessOption); // ^(...)$
    static QRegularExpression EOLs("[\r\n]");    // CR or NL or CR/NL
    static QRegularExpression nonNullStrings("^.+$");    // one or more characters

    QStringList theNewCalls =
            theText
            .replace(",", "\n")                     // commas become NLs
            .split(EOLs, Qt::SkipEmptyParts)
            .replaceInStrings(singleLineComments, "")   // ^(...)$ are reduced to null strings
            .filter(nonNullStrings)                     // null strings (single line comments) removed
            ;

//    qDebug() << "theNewCalls: " << theNewCalls;

    // get all existing calls -----
    QStringList theExistingCalls;
    for (int row = 0; row < ui->tableWidgetCurrentSequence->rowCount(); ++row)
    {
        QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,0);
        theExistingCalls << item->text();
    }

    QStringList allTheCalls = theExistingCalls + theNewCalls;

    // TODO: right now, we can't deal with ANY comments on the first line, so just delete them for now, for safety
    //   and greater chance of success in pasting
    allTheCalls[0] = allTheCalls[0].replace(comments, ""); // just the first line!

//    qDebug() << "allTheCalls:" << allTheCalls;

    // reset the SD engine, and load in the new concatenated list -----
    selectFirstItemOnLoad = false;  // one-shot, when we get the first item actually loaded into tableWidgetCurrentSequence, select the first row
    sdthread->resetAndExecute(allTheCalls);
    ui->lineEditSDInput->setFocus();  // leave the focus in the SD input field
}

void MainWindow::add_comment_to_tableWidgetCurrentSequence() {
//    qDebug() << "add_comment_to_tableWidgetCurrentSequence() called";

    // get all existing calls -----
    QStringList theExistingCalls;
    for (int row = 0; row < ui->tableWidgetCurrentSequence->rowCount(); ++row)
    {
        QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,0);
        theExistingCalls << item->text();
    }

//    qDebug() << "theExistingCalls: " << theExistingCalls;
//    qDebug() << "sdUndoToLine: " << sdUndoToLine; // number of calls to undo to get to this one
    // if we undo sdUndoToLine calls, then the last entry in the tableWidgetCurrentSequence is the one to modify
    int rowCount = ui->tableWidgetCurrentSequence->rowCount();
//    qDebug() << "rowCount: " << rowCount;
    int itemNumberToModify = rowCount - sdUndoToLine;
    QString item = ui->tableWidgetCurrentSequence->item(itemNumberToModify,0)->text();
//    qDebug() << "item number/item: " << itemNumberToModify << item;

    QString modifiedItem;

    // ASK THE USER FOR THE NEW COMMENT
    RecursionGuard dialog_guard(inPreferencesDialog);
    trapKeypresses = false;

    AddCommentDialog *dialog = new AddCommentDialog();
    setDynamicPropertyRecursive(dialog, "theme", currentThemeString);

    dialog->populateFields(item);
    int dialogCode = dialog->exec();
    trapKeypresses = true;
//    RecursionGuard keypress_guard(trapKeypresses);
    QString newComment;
    if (dialogCode == QDialog::Accepted)
    {
        newComment = dialog->getComment();
//        qDebug() << "new comment is: " << newComment;
        modifiedItem = item + " ( " + newComment + " )";
    } else {
//        qDebug() << "USER CANCELLED.";
        return; // user clicked CANCEL
    }
    delete dialog;
    dialog = nullptr;

//    qDebug() <<  "newComment: " << newComment;

//    qDebug() << "modifiedItem: " << modifiedItem;
    QStringList modifiedCalls = theExistingCalls;
    modifiedCalls[itemNumberToModify] = modifiedItem;
//    qDebug() << "modified list of calls: " << modifiedCalls;

    // Now just replace the current sequence with this one!
    on_actionSDSquareYourSets_triggered();      // init everything
    ui->tableWidgetCurrentSequence->clear();    // clear the current sequence pane
    selectFirstItemOnLoad = true;              // when the resetAndExecute is done, do NOT select the first item in the sequence
    sdthread->resetAndExecute(modifiedCalls);        // DO IT
//    ui->tableWidgetCurrentSequence->setFocus();
}

void MainWindow::delete_comments_from_tableWidgetCurrentSequence() {
//    qDebug() << "delete_comments_from_tableWidgetCurrentSequence() called";

    // get all existing calls -----
    QStringList theExistingCalls;
    for (int row = 0; row < ui->tableWidgetCurrentSequence->rowCount(); ++row)
    {
        QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,0);
        theExistingCalls << item->text();
    }

//    qDebug() << "theExistingCalls: " << theExistingCalls;
//    qDebug() << "sdUndoToLine: " << sdUndoToLine; // number of calls to undo to get to this one
    // if we undo sdUndoToLine calls, then the last entry in the tableWidgetCurrentSequence is the one to modify
    int rowCount = ui->tableWidgetCurrentSequence->rowCount();
//    qDebug() << "rowCount: " << rowCount;
    int itemNumberToModify = rowCount - sdUndoToLine;
    QString item = ui->tableWidgetCurrentSequence->item(itemNumberToModify,0)->text();
//    qDebug() << "item number/item: " << itemNumberToModify << item;
    static QRegularExpression comments2("\\(.*\\)");
    QString modifiedItem = item.replace(comments2, ""); // delete the comment
//    qDebug() << "modifiedItem: " << modifiedItem;
    QStringList modifiedCalls = theExistingCalls;
    modifiedCalls[itemNumberToModify] = modifiedItem;
//    qDebug() << "modified list of calls: " << modifiedCalls;

    // Now just replace the current sequence with this one!
    on_actionSDSquareYourSets_triggered();      // init everything
    ui->tableWidgetCurrentSequence->clear();    // clear the current sequence pane
    selectFirstItemOnLoad = false;              // when the resetAndExecute is done, do NOT select the first item in the sequence
    sdthread->resetAndExecute(modifiedCalls);        // DO IT

}

void MainWindow::copy_selection_from_tableWidgetCurrentSequence()
{
    bool copyAllRows(prefsManager.GetSDCallListCopyOptions() == 1);
    bool copyOnlySelectedCells(prefsManager.GetSDCallListCopyOptions() == 3);
    QString selection;
    for (int row = 0; row < ui->tableWidgetCurrentSequence->rowCount(); ++row)
    {
        bool selected(copyAllRows);
        for (int col = 0; col < ui->tableWidgetCurrentSequence->columnCount(); ++col)
        {
            QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,col);
            if (item != nullptr && item->isSelected())
            {
                if (copyOnlySelectedCells)
                {
                    if (col == kColCurrentSequenceCall)
                    {
                        selection += item->text() + "\n";
                    }
                    else if (row == kColCurrentSequenceFormation)
                    {
                        QVariant v = item->data(Qt::UserRole);
                        QString formation(v.toString());
                        QStringList formationList = formation.split("\n");
                        for (auto s : formationList)
                        {
                            selection += "    " + s + "\n";
                        }
                    }
                }
                else
                {
                    selected = true;
                }
            }
        }
        if (selected)
        {
            QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,0);
            selection += item->text() + "\n";
        }
    }
     
    if (prefsManager.GetSDCallListCopyDeepUndoBuffer())
    {
        selection += "\nCommand Stack:\n";
        for (QString s : sd_redo_stack->command_stack)
        {
            selection += s + "\n";
        }
    }

    QString resolve = ui->label_SD_Resolve->text();
    if (resolve != "") {
        selection += "(" + resolve + ")\n"; // stick the resolve on at the end as a comment
    }
    QApplication::clipboard()->setText(selection);
}

void MainWindow::copy_selection_from_listWidgetSDOutput()
{
    QString selection;
    
    for (int row = 0; row < ui->listWidgetSDOutput->count(); ++row)
    {
        QListWidgetItem *item = ui->listWidgetSDOutput->item(row);
        if (item->isSelected())
        {
            if (!item->text().isEmpty())
                selection += item->text()  + "\n";
        }
    }

    QApplication::clipboard()->setText(selection);
}

QString MainWindow::render_image_item_as_html(QTableWidgetItem *imageItem, QGraphicsScene &scene, QList<SDDancer> &people, bool graphics_as_text)
{
    QString selection;
    QVariant v = imageItem->data(Qt::UserRole);
    
    if (!v.isNull())
    {
        QString formation(v.toString());
        
        QStringList formationList = formation.split("\n");
        if (formationList.size() > 0)
        {
            QString formationName = formationList[0];
            formationList.removeFirst();
            
            if (graphics_as_text)
            {
                selection += ": " + formationName.toHtmlEscaped();
                formationList.removeFirst();
                selection += "<pre>" + formationList.join("\n").toHtmlEscaped() + "</pre>";
            }
            else
            {
                decode_formation_into_dancer_destinations(formationList, people);   // also sets L/Tgroup and B/Gorder
                move_dancers(people, 1);
                QBuffer svgText;
                svgText.open(QBuffer::ReadWrite);
                QSvgGenerator svgGen;
                svgGen.setOutputDevice(&svgText);
                svgGen.setSize(QSize(static_cast<int>(halfBackgroundSize) * 2,
                                     static_cast<int>(halfBackgroundSize) * 2));
                svgGen.setTitle(formationName);
                svgGen.setDescription(formation.toHtmlEscaped());
                {
                    QPainter painter( &svgGen );
                    scene.render( &painter );
                    painter.end();
                }
                svgText.seek(0);
                QString s(svgText.readAll());
                selection += "<BR>" + s;
            }
        }
    }
    return selection;
}

QString MainWindow::get_current_sd_sequence_as_html(bool all_fields, bool graphics_as_text)
{
    QGraphicsScene scene;
    QList<SDDancer> people;
    QGraphicsTextItem *graphicsTextItemStatusBar;
    bool copyOnlySelectedCells(prefsManager.GetSDCallListCopyOptions() == 3);

    QGraphicsTextItem *graphicsTextItemLeftGroup;
    QGraphicsTextItem *graphicsTextItemTopGroup;
    initialize_scene(scene, people, graphicsTextItemStatusBar, graphicsTextItemLeftGroup, graphicsTextItemTopGroup);
    
    QString selection("<!DOCTYPE html>\n"
                      "<html lang=\"en\">\n"
                      "  <head>\n"
                      "    <meta charset=\"utf-8\">\n"
                      "    <title>Square Dance Sequence</title>\n"
                      "  </head>\n"
                      "  <body>\n"
                      "    <h1>Square Dance Sequence</h1>\n");
    if (!prefsManager.GetSDCallListCopyHTMLIncludeHeaders())
        selection.clear();

    selection += "    <ol>\n";
    for (int row = 0; row < ui->tableWidgetCurrentSequence->rowCount(); ++row)
    {
        bool selected(all_fields);
        for (int col = 0; col < ui->tableWidgetCurrentSequence->columnCount(); ++col)
        {
            QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,col);
            if (item != nullptr && item->isSelected())
            {
                if (copyOnlySelectedCells)
                {
                    selected += "<li>";
                    if (col == 0)
                    {
                        QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,kColCurrentSequenceCall);
                        selection += "<b>" + item->text().toHtmlEscaped() + "</b>";
                    }
                    else if (col == 1)
                    {
                        QTableWidgetItem *imageItem = ui->tableWidgetCurrentSequence->item(row,kColCurrentSequenceFormation);
                        selection += render_image_item_as_html(imageItem, scene, people, graphics_as_text);
                    }
                    selection += "</li>";
                }
                else
                {
                    selected = true;
                }
            }
        }
        if (selected)
        {
            QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,kColCurrentSequenceCall);
            selection += "      <li><b>" + item->text().toHtmlEscaped() + "</b>";
            QTableWidgetItem *imageItem = ui->tableWidgetCurrentSequence->item(row,kColCurrentSequenceFormation);
            if ( imageItem != nullptr && imageItem->isSelected() )
            {
                selection += render_image_item_as_html(imageItem, scene, people, graphics_as_text);
            }

            selection +=  + "</li>\n";
        }
    }

    QString resolve = ui->label_SD_Resolve->text();
    if (resolve != "") {
        selection += "      <li><b>(" + resolve.toHtmlEscaped() + ")</b></li>\n";  // stick the resolve on at the end as a comment
    }

    if (prefsManager.GetSDCallListCopyHTMLIncludeHeaders())
    {
        selection += "    </ol>\n"
            "  </body>\n"
            "</html>\n";
    }
    return selection;
}

void MainWindow::copy_selection_from_tableWidgetCurrentSequence_html()
{
    QString selection(get_current_sd_sequence_as_html(prefsManager.GetSDCallListCopyOptions() == 1,
                                                      !prefsManager.GetSDCallListCopyHTMLFormationsAsSVG()));
    QApplication::clipboard()->setText(selection);
    
}

void MainWindow::set_sd_copy_options_entire_sequence()
{
    prefsManager.SetSDCallListCopyOptions(1);
}

void MainWindow::set_sd_copy_options_selected_rows()
{
    prefsManager.SetSDCallListCopyOptions(2);
}

void MainWindow::set_sd_copy_options_selected_cells()
{
    prefsManager.SetSDCallListCopyOptions(3);
}

void MainWindow::toggle_sd_copy_html_includes_headers()
{
    prefsManager.SetSDCallListCopyHTMLIncludeHeaders(!prefsManager.GetSDCallListCopyHTMLIncludeHeaders());
}

void MainWindow::toggle_sd_copy_html_formations_as_svg()
{
    prefsManager.SetSDCallListCopyHTMLFormationsAsSVG(!prefsManager.GetSDCallListCopyHTMLFormationsAsSVG());
}

void MainWindow::toggle_sd_copy_include_deep()
{
    prefsManager.SetSDCallListCopyDeepUndoBuffer(!prefsManager.GetSDCallListCopyDeepUndoBuffer());
}


void MainWindow::on_tableWidgetCurrentSequence_customContextMenuRequested(const QPoint &pos)
{
    QMenu contextMenu(tr("Sequence"), this);

    contextMenu.setProperty("theme", currentThemeString);

    QAction actionA("Toggle Highlight", this);
    connect(&actionA, SIGNAL(triggered()), this, SLOT(toggleHighlight()));
    if (!ui->lineEditSDInput->isVisible()) {
        actionA.setEnabled(false); // if not in EDIT mode, Toggle Highlight is greyed out
    }
    contextMenu.addAction(&actionA);

    QAction actionB("Clear All Highlights", this);
    connect(&actionB, SIGNAL(triggered()), this, SLOT(clearHighlights()));
    if (!ui->lineEditSDInput->isVisible()) {
        actionB.setEnabled(false);  // if not in EDIT mode, Toggle Highlight is greyed out
    }
    contextMenu.addAction(&actionB);

    sdUndoToLine = ui->tableWidgetCurrentSequence->rowCount() - ui->tableWidgetCurrentSequence->rowAt(pos.y());

    int rowToToggle = ui->tableWidgetCurrentSequence->rowCount() - sdUndoToLine;
//    qDebug() << "RowToToggle: " << rowToToggle;

    static QRegularExpression regex_comment("\\(.*\\)");
    bool hasComment = false;

    if (rowToToggle != -1) { // if it's -1, we're not on a row that has a call
        QString callToToggle = ui->tableWidgetCurrentSequence->item(rowToToggle,0)->text().simplified().toLower();
        callToToggle = callToToggle.replace(who, "").simplified(); // remove the WHO at the front of the call (and collapse whitespace)
        QString beforeCommentReplacement = callToToggle; // WHO has been removed

        QString callToToggleNoComments = callToToggle.replace(regex_comment, ""); // now COMMENT has been removed
        hasComment = (callToToggle != beforeCommentReplacement); // if they are different, it must have had a comment

        QString camelCall = toCamelCase(callToToggleNoComments);

        QString contextMenuItemText("Toggle Highlighting of '");  // something like "Toggle Highlighting of 'Square Thru'"
        contextMenuItemText += camelCall + "'";

//        qDebug() << "contextMenuItemText: " << contextMenuItemText;
        actionA.setText(contextMenuItemText);  // override the default generic text with specific call to highlight
    }

    contextMenu.addSeparator(); // ---------------
    bool inSDEditMode = ui->lineEditSDInput->isVisible(); // if we're in UNLOCK/EDIT mode, can do Add/Delete Comments

    QAction action100("Add Comment", this);
    connect(&action100, SIGNAL(triggered()), this, SLOT(add_comment_to_tableWidgetCurrentSequence()));
    action100.setEnabled((rowToToggle != -1) && !hasComment && inSDEditMode);  // if has a comment, can't add another one
    contextMenu.addAction(&action100);

    QAction action101("Delete Comment", this);
    connect(&action101, SIGNAL(triggered()), this, SLOT(delete_comments_from_tableWidgetCurrentSequence()));
    action101.setEnabled((rowToToggle != -1) && hasComment && inSDEditMode);  // if has no comments, can't delete comments
    contextMenu.addAction(&action101);

    contextMenu.addSeparator(); // ---------------

    QAction action1("Copy Sequence", this);
    connect(&action1, SIGNAL(triggered()), this, SLOT(copy_selection_from_tableWidgetCurrentSequence()));
    action1.setShortcut(QKeySequence::Copy);
    action1.setShortcutVisibleInContextMenu(true);
    contextMenu.addAction(&action1);

    QAction action5("Copy Sequence as HTML", this);
    connect(&action5, SIGNAL(triggered()), this, SLOT(copy_selection_from_tableWidgetCurrentSequence_html()));
    action5.setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C)); // MAC-SPECIFIC
    action5.setShortcutVisibleInContextMenu(true);
    contextMenu.addAction(&action5);

    QAction action1a("Paste Sequence", this);
    connect(&action1a, SIGNAL(triggered()), this, SLOT(paste_to_tableWidgetCurrentSequence()));
    action1a.setShortcut(QKeySequence::Paste);
    action1a.setShortcutVisibleInContextMenu(true);
    action1a.setEnabled(inSDEditMode);  // if has not editing, can't PASTE SEQUENCE
    contextMenu.addAction(&action1a);

    contextMenu.addSeparator(); // ---------------

    QAction action2("Undo", this);
    connect(&action2, SIGNAL(triggered()), this, SLOT(undo_last_sd_action()));
    action2.setShortcut(QKeySequence::Undo);
    action2.setShortcutVisibleInContextMenu(true);
    action2.setEnabled(inSDEditMode);  // if has not editing, can't UNDO
    contextMenu.addAction(&action2);

    QAction action25("Redo", this);
    connect(&action25, SIGNAL(triggered()), this, SLOT(redo_last_sd_action()));
    action25.setShortcut(QKeySequence::Redo);
    action25.setShortcutVisibleInContextMenu(true);
    action25.setEnabled(sd_redo_stack->can_redo() & inSDEditMode); // if not editing, can't REDO
    contextMenu.addAction(&action25);
    
    QAction action3("Select All", this);
    connect(&action3, SIGNAL(triggered()), this, SLOT(select_all_sd_current_sequence()));
    action3.setShortcut(QKeySequence::SelectAll);
    action3.setShortcutVisibleInContextMenu(true);
    contextMenu.addAction(&action3);

    contextMenu.addSeparator(); // ---------------

    QAction action4("Go Back To Here", this);
    connect(&action4, SIGNAL(triggered()), this, SLOT(undo_sd_to_row()));
    action4.setEnabled(inSDEditMode);  // if has not editing, can't UNDO BACK TO HERE
    contextMenu.addAction(&action4);

    QAction action4a("Square Your Sets", this);
    connect(&action4a, SIGNAL(triggered()), this, SLOT(on_actionSDSquareYourSets_triggered()));
    action4a.setEnabled(inSDEditMode);  // if has not editing, can't SQUARE YOUR SETS
    contextMenu.addAction(&action4a);

    contextMenu.addSeparator(); // ---------------

    QMenu menuCopySettings("Copy Options", this);
    QActionGroup actionGroupCopyOptions(this);
    actionGroupCopyOptions.setExclusive(true);

    QAction action1_1("Entire Sequence", this);
    action1_1.setCheckable(true);
    connect(&action1_1, SIGNAL(triggered()), this, SLOT(set_sd_copy_options_entire_sequence()));
    actionGroupCopyOptions.addAction(&action1_1);
    menuCopySettings.addAction(&action1_1);

    QAction action1_2("Selected Rows", this);
    action1_2.setCheckable(true);
    connect(&action1_2, SIGNAL(triggered()), this, SLOT(set_sd_copy_options_selected_rows()));
    actionGroupCopyOptions.addAction(&action1_2);
    menuCopySettings.addAction(&action1_2);

    QAction action1_3("Selected Cells", this);
    action1_3.setCheckable(true);
    connect(&action1_3, SIGNAL(triggered()), this, SLOT(set_sd_copy_options_selected_cells()));
    actionGroupCopyOptions.addAction(&action1_3);
    menuCopySettings.addAction(&action1_3);

    switch (prefsManager.GetSDCallListCopyOptions())
    {
    default:
    case 1:
        action1_1.setChecked(true);
        break;
    case 2:
        action1_2.setChecked(true);
        break;
    case 3:
        action1_3.setChecked(true);
        break;
    }
    
    menuCopySettings.addSeparator();
    QAction action1_4("HTML Includes Headers", this);
    action1_4.setCheckable(true);
    action1_4.setChecked(prefsManager.GetSDCallListCopyHTMLIncludeHeaders());
    connect(&action1_4, SIGNAL(triggered()), this, SLOT(toggle_sd_copy_html_includes_headers()));
    menuCopySettings.addAction(&action1_4);
    contextMenu.addMenu(&menuCopySettings);

    QAction action1_5("HTML Formations As SVG", this);
    action1_5.setCheckable(true);
    action1_5.setChecked(prefsManager.GetSDCallListCopyHTMLFormationsAsSVG());
    connect(&action1_5, SIGNAL(triggered()), this, SLOT(toggle_sd_copy_html_formations_as_svg()));
    menuCopySettings.addAction(&action1_5);
    contextMenu.addMenu(&menuCopySettings);

    QAction action1_6("Include Undo Buffer", this);
    action1_6.setCheckable(true);
    action1_6.setChecked(prefsManager.GetSDCallListCopyDeepUndoBuffer());
    connect(&action1_6, SIGNAL(triggered()), this, SLOT(toggle_sd_copy_include_deep()));
    menuCopySettings.addAction(&action1_6);
    contextMenu.addMenu(&menuCopySettings);

    contextMenu.exec(ui->tableWidgetCurrentSequence->mapToGlobal(pos));
}


void MainWindow::on_listWidgetSDOutput_customContextMenuRequested(const QPoint &pos)
{
    QMenu contextMenu(tr("Sequence"), this);

    contextMenu.setProperty("theme", currentThemeString);

    QAction action1("Copy", this);
    connect(&action1, SIGNAL(triggered()), this, SLOT(copy_selection_from_listWidgetSDOutput()));
    contextMenu.addAction(&action1);
    QAction action2("Undo", this);
    connect(&action2, SIGNAL(triggered()), this, SLOT(undo_last_sd_action()));
    action2.setShortcut(QKeySequence::Undo);
    contextMenu.addAction(&action2);

    QAction action3("Redo", this);
    connect(&action3, SIGNAL(triggered()), this, SLOT(redo_last_sd_action()));
    action3.setShortcut(QKeySequence::Redo);
    action3.setEnabled(sd_redo_stack->can_redo());
    contextMenu.addAction(&action3);

    contextMenu.exec(ui->listWidgetSDOutput->mapToGlobal(pos));
}


void MainWindow::on_actionLoad_Sequence_triggered()
{
//    qDebug() << "on_actionLoad_Sequence_triggered";
    RecursionGuard dialog_guard(inPreferencesDialog);

    QString sequenceFilename = QFileDialog::getOpenFileName(this,
                                                    tr("Load SD Sequence"),
                                                    musicRootPath + "/sd",
                                                    tr("TXT (*.txt)"));
    if (!sequenceFilename.isNull())
    {
        QFile file(sequenceFilename);
        if ( file.open(QIODevice::ReadOnly) )
        {
            QTextStream in(&file);
            QString entireSequence = in.readAll();
//            qDebug() << file.size() << entireSequence; // print entire file!

            // TODO: I think the toLower is handled elsewhere and is not needed here FIX FIX FIX?
            QStringList theCalls = entireSequence.toLower().split(QRegularExpression("[\r\n]"),Qt::SkipEmptyParts); // listify, and remove blank lines
//            qDebug() << "theCalls: " << theCalls;

//            callsToLoad = theCalls; // load these AFTER we restart the SD engine

            file.close();

//            qDebug() << "About to call: resetAndExecute() with these calls: " << theCalls;
            on_actionSDSquareYourSets_triggered();
            ui->tableWidgetCurrentSequence->clear(); // clear the current sequence pane
            selectFirstItemOnLoad = true; // when the resetAndExecute is done, do a one-time set of the selection to the first item
            sdthread->resetAndExecute(theCalls);  // OK LET'S TRY THIS
        }
    }
}


void MainWindow::on_actionSave_Sequence_As_triggered()
{
//    qDebug() << "on_actionSave_Sequence_As_triggered";
    saveSequenceAs(); // intentionally Save Sequence AS
}

void MainWindow::saveSequenceAs()
{
    // Ask me where to save it...
    RecursionGuard dialog_guard(inPreferencesDialog);

    QString sequenceFilename = QFileDialog::getSaveFileName(this,
                                                    tr("Save SD Sequence"),
                                                    musicRootPath + "/sd/sequence.txt",
                                                    tr("TXT (*.txt);;HTML (*.html *.htm)"));
    if (!sequenceFilename.isNull())
    {
        QFile file(sequenceFilename);
        if ( file.open(QIODevice::WriteOnly) )
        {
            QTextStream stream( &file );
            if (sequenceFilename.endsWith(".html", Qt::CaseInsensitive)
                || sequenceFilename.endsWith(".htm", Qt::CaseInsensitive))
            {
                QTextStream stream( &file );
                stream << get_current_sd_sequence_as_html(true, false);
            }
            else
            {
                for (int row = 0; row < ui->tableWidgetCurrentSequence->rowCount();
                     ++row)
                {
                    QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row,0);
                    stream << item->text() + "\n";
                }
            }
            stream.flush();
            file.close();
        }
    }
}

void MainWindow::on_actionSave_Current_Dance_As_HTML_triggered()
{
    // Ask me where to save it...
    RecursionGuard dialog_guard(inPreferencesDialog);

    QString nowISO8601 = QDateTime::currentDateTime().toString(Qt::ISODate).replace("-","").replace(":","");
    QString pathToDefaultHTMLOutputFile = (musicRootPath + "/sd/dances/" + frameName + "/" + frameName + "_" + nowISO8601 + "Z.html"); // frameName here is really "dance name"
//    qDebug() << "pathToDefaultHTML: " << pathToDefaultHTMLOutputFile;

    QString outputFilename = QFileDialog::getSaveFileName(this,
                                                            tr("Save Dance As HTML"),
                                                            pathToDefaultHTMLOutputFile,
                                                            tr("HTML (*.html *.htm)"));
    if (!outputFilename.isNull())
    {
        // ====== get the list of filenames to output
        QDirIterator dirIt(musicRootPath + "/sd/dances/" + frameName);
        QStringList files;
        while (dirIt.hasNext()) {
            dirIt.next();
            QFileInfo fileInfo(dirIt.filePath());
            if (fileInfo.isFile() && fileInfo.suffix() == "txt") {
                if (!dirIt.filePath().endsWith("deleted.txt")) { // we do NOT want to output the deleted sequences
                        files << dirIt.filePath();
                }
            }
        }

        files.sort(Qt::CaseInsensitive);
        //    qDebug() << "sorted file list: " << files;

        // ======= now open up the HTML output file
        QFile file(outputFilename);
        if ( !file.open(QIODevice::WriteOnly) ) {
            return;  // could not open the file for writing
        }

        QTextStream stream( &file );

        QString newVersionString = QString("<!-- squaredesk:version = ") + QString(VERSIONSTRING) + QString(" -->");

        stream << "<!DOCTYPE html>\n\n";
        stream << "<HTML>\n";
        stream << "    <HEAD> " + newVersionString + "\n";
        stream << "    <TITLE> " + frameName + "</TITLE>\n";
        stream << "        <STYLE>\n";
        stream << "            body, p, font { font-family: Verdana; font-size: 3.0em; font-weight: Normal; color: #000000; background: #FFFFFF; margin-top: 0px; margin-bottom: 0px;}\n";
        stream << "            .dance        { font-size: 2.0em;     font-weight: 699;    color: #000000;}\n";
        stream << "            .frame        { font-size: 1.5em;     font-weight: Normal; color: #FF0002;}\n";
        stream << "        </STYLE>\n";
        stream << "    </HEAD>\n";
        stream << "    <BODY>\n";
        stream << "        <SPAN class=\"dance\">" << frameName << "</SPAN>\n";

        // ====== FOR EACH OF THE INPUT FILES
        for ( const auto& f : files )
        {
            QFile inFile(f);

            if (inFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QTextStream in(&inFile);

                QString shortFilename = f.split("/").last().replace(".txt","");

                stream << "            <BR><SPAN class=\"frame\">" << shortFilename << "</SPAN><BR>\n";

                // READ THE ENTIRE FILE
                QString allLines = in.readAll();
                QStringList allLines2 = allLines.split("\n");

                while (allLines2.last().startsWith("@") || allLines2.last() == "") {
                        allLines2.removeLast(); // remove blank lines and last @ line
                }

                // Now iterate over the lines, splitting into sequences in the HTML file
                int sequenceNumber = 0;
                for ( const auto& line : allLines2 )
                {
                    if (line.startsWith("@")) {
                        sequenceNumber++;
                        if (sequenceNumber != 1) {
                            stream << "            <BR>\n";
                        }
                        stream << "\n            # " << sequenceNumber << " ---------------------------------<BR>\n"; // horizontal rule between sequences
                    } else if (line.startsWith("#")) {
                        // do nothing, it's a comment
                    } else {
                        // normal line, just spit it out
                        stream << "            " << line << "<BR>\n";
                    }
                }

                inFile.close();
            } else {
                // Could not open file
            }
        }

        stream << "    </BODY>\n";
        stream << "</HTML>\n";

        stream.flush();
        file.close();
    }
}

// --------------------------------------------------
void MainWindow::on_actionSave_Sequence_triggered()
{
    // SD > Save Sequence (does the same thing as pressing the SAVE button
    on_pushButtonSDSave_clicked();
}

void MainWindow::on_actionPrint_Sequence_triggered()
{
    // SD > Print Sequence...
    QPrinter printer;
    QPrintDialog printDialog(&printer, this);

    printDialog.setWindowTitle("Print SD Sequence");

    if (printDialog.exec() == QDialog::Rejected) {
        return;
    }

    QTextDocument doc;
    QSizeF paperSize;
    paperSize.setWidth(printer.width());
    paperSize.setHeight(printer.height());
    doc.setPageSize(paperSize);

    QString contents(get_current_sd_sequence_as_html(true, true));
    doc.setHtml(contents);
    doc.print(&printer);
}
