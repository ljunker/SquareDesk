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

// MainWindow, SD tab: dances -- creating and loading them, their metadata, which
//   sequences have been used, and highlighting.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "utility.h"
#include "newdancedialog.h"
#include "../sdlib/database.h"
#include <algorithm>  // for random_shuffle

#include "mainwindow_sd_internal.h"



bool MainWindow::checkSDforErrors() {
    bool success = true;

    bool suppressBoilerplate = true;

    for (int i = 0; i < ui->listWidgetSDOutput->count(); i++) {
        QString line = ui->listWidgetSDOutput->item(i)->text();

        if (!suppressBoilerplate) {
//            qDebug() << "SD_OUTPUT: " << i << line;
        }

        if (line.contains("uiSquareDesk")) { // end of boilerplate
            suppressBoilerplate = false;
        }
    }

    return(success);
}

void MainWindow::debugCSDSfile(QString level) {
    Q_UNUSED(level)
//    for (int i = 2; i < 3; i++) {
//        qDebug() << "***** LOADING FRAME FOR TEST: " << i;
//        loadFrame(i, "local.plus", 0, NULL); // NULL means "use the Central widget, which is a table"
//        qDebug() << "sleeping 500ms...";
//        QThread::msleep(500);
//        qDebug() << "awake!";
//        checkSDforErrors();
//    }
//    qDebug() << "***** END TEST";

}

// ==================================
// fetch the GLUID etc from .squaredesk/metadata.csv
void MainWindow::getMetadata() {
    QFile metadata(musicRootPath + "/.squaredesk/metadata.csv");

    QFileInfo fi(metadata);

    if (fi.exists()) {
        QString line;
        if (!metadata.open(QFile::ReadOnly)) {
            qDebug() << "Could not open: " << metadata.fileName() << " for reading metadata";
            return;
        }

//        qDebug() << "OPENED FOR READING: " << metadata.fileName();
        QTextStream in(&metadata);

        // read first line
        line = in.readLine();
        if (line != "key,value") {
            qDebug() << "Unexpected header line: " << line;
            metadata.close();
            return;
        }

        userID = -1;
        nextSequenceID = -1;
        authorID = "";

        // read key,value pairs
        while (!in.atEnd()) {
            line = in.readLine();
            QStringList L = line.split(',');
            QString key = L[0];
            QString value = L[1];

            if (key == "userID") {
                userID = value.toInt();
//                qDebug() << "***** USERID: " << userID;
            } else if (key == "nextSequenceID") {
                nextSequenceID = value.toInt();
//                qDebug() << "***** NEXTSEQUENCEID: " << nextSequenceID;
            } else if (key == "authorID") {
                authorID = value;
//                qDebug() << "***** AUTHODID: " << authorID;
            } else {
                qDebug() << "SKIPPING UNKNOWN KEY: " << key;
            }
        }

        if (userID == -1 || nextSequenceID == -1 || authorID == "") {
            qDebug() << "BAD METADATA: " << userID << nextSequenceID << authorID;
        } else {
//            qDebug() << "METADATA LOOKS OK!";
        }

        metadata.close();
    } else {
        userID = (int)(QRandomGenerator::global()->bounded(1, 21474)); // range: 1 - 21473 inclusive
        nextSequenceID = 1;
        authorID.setNum(userID);  // default Author is a number, unless user changes it manually in hidden file
        writeMetadata(userID, nextSequenceID, authorID);
//        qDebug() << "***** USERID/NEXTSEQUENCEID WRITTEN SUCCESSFULLY AND VALUES SET INTERNALLY: " << userID << nextSequenceID;
    }
}

// update the metadata file real quick with the new nextSequenceID
void MainWindow::writeMetadata(int userID, int nextSequenceID, QString authorID) {
    QFile metadata(musicRootPath + "/.squaredesk/metadata.csv");
    if (!metadata.open(QFile::WriteOnly)) {
        qDebug() << "Could not open: " << metadata.fileName() << " for writing metadata";
        return;
    }

//    qDebug() << "OPENED FOR WRITING: " << metadata.fileName();
    QTextStream out(&metadata);

    out << "key,value\n";

    out << "userID," << userID << "\n";
    out << "nextSequenceID," << nextSequenceID << "\n";
    out << "authorID," << authorID << "\n";

//    qDebug() << "***** USERID/NEXTSEQUENCEID UPDATED " << userID << nextSequenceID;
    metadata.close();
}

