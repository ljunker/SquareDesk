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

// MainWindow, cuesheet editor: how a cuesheet is shown -- one or two columns, zoom and
//   font size, and auto-scrolling.

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"

#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextBlock>
#include <QTextTable>
#include <QToolButton>
#include <climits>

static const int CUESHEET_COLUMN_GUTTER = 24; // total horizontal space between the two columns, in px


// 1-COLUMN VS 2-COLUMN CUESHEET VIEW (#1650) ---------------------------------
// The 2-column view is a display-only transform: the single-column HTML is
//   saved in cuesheetOneColumnHTML, and the document in the widget is rebuilt
//   as a borderless 1-row x 2-column table.  Editing, saving, and printing
//   always use the single-column HTML, so cuesheets on disk are never 2-column.

void MainWindow::setCuesheetColumnMode(int nColumns) {
    prefsManager.SetcuesheetColumnMode(nColumns == 2 ? "2" : "1");
    if (!cuesheetIsUnlockedForEditing) {
        applyCuesheetColumnModeToView();
    } // else: editing is always done in 1-column view; new mode applied when the cuesheet is locked again
}

void MainWindow::applyCuesheetColumnModeToView() {
    if (prefsManager.GetcuesheetColumnMode() == "2") {
        renderCuesheetTwoColumns();
    } else {
        restoreCuesheetOneColumn();
    }
}

// one <BR>- or paragraph-separated line of a cuesheet
struct CuesheetLine {
    int pos;         // absolute document position of the start of the line
    QString text;    // text of the line, trimmed
    bool isHeader;   // line starts with red (class "hdr") text
};

// split the document into its <BR>- and paragraph-separated lines
// NOTE: most cuesheets are <BR>-separated rather than <P>-separated, so a whole cuesheet is
//   often just one or two QTextBlocks; each <BR> becomes a U+2028 line separator WITHIN a
//   block, so we must consider line boundaries, not just block boundaries
static QList<CuesheetLine> enumerateCuesheetLines(QTextDocument *doc) {
    const QChar lineSep(0x2028); // what <BR> turns into inside a QTextBlock
    QList<CuesheetLine> lines;

    for (QTextBlock block = doc->begin(); block != doc->end(); block = block.next()) {
        QString text = block.text();

        // find the red ("hdr") fragment ranges within this block, as [start, end) offsets
        QList<QPair<int, int>> redRanges;
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            QTextFragment frag = it.fragment();
            QColor fg = frag.charFormat().foreground().color();
            if (fg.red() >= 180 && fg.green() < 100 && fg.blue() < 100) {
                int s = frag.position() - block.position();
                redRanges.append(qMakePair(s, s + frag.length()));
            }
        }

        QList<int> lineStarts;
        lineStarts.append(0);
        for (int i = 0; i < text.length(); i++) {
            if (text.at(i) == lineSep) {
                lineStarts.append(i + 1);
            }
        }

        for (int li = 0; li < lineStarts.count(); li++) {
            int ls = lineStarts[li];
            int le = (li + 1 < lineStarts.count()) ? lineStarts[li + 1] - 1 : text.length(); // don't include the line separator

            CuesheetLine line;
            line.pos = block.position() + ls;
            line.text = text.mid(ls, le - ls).trimmed();
            line.isHeader = false;

            // the line is a header iff its first non-whitespace character is red
            int firstChar = ls;
            while (firstChar < le && text.at(firstChar).isSpace()) {
                firstChar++;
            }
            if (firstChar < le) {
                for (const auto &redRange : redRanges) {
                    if (firstChar >= redRange.first && firstChar < redRange.second) {
                        line.isHeader = true;
                        break;
                    }
                }
            }
            lines.append(line);
        }
    }
    return lines;
}

