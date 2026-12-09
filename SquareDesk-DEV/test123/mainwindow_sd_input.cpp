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

// MainWindow, SD tab: the input line -- typing and completing calls, and sending them to sd.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "utility.h"
#include "../sdlib/database.h"
#include <algorithm>  // for random_shuffle

#include "mainwindow_sd_internal.h"



void MainWindow::on_tableWidgetCurrentSequence_itemDoubleClicked(QTableWidgetItem *item)
{
    Q_UNUSED(item)
//    qDebug() << "on_tableWidgetCurrentSequence_itemDoubleClicked: " << item;
    // regardless of clicking on col 0 or 1, use the variant formation squirreled away in column 1 (even if not visible)
//    render_sd_item_data(ui->tableWidgetCurrentSequence->item(item->row(),1));
}

void MainWindow::on_tableWidgetCurrentSequence_itemSelectionChanged()
{
//    qDebug() << "on_tableWidgetCurrentSequence_itemSelectionChanged()";
    // regardless of clicking on col 0 or 1, use the variant formation squirreled away in column 1 (even if not visible)
    QList<QTableWidgetItem *> selected = ui->tableWidgetCurrentSequence->selectedItems();
    if (selected.count() >= 1) {
        render_sd_item_data(ui->tableWidgetCurrentSequence->item(selected[0]->row(),1)); // selected row and col 1
    }
}

void MainWindow::render_current_sd_scene_to_tableWidgetCurrentSequence(int row, const QString &formation)
{
    QPixmap image(static_cast<int>(currentSequenceIconSize), static_cast<int>(currentSequenceIconSize));
    image.fill();
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    sd_fixed_scene.render(&painter);

    QTableWidgetItem *item = new QTableWidgetItem();
    item->setData(Qt::UserRole, formation);
    item->setData(Qt::DecorationRole,image);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);

    ui->tableWidgetCurrentSequence->setItem (row, kColCurrentSequenceFormation, item);
#ifdef NO_TIMING_INFO
    QTableWidgetItem *textItem = ui->tableWidgetCurrentSequence->item(row,kColCurrentSequenceCall);
    if (textItem != nullptr) {
        textItem->setData(Qt::UserRole, QVariant(formation));
    }
#endif
}

void MainWindow::set_current_sequence_icons_visible(bool visible)
{
    if (visible)
    {
        QHeaderView *verticalHeader = ui->tableWidgetCurrentSequence->verticalHeader();
        verticalHeader->setDefaultSectionSize(static_cast<int>(currentSequenceIconSize));
    }
    else
    {
        QHeaderView *verticalHeader = ui->tableWidgetCurrentSequence->verticalHeader();
        verticalHeader->setDefaultSectionSize(initialTableWidgetCurrentSequenceDefaultSectionSize);
    }
    ui->tableWidgetCurrentSequence->setColumnHidden(kColCurrentSequenceFormation,!visible);
}

void MainWindow::do_sd_double_click_call_completion(QListWidgetItem *item)
{
    QString call(item->text());
    QStringList calls = call.split(" - ");
    if (calls.size() > 1)
    {
        call = calls[0];
    }
//    qDebug() << "Double click " << call;
    ui->lineEditSDInput->setText(call);
//    qDebug() << "Highlighting replaceables";
    highlight_sd_replaceables();
}

#ifndef NO_TIMING_INFO
void MainWindow::sdSequenceCallLabelDoubleClicked(QMouseEvent * /* event */)
{
    QItemSelectionModel *selectionModel = ui->listWidgetSDOutput->selectionModel();
    QModelIndexList selected = selectionModel->selectedRows();
    int row = -1;
    if (selected.count() == 1) {
        // exactly 1 row was selected (good)
        QModelIndex index = selected.at(0);
        row = index.row();
        QTableWidgetItem *textItem(ui->tableWidgetCurrentSequence->item(row,kColCurrentSequenceFormation));
        on_tableWidgetCurrentSequence_itemDoubleClicked(textItem);
    }
    else {
        // more than 1 row or no rows at all selected (BAD)
    }
    
}
#endif

void MainWindow::on_listWidgetSDOutput_itemDoubleClicked(QListWidgetItem *item)
{
    QVariant v = item->data(Qt::UserRole);
    if (!v.isNull())
    {
        QString formation(v.toString());
        if (!formation.compare(stringClickableCall))
        {
            do_sd_double_click_call_completion(item);
        }
        else
        {
            QStringList formationList = formation.split("\n");
            if (formationList.size() > 0)
            {
                decode_formation_into_dancer_destinations(formationList, sd_animation_people);   // also sets L/Tgroup and B/Gorder
                set_sd_last_groupness(); // update groupness strings

                set_sd_last_formation_name(formationList[0]); // must be last
                formationList.removeFirst();

                move_dancers(sd_animation_people, 1);
            }
        }

    }
}

