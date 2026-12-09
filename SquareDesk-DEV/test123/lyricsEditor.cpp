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

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "songlistmodel.h"
#include "ui_mainwindow.h"
#include "utility.h"
#include "selectionretainer.h"
#include "cuesheetconverter.h"

#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextBlock>
#include <QTextTable>
#include <QScrollBar>
#include <QStyle>
#include <QToolButton>
#include <climits>

// START LYRICS EDITOR STUFF

// RESOURCE FILES ----------------------------------------------
// get a resource file, and return as string or "" if not found
QString MainWindow::getResourceFile(QString s) {

#if defined(Q_OS_MAC)
    // path of the template embedded in the App itself -------
    QString appPath = QApplication::applicationFilePath();
    QString resourcePath = appPath + "/Contents/Resources/" + s;
    resourcePath.replace("Contents/MacOS/SquareDesk/",""); // this is now the SECOND place to try

    // first let's look in the lyrics/templates folder, if present, use that one -----
    QString firstTryPath = musicRootPath + "/lyrics/templates/" + s;
    QFileInfo firstTryCheck(firstTryPath);
    if (firstTryCheck.exists()) {
        resourcePath = firstTryPath; // use this one
    } // else use the one in the app itself

    // // path of the optional user-specified template, which overrides the default template --------
    // // s is of the form "<type>.template.html", so first we split it into its component parts
    // QStringList parts = s.split(".");
    // QString userTemplateOverridePath = musicRootPath + "/" + parts[0] + "/" + s;

    // QFileInfo checkFile(userTemplateOverridePath);
    // if (checkFile.exists()) {
    //     resourcePath = userTemplateOverridePath;  // use user-specified template instead of default
    // }

#else
    QString resourcePath = s;

    // Linux

    // path of the optional user-specified template, which overrides the default template --------
    // s is of the form "<type>.template.html", so first we split it into its component parts
    QStringList parts = s.split(".");
    QString userTemplateOverridePath = musicRootPath + "/" + parts[0] + "/" + s;

    QStringList paths;
    paths.append(userTemplateOverridePath); // NOTE: I HAVE NOT TESTED THIS LINUX VERSION.
    paths.append(QApplication::applicationFilePath());
    paths.append("/usr/share/SquareDesk");
    paths.append(".");

    for (auto path : paths)
    {
        QString filename(path + "/" + s);
        QFileInfo check_file(filename);
        if (check_file.exists() && check_file.isFile())
        {
            resourcePath = s;
            break;
        }
    }
#endif

    QString fileContents;

    QFile file(resourcePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qDebug() << "Could not open '" + s + "' file.";
        qDebug() << "looked here:" << resourcePath;
        return("");  // NOTE: early return, couldn't find file we wanted
    } else {
        fileContents = file.readAll();
        file.close();
    }
    return(fileContents);
}

// DEBUG -------------------------------------------------------
void MainWindow::showHTML(QString fromWhere) {
    Q_UNUSED(fromWhere)
    qDebug() << "***** showHTML(" << fromWhere << "):\n";

    QString editedCuesheet = ui->textBrowserCueSheet->toHtml();
    qDebug().noquote() << "***** NON-processed HTML is:\n" << editedCuesheet;

    QString pEditedCuesheet = postProcessHTMLtoSemanticHTML(editedCuesheet);
    qDebug().noquote() << "***** Post-processed HTML will be:\n" << pEditedCuesheet;
}

// BUTTON HANDLING ----------------------------------------------
void MainWindow::setInOutButtonState() {
    bool checked = ui->pushButtonEditLyrics->isChecked();
    if (!prefsManager.GetInOutEditingOnlyWhenLyricsUnlocked())
        checked = true;

    ui->pushButtonSetIntroTime->setEnabled(checked);
    ui->pushButtonSetOutroTime->setEnabled(checked);
    ui->dateTimeEditIntroTime->setEnabled(checked);
    ui->dateTimeEditOutroTime->setEnabled(checked);
}

