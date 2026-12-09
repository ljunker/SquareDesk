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

// MainWindow, cuesheet editor: loading and saving cuesheets.

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"

#include <climits>

// This function is called to write out the tidied/semantically-processed HTML to a file.
// If SAVE or SAVE AS..., then the file is read in again from disk, in case there are round-trip problems.
//

// NOTE: must match the one in mainwindow.cpp (I'll fix this later)...
static const char *cuesheet_file_extensions[3] = { "htm", "html", "txt" };          // NOTE: must use Qt::CaseInsensitive compares for these

void MainWindow::writeCuesheet(QString filename)
{
//    qDebug() << "writeCuesheet: " << filename;
    // Guard against calling during shutdown/early startup
    if (!ui || !ui->textBrowserCueSheet) {
        return;
    }

    bool needs_extension = true;
    for (size_t i = 0; i < (sizeof(cuesheet_file_extensions) / sizeof(*cuesheet_file_extensions)); ++i)
    {
        // qDebug() << "writeCuesheet(): " << cuesheet_file_extensions[i];  // DEBUG
        QString ext(".");
        ext.append(cuesheet_file_extensions[i]);
        if (filename.endsWith(ext, Qt::CaseInsensitive))
        {
            needs_extension = false;
            break;
        }
    }
    if (needs_extension)
    {
        filename += ".html";
    }

    QFile file(filename);
    QDir d = QFileInfo(file).absoluteDir();
    QString directoryName = d.absolutePath();  // directory of the saved filename

    lastCuesheetSavePath = directoryName;

#define WRITETHEMODIFIEDLYRICSFILE
#ifdef WRITETHEMODIFIEDLYRICSFILE
    // if the 2-column view is displayed (e.g. Cuesheet > Save As while locked),
    //   save the real 1-column HTML, not the 2-column table
    QString editedCuesheet = cuesheetIsTwoColumnRendered ? cuesheetOneColumnHTML
                                                         : ui->textBrowserCueSheet->toHtml();
    QString postProcessedCuesheet = postProcessHTMLtoSemanticHTML(editedCuesheet);

    if (writeCuesheetHTML(filename, postProcessedCuesheet)) {
        QTextCursor cursor = ui->textBrowserCueSheet->textCursor();
        cursor.movePosition(QTextCursor::Start);  // move cursor to the start of the file after a save
    }
#else
                qDebug() << "************** SAVE FILE ***************";
                showHTML(__FUNCTION__);

                QString editedCuesheet = ui->textBrowserCueSheet->toHtml();
                qDebug().noquote() << "***** editedCuesheet to write:\n" << editedCuesheet;

//                QString postProcessedCuesheet = postProcessHTMLtoSemanticHTML(editedCuesheet);
//                qDebug().noquote() << "***** I AM THINKING ABOUT WRITING TO FILE postProcessed:\n" << postProcessedCuesheet;
#endif
}

// writes already-final cuesheet HTML to filename, and does the bookkeeping that every cuesheet save needs
//   (used by writeCuesheet() for the editor's contents, and by Magic Clean & Save for the converter's output (#1789))
//   returns false if the file could not be opened for writing
bool MainWindow::writeCuesheetHTML(const QString &filename, const QString &html)
{
    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }

    filewatcherShouldIgnoreOneFileSave = true;  // when we save it will trigger filewatcher, which
    //  will reorder the songTable.  We are adding the file to the pathStack manually, so there
    //  really is no need to trigger the filewatcher.

    // Make sure the destructor gets called before we try to load this file...
    {
        QTextStream stream( &file );
        stream << html;
        stream.flush();
    }
    file.close();

    updateCuesheetLevelInPathStack(filename); // (re-)detect this cuesheet's level, update/add its pathStackCuesheets entry, and refresh the Levels column if it's in use
    updateCuesheetSearchForOneCuesheet(filename); // refresh its text for ?call searches (and index it, if it's new) (Issue #1598)
    return true;
}

