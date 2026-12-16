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
// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "utility.h"
#include "addcommentdialog.h"
#include "newdancedialog.h"
#include <QGraphicsItemGroup>
#include <QGraphicsTextItem>
#include <QCoreApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QClipboard>
#include <QtSvg/QSvgGenerator>
#include "common.h"
#include "danceprograms.h"
#include "../sdlib/database.h"
#include "sdformationutils.h"
#include <algorithm>  // for random_shuffle

#include "mainwindow_sd_internal.h"

// The SD tab is spread over the mainwindow_sd*.cpp files; their shared constants are in
//   mainwindow_sd_internal.h, and the state they share is defined here.

int initialTableWidgetCurrentSequenceDefaultSectionSize = -1;
QStringList initialDancerLocations;
bool gTwoCouplesOnly = false;
QHash<dance_level, QString> sdLevelEnumsToStrings;

// The level name we hand to sd on its command line, which is NOT always the
// name we show the user. SquareDesk's Dance Program > Mainstream means the
// 2026 Callerlab mainstream program, which sd calls "mainstream26" (l_xyz),
// and > Plus means "plus26" (l_pqr). See issue #1713. sd's parse_level()
// keys off the leading letter and a trailing '6', and rejects names with
// hyphens or spaces in them.
static QHash<dance_level, QString> sdLevelEnumsToSDArgs;