void MainWindow::on_listWidgetSDOptions_itemDoubleClicked(QListWidgetItem *item)
{
    do_sd_double_click_call_completion(item);
}

// WARNING: making these statically allocated makes this not thread safe, because we use the matchedLength() property!
// NOTE: now dynamically allocated, now that we're using QRegularExpression.

static QRegularExpression regexEnteredNth("(\\d+(st|nd|rd|th)?)");
static QRegularExpression regexCallNth("<Nth>");
static QRegularExpression regexEnteredN("(\\d+)");
static QRegularExpression regexCallN("<N>");

static int compareEnteredCallToCall(const QString &enteredCall, const QString &call, QString *maxCall = nullptr)
{
    
    int enteredCallPos = 0;
    int callPos = 0;

    QRegularExpressionMatch enteredCallMatch;
    QRegularExpressionMatch callMatch;

    while (enteredCallPos < enteredCall.length() && callPos < call.length())
    {
        if (enteredCall.at(enteredCallPos).toUpper() == call.at(callPos).toUpper())
        {
            enteredCallPos ++;
            callPos ++;
        }
        else if (enteredCallPos == enteredCall.indexOf(regexEnteredNth, enteredCallPos, &enteredCallMatch)
                 && callPos == call.indexOf(regexCallNth, callPos, &callMatch))
        {
            enteredCallPos += enteredCallMatch.capturedLength();
            callPos += callMatch.capturedLength();
        }
        else if (enteredCallPos == enteredCall.indexOf(regexEnteredN, enteredCallPos, &enteredCallMatch)
                 && callPos == call.indexOf(regexCallN, callPos, &callMatch))
        {
            enteredCallPos += enteredCallMatch.capturedLength();
            callPos += callMatch.capturedLength();
        }
        else
        {
            break;
        }
    }
    
    if (nullptr != maxCall)
    {
        *maxCall = enteredCall.left(enteredCallPos) + call.right(call.length() - callPos);
    }
    return enteredCallPos;
}

static QString get_longest_match_from_list_widget(QListWidget *listWidget,
                                                  QString originalText,
                                                  QString callSearch,
                                                  QString longestMatch = QString())
{
    QString substitutedLongestMatchCallSearch;
    QString substitutedLongestMatchOriginalText;
    
    for (int i = 0; i < listWidget->count(); ++i)
    {
        int callSearchMatchLength = compareEnteredCallToCall(callSearch, listWidget->item(i)->text(), &substitutedLongestMatchCallSearch);
        int enteredCallMatchLength = compareEnteredCallToCall(originalText, listWidget->item(i)->text(), &substitutedLongestMatchOriginalText);
                                                         
        if ((!listWidget->isRowHidden(i))
            &&
            (callSearch.length() == callSearchMatchLength
             || originalText.length() == enteredCallMatchLength)
            )
        {
            if (longestMatch.isEmpty())
            {
                longestMatch = (callSearch.length() == callSearchMatchLength) ? substitutedLongestMatchCallSearch : substitutedLongestMatchOriginalText;
            }
            else
            {
                QString thisItem = (callSearch.length() == callSearchMatchLength) ? substitutedLongestMatchCallSearch : substitutedLongestMatchOriginalText;

                int substringMatch = 0;
                while (substringMatch < longestMatch.length() && substringMatch < thisItem.length() &&
                       thisItem[substringMatch].toLower() == longestMatch[substringMatch].toLower())
                {
                    ++substringMatch;
                }
                longestMatch = longestMatch.left(substringMatch);
            }
        }
    }
    return longestMatch;
}
    

