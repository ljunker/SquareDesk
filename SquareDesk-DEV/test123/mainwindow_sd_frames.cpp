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

// MainWindow, SD tab: frames -- the sequence files shown around the current sequence,
//   editing them, and moving sequences between them.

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



void MainWindow::on_actionShow_Frames_triggered()
{
    bool vis = ui->actionShow_Frames->isChecked();
    ui->labelEasy->setVisible(vis);
    ui->labelMedium->setVisible(vis);
    ui->labelHard->setVisible(vis);
    ui->listEasy->setVisible(vis);
    ui->listMedium->setVisible(vis);
    ui->listHard->setVisible(vis);
}

void MainWindow::refreshSDframes() {
    // refreshSDframes ---------

//    qDebug() << "refreshSDframes frameName: " << frameName;
//    qDebug() << "refreshSDframes frameVisible: " << frameVisible;
//    qDebug() << "refreshSDframes frameCurSeq: " << frameCurSeq;
//    qDebug() << "refreshSDframes frameMaxSeq: " << frameMaxSeq;

    int whichSidebar = 0;

    QString FColor = "#0433ff"; // BLUE for non-dark mode

    FColor = "#6493ff";

//    QString frameTitleString("<html><head/><body><p><span style=\"font-weight:700; color:#0433ff;\">F%1</span><span style=\"font-weight:700;\"> %2%5 [%06%3/%4]</span></p></body></html>"); // %06 is intentional, do not use just %6
    QString frameTitleString("<html><head/><body><p><span style=\"font-weight:700; color:%7;\">F%1</span><span style=\"font-weight:700;\"> %2%5 [%06%3/%4] : %8</span></p></body></html>"); // %06 is intentional, do not use just %6
    QString editingInProgressIndicator = (newSequenceInProgress || editSequenceInProgress ? "*" : "");

    if (frameTotalCalls.length() != frameFiles.length()) {
        frameTotalCalls.resize(frameFiles.length());  // just in case we get here before a dance has been loaded
    }

    for (int i = 0; i < frameFiles.length(); i++) {
        frameTotalCalls[i] = SDCountCallsInFrame(i); // total calls in this frame, e.g. "F1 Easy [17/20] : 144"

//        qDebug() << "frameFile: " << frameFiles[i] << ", frameVisible: " << frameVisible[i];
        if (frameVisible[i] == "sidebar") {
            whichSidebar += 1;
            switch (whichSidebar) {
                case 1:
                    ui->labelEasy->setText(frameTitleString.arg(i+1).arg(frameFiles[i]).arg(frameCurSeq[i]).arg(frameMaxSeq[i]).arg("").arg("").arg(FColor).arg(frameTotalCalls[i]));
                    loadFrame(i, frameFiles[i], fmin(frameCurSeq[i], frameMaxSeq[i]), ui->listEasy);
                    break;
                case 2:
                    ui->labelMedium->setText(frameTitleString.arg(i+1).arg(frameFiles[i]).arg(frameCurSeq[i]).arg(frameMaxSeq[i]).arg("").arg("").arg(FColor).arg(frameTotalCalls[i]));
                    loadFrame(i, frameFiles[i], fmin(frameCurSeq[i], frameMaxSeq[i]), ui->listMedium);
                    break;
                case 3:
                    ui->labelHard->setText(frameTitleString.arg(i+1).arg(frameFiles[i]).arg(frameCurSeq[i]).arg(frameMaxSeq[i]).arg("").arg("").arg(FColor).arg(frameTotalCalls[i]));
                    loadFrame(i, frameFiles[i], fmin(frameCurSeq[i], frameMaxSeq[i]), ui->listHard);
                    break;
                default: break; // by design, only the first 3 sidebar frames found are loaded (FIX)
            }

        } else if (frameVisible[i] == "central") {
//            qDebug() << "Loading CENTRAL frame...";
            loadFrame(i, frameFiles[i], frameCurSeq[i], NULL); // NULL means "use the Central widget, which is a table"; also sets the currentSequenceRecordNumber

//            qDebug() << "***** sequenceStatus: " << sequenceStatus;

            int thisSequenceNumber = currentSequenceRecordNumberi;
            int thisSequenceStatus = (sequenceStatus.contains(thisSequenceNumber) ? sequenceStatus[thisSequenceNumber] : 0); // 0 = not rated, 1 = good, else bad and # = reason code

//            qDebug() << "thisSequenceNumber/Status: " << thisSequenceNumber << thisSequenceStatus;

            QString statusString = "";
            switch (thisSequenceStatus) {
                case 0:  statusString = "";                                                              break;  // no string (not evaluated yet)
                case 1:  statusString = "<span style=\"font-weight:700; color:#008000;\">GOOD: </span>"; break;  // dark green
                default: statusString = "<span style=\"font-weight:700; color:#C00000;\">BAD: </span>";  break;  // red
            }
                QString html1 = frameTitleString.arg(i+1).arg(frameFiles[i]).arg(frameCurSeq[i]).arg(frameMaxSeq[i]).arg(editingInProgressIndicator).arg(statusString).arg(FColor).arg(frameTotalCalls[i]);
            currentFrameNumber = i;
            currentFrameTextName = frameFiles[i]; // save just the name of the frame
            currentFrameHTMLName = html1;         // save fancy string

//            if ( ui->pushButtonSDMove->menu() != nullptr ) {
//                ui->pushButtonSDMove->menu()->actions()[0]->setText(QString("Save Current Sequence to ") + currentFrameTextName);       // first one in the list is Save to Current (item 0)
//                ui->pushButtonSDMove->menu()->actions()[1]->setText(QString("Delete Current Sequence from ") + currentFrameTextName);   // second one in the list is Delete from Current (item 1)
//            }

//            ui->labelWorkshop->setText(html1);          // use fancy string
            ui->label_CurrentSequence->setText(html1);  // use fancy string

//            loadFrame(i, frameFiles[i], frameCurSeq[i], NULL); // NULL means "use the Central widget, which is a table"
//            ui->tableWidgetCurrentSequence->selectRow(1);  // When we use F11 or F12 and refresh the frames, affecting the Current Sequence frame, select the first row (TODO: always, or just Dance Arranger mode?)
        }
    }
}