// update the local cache with the status that was persisted in this sequencesUsed.csv
void MainWindow::SDReadSequencesUsed() {

    // TODO: read sequencesUsed file for this frame
    //       and update sequenceStatus[] hash table
    QFile file((musicRootPath + "/sd/dances/" + frameName + "/sequenceUsed.csv"));
//    qDebug() << "Reading file: " << file.fileName();

    if (file.open(QIODevice::ReadOnly))
    {
        while(!file.atEnd()) {
            QString line = file.readLine().trimmed();
//            qDebug() << "frameName: " << frameName << ", sequenceUsed line: " << line;
            QStringList fields = line.split(','); // should be exactly 5 fields
            if ((fields[0] != "datetime") && (fields.count() == 5)) {  // MUST have 5 fields, or ignore
                // if not the header line: datetime,userID,sequenceID,status,reason
//                QString datetime   = fields[0];
//                QString userID     = fields[1];
                QString sequenceID = fields[2];
                QString status     = fields[3];
//                QString reason     = fields[4];

                int sequenceIDi = sequenceID.toInt();
                if (status == "GOOD") {
                    sequenceStatus[sequenceIDi] = 1;  // TODO: use named constants
                } else if (status == "BAD") {
                    sequenceStatus[sequenceIDi] = 2;  // TODO: use named constants
                } else if (status == "UNRATED") {
                    sequenceStatus[sequenceIDi] = 0;  // TODO: use named constants
                }

//                qDebug() << "decoded: " << sequenceIDi << status << sequenceStatus[sequenceIDi];
            }
        }
        file.close();
//        qDebug() << "sequenceStatus: " << sequenceStatus;
    } else {
        // TODO: This is duplicated code that could be factored into a single function.
        // qDebug() << "SDReadSequencesUsed: File " << file.fileName() << " could not be opened, so creating one.";
        QFileInfo info(file.fileName());

        if (!info.exists()) {
            if (file.open(QFile::WriteOnly | QFile::Append)) {
                // file is created, and CSV header is written
                QTextStream out(&file);
                out << "datetime,userID,sequenceID,status,reason\n";
                file.close();
            } else {
                qDebug() << "ERROR: could not make a new sequenceUsed file: " << file.fileName();
            }
        }
    }
}


