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

// MainWindow, SD tab: handling what the sd thread sends back -- output lines, the
//   available calls, status and prompts.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "utility.h"
#include "danceprograms.h"
#include "../sdlib/database.h"
#include <algorithm>  // for random_shuffle

#include "mainwindow_sd_internal.h"



void MainWindow::on_threadSD_errorString(QString /* str */)
{
}

void MainWindow::on_sd_set_window_title(QString /* str */)
{
}

void MainWindow::set_sd_last_formation_name(const QString &str)
{
    sdLastFormationName = str;

    // get rid of "resolve: N out of M" --> "Resolve" (so text field doesn't grow without bound)
    static QRegularExpression re("resolve: \\d+ out of \\d+", QRegularExpression::CaseInsensitiveOption);
    sdLastFormationName.replace(re, "Resolve");

    QString boyOrderString, girlOrderString;
    switch (boyOrder) {
        case InOrder:
            boyOrderString = "in";
            break;
        case OutOfOrder:
            boyOrderString = "out";
            break;
        default:
            boyOrderString = "?";
            break;
    }
    switch (girlOrder) {
        case InOrder:
            girlOrderString = "in";
            break;
        case OutOfOrder:
            girlOrderString = "out";
            break;
        default:
            girlOrderString = "?";
            break;
    }
    QString orderString = "[B:" + boyOrderString + " G:" + girlOrderString + "]";

    bool showOrderSequence = prefsManager.Getenableordersequence();

    if ( sdLastFormationName == "<startup>" ||
         sdLastFormationName == "(any setup)" ) {
        if (showOrderSequence) {
            graphicsTextItemSDStatusBarText_fixed->setPlainText(orderString);
            graphicsTextItemSDStatusBarText_animated->setPlainText(orderString);
        } else {
            graphicsTextItemSDStatusBarText_fixed->setPlainText("");
            graphicsTextItemSDStatusBarText_animated->setPlainText("");
        }
    } else {
        if (showOrderSequence) {
            graphicsTextItemSDStatusBarText_fixed->setPlainText(sdLastFormationName + " " + orderString);
            graphicsTextItemSDStatusBarText_animated->setPlainText(sdLastFormationName + " " + orderString);
        } else {
            graphicsTextItemSDStatusBarText_fixed->setPlainText(sdLastFormationName);
            graphicsTextItemSDStatusBarText_animated->setPlainText(sdLastFormationName);
        }
    }

    graphicsTextItemSDStatusBarText_fixed->setDefaultTextColor(Qt::black);
    graphicsTextItemSDStatusBarText_animated->setDefaultTextColor(Qt::black);
}

void MainWindow::set_sd_last_groupness() {
//    qDebug() << "updating SD groupness...";

    QString leftGroupStr, topGroupStr;
    switch (leftGroup) {
        case 0: leftGroupStr = "P"; break;
        case 1: leftGroupStr = "R"; break;
        case 2: leftGroupStr = "O"; break;
        case 3: leftGroupStr = "C"; break;
        default: leftGroupStr = "?"; break;
    }
    switch (topGroup) {
        case 0: topGroupStr = "P"; break;
        case 1: topGroupStr = "R"; break;
        case 2: topGroupStr = "O"; break;
        case 3: topGroupStr = "C"; break;
        default: topGroupStr = "?"; break;
    }

//    qDebug() << "Groupness strings updated to L/T: " << leftGroupStr << topGroupStr;

    if (graphicsTextItemSDLeftGroupText_fixed != nullptr) {
        if (ui->actionShow_group_station->isChecked()) {
            graphicsTextItemSDLeftGroupText_fixed->setPlainText(leftGroupStr);
        } else {
            graphicsTextItemSDLeftGroupText_fixed->setPlainText("");
        }
    }

    if (graphicsTextItemSDLeftGroupText_animated != nullptr) {
        if (ui->actionShow_group_station->isChecked()) {
            graphicsTextItemSDLeftGroupText_animated->setPlainText(leftGroupStr);
        } else {
            graphicsTextItemSDLeftGroupText_animated->setPlainText("");
        }
    }

    if (graphicsTextItemSDTopGroupText_fixed != nullptr) {
        if (ui->actionShow_group_station->isChecked()) {
            graphicsTextItemSDTopGroupText_fixed->setPlainText(topGroupStr);
        } else {
            graphicsTextItemSDTopGroupText_fixed->setPlainText("");
        }
    }

    if (graphicsTextItemSDTopGroupText_animated != nullptr) {
        if (ui->actionShow_group_station->isChecked()) {
            graphicsTextItemSDTopGroupText_animated->setPlainText(topGroupStr);
        } else {
            graphicsTextItemSDTopGroupText_animated->setPlainText("");
        }
    }
}