// TODO: If we ask to load a frame, and that frame is already loaded, just return...fixes the F12 F12 F12 visual noise problem.

// loads a specified frame from a file in <musicDir>/sd/ into a listWidget (if not NULL), else into the tableSequence widget
void MainWindow::loadFrame(int i, QString filename, int seqNum, QListWidget *list) {
    // qDebug() << "----- loadFrame: " << i << filename << seqNum;

    QStringList callList;

    if (list != nullptr) {
        list->clear();  // clear out the current contents
    }

    // NOTE: THIS IS WHERE THE FILENAME STRUCTURE IS DEFINED:
//    QFile theFile((musicRootPath + "/sd/frames/" + frameName + "/" + filename + ".txt"));
    QFile theFile;
    if (frameVisible[i] == "central") {
        theFile.setFileName(musicRootPath + "/sd/dances/" + frameName + "/F" + QString::number(i+1) + "-" + filename + ".txt");
    } else {
        theFile.setFileName(musicRootPath + "/sd/dances/" + frameName + "/f" + QString::number(i+1) + "-" + filename + ".txt");
    }

//    qDebug() << "loadFrame: " << theFile.fileName();

    if(!theFile.open(QIODevice::ReadOnly)) {
        // QMessageBox::information(0, "ERROR", QString("loadFrame: the file\n\"") + theFile.fileName() + "\" could not be opened."); // if file does not exist...
        QMessageBox msgBox;
        msgBox.setIcon(QMessageBox::Information);
        msgBox.setText(QString("ERROR loadFrame: the file\n\"") + theFile.fileName() + "\" could not be opened.");
        msgBox.setStandardButtons(QMessageBox::Ok);
        msgBox.setDefaultButton(QMessageBox::Ok);
        int ret = msgBox.exec();
        Q_UNUSED(ret)
    } else {
        // now read in the lines of the file, looking for the sequence we want
        QTextStream in(&theFile);

        int seq = 0;
        bool wantThisSequence = false;
        bool gotREC = false; // to work around a bug (#1373) where two #REC's somehow ended up with no @ between them
        bool skipLines = false;

        while(!in.atEnd()) {
            QString line = in.readLine();
            // typical first two lines in a sequence:
            // #REC=1658300002#
            // #AUTHOR=16583#

            if (line.startsWith("@")) {
                skipLines = false; // end of sequence, so clear this flag
                gotREC = false;    //   same....
            } else if (skipLines) {
                continue;
            }

//            qDebug() << "LINE: " << line;

            if (line.startsWith("#REC=")) {
                if (gotREC) {
                    // qDebug() << "STARTING TO SKIP" << line;
                    skipLines = true;
                    continue;
                }

                // the normal #REC code ------
                // qDebug() << "NORMAL REQ" << line;
                seq++;
                wantThisSequence = (seq == seqNum); // want it, iff the seqNum matches the one we're looking at

                if (frameVisible[i] == "central") {
                    // if this is the central frame, then remember the REC
                    line = line.replace("#REC=", "").replace("#", "");  // #REC=<record number># --> <record number>
                    currentSequenceRecordNumber = line ;
//                    qDebug() << "currentSequenceRecordNumber: " << currentSequenceRecordNumber;
                    highlightedCalls.clear();  // if this is the central, then clear (it will be filled in below, if there is a #HIGHLIGHT= line)
                }
                gotREC = true;
                continue;
            } else if (line.startsWith("#AUTHOR=")) {
                if (frameVisible[i] == "central") {
                    // if this is the central frame, then remember the AUTHOR
                    line = line.replace("#AUTHOR=", "").replace("#", "");  // #AUTHOR=<string># --> <string>
                    currentSequenceAuthor = line;
                }
                continue;
            } else if (line.startsWith("#TITLE=")) {
                if (frameVisible[i] == "central") {
                    // if this is the central frame, then remember the TITLE
                    line = line.replace("#TITLE=", "").replace("#", "");  // #TITLE=<string># --> <string>
                    currentSequenceTitle = line;
                }
                continue;
            } else if (line.startsWith("#HIGHLIGHT=")) {
                if (frameVisible[i] == "central") {
                    // if this is the central frame, then remember the HIGHLIGHT
                    line = line.replace("#HIGHLIGHT=", "").replace("#", "").simplified();  // #HIGHLIGHT=Zoom,square thru#
                    if (line == "") {
                        highlightedCalls.clear(); // if we don't clear, the resulting null string will match all calls
                    } else {
                        highlightedCalls = line.toLower().split(','); // highlighted calls list is always no whitespace and all lower case
                    }
                }
                continue;
            } else if (line.startsWith("@")) {
                if (wantThisSequence) {
//                    qDebug() << "ACTUAL currentSequenceRecordNumber: " << currentSequenceRecordNumber;
                    currentSequenceRecordNumberi = currentSequenceRecordNumber.toInt();  // convert to int and squirrel it away for use by sequenceStatus

                    break;  // break out of the loop, if we just read all the lines for seqNum
                } else {
                    // @ ending a sequence that we DID NOT want
                    currentSequenceAuthor = "";
                    currentSequenceTitle = "";
                }
            } else if (line.startsWith("#")) {
                continue; // skip #PROOFREAD#, #EASY#, #SEQTYPE#, #AUTHOR=...#, etc.
            } else if (wantThisSequence){
                // this is the place!
                // qDebug() << "FOUND SEQ: " << seq << ": " << line;

                // TODO: this string processing needs to be made into a function that returns a QStringList (because
                //   some strings like "Heads Lead Right & Veer Left" will return TWO calls to be sent to SD)
                line = line.replace(QRegularExpression(",$"), "");
                line = line.replace(QRegularExpression("^heads", QRegularExpression::CaseInsensitiveOption),    "HEADS");
                line = line.replace(QRegularExpression("^sides", QRegularExpression::CaseInsensitiveOption),    "SIDES");
                line = line.replace(QRegularExpression("^all ", QRegularExpression::CaseInsensitiveOption),    "ALL "); // NOTE: spaces
                line = line.replace(QRegularExpression("^centers", QRegularExpression::CaseInsensitiveOption),  "CENTERS");
                line = line.replace(QRegularExpression("^ends", QRegularExpression::CaseInsensitiveOption),     "ENDS");
                if (list != nullptr) {
                    list->addItem(line);    // add to a list widget
                } else {
                    callList.append(line);  // add to the tableSequence widget (below)
                }
            }
        }

        if (!wantThisSequence) {
            // sequence not found!, wantThisSequence will be true if one was found and we broke out of the while loop, false otherwise
            if (list != nullptr) {
                list->addItem(QString("Sequence #%1 not found in file.").arg(seqNum));
            } else {
                qDebug() << "TODO: Sequence not found for Central widget, DO SOMETHING HERE";
            }
        }

        if (frameVisible[i] == "central") {
            // if this loadFrame is for the current sequence pane, then:
            // clear the current sequence pane; if NEW, then nothing will be added, else EXISTING then add via SD
//            qDebug() << "Clearing CENTRAL sequence pane.";
            ui->tableWidgetCurrentSequence->clear();

            currentSequenceTitle = currentSequenceTitle.replace("%%%", "#"); // # is a comment delimiter, so we have to escape it here
//            qDebug() << "loadFrame TITLE: " << currentSequenceTitle;
            ui->sdCurrentSequenceTitle->setText(currentSequenceTitle);
            ui->sdCurrentSequenceTitle->setVisible(currentSequenceTitle != "" || ui->lineEditSDInput->isVisible());

//            ui->sdCurrentSequenceTitle->setText(QString("<html><head/><body><p><span style=\" font-weight:700; color:#ff0000;\">%1</span></p></body></html>").arg(currentSequenceTitle));

            currentSequenceTitle = ""; // start afresh each time
        }

        if (callList.length() != 0) {
            // we are loading the central widget now
//            qDebug() << "Loading central widget with: " << callList;

            // in the new scheme, we do NOT change the level away from what the user selected.
//            setCurrentSDDanceProgram(dlevel);        // first, we need to set the SD engine to the level for these calls

//            on_actionSDSquareYourSets_triggered();   // second, init the SD engine (NOT NEEDED?)
            selectFirstItemOnLoad = true;  // one-shot, when we get the first item actually loaded into tableWidgetCurrentSequence, select the first row

//            qDebug() << "**********************************";
//            qDebug() << "loadFrame() SEQUENCE TO BE SENT TO SD: " << callList;

            sdthread->resetAndExecute(callList);     // finally, send the calls in the list to SD.
        }

        theFile.close();
    }
//    qDebug() << "----- DONE";
}