void MainWindow::do_sd_tab_completion()
{
    QString originalText(ui->lineEditSDInput->text().simplified());
    QString callSearch = sdthread->sd_strip_leading_selectors(originalText);
    QString prefix = originalText.left(originalText.length() - callSearch.length());

    static QRegularExpression prefixComment("^([\\(\\{].*[\\)\\}]\\s*)(.*)$"); // with capture of the comment (INCLUDES the parens/curly braces)
    QRegularExpressionMatch matchPrefixComment = prefixComment.match(callSearch);

    QString thePrefixComment;

    if (matchPrefixComment.hasMatch()) {
        thePrefixComment   = matchPrefixComment.captured(1);              // do NOT trim whitespace here
        callSearch         = matchPrefixComment.captured(2).simplified(); // and trim whitespace
        originalText       = originalText.replace(thePrefixComment, "");  // remove it from the originalText, for searching
    }

//    qDebug() << "-------------------";
//    qDebug() << "originalText: " << originalText;
//    qDebug() << "callSearch: " << callSearch;
//    qDebug() << "prefix: " << prefix;
//    qDebug() << "thePrefixComment: " << thePrefixComment;

    QString longestMatch(get_longest_match_from_list_widget(ui->listWidgetSDOptions,
                                                            originalText,
                                                            callSearch));
    longestMatch = get_longest_match_from_list_widget(ui->listWidgetSDQuestionMarkComplete,
                                                      originalText,
                                                      originalText,
                                                      longestMatch);
//    qDebug() << "longestMatch: " << longestMatch;
    
    if (longestMatch.length() > callSearch.length())
    {
        if (prefix.length() != 0 && !prefix.endsWith(" "))
        {
            prefix = prefix + " ";
        }
        QString new_line((longestMatch.startsWith(prefix)) ? longestMatch : (prefix + longestMatch));

        new_line = thePrefixComment + new_line;  // stick the prefix comment back onto the start of the line

        bool forceAnEnter(false);
        
        if (new_line.contains('<'))
        {
            int indexOfLessThan = new_line.indexOf('<');
            int indexOfAnything = new_line.indexOf(strLTAnythingGT);
            forceAnEnter = new_line.endsWith(strLTAnythingGT)
                && indexOfLessThan == indexOfAnything;
            
            new_line = new_line.left(indexOfLessThan);
            if (forceAnEnter && !prefsManager.GetAutomaticEnterOnAnythingTabCompletion())
                new_line += strBracketsSubsidiaryCall;
        }
        ui->lineEditSDInput->setText(new_line);
        if (forceAnEnter)
        {
            if (prefsManager.GetAutomaticEnterOnAnythingTabCompletion())
                on_lineEditSDInput_returnPressed();
            else if (new_line.contains(strBracketsSubsidiaryCall))
            {
                int indexStart = new_line.indexOf(strBracketsSubsidiaryCall) + 1;
//                qDebug() << "Setting subsidiary call at " << indexStart;
                ui->lineEditSDInput->setSelection(indexStart, static_cast<int>(strlen(strBracketsSubsidiaryCall) - 2));
                ui->lineEditSDInput->setFocus();
            }
        }
    }
}


void MainWindow::SDDebug(const QString &str, bool bold) {
    QListWidgetItem *item = new QListWidgetItem(str);
    QFont font(item->font());
    font.setBold(bold);
    font.setFixedPitch(true);
    item->setFont(font);
    ui->listWidgetSDOutput->addItem(item);
    ui->listWidgetSDOutput->scrollToBottom();
}

void MainWindow::on_lineEditSDInput_returnPressed()
{
    QString cmd(ui->lineEditSDInput->text().simplified());  // both trims whitespace and consolidates whitespace
    if (cmd.startsWith("debug "))
    {
        if (cmd == "debug undo")
        {
            SDDebug("------------------", true);
            SDDebug("Undo Command Stack", true);
            for (QString s : sd_redo_stack->command_stack)
            {
                SDDebug(s);
            }
            SDDebug("Redo Command Stack", true);
            for (int i = 0; i < sd_redo_stack->redo_stack.count(); ++i)
            {
                SDDebug(QString("%1").arg(i));
                for (QString s : sd_redo_stack->redo_stack[i])
                {
                    SDDebug(QString("    %1").arg(s));
                }
            }
            SDDebug("------------------", true);
        }
        ui->lineEditSDInput->clear();
    }

    sd_redo_stack->set_doing_user_input();
    submit_lineEditSDInput_contents_to_sd();
    sd_redo_stack->clear_doing_user_input();
}

