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

// MainWindow: the Lyrics menu, cuesheet templates, and the cuesheet selector.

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

using namespace std;



void MainWindow::LyricsCopyAvailable(bool yes) {
    lyricsCopyIsAvailable = yes;
}

void MainWindow::newFromTemplate() {
    QString templateName = sender()->property("name").toString();
    // qDebug() << "newFromTemplate()" << templateName;

    // Ask me where to save it...
    RecursionGuard dialog_guard(inPreferencesDialog);
    QFileInfo fi(currentMP3filenameWithPath);

    if (lastCuesheetSavePath.isEmpty()) {
        lastCuesheetSavePath = musicRootPath + "/lyrics";
    }

    loadedCuesheetNameWithPath = lastCuesheetSavePath + "/" + fi.baseName() + ".html";

    QString maybeFilename = loadedCuesheetNameWithPath;
    QFileInfo fi2(loadedCuesheetNameWithPath);
    if (fi2.exists()) {
        // choose the next name in the series (this won't be done, if we came from a template)
        QString cuesheetExt = loadedCuesheetNameWithPath.split(".").last();
        QString cuesheetBase = loadedCuesheetNameWithPath
                .replace(QRegularExpression(cuesheetExt + "$"),"")  // remove extension, e.g. ".html"
                .replace(QRegularExpression("[0-9]+\\.$"),"");      // remove .<number>, e.g. ".2"

        // find an appropriate not-already-used filename to save to
        bool done = false;
        int which = 2;  // I suppose we could be smarter than this at some point.
        while (!done) {
            maybeFilename = cuesheetBase + QString::number(which) + "." + cuesheetExt;
            QFileInfo maybeFile(maybeFilename);
            done = !maybeFile.exists();  // keep going until a proposed filename does not exist (don't worry -- it won't spin forever)
            which++;
        }
    }

    // qDebug() << "newFromTemplate proposed cuesheet filename: " << maybeFilename;

    QString filename = QFileDialog::getSaveFileName(this,
                                                    tr("Save"), // TODO: this could say Lyrics or Patter
                                                    maybeFilename,
                                                    tr("HTML (*.html *.htm)"));
    if (!filename.isNull())
    {
        // this needs to be done BEFORE the actual write, because the reload will cause a bogus "are you sure" message
        // lockForEditing();

        // filewatcherShouldIgnoreOneFileSave = true;  // set flag so that Filewatcher is NOT triggered (one time)
        QString fromFilename = musicRootPath + "/lyrics/templates" + "/" + templateName + ".html";
        QString toFilename   = filename;

        // qDebug() << "newFromTemplate from/to = " << fromFilename << toFilename;

        QFile::copy(fromFilename, toFilename);

        // (re-)detect this cuesheet's level, update/add its pathStackCuesheets entry, and refresh the Levels column if it's in use
        updateCuesheetLevelInPathStack(toFilename);

        // and reload the cuesheets, to pick up the new one from the updated pathStack
        loadCuesheets(currentMP3filenameWithPath, filename); // ignoring return value

        saveCurrentSongSettings();
    }

}