// find the position (in the document) of the start of the line where column 2 should begin,
//   or -1 if this document is too short to be worth splitting
int MainWindow::findCuesheetColumnSplitPosition(QTextDocument *doc) {
    int totalChars = doc->characterCount();
    if (totalChars < 400) {
        return -1;
    }

    const QList<CuesheetLine> lines = enumerateCuesheetLines(doc);
    if (lines.count() < 8) {
        return -1; // too short to be worth splitting
    }

    int target = totalChars / 2;

    // section headers (OPENER, MIDDLE BREAK, CLOSER, etc.) are red text in
    //   SquareDesk cuesheets (class "hdr"); prefer to start column 2 at one of those
    int bestHeaderPos = -1;
    int bestHeaderDist = INT_MAX;
    int bestLinePos = -1;
    int bestLineDist = INT_MAX;

    for (const CuesheetLine &line : lines) {
        if (line.pos == 0) {
            continue; // never split before the first line of the document
        }
        int dist = qAbs(line.pos - target);
        if (dist < bestLineDist) {
            bestLineDist = dist;
            bestLinePos = line.pos;
        }
        if (line.isHeader && dist < bestHeaderDist) {
            bestHeaderDist = dist;
            bestHeaderPos = line.pos;
        }
    }

    // use a section header boundary if there's one reasonably close to the midpoint,
    //   else just use the line boundary closest to the midpoint
    if (bestHeaderPos > 0 && bestHeaderDist <= totalChars / 4) {
        return bestHeaderPos;
    }
    return bestLinePos;
}

// if this cuesheet has the canonical singing-call structure -- 7 sections
//   (OPENER, FIGURE 1, FIGURE 2, MIDDLE BREAK, FIGURE 3, FIGURE 4, CLOSER)
//   of exactly 8 sung lines each, followed by a TAG section -- return the
//   position of the FIGURE 3 header, where column 2 must begin so that the
//   auto-scroll "page turn" can be timed from the intro/outro markers
//   (Info_Seekbar); else return -1
int MainWindow::findCanonicalSingerSplitPosition(QTextDocument *doc) {
    static const char *canonicalHeaders[8] = { "OPENER", "FIGURE 1", "FIGURE 2", "MIDDLE BREAK",
                                               "FIGURE 3", "FIGURE 4", "CLOSER", "TAG" };

    const QList<CuesheetLine> lines = enumerateCuesheetLines(doc);

    QList<int> headerIndices; // indices (into lines) of the header lines, in document order
    for (int i = 0; i < lines.count(); i++) {
        if (lines[i].isHeader) {
            headerIndices.append(i);
        }
    }
    if (headerIndices.count() != 8) {
        return -1;
    }
    for (int h = 0; h < 8; h++) {
        if (!lines[headerIndices[h]].text.startsWith(canonicalHeaders[h], Qt::CaseInsensitive)) {
            return -1;
        }
    }

    // each of the 7 sung sections must have exactly 8 sung (non-empty, non-header) lines
    for (int h = 0; h < 7; h++) {
        int sungLines = 0;
        for (int i = headerIndices[h] + 1; i < headerIndices[h + 1]; i++) {
            if (!lines[i].text.isEmpty()) {
                sungLines++;
            }
        }
        if (sungLines != 8) {
            return -1;
        }
    }

    return lines[headerIndices[4]].pos; // column 2 begins at FIGURE 3
}

// estimate the fraction of the SONG at which singing crosses from column 1 into column 2:
//   singing calls have uniform sections (64 beats each, 8 lines per section), so each sung
//   line takes roughly equal time; headers, blank lines, and the title/metadata lines take
//   vertical space but no singing time, so we count only the "sung" lines
//   (non-empty, not red section headers) before the split vs. in the whole cuesheet
double MainWindow::computeCuesheetCrossoverFrac(QTextDocument *doc, int splitPos) {
    int sungLinesBeforeSplit = 0;
    int sungLinesTotal = 0;

    const QList<CuesheetLine> lines = enumerateCuesheetLines(doc);
    for (const CuesheetLine &line : lines) {
        if (line.text.isEmpty() || line.isHeader) {
            continue; // takes no singing time
        }
        sungLinesTotal++;
        if (line.pos < splitPos) {
            sungLinesBeforeSplit++;
        }
    }

    if (sungLinesTotal == 0) {
        return 0.5;
    }
    return qBound(0.1, static_cast<double>(sungLinesBeforeSplit) / static_cast<double>(sungLinesTotal), 0.9);
}