// submit_lineEditSDInput_contents_to_sd(): the wording sd understands -- numbers, fractions,
//   "boys"/"girls", and many alternative spellings and phrasings of calls
static QString normalizeCallWording(QString cmd)
{
    if (!cmd.compare("quit", Qt::CaseInsensitive))
    {
        cmd = str_abort_this_sequence;
    }

    // handle C1 calls that SD misspells
    cmd = cmd.replace("jay walk","jaywalk");

    // handle quarter, a quarter, one quarter, half, one half, two quarters, three quarters
    // must be in this order, and must be before number substitution.
    cmd = cmd.replace("1 & 1/2","1-1/2");
    cmd = cmd.replace("once and a half","1-1/2");
    cmd = cmd.replace("one and a half","1-1/2");
    cmd = cmd.replace("two and a half","2-1/2");
    cmd = cmd.replace("three and a half","3-1/2");
    cmd = cmd.replace("four and a half","4-1/2");
    cmd = cmd.replace("five and a half","5-1/2");
    cmd = cmd.replace("six and a half","6-1/2");
    cmd = cmd.replace("seven and a half","7-1/2");
    cmd = cmd.replace("eight and a half","8-1/2");

    // new from CSDS PLUS ===================================
    cmd = cmd.replace(" & "," and "); // down here to not disturb 1-1/2 processing
//    cmd = cmd.replace(QRegularExpression("\\(.*\\)"),"").simplified(); // remove parens, trims whitespace (PARENS HANDLED ELSEWHERE NOW)

    // -------------------
    cmd = cmd.replace("four quarters","4/4");
    cmd = cmd.replace("three quarters","3/4").replace("three quarter","3/4");  // always replace the longer thing first!
    cmd = cmd.replace("halfway", "xyzzy123");
    cmd = cmd.replace("two quarters","2/4").replace("one half","1/2").replace("half","1/2");
    cmd = cmd.replace("xyzzy123","halfway");  // protect "halfway" from being changed to "1/2way"
    cmd = cmd.replace("and a quarter more", "AND A QUARTER MORE");  // protect this.  Separate call, must NOT be "1/4"
    cmd = cmd.replace("one quarter", "1/4").replace("a quarter", "1/4").replace("quarter","1/4");
    cmd = cmd.replace("AND A QUARTER MORE", "and a quarter more");  // protect this.  Separate call, must NOT be "1/4"

    // handle 1P2P
    cmd = cmd.replace("one pee two pee","1P2P");

    // handle "third" --> "3rd", for dixie grand
    cmd = cmd.replace("third", "3rd");

    // handle numbers: one -> 1, etc.
    cmd = cmd.replace("eight chain","EIGHT CHAIN"); // sd wants "eight chain 4", not "8 chain 4", so protect it
    cmd = cmd.replace("twosome", "TWOSOME"); // protect "twosome" from two -> 2
    cmd = cmd.replace("one","1").replace("two","2").replace("three","3").replace("four","4");
    cmd = cmd.replace("five","5").replace("six","6").replace("seven","7").replace("eight","8");
    cmd = cmd.replace("EIGHT CHAIN","eight chain"); // sd wants "eight chain 4", not "8 chain 4", so protect it
    cmd = cmd.replace("TWOSOME", "twosome"); // protect "twosome" from two -> 2

    // handle optional words at the beginning

    cmd = cmd.replace("do the centers", "DOTHECENTERS");  // special case "do the centers part of load the boat"
    cmd = cmd.replace(QRegularExpression("^go "),"").replace(QRegularExpression("^do a "),"").replace(QRegularExpression("^do "),"");
    cmd = cmd.replace("DOTHECENTERS", "do the centers");  // special case "do the centers part of load the boat"

    // handle specialized sd spelling of flutter wheel, and specialized wording of reverse flutter wheel
    cmd = cmd.replace("flutterwheel","flutter wheel");
    cmd = cmd.replace("reverse the flutter","reverse flutter wheel");

    // better import from taminations
    cmd = cmd.replace("wheelaround","wheel around");
    cmd = cmd.replace("rollaway","roll away");
    cmd = cmd.replace("crossfold","cross fold");
    cmd = cmd.replace("clover leaf","cloverleaf");
    cmd = cmd.replace("allemande left", "").replace("left allemande", ""); // SD does not understand these

    // better import from Canadians (and Brits (and Aussies (and ...)))!
    cmd = cmd.replace("centres","centers");

    // handle specialized sd wording of first go *, next go *
    cmd = cmd.replace(QRegularExpression("first[a-z ]* go left[a-z ]* next[a-z ]* go right"),"first couple go left, next go right");
    cmd = cmd.replace(QRegularExpression("first[a-z ]* go right[a-z ]* next[a-z ]* go left"),"first couple go right, next go left");
    cmd = cmd.replace(QRegularExpression("first[a-z ]* go left[a-z ]* next[a-z ]* go left"),"first couple go left, next go left");
    cmd = cmd.replace(QRegularExpression("first[a-z ]* go right[a-z ]* next[a-z ]* go right"),"first couple go right, next go right");

    // handle "single circle to an ocean wave" -> "single circle to a wave"
    cmd = cmd.replace("single circle to an ocean wave","single circle to a wave");

    // handle manually-inserted brackets
    cmd = cmd.replace(QRegularExpression("left bracket\\s+"), "[").replace(QRegularExpression("\\s+right bracket"),"]");

    // handle "single hinge" --> "hinge", "single file circulate" --> "circulate", "all 8 circulate" --> "circulate" (quirk of sd)
    cmd = cmd.replace("single hinge", "hinge").replace("single file circulate", "circulate").replace("all 8 circulate", "circulate");

    // handle "men <anything>" and "ladies <anything>", EXCEPT for ladies chain
    if (!cmd.contains("ladies chain") && !cmd.contains("men chain") && !cmd.contains("promenade")) {
        cmd = cmd.replace("men", "boys").replace("ladies", "girls");  // wacky sd!
    }

    // handle "allemande left alamo style" --> "allemande left in the alamo style"
    cmd = cmd.replace("allemande left alamo style", "allemande left in the alamo style");

    // handle "right a left thru" --> "right and left thru"
    cmd = cmd.replace("right a left thru", "right and left thru");

    // handle "separate [go] around <n> [to a line]" --> delete "go"
    cmd = cmd.replace("separate go around", "separate around");

    // handle "dixie style [to a wave|to an ocean wave]" --> "dixie style to a wave"
    cmd = cmd.replace(QRegularExpression("dixie style.*"), "dixie style to a wave");

    return cmd;
}