// SD editing buttons ------
void MainWindow::on_pushButtonSDUnlock_clicked()
{
//    qDebug() << "SDUnlock triggered";
    ui->pushButtonSDNew->setVisible(false);
    ui->pushButtonSDUnlock->setVisible(false);
    ui->pushButtonSDSave->setVisible(true);
    ui->actionSave_Sequence->setEnabled(true);
    ui->pushButtonSDMove->setVisible(false); // arrange menu
    ui->pushButtonSDDelete->setVisible(true);
    ui->pushButtonSDRevert->setVisible(true);

    ui->lineEditSDInput->setVisible(true);
    ui->lineEditSDInput->setFocus();

    ui->sdCurrentSequenceTitle->setVisible(true);
    ui->sdCurrentSequenceTitle->setFrame(true);
    ui->sdCurrentSequenceTitle->setReadOnly(false);
    ui->sdCurrentSequenceTitle->setPlaceholderText("Sequence Title");
    ui->sdCurrentSequenceTitle->setFocusPolicy(Qt::ClickFocus); // NOT TabFocus

#ifndef DEBUG_LIGHT_MODE
    QPalette palette = ui->sdCurrentSequenceTitle->palette();
    palette.setColor(QPalette::Base, QColor(255,255,255)); // back to original color (Mac)
    ui->sdCurrentSequenceTitle->setPalette(palette);
#endif

    ui->warningLabelSD->setVisible(false);
    ui->label_SD_Resolve->setVisible(true);

    ui->tabWidgetSDMenuOptions->setCurrentIndex(0); // When exiting Unlocked/Edit mode, bring up the Options tab
//    qDebug() << "on_pushButtonSDUnlock_clicked setCurrentIndex set to 0";

    editSequenceInProgress = true;
    refreshSDframes();  // clear the * editing indicator

    // analogClock->setSDEditMode(true);
    ui->theSVGClock->setSDEditMode(true);
}

void MainWindow::SDExitEditMode() {

    ui->pushButtonSDNew->setVisible(true);
    ui->pushButtonSDUnlock->setVisible(true);
    ui->pushButtonSDSave->setVisible(false);
    ui->actionSave_Sequence->setEnabled(false);
    ui->pushButtonSDMove->setVisible(true);  // arrange menu
    ui->pushButtonSDDelete->setVisible(true);
    ui->pushButtonSDRevert->setVisible(false);

    ui->sdCurrentSequenceTitle->setVisible(ui->sdCurrentSequenceTitle->text() != "");
    ui->sdCurrentSequenceTitle->setFrame(false);
    ui->sdCurrentSequenceTitle->setReadOnly(true);
    ui->sdCurrentSequenceTitle->setPlaceholderText("");
    ui->sdCurrentSequenceTitle->setFocusPolicy(Qt::NoFocus);

    QPalette palette = ui->sdCurrentSequenceTitle->palette();
    palette.setColor(QPalette::Base, QColor(227,227,227));   // background to "not there" (Mac)
    ui->sdCurrentSequenceTitle->setPalette(palette);

    ui->lineEditSDInput->setVisible(false);
    ui->tableWidgetCurrentSequence->setFocus();

    ui->warningLabelSD->setVisible(true);
    ui->label_SD_Resolve->setVisible(true); // always visible now

    // we're exiting edit, so highlight the first line
    ui->tableWidgetCurrentSequence->clearSelection();
    if (ui->tableWidgetCurrentSequence->item(0,0) != nullptr) { // make darn sure that there's actually an item there
        // Surprisingly, both of the following are necessary to get the first row selected.
        ui->tableWidgetCurrentSequence->setCurrentItem(ui->tableWidgetCurrentSequence->item(0,0));
        ui->tableWidgetCurrentSequence->item(0,0)->setSelected(true);
    }

    ui->tabWidgetSDMenuOptions->setCurrentIndex(3); // When exiting Unlocked/Edit mode, bring up the Names tab
//    qDebug() << "SDExitEditMode setCurrentIndex to 3";
    newSequenceInProgress = false;
    editSequenceInProgress = false;
    refreshSDframes();  // clear the * editing indicator

    // analogClock->setSDEditMode(false);
    ui->theSVGClock->setSDEditMode(false);
}