void MainWindow::renderCuesheetTwoColumns() {
    if (cuesheetIsTwoColumnRendered) {
        return; // already showing 2 columns
    }
    if (!cueSheetLoaded) {
        return; // "No cuesheet..." placeholder, nothing to split
    }

    QTextDocument *doc = ui->textBrowserCueSheet->document();

    // canonical singing calls always split at FIGURE 3 (right after MIDDLE BREAK);
    //   everything else splits near the midpoint (preferring a section header)
    int splitPos = findCanonicalSingerSplitPosition(doc);
    if (splitPos <= 0) {
        splitPos = findCuesheetColumnSplitPosition(doc);
    }
    if (splitPos <= 0) {
        return;
    }

    cuesheetOneColumnHTML = ui->textBrowserCueSheet->toHtml(); // for restore/save/print

    // section-based timing for the auto-scroll "page turn" (Info_Seekbar): if the split
    //   landed on a section header, count the 64-beat sections (red headers, excluding
    //   TAG) before it and in total; if it didn't, leave 0/0 so that auto-scroll uses
    //   the sung-line estimate instead
    cuesheetSectionsBeforeSplit = 0;
    cuesheetTotalSections = 0;
    {
        const QList<CuesheetLine> lines = enumerateCuesheetLines(doc);
        bool splitIsOnSectionHeader = false;
        int sectionsBefore = 0;
        int sectionsTotal = 0;
        for (const CuesheetLine &line : lines) {
            if (!line.isHeader || line.text.startsWith("TAG", Qt::CaseInsensitive)) {
                continue; // the TAG is sung in the leftover time after the last section
            }
            sectionsTotal++;
            if (line.pos == splitPos) {
                splitIsOnSectionHeader = true;
            }
            if (line.pos < splitPos) {
                sectionsBefore++;
            }
        }
        if (splitIsOnSectionHeader && sectionsBefore >= 1 && sectionsBefore < sectionsTotal) {
            cuesheetSectionsBeforeSplit = sectionsBefore;
            cuesheetTotalSections = sectionsTotal;
        }
    }

    cuesheetTwoColumnCrossoverFrac = computeCuesheetCrossoverFrac(doc, splitPos); // auto-scroll fallback if 0/0 above

    QTextCursor a(doc);
    a.setPosition(0);
    a.setPosition(splitPos - 1, QTextCursor::KeepAnchor); // up to (not including) the block separator
    QTextDocumentFragment leftColumn(a);

    QTextCursor b(doc);
    b.setPosition(splitPos);
    b.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    QTextDocumentFragment rightColumn(b);

    QTextCursor c(doc);
    c.beginEditBlock();
    c.select(QTextCursor::Document);
    c.removeSelectedText();

    // the only padding we want is the gutter BETWEEN the two columns; a uniform cell padding
    //   would also waste a dozen pixels at the top and bottom of the cuesheet, and would indent
    //   column 1 so that it no longer lines up with the 1-column view (#1706)
    QTextTableFormat tf;
    tf.setBorder(0);
    tf.setBorderStyle(QTextFrameFormat::BorderStyle_None);
    tf.setCellSpacing(0);
    tf.setCellPadding(0);
    tf.setTopMargin(0);
    tf.setBottomMargin(0);
    tf.setLeftMargin(0);
    tf.setRightMargin(0);
    tf.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    tf.setColumnWidthConstraints(QList<QTextLength>()
                                 << QTextLength(QTextLength::PercentageLength, 50)
                                 << QTextLength(QTextLength::PercentageLength, 50));
    QTextTable *table = c.insertTable(1, 2, tf);

    QTextTableCellFormat leftCellFormat;
    leftCellFormat.setTopPadding(0);
    leftCellFormat.setBottomPadding(0);
    leftCellFormat.setLeftPadding(0);
    leftCellFormat.setRightPadding(CUESHEET_COLUMN_GUTTER / 2);
    table->cellAt(0, 0).setFormat(leftCellFormat);

    QTextTableCellFormat rightCellFormat;
    rightCellFormat.setTopPadding(0);
    rightCellFormat.setBottomPadding(0);
    rightCellFormat.setLeftPadding(CUESHEET_COLUMN_GUTTER / 2);
    rightCellFormat.setRightPadding(0);
    table->cellAt(0, 1).setFormat(rightCellFormat);

    table->cellAt(0, 0).firstCursorPosition().insertFragment(leftColumn);
    table->cellAt(0, 1).firstCursorPosition().insertFragment(rightColumn);
    c.endEditBlock();

    // insertTable() always leaves an empty block above the table, and for cuesheets whose lines
    //   are separate blocks (rather than one block of <BR>-separated lines) that block is laid
    //   out at full body line height, so the cuesheet starts a whole line of yellow lower than
    //   it does in 1-column mode.  It can't be deleted -- removing it across the frame boundary
    //   takes the table with it -- so collapse it to nothing instead. (#1706)
    QTextBlock blockAboveTable = doc->firstBlock();
    if (blockAboveTable.isValid() && blockAboveTable.length() == 1
        && blockAboveTable.position() < table->firstPosition()) {
        QTextCursor collapse(blockAboveTable);
        QTextCharFormat tinyFont;
        tinyFont.setFontPointSize(1);
        collapse.setBlockCharFormat(tinyFont);
        QTextBlockFormat noHeight = collapse.blockFormat();
        noHeight.setTopMargin(0);
        noHeight.setBottomMargin(0);
        noHeight.setLineHeight(1, QTextBlockFormat::FixedHeight);
        collapse.setBlockFormat(noHeight);
    }

    doc->clearUndoRedoStacks();
    doc->setModified(false);
    ui->textBrowserCueSheet->moveCursor(QTextCursor::Start);
    ui->textBrowserCueSheet->verticalScrollBar()->setValue(0);

    cuesheetIsTwoColumnRendered = true;
}