void MainWindow::on_pushButtonCueSheetEditSave_clicked()
{
//    QTextCursor tc = ui->textBrowserCueSheet->textCursor();  // save text cursor
//    qDebug() << "on_pushButtonCueSheetEditSave_clicked";
//    if (ui->textBrowserCueSheet->document()->isModified()) {  // FIX: document is always modified.
//        ui->textBrowserCueSheet->document()->setModified(false);  // has not been modified now
//    }

    QString cuesheetFilename = loadedCuesheetNameWithPath;
    // qDebug() << "******** on_pushButtonCueSheetEditSave_clicked is saving to:" << cuesheetFilename;

    // check for template editing, and make darn sure the user wants this!
    if (cuesheetFilename.contains(".template.")) {
        QMessageBox msgBox;

        msgBox.setText(QString("You are editing an existing template."));
        msgBox.setIcon(QMessageBox::Question);
        msgBox.setInformativeText("Are you SURE you want to save these changes, and overwrite the template?");
        msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
        msgBox.setDefaultButton(QMessageBox::Cancel);

        int ret = msgBox.exec();

        if (ret == QMessageBox::Cancel) {
            return;
        }
    }

    lockForEditing();    
    setInOutButtonState();

    saveLyrics();

//    ui->textBrowserCueSheet->setTextCursor(tc); // Reset the cursor after a save  // NOTE: THis doesn't seem to work in recent Qt versions. Always sets to end.
}

void MainWindow::on_pushButtonCueSheetEditSaveAs_clicked()
{
//    QTextCursor tc = ui->textBrowserCueSheet->textCursor();  // save text cursor

    //    qDebug() << "on_pushButtonCueSheetEditSaveAs_clicked";
    // saveLyricsAs sets cueSheetLoaded true which isn't what we want if creating patter lyrics
    bool prevCueSheetLoaded = cueSheetLoaded;
    saveLyricsAs();  // we probably want to save with a different name, so unlike "Save", this is always called here.
    cueSheetLoaded = prevCueSheetLoaded;
    lockForEditing();
    setInOutButtonState();

//    ui->textBrowserCueSheet->setTextCursor(tc); // Reset the cursor after a save
}

// LOAD A CUESHEET INTO THE EDITOR -------------------------------------------


void MainWindow::loadCuesheet(const QString cuesheetFilename)
{
    // qDebug() << "loadCuesheet: " << cuesheetFilename;
    //loadedCuesheetNameWithPath = ""; // nothing loaded yet
    cuesheetIsMagicCleaned = false;  // only an HTML cuesheet with the mark (below) counts as cleaned (#1789)

    // QUrl cuesheetUrl(QUrl::fromLocalFile(cuesheetFilename));
    if (cuesheetFilename.endsWith(".txt", Qt::CaseInsensitive)) {
        // text files are read in, converted to HTML, and sent to the Lyrics tab --------
        QFile f1(cuesheetFilename);
        f1.open(QIODevice::ReadOnly | QIODevice::Text);
        QTextStream in(&f1);
        QString html = txtToHTMLlyrics(in.readAll(), cuesheetFilename);
        ui->textBrowserCueSheet->setText(html);
        cueSheetLoaded = true;
        loadedCuesheetNameWithPath = cuesheetFilename;
        f1.close();
        maybeLoadCSSfileIntoTextBrowser(true); // for .txt files, yes use the SquareDesk CSS
    }
    else if (isEmbeddedLyricsCuesheet(cuesheetFilename)) {
        // lyrics embedded in the song file itself -------------
        //   .mp3 keeps them in an ID3v2 USLT frame, .m4a in the MP4 "\251lyr" atom; loadLyrics()
        //   knows the difference and both arrive here as plain text (issue #1740, item 5)
        QString embeddedLyrics = loadLyrics(cuesheetFilename);
        if (embeddedLyrics != "") {
            QString HTMLlyrics = txtToHTMLlyrics(embeddedLyrics, cuesheetFilename);
            QString html(HTMLlyrics);  // embed CSS, if found, since embedded lyrics are plain text
            ui->textBrowserCueSheet->setHtml(html);
            loadedCuesheetNameWithPath = cuesheetFilename;
            cueSheetLoaded = true;
            maybeLoadCSSfileIntoTextBrowser(false); // for embedded lyrics, use its embedded CSS, if any
        }
    } else {
        // regular HTML cuesheet -------------
        QFile f1(cuesheetFilename);

        // qDebug() << "READING: " << cuesheetFilename;

        QString cuesheet;
        if ( f1.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&f1);
            cuesheet = in.readAll();  // read the entire HTML file, assuming it exists

            // qDebug() << "============ Cuesheet ===============\n" << cuesheet;

            cuesheet.replace("\xB4","'");  // replace wacky apostrophe, which doesn't display well in QEditText

            // NOTE: o-umlaut is already translated (incorrectly) here to \xB4, too.  There's not much we
            //   can do with non UTF-8 HTML files that aren't otherwise marked as to encoding.

            // detect that this was a SquareDesk cuesheet
            QRegularExpressionMatch match1;
            bool containsSquareDeskVersion = cuesheet.contains(QRegularExpression("<!-- squaredesk:version = (\\d+.\\d+.\\d+) -->"), &match1);
            Q_UNUSED(containsSquareDeskVersion)

            bool containsMicrosoftHTML = cuesheet.contains("schemas-microsoft-com");

            maybeLoadCSSfileIntoTextBrowser(!containsMicrosoftHTML); // turn SquareDesk CSS OFF for MS WORD HTML files

            cuesheetSquareDeskVersion = match1.captured(1);

            // made by Magic Clean & Save, and not edited by hand since (a hand-edited save rebuilds the file
            //   from the QTextDocument, which drops all HTML comments, so this mark goes away) (#1789)
            cuesheetIsMagicCleaned = cuesheet.contains("<!-- squaredesk:cleaned");
//            qDebug() << "contains: " << containsSquareDeskVersion << match1.captured(1);

            // set the HTML for the cuesheet itself (must set CSS first)
            ui->textBrowserCueSheet->setHtml(cuesheet);
            cueSheetLoaded = true;
            loadedCuesheetNameWithPath = cuesheetFilename;
            f1.close();

            // showHTML(__FUNCTION__);  // DEBUG DEBUG DEBUG
        } else {
            cueSheetLoaded = false;
            loadedCuesheetNameWithPath = cuesheetFilename;
            qDebug() << "COULD NOT LOAD THE CUESHEET" << cuesheetFilename;
        }

    }

    ui->textBrowserCueSheet->document()->setModified(false);

    loadCuesheetSettings(loadedCuesheetNameWithPath);  // this cuesheet's own font size offset and auto-scroll state, if it has them (#1682, #1724)
    cuesheetIsTwoColumnRendered = false;  // fresh 1-column content was just loaded
    applyCuesheetColumnModeToView();      // re-render as 2 columns, if that mode is selected
    updateMagicCleanButton();