void MainWindow::SDSetCurrentSeqs(int i) {
    Q_UNUSED(i)
//    qDebug() << "SDSet: " << i;
    // persist the frameCurSeq values into /sd/dances/<frameName>/.current.csv (don't worry, it won't take very long!)
    QString pathToCurrentSeqFile = (musicRootPath + "/sd/dances/" + frameName + "/.current.csv");
    QFile currentFile(pathToCurrentSeqFile);
    if (currentFile.open(QFile::WriteOnly)) {
        QTextStream out(&currentFile);
        out << "filename,currentSeqNum,maxSeqNum\n";  // HEADER
        for (int i = 0; i < frameFiles.length(); i++) {
            out << frameFiles[i] << "," << frameCurSeq[i] << "," << frameMaxSeq[i] << "\n"; // persist all the values from this session
        }
        currentFile.close();
    } else {
        qDebug() << "ERROR: could not open for writing: " << pathToCurrentSeqFile;
    }
}

void MainWindow::SDGetCurrentSeqs() {
//    qDebug() << "SDGetCurrentSeqs triggered";
    // currently viewed sequence numbers are stored persistently in /sd/.current.csv, so that
    //  they are shared automatically and are kept consistent across machines (e.g. synced with Dropbox or Box.net).
    // They are intentionally not single-laptop-specific states, they are entire-SD-sequence-data states, so they move with the musicDir.
    // This is a standard CSV file, with filename and sequence numbers.
    // If the current numbers are greater than the scanned-for max numbers, the current numbers are adjusted to the max.

    // NOTE: The search is intentionally for "biggie" rather than "f1-biggie", so that the Fn can be changed at any time,
    //  and the current sequence number will be retained.

    QString pathToCurrentSeqFile = (musicRootPath + "/sd/dances/" + frameName + "/.current.csv");
    QFile f(pathToCurrentSeqFile);
    if (QFileInfo::exists(pathToCurrentSeqFile)) {
        if (!f.open(QFile::ReadOnly | QFile::Text)) {
            qDebug() << "ERROR: file exists, but could not open: " << f.fileName();
        } else {
            QTextStream in(&f);
            // simple CSV parser, for exactly 2 fields: filename (string), currentSequenceNumber (uint)
            while (!in.atEnd()) {
                QString line = in.readLine();
//                qDebug() << "current.csv line: " << line;
                QStringList fields = line.split(','); // should be exactly 2 fields
                if (!(fields[0] == "filename")) {
                    // if not the header line
                    QString filename = fields[0];
                    int currentSeqNum = fields[1].toInt();
                    int which = frameFiles.indexOf(filename);
                    if (which != -1) {
//                        qDebug() << "Setting frameCurSeq[" << which << "] to " << currentSeqNum;
//                        frameCurSeq[which] = (int)fmin(currentSeqNum, frameMaxSeq[which]); // can't be bigger than actual known max seqNum
                        frameCurSeq[which] = currentSeqNum; // do the MAX later
                    }
                }
            }
            f.close();
        }
    } else {
        // use 1 internally
        // qDebug() << "Didn't find .current.csv, so making one with all 1's";
        for (int i = 0; i < frameFiles.length(); i++) {
            frameCurSeq[i] = 1; // if .current.csv file does not exist yet, just init all to zero internally
        }
        // create a new /sd/.current.csv which has 1 for every known file
        QFile currentFile(pathToCurrentSeqFile);
        if (currentFile.open(QFile::WriteOnly)) {
            QTextStream out(&currentFile);
            out << "filename,currentSeqNum,maxSeqNum\n";  // HEADER
            for (auto s: frameFiles) {
                out << s << ",1\n"; // set CurSeq = 1 for all known files.
            }
            currentFile.close();
        } else {
            qDebug() << "ERROR: could not open for writing: " << pathToCurrentSeqFile;
        }
    }
//    qDebug() << "Final frameFiles: "  << frameFiles;
//    qDebug() << "Final frameMaxSeq: " << frameMaxSeq;
//    qDebug() << "Final frameCurSeq: " << frameCurSeq;
}


void MainWindow::SDScanFramesForMax() { // i = 0 to 3
//    qDebug() << "SDScanFramesForMax triggered";

    for (int i = 0; i < frameVisible.length(); i++) {
//        qDebug() << "MAGIC [" << i << "]:" << frameCurSeq[i];
        // for each frame (0 - 6)
        QString fileName = frameFiles[i]; // get the filename
        QString pathToScanFile;
//        = (musicRootPath + "/sd/dances/" + frameName + "/%1.txt").arg(fileName); // NOTE: FILENAME STRUCTURE IS HERE, TOO (TODO: FACTOR THIS)

        if (frameVisible[i] == "central") {
            pathToScanFile = musicRootPath + "/sd/dances/" + frameName + "/F" + QString::number(i+1) + "-" + fileName + ".txt";
        } else {
            pathToScanFile = musicRootPath + "/sd/dances/" + frameName + "/f" + QString::number(i+1) + "-" + fileName + ".txt";
        }

        QFile file(pathToScanFile);

        int AtCount = 0;
        if (file.open(QIODevice::ReadOnly))
        {
//            qDebug() << "Scanning for max: " << pathToScanFile;
            while(!file.atEnd()) {
                QString line = file.readLine();
//                qDebug() << "frameName: " << frameName << ", line: " << line;
                if (!line.isEmpty() && line.front() == '@') {
                    AtCount++;
                }
            }

//            qDebug() << "     MAX RESULT:"  << AtCount - 1;
//            qDebug() << "XYZZY: " << frameCurSeq[i] << frameMaxSeq[i];
            frameMaxSeq[i] = AtCount - 1;  // one sequence = @ seq @
            frameCurSeq[i] = (int)fmax(0, fmin(frameCurSeq[i], frameMaxSeq[i])); // ensure that CurSeq is 1 - N
//            qDebug() << "    XYZZY2: " << frameCurSeq[i] << frameMaxSeq[i];
            file.close();
        } else {
            frameMaxSeq[i] = 1;
            frameCurSeq[i] = 1;
            qDebug() << "SDScanFramesForMax: File " << pathToScanFile << " could not be opened.";
        }

    }

    SDSetCurrentSeqs(5); // persist the new Current Sequence numbers

    // refreshSDframes(); // we have new framMax's now

//    qDebug() << "Final frameFiles: "  << frameFiles;
//    qDebug() << "Final frameLevel: "  << frameLevel;
//    qDebug() << "Final frameMaxSeq: " << frameMaxSeq;
//    qDebug() << "Final frameCurSeq: " << frameCurSeq;
}