void MainWindow::lockForEditing() {
    ui->pushButtonCueSheetEditSave->hide();   // the two save buttons are now invisible
    ui->actionSave_Cuesheet->setEnabled(false);  // if locked, we can't Cuesheet > Save Cuesheet

    ui->pushButtonCueSheetEditSaveAs->hide();
    ui->actionSave_Cuesheet_As->setEnabled(hasLyrics); // we can Cuesheet > Save Cuesheet As if there are lyrics

    ui->pushButtonRevertEdits->hide();

    ui->actionPrint_Cuesheet->setEnabled(hasLyrics); // we can Cuesheet > Print Cuesheet if there are lyrics

    ui->pushButtonEditLyrics->show();        // and the "unlock for editing" button is now visible
    ui->pushButtonNewFromTemplate->show();   // and the "New..." button is now visible
//    ui->actionSave->setEnabled(false);      // save is disabled now
//    ui->actionSave_As->setEnabled(false);  // save as... is also disabled now

    ui->comboBoxCuesheetSelector->setDisabled(false); // when we are locked (not editing), we CAN change the cuesheet!

    cuesheetIsUnlockedForEditing = false;
    updateMagicCleanButton();
}

void MainWindow::on_pushButtonEditLyrics_toggled(bool checkState)
{
//    qDebug() << "on_pushButtonEditLyrics_toggled" << checkState;
    QString cuesheetFilename = ui->comboBoxCuesheetSelector->itemData(ui->comboBoxCuesheetSelector->currentIndex()).toString();
    bool haveCuesheet = !cuesheetFilename.isEmpty();

    if (!haveCuesheet) {
        QMessageBox msgBox;
        msgBox.setText("No cuesheets exist for this song.");
        msgBox.setInformativeText("Try clicking on the NEW button, and then choose a template.  Save it with "
                                  "a pathname that matches this song's filename (which is the default), and you'll be able to "
                                  "click the 'Unlock for Editing' button to edit.");
        msgBox.setIcon(QMessageBox::Warning);
        msgBox.exec();
        return;
    }

    bool checked = (checkState != Qt::Unchecked);

    ui->pushButtonCueSheetEditTitle->setEnabled(checked);
    ui->pushButtonCueSheetEditLabel->setEnabled(checked);
    ui->pushButtonCueSheetEditArtist->setEnabled(checked);
    ui->pushButtonCueSheetEditHeader->setEnabled(checked);
    ui->pushButtonCueSheetEditLyrics->setEnabled(checked);

    ui->pushButtonCueSheetEditBold->setEnabled(checked);
    ui->pushButtonCueSheetEditItalic->setEnabled(checked);

    ui->actionBold->setEnabled(checked);
    ui->actionItalic->setEnabled(checked);

    ui->pushButtonCueSheetClearFormatting->setEnabled(checked);

    if (checked) {

        restoreCuesheetOneColumn();  // editing is always done in the real 1-column document

        cuesheetIsUnlockedForEditing = true;
        ui->comboBoxCuesheetSelector->setDisabled(true); // when we are editing, cannot change the cuesheet!

        // unlocked now, so must set up button state, too
//        qDebug() << "setting up button state using lastKnownTextCharFormat...";
        on_textBrowserCueSheet_currentCharFormatChanged(lastKnownTextCharFormat);
        ui->textBrowserCueSheet->setFocusPolicy(Qt::ClickFocus);  // now it can get focus
        if (haveCuesheet) {
            ui->pushButtonCueSheetEditSave->show();   // the save button conditionally visible
            ui->actionSave_Cuesheet->setEnabled(true); // we can Cuesheet > Save Cuesheet if there is a cuesheet

            ui->pushButtonCueSheetEditSaveAs->show();

            ui->pushButtonRevertEdits->show();   // the save button conditionally visible
        }
        ui->actionSave_Cuesheet_As->setEnabled(hasLyrics); // we can Cuesheet > Save Cuesheet As... if there are lyrics

        ui->actionPrint_Cuesheet->setEnabled(hasLyrics); // we can Cuesheet > Print Cuesheet if there are lyrics

        ui->pushButtonEditLyrics->hide();       // and this button goes away, because we're editing now
        ui->pushButtonNewFromTemplate->hide();  // and this button goes away, because we're editing now

//        ui->actionSave->setEnabled(haveCuesheet);  // save is enabled if there is a cuesheet
//        ui->actionSave_As->setEnabled(true);  // save as... is enabled now

    } else {
        ui->textBrowserCueSheet->clearFocus();  // if the user locks the editor, remove focus
        ui->textBrowserCueSheet->setFocusPolicy(Qt::NoFocus);  // and don't allow it to get focus

        applyCuesheetColumnModeToView();  // back to 2-column view (with any unsaved edits), if that mode is selected
    }

    updateMagicCleanButton();
    setInOutButtonState();
}