void MainWindow::SDMakeFrameFilesIfNeeded() { // also sets frameVisible based on F1 vs f1 on filename

    // let's scan for files of the format: "fn-framename.txt" located in /sd/dances/danceName
    //   and populate the frameName variable with what we find.

    QStringList files;
    QString pathToFrameFile = musicRootPath + "/sd/dances/" + frameName;
    QDirIterator it(pathToFrameFile, {"*-*.txt"}, QDir::Files | QDir::NoSymLinks | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        files << it.next().replace(pathToFrameFile + "/", ""); // just the filename, not the path
    }
    files.sort();
//    qDebug() << "SDMakeFrameFilesIfNeeded: " << files;

    // Find all files that look like: "f1-foo.txt" or "F1-foo.txt"
    static QRegularExpression f1to4Filter("[fF][1-4]-.*\\.txt");
    QStringList fList = files.filter(f1to4Filter);

    for (int ff = 1; ff < 5; ff++) { // f1-f4
        QRegularExpression regex1(QString("f%1-(.*)\\.txt").arg(ff),
                                  QRegularExpression::CaseInsensitiveOption); // case insensitive, matches f1-foo.txt and F1-foo.txt
        QStringList thisf = fList.filter(regex1);
        if (thisf.count() == 1) {
//            qDebug() << "GOOD: " << ff << thisf[0];

            QString which = "sidebar";
            if (thisf[0].startsWith("F")) {
                which = "central";          // capital F means "central", else "sidebar"
            }

            QRegularExpressionMatch match = regex1.match(thisf[0]);
            if (match.hasMatch()) {
                QString name = match.captured(1);
//                qDebug() << "MATCH: " << name << which;

                frameFiles[ff-1]   = name;  // e.g. frameFiles = "biggie"
                frameVisible[ff-1] = which; // e.g. frameVisible = "central"

            } else {
                qDebug() << "SDMakeFrameFilesIfNeeded: SOMETHING WENT WRONG: " << thisf[0];
            }


        } else if (thisf.count() == 0) {
            QString fileName = frameFiles[ff-1];                    // get the filename ('deleted' is invisible, so does not appear in frameFiles list
            QString pathToFrameFile;

            if (frameVisible[ff-1] == "central") {
                pathToFrameFile = (musicRootPath + "/sd/dances/" + frameName + "/F%1-%2.txt").arg(QString::number(ff), fileName); // NOTE: FILENAME STRUCTURE IS HERE, TOO (TODO: FACTOR THIS)
            } else {
                pathToFrameFile = (musicRootPath + "/sd/dances/" + frameName + "/f%1-%2.txt").arg(QString::number(ff), fileName); // NOTE: FILENAME STRUCTURE IS HERE, TOO (TODO: FACTOR THIS)
            }

            // qDebug() << "MISSING A FRAME, SO MAKING ONE: " << ff << pathToFrameFile;  // counts on default existing in frameFiles that was NOT overwritten

            // we already know that it doesn't exist yet
            QFile file(pathToFrameFile);
            if (file.open(QFile::WriteOnly | QFile::Append)) {
                // file is created, and CSV header is written
                QTextStream out(&file);

                switch (ff) {
                    case 1: // f1-biggie
                        out << "@\n";
                        out << "#REC=725900001#\n";
                        out << "#AUTHOR=SquareDesk#\n";
//                        out << "#HIGHLIGHT=#\n";  // no highlights yet
                        out << "#TITLE=Sample Opening Biggie#\n";
                        out << "HEADS Square Thru 3\n";
                        out << "HEADS Partner Trade\n";
                        out << "( AL, HOME )\n";
                        out << "@\n";
                        break;
                    case 2: // f2-easy
                        out << "@\n";
                        out << "#REC=725900002#\n";
                        out << "#AUTHOR=SquareDesk#\n";
//                        out << "#HIGHLIGHT=#\n";  // no highlights yet
                        out << "#TITLE=Sample Easy Sequence#\n";
                        out << "HEADS Square Thru 4\n";
                        out << "( AL, HOME )\n";
                        out << "@\n";
                        break;
                    case 3: // f3-medium
                        out << "@\n";
                        out << "#REC=725900003#\n";
                        out << "#AUTHOR=SquareDesk#\n";
//                        out << "#HIGHLIGHT=#\n";  // no highlights yet
                        out << "#TITLE=Sample Medium Sequence#\n";
                        out << "HEADS Square Thru 4\n";
                        out << "Right and Left Thru\n";
                        out << "Dive Thru\n";
                        out << "CENTERS Square Thru 3\n";
                        out << "( AL, HOME )\n";
                        out << "@\n";
                        break;
                    case 4: // f4-hard
                        out << "@\n";
                        out << "#REC=725900004#\n";
                        out << "#AUTHOR=SquareDesk#\n";
//                        out << "#HIGHLIGHT=#\n";  // no highlights yet
                        out << "#TITLE=Sample Hard Sequence#\n";
                        out << "HEADS Pass The Ocean\n";
                        out << "Extend\n";
                        out << "Swing Thru\n";
                        out << "BOYS Run\n";
                        out << "Ferris Wheel\n";
                        out << "CENTERS Square Thru 3\n";
                        out << "( AL, HOME )\n";
                        out << "@\n";
                        break;
                    default:
                        break;
                }

                file.close();
            } else {
                qDebug() << "SDMakeFrameFilesIfNeeded: ERROR: could not make a new frame file: " << file.fileName();
            }
        } else {
            qDebug() << "SDMakeFrameFilesIfNeeded: ERROR: MORE THAN ONE MATCH FOR F" << ff << ":" << thisf;
        }
    }

    // special handling for "deleted.txt" file
    QString pathToDeletedDotTxtFile = (musicRootPath + "/sd/dances/" + frameName + "/deleted.txt"); // NOTE: FILENAME STRUCTURE IS HERE, TOO (TODO: FACTOR THIS)
    QFile file(pathToDeletedDotTxtFile);
    QFileInfo deletedDotTxtFileInfo(pathToDeletedDotTxtFile);

    if (!deletedDotTxtFileInfo.exists()) {
        // file doesn't exist, so create one
        // qDebug() << "Making new deleted.txt file: " << file.fileName();
        if (file.open(QFile::WriteOnly | QFile::Append)) {
            // file is created, and CSV header is written
            QTextStream out(&file);
            out << "@\n";
            out << "#REC=725900005#\n";
            out << "#AUTHOR=SquareDesk#\n";
//                        out << "#HIGHLIGHT=#\n";  // no highlights yet
            out << "#TITLE=Archive of Deleted Files#\n";
            out << "( ARCHIVE OF DELETED FILES )\n";
            out << "@\n";
            file.close();
        }
    }

    // SPECIAL CHECK: All of the frameVisible's must be "sidebar" except for one "central"
    //  if this is not true, make it so.

    int firstCentral = 100;
    for (int i = 0; i < 4; i++) {
        if (i > firstCentral) {
            frameVisible[i] = "sidebar"; // all AFTER the first "central" are set to sidebar (takes care of more than one 'central')
        }
        if (frameVisible[i] == "central") {
            firstCentral = i;
        }
    }

    if (firstCentral == 100) {
        frameVisible[0] = "central";   // after we've scanned all of them, if there are no 'central's, then make the first one (F1) the 'central'
    }

//    qDebug() << "frameFiles: " << frameFiles;
//    qDebug() << "frameVisible: " << frameVisible;

}