// Cuesheet text is sized RELATIVELY: cuesheet2.css says "font-size: large" (or x-large/medium),
//   which Qt stores as QTextFormat::FontSizeAdjustment, and applyCuesheetZoom() resizes the whole
//   cuesheet just by changing the widget's font.  toHtml(), though, always writes the widget's
//   CURRENT (zoomed) point size into the <body> tag, e.g.
//     <body style=" font-family:'.AppleSystemUIFont'; font-size:19pt; font-weight:400; ...">
//   and setHtml()'ing that back gives every character an ABSOLUTE FontPointSize on top of its
//   relative FontSizeAdjustment.  The cuesheet still LOOKS right (the adjustment wins when Qt
//   resolves the font), but the HTML exporter prefers the absolute size, so the clipboard ends up
//   with "font-size:19pt" on everything, and pasted text is pinned to the zoom level that was in
//   effect when the snapshot was taken -- it stops tracking the font size buttons entirely, until
//   a Save rewrites the file semantically.  Dropping the point size here keeps the round trip
//   purely relative. (#1716)
static QString stripAbsoluteBodyFontSize(QString html) {
    static const QRegularExpression bodyPointSize("(<body\\b[^>]*?)\\s*font-size:\\d+(\\.\\d+)?pt;",
                                                  QRegularExpression::CaseInsensitiveOption);
    return html.replace(bodyPointSize, "\\1");
}