void MainWindow::on_textBrowserCueSheet_selectionChanged()
{
    if (ui->pushButtonEditLyrics->isChecked()) {
        // if editing is enabled:
        if (ui->textBrowserCueSheet->textCursor().hasSelection()) {
            // if it has a non-empty selection, then set the buttons based on what the selection contains
            int selContains = currentSelectionContains();
//            qDebug() << "currentSelectionContains: " << selContains;

            ui->pushButtonCueSheetEditTitle->setChecked(selContains & titleBit);
            ui->pushButtonCueSheetEditLabel->setChecked(selContains & labelBit);
            ui->pushButtonCueSheetEditArtist->setChecked(selContains & artistBit);
            ui->pushButtonCueSheetEditHeader->setChecked(selContains & headerBit);
            ui->pushButtonCueSheetEditLyrics->setChecked(selContains & (lyricsBit | lyrics2Bit | lyrics3Bit));
        } else {
            // else, base the button state on the charformat at the current cursor position
            QTextCharFormat tcf = ui->textBrowserCueSheet->textCursor().charFormat();

            //        qDebug() << "tell me about: " << tcf.font();
            //        qDebug() << "foreground: " << tcf.foreground();
            //        qDebug() << "background: " << tcf.background();
            //        qDebug() << "family: " << tcf.font().family();
            //        qDebug() << "point size: " << tcf.font().pointSize();
            //        qDebug() << "pixel size: " << tcf.font().pixelSize();

            charsType c = FG_BG_to_type(tcf.foreground().color(), tcf.background().color());
//            qDebug() << "empty selection, charsType: " << c;

            ui->pushButtonCueSheetEditTitle->setChecked(c == TitleChars);
            ui->pushButtonCueSheetEditLabel->setChecked(c == LabelChars);
            ui->pushButtonCueSheetEditArtist->setChecked(c == ArtistChars);
            ui->pushButtonCueSheetEditHeader->setChecked(c == HeaderChars);
            ui->pushButtonCueSheetEditLyrics->setChecked(c == LyricsChars || c == Lyrics2Chars || c == Lyrics3Chars);
        }
    } else {
        // if editing is disabled, all the buttons are disabled.
//        qDebug() << "selection, but editing is disabled.";
        ui->pushButtonCueSheetEditTitle->setChecked(false);
        ui->pushButtonCueSheetEditLabel->setChecked(false);
        ui->pushButtonCueSheetEditArtist->setChecked(false);
        ui->pushButtonCueSheetEditHeader->setChecked(false);
        ui->pushButtonCueSheetEditLyrics->setChecked(false);
    }
    setInOutButtonState();
}

static void setSelectedTextToClass(QTextEdit *editor, QString blockClass)
{
//    qDebug() << "setSelectedTextToClass: " << blockClass;
    SelectionRetainer retainer(editor);
    QTextCursor cursor = editor->textCursor();

    if (!cursor.hasComplexSelection())
    {
        // TODO: remove <SPAN class="title"></SPAN> from entire rest of the document (title is a singleton)
        QString selectedText = cursor.selectedText();
        if (selectedText.isEmpty())
        {
            // if cursor is not selecting any text, make the change apply to the entire line (vs block)
            cursor.movePosition(QTextCursor::StartOfLine);
            cursor.movePosition(QTextCursor::EndOfLine, QTextCursor::KeepAnchor);
            selectedText = cursor.selectedText();
//            qDebug() << "setSelectedTestToClass: " << selectedText;
        }

        if (!selectedText.isEmpty())  // this is not redundant.
        {
            cursor.beginEditBlock(); // start of grouping for UNDO purposes
            cursor.removeSelectedText();
            QString newText = "<SPAN class=\"" + blockClass + "\">" + selectedText.toHtmlEscaped() + "</SPAN>";
//            qDebug() << "newText before: " << newText;
            newText = newText.replace(QChar(0x2028),"</SPAN><BR><SPAN class=\"" + blockClass + "\">");  // 0x2028 = Unicode Line Separator
//            qDebug() << "newText after: " << newText;
            cursor.insertHtml(newText);
            cursor.endEditBlock(); // end of grouping for UNDO purposes
        }


    } else {
        // this should only happen for tables, which we really don't support yet.
        qDebug() << "Sorry, on_pushButtonCueSheetEdit...: " + blockClass + ": Title_toggled has complex selection...";
    }
}