void MainWindow::initialize_internal_sd_tab()
{
    sd_redo_stack->initialize();
    
    if (nullptr != shortcutSDTabUndo)
        delete shortcutSDTabUndo;
    shortcutSDTabUndo = new QShortcut(ui->SDtab);
    connect(shortcutSDTabUndo, SIGNAL(activated()), this, SLOT(undo_last_sd_action()));
    shortcutSDTabUndo->setKey(QKeySequence::Undo);

    if (nullptr != shortcutSDTabRedo)
        delete shortcutSDTabRedo;
    shortcutSDTabRedo = new QShortcut(ui->SDtab);
    connect(shortcutSDTabRedo, SIGNAL(activated()), this, SLOT(redo_last_sd_action()));
    shortcutSDTabRedo->setKey(QKeySequence::Redo);

   if (nullptr != shortcutSDCurrentSequenceSelectAll)
        delete shortcutSDCurrentSequenceSelectAll;
    shortcutSDCurrentSequenceSelectAll = new QShortcut(ui->tableWidgetCurrentSequence);
    connect(shortcutSDCurrentSequenceSelectAll, SIGNAL(activated()), this, SLOT(select_all_sd_current_sequence()));
    shortcutSDCurrentSequenceSelectAll->setKey(QKeySequence::SelectAll);

   if (nullptr != shortcutSDCurrentSequenceCopy)
        delete shortcutSDCurrentSequenceCopy;
    shortcutSDCurrentSequenceCopy = new QShortcut(ui->tableWidgetCurrentSequence);
    connect(shortcutSDCurrentSequenceCopy, SIGNAL(activated()), this, SLOT(copy_selection_from_tableWidgetCurrentSequence()));
    shortcutSDCurrentSequenceCopy->setKey(QKeySequence::Copy);
    

    ui->lineEditSDInput->setMainWindow(this);

    sdOutput->clearPendingResolve();
    static QAction *danceProgramActionsStatic[] = {
        ui->actionSDDanceProgramMainstream,
        ui->actionSDDanceProgramPlus,
        ui->actionSDDanceProgramA1,
        ui->actionSDDanceProgramA2,
        ui->actionSDDanceProgramC1,
        ui->actionSDDanceProgramC2,
        ui->actionSDDanceProgramC3A,
        ui->actionSDDanceProgramC3,
        ui->actionSDDanceProgramC3x,
        ui->actionSDDanceProgramC4,
        ui->actionSDDanceProgramC4x,
        nullptr
    };
 
    danceProgramActions = new QAction *[sizeof(danceProgramActionsStatic) / sizeof(*danceProgramActionsStatic)];

    sdActionGroupDanceProgram = new QActionGroup(this);  // checker styles
    sdActionGroupDanceProgram->setExclusive(true);

    for (int i = 0; danceProgramActionsStatic[i]; ++i)
    {
        danceProgramActions[i] = danceProgramActionsStatic[i];
        QAction *action = danceProgramActions[i];
        sdActionGroupDanceProgram->addAction(action);
    }


    // NOTE: Mainstream and Plus are the 2026 Callerlab programs, l_xyz and
    //   l_pqr. We do not carry sd's older l_mainstream/l_plus definitions:
    //   going forward, "Mainstream" means mainstream26 and "Plus" means
    //   plus26, to Callerlab and to SquareDesk both. See issue #1713.
    sdLevelEnumsToStrings[l_xyz] = "Mainstream";
    sdLevelEnumsToStrings[l_pqr] = "Plus";
    sdLevelEnumsToStrings[l_a1] = "A1";
    sdLevelEnumsToStrings[l_a2] = "A2";
    sdLevelEnumsToStrings[l_c1] = "C1";
    sdLevelEnumsToStrings[l_c2] = "C2";
    sdLevelEnumsToStrings[l_c3a] = "C3a";
    sdLevelEnumsToStrings[l_c3] = "C3";
    sdLevelEnumsToStrings[l_c3x] = "C3x";
    sdLevelEnumsToStrings[l_c4a] = "C4a";
    sdLevelEnumsToStrings[l_c4] = "C4";
    sdLevelEnumsToStrings[l_c4x] = "C4x";
    sdLevelEnumsToStrings[l_dontshow] = "Dontshow";
    sdLevelEnumsToStrings[l_nonexistent_concept] = "Nonexistent_concept";

    // What we actually pass to sd on its command line. Identical to the
    // display name everywhere except Mainstream and Plus, where sd needs the
    // 2026 program names. See issue #1713.
    sdLevelEnumsToSDArgs = sdLevelEnumsToStrings;
    sdLevelEnumsToSDArgs[l_xyz] = "mainstream26";
    sdLevelEnumsToSDArgs[l_pqr] = "plus26";


    
    ui->listWidgetSDOutput->setIconSize(QSize(128,128));

    initialize_scene(sd_animation_scene, sd_animation_people, graphicsTextItemSDStatusBarText_animated,
                     graphicsTextItemSDLeftGroupText_animated, graphicsTextItemSDTopGroupText_animated);
    initialize_scene(sd_fixed_scene, sd_fixed_people, graphicsTextItemSDStatusBarText_fixed,
                     graphicsTextItemSDLeftGroupText_fixed, graphicsTextItemSDTopGroupText_fixed);
    ui->graphicsViewSDFormation->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    ui->graphicsViewSDFormation->setScene(&sd_animation_scene);

    initialDancerLocations.append("");
    initialDancerLocations.append("  .    3GV   3BV    .");
    initialDancerLocations.append("");
    initialDancerLocations.append(" 4B>    .     .    2G<");
    initialDancerLocations.append("");
    initialDancerLocations.append(" 4G>    .     .    2B<");
    initialDancerLocations.append("");
    initialDancerLocations.append("  .    1B^   1G^    .");
    reset_sd_dancer_locations();
    sd_animation_t_value = 1.0;

    QStringList tableHeader;
    tableHeader << "call" << "result";
    ui->tableWidgetCurrentSequence->setHorizontalHeaderLabels(tableHeader);
    ui->tableWidgetCurrentSequence->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft);
    ui->tableWidgetCurrentSequence->horizontalHeader()->setVisible(false);
    ui->tableWidgetCurrentSequence->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    ui->tableWidgetCurrentSequence->setColumnWidth(1, static_cast<int>(currentSequenceIconSize) + 8);
    QHeaderView *verticalHeader = ui->tableWidgetCurrentSequence->verticalHeader();
    verticalHeader->setSectionResizeMode(QHeaderView::Fixed);
    initialTableWidgetCurrentSequenceDefaultSectionSize =
        verticalHeader->defaultSectionSize();
    verticalHeader->setDefaultSectionSize(static_cast<int>(currentSequenceIconSize));

    verticalHeader->setVisible(false); // turn off row numbers in the current sequence pane
    const QString gridStyle = "QTableWidget { gridline-color: #000000; color: #000000; font-size: 18pt;}";