//    qDebug() << "scrolling to top now...";
//    int minScroll = ui->textBrowserCueSheet->verticalScrollBar()->minimum();
//    ui->textBrowserCueSheet->verticalScrollBar()->setValue(static_cast<int>(minScroll));
//    qDebug() << "VERTICAL SCROLL VALUE: " << ui->textBrowserCueSheet->verticalScrollBar()->value();

    // NEW: Let's NOT reset the margins, and let the embedded CSS do that....

//    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor); // select entire document
//    QTextBlockFormat fmt;       // = cursor.blockFormat(); // get format of current block
//    fmt.setTopMargin(0.0);
//    fmt.setBottomMargin(0.0);   // modify it
//    cursor.mergeBlockFormat(fmt); // set margins to zero for all blocks
//    cursor.movePosition(QTextCursor::Start);  // move cursor back to the start of the document

    ui->pushButtonEditLyrics->setChecked(false);  // locked for editing, in case this is just a change in the dropdown

    lockForEditing();
    setInOutButtonState();
}

// SAVE LYRICS ------------------------------
void MainWindow::saveLyrics()
{
    // Save cuesheet to the current cuesheet filename...
    RecursionGuard dialog_guard(inPreferencesDialog);

//    QString cuesheetFilename = ui->comboBoxCuesheetSelector->itemData(ui->comboBoxCuesheetSelector->currentIndex()).toString();
    QString cuesheetFilename = loadedCuesheetNameWithPath;
    // qDebug() << "******** saveLyrics is saving to:" << cuesheetFilename;

    // check for template editing, and make darn sure the user wants this!
    // if (cuesheetFilename.contains(".template.")) {
    //     QMessageBox msgBox;

    //     msgBox.setText(QString("You are editing an existing template."));
    //     msgBox.setIcon(QMessageBox::Question);
    //     msgBox.setInformativeText("Are you SURE you want to save these changes, and overwrite the template?");
    //     msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
    //     msgBox.setDefaultButton(QMessageBox::Cancel);

    //     int ret = msgBox.exec();

    //     if (ret == QMessageBox::Cancel) {
    //         return;
    //     }
    // }

    if (!cuesheetFilename.isNull())
    {
        // this needs to be done BEFORE the actual write, because the reload will cause a bogus "are you sure" message
        ui->pushButtonCueSheetEditSave->hide();   // the two save buttons are now invisible
        ui->pushButtonCueSheetEditSaveAs->hide();
        ui->pushButtonRevertEdits->hide();
        ui->pushButtonEditLyrics->show();  // and the "unlock for editing" button shows up!
        ui->pushButtonNewFromTemplate->show();  // and the "New..." button shows up again!

//        ui->actionSave->setEnabled(false);  // save is disabled to start out
        ui->actionSave_Cuesheet->setEnabled(false);  // if locked, we can't Cuesheet > Save Cuesheet

//        ui->actionSave_As->setEnabled(true);  // we can always Save As...
        ui->actionSave_Cuesheet_As->setEnabled(hasLyrics);  // we can always Cuesheet > Save Cuesheet As... if there are lyrics

        ui->actionPrint_Cuesheet->setEnabled(hasLyrics); // we can Cuesheet > Print Cuesheet if there are lyrics

        qApp->processEvents();  // repaint the button changes above now, before the potentially-slow write/level-recompute below

        filewatcherShouldIgnoreOneFileSave = true;  // set flag
        writeCuesheet(cuesheetFilename);            // this will NOT trigger FileWatcher (one time)

//        qDebug() << "saveLyrics is loading it again now...";
        loadCuesheets(currentMP3filenameWithPath, cuesheetFilename); // ignoring return value
        saveCurrentSongSettings();
    }
    setInOutButtonState();

}