void MainWindow::on_pushButtonCueSheetEditHeader_clicked(bool /* checked */)
{
    if (!cuesheetEditorReactingToCursorMovement)
    {
        setSelectedTextToClass(ui->textBrowserCueSheet, "hdr");
    }
//    showHTML(__FUNCTION__);
}

void MainWindow::on_pushButtonCueSheetEditItalic_toggled(bool checked)
{
    if (!cuesheetEditorReactingToCursorMovement)
    {
        ui->textBrowserCueSheet->setFontItalic(checked);
    }
//    showHTML(__FUNCTION__);
}

void MainWindow::on_pushButtonCueSheetEditBold_toggled(bool checked)
{
    if (!cuesheetEditorReactingToCursorMovement)
    {
        ui->textBrowserCueSheet->setFontWeight(checked ? QFont::Bold : QFont::Normal);
    }
//    showHTML(__FUNCTION__);
}


void MainWindow::on_pushButtonCueSheetEditTitle_clicked(bool checked)
{
    Q_UNUSED(checked)
    if (!cuesheetEditorReactingToCursorMovement)
    {
        setSelectedTextToClass(ui->textBrowserCueSheet, "title");
    }
//    showHTML(__FUNCTION__);
}

void MainWindow::on_pushButtonCueSheetEditArtist_clicked(bool checked)
{
    Q_UNUSED(checked)
    if (!cuesheetEditorReactingToCursorMovement)
    {
        setSelectedTextToClass(ui->textBrowserCueSheet, "artist");
    }
//    showHTML(__FUNCTION__);
}

void MainWindow::on_pushButtonCueSheetEditLabel_clicked(bool checked)
{
    Q_UNUSED(checked)
    if (!cuesheetEditorReactingToCursorMovement)
    {
        setSelectedTextToClass(ui->textBrowserCueSheet, "label");
    }
//    showHTML(__FUNCTION__);
}

void MainWindow::on_pushButtonCueSheetEditLyrics_clicked(bool checked)
{
    Q_UNUSED(checked)
    if (!cuesheetEditorReactingToCursorMovement)
    {
        // OPTION-click (Alt) = alternate lyrics highlighting (e.g. second singer in a duet), issue #1660
        // SHIFT-OPTION-click = second alternate lyrics highlighting (lyrics3)
        Qt::KeyboardModifiers mods = QApplication::keyboardModifiers();
        if ((mods & Qt::AltModifier) && (mods & Qt::ShiftModifier)) {
            setSelectedTextToClass(ui->textBrowserCueSheet, "lyrics3");
        } else if (mods & Qt::AltModifier) {
            setSelectedTextToClass(ui->textBrowserCueSheet, "lyrics2");
        } else {
            setSelectedTextToClass(ui->textBrowserCueSheet, "lyrics");
        }
    }
//    showHTML(__FUNCTION__);
}

int MainWindow::currentSelectionContains() {
    int result = 0;
    QTextCursor cursor = ui->textBrowserCueSheet->textCursor();
    QString theHTML = cursor.selection().toHtml();

//    qDebug() << "\n*****selection (rich text):\n " << theHTML << "\n";

    // NOTE: This code depends on using a special cuesheet2.css file...
    if (theHTML.contains("color:#010101")) {
        result |= titleBit;
    }
    if (theHTML.contains("color:#60c060")) {
        result |= labelBit;
    }
    if (theHTML.contains("color:#0000ff")) {
        result |= artistBit;
    }
    if (theHTML.contains("color:#ff0002")) {
        result |= headerBit;
    }
    if (theHTML.contains("color:#030303")) {
        result |= lyricsBit;
    }
    if (theHTML.contains("color:#040404")) {
        result |= lyrics2Bit;
    }
    if (theHTML.contains("color:#050505")) {
        result |= lyrics3Bit;
    }
    if (theHTML.contains("color:#000000")) {
        result |= noneBit;
    }

    return (result);
}