void MainWindow::on_sd_update_status_bar(QString str)
{
//    qDebug() << "updating SD status bar...";
    if (!str.compare("<startup>"))
    {
        sdformation = initialDancerLocations;
    }
    set_sd_last_formation_name(str);
    QString formation(sdLastFormationName +
                      "\n" + sdformation.join("\n"));
    if (!sdformation.empty())
    {
        sd_redo_stack->checkpoint_formation(sdLastLine, formation);

        decode_formation_into_dancer_destinations(sdformation, sd_animation_people);     // also sets L/Tgroup and B/Gorder
        decode_formation_into_dancer_destinations(sdformation, sd_fixed_people);         // also sets L/Tgroup and B/Gorder

        set_sd_last_groupness(); // update groupness strings

        set_sd_last_formation_name(str);  // this must be last to pull in the order strings (hack)

        sd_animation_t_value = sd_animation_delta_t;

        move_dancers(sd_fixed_people, 1);
        QPixmap image(static_cast<int>(sdListIconSize), static_cast<int>(sdListIconSize));
        image.fill();
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        sd_fixed_scene.render(&painter);

        QListWidgetItem *item = new QListWidgetItem();
        item->setData(Qt::UserRole, formation);
        item->setIcon(QIcon(image));
        ui->listWidgetSDOutput->addItem(item); 
        
        update_sd_animations();
   }
    if (!sdformation.empty() && sdLastLine >= 1)
    {
        int row = sdLastLine >= 2 ? (sdLastLine - 2) : 0;

        move_dancers(sd_fixed_people, 1);
        render_current_sd_scene_to_tableWidgetCurrentSequence(row, formation);
#ifdef NO_TIMING_INFO
        QTableWidgetItem *item = ui->tableWidgetCurrentSequence->item(row, kColCurrentSequenceCall);
        if (item != nullptr) {
            item->setData(Qt::UserRole, QVariant(formation));
        }
#endif /* ifdef NO_TIMING_INFO */
    }
//    sdformation.clear(); // not needed.  If here, it prevents updates when group menu item is toggled.
}


void MainWindow::sd_begin_available_call_list_output()
{
    sdOutputtingAvailableCalls = true;
    sdAvailableCalls.clear();
}
void MainWindow::sd_end_available_call_list_output()
{
    dance_level current_dance_program = get_current_sd_dance_program();
    
    sdOutputtingAvailableCalls = false;
    QString available("Available calls:");
    QListWidgetItem *availableItem = new QListWidgetItem(available);
    QFont availableItemFont(availableItem->font());
    availableItemFont.setBold(true);
    availableItem->setFont(availableItemFont);
    ui->listWidgetSDOutput->addItem(availableItem);
    ui->listWidgetSDQuestionMarkComplete->clear();
    
    for (auto available_call : sdAvailableCalls)
    {
        QString call_text(available_call.call_name);
        if (sdLevelEnumsToStrings.end() != sdLevelEnumsToStrings.find(available_call.dance_program))
        {
            if (available_call.dance_program != l_nonexistent_concept)
            {
                call_text += " - " + sdLevelEnumsToStrings[available_call.dance_program];
            }
        }
        else
        {
            call_text += QString(" - (%0)").arg(available_call.dance_program);
        }
        if (((available_call.dance_program <= current_dance_program)
             || (available_call.dance_program == l_nonexistent_concept))
            && !call_text.startsWith("_"))
        {
            ui->listWidgetSDQuestionMarkComplete->addItem(call_text);
            QListWidgetItem *callItem = new QListWidgetItem(call_text);
            callItem->setData(Qt::UserRole, stringClickableCall);
            ui->listWidgetSDOutput->addItem(callItem);
        }
    }
    ui->tabWidgetSDMenuOptions->setCurrentIndex(1);
}