// submit_lineEditSDInput_contents_to_sd(): brackets around the call that "and roll", "and spread",
//   "explode and", etc. apply to, unless the user already added brackets
static QString bracketCompoundCalls(QString cmd)
{
    // handle the <anything> and roll case
    //   NOTE: don't do anything, if we added manual brackets.  The user is in control in that case.
    if (!cmd.contains("[")) {

        // TODO: might want to make this A-level specific?
        // at A-level, "Pass and Roll" must not be turned into "[Pass] and Roll"
        // at C-level, "Cross Chain and Roll" must not be turned into "[Cross Chain] and Roll"
        if (!cmd.contains("pass and roll") && !cmd.contains("cross chain and roll")) {
            static QRegularExpression andRollCall("(.*) and roll.*");
//            if (cmd.indexOf(andRollCall) != -1) {
//                cmd = "[" + andRollCall.cap(1) + "] and roll";
//            }

            cmd.replace(andRollCall, "[\\1] and roll");
        }

        // explode must be handled *after* roll, because explode binds tightly with the call
        // e.g. EXPLODE AND RIGHT AND LEFT THRU AND ROLL must be translated to:
        //      [explode and [right and left thru]] and roll

        // first, handle both: "explode and <anything> and roll"
        //  by the time we're here, it's already "[explode and <anything>] and roll", because
        //  we've already done the roll processing.
        static QRegularExpression explodeAndRollCall("\\[explode and (.*)\\] and roll");
        static QRegularExpression explodeAndNotRollCall("^explode and (.*)");

        cmd.replace(explodeAndRollCall, "[explode and \\1] and roll");
        cmd.replace(explodeAndNotRollCall, "explode and [\\1]");

        // similar for Transfer and Anything, Clover and Anything, and Cross Clover and Anything
        static QRegularExpression transferAndRollCall("\\[transfer and (.*)\\] and roll");
        static QRegularExpression transferAndNotRollCall("^transfer and (.*)");

        cmd.replace(transferAndRollCall, "[transfer and \\1] and roll");
        cmd.replace(transferAndNotRollCall, "transfer and [\\1]");

        static QRegularExpression cloverAndRollCall("\\[clover and (.*)\\] and roll");
        static QRegularExpression cloverAndNotRollCall("^clover and (.*)");

        cmd.replace(cloverAndRollCall, "[clover and \\1] and roll");
        cmd.replace(cloverAndNotRollCall, "clover and [\\1]");

        static QRegularExpression crossCloverAndRollCall("\\[cross clover and (.*)\\] and roll");
        static QRegularExpression crossCloverAndNotRollCall("^cross clover and (.*)");

        cmd.replace(crossCloverAndRollCall, "[cross clover and \\1] and roll");
        cmd.replace(crossCloverAndNotRollCall, "cross clover and [\\1]");
    }

    // handle <ANYTHING> and spread
    if (!cmd.contains("[")) {
        static QRegularExpression andSpreadCall("(.*) and spread");
//        if (cmd.indexOf(andSpreadCall) != -1) {
//            cmd = "[" + andSpreadCall.cap(1) + "] and spread";
//        }
        cmd.replace(andSpreadCall, "[\\1] and spread");
    }

    return cmd;
}

// submit_lineEditSDInput_contents_to_sd(): undo, "and sweep", "square thru" without a count, and other
//   endings and phrasings
static QString normalizeCallEndings(QString cmd)
{
    // handle "undo [that]" --> "undo last call"
    cmd = cmd.replace("undo that", str_undo_last_call);
    if (cmd == "undo") {
        cmd = str_undo_last_call;
    }

    // handle "peel your top" --> "peel the top"
    cmd = cmd.replace("peel your top", "peel the top");

    // handle "veer (to the) left/right" --> "veer left/right"
    cmd = cmd.replace("veer to the", "veer");

    // handle the <anything> and sweep case
    // FIX: this needs to add center boys, etc, but that messes up the QRegularExpression

    // <ANYTHING> AND SWEEP (A | ONE) QUARTER [MORE]
    static QRegularExpression andSweepPart(" and sweep.*");
    int found = cmd.indexOf(andSweepPart);
    if (found != -1) {
        if (cmd.contains("[")) {
            // if manual brackets added, don't add more of them.
            cmd = cmd.replace(andSweepPart,"") + " and sweep 1/4";
        } else {
            cmd = "[" + cmd.replace(andSweepPart,"") + "] and sweep 1/4";
        }
    }

    cmd.replace("1/2 square thru", "square thru 2"); // must be first for "1/2 square thru"

    cmd.replace("scootback", "scoot back");

    // handle "square thru" -> "square thru 4"
    //  and "heads square thru" --> "heads square thru 4"
    //  and "sides..."
    if (cmd.endsWith("square thru")) {
        cmd.replace("square thru", "square thru 4");
    }

    cmd.replace(", all",""); // e.g. Boys work stable, ALL switch to a diamond

    cmd.replace("1/2 breed thru", "brace thru");
    cmd.replace(" 1 times", ""); // 1 times can always be deleted, as in "Circulate 1 TIMES"

    return cmd;
}