//    const QString gridStyle = "QTableWidget { font-family: \"Courier New\"; gridline-color: #000000; }";  // how to change font
    ui->tableWidgetCurrentSequence->setStyleSheet(gridStyle);
}

dance_level MainWindow::get_current_sd_dance_program()
{
    dance_level current_dance_program = static_cast<dance_level>(INT_MAX);

    if (ui->actionSDDanceProgramMainstream->isChecked())
    {
        current_dance_program = l_xyz;   // mainstream26 (#1713)
    }
    if (ui->actionSDDanceProgramPlus->isChecked())
    {
        current_dance_program = l_pqr;   // plus26 (#1713)
    }
    if (ui->actionSDDanceProgramA1->isChecked())
    {
        current_dance_program = l_a1;
    }
    if (ui->actionSDDanceProgramA2->isChecked())
    {
        current_dance_program = l_a2;
    }
    if (ui->actionSDDanceProgramC1->isChecked())
    {
        current_dance_program = l_c1;
    }
    if (ui->actionSDDanceProgramC2->isChecked())
    {
        current_dance_program = l_c2;
    }
    if (ui->actionSDDanceProgramC3A->isChecked())
    {
        current_dance_program = l_c3a;
    }
    if (ui->actionSDDanceProgramC3->isChecked())
    {
        current_dance_program = l_c3;
    }
    if (ui->actionSDDanceProgramC3x->isChecked())
    {
        current_dance_program = l_c3x;
    }
    if (ui->actionSDDanceProgramC4->isChecked())
    {
        current_dance_program = l_c4;
    }
    if (ui->actionSDDanceProgramC4x->isChecked())
    {
        current_dance_program = l_c4x;
    }
    return current_dance_program;
}

void MainWindow::startSDThread(dance_level dance_program) {
    // Initializers for these should probably be up in the constructor
    // NOTE: sdLevelEnumsToSDArgs, not ...ToStrings -- this string becomes sd's
    //   command-line level argument, and Mainstream/Plus map to the 2026
    //   program names there. See issue #1713.
    sdthread = new SDThread(this, dance_program, sdLevelEnumsToSDArgs[dance_program]);
    sdthread->start();
    sdthread->unlock();
}

void MainWindow::restartSDThread(dance_level dance_program)
{
    if (sdthread)
    {
        // ~SDThread does a cooperative shutdown of the SD engine and waits for
        // the thread to actually finish before destroying its mutexes (#1649).
        delete sdthread;
        sdthread = nullptr; // NULL;
    }
    startSDThread(dance_program);
    reset_sd_dancer_locations();
    
}

void MainWindow::setCurrentSDDanceProgram(dance_level dance_program)
{
    ui->listWidgetSDOutput->clear();  // we're restarting the engine, so clear the SDOutput window
    restartSDThread(dance_program);

//    for (int i = 0; actions[i]; ++i)
//    {
//        bool checked = (i == (int)(dance_program));
//        actions[i]->setChecked(checked);
//    }

    // set string for keyboard level in UI
    currentSDKeyboardLevel = "UNK";
    switch (dance_program) {
        case l_xyz:  currentSDKeyboardLevel = "Mainstream"; break;  // mainstream26 (#1713)
        case l_pqr:  currentSDKeyboardLevel = "Plus"; break;        // plus26 (#1713)
        case l_a1:   currentSDKeyboardLevel = "A1"; break;
        case l_a2:   currentSDKeyboardLevel = "A2"; break;
        case l_c1:   currentSDKeyboardLevel = "C1"; break;
        case l_c2:   currentSDKeyboardLevel = "C2"; break;
        case l_c3a:  currentSDKeyboardLevel = "C3a"; break;
        case l_c3:   currentSDKeyboardLevel = "C3"; break;
        case l_c3x:  currentSDKeyboardLevel = "C3x"; break;
        case l_c4a:  currentSDKeyboardLevel = "C4a"; break;
        case l_c4:   currentSDKeyboardLevel = "C4"; break;
        case l_c4x:  currentSDKeyboardLevel = "C4x"; break;
        default: break;
    }

    prefsManager.SetSDLevel(currentSDKeyboardLevel); // persist the selected dance level

//    ui->tabWidget_2->setTabText(1, QString("Current Sequence: ") + currentSDKeyboardLevel); // Current {Level} Sequence

    microphoneStatusUpdate(); // update the level designator

    on_lineEditSDInput_textChanged();
}