void MainWindow::highlight_sd_replaceables()
{
    QString call = ui->lineEditSDInput->text();

    if (!(call.contains("<") && call.contains(">")))
    {
//        qDebug() << "No <>, return pressed";
        submit_lineEditSDInput_contents_to_sd();
        ui->lineEditSDInput->setFocus();
    }
    else
    {
        int lessThan = call.indexOf("<");
        int greaterThan = call.indexOf(">");
        ui->lineEditSDInput->setSelection(lessThan, greaterThan - lessThan + 1);
        ui->lineEditSDInput->setFocus();
        QString selectedText = ui->lineEditSDInput->selectedText();

        ui->listWidgetSDAdditionalOptions->clear();
        if (selectedText == "<N>" /* /8 */)
        {
            for (int i = 1; i <= 8; ++i)
            {
                ui->listWidgetSDAdditionalOptions->addItem(QString("%1").arg(i));
            }
            ui->tabWidgetSDMenuOptions->setCurrentIndex(2);
        }
        if (selectedText == "<Nth>")
        {
            ui->listWidgetSDAdditionalOptions->addItem("1st");
            ui->listWidgetSDAdditionalOptions->addItem("2nd");
            ui->listWidgetSDAdditionalOptions->addItem("3rd");
            ui->listWidgetSDAdditionalOptions->addItem("4th");
            ui->tabWidgetSDMenuOptions->setCurrentIndex(2);
        }
        if (selectedText == "<N/4>")
        {
            for (int i = 1; i <= 4; ++i)
            {
                ui->listWidgetSDAdditionalOptions->addItem(QString("%1/4").arg(i));
            }
            ui->tabWidgetSDMenuOptions->setCurrentIndex(2);
        }
        if (selectedText == "<DIRECTION>")
        {
            sdthread->add_directions_to_list_widget(ui->listWidgetSDAdditionalOptions);
            ui->tabWidgetSDMenuOptions->setCurrentIndex(2);
        }
        if (selectedText == "<ATC>")
        {
            submit_lineEditSDInput_contents_to_sd();
        }
        if (selectedText == "<ANYCIRC>")
        {
            submit_lineEditSDInput_contents_to_sd();
        }
        if (selectedText == "<ANYTHING>")
        {
            ui->lineEditSDInput->insert("");
            submit_lineEditSDInput_contents_to_sd();
        }
        if (selectedText == "<ANYONE>")
        {
            sdthread->add_selectors_to_list_widget(ui->listWidgetSDAdditionalOptions);
            ui->tabWidgetSDMenuOptions->setCurrentIndex(2);
        }
    }
}

void MainWindow::on_listWidgetSDAdditionalOptions_itemDoubleClicked(QListWidgetItem *item)
{
    QString call = ui->lineEditSDInput->text();
    if (call.contains("<") && call.contains(">"))
    {
        int lessThan = call.indexOf("<");
        int greaterThan = call.indexOf(">");
        call.replace(lessThan, greaterThan - lessThan + 1,
                     item->text());
        ui->lineEditSDInput->setText(call);
    }
    else
    {
        ui->lineEditSDInput->insert(item->text());
    }
    ui->tabWidgetSDMenuOptions->setCurrentIndex(0);
//    qDebug() << "on_listWidgetSDAdditionalOptions_itemDoubleClicked setCurrentIndex to 0";
    highlight_sd_replaceables();
}

void MainWindow::on_listWidgetSDQuestionMarkComplete_itemDoubleClicked(QListWidgetItem *item)
{
    do_sd_double_click_call_completion(item);
}

