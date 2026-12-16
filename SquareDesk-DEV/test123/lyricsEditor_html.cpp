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

// MainWindow, cuesheet editor: cuesheet HTML -- turning edited HTML into semantic HTML,
//   the cuesheet CSS, and converting plain text and Markdown lyrics to HTML.

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "cuesheethtml.h"

#include <QTextDocument>
#include <climits>

// ------------------------
QString MainWindow::postProcessHTMLtoSemanticHTML(QString cuesheet) {
    // The stylesheet goes into the file, so that it can be viewed standalone in a browser.
    return CuesheetHtml::toSemanticHtml(cuesheet, ui->textBrowserCueSheet->document()->defaultStyleSheet(),
                                        QString(VERSIONSTRING));
}

void MainWindow::maybeLoadCSSfileIntoTextBrowser(bool useSquareDeskCSS) {
    // // makes the /lyrics directory, if it doesn't exist already
    // QString musicDirPath = prefsManager.GetmusicPath();
    // QString lyricsDir = musicDirPath + "/lyrics";

    // // if the lyrics directory doesn't exist, create it
    // QDir dir(lyricsDir);
    // if (!dir.exists()) {
    //     dir.mkpath(".");
    // }

    // ------------------------------------------------------------------
    // NOTE: For correct operation of the Lyrics editor, the colors must be distinct from each other
    // NOTE: every content class repeats "font-family: Verdana", even though BODY already says it.
    //   The style buttons work by cursor.insertHtml("<SPAN class=...>"), and Qt builds that fragment
    //   in a throwaway QTextDocument that has no BODY, so the BODY rule can't be inherited -- the
    //   newly styled run would come out in the application's UI font instead of Verdana, which reads
    //   as "the text got slightly smaller" until a Save-and-reload put it back on the BODY rule.
    //   Naming the family in each class makes the styled run match its surroundings immediately.
    //   (postProcessHTMLtoSemanticHTML() strips "font-family:'Verdana';" before it does the semantic
    //   replacements, so the saved HTML is unchanged by this.) (#1716)
    QString css = "body, p, font { font-family: Verdana; font-size: large; font-weight: Normal; color: #000000; background: #FFFFE0; margin-top: 0px; margin-bottom: 0px;}\n"
                  ".title        { font-family: Verdana; font-size: x-large; font-weight: 699;    color: #010101;}\n"
                  ".label        { font-family: Verdana; font-size: medium;  font-weight: Normal; color: #60C060;}\n"
                  ".artist       { font-family: Verdana; font-size: medium;  font-weight: Normal; color: #0000FF;}\n"
                  ".hdr          { font-family: Verdana; font-size: x-large; font-weight: Normal; color: #FF0002;}\n"
                  ".lyrics       { font-family: Verdana; font-size: large;   font-weight: Normal; color: #030303; background-color: #FFC0CB;}\n"
                  ".lyrics2      { font-family: Verdana; font-size: large;   font-weight: Normal; color: #040404; background-color: #C0D9FF;}\n"
                  ".lyrics3      { font-family: Verdana; font-size: large;   font-weight: Normal; color: #050505; background-color: #C0FFD9;}\n"
                  ".bold         { font-weight: bold; }\n"
                  ".italic       { font-style: italic; }";

    if (useSquareDeskCSS) {
        ui->textBrowserCueSheet->document()->setDefaultStyleSheet(css);
    } else {
        ui->textBrowserCueSheet->document()->setDefaultStyleSheet(QString(""));  // clear out the CSS, not OUR HTML, perhaps MS Word
    }
}