void MainWindow::on_actionSDDanceProgramMainstream_triggered()
{
    setCurrentSDDanceProgram(l_xyz);   // mainstream26 (#1713)
}
void MainWindow::on_actionSDDanceProgramPlus_triggered()
{
    setCurrentSDDanceProgram(l_pqr);   // plus26 (#1713)
}
void MainWindow::on_actionSDDanceProgramA1_triggered()
{
    setCurrentSDDanceProgram(l_a1);
}
void MainWindow::on_actionSDDanceProgramA2_triggered()
{
    setCurrentSDDanceProgram(l_a2);
}
void MainWindow::on_actionSDDanceProgramC1_triggered()
{
    setCurrentSDDanceProgram(l_c1);
}
void MainWindow::on_actionSDDanceProgramC2_triggered()
{
    setCurrentSDDanceProgram(l_c2);
}
void MainWindow::on_actionSDDanceProgramC3A_triggered()
{
    setCurrentSDDanceProgram(l_c3a);
}
void MainWindow::on_actionSDDanceProgramC3_triggered()
{
    setCurrentSDDanceProgram(l_c3);
}
void MainWindow::on_actionSDDanceProgramC3x_triggered()
{
    setCurrentSDDanceProgram(l_c3x);
}
void MainWindow::on_actionSDDanceProgramC4_triggered()
{
    setCurrentSDDanceProgram(l_c4);
}
void MainWindow::on_actionSDDanceProgramC4x_triggered()
{
    setCurrentSDDanceProgram(l_c4x);
}

void MainWindow::on_actionShow_Concepts_triggered()
{
    on_lineEditSDInput_textChanged();
}

void MainWindow::on_actionShow_Commands_triggered()
{
    on_lineEditSDInput_textChanged();
}

void MainWindow::on_actionFormation_Thumbnails_triggered()
{
    set_current_sequence_icons_visible(ui->actionFormation_Thumbnails->isChecked());
}

void MainWindow::on_actionSD_Output_triggered()
{
//    ui->tabWidget_2->setTabVisible(0, ui->actionSD_Output->isChecked()); // 0 = SD Output tab
    ui->listWidgetSDOutput->setVisible(ui->actionSD_Output->isChecked());
}

void MainWindow::on_actionSDSquareYourSets_triggered() {
    restartSDThread(get_current_sd_dance_program());

    if (nullptr == sdthread) // NULL == sdthread)
    {
        qDebug() << "Something has gone wrong, sdthread is null!";
        restartSDThread(get_current_sd_dance_program());
    }

    ui->listWidgetSDOutput->clear();  // squaring up, so clear the SDOutput window, too.
    //  this allows us to scan for "(no matches)"
    ui->lineEditSDInput->clear();
    ui->lineEditSDInput->setFocus();  // set focus to the input line
}

void MainWindow::on_actionSDHeadsStart_triggered()
{
    on_actionSDSquareYourSets_triggered();
    QStringList list(QString("heads start"));
    sdthread->resetAndExecute(list);

    ui->lineEditSDInput->setFocus();  // set focus to the input line
}

void MainWindow::on_actionSDHeadsSquareThru_triggered() {
    on_actionSDSquareYourSets_triggered();
    QStringList list(QString("heads start"));
    list.append(QString("square thru 4"));  // don't need to repeat "heads" here
    sdthread->resetAndExecute(list);
}

void MainWindow::on_actionSDHeads1p2p_triggered()
{
    on_actionSDSquareYourSets_triggered();
    QStringList list(QString("heads 1p2p"));
    sdthread->resetAndExecute(list);

    ui->lineEditSDInput->setFocus();  // set focus to the input line
}