void MainWindow::on_comboBoxCuesheetSelector_currentIndexChanged(int currentIndex)
{
//    qDebug() << "on_comboBoxCuesheetSelector_currentIndexChanged currentIndex = " << currentIndex;
    if (currentIndex != -1 && !cuesheetEditorReactingToCursorMovement) {
        if (currentIndex < 100) {
            // revert adds 100 to the currentIndex to force a reload
            //  the NON-revert cases will all be normal indices
            maybeSaveCuesheet(2);  // 2 options: don't save or save, no cancel
        } else {
            currentIndex -= 100; // revert case
        }

        QString cuesheetFilename = ui->comboBoxCuesheetSelector->itemData(currentIndex).toString();
//        qDebug() << "on_comboBoxCuesheetSelector_currentIndexChanged is about to load: " << cuesheetFilename;
        if (override_filename != "") {
            // qDebug() << "[load-cuesheets] Saving " << cuesheetFilename << " for " << override_filename;
            saveCuesheet(override_filename, cuesheetFilename);
        } else if (lyricsForDifferentSong && !patterOwnCuesheets.contains(cuesheetFilename)) {
            // ...but never save one of the loaded PATTER's own entries as the next singer's cuesheet:
            //   they share the peek dropdown, and only the singer's own cuesheets belong to it (issue #1808)
            // qDebug() << "[different-song] Saving " << cuesheetFilename << " for " << mp3ForDifferentCuesheet;
            saveCuesheet(mp3ForDifferentCuesheet, cuesheetFilename);
        }
        loadCuesheet(cuesheetFilename);

        // A different cuesheet may now load for that song, so its highlighted letter in the palette
        //   slots' Levels column may have changed.  While a song is loading, the dropdown just reflects
        //   the song's existing preference, so there is nothing new to show. (issue #1803)
        if (!loadingSong) {
            QString songWhoseCuesheetChanged = !override_filename.isEmpty() ? override_filename :
                                               lyricsForDifferentSong ? mp3ForDifferentCuesheet : currentMP3filenameWithPath;
            if (!songWhoseCuesheetChanged.isEmpty()) {
                updateAllPlaylistCurrentLevels(songWhoseCuesheetChanged);
            }
        }

        // Lyrics embedded in the song file itself cannot be edited: they live inside the audio
        //   file, and SquareDesk has nowhere to save an edit back to.  Disable the Unlock button
        //   rather than letting the user type into something that will silently discard their
        //   work.  This is per-SELECTION, so it has to be redone here on every dropdown change,
        //   not once per song alongside setVisible() in loadCuesheets() (issue #1740, item 5).
        bool embedded = isEmbeddedLyricsCuesheet(cuesheetFilename);
        ui->pushButtonEditLyrics->setEnabled(!embedded);
        ui->pushButtonEditLyrics->setToolTip(embedded ?
                    "Lyrics embedded in the song file itself cannot be edited" : "");

        // Update the Title field with the new cuesheet level (fix for issue #1510)
        // Only update if we're not in the middle of loading a song (to avoid duplicate suffixes)
        if (currentSongIsSinger && !flashCallsVisible && !loadingSong) {
            // First, remove any existing [L:xxx] suffix from currentSongTitle
            QRegularExpression regex(" \\[L:.*\\]$", QRegularExpression::CaseInsensitiveOption);
            currentSongTitle.replace(regex, "");

            // Get the newly selected cuesheet name (which includes the [L:xxx] suffix)
            QString cuesheetText = ui->comboBoxCuesheetSelector->currentText();

            // Extract the [L:xxx] suffix from the cuesheet name
            QRegularExpressionMatch match = regex.match(cuesheetText);
            if (match.hasMatch()) {
                QString levelStr = match.captured(0);
                currentSongTitle += levelStr; // Add the new level suffix to the title
            }

            // Update the display
            setNowPlayingLabelWithColor(currentSongTitle);
        }
    }
}

void MainWindow::on_menuLyrics_aboutToShow()
{
    // only allow Save if it's not a template, and the doc was modified
    ui->actionSave_Cuesheet->setEnabled(ui->textBrowserCueSheet->document()->isModified() && !loadedCuesheetNameWithPath.contains(".template.html"));
    ui->actionSave_Cuesheet_As->setEnabled(hasLyrics);  // Cuesheet > Save Cuesheet As... is enabled if there are lyrics
    ui->actionLyricsCueSheetRevert_Edits->setEnabled(ui->textBrowserCueSheet->document()->isModified());

    // qDebug() << "About to show:" << optionCurrentlyPressed;

    // Cuesheet > Explore Cuesheet Matching... dialog box option visible only when OPT is held down
    ui->actionExplore_Cuesheet_Matching->setVisible(true);
}

void MainWindow::on_actionLyricsCueSheetRevert_Edits_triggered(bool /*checked*/)
{
    on_comboBoxCuesheetSelector_currentIndexChanged(ui->comboBoxCuesheetSelector->currentIndex() + 100); // indicate that we do NOT want to check for being edited
}


void MainWindow::setCueSheetAdditionalControlsVisible(bool visible)
{
    setVisibleWidgetsInLayout(ui->verticalLayoutCueSheetAdditional, visible);
}

bool MainWindow::cueSheetAdditionalControlsVisible()
{
    return isVisibleWidgetsInLayout(ui->verticalLayoutCueSheetAdditional);
}