void MainWindow::on_sd_add_new_line(QString str, int drawing_picture)
{
//    qDebug() << "on_sd_add_new_line str: " << str << sdLastLine << sdLastNonEmptyLine;
    if (sdOutputtingAvailableCalls)
    {
        SDAvailableCall available_call;
        available_call.call_name = str.simplified();
        available_call.dance_program = sdthread->find_dance_program(str);

        // we can't show "exit from the program" to the user as an allowable thing to double-click on!
        if (available_call.call_name.toLower() != "exit from the program") {
            sdAvailableCalls.append(available_call);
        }
        return;
    }
    
    if (!drawing_picture)
    {
        str = str.trimmed();
        if (str.isEmpty())
            return;
        if (str == "(no matches)"
            || str == "SUBSIDIARY CALL")
        {
            ui->label_SD_Resolve->setText(str);
        }
        if (sdLastLineWasResolve)
        {
            // Cleanup/shorten resolve line, so it doesn't expand the whole UI section
            // TODO: This can be generalized.
            // TODO: The current algorithm only captures the first of multiple resolve lines.  This could be fixed.

            if (str == "promenade  (1/8 promenade, or couples 1/2 circulate, bend") {
                str = "promenade or COUPLES 1/2 circ, BTL, HOME";
            } else if (str == "reverse promenade  (7/8 promenade, or couples circulate") {
                str = "rev promenade or COUPLES circ 3-1/2, BTL, HOME";
            } else if (str == "reverse promenade  (1/8 promenade, or couples 1/2") {
                str = "rev promenade or COUPLES 1/2 circ, BTL, HOME";
            } else if (str == "promenade  (7/8 promenade, or couples circulate 3-1/2, bend") {
                str = "promenade or COUPLES circ 3-1/2, BTL, HOME";
            }

            str.replace("right and left grand", "RLG");
            str.replace("left allemande", "AL");
            str.replace("promenade", "prom");
            str.replace("swing and promenade", "SwProm");
            str.replace("couples", "COUPLES");
            str.replace("circulate", "circ");
            str.replace("bend the line", "BTL");
            str.replace("you're home", "HOME");
            str.replace("at home", "HOME");

            static QRegularExpression parens("\\((.*)\\)");
            str.replace(parens, ", \\1"); // Promenade (1/2 promenade) --> Prom, 1/2 prom
            str = str.simplified(); // consolidate whitespace
            str.replace(" ,", ","); // get rid of extra space before comma

//            qDebug() << "str: " << str;
            ui->label_SD_Resolve->setText(str);
            sdLastLineWasResolve = false;
        }
        if (str.startsWith("resolve is:"))
        {
            sdLastLineWasResolve = true;
        }
    }
    else
    {
        ui->label_SD_Resolve->setText("");
    }

    if (str.startsWith("SD -- square dance") ||                 // startup time
            str.contains("current sequence will be aborted")) { // square your sets time
        // start of copyright section
        ui->listWidgetSDOutput->clear();
    }

    // qDebug() << "str:" << str;
    if (str.toLower().endsWith("from squared set")) {
        // first command in the sequence is "from squared set"
        // qDebug() << "Replacing from squared set with just as they are";
        str = "1:   just as they are";
    }


    if (str.startsWith("Output file is") || str.contains("uiSquareDesk"))
    {
        // UNDO does "refresh", which spits out another of these:
        //    Sd 39.45 : db39.45 : uiSquareDesk-1.0.3
        // which needs to reset the sdLastNonEmptyLine counter.
        // then we will get the whole sequence from 1 to N again

        // OR end of copyright section, so reinit the engine
//        qDebug() << "Output file OR uiSquareDesk";
        sdLastLine = 0;
        sdLastNonEmptyLine = 0;
        sd_redo_stack->initialize();
        ui->label_SD_Resolve->clear(); // get rid of extra "(no matches)" or "left allemande" in resolve area when changing levels
//        if (str.contains("uiSquareDesk"))
//        {
//            ui->tableWidgetCurrentSequence->clear(); // this cannot be here, see #878.  TODO: Figure out why I put this here later...or, just delete it
//        }
        return;
    }


    while (str.length() > 1 && str[str.length() - 1] == '\n')
        str = str.left(str.length() - 1);

    if (drawing_picture)
    {
        if (sdWasNotDrawingPicture)
        {
            sdformation.clear();
        }
        sdWasNotDrawingPicture = false;
        sdformation.append(str);
    }
    else
    {
        sdWasNotDrawingPicture = true;
        static QRegularExpression regexMove("^\\s*(\\d+)\\:\\s*(.*)$"); // e.g. "2: call"
        QRegularExpressionMatch match = regexMove.match(str);
        if (match.hasMatch())
        {
            QString move = match.captured(2).trimmed();
            sdHasSubsidiaryCallContinuation = false;
            if (move.contains("[") && !move.contains("]")) {
                sdHasSubsidiaryCallContinuation = true;
            }
            sdLastLine = match.captured(1).toInt();
//            qDebug() << "   MATCH: " << sdLastLine << sdLastNonEmptyLine;
            if (sdLastLine > 0 && !move.isEmpty())
            {
                sdLastNonEmptyLine = fmax(sdLastNonEmptyLine, sdLastLine); // if we're here, sdLastLine means it's a non-empty line
//                qDebug() << "HERE 1: " << ui->tableWidgetCurrentSequence->rowCount() << sdLastLine << sdLastNonEmptyLine;
                if (ui->tableWidgetCurrentSequence->rowCount() < sdLastLine)
                {
//                    qDebug() << "     Bumping up rowCount to: " << sdLastLine;
                    ui->tableWidgetCurrentSequence->setRowCount(sdLastLine);
                    sdLastNonEmptyLine = sdLastLine;
                }

//                qDebug() << "ROW COUNT IS: " << ui->tableWidgetCurrentSequence->rowCount();

#ifdef NO_TIMING_INFO
                QString theCall = match.captured(2);
                QString thePrettifiedCall = prettify(theCall);

                QString lcPrettifiedCall = thePrettifiedCall.toLower();
                bool containsHighlightedCall = false;

                for ( const auto& call : highlightedCalls )
                {
                    if (lcPrettifiedCall.contains(call)) {
                        containsHighlightedCall = true;
                    }
                }

                QTableWidgetItem *moveItem(new QTableWidgetItem(thePrettifiedCall));
                moveItem->setFlags(moveItem->flags() & ~Qt::ItemIsEditable);

                if (containsHighlightedCall) {
                    moveItem->setForeground(QBrush(QColor("red"))); // set highlighted items to RED
                }

                QString level = translateCallToLevel(thePrettifiedCall);
//                qDebug() << "level: " << level;

                if (level == "Mainstream") {
                    moveItem->setBackground(QBrush("#E0E0FF"));
                } else if (level == "Plus") {
                    moveItem->setBackground(QBrush("#BFFFC0"));
                } else if (level == "A1" || level == "A2") {
                    moveItem->setBackground(QBrush("#FFF0C0"));
                } else if (level == "C1") {
                    moveItem->setBackground(QBrush("#FEE0E0"));
                } else {
//                    qDebug() << "ERROR: unknown level for setting BG color of SD item: " << level;
                }

//                ui->tableWidgetCurrentSequence->setRowCount(sdLastLine + sdLastLineOffset);
                ui->tableWidgetCurrentSequence->setItem(sdLastLine - 1, kColCurrentSequenceCall, moveItem);

//                qDebug() << "on_sd_add_new_line: adding " << thePrettifiedCall;

                // This is a terrible kludge, but I don't know a better way to do this.
                // The tableWidgetCurrentSequence is updated asynchronously, when sd gets around to sending output
                //   back to us.  There is NO indication that SD is done processing, near as I can tell.  So, there
                //   is no way for us to select the first row after SD is done.  If we try to do it before, BOOM.
                // This kludge gives SD 100ms to do all its processing, and get at least one valid row and item in there.
                QTimer::singleShot(100, [this]{
                    if (selectFirstItemOnLoad) {
//                        qDebug() << "selectFirstItemOnLoad was TRUE, so setting focus to Current Sequence and selecting first item...";
                        selectFirstItemOnLoad = false;
                        ui->tableWidgetCurrentSequence->setFocus();
                        ui->tableWidgetCurrentSequence->clearSelection();
                        if (ui->tableWidgetCurrentSequence->item(0,0) != nullptr) { // make darn sure that there's actually an item there
                            // Surprisingly, both of the following are necessary to get the first row selected.
                            ui->tableWidgetCurrentSequence->setCurrentItem(ui->tableWidgetCurrentSequence->item(0,0));
                            ui->tableWidgetCurrentSequence->item(0,0)->setSelected(true);

                        }

                        if ((newSequenceInProgress || editSequenceInProgress) && ui->lineEditSDInput->isVisible()) {
                            // if this is a new sequence, and SD is done loading, and we're in edit mode, then set the focus
                            //   to the SD input field.
//                            qDebug() << "overriding that.  Set focus to SD Input field.";
                            ui->lineEditSDInput->setFocus();
                        }

                        checkSDforErrors(); // DEBUG DEBUG DEBUG
                    }
                    });

#else
                QString lastCall(match.captured(2).toHtmlEscaped());
                int longestMatchLength = 0;
                QString callTiming;
                
                for (int i = 0 ; danceprogram_callinfo[i].name; ++i)
                {n
                    if (danceprogram_callinfo[i].timing)
                    {
                        QString thisCallName(danceprogram_callinfo[i].name);
                        if (lastCall.contains(thisCallName, Qt::CaseInsensitive)
                            && thisCallName.length() > longestMatchLength)
                        {
                            longestMatchLength = thisCallName.length();
                            callTiming = danceprogram_callinfo[i].timing;
                        }
                    }
                }
                if (!callTiming.isEmpty())
                {
//                    lastCall += "\n<BR><small>&nbsp;&nbsp;" + callTiming + "</small>";
                }
                QLabel *moveLabel(new SDSequenceCallLabel(this));
//                moveLabel->setTextFormat(Qt::RichText);
//                qDebug() << "Setting move label to " << lastCall;
                moveLabel->setText(lastCall);
                ui->tableWidgetCurrentSequence->setCellWidget(sdLastLine - 1, kColCurrentSequenceCall, moveLabel);
#endif
            }
            else if (str[0] == '[')
            {
                QTableWidgetItem *moveItem(ui->tableWidgetCurrentSequence->item(sdLastLine - 1, kColCurrentSequenceCall));
                QString lastCall(moveItem->text());
                lastCall += " " + str;
//                qDebug() << "Appending additional call info " << lastCall;
                moveItem->setText(lastCall);
            }
        } else if (sdHasSubsidiaryCallContinuation) {
                QTableWidgetItem *moveItem(ui->tableWidgetCurrentSequence->item(sdLastLine - 1, kColCurrentSequenceCall));
                QString lastCall(moveItem->text());
                lastCall += " " + str.trimmed();
//                qDebug() << "Appending additional call info " << lastCall;
                moveItem->setText(lastCall);
                sdHasSubsidiaryCallContinuation = false;
        } else {
//            qDebug() << "NO MATCH.";
        }

        // Drawing the people happens over in on_sd_update_status_bar
        
        ui->listWidgetSDOutput->addItem(str);
//        qDebug() << "adding line to listWIdget: " << str;
    }
}