// submit_lineEditSDInput_contents_to_sd(): send a call to sd, and remember it for redo
void MainWindow::submitCallAndRememberForRedo(const QString &cmd)
{
    if (sdthread->do_user_input(cmd))
    {
        int row = ui->tableWidgetCurrentSequence->rowCount() - 1;
        if (row < 0) row = 0;
        if (!cmd.compare(str_undo_last_call, Qt::CaseInsensitive))
        {
            sdthread->do_user_input("refresh");
            sd_redo_stack->did_an_undo();
        }
        else
        {
            sd_redo_stack->add_command(row, cmd);
        }
    }
}

// submit_lineEditSDInput_contents_to_sd(): the first call of a sequence starts it ("heads start",
//   "sides start").  Removes "heads "/"sides " from cmd.
void MainWindow::startSequenceForFirstCall(QString &cmd, int firstCall)
{
    if ((
         (firstCall == 0 && ui->tableWidgetCurrentSequence->rowCount() == 0) ||  // SD Input AND this is the first call being entered
         firstCall == 1     // loading a frame, and this is the first call in the frame
         ) &&
            !cmd.contains("1p2p")) {
        // TODO: something like "HEAD BOYS do X" as the first call will probably fail here...
        if (cmd.startsWith("heads ")) {
//                qDebug() << "ready to call do_user_input in submit_lineEditSDInput_contents_to_sd with: heads start";
            sdthread->do_user_input("heads start");
            cmd.replace("heads ", "");
        } else if (cmd.startsWith("sides")) {
//                qDebug() << "ready to call do_user_input in submit_lineEditSDInput_contents_to_sd with: sides start";
            sdthread->do_user_input("sides start");
            cmd.replace("sides ", "");
        } else if (cmd.startsWith("create ")) {
            sdthread->do_user_input("heads start");
        }
    }
}

