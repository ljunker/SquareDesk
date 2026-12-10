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
        sdOutput->setFormation(initialDancerLocations);
    }
    const QStringList &sdformation = sdOutput->formation();
    const int sdLastLine = sdOutput->lastLine();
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
    sdOutput->beginAvailableCalls();
    sdAvailableCalls.clear();
}
void MainWindow::sd_end_available_call_list_output()
{
    dance_level current_dance_program = get_current_sd_dance_program();

    sdOutput->endAvailableCalls();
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

// SD output goes through sdOutput (SDOutputParser), which says what to show where; the
//   handlers below are connected to its signals in connectSDOutputParser() (issue #6).
void MainWindow::on_sd_add_new_line(QString str, int drawing_picture)
{
    sdOutput->addLine(str, drawing_picture != 0);
}

void MainWindow::connectSDOutputParser()
{
    connect(sdOutput, &SDOutputParser::availableCall, this, [this](const QString &line) {
        SDAvailableCall available_call;
        available_call.call_name = line.simplified();
        available_call.dance_program = sdthread->find_dance_program(line);
        sdAvailableCalls.append(available_call);
    });
    connect(sdOutput, &SDOutputParser::resolveTextChanged, ui->label_SD_Resolve, &QLabel::setText);
    connect(sdOutput, &SDOutputParser::outputCleared, ui->listWidgetSDOutput, &QListWidget::clear);
    connect(sdOutput, &SDOutputParser::sequenceRestarted, this, [this]() {
        sd_redo_stack->initialize();
        ui->label_SD_Resolve->clear(); // get rid of extra "(no matches)" or "left allemande" in resolve area when changing levels
    });
    connect(sdOutput, &SDOutputParser::moveAdded, this, &MainWindow::sd_show_move);
    connect(sdOutput, &SDOutputParser::moveContinued, this, [this](int line, const QString &text) {
        QTableWidgetItem *moveItem(ui->tableWidgetCurrentSequence->item(line - 1, kColCurrentSequenceCall));
        if (moveItem != nullptr) {
            moveItem->setText(moveItem->text() + " " + text);
        }
    });
    connect(sdOutput, &SDOutputParser::outputLine, this, [this](const QString &line) {
        ui->listWidgetSDOutput->addItem(line);
    });
}

// Line `line` of the current sequence is `theCall`.
void MainWindow::sd_show_move(int line, const QString &theCall)
{
    if (ui->tableWidgetCurrentSequence->rowCount() < line)
    {
        ui->tableWidgetCurrentSequence->setRowCount(line);
        sdOutput->setLastNonEmptyLine(line);
    }

    QString thePrettifiedCall = prettify(theCall);

    QString lcPrettifiedCall = thePrettifiedCall.toLower();
    bool containsHighlightedCall = false;

    for (const auto &call : highlightedCalls)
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
    ui->tableWidgetCurrentSequence->setItem(line - 1, kColCurrentSequenceCall, moveItem);

    //                qDebug() << "on_sd_add_new_line: adding " << thePrettifiedCall;

    // This is a terrible kludge, but I don't know a better way to do this.
    // The tableWidgetCurrentSequence is updated asynchronously, when sd gets around to sending output
    //   back to us.  There is NO indication that SD is done processing, near as I can tell.  So, there
    //   is no way for us to select the first row after SD is done.  If we try to do it before, BOOM.
    // This kludge gives SD 100ms to do all its processing, and get at least one valid row and item in there.
    QTimer::singleShot(100, [this] {
        if (selectFirstItemOnLoad) {
            //                        qDebug() << "selectFirstItemOnLoad was TRUE, so setting focus to Current Sequence and selecting first item...";
            selectFirstItemOnLoad = false;
            ui->tableWidgetCurrentSequence->setFocus();
            ui->tableWidgetCurrentSequence->clearSelection();
            if (ui->tableWidgetCurrentSequence->item(0, 0) != nullptr) { // make darn sure that there's actually an item there
                // Surprisingly, both of the following are necessary to get the first row selected.
                ui->tableWidgetCurrentSequence->setCurrentItem(ui->tableWidgetCurrentSequence->item(0, 0));
                ui->tableWidgetCurrentSequence->item(0, 0)->setSelected(true);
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
    const int sdLastLine = sdOutput->lastLine();
    int rowCount = sdLastLine > 1 ? sdLastLine - 1 : sdLastLine;
//    qDebug() << "on_sd_awaiting_input setting row count to " << rowCount << " vs " << ui->tableWidgetCurrentSequence->rowCount();

    // In failed subsidiary call cases we don't get a formation output, so we need to manually reset the formation display.
    if (ui->tableWidgetCurrentSequence->rowCount() > rowCount
        && rowCount > 0 && !sd_animation_running)
    {
        QTableWidgetItem *item(ui->tableWidgetCurrentSequence->item(rowCount - 1, kColCurrentSequenceFormation));
        render_sd_item_data(item);
    }
    ui->tableWidgetCurrentSequence->setRowCount(sdOutput->lastNonEmptyLine());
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