// Dances/frames -------------------------------------
void MainWindow::sdLoadDance(QString danceName) {
    // we are DEFINITELY switching dances, so see if there's a sequence being edited
    if (newSequenceInProgress || editSequenceInProgress) {
        QMessageBox msgBox(QMessageBox::Warning,
                           "TITLE",
                           QString("You are currently editing an SD sequence.")
                           );
        msgBox.setInformativeText(QString("If you continue, changes to this sequence will be lost."));
        QAbstractButton *continueButton =
                msgBox.addButton(tr("&Continue anyway"), QMessageBox::AcceptRole);
        Q_UNUSED(continueButton)
        QAbstractButton *cancelButton = msgBox.addButton(tr("&Cancel"), QMessageBox::RejectRole);
        msgBox.exec();
        if (msgBox.clickedButton() == cancelButton) {
            return; // return if the user wants to do more
        }
    }

    // user wanted to continue anyway...
    if (newSequenceInProgress || editSequenceInProgress) {
        // but there's a sequence open, so let's throw it away.
        on_pushButtonSDRevert_clicked();
    }

    prefsManager.SetlastDance(danceName);
    QDir danceFolder(musicRootPath + "/sd/dances/" + danceName);
    if (!danceFolder.exists()) {
        // qDebug() << "danceFolder does not exist, so we're gonna make one: " << danceFolder.dirName();
        danceFolder.mkpath(".");          // make the folder exist, so we can populate it with sample data below

        // set it as the last dance used, and rescan so it populates into the Load Dance menu and
        //   is selected
        prefsManager.SetlastDance(danceName);
        rescanForSDDances();
    }

    // If the dance name ends with _XXXX where XXXX matches a valid
    // dance program (case-insensitive), switch to that level.
    do {
        // Build reverse map from program name (lowercased) to enum
        QHash<QString, dance_level> nameToLevel;
        for (auto it = sdLevelEnumsToStrings.constBegin(); it != sdLevelEnumsToStrings.constEnd(); ++it) {
            const dance_level lvl = it.key();
            const QString name = it.value();
            // Skip non-dance placeholders
            if (name.compare("Dontshow", Qt::CaseInsensitive) == 0 ||
                name.compare("Nonexistent_concept", Qt::CaseInsensitive) == 0) {
                continue;
            }
            nameToLevel.insert(name.toLower(), lvl);
        }
        // Add synonyms
        nameToLevel.insert("ms",  l_xyz); // "ms" allowed for "mainstream"
        nameToLevel.insert("ssd", l_xyz); // SD does not support SSD, but MS is a superset of SSD
        nameToLevel.insert("ms26",         l_xyz); // 2026 Callerlab program names (#1767)
        nameToLevel.insert("mainstream26", l_xyz);
        nameToLevel.insert("plus26",       l_pqr);

        int usIdx = danceName.lastIndexOf('_');
        if (usIdx < 0 || usIdx >= danceName.length() - 1)
            break; // no trailing _XXXX

        const QString suffix = danceName.mid(usIdx + 1).toLower();
        if (!nameToLevel.contains(suffix))
            break; // suffix not a known level

        const dance_level desiredLevel = nameToLevel.value(suffix);
        const dance_level currentLevel = get_current_sd_dance_program();
        if (currentLevel == desiredLevel)
            break; // already on this level

        switch (desiredLevel) {
            case l_xyz:
                if (!ui->actionSDDanceProgramMainstream->isChecked()) ui->actionSDDanceProgramMainstream->trigger();
                break;
            case l_pqr:
                if (!ui->actionSDDanceProgramPlus->isChecked()) ui->actionSDDanceProgramPlus->trigger();
                break;
            case l_a1:
                if (!ui->actionSDDanceProgramA1->isChecked()) ui->actionSDDanceProgramA1->trigger();
                break;
            case l_a2:
                if (!ui->actionSDDanceProgramA2->isChecked()) ui->actionSDDanceProgramA2->trigger();
                break;
            case l_c1:
                if (!ui->actionSDDanceProgramC1->isChecked()) ui->actionSDDanceProgramC1->trigger();
                break;
            case l_c2:
                if (!ui->actionSDDanceProgramC2->isChecked()) ui->actionSDDanceProgramC2->trigger();
                break;
            case l_c3a:
                if (!ui->actionSDDanceProgramC3A->isChecked()) ui->actionSDDanceProgramC3A->trigger();
                break;
            case l_c3:
                if (!ui->actionSDDanceProgramC3->isChecked()) ui->actionSDDanceProgramC3->trigger();
                break;
            case l_c3x:
                if (!ui->actionSDDanceProgramC3x->isChecked()) ui->actionSDDanceProgramC3x->trigger();
                break;
            case l_c4a:
                // No dedicated menu action exists; fall back to direct set
                setCurrentSDDanceProgram(l_c4a);
                break;
            case l_c4:
                if (!ui->actionSDDanceProgramC4->isChecked()) ui->actionSDDanceProgramC4->trigger();
                break;
            case l_c4x:
                if (!ui->actionSDDanceProgramC4x->isChecked()) ui->actionSDDanceProgramC4x->trigger();
                break;
            default:
                break;
        }
    } while (false);

    frameName = danceName;    // TODO: "frameName" is a misnomer now.  This really should be fixed.
    microphoneStatusUpdate();  // force update of the Dance: name

    frameFiles.clear();
    frameVisible.clear();
    frameCurSeq.clear();
    frameMaxSeq.clear();
    frameTotalCalls.clear();

    // NOTE: These are the default names for the files, if they don't already exist, e.g. f1-biggie, F2-easy, f3-medium, f4-sidebar
    frameFiles   << "biggie"           << "easy"           << "medium"            << "hard";
    frameVisible << "sidebar"          << "central"        << "sidebar"           << "sidebar";
    frameCurSeq  << 1                  << 1                << 1                   << 1;          // These are persistent in /sd/<frameName>/.current.csv
    frameMaxSeq  << 1                  << 1                << 1                   << 1;          // These are updated at init time by scanning.
    frameTotalCalls << 0               << 0                << 0                   << 0;          // These are updated by refreshSDframes(), by scanning.

//    qDebug() << "FrameVisible: " << frameVisible;

    // Do these whenever a new dance is loaded...
    SDMakeFrameFilesIfNeeded(); // if there aren't any files in <frameName>, make some
    SDGetCurrentSeqs();   // get the frameCurSeq's for each of the frameFiles (this must be
    SDScanFramesForMax(); // update the framMaxSeq's with real numbers (MUST BE DONE AFTER GETCURRENTSEQS)
    SDReadSequencesUsed();  // update the local cache with the status that was persisted in this sequencesUsed.csv

    refreshSDframes();
}