void MainWindow::restoreCuesheetOneColumn() {
    if (!cuesheetIsTwoColumnRendered) {
        return; // already showing the real 1-column document
    }
    // NOTE: cuesheetOneColumnHTML itself is left alone, because saving and printing both want the
    //   snapshot exactly as Qt wrote it; only what goes back into the widget is stripped.
    ui->textBrowserCueSheet->setHtml(stripAbsoluteBodyFontSize(cuesheetOneColumnHTML));
    ui->textBrowserCueSheet->document()->setModified(false);
    ui->textBrowserCueSheet->moveCursor(QTextCursor::Start);
    ui->textBrowserCueSheet->verticalScrollBar()->setValue(0);
    cuesheetIsTwoColumnRendered = false;
}

// PER-CUESHEET FONT ZOOM (#1650, #1682) --------------------------------------
// The font size buttons zoom only the cuesheet, on top of the global View > Zoom
//   (which is tracked separately in totalZoom).  The offset is persisted per
//   cuesheet in the cuesheets table, so it comes back the next time the same
//   cuesheet is displayed, in this session or any later one.
//   The zoom lives in the widget's base font, not in the document, so it is never
//   saved into cuesheet files, and it survives the 1-column/2-column rebuilds.
//
// The actual zoom applied to the widget is always totalZoom + cuesheetFontOffset.
//   QTextBrowser only offers a RELATIVE zoomIn(), so cuesheetAppliedZoom remembers
//   what we last applied, and applyCuesheetZoom() does the arithmetic.  Everything
//   that changes either term calls applyCuesheetZoom() rather than zooming the
//   widget itself, so the two terms can change independently and in any order.

void MainWindow::applyCuesheetZoom() {
    int wantedZoom = totalZoom + cuesheetFontOffset;
    if (wantedZoom != cuesheetAppliedZoom) {
        ui->textBrowserCueSheet->zoomIn(wantedZoom - cuesheetAppliedZoom);
        cuesheetAppliedZoom = wantedZoom;
    }

    // both terms are shown in the font size buttons' tooltips, so that it's obvious (to users,
    //   and when debugging) which part is the global zoom level and which part is this
    //   cuesheet's own remembered offset
    QString current = QString("\nCurrent: Zoom %1, Point size offset %2")
                          .arg(totalZoom)
                          .arg(cuesheetFontOffset > 0 ? "+" + QString::number(cuesheetFontOffset)
                                                      : QString::number(cuesheetFontOffset));
    ui->toolButtonCuesheetFontBigger->setToolTip("Bigger cuesheet text" + current);
    ui->toolButtonCuesheetFontSmaller->setToolTip("Smaller cuesheet text" + current);

    // #1725: nothing to reset when this cuesheet is already at the default, so the menu item's
    //   enabled state doubles as the "am I back to normal?" readout that the tooltip alone was
    ui->actionResetCuesheetFontSize->setEnabled(cuesheetFontOffset != 0);
}

void MainWindow::adjustCuesheetFontOffset(int delta) {
    // clamp, so that repeated presses can't make the text absurdly big, or so small
    //   that Qt refuses to shrink it further (which would break our zoom accounting)
    int newOffset = qBound(-8, cuesheetFontOffset + delta, 20);
    if (newOffset == cuesheetFontOffset) {
        return;
    }
    cuesheetFontOffset = newOffset;
    applyCuesheetZoom();

    // remember it for this cuesheet (a no-op when no cuesheet is loaded)
    songSettings.setCuesheetFontOffset(loadedCuesheetNameWithPath, cuesheetFontOffset);
}