void MainWindow::on_pushButtonCueSheetClearFormatting_clicked()
{
//    qDebug() << "on_pushButtonCueSheetClearFormatting_clicked";
        SelectionRetainer retainer(ui->textBrowserCueSheet);
        QTextCursor cursor = ui->textBrowserCueSheet->textCursor();

//        qDebug() << "\n***** CURSOR: " << cursor.selectionStart() << cursor.selectionEnd() << cursor.position() << cursor.atEnd();

        // now look at it as HTML
        QString selected = cursor.selection().toHtml();
//        qDebug() << "\n***** initial selection (HTML): " << selected;

        // Qt gives us a whole HTML doc here.  Strip off all the parts we don't want.
        QRegularExpression startSpan("<span.*>", QRegularExpression::InvertedGreedinessOption);  // don't be greedy!
//        startSpan.setMinimal(true);  // don't be greedy!

        selected.replace(QRegularExpression("<.*<!--StartFragment-->"),"")
                .replace(QRegularExpression("<!--EndFragment-->.*</html>"),"")
                .replace(startSpan,"")
                .replace("</span>","")
                ;
//        qDebug() << "current replacement: " << selected;

        // SUPER CLEAN -------
        if (cursor.selectionStart() == 0 && cursor.atEnd()) {
            // selection starts at beginning of file (position 0), and cursor is at end of file, means everything in the file is selected
            //   if this is the case, let's do a SUPER CLEAN to get rid of all formatting from say MS Word or OpenOffice.
//            qDebug() << "BEFORE CLEANING: '" << selected << "'";
            selected
                    .replace(QRegularExpression("<HEAD>.*</HEAD>", QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::InvertedGreedinessOption), "") // delete <head> section
                    .replace(QRegularExpression("<BR *>",  QRegularExpression::CaseInsensitiveOption), "|BRBRBR|") // preserve line breaks
                    .replace(QRegularExpression("<BR */>", QRegularExpression::CaseInsensitiveOption), "|BRBRBR|")
                    .replace(QRegularExpression("<.*>", QRegularExpression::InvertedGreedinessOption), "") // delete ALL TAGS
                    .replace("|BRBRBR|", "<BR>") // restore line breaks
                    .replace(QRegularExpression("^(<BR>)+"), "")    // delete extra BR's at the start of the file
                    .replace(QRegularExpression("^\n+"), "")        // delete extra NL's at the start of the file
                    .replace("\n", "<BR>\n")     // restore line breaks
                    ;
//            qDebug() << "SUPER CLEANED: '" << selected << "'";
        }

        // WARNING: this has a dependency on internal cuesheet2.css's definition of BODY text.
        QString HTMLreplacement =
                "<span style=\" font-family:'Verdana'; font-size:large; color:#000000;\">" +
                selected +
                "</span>";

//        qDebug() << "\n***** HTMLreplacement: " << HTMLreplacement;

        cursor.beginEditBlock(); // start of grouping for UNDO purposes
        cursor.removeSelectedText();  // remove the rich text...
//        cursor.insertText(selected);  // ...and put back in the stripped-down text
        cursor.insertHtml(HTMLreplacement);  // ...and put back in the stripped-down text
        cursor.endEditBlock(); // end of grouping for UNDO purposes
}

// Knowing what the FG and BG colors are (from internal cuesheet2.css) allows us to determine the character type
// The parsing code below looks at FG and BG in a very specific order.  Be careful if making changes.
// The internal cuesheet2.css file is also now fixed.  If you change colors there, you'll break editing.
//

MainWindow::charsType MainWindow::FG_BG_to_type(QColor fg, QColor bg) {
    Q_UNUSED(bg)
//    qDebug() << "fg: " << fg.blue() << ", bg: " << bg.blue();
    return(static_cast<charsType>(fg.blue()));  // the blue channel encodes the type
}