void MainWindow::sdActionTriggeredDances(QAction * action) {
//    qDebug() << "Dance selected:" << action->text();

//    if (frameName == action->text()) {
//        // if the name did not change (i.e. don't retrigger)
//        return;
//    }

//    frameName = action->text();

    sdLoadDance(action->text());
}

void MainWindow::toggleHighlight() {
    if (!ui->lineEditSDInput->isVisible()) {
//        qDebug() << "CANNOT TOGGLE, NOT IN EDIT MODE";
        return;  // need to be in Unlock/Edit mode to change highlights
    }

    int rowToToggle = ui->tableWidgetCurrentSequence->rowCount() - sdUndoToLine;
    if (rowToToggle == -1) {
      return; // not on a real row
    }

    QString callToToggle = ui->tableWidgetCurrentSequence->item(rowToToggle,0)->text().simplified().toLower();
    static QRegularExpression userComment("\\(.*\\)");  // user typed comment, e.g. "( foo )"
    callToToggle = callToToggle.replace(who, "").replace(userComment, "").simplified(); // remove the WHO at the front of the call and the optional comment (and collapse whitespace)

//    qDebug() << "TOGGLING: " << callToToggle;

    if (highlightedCalls.contains(callToToggle)) {
      // remove it from the list
      highlightedCalls.remove(highlightedCalls.indexOf(callToToggle));
    } else {
      // add it to the list
      highlightedCalls.append((callToToggle));
    }

    // refresh central frame
    refreshHighlights();
}