// #1725: there is no toolbar room for a third font button, so the escape hatch lives in
//   Cuesheet > Font, next to the other cuesheet font controls.  NOTE: View > Reset (Cmd+0)
//   deliberately does NOT do this -- it resets the global zoom level and leaves per-cuesheet
//   offsets alone, because those are user data (#1682, and see on_actionReset_triggered).
void MainWindow::on_actionResetCuesheetFontSize_triggered() {
    if (cuesheetFontOffset == 0) {
        return;  // already at the default (the menu item is disabled, but belt and braces)
    }
    cuesheetFontOffset = 0;
    applyCuesheetZoom();

    // a no-op when no cuesheet is loaded, and it drops this cuesheet's row if nothing else in it
    //   is customized any more
    songSettings.setCuesheetFontOffset(loadedCuesheetNameWithPath, cuesheetFontOffset);
}

// called whenever a different cuesheet is displayed (including "no cuesheet", where
//   cuesheetFilename is empty and everything goes back to its default)
void MainWindow::loadCuesheetSettings(const QString &cuesheetFilename) {
    updateMusicCuesheetPanelHeader(cuesheetFilename);

    cuesheetFontOffset = songSettings.getCuesheetFontOffset(cuesheetFilename);
    applyCuesheetZoom();

    cuesheetAutoScrollState = songSettings.getCuesheetAutoScroll(cuesheetFilename);  // #1724
    updateAutoScrollButton();
}

// PER-CUESHEET AUTO-SCROLL (#1724) -------------------------------------------
// Three stored states, but FOUR appearances, because an inheriting cuesheet looks different
//   depending on what it is inheriting:
//
//      stored          page outline   slash   background
//      NULL, def ON    dashed         no      green
//      NULL, def OFF   dashed         yes     plain
//      1 (always)      solid          no      green
//      0 (never)       solid          yes     plain
//
//   Slash vs no slash says what auto-scroll will DO; dashed vs solid says whether this cuesheet
//   chose that or is following Preferences.  Two independent axes, so no appearance rests on a
//   single cue -- in particular the green is reinforcement, not the only thing separating the
//   two inheriting appearances.

void MainWindow::updateAutoScrollButton() {
    bool effective = effectiveAutoScroll();

    // NOTE: this property names the APPEARANCE, not the stored state, because the inheriting
    //   state has two drawings.  Themes.qss maps it (crossed with the theme) to an icon.
    const char *iconState = (cuesheetAutoScrollState < 0) ? (effective ? "inherit-on" : "inherit-off")
                          : (cuesheetAutoScrollState == 1) ? "always"
                                                           : "never";

    QToolButton *b = ui->toolButtonCuesheetAutoScroll;
    b->setProperty("autoScrollIcon", iconState);
    b->style()->unpolish(b);   // force QSS to re-evaluate the dynamic property
    b->style()->polish(b);

    b->setChecked(effective);                                   // drives the green background
    b->setEnabled(!loadedCuesheetNameWithPath.isEmpty());       // nothing to override with no cuesheet

    QString state;
    if (cuesheetAutoScrollState < 0) {
        state = effective ? "following default (On)" : "following default (Off)";
    } else {
        state = (cuesheetAutoScrollState == 1) ? "always, for this cuesheet"
                                               : "never, for this cuesheet";
    }
    b->setToolTip("Auto-scroll: " + state + "\nClick or press A to change.");
}

// default -> always -> never -> default.  The order is FIXED rather than relative to the global
//   default, so that repeated presses always land in the same place regardless of Preferences.
void MainWindow::cycleCuesheetAutoScroll() {
    if (loadedCuesheetNameWithPath.isEmpty()) {
        return;  // no cuesheet on screen, so there is nothing to override
    }

    switch (cuesheetAutoScrollState) {
        case -1: cuesheetAutoScrollState =  1; break;   // default -> always
        case  1: cuesheetAutoScrollState =  0; break;   // always  -> never
        default: cuesheetAutoScrollState = -1; break;   // never   -> back to following the default
    }

    songSettings.setCuesheetAutoScroll(loadedCuesheetNameWithPath, cuesheetAutoScrollState);
    updateAutoScrollButton();
}