// Convert .txt file to .html string -------------------
QString MainWindow::txtToHTMLlyrics(QString text, QString filePathname) {
    Q_UNUSED(filePathname)

    // get internal CSS file (we no longer let users change it in individual folders)
    QString css = getResourceFile("cuesheet2.css");

    text = text.toHtmlEscaped();  // convert ">" to "&gt;" etc
    text = text.replace(QRegularExpression("[\r|\n]"),"<BR>\n");

    QString HTML;
    HTML += "<HTML>\n";
    HTML += "<HEAD><STYLE>" + css + "</STYLE></HEAD>\n";
    HTML += "<BODY>\n" + text + "</BODY>\n";
    HTML += "</HTML>\n";

    return(HTML);
}

// Convert .md file to .html string -------------------
QString MainWindow::markdownToHTMLlyrics(QString markdownText, QString filePathname) {
    Q_UNUSED(filePathname)

    // Use Qt's built-in markdown support in QTextDocument
    QTextDocument doc;
    doc.setMarkdown(markdownText);

    QString HTML = doc.toHtml();

    // Post-process the HTML to fix code block styling and consolidate consecutive lines

    // First, style all code blocks and then consolidate consecutive ones
    // Handle <p> tag code blocks
    QRegularExpression pCodeBlockRegex(R"(<p style="[^"]*margin-left:0px[^"]*"><span style="[^"]*font-family:'[^']*'[^"]*">([^<]*)</span></p>)");
    QRegularExpressionMatchIterator pIterator = pCodeBlockRegex.globalMatch(HTML);

    while (pIterator.hasNext()) {
        QRegularExpressionMatch match = pIterator.next();
        QString originalTag = match.captured(0);
        QString codeContent = match.captured(1);

        // Check if this looks like a code block (contains monospace font)
        if (originalTag.contains("font-family:") && (originalTag.contains("Menlo") || originalTag.contains("monospace") || originalTag.contains("Courier"))) {
            QString styledCodeBlock = QString(R"(<pre style="margin-top:0px; margin-bottom:0px; margin-left:40px; margin-right:0px; -qt-block-indent:0; text-indent:0px; background-color:#f4f4f4; border-left:3px solid #f66; padding:8px 12px; white-space:pre;"><span style="font-family:'Menlo'; font-size:80%; color:#666;">%1</span></pre>)").arg(codeContent);
            HTML.replace(originalTag, styledCodeBlock);
        }
    }

    // Handle existing <pre> tag code blocks
    QRegularExpression preCodeBlockRegex(R"(<pre style="[^"]*margin-left:0px[^"]*"><span style="[^"]*font-family:'[^']*'[^"]*">([^<]*)</span></pre>)");
    QRegularExpressionMatchIterator preIterator = preCodeBlockRegex.globalMatch(HTML);

    while (preIterator.hasNext()) {
        QRegularExpressionMatch match = preIterator.next();
        QString originalTag = match.captured(0);
        QString codeContent = match.captured(1);

        // Check if this looks like a code block (contains monospace font)
        if (originalTag.contains("font-family:") && (originalTag.contains("Menlo") || originalTag.contains("monospace") || originalTag.contains("Courier"))) {
            QString styledCodeBlock = QString(R"(<pre style="margin-top:0px; margin-bottom:0px; margin-left:40px; margin-right:0px; -qt-block-indent:0; text-indent:0px; background-color:#f4f4f4; border-left:3px solid #f66; padding:8px 12px; white-space:pre;"><span style="font-family:'Menlo'; font-size:80%; color:#666;">%1</span></pre>)").arg(codeContent);
            HTML.replace(originalTag, styledCodeBlock);
        }
    }

    // Now consolidate consecutive styled code blocks
    QRegularExpression consecutivePreRegex(R"((<pre style="margin-top:0px; margin-bottom:0px; margin-left:40px[^>]*><span[^>]*>.*?</span></pre>\s*){2,})");
    QRegularExpressionMatchIterator consecutiveIterator = consecutivePreRegex.globalMatch(HTML);
    QList<QRegularExpressionMatch> matches;

    // Collect all matches first to avoid iterator invalidation
    while (consecutiveIterator.hasNext()) {
        matches.append(consecutiveIterator.next());
    }

    // Process matches in reverse order to avoid position shifts
    for (int i = matches.size() - 1; i >= 0; i--) {
        QRegularExpressionMatch match = matches[i];
        QString fullMatch = match.captured(0);

        // Extract individual lines from the consecutive code blocks
        QRegularExpression lineRegex(R"(<span[^>]*>([^<]*)</span>)");
        QRegularExpressionMatchIterator lineIterator = lineRegex.globalMatch(fullMatch);
        QStringList codeLines;

        while (lineIterator.hasNext()) {
            QRegularExpressionMatch lineMatch = lineIterator.next();
            codeLines.append(lineMatch.captured(1));
        }

        // Create a consolidated pre block
        QString consolidatedCode = codeLines.join("\n");
        QString styledCodeBlock = QString(R"(<pre style="margin-top:0px; margin-bottom:0px; margin-left:40px; margin-right:0px; -qt-block-indent:0; text-indent:0px; background-color:#f4f4f4; border-left:3px solid #f66; padding:8px 12px; white-space:pre;"><span style="font-family:'Menlo'; font-size:80%; color:#666;">%1</span></pre>)").arg(consolidatedCode);

        HTML.replace(fullMatch, styledCodeBlock);
    }

    // Handle blockquote code blocks (margin-left:40px; margin-right:40px)
    QRegularExpression blockquoteCodeRegex(R"(<p style="[^"]*margin-left:40px[^"]*margin-right:40px[^"]*"><span style="[^"]*font-family:'[^']*'[^"]*">([^<]*)</span></p>)");
    QRegularExpressionMatchIterator blockquoteIterator = blockquoteCodeRegex.globalMatch(HTML);

    while (blockquoteIterator.hasNext()) {
        QRegularExpressionMatch match = blockquoteIterator.next();
        QString originalTag = match.captured(0);
        QString codeContent = match.captured(1);

        // Check if this looks like a code block (contains monospace font)
        if (originalTag.contains("font-family:") && (originalTag.contains("Menlo") || originalTag.contains("monospace") || originalTag.contains("Courier"))) {
            QString styledCodeBlock = QString(R"(<p style="margin-top:0px; margin-bottom:0px; margin-left:80px; margin-right:0px; -qt-block-indent:0; text-indent:0px; background-color:#f4f4f4; border-left:3px solid #f66; padding:8px 12px;"><span style="font-family:'Menlo'; font-size:80%; color:#666;">%1</span></p>)").arg(codeContent);
            HTML.replace(originalTag, styledCodeBlock);
        }
    }

    // Handle inline code within regular paragraphs
    QRegularExpression inlineCodeRegex(R"(<span style="[^"]*font-family:'(?:Menlo|monospace|Courier)[^"]*">([^<]*)</span>)");
    QRegularExpressionMatchIterator inlineIterator = inlineCodeRegex.globalMatch(HTML);

    while (inlineIterator.hasNext()) {
        QRegularExpressionMatch match = inlineIterator.next();
        QString originalSpan = match.captured(0);
        QString codeContent = match.captured(1);

        // Only process if this span contains monospace font and hasn't been styled yet
        if (originalSpan.contains("font-family:") && (originalSpan.contains("Menlo") || originalSpan.contains("monospace") || originalSpan.contains("Courier")) && !originalSpan.contains("font-size:")) {
            QString styledInlineCode = QString(R"(<span style="font-family:'Menlo'; font-size:80%; background-color:#f4f4f4; padding:2px 4px; border-radius:3px;">%1</span>)").arg(codeContent);
            HTML.replace(originalSpan, styledInlineCode);
        }
    }

    // Post-process horizontal rules to make them visible in QWebEngineView
    QRegularExpression hrRegex(R"(<hr\s*/?>\s*)");
    QString styledHr = R"(<hr style="border: none; border-top: 1px solid #ccc; height: 1px; margin: 16px 0;" />)";
    HTML.replace(hrRegex, styledHr);

    return(HTML);
}