// returns the total number of calls in ALL the sequences in frame i (0 - 3)
//   a "call" is any non-blank line that is not a '@' sequence delimiter and not a '#TAG#' line,
//   e.g. "HEADS Square Thru 4" and "( AL, HOME )" each count as one call.
int MainWindow::SDCountCallsInFrame(int i) {
    QString fileName = frameFiles[i]; // get the filename
    QString pathToScanFile;

    if (frameVisible[i] == "central") {
        pathToScanFile = musicRootPath + "/sd/dances/" + frameName + "/F" + QString::number(i+1) + "-" + fileName + ".txt";
    } else {
        pathToScanFile = musicRootPath + "/sd/dances/" + frameName + "/f" + QString::number(i+1) + "-" + fileName + ".txt";
    }

    QFile file(pathToScanFile);

    if (!file.open(QIODevice::ReadOnly)) {
        // qDebug() << "SDCountCallsInFrame: File " << pathToScanFile << " could not be opened.";
        return(0);
    }

    int callCount = 0;
    bool gotREC = false;    // to work around a bug (#1373) where two #REC's somehow ended up with no @ between them
    bool skipLines = false; //   these two work exactly like the ones in loadFrame(), so that we count only
                            //   the calls in the sequences that are actually browsable in this frame

    QTextStream in(&file);
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();

        if (line.startsWith("@")) {
            skipLines = false;  // end of sequence, so clear this flag
            gotREC = false;     //   same....
            continue;
        } else if (skipLines) {
            continue;
        }

        if (line.startsWith("#REC=")) {
            if (gotREC) {
                skipLines = true;  // second #REC with no @ between, so skip the rest of this bogus sequence
                continue;
            }
            gotREC = true;
            continue;
        } else if (line.startsWith("#")) {
            continue; // skip #AUTHOR=, #TITLE=, #HIGHLIGHT=, #PROOFREAD#, #EASY#, #SEQTYPE#, etc.
        } else if (line.isEmpty()) {
            continue; // skip blank lines
        }

        callCount++; // everything else is a call
    }

    file.close();

    return(callCount);
}


void MainWindow::SDAppendCurrentSequenceToFrame(int i) {
//    qDebug() << "SDAppendCurrentSequenceToFrame " << i << frameFiles[i] << " triggered";

//    QString who     = QString(frameFiles[i]).replace(QRegularExpression("\\..*"), "");
//    QString level   = QString(frameFiles[i]).replace(QRegularExpression("^.*\\."), ""); // TODO: filename is <name>.<level> right now

//    QString pathToAppendFile = (musicRootPath + "/sd/%1/SStoSS/%2.choreodb_to_csds.in").arg(who).arg(level);

    if (ui->listWidgetSDOptions->item(0) != nullptr) {

        if (ui->listWidgetSDOptions->item(0)->text().contains("search")) {
            // if we are resolving, and user clicked SAVE, they probably want what the resolver
            //   suggested.  So, just accept it and move on.  If we don't get out of resolve mode,
            //   Bad Things will happen.
            sdthread->do_user_input("accept current choice"); // end the search
        }
    }

    // NOTE: i == -1 means the "deleted" frame
    QString whichFile; //  = (i != -1 ? frameFiles[i] : "deleted");
    QString pathToAppendFile; //  = (musicRootPath + "/sd/dances/" + frameName + "/%1.txt").arg(whichFile);

    if (i == -1) {
         whichFile = "deleted";
         pathToAppendFile = musicRootPath + "/sd/dances/" + frameName + "/deleted.txt";
    } else {
        whichFile = frameFiles[i]; // i = 0 to 3
        if (frameVisible[i] == "central") {
            pathToAppendFile = musicRootPath + "/sd/dances/" + frameName + "/F" + QString::number(i+1) + "-" + whichFile + ".txt";
        } else {
            pathToAppendFile = musicRootPath + "/sd/dances/" + frameName + "/f" + QString::number(i+1) + "-" + whichFile + ".txt";
        }
    }

//    qDebug() << "APPEND: currentFrameTextName/who/level/path: " << currentFrameTextName << who << level << pathToAppendFile;

    QFile file(pathToAppendFile);
    if (file.open(QIODevice::Append))
    {
        QTextStream stream(&file);
        stream << "#REC=" << 100000 * userID + nextSequenceID << "#\n";     // Use a new sequence number, whenever edited
        nextSequenceID++;  // increment sequence number every time it's saved (it's a new sequence, right?)
        writeMetadata(userID, nextSequenceID, authorID);   // update the metadata file real quick with the new nextSequenceID
        stream << "#AUTHOR=" << authorID << "#\n";    // Use the new author string here

        if (highlightedCalls.count() > 0) {
            // only write this if there are highlighted calls
            stream << "#HIGHLIGHT=" << highlightedCalls.join(',') << "#\n";    // remember what was highlighted in "central"
        }

        if (ui->sdCurrentSequenceTitle->text() != "") {
            // only write this if there is a title
            stream << "#TITLE=" << ui->sdCurrentSequenceTitle->text().replace("#", "%%%") << "#\n";    // Use the new title string here, and escape "#"
        }

        for (int i = 0; i < ui->tableWidgetCurrentSequence->rowCount(); i++) {
            // SDCOMMENTS: APPEND, WRITE OUT TO FILE
//            qDebug() << "APPENDING: " << ui->tableWidgetCurrentSequence->item(i, 0)->text();
            QString theText = ui->tableWidgetCurrentSequence->item(i, 0)->text();
            stream << theText.replace('{','(').replace('}', ')')  << "\n";
        }

//        qDebug() << "APPEND (RESOLVE TEXT): " << ui->label_SD_Resolve->text();

        stream << "@\n";  // end of sequence
        file.close();

        // Appending increases the number of sequences in a frame, but it does NOT take us to the new frame.  Continue with the CURRENT frame.
        //int centralNum = frameVisible.indexOf("central");
        if (i != -1) { // if "deleted" frame, do not muck with frameMaxSeq, and do not refresh the frames
            frameMaxSeq[i] += 1;    // add a NEW sequence to the receiving frame
                                    // but do not change the CurSeq of that receiving frame
            refreshSDframes();
        }
    } else {
        qDebug() << "ERROR: could not append to " << pathToAppendFile;
    }
    SDExitEditMode();
}

