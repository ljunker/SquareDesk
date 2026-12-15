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

// MainWindow: dance programs and the call list (taught calls, timing, flash calls).

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QRandomGenerator>
#include <utility>
#include <QWidget>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "calllistcheckbox.h"
#include "tablewidgettimingitem.h"
#include "danceprograms.h"

using namespace std;



static CallListCheckBox * AddItemToCallList(QTableWidget *tableWidget,
                                            const QString &number, const QString &name,
                                            const QString &taughtOn,
                                            const QString &timing)
{
    int initialRowCount = tableWidget->rowCount();
    tableWidget->setRowCount(initialRowCount + 1);
    int row = initialRowCount;


    QTableWidgetItem *numberItem = new QTableWidgetItem(number);
    numberItem->setTextAlignment(Qt::AlignCenter);  // center the #'s in the Teach column
    QTableWidgetItem *nameItem = new QTableWidgetItem(name);
    QTableWidgetItem *timingItem = new TableWidgetTimingItem(timing);

    numberItem->setFlags(numberItem->flags() & ~Qt::ItemIsEditable);
    nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
    timingItem->setFlags(timingItem->flags() & ~Qt::ItemIsEditable);
    timingItem->setTextAlignment(Qt::AlignCenter);  // center the dates

    tableWidget->setItem(row, kCallListOrderCol, numberItem);
    tableWidget->setItem(row, kCallListNameCol, nameItem);
    tableWidget->setItem(row, kCallListTimingCol, timingItem);

    QTableWidgetItem *dateItem = new QTableWidgetItem(taughtOn);
    dateItem->setFlags(dateItem->flags() | Qt::ItemIsEditable);
    dateItem->setTextAlignment(Qt::AlignCenter);  // center the dates
    tableWidget->setItem(row, kCallListWhenCheckedCol, dateItem);

    CallListCheckBox *checkbox = new CallListCheckBox();
    //   checkbox->setStyleSheet("margin-left:50%; margin-right:50%;");
    QHBoxLayout *layout = new QHBoxLayout();
    QWidget *widget = new QWidget();
    layout->setAlignment( Qt::AlignCenter );
    layout->addWidget( checkbox );
    layout->setContentsMargins(0,0,0,0);
    widget->setLayout( layout);
    checkbox->setCheckState((taughtOn.isNull() || taughtOn.isEmpty()) ? Qt::Unchecked : Qt::Checked);
    tableWidget->setCellWidget(row, kCallListCheckedCol, widget );;
    checkbox->setRow(row);
    return checkbox;
}

static QString findTimingForCall(QString danceProgram, const QString &call)
{
    int score = 0;
    QString timing;
    if (0 == danceProgram.compare("basic1", Qt::CaseInsensitive))
        danceProgram = "b1";
    if (0 == danceProgram.compare("basic2", Qt::CaseInsensitive))
        danceProgram = "b2";
    if (0 == danceProgram.compare("mainstream", Qt::CaseInsensitive))
        danceProgram = "ms";

    // The Sept 2026 Mainstream/Plus programs have their own timing data, taken from the 2026
    //   Callerlab definitions documents, and keyed to the exact teaching order names (#1717).
    //   If a call isn't in those tables, we fall back to the pre-2026 timing data below.
    QString program26;
    if (0 == danceProgram.compare("mainstream26", Qt::CaseInsensitive))
        program26 = "ms26";
    else if (0 == danceProgram.compare("plus26", Qt::CaseInsensitive))
        program26 = "plus26";

    if (!program26.isEmpty())
    {
        for (int i = 0; danceprogram_callinfo[i].name; ++i)
        {
            if ((0 == program26.compare(danceprogram_callinfo[i].program, Qt::CaseInsensitive))
                && (0 == call.compare(danceprogram_callinfo[i].name, Qt::CaseInsensitive))
                && danceprogram_callinfo[i].timing)
            {
                return danceprogram_callinfo[i].timing;
            }
        }
        danceProgram = (program26 == "ms26" ? "ms" : "plus");  // not found: use the older timing data
    }

    // A1/A2 definitions did not change in 2026, so those use the existing timing data as-is.
    if (0 == danceProgram.compare("a1-26", Qt::CaseInsensitive))
        danceProgram = "a1";
    if (0 == danceProgram.compare("a2-26", Qt::CaseInsensitive))
        danceProgram = "a2";


    for (int i = 0; danceprogram_callinfo[i].name; ++i)
    {
        if ((0 == danceProgram.compare(danceprogram_callinfo[i].program, Qt::CaseInsensitive))
            && (0 == call.compare(danceprogram_callinfo[i].name, Qt::CaseInsensitive)))
        {
            if (danceprogram_callinfo[i].timing)
            {
                timing = danceprogram_callinfo[i].timing;
                break;
            }
        }
        if (call.startsWith(danceprogram_callinfo[i].name, Qt::CaseInsensitive))
        {
            int thisScore = 100 - abs(call.length() - QString(danceprogram_callinfo[i].name).length());
            if (0 == call.compare(danceprogram_callinfo[i].name, Qt::CaseInsensitive))
                thisScore += 100;
            if (thisScore > score)
            {
                if (danceprogram_callinfo[i].timing)
                {
                    timing = danceprogram_callinfo[i].timing;
                    score = thisScore;
                }
            }
        }
    } /* end of iterating through call info */
    return timing;
}