void MainWindow::dancerNameChanged() {  // when text in any dancerName field changes
    // If any key is pressed AND we are in Names mode, update the names in the dancer icons
    if (ui->actionNames->isChecked()) {
        setSDCoupleNumberingScheme("Names");  // update dancer names in diagram
        on_sd_update_status_bar(sdLastFormationName); // update everything in the diagram
    }
}

// true if one of the 8 dancer name fields (boy1..girl4) has the focus
bool MainWindow::sdDancerNameFieldHasFocus() const
{
    for (const QLineEdit *field : {ui->boy1, ui->boy2, ui->boy3, ui->boy4, ui->girl1, ui->girl2, ui->girl3, ui->girl4}) {
        if (field->hasFocus()) {
            return true;
        }
    }
    return false;
}

// true if key, pressed on the SD tab, goes to handleSDFunctionKey(): F1-F12 always, and G and B
//   (rate the sequence GOOD/BAD) unless they are typed into a text field
bool MainWindow::sdKeyIsFunctionKey(int key) const
{
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12) {
        return true;
    }
    const bool typingText = ui->lineEditSDInput->hasFocus() || ui->sdCurrentSequenceTitle->hasFocus()
                            || sdDancerNameFieldHasFocus();
    return !typingText && (key == Qt::Key_G || key == Qt::Key_B);
}

// take care of F1 - F12 and UP/DOWN/LEFT/RIGHT and combinations when SD tab is showing ------------------------
//  NOTE: LEFT/RIGHT are already translated to F11/F12 by the time we get here
// Asks why a sequence was marked BAD; the answer is the reason code for sequenceUsed.csv.
//   Cancel (or Escape) records "NA", so rating stays a single keypress for those who don't care.
QString MainWindow::askBadSequenceReason()
{
    QStringList items;
    const auto reasons = DancePaths::badReasons();
    for (const auto &r : reasons) {
        items << r.second;
    }
    bool ok = false;
    const QString chosen = QInputDialog::getItem(this, tr("Sequence Marked BAD"), tr("Why was it bad?"),
                                                 items, 0, true, &ok);  // editable: a free-text reason is fine too
    if (!ok) {
        return QStringLiteral("NA");
    }
    for (const auto &r : reasons) {
        if (r.second == chosen) {
            return r.first;
        }
    }
    return chosen;  // free text (sequencesUsedLine() keeps commas out of it)
}