void MainWindow::SDReplaceCurrentSequence() {

    if (ui->listWidgetSDOptions->item(0) != nullptr) {

        if (ui->listWidgetSDOptions->item(0)->text().contains("search")) {
            // if we are resolving, and user clicked SAVE, they probably want what the resolver
            //   suggested.  So, just accept it and move on.  If we don't get out of resolve mode,
            //   Bad Things will happen.
            sdthread->do_user_input("accept current choice"); // end the search
        }
    }

    // NOTE: replacement cannot be done on the "deleted" frame, since it is invisible, therefore no code here for that
    int currentFrame  = frameVisible.indexOf("central"); // 0 to M
    int currentSeqNum = frameCurSeq[currentFrame]; // 1 to N

//    qDebug() << "SDReplaceCurrentSequence REPLACING SEQUENCE #" << currentSeqNum << " FROM " << frameFiles[currentFrame];

//    QString who     = QString(frameFiles[currentFrame]).replace(QRegularExpression("\\..*"), "");
//    QString level   = QString(frameFiles[currentFrame]).replace(QRegularExpression("^.*\\."), ""); // TODO: filename is <name>.<level> right now

    // open the current file for READ ONLY
//    QString pathToOLDFile = (musicRootPath + "/sd/dances/" + frameName + "/%1.txt").arg(frameFiles[currentFrame]);
//    QFile OLDfile(pathToOLDFile);

    // NOTE: i == -1 means the "deleted" frame
    QString pathToOLDFile;

    if (frameVisible[currentFrame] == "central") {
        pathToOLDFile = musicRootPath + "/sd/dances/" + frameName + "/F" + QString::number(currentFrame+1) + "-" + frameFiles[currentFrame] + ".txt";
    } else {
        pathToOLDFile = musicRootPath + "/sd/dances/" + frameName + "/f" + QString::number(currentFrame+1) + "-" + frameFiles[currentFrame] + ".txt";
    }

    QFile OLDfile(pathToOLDFile);

    if (!OLDfile.open(QIODevice::ReadOnly)) {
        qDebug() << "ERROR: could not open " << pathToOLDFile;
        return;
    }

    // in SD directory, open a new file for APPEND called "foo.bar.NEW", which is where we will build a new file to replace the old one
//    QString pathToNEWFile = (musicRootPath + "/sd/%1/SStoSS/%2.choreodb_to_csds.in.NEW").arg(who).arg(level);
//    QString pathToNEWFile = (musicRootPath + "/sd/frames/" + frameName + "/%1.txt.NEW").arg(frameFiles[currentFrame]);

    QString pathToNEWFile = pathToOLDFile + ".NEW";

    QFile NEWfile(pathToNEWFile);

    if (!NEWfile.open(QIODevice::Append)) {
        qDebug() << "ERROR: could not open " << pathToNEWFile;
        OLDfile.close(); // we know that this one WAS opened correctly, so close it
        return;
    }

    // DO THE REPLACEMENT -------------------------
    QTextStream inFile(&OLDfile);
    QTextStream outFile(&NEWfile);

    int sn = 0; // current sequence number as we scan
    while(!inFile.atEnd()) { // for each line in OLDfile
        QString line = inFile.readLine();
        if (line == "@") {
            sn++;
            if (sn == currentSeqNum) {
                // This IS the one we want to replace, so let's write out the replacement right here to the outFile
                outFile << "@\n"; // First item in the replacement sequence is the '@'
                outFile << "#REC=" << 100000 * userID + nextSequenceID << "#\n";     // Use a new sequence number, whenever edited
                nextSequenceID++;  // increment sequence number every time it's saved (it's a new sequence, right?)
                writeMetadata(userID, nextSequenceID, authorID);   // update the metadata file real quick with the new nextSequenceID
                outFile << "#AUTHOR=" << authorID << "#\n";    // Use the new author here

                if (highlightedCalls.count() > 0) {
                    // only write this if there are highlighted calls
                    outFile << "#HIGHLIGHT=" << highlightedCalls.join(',') << "#\n";
                }

                if (ui->sdCurrentSequenceTitle->text() != "") {
                    // only write this if there is a non-blank title
                    outFile << "#TITLE=" << ui->sdCurrentSequenceTitle->text().replace("#", "%%%") << "#\n";    // Use the new title string here and escape "#"
                }

                if (ui->tableWidgetCurrentSequence->rowCount() >= 1) {
                    for (int i = 0; i < ui->tableWidgetCurrentSequence->rowCount(); i++) {
                        // SDCOMMENTS: REPLACE, CHANGE CURLY BRACES TO PARENS ON WRITE OUT TO FILE
                        QString theText = ui->tableWidgetCurrentSequence->item(i, 0)->text();
                        QString theText2 = theText.replace('{','(').replace('}', ')');
                        outFile << theText2 << "\n"; // COPY IN THE REPLACEMENT
                    }
                } else {
                    outFile << "just as you are\n"; // EMPTY SEQUENCE
                }

                QString resolve = ui->label_SD_Resolve->text().simplified();
//                qDebug() << "REPLACE (RESOLVE TEXT): " << resolve;
                if (resolve != "" && resolve != "(no matches)" && resolve != "SUBSIDIARY CALL") {
                    // TODO: really should write out the LAST KNOWN RESOLVE rather than just suppressing "(no matches)"
                    outFile << "( " << resolve << " )\n";  // write a comment with the resolve, if it's not NULL
                }
            }
        }
        if (sn != currentSeqNum) {
            // NOT the one we want to delete, so append to the NEW file
            outFile << line << "\n";
        }
    }

//    qDebug() << "XYZZY: " << currentSeqNum << frameMaxSeq[currentFrame] << newSequenceInProgress;
    if (newSequenceInProgress) {
        // if we're replace the very last "@" in the file, it means that this must be a NEW then SAVE
        //   so, add the EOF @
//        outFile << "@\n";
    }

    // close both files
    NEWfile.close();
    OLDfile.close();

    // rename foo.bar --> foo.bar.OLD
    QFile::rename(pathToOLDFile, pathToOLDFile + ".BU");

    // rename foo.bar.NEW --> foo.bar
    QFile::rename(pathToNEWFile, pathToOLDFile);

    // delete foo.bar.OLD
    QFile::remove(pathToOLDFile + ".BU");

    // REPLACEMENT HAS NO EFFECT ON FRAME INFO
    // NO NEED TO REFRESH FRAMES, BECAUSE FRAMES ARE ALL FINE

    SDExitEditMode();
}