void MainWindow::on_textBrowserCueSheet_currentCharFormatChanged(const QTextCharFormat & f)
{
//    qDebug() << "on_textBrowserCueSheet_currentCharFormatChanged" << f;

    RecursionGuard guard(cuesheetEditorReactingToCursorMovement);

    ////    ui->pushButtonCueSheetEditHeader->setChecked(f.fontPointSize() == 14);

    ui->pushButtonCueSheetEditItalic->setChecked(f.fontItalic());
    ui->pushButtonCueSheetEditBold->setChecked(f.fontWeight() == QFont::Bold);

//    if (f.isCharFormat()) {
//        QTextCharFormat tcf = (QTextCharFormat)f;
////        qDebug() << "tell me about: " << tcf.font();
////        qDebug() << "foreground: " << tcf.foreground();
////        qDebug() << "background: " << tcf.background();
////        qDebug() << "family: " << tcf.font().family();
////        qDebug() << "point size: " << tcf.font().pointSize();
////        qDebug() << "pixel size: " << tcf.font().pixelSize();

//        charsType c = FG_BG_to_type(tcf.foreground().color(), tcf.background().color());
////        qDebug() << "charsType: " << c;

    lastKnownTextCharFormat = f;  // save it away for when we unlock editing
}

// MAGIC CLEAN & SAVE (#1789) ------------------------------
// Converts the current cuesheet FILE (not the editor's copy, which QTextEdit has already flattened)
//   into clean SquareDesk format, saves that as the next numbered cuesheet right next to the
//   original (which is never touched), and makes it the current/preferred cuesheet for this song.
void MainWindow::on_pushButtonCueSheetMagicClean_clicked()
{
    RecursionGuard dialog_guard(inPreferencesDialog);

    QString sourceFilename = loadedCuesheetNameWithPath;

    QFile in(sourceFilename);
    if (!in.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Magic Clean & Save",
                             QString("Could not read the cuesheet:\n%1").arg(sourceFilename));
        return;
    }
    QString sourceHTML = CuesheetConverter::decode(in.readAll());
    in.close();

    QFileInfo sourceFi(sourceFilename);
    CuesheetConverter::Result r = CuesheetConverter::convert(sourceHTML, CuesheetConverter::Mode::Auto,
                                                             VERSIONSTRING, true, sourceFi.fileName());
    for (const QString &w : std::as_const(r.warnings)) {
        qDebug() << "Magic Clean & Save:" << sourceFi.fileName() << ":" << w;
    }

    // same folder and name as the original, minus any ".<N>", so "Foo.2.html" -> "Foo.3.html", not "Foo.2.2.html"
    QString cuesheetBase = sourceFi.absolutePath() + "/" +
                           sourceFi.completeBaseName().remove(QRegularExpression("\\.[0-9]+$"));
    QString cleanFilename = nextNumberedCuesheetFilename(cuesheetBase);

    if (!writeCuesheetHTML(cleanFilename, r.html)) {
        QMessageBox::warning(this, "Magic Clean & Save",
                             QString("Could not save the cleaned cuesheet:\n%1").arg(cleanFilename));
        return;
    }

    loadCuesheets(currentMP3filenameWithPath, cleanFilename); // shows it, and adds it to the dropdown (ignoring return value)
    saveCurrentSongSettings();                                // and it's now this song's preferred cuesheet

    ui->statusBar->showMessage(QString("Magic Clean & Save: saved %1 (%2)").arg(QFileInfo(cleanFilename).fileName(), r.info));
}