void MainWindow::loadCallList(SongSettings &songSettings, QTableWidget *tableWidget, const QString &danceProgram, const QString &filename)
{
    static QRegularExpression regex_numberCommaName(QRegularExpression("^((\\s*\\d+)(\\.\\w+)?)\\,?\\s+(.*)$"));
//    qDebug() << "loadCallList: " << danceProgram << filename;
    tableWidget->setRowCount(0);
    callListOriginalOrder.clear();

    QFile inputFile(filename);
    if (inputFile.open(QIODevice::ReadOnly))
    {
        QTextStream in(&inputFile);
        int line_number = 0;
        while (!in.atEnd())
        {
            line_number++;
            QString line = in.readLine();

            QString number(QString("%1").arg(line_number, 2));
            QString name(line);

            QRegularExpressionMatch match = regex_numberCommaName.match(line);
            if (match.hasMatch())
            {
                QString prefix("");
                if (match.captured(2).length() < 2)
                {
                    prefix = " ";
                }
                number = prefix + match.captured(1);
                name = match.captured(4);
            }
            QString taughtOn = songSettings.getCallTaughtOn(danceProgram, name);
            CallListCheckBox *checkbox = AddItemToCallList(tableWidget, number, name, taughtOn, findTimingForCall(danceProgram, name));
            callListOriginalOrder.append(name);
            checkbox->setMainWindow(this);

        }
        inputFile.close();
    }
}

void breakDanceProgramIntoParts(const QString &filename,
                                QString &name,
                                QString &program)
{
    QFileInfo fi(filename);
    name = fi.completeBaseName();
    program = name;
    int j = name.indexOf('.');
    if (-1 != j)
    {
        bool isSortOrder = true;
        for (int i = 0; i < j; ++i)
        {
            if (!name[i].isDigit())
            {
                isSortOrder = false;
            }
        }
        if (!isSortOrder)
        {
            program = name.left(j);
        }
        name.remove(0, j + 1);
        j = name.indexOf('.');
        if (-1 != j && isSortOrder)
        {
            program = name.left(j);
            name.remove(0, j + 1);
        }
        else
        {
            program = name;
        }
    }

}

// =============================================================================
void MainWindow::tableWidgetCallList_checkboxStateChanged(int clickRow, int state)
{
    int currentIndex = ui->comboBoxCallListProgram->currentIndex();
    QString programFilename(ui->comboBoxCallListProgram->itemData(currentIndex).toString());
    QString displayName;
    QString danceProgram;
    breakDanceProgramIntoParts(programFilename, displayName, danceProgram);

    QString callName = callListOriginalOrder[clickRow];
    int row = -1;

    for (row = 0; row < ui->tableWidgetCallList->rowCount(); ++row)
    {
        QTableWidgetItem *theItem = ui->tableWidgetCallList->item(row, kCallListNameCol);
        QString thisCallName = theItem->text();
        if (thisCallName == callName)
            break;
    }
    if (row < 0 || row >= ui->tableWidgetCallList->rowCount())
    {
//        qDebug() << "call list row original call name not found, clickRow " << clickRow << " name " << callName << " row " << row;
        return;
    }
    
    if (state == Qt::Checked)
    {
        songSettings.setCallTaught(danceProgram, callName);
    }
    else
    {
        songSettings.deleteCallTaught(danceProgram, callName);
    }

    QTableWidgetItem *dateItem(new QTableWidgetItem(songSettings.getCallTaughtOn(danceProgram, callName)));
    dateItem->setFlags(dateItem->flags() | Qt::ItemIsEditable);
    dateItem->setTextAlignment(Qt::AlignCenter);
    ui->tableWidgetCallList->setItem(row, kCallListWhenCheckedCol, dateItem);
}