void MainWindow::SDDeleteCurrentSequence() {

    if (ui->listWidgetSDOptions->item(0) != nullptr) {

        if (ui->listWidgetSDOptions->item(0)->text().contains("search")) {
            // if we are resolving, and user clicked SAVE, they probably want what the resolver
            //   suggested.  So, just accept it and move on.  If we don't get out of resolve mode,
            //   Bad Things will happen.
            sdthread->do_user_input("accept current choice"); // end the search
        }
    }

    int currentFrame  = frameVisible.indexOf("central"); // 0 to M
    int currentSeqNum = frameCurSeq[currentFrame]; // 1 to N
//    qDebug() << "SDDeleteCurrentSequence DELETING SEQUENCE #" << currentSeqNum << " FROM " << frameFiles[currentFrame];

//    QString who     = QString(frameFiles[currentFrame]).replace(QRegularExpression("\\..*"), "");
//    QString level   = QString(frameFiles[currentFrame]).replace(QRegularExpression("^.*\\."), ""); // TODO: filename is <name>.<level> right now

    // open the current file for READ ONLY
//    QString pathToOLDFile = (musicRootPath + "/sd/dances/" + frameName + "/%1.txt").arg(frameFiles[currentFrame]);

    QString pathToOLDFile;
    if (frameVisible[currentFrameNumber] == "central") {
        pathToOLDFile = musicRootPath + "/sd/dances/" + frameName + "/F" + QString::number(currentFrameNumber+1) + "-" + frameFiles[currentFrameNumber] + ".txt";
    } else {
        pathToOLDFile = musicRootPath + "/sd/dances/" + frameName + "/f" + QString::number(currentFrameNumber+1) + "-" + frameFiles[currentFrameNumber] + ".txt";
    }

    QFile OLDfile(pathToOLDFile);

    if (!OLDfile.open(QIODevice::ReadOnly)) {
        qDebug() << "ERROR: could not open " << pathToOLDFile;
        return;
    }

    // in SD directory, open a new file for APPEND called "foo.bar.NEW", which is where we will build a new file to replace the old one
//    QString pathToNEWFile = (musicRootPath + "/sd/%1/SStoSS/%2.choreodb_to_csds.in.NEW").arg(who).arg(level);
//    QString pathToNEWFile = (musicRootPath + "/sd/%1.seq.txt.NEW").arg(frameFiles[currentFrame]);

    QString pathToNEWFile = pathToOLDFile + ".NEW";
    QFile NEWfile(pathToNEWFile);

    if (!NEWfile.open(QIODevice::Append)) {
        qDebug() << "ERROR: could not open " << pathToNEWFile;
        OLDfile.close(); // we know that this one WAS opened correctly, so close it
        return;
    }

    // DO THE REPLACEMENT -------------------------
    QTextStream inFile(&OLDfile);
    QTextStream outFile(&NEWfile);

    int sn = 0; // current sequence number as we scan
    while(!inFile.atEnd()) { // for each line in OLDfile
        QString line = inFile.readLine();
        if (line == "@") {
            sn++;
        }
        if (sn != currentSeqNum) {
            // NOT the one we want to delete, so append to the NEW file
            outFile << line << "\n";
        }
    }

    // close both files
    NEWfile.close();
    OLDfile.close();

    // rename foo.bar --> foo.bar.OLD
    QFile::rename(pathToOLDFile, pathToOLDFile + ".BU");

    // rename foo.bar.NEW --> foo.bar
    QFile::rename(pathToNEWFile, pathToOLDFile);

    // delete foo.bar.OLD
    QFile::remove(pathToOLDFile + ".BU");

    // update frame info -----
    // NOTE: if a frame has ZERO sequences in it, frameCurSeq == frameMaxSeq == 0
    //    otherwise, 1 <= frameCurSeq <= frameMaxSeq
    frameMaxSeq[currentFrame] = (int)fmax(frameMaxSeq[currentFrame] - 1, 0);                     // 1 fewer sequences now
    frameCurSeq[currentFrame] = (int)fmin(frameMaxSeq[currentFrame], frameCurSeq[currentFrame]); // current might decrease by 1 if we deleted the last sequence, otherwise no change to CurSeq

    SDSetCurrentSeqs(6); // persist the new Current Sequence numbers

    refreshSDframes(); // show the new current frame

    SDExitEditMode();
}

