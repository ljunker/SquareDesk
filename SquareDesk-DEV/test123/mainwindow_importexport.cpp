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

// MainWindow: import, export and printing.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "importdialog.h"
#include "exportdialog.h"
#include "songhistoryexportdialog.h"
#include "songlistmodel.h"

using namespace std;



void MainWindow::on_actionImport_triggered()
{
    RecursionGuard dialog_guard(inPreferencesDialog);
    // qDebug() << "IMPORT TRIGGERED";
 
    ImportDialog *importDialog = new ImportDialog();
    setDynamicPropertyRecursive(importDialog, "theme", currentThemeString);

    int dialogCode = importDialog->exec();
    RecursionGuard keypress_guard(trapKeypresses);
    if (dialogCode == QDialog::Accepted)
    {
        importDialog->importSongs(songSettings, pathStack); // insert into pathStack for SONGS
        loadMusicList(pathStack, currentTypeFilter, true, true);
    }
    delete importDialog;
    importDialog = nullptr;
}

void MainWindow::on_actionExport_Play_Data_triggered()
{
    RecursionGuard dialog_guard(inPreferencesDialog);

    SongHistoryExportDialog *dialog = new SongHistoryExportDialog();
    setDynamicPropertyRecursive(dialog, "theme", currentThemeString);

    dialog->populateOptions(songSettings);
    int dialogCode = dialog->exec();
    RecursionGuard keypress_guard(trapKeypresses);
    if (dialogCode == QDialog::Accepted)
    {
        QString lastExportSaveHistoryDir = prefsManager.MySettings.value("lastExportSaveHistoryDir").toString();
        QString lastExportSaveHistoryExt = prefsManager.MySettings.value("lastExportSaveHistoryExt", ".csv").toString();

        lastExportSaveHistoryDir = dialog->exportSongPlayData(songSettings, lastExportSaveHistoryDir, lastExportSaveHistoryExt, this);

        if (lastExportSaveHistoryDir != "") {
            prefsManager.MySettings.setValue("lastExportSaveHistoryDir", lastExportSaveHistoryDir);
            prefsManager.MySettings.setValue("lastExportSaveHistoryExt", lastExportSaveHistoryExt);
        }
    }
    delete dialog;
    dialog = nullptr;
}

void MainWindow::on_actionExport_Current_Song_List_triggered()
{
    // Ask me where to save it...
    RecursionGuard dialog_guard(inPreferencesDialog);

    QString startingPath = QDir::homePath() + "/currentSongList.csv";
    QString filename = QFileDialog::getSaveFileName(this,
                                                    tr("Export Current Song List"),
                                                    startingPath,
                                                    tr("CSV (*.csv)"));

    if (!filename.isNull())
    {
        QFile CSVfile(filename);
        CSVfile.open(QIODevice::WriteOnly | QIODevice::Text);
        QTextStream outfile(&CSVfile);
        outfile << "type,label,title,tags\n"; // HEADER ----------

        for (int row=0; row < ui->songTable->rowCount(); row++) {
            if (!ui->songTable->isRowHidden(row)) {
                QString songTitle = getTitleColTitle(ui->songTable, row).trimmed();
                songTitle.replace("\"", "\"\"");  // Titles can have double quotes in them, must quote them
                QString songType = ui->songTable->item(row,kTypeCol)->text().toLower().trimmed();
                QString songLabel = ui->songTable->item(row,kLabelCol)->text().toUpper().trimmed();

                QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
                pathToMP3.replace(musicRootPath,"");

                SongSetting settings;
                songSettings.loadSettings(pathToMP3, settings);

                // qDebug() << songTitle << songType << songLabel << pathToMP3 << settings.getTags();

                const QString dq = "\""; // double quote

                // WRITE A SINGLE ROW ------------
                outfile << dq << songType << dq << ",";
                outfile << dq << songLabel << dq << ",";
                outfile << dq << songTitle << dq << ",";
                if (settings.isSetTags()) {
                    outfile << dq << settings.getTags() << dq << "\n";  // HAS TAGS (which never themselves contain double quotes)
                } else {
                    outfile << dq << dq << "\n";                        // DOES NOT HAVE ANY TAGS
                }
            }
        }

        CSVfile.close();
    }
}

void MainWindow::on_actionExport_triggered()
{
    RecursionGuard dialog_guard(inPreferencesDialog);

    if (/* DISABLES CODE */ (true))
    {
        QString filename =
            QFileDialog::getSaveFileName(this, tr("Select Export File"),
                                         QDir::homePath(),
                                         tr("Comma Separated (*.csv);;Tab Separated (*.tsv)")); // defaults to CSV
        if (!filename.isNull())
        {
            QFile file( filename );
            if ( file.open(QIODevice::WriteOnly) )
            {
                QTextStream stream( &file );

                enum ColumnExportData outputFields[7];
                int outputFieldCount = sizeof(outputFields) / sizeof(*outputFields);
                char separator = filename.endsWith(".csv", Qt::CaseInsensitive) ? ',' :
                    '\t';

                outputFields[0] = ExportDataFileName;
                outputFields[1] = ExportDataPitch;
                outputFields[2] = ExportDataTempo;
                outputFields[3] = ExportDataIntro;
                outputFields[4] = ExportDataOutro;
                outputFields[5] = ExportDataVolume;
                outputFields[6] = ExportDataCuesheetPath;

                exportSongList(stream, songSettings, pathStack,  // export list of SONGS only
                               outputFieldCount, outputFields,
                               separator,
                               true, true, songTypeNamesForSinging + songTypeNamesForCalled + songTypeNamesForPatter); // export using RELATIVE pathnames only, so it's portable
            }
        }
    }
    else
    {
        // THIS CODE IS OBSOLETE NOW
        ExportDialog *exportDialog = new ExportDialog();
        setDynamicPropertyRecursive(exportDialog, "theme", currentThemeString);

        int dialogCode = exportDialog->exec();
        RecursionGuard keypress_guard(trapKeypresses);
        if (dialogCode == QDialog::Accepted)
        {
            exportDialog->exportSongs(songSettings, pathStack);
        }
        delete exportDialog;
        exportDialog = nullptr;
    }
}

void MainWindow::on_actionFilePrint_triggered()
{
}

void MainWindow::on_actionSave_triggered()
{
}

void MainWindow::on_actionSave_As_triggered()
{
}