// Called by CallListDateDelegate when the user picks a new taught-on date (#1766).
//   Saves it, and returns the date as the DB now reports it, for display.
QString MainWindow::tableWidgetCallList_dateEdited(const QString &callName, const QDate &date)
{
    int currentIndex = ui->comboBoxCallListProgram->currentIndex();
    QString programFilename(ui->comboBoxCallListProgram->itemData(currentIndex).toString());
    QString displayName;
    QString danceProgram;
    breakDanceProgramIntoParts(programFilename, displayName, danceProgram);

    songSettings.setCallTaughtOn(danceProgram, callName, date);
    return songSettings.getCallTaughtOn(danceProgram, callName);
}

void MainWindow::on_comboBoxCallListProgram_currentIndexChanged(int currentIndex)
{
    ui->tableWidgetCallList->setRowCount(0);
    ui->tableWidgetCallList->setSortingEnabled(false);
    QString programFilename(ui->comboBoxCallListProgram->itemData(currentIndex).toString());
    if (!programFilename.isNull() && !programFilename.isEmpty())
    {
        QString name;
        QString program;
        breakDanceProgramIntoParts(programFilename, name, program);

        loadCallList(songSettings, ui->tableWidgetCallList, program, programFilename);
        prefsManager.MySettings.setValue("lastCallListDanceProgram",program);
    }
    ui->tableWidgetCallList->setSortingEnabled(true);
}

// ----------------------------------------------------------------------
void MainWindow::randomizeFlashCall() {
    int numCalls = flashCalls.length();
    if (!numCalls)
        return;

    int newRandCallIndex;
    do {
//        newRandCallIndex = qrand() % numCalls;
        newRandCallIndex = QRandomGenerator::global()->bounded(numCalls); // 0 thru numCalls-1
    } while (newRandCallIndex == randCallIndex);
    randCallIndex = newRandCallIndex;
}


void MainWindow::on_pushButtonClearTaughtCalls_clicked()
{
    QString danceProgram(ui->comboBoxCallListProgram->currentText());

    QMessageBox msgBox;
    msgBox.setText("Do you really want to clear all calls taught for the " + danceProgram + " dance program for the current session?");
    msgBox.setIcon(QMessageBox::Question);
    msgBox.setStandardButtons(QMessageBox::No | QMessageBox::Yes);
    msgBox.setDefaultButton(QMessageBox::Yes);
    int ret = msgBox.exec();

    if (ret == QMessageBox::Yes) {
        songSettings.clearTaughtCalls(danceProgram);
        on_comboBoxCallListProgram_currentIndexChanged(ui->comboBoxCallListProgram->currentIndex());
    }
}

// --------------------------------------------------------------------------------

// --------------------------------------------------------------------------------
// filter from a pathStack into the songTable, BUT
//   nullptr: just refresh what's there (currentlyShowingPathStack)
//   pathStack, pathStackPlaylists: use one of these
//
// Note: if aPathStack == currentShowingPathStack, then don't do anything
QStringList MainWindow::getUncheckedItemsFromCurrentCallList()
{
    QStringList uncheckedItems;
    for (int row = 0; row < ui->tableWidgetCallList->rowCount(); ++row)
    {
        if (ui->tableWidgetCallList->item(row, kCallListCheckedCol)->checkState() == Qt::Unchecked)
        {
            uncheckedItems.append(ui->tableWidgetCallList->item(row, kCallListNameCol)->data(0).toString());
        }
    }
    return uncheckedItems;
}

static void addToProgramsAndWriteTextFile(QStringList &programs, QDir outputDir,
                                   const char *filename,
                                   const char *fileLines[])
{
    // write the program file IFF it doesn't already exist
    // this allows users to modify the files manually, and they
    //   won't get overwritten by us at startup time.
    // BUT, if there are updates from us, the user will now have to manually
    //   delete those files, so that they will be recreated from the newer versions.

    // NOTE: the ONLY test is the exact filename.  We intentionally do NOT skip creation just
    //   because some other numbered file with the same program name exists (e.g. an older
    //   030.Mainstream26.txt does not suppress the new 031.Mainstream26.txt).  See issue #1717.

    QString outputFile = outputDir.canonicalPath() + "/" + filename;

    QFileInfo info(outputFile);
    if (!info.exists()) {
        QFile file(outputFile);
        if (file.open(QIODevice::ReadWrite)) {
            QTextStream outStream(&file);
            for (int i = 0; fileLines[i]; ++i)
            {
                // qDebug() << "writing new program file:" << fileLines[i];
                outStream << fileLines[i] << ENDL;  // write to file
            }
            programs << outputFile; // and append to programs list
        }
    } else {
        programs << outputFile; // just append filename to programs list
    }
}