// Magic Clean & Save is only possible for an HTML cuesheet file of THIS song, while locked (#1789)
void MainWindow::updateMagicCleanButton()
{
    if (!ui || !ui->pushButtonCueSheetMagicClean) {
        return;
    }

    static const QString kMagicCleanTip("Magic Clean & Save: convert this cuesheet to clean SquareDesk format, "
                                        "and save it as a new cuesheet next to the original");
    QString filename = loadedCuesheetNameWithPath;
    QString whyNot;
    if (filename.isEmpty() || !cueSheetLoaded || isEmbeddedLyricsCuesheet(filename) ||
        !QRegularExpression("\\.html?$", QRegularExpression::CaseInsensitiveOption).match(filename).hasMatch() ||
        !QFileInfo::exists(filename)) {
        whyNot = "there is no HTML cuesheet file loaded";
    } else if (cuesheetIsUnlockedForEditing) {
        whyNot = "the cuesheet is unlocked for editing (save or revert first)";
    } else if (filename.contains(".template.")) {
        whyNot = "this is a template";
    } else if (lyricsForDifferentSong || cuesheetIsPeekedFromNextSong) {
        whyNot = "this cuesheet belongs to a different song";
    } else if (cuesheetIsMagicCleaned) {
        whyNot = "this cuesheet was already made by Magic Clean & Save "
                 "(edit and save it by hand to make Magic Clean available again)";
    }

    ui->pushButtonCueSheetMagicClean->setEnabled(whyNot.isEmpty());
    ui->pushButtonCueSheetMagicClean->setToolTip(whyNot.isEmpty() ? kMagicCleanTip
                                                                  : kMagicCleanTip + "\n\nNot available, because " + whyNot + ".");
}

// =============================================
void MainWindow::on_actionBold_triggered()
{
    bool isBoldNow = ui->pushButtonCueSheetEditBold->isChecked();
    bool isEditable = ui->pushButtonEditLyrics->isChecked();
    if (isEditable) {
        ui->textBrowserCueSheet->setFontWeight(isBoldNow ? QFont::Normal : QFont::Bold);
    }
}

void MainWindow::on_actionItalic_triggered()
{
    bool isItalicsNow = ui->pushButtonCueSheetEditItalic->isChecked();
    bool isEditable = ui->pushButtonEditLyrics->isChecked();
    if (isEditable) {
        ui->textBrowserCueSheet->setFontItalic(!isItalicsNow);
    }
}

// ===============================================
void MainWindow::customLyricsMenuRequested(QPoint pos) {
    Q_UNUSED(pos)

    if (loadedCuesheetNameWithPath != "" && !loadedCuesheetNameWithPath.contains(".template.html")) {
        // context menu is available, only if we have loaded a cuesheet
        QMenu *menu = new QMenu(this);

        menu->setProperty("theme", currentThemeString);

    if (ui->pushButtonEditLyrics->isChecked()) {
        menu->addAction( "Cut", this, SLOT (cutIt()) );
        menu->addAction( "Copy", this, SLOT (copyIt()) );
        menu->addAction( "Paste", this, SLOT (pasteIt()) );
        menu->addAction( "Smart Paste", this, SLOT (smartPasteIt()) );
        menu->addSeparator();
        menu->addAction( "Select Line", this, SLOT (selectLine()) );
        menu->addAction( "Select Section", this, SLOT (selectSection()) );
        if (ui->textBrowserCueSheet->textCursor().hasSelection()) {
            menu->addSeparator();
            menu->addAction( "Swap Heads and Sides within selection" , this , SLOT (swapHeadsAndSidesInSelection()) );
        }
        menu->addSeparator();
    }

#if defined(Q_OS_MAC)
        menu->addAction( "Reveal in Finder" , this , SLOT (revealLyricsFileInFinder()) );
#endif

#if defined(Q_OS_LINUX)
        menu->addAction( "Open containing folder" , this , SLOT (revealLyricsFileInFinder()) );
#endif

        menu->popup(QCursor::pos());
        menu->exec();

        delete(menu);
    }
}

void MainWindow::selectLine(){
    ui->textBrowserCueSheet->moveCursor(QTextCursor::StartOfLine, QTextCursor::MoveAnchor);
    ui->textBrowserCueSheet->moveCursor(QTextCursor::EndOfLine, QTextCursor::KeepAnchor);
}

void MainWindow::copyIt(){
    ui->textBrowserCueSheet->copy();
}

void MainWindow::pasteIt() {
    ui->textBrowserCueSheet->paste();
}

void MainWindow::smartPasteIt() {
    ui->textBrowserCueSheet->smartPaste();
}

void MainWindow::cutIt() {
    ui->textBrowserCueSheet->cut();
}