void MainWindow::submit_lineEditSDInput_contents_to_sd(QString s, int firstCall) // s defaults to "", firstCall default to 0
{
    // SDCOMMENTS: INPUT SIDE OF COMMENT HANDLING ========================================

//    qDebug() << "submit_lineEditSDInput_contents_to_sd: " << s;
    QString cmd;
    if (s.isEmpty()) {
        // if s was empty, it means "get the input from the SDInput field
        cmd = ui->lineEditSDInput->text().simplified(); // both trims whitespace and consolidates whitespace
    } else {
        // if s was NOT empty, it means "send this comment to SD"
        cmd = s;
    }

    cmd.replace(",","");  // DELETE COMMENTS (TODO: Is this too aggressive?  Are some comments actually required?)

//    qDebug() << "original cmd: " << cmd << ", firstCall = " << firstCall;

    // A trailing '?' or '!' asks SD to list the possible calls; it does not consume the
    // call itself.  Since we clear the input field just below, remember what the user
    // typed so we can put the partial call back afterwards (#1554).  sdtty redisplays
    // the prefix the same way after printing the list.
    QString textTypedByUser = cmd;
    auto restoreInputIfCallListRequest = [this, textTypedByUser](const QString &submitted) {
        if (!submitted.endsWith('?') && !submitted.endsWith('!'))
            return;   // not a call-list request, the call was consumed normally
        QString prefix = textTypedByUser.trimmed();
        if (prefix.endsWith('?') || prefix.endsWith('!'))
            prefix.chop(1);
        ui->lineEditSDInput->setText(prefix.trimmed());
        ui->lineEditSDInput->setFocus();
    };

    ui->lineEditSDInput->clear();

//    // SUFFIX COMMENTS --------------------------
//    // Example:
//    // Square Thru ( this is a suffix comment )

//    static QRegularExpression suffixComment("([/a-zA-Z0-9\\s]+)\\s*[\\(\\{](.*)[\\)\\}]$"); // with capture of the comment (not including the parens/curly braces)
//    // must not match single line comments
//    QRegularExpressionMatch matchSC = suffixComment.match(cmd);
//    if (matchSC.hasMatch()) {
//        QString theSC    = matchSC.captured(2).simplified(); // and trim whitespace
//        QString theCall1 = matchSC.captured(1).simplified(); // and trim whitespace
////        qDebug() << "SUFFIX COMMENT DETECTED: " << cmd << theSC << theCall1;

//        // modify cmd to reverse, and use vertical bars to delimit, that is: suffix-as-prefix comment (with vertical bars)
//        cmd = QString("(|") + theSC + "|) " + theCall1; // reverse to "(|suffix comment|) call" == a type of prefix comment

////        qDebug() << "submit_lineEditSDInput_contents_to_sd SUFFIX COMMENT: " << theSC << theCall1 << cmd;
//    }

//    // PREFIX COMMENTS --------------------------
//    // Example:
//    // ( this is a prefix comment ) Square Thru

//    // BUG: cannot put a comment on the very first line, because it's waiting for HEADS/SIDES START
//    static QRegularExpression prefixComment("^[\\(\\{](.*)[\\)\\}][ ]+(.*)$"); // with capture of the comment (not including the parens/curly braces)
//    QRegularExpressionMatch matchPC = prefixComment.match(cmd);
//    if (matchPC.hasMatch()) {
//        QString thePC   = matchPC.captured(1).simplified(); // and trim whitespace
//        QString theCall = matchPC.captured(2).simplified(); // and trim whitespace
////        qDebug() << "submit_lineEditSDInput_contents_to_sd PREFIX COMMENT: " << thePC << theCall;

//        sdthread->do_user_input("insert a comment"); // insert the comment into the SD stream
//        sdthread->do_user_input(thePC);

//        cmd = theCall;  // and then send the call itself
//    }

//    // TODO:
//    // IDEA: Perhaps SINGLE LINE comments should be encoded as ( SINGLE LINE COMMENT ) nullcall


    QStringList todo = UserInputToSDCommand(cmd); // returns either 1 (call) or 2 items (entire user input, call)
//    qDebug() << "TODO: " << todo;

    if (todo.count() == 2) {
//        sdthread->do_user_input("insert a comment"); // insert the comment into the SD stream
//        sdthread->do_user_input(todo[0]); // first item was the entire thing the user typed, including comments

        cmd = todo[1];  // and then send the call itself
    } else {
        cmd = todo[0];  // possibly cleaned up user input line
    }

    cmd = cmd.toLower();  // JUST THE CALL portion is lower-cased

    if (cmd.startsWith('"') && cmd.endsWith('"')) { // if starts and ends with double quotes, do not do ANY processing, including abbreviations
        cmd.removeFirst().removeLast(); // remove double quotes

        // NOTE: submitted just like a normal call below, but without any of the processing in between.

        // qDebug() << "SUBMIT SPECIAL: " << cmd;
        // NO PROCESSING, BUT ALLOW "Undo"
        submitCallAndRememberForRedo(cmd);
        restoreInputIfCallListRequest(cmd);
        return;
    }

    // Protect "X" from abbreviation expansion, just for the "circle by" case
    cmd = cmd.replace("circle by ", "CBY ").replace("touch by ", "TBY ").replace("x 1/4", "by 1/4").replace("x 1/2", "by 1/2").replace("x 2/4", "by 2/4").replace("x 3/4", "by 3/4").replace("x [", "by [");

    // ***** EXPAND ABBREVIATIONS *****
    cmd = expandAbbreviations(cmd); // TODO: maybe not when read from file, but yes when user input?

    cmd = cmd.replace("by 1/4", "x 1/4").replace("by 1/2", "x 1/2").replace("by 2/4", "x 2/4").replace("by 3/4", "x 3/4").replace("by [", "x [").replace("CBY ", "circle by ").replace("TBY ", "touch by ");

    cmd = normalizeCallWording(cmd);
    cmd = bracketCompoundCalls(cmd);
    cmd = normalizeCallEndings(cmd);

    if (
         ((firstCall == 0 && ui->tableWidgetCurrentSequence->rowCount() == 0) ||  // SD Input AND this is the first call being entered
          firstCall == 1     // loading a frame, and this is the first call in the frame
         ) &&
         (cmd == "from squared set")
       ) {
        // qDebug() << "first call was 'From Squared Set'";
        cmd = "just as they are";
    }

    // SD COMMANDS -------

    // qDebug() << "CMD: " << cmd << firstCall;

    // square your|the set -> square thru 4
    if (cmd == "square the set" || cmd == "square your set"
        || cmd == str_square_your_sets) {
        sdthread->do_user_input(str_abort_this_sequence);
        sdthread->do_user_input("y");
        ui->tableWidgetCurrentSequence->clear(); // clear the current sequence pane
        // sd_redo_stack->initialize(); // init the redo stack
    }
    else if (cmd == "2 couples only") {
        sdthread->do_user_input("two couples only");
        gTwoCouplesOnly = true;
    } else {
//        qDebug() << "ui->tableWidgetCurrentSequence->rowCount(): " << ui->tableWidgetCurrentSequence->rowCount() << "firstCall: " << firstCall;
        startSequenceForFirstCall(cmd, firstCall);
        // qDebug() << "ready to call do_user_input in submit_lineEditSDInput_contents_to_sd with: " << cmd;

        if (todo.count() == 2) {
            // if first call is "HEADS ( foo ) Square Thru"
            // we will do:
            // heads start
            // insert a comment
            // "HEADS ( Foo ) Square Thru"
            // square thru 4
            sdthread->do_user_input("insert a comment"); // insert the comment into the SD stream
            sdthread->do_user_input(todo[0]); // first item was the entire thing the user typed, including comments
        }

        if (cmd.isEmpty()) {
            // nothing to submit, e.g. was a single-line comment like "( NEW SEQUENCE )"
//            qDebug() << "no call here, so returning...";
//            qDebug() << "------------";
            return;
        }

        // qDebug() << "SUBMIT NORMAL: " << cmd;
        submitCallAndRememberForRedo(cmd);

        restoreInputIfCallListRequest(cmd);

//        qDebug() << "------------";
    }
}