bool MainWindow::handleSDFunctionKey(QKeyCombination keyCombo, QString text) {
    Q_UNUSED(text)

    int  key = keyCombo.key();
    int  modifiers = keyCombo.keyboardModifiers();
    bool shiftDown   = modifiers & Qt::ShiftModifier;       // true iff SHIFT was down when key was pressed
    bool commandDown = modifiers & Qt::ControlModifier;     // true iff CMD (MacOS) or CTRL (others) was down when key was pressed

    const int kUNRATED = DancePaths::Unrated;
    const int kGOOD = DancePaths::Good;
    const int kBAD = DancePaths::Bad;

    if (inPreferencesDialog || !trapKeypresses || (prefDialog != nullptr)) {
        return false;
    }

    int centralIndex = frameVisible.indexOf("central");
    int newIndex;

    QString pathToSequenceUsedFile = DancePaths::sequencesUsedPath(musicRootPath, currentDanceName);
    QFile currentFile(pathToSequenceUsedFile);
    // QFileInfo info(pathToSequenceUsedFile);

    bool inSDEditMode = ui->lineEditSDInput->isVisible(); // if we're in UNLOCK/EDIT mode,
                                                          //   ignore all keys except UP/DOWN (moves Current Sequence selection up/down)

    if (inSDEditMode && key != Qt::Key_Up && key != Qt::Key_Down) {
        return(true);
    }

    if (shiftDown) {
        // SHIFT-something
        switch (key) {
            case Qt::Key_Up:
                break;
            case Qt::Key_Down:
                break;
            case Qt::Key_F1:
            case Qt::Key_F2:
            case Qt::Key_F3:
            case Qt::Key_F4:
                break;
            case Qt::Key_F10:
                break;
            case Qt::Key_Left:   // SHIFT-LEFT = SHIFT-F11: go to the previous frame
            case Qt::Key_F11:
                newIndex = fmax(centralIndex - 1, 0);
                frameVisible[centralIndex] = "sidebar";
                frameVisible[newIndex] = "central";
                refreshSDframes(); // load 3 sidebar and 1 central frame, update labels, update context menu for Save button
                break;
            case Qt::Key_Right:  // SHIFT-RIGHT = SHIFT-F12: go to the next frame
            case Qt::Key_F12:
                newIndex = fmin(centralIndex + 1, 3);
                frameVisible[centralIndex] = "sidebar";
                frameVisible[newIndex] = "central";
                refreshSDframes(); // load 3 sidebar and 1 central frame, update labels, update context menu for Save button
                break;
            default:
                break;
        }
    } else if (commandDown) {
        // CMD-something (MacOS) or CTRL-something (others)
        switch (key) {
        case Qt::Key_Left:  break;
        case Qt::Key_Right: break;
        case Qt::Key_Up:    break;
        case Qt::Key_Down:  break;
        case Qt::Key_F1:
        case Qt::Key_F2:
        case Qt::Key_F3:
        case Qt::Key_F4:    break;
        case Qt::Key_F10:   break;
        case Qt::Key_F11:
            // CMD-F11 = go to sequence 1 in current frame
            frameCurSeq[centralIndex] = 1;
            SDSetCurrentSeqs(1); // persist the new Current Sequence numbers
            refreshSDframes();  // load 3 sidebar and 1 central frame, update labels, update context menu for Save button
            break;
        case Qt::Key_F12:
            // go to last sequence in current frame
            frameCurSeq[centralIndex] = frameMaxSeq[centralIndex];
            SDSetCurrentSeqs(2); // persist the new Current Sequence numbers
            refreshSDframes();  // load 3 sidebar and 1 central frame, update labels, update context menu for Save button
            break;
        default: break;
        }
    } else {
        // key with no relevant modifiers
        switch (key) {
        case Qt::Key_Left:  break;
        case Qt::Key_Right: break;
        case Qt::Key_Up:    break;
        case Qt::Key_Down:  break;
        case Qt::Key_F1:
        case Qt::Key_F2:
        case Qt::Key_F3:
        case Qt::Key_F4:
            // F1, F2, F3, F4 means go to a specific frame
            frameVisible[centralIndex] = "sidebar";
            frameVisible[key - Qt::Key_F1] = "central";
            refreshSDframes(); // load 3 sidebar and 1 central frame, update labels, update context menu for Save button
            break;

        case Qt::Key_F10:   break;

        case Qt::Key_F11:
            // Decrement sequence number in current frame
            // only do something if we are NOT looking at the first sequence in the current frame
            if (frameCurSeq[centralIndex] > 1) {
                frameCurSeq[centralIndex] = (int)(fmax(1, frameCurSeq[centralIndex] - 1)); // decrease, but not below ONE
                SDSetCurrentSeqs(3); // persist the new Current Sequence numbers
                refreshSDframes(); // load 3 sidebar and 1 central frame, update labels, update context menu for Save button
            }
            break;

        case Qt::Key_B:
        case Qt::Key_G:
            // Mark current sequence as "used", either "BAD" or "GOOD"
            // B will clear B to nothing, G will clear G to nothing. B will clear G to B, G will clear B to G.

//            if (true ||    // FOR NOW, TURNING OFF AUTO_GOTO_NEXT
//                sequenceStatus.contains(currentSequenceRecordNumberi))
            {

                int currentRating = (sequenceStatus.contains(currentSequenceRecordNumberi) ? sequenceStatus[currentSequenceRecordNumberi] : kUNRATED);
                int keyRating = (key == Qt::Key_B ? kBAD : kGOOD);

                if ( ((currentRating == kBAD) && (keyRating == kBAD)) ||            // rated bad, press B, and B is cleared
                     ((currentRating == kGOOD) && (keyRating == kGOOD)) ) {         // rated good, press G, and G is cleared
                    // clear to nothing, DO NOT GO TO NEXT SEQUENCE
                    sequenceStatus[currentSequenceRecordNumberi] = kUNRATED;
                } else if (keyRating == kBAD) {
                    // B keypress goes to B (G and unrated both go to B)
                    sequenceStatus[currentSequenceRecordNumberi] = kBAD;
                } else if (keyRating == kGOOD) {
                    // G keypress goes to G (B and unrated both go to G)
                    sequenceStatus[currentSequenceRecordNumberi] = kGOOD;
                }

                if (currentFile.open(QFile::WriteOnly | QFile::Append | QFile::ExistingOnly)) {
                    QTextStream out(&currentFile);

                    QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
                    if (sequenceStatus[currentSequenceRecordNumberi] == kBAD) {
                        // MARK SEQUENCE AS BAD/USED, THEN MOVE TO NEXT SEQUENCE (equiv to CSDS Ctrl-P)
                        //  Note: marking a sequence as BAD will override the GOOD flag that might have been set earlier.
                        //        The LAST indicator in the sequenceUsed file will be the latest one.
                        out << DancePaths::sequencesUsedLine(now, currentSequenceAuthor, currentSequenceRecordNumber,
                                                             DancePaths::Bad, askBadSequenceReason());
                    } else if (sequenceStatus[currentSequenceRecordNumberi] == kGOOD) {
                        // MARK SEQUENCE AS GOOD/USED, THEN MOVE TO NEXT SEQUENCE  (equiv to CSDS U)
                        //  Note: marking a sequence as GOOD will override the BAD flag that might have been set earlier.
                        //        The LAST indicator in the sequenceUsed file will be the latest one.
                        out << DancePaths::sequencesUsedLine(now, currentSequenceAuthor, currentSequenceRecordNumber, DancePaths::Good, "NA");
                    } else {
                        // MARK SEQUENCE AS UNRATED
                        out << DancePaths::sequencesUsedLine(now, currentSequenceAuthor, currentSequenceRecordNumber, DancePaths::Unrated, "NA");
                    }

                    currentFile.close();
                }

                refreshSDframes(); // need to update the title, GOOD/BAD might change or go away

//                break;  // NOTE: break out of the switch, DO NOT MOVE TO NEXT SEQUENCE via fallthrough!
                // Let's try the old way again: do NOT break out of the switch, and DO MOVE TO THE NEXT SEQUENCE via fallthrough

            }

            [[fallthrough]];

        case Qt::Key_F12:
            // increment sequence number in current frame
            // only do something if we are NOT looking at the last sequence in the current frame
            if (frameCurSeq[centralIndex] < frameMaxSeq[centralIndex]) {
                frameCurSeq[centralIndex] = (int)(fmin(frameMaxSeq[centralIndex], frameCurSeq[centralIndex] + 1)); // increase, but not above how many we have
                SDSetCurrentSeqs(4); // persist the new Current Sequence numbers
                refreshSDframes(); // load 3 sidebar and 1 central frame, update labels, update context menu for Save button
            }
            // (loading the next sequence selects its first call: see selectFirstItemOnLoad in loadFrame())
            break;

        default: break;
        }
    }

    return(true);
}

// =================================
// ----------------------------------------------------------------------
void MainWindow::on_actionShow_group_station_toggled(bool showGroupStation)
{
    //    Q_UNUSED(showGroupStation)
    ui->actionShow_group_station->setChecked(showGroupStation); // when called from constructor
    prefsManager.Setenablegroupstation(showGroupStation);  // persistent menu item
    on_sd_update_status_bar(sdLastFormationName);  // refresh SD graphical display
}

void MainWindow::on_actionShow_order_sequence_toggled(bool showOrderSequence)
{
    //    Q_UNUSED(showOrderSequence)
    ui->actionShow_order_sequence->setChecked(showOrderSequence); // when called from constructor
    prefsManager.Setenableordersequence(showOrderSequence);  // persistent menu item
    on_sd_update_status_bar(sdLastFormationName);  // refresh SD graphical display
}