void MainWindow::loadDanceProgramList(QString lastDanceProgram)
{
    ui->comboBoxCallListProgram->clear();
    QListIterator<QString> iter(*pathStackReference); // Reference items are now in the pathStackReference
    QStringList programs;

    while (iter.hasNext()) {
        QString s = iter.next();

        // Dance Program file names must begin with 0 then exactly 2 numbers followed by a dot, followed by the dance program name, dot text.
//        if (QRegularExpression("reference/0[0-9][0-9]\\.[a-zA-Z0-9' ]+\\.txt$", Qt::CaseInsensitive).indexIn(s) != -1)  // matches the Dance Program files in /reference
        static QRegularExpression re1("reference/0[0-9][0-9]\\.[a-zA-Z0-9'\\- ]+\\.txt$", QRegularExpression::CaseInsensitiveOption);
        if (s.indexOf(re1) != -1)  // matches the Dance Program files in /reference
        {
            // qDebug() << "Dance Program Match:" << s;
            QStringList sl1 = s.split("#!#");
//            QString type = sl1[0];  // the type (of original pathname, before following aliases)
            QString origPath = sl1[1];  // everything else
            QFileInfo fi(origPath);
            if (fi.dir().canonicalPath().endsWith("/reference", Qt::CaseInsensitive))
            {
                programs << origPath;
            }
        }
    }

    // qDebug() << "Programs" << programs << programs.length();

    QString referencePath = musicRootPath + "/reference";
    QDir outputDir(referencePath);
    // if (!outputDir.exists())
    // {
    //     outputDir.mkpath(".");
    // }

    // addToProgramsAndWriteTextFile NEW BEHAVIOR:
    //   checks to see if a program with that name exists,
    //     and if not, it creates it and adds it to the list
    //
    // As of the Sept 2026 Callerlab definitions, these (and C1) are the only Dance Programs that we create.
    //   The old ones (basic1, basic2, SSD, NEW mainstream teaching order, mainstream, plus, a1, a2)
    //   are deprecated.  We no longer create them, but any that are already in the user's
    //   reference folder are still found by the scan above, and still appear in the pulldown,
    //   until the user deletes them.
    // NOTE: all four use new filenames, because addToProgramsAndWriteTextFile() never overwrites
    //   an existing file, so existing users would otherwise never see the updated lists.  The
    //   Mainstream26/Plus26 numbers are 031/041, so that they sort just after any deprecated
    //   030.mainstream.txt/040.plus.txt the user has not deleted yet.  See issue #1717.
    addToProgramsAndWriteTextFile(programs, outputDir, "031.Mainstream26.txt", danceprogram_mainstream26);
    addToProgramsAndWriteTextFile(programs, outputDir, "041.Plus26.txt",       danceprogram_plus26);
    addToProgramsAndWriteTextFile(programs, outputDir, "050.A1-26.txt",        danceprogram_a1_26);
    addToProgramsAndWriteTextFile(programs, outputDir, "060.A2-26.txt",        danceprogram_a2_26);
    // C1 is new in issue #18; the same list colors C1 calls on the SD tab (translateCallToLevel()).
    addToProgramsAndWriteTextFile(programs, outputDir, "070.C1.txt", danceprogram_c1);

    programs.sort(Qt::CaseInsensitive);
    programs.removeDuplicates();  // belt-and-suspenders: never show the same file twice in the pulldown

    QListIterator<QString> program(programs);
    while (program.hasNext())
    {
        QString origPath = program.next();
        QString name;
        QString program;
        breakDanceProgramIntoParts(origPath, name, program);
        ui->comboBoxCallListProgram->addItem(name, origPath);
    }

    if (ui->comboBoxCallListProgram->maxCount() == 0)
    {
        ui->comboBoxCallListProgram->addItem("<no dance programs found>", "");
    }

    for (int i = 0; i < ui->comboBoxCallListProgram->count(); ++i)
    {
        if (ui->comboBoxCallListProgram->itemText(i) == lastDanceProgram)
        {
            ui->comboBoxCallListProgram->setCurrentIndex(i);
            break;
        }
    }
}