void MainWindow::clearHighlights() {
    if (!ui->lineEditSDInput->isVisible()) {
//        qDebug() << "CANNOT CLEAR, NOT IN EDIT MODE";
        return;  // need to be in Unlock/Edit mode to change highlights
    }

    highlightedCalls.clear();

    // refresh central frame
    refreshHighlights();
}

void MainWindow::refreshHighlights() {
    for (int i = 0; i < ui->tableWidgetCurrentSequence->rowCount(); i++) {
        QTableWidgetItem *theItem = ui->tableWidgetCurrentSequence->item(i, 0);
        QString theCall = theItem->text().simplified().toLower();

        bool containsHighlightedCall = false;
        for ( const auto& call : highlightedCalls )
        {
            if (theCall.contains(call)) {
                containsHighlightedCall = true;
            }
        }

        if (containsHighlightedCall) {
            theItem->setForeground(QBrush(QColor("red"))); // set highlighted items to RED
        } else {
            theItem->setForeground(QBrush(QColor("black"))); // set unhighlighted items to BLACK (even if they were RED before)
        }
    }

    ui->lineEditSDInput->setFocus(); // move the focus to the input field, so that all highlights are visible
    // right now, if an item is selected, its foreground color is forced to WHITE.
}

// ----------------------------
void MainWindow::on_actionNew_Dance_triggered()
{
    // ASK THE USER FOR THE NEW COMMENT
    RecursionGuard dialog_guard(inPreferencesDialog);
    trapKeypresses = false;

    newDanceDialog *dialog = new newDanceDialog();
    setDynamicPropertyRecursive(dialog, "theme", currentThemeString);

    dialog->populateFields();
    int dialogCode = dialog->exec();
    trapKeypresses = true;
    QString newDanceName;
    if (dialogCode == QDialog::Accepted)
    {
        newDanceName = dialog->getNewDanceName();
    } else {
//        qDebug() << "USER CANCELLED.";
        return; // user clicked CANCEL
    }
    delete dialog;
    dialog = nullptr;

    // qDebug() << "NEW DANCE NAME:" << newDanceName;

    sdLoadDance(newDanceName);  // passing in a dance name will cause that dance to be created, if it doesn't already exist

    actionSwitchToTab("SD"); // and now that the Dance exists, switch to the SD tab to view it
}