// Select which section the cursor is in.
// Return true if sucessful.  Otherwise the problem might be that the cuesheet
// was not [re-]formatted by SquareDesk.  Often just doing a Save will fix this.
bool MainWindow::getSectionLimits(int &sectionStart, int &sectionEnd) {
    QTextCursor cursor(ui->textBrowserCueSheet->textCursor());
    QString html;
    int initalPos = cursor.position();

    sectionStart = 0;
    sectionEnd = 0;
    ui->statusBar->showMessage("");
    // Find beginning of section by searching backwards for a header.
    while (true) {
        cursor.select(QTextCursor::LineUnderCursor);
        html = cursor.selection().toHtml();
        if (html.contains("color:#ff0002")) {
            // qDebug() << "This line is a header!" << cursor.selectedText()
            cursor.movePosition(QTextCursor::StartOfLine);
            sectionStart = cursor.position();
            break;
        } else {
            bool ok = cursor.movePosition(QTextCursor::StartOfLine) &&
                cursor.movePosition(QTextCursor::PreviousWord);
            if (!ok) {
                // If you get here, the cuesheet is probably not formatted by us.
                // qDebug() << "Could not move further";
                break;
            }
        }
    }
    // Now find the end of the section by searching forwards.
    cursor.setPosition(initalPos);  // Where we started from
    cursor.movePosition(QTextCursor::EndOfLine);
    int endOfLastLine = cursor.position();
    // Search forward until find another header section, or the end.
    while (true) {
        cursor.movePosition(QTextCursor::EndOfLine);
        bool ok = cursor.movePosition(QTextCursor::NextWord);
        if (ok) {
            cursor.select(QTextCursor::LineUnderCursor);
            html = cursor.selection().toHtml();
            if (html.contains("color:#ff0002")) {
                // qDebug() << "This line is a header!" << cursor.selectedText();
                sectionEnd = endOfLastLine;
                break;
            } else {
                QString text = cursor.selection().toPlainText();
                if (text.length() > 0) {
                    endOfLastLine = cursor.position();
                }
            }
        } else {
            // Could not move further, we must be at the end.
            sectionEnd = endOfLastLine;
            break;
        }
    }
    return sectionStart > 0 && sectionEnd > 0;
}

// Set the current selection to the section where the cursor is.
void MainWindow::selectSection(){
    int sectionStart, sectionEnd;
    if (getSectionLimits(sectionStart, sectionEnd)) {
        QTextCursor cursor(ui->textBrowserCueSheet->textCursor());
        cursor.setPosition(sectionStart, QTextCursor::MoveAnchor);
        cursor.setPosition(sectionEnd, QTextCursor::KeepAnchor);
        ui->textBrowserCueSheet->setTextCursor(cursor);
        ui->statusBar->showMessage("");
    } else {
        // qDebug() << "Could not determine limits of section";
        ui->statusBar->showMessage("Could not determine limits of section, try saving cuesheet and trying again.");
    }
}

void MainWindow::swapHeadsAndSidesInSelection() {
    QTextCursor cursor(ui->textBrowserCueSheet->textCursor());
    QRegularExpression headsOrSidesRegExp("\\b(head|side)s?\\b",
                                    QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch match;
    QString text = cursor.selection().toHtml();
    
    // qDebug() << "Before:" << text;
    // qDebug() << text;
    int pos = 0;
    while (pos < text.length()) {
        match = headsOrSidesRegExp.match(text, pos);
        if (match.hasMatch()) {
            int whereFound = match.capturedStart(1);
            QString found = match.captured(1);
            // We want to swap heads with sides, but to keep the existing case
            // we transfer a lowercase replacement into the correct case version.
            QString lcReplace;
            if (found.toLower() == "head") {
                lcReplace = "side";
            } else {
                lcReplace = "head";
            }
            QString replace = "";       // Corrected case version of lcReplace
            for (int i=0; i<4; i++) {
                QChar chOld = found.at(i);
                QChar chNew = lcReplace.at(i);
                if (chOld.isLower()) {
                    replace.append(chNew);
                } else {
                    replace.append(chNew.toUpper());
                }
            }
            text.replace(whereFound, 4, replace);
            pos = whereFound+4;
        } else {
            break;        // no more matches
        }
    }
    // qDebug() << "After:";
    // qDebug() << text;

    cursor.beginEditBlock(); // start of grouping for UNDO purposes
    cursor.removeSelectedText();
    cursor.insertHtml(text);
    cursor.endEditBlock(); // end of grouping for UNDO purposes
}