void MainWindow::SDMoveCurrentSequenceToFrame(int i) {  // i = 0 to 3, and -1 means move to the "deleted" frame
    int currentFrame = frameVisible.indexOf("central");

    if (i == currentFrame) {
        // save to Current Frame (replace sequence in current frame)
//        qDebug() << "MoveCurrentSequenceToFrame(current) => ReplaceCurrentSequence" << i << currentFrame;
        SDReplaceCurrentSequence();
    } else {
        // save to a different frame (NOT the current frame)
//        qDebug() << "SDMoveCurrentSequenceToFrame " << i << frameFiles[i] << " triggered, then exiting edit mode";

        SDAppendCurrentSequenceToFrame(i);          // append a copy of the current sequence to a different frame
        SDDeleteCurrentSequence();                  // delete current sequence from current frame
    }
    // SDExitEditMode();  // NOT NEEDED HERE: already invoked by all of the Replace, Append, and Delete operations
}

void MainWindow::on_pushButtonSDNew_clicked()
{
//    qDebug() << "on_pushButtonSDNew_clicked()";
    on_actionSDSquareYourSets_triggered(); // clear everything out of the Current Sequence window
    on_pushButtonSDUnlock_clicked(); // unlock

    // ====== new idea: don't do anything to files at NEW time, only at SAVE or APPEND or REPLACE time =========
    // This idea requires that we distinguish between a NEW sequence (unsaved) and a LOADED sequence (already in the DB).
    // In the first case, we want to increment the sequence number then APPEND.  In the second, we want to
    // increment and then REPLACE.  Right now, since we have a placeholder due to NEW, we always REPLACE.  It's simpler.
    // So, consider doing the above new idea later....

    // append this null sequence to the current frame file, and then refreshFrames to load it
    //    #REC=<next sequence number>#
    //    #AUTHOR=<authorID>#
    //    @
//    QString who     = QString(currentFrameTextName).replace(QRegularExpression("\\..*"), "");
//    QString level   = QString(currentFrameTextName).replace(QRegularExpression("^.*\\."), ""); // TODO: filename is <name>.<level> right now


//    QString pathToAppendFile = (musicRootPath + "/sd/%1/SStoSS/%2.choreodb_to_csds.in").arg(who).arg(level);
//    QString pathToAppendFile = (musicRootPath + "/sd/dances/" + frameName + "/%1.txt").arg(currentFrameTextName);

    QString pathToAppendFile;

    if (frameVisible[currentFrameNumber] == "central") {
        pathToAppendFile = musicRootPath + "/sd/dances/" + frameName + "/F" + QString::number(currentFrameNumber+1) + "-" + frameFiles[currentFrameNumber] + ".txt";
    } else {
        pathToAppendFile = musicRootPath + "/sd/dances/" + frameName + "/f" + QString::number(currentFrameNumber+1) + "-" + frameFiles[currentFrameNumber] + ".txt";
    }

//    qDebug() << "currentFrameTextName/who/level/path: " << currentFrameTextName << who << level << pathToAppendFile;

    // TODO: When making a new Frame file, it must start out with a single "@\n" line.

    QFile file(pathToAppendFile);
    if (file.open(QIODevice::Append))
    {
        QTextStream stream(&file);
        stream << "#REC=" << 100000 * userID + nextSequenceID << "#\n";  // nextSequenceID is 5 decimal digits
        nextSequenceID++;
        writeMetadata(userID, nextSequenceID, authorID);   // update the metadata file real quick with the new nextSequenceID
        stream << "#AUTHOR=" << authorID << "#\n";
//        stream << "#HIGHLIGHT=#\n"; // no highlights, since nothing highlighted right now
        // NO TITLE RIGHT NOW, since this is new
        stream << "( NEW SEQUENCE )\n"; // this is important, so that the SD engine DOES get reset in loadFrame()
        stream << "@\n";
        file.close();

        int centralNum = frameVisible.indexOf("central");
        frameMaxSeq[centralNum] += 1;                       // add a NEW sequence to the one currently loaded into the Current Sequence window
        frameCurSeq[centralNum] = frameMaxSeq[centralNum];  // look at the new one

//        qDebug() << "now showing: " << frameCurSeq[centralNum];

        SDSetCurrentSeqs(7); // persist the new Current Sequence numbers

        currentSequenceTitle = "";
        ui->sdCurrentSequenceTitle->setText("");

        refreshSDframes();
    } else {
//        qDebug() << "ERROR: could not append to " << pathToAppendFile;
    }

//        int centralNum = frameVisible.indexOf("central");
//        frameMaxSeq[centralNum] += 1;                       // add a NEW sequence to the one currently loaded into the Current Sequence window
//        frameCurSeq[centralNum] = frameMaxSeq[centralNum];  // look at the new one
//        // NOTE: DO NOT CALL SDSETCURRENSEQS(7) HERE.  WE DO NOT WANT TO PERSIST UNTIL SAVE TIME.
//        // TODO: DISABLE ALL LEFT/RIGHT ARROW COMBINATIONS WHEN EDITING A SEQUENCE.  REENABLE WHEN SAVE OR ABORT.

        newSequenceInProgress = true;

        refreshSDframes();
}

void MainWindow::on_pushButtonSDSave_clicked()
{
//    qDebug() << "on_pushButtonSDSave_clicked";

    SDReplaceCurrentSequence(); // this is a SAVE operation to the current frame
}

void MainWindow::on_pushButtonSDRevert_clicked()
{
    //    qDebug() << "on_pushButtonSDRevert_clicked";

    // TODO: Factor this code into a function!
    if (ui->listWidgetSDOptions->item(0) != nullptr) {

        if (ui->listWidgetSDOptions->item(0)->text().contains("search")) {
            // if we are resolving, and user clicked SAVE, they probably want what the resolver
            //   suggested.  So, just accept it and move on.  If we don't get out of resolve mode,
            //   Bad Things will happen.
            sdthread->do_user_input("accept current choice"); // end the search
        }
    }

    SDExitEditMode();
    refreshSDframes(); // show the old frame, before edits (by reloading from file)
}

void MainWindow::on_pushButtonSDDelete_clicked()
{
//    qDebug() << "on_pushButtonSDDelete_clicked";
//    SDDeleteCurrentSequence(); // also exits edit mode [OBSOLETE]

    SDMoveCurrentSequenceToFrame(-1); // instead of deleting, move it to the "deleted" frame
    SDExitEditMode();  // NEEDED HERE: Move does not exit edit mode
}