void MainWindow::saveLyricsAs()
{
    // Ask me where to save it...
    RecursionGuard dialog_guard(inPreferencesDialog);
    QFileInfo fi(currentMP3filenameWithPath);

    if (lastCuesheetSavePath.isEmpty()) {
        lastCuesheetSavePath = musicRootPath + "/lyrics";
    }

    loadedCuesheetNameWithPath = lastCuesheetSavePath + "/" + fi.baseName().replace(QRegularExpression("\\(.*\\)"),"").simplified() + ".html";

    // qDebug() << "loadedCuesheetNameWithPath: " << loadedCuesheetNameWithPath;

    // choose the next name in the series (this won't be done, if we came from a template)
    QString cuesheetBase = loadedCuesheetNameWithPath
            .replace(QRegularExpression("\\.html$"),"")        // remove extension, e.g. ".html"
            .replace(QRegularExpression("\\(.*\\)"),"")        // remove parens, e.g. AAA 123 - Foo Bar (NM).mp3
            .simplified();                                     // trim and consolidate whitespace

    QString maybeFilename = nextNumberedCuesheetFilename(cuesheetBase);  // prefer HTML extension rather than HTM

    QString filename = QFileDialog::getSaveFileName(this,
                                                    tr("Save"), // TODO: this could say Lyrics or Patter
                                                    maybeFilename,
                                                    tr("HTML (*.html *.htm)"));
    if (!filename.isNull())
    {
        // this needs to be done BEFORE the actual write, because the reload will cause a bogus "are you sure" message
        lockForEditing();
        filewatcherShouldIgnoreOneFileSave = true;  // set flag so that Filewatcher is NOT triggered (one time)
        writeCuesheet(filename);            // this will NOT trigger FileWatcher

//        qDebug() << "saveLyricsAs is loading it again now...";
        loadCuesheets(currentMP3filenameWithPath, filename); // ignoring return value
        saveCurrentSongSettings();
    }
}

// the next free name in a cuesheet's numbered series, given its base (full path, no extension):
//   "<base>.html" if neither "<base>.htm[l]" nor any "<base>.<N>.htm[l]" exists yet,
//   otherwise "<base>.<highest N + 1>.html" (an unnumbered "<base>.htm[l]" counts as N = 1)
//   Used by Save As... (default name) and by Magic Clean & Save (#1789).
QString MainWindow::nextNumberedCuesheetFilename(const QString &cuesheetBase)
{
    // find the highest-numbered "<base>.<N>.htm[l]" file already on disk, regardless of whether
    // the unnumbered "<base>.htm[l]" file exists (it might not, if only numbered versions remain)
    QFileInfo baseFi(cuesheetBase);
    QDir dir(baseFi.absolutePath());
    QRegularExpression numberedRegExp("^" + QRegularExpression::escape(baseFi.fileName()) + "\\.([0-9]+)\\.html?$",
                                       QRegularExpression::CaseInsensitiveOption);
    int highestN = 0;
    const QStringList existingFiles = dir.entryList(QDir::Files);
    for (const QString &existingFile : existingFiles) {
        QRegularExpressionMatch m = numberedRegExp.match(existingFile);
        if (m.hasMatch()) {
            highestN = qMax(highestN, m.captured(1).toInt());
        }
    }

    if (highestN > 0) {
        return cuesheetBase + "." + QString::number(highestN + 1) + ".html";
    } else if (QFileInfo::exists(cuesheetBase + ".html") || QFileInfo::exists(cuesheetBase + ".htm")) {
        return cuesheetBase + ".2.html";
    }
    return cuesheetBase + ".html";
}