void MainWindow::render_sd_item_data(QTableWidgetItem *item)
{
//        qDebug() << "render_sd_item_data: " << item;
        if (item == nullptr) {
//            qDebug() << "render_sd_item_data RETURNING BECAUSE NULL POINTER";
            return; // for safety
        }
        QVariant v = item->data(Qt::UserRole);
        if (!v.isNull())
        {
//            qDebug() << "v: " << v;
            QString formation(v.toString());
//            qDebug() << "v string: " << formation;
            QStringList formationList = formation.split("\n");
            if (formationList.size() > 0)
            {
                decode_formation_into_dancer_destinations(formationList, sd_animation_people);  // also sets L/Tgroup and B/Gorder
                set_sd_last_groupness(); // update groupness strings

                set_sd_last_formation_name(formationList[0]); // must be last
                formationList.removeFirst();

                move_dancers(sd_animation_people, 1);
            }
        }
}

void MainWindow::on_sd_awaiting_input()
{
    ui->listWidgetSDOutput->scrollToBottom();
    int rowCount = sdLastLine > 1 ? sdLastLine - 1 : sdLastLine;
//    qDebug() << "on_sd_awaiting_input setting row count to " << rowCount << " vs " << ui->tableWidgetCurrentSequence->rowCount();

    // In failed subsidiary call cases we don't get a formation output, so we need to manually reset the formation display.
    if (ui->tableWidgetCurrentSequence->rowCount() > rowCount
        && rowCount > 0 && !sd_animation_running)
    {
        QTableWidgetItem *item(ui->tableWidgetCurrentSequence->item(rowCount - 1, kColCurrentSequenceFormation));
        render_sd_item_data(item);
    }
//    qDebug() << "on_sd_awaiting_input()" << sdLastLine << rowCount << sdLastNonEmptyLine;
    ui->tableWidgetCurrentSequence->setRowCount(sdLastNonEmptyLine);
    ui->tableWidgetCurrentSequence->scrollToBottom();
    on_lineEditSDInput_textChanged();
}

void MainWindow::on_sd_set_pick_string(QString str)
{
    Q_UNUSED(str)
//    qDebug() << "on_sd_set_pick_string: " <<  str;
}

void MainWindow::on_sd_dispose_of_abbreviation(QString str)
{
    Q_UNUSED(str)
//    qDebug() << "on_sd_dispose_of_abbreviation: " <<  str;
}


void MainWindow::on_sd_set_matcher_options(QStringList options, QStringList levels)
{
    ui->listWidgetSDOptions->clear();
    
    for (int i = 0; i < options.length(); ++i)
    {
        // if it's not "exit the program"
        if (options[i].compare(str_exit_from_the_program, Qt::CaseInsensitive))
        {
            QListWidgetItem *item = new QListWidgetItem(options[i]);
            QVariant v(levels[i].toInt());
            item->setData(Qt::UserRole, v);
            ui->listWidgetSDOptions->addItem(item);
        }
    }

    if (ui->lineEditSDInput->isVisible()) {
        ui->tabWidgetSDMenuOptions->setCurrentIndex(0);
//        qDebug() << "on_sd_set_matcher_options: setCurrentIndex to 0";
    }

}