void MainWindow::on_lineEditSDInput_textChanged()
{
    bool showCommands = ui->actionShow_Commands->isChecked();
    bool showConcepts = ui->actionShow_Concepts->isChecked();
    
    QString currentText = ui->lineEditSDInput->text().simplified();
    int currentTextLastChar = currentText.length() - 1;

    // check to see if we are in the middle of writing a comment
    static QRegularExpression unfinishedComment("\\([^\\)]*$"); // open paren followed by a bunch of non-closed-parens up to the end of line
    bool containsUnfinishedComment = currentText.contains(unfinishedComment);
    
    if (!containsUnfinishedComment &&
        currentTextLastChar >= 0 &&
        (currentText[currentTextLastChar] == '!' || currentText[currentTextLastChar] == '?')
        )
    {
        // '!' and '?' cause immediate execution, UNLESS they are in a comment
        submit_lineEditSDInput_contents_to_sd();
        ui->lineEditSDInput->setText(currentText.left(currentTextLastChar));
        sdLineEditSDInputLengthWhenAvailableCallsWasBuilt = currentTextLastChar;
        return;
    }
    else
    {
        if (currentTextLastChar < sdLineEditSDInputLengthWhenAvailableCallsWasBuilt)
            sdAvailableCalls.clear();
    }
    
//    qDebug() << "on_lineEditSDInput_textChanged: " << currentText;

    static QRegularExpression prefixComment("^([\\(\\{].*[\\)\\}]\\s*)(.*)$"); // with capture of the comment (INCLUDES the parens/curly braces)
    QRegularExpressionMatch matchPrefixComment = prefixComment.match(currentText);

    QString thePrefixComment;

    if (matchPrefixComment.hasMatch()) {
        thePrefixComment   = matchPrefixComment.captured(1);              // do NOT trim whitespace here
        currentText        = matchPrefixComment.captured(2).simplified(); // and trim whitespace
//        qDebug() << "on_lineEditSDInput_textChanged: NEW currentText: " << currentText;
    }

    QString strippedText = sdthread->sd_strip_leading_selectors(currentText);

    dance_level current_dance_program = get_current_sd_dance_program();
    
    for (int i = 0; i < ui->listWidgetSDOptions->count(); ++i)
    {
        bool show = (currentText.length() == compareEnteredCallToCall(currentText, ui->listWidgetSDOptions->item(i)->text())
                     || strippedText.length() == compareEnteredCallToCall(strippedText, ui->listWidgetSDOptions->item(i)->text()));

        if (show)
        {
            QVariant v = ui->listWidgetSDOptions->item(i)->data(Qt::UserRole);
            int dance_program = v.toInt();
            if (dance_program & kSDCallTypeConcepts)
            {
                if (!showConcepts)
                    show = false;
            }
            else if (dance_program & kSDCallTypeCommands)
            {
                bool inAvailableCalls = false;
                if (sdAvailableCalls.length() > 0)
                {
                    static QRegularExpression regexpReplaceableParts("<.*?>");
                    QString callName = ui->listWidgetSDOptions->item(i)->text();
                    QStringList callParts(callName.split(regexpReplaceableParts, Qt::SkipEmptyParts));
                    
                    for (auto call : sdAvailableCalls)
                    {
                        bool containsAllParts = true;
                        for (auto callPart : callParts)
                        {
                            if (!call.call_name.contains(callPart, Qt::CaseInsensitive))
                            {
                                containsAllParts = false;
                            }
                        }
                        if (containsAllParts)
                            inAvailableCalls = true;
                    }
                }
                if (!inAvailableCalls)
                    show = false;
                if (!showCommands)
                    show = false;
            }
            else if (dance_program > current_dance_program)
            {
                show = false;
            }
        }
        ui->listWidgetSDOptions->setRowHidden(i, !show);
    }

}
