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

#include <QTextDocument>
#include <climits>

// postProcessHTMLtoSemanticHTML(): remove the margins, fonts and other formatting that QTextEdit adds
static QString removeQtEditorFormatting(QString cuesheet)
{
//    qDebug() << "postProcessHTMLtoSemanticHTML";

    // margin-top:12px;
    // margin-bottom:12px;
    // margin-left:0px;
    // margin-right:0px;
    // -qt-block-indent:0;
    // text-indent:0px;
    // line-height:100%;
    // KEEP: background-color:#ffffe0;
    cuesheet
            .replace(QRegularExpression("margin-top:[0-9]+px;"), "")
            .replace(QRegularExpression("margin-bottom:[0-9]+px;"), "")
            .replace(QRegularExpression("margin-left:[0-9]+px;"), "")
            .replace(QRegularExpression("margin-right:[0-9]+px;"), "")
            .replace(QRegularExpression("text-indent:[0-9]+px;"), "")
            .replace(QRegularExpression("line-height:[0-9]+%;"), "")
            .replace(QRegularExpression("-qt-block-indent:[0-9]+;"), "")
            ;

    // get rid of unwanted QTextEdit tags
    QRegularExpression styleRegExp("(<STYLE.*</STYLE>)|(<META.*>)", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
//    styleRegExp.setMinimal(true);
//    styleRegExp.setCaseSensitivity(Qt::CaseInsensitive);
    cuesheet.replace(styleRegExp,"");  // don't be greedy

//    qDebug().noquote() << "***** postProcess 1: " << cuesheet;
    QString cuesheet3 = cuesheet; // NOTE: no longer using libtidy here

    cuesheet3.replace("Arial Black", "Verdana"); // get rid of that!
    cuesheet3.replace(".SF NS Text", "Verdana"); // get rid of that one, too!
    cuesheet3.replace("Helvetica Neue", "Verdana"); // yep.
    cuesheet3.replace("Minion", "Verdana");  // where did this one come from?
    cuesheet3.replace("Arial,Helvetica,sans-serif", "Verdana");
    cuesheet3.replace("arial,sans-serif", "Verdana");
    cuesheet3.replace("Menlo", "Verdana");
    cuesheet3.replace("ArialMT", "Verdana");

    cuesheet3.replace("font-family:'Verdana';", "");  // eliminate all the fonts (CSS will take care of this)

    return cuesheet3;
}

// postProcessHTMLtoSemanticHTML(): the QTextEdit spans for header, label, artist, title, bold, italic and lyrics become
//   semantic classes and tags
static QString spansToSemanticMarkup(QString cuesheet3)
{
    // now the semantic replacement.
    // assumes that QTextEdit spits out spans in a consistent way
    // TODO: allow embedded NL (due to line wrapping)
    // NOTE: background color is optional here, because I got rid of the the spec for it in BODY
    // <SPAN style="font-family:'Verdana'; font-size:x-large; color:#ff0002; background-color:#ffffe0;">

    // HEADER --------
//    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Verdana'; font-size:x-large; color:#ff0002;[\\s\n]*(background-color:#ffffe0;)*\">"),
//                             "<SPAN class=\"hdr\">");

    // <span    style=" font-size:x-large; color:#ff0002;    ">
    // <span style="  font-size:x-large; color:#ff0002;">
    // <span style=" font-size:25pt; color:#ff0002;">
    // <span style=" font-size:25pt; color:#ff0002; background-color:#ffffe0;">
    QRegularExpression HeaderRegExp1("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(large|x-large|\\d+pt);[\\s\n]+color:#ff0002;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(HeaderRegExp1, "<SPAN class=\"hdr\">");
    QRegularExpression HeaderRegExp2("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(large|x-large|\\d+pt);[\\s\n]+color:#ff0002;[\\s\n]+background-color:#ffffe0;\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(HeaderRegExp2, "<SPAN class=\"hdr\">");

    // LABEL ---------
//    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Verdana'; font-size:medium; color:#60c060;[\\s\n]*(background-color:#ffffe0;)*\">"),
//                             "<SPAN class=\"label\">");

    // <span    style=" font-size:medium; color:#60c060;   ">
    // <span style=" font-size:25pt; color:#60c060;">
    // <span style=" font-size:25pt; color:#60c060; background-color:#ffffe0;">
    // <span style="  font-size:medium; color:#60c060;">
    QRegularExpression LabelRegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(medium|\\d+pt);[\\s\n]+color:#60c060;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(LabelRegExp, "<SPAN class=\"label\">");
    QRegularExpression LabelRegExp2("<SPAN[\\s\n]*style=[\\s\n]*\"[\\s\n]+font-size:(medium|\\d+pt);[\\s\n]+color:#60c060;[\\s\n]+background-color:#ffffe0;\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(LabelRegExp2, "<SPAN class=\"label\">");

    // ARTIST ---------
//    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Verdana'; font-size:medium; color:#0000ff;[\\s\n]*(background-color:#ffffe0;)*\">"),
//                             "<SPAN class=\"artist\">");

    // <span    style=" font-size:medium; color:#0000ff;   ">
    // <span style=" font-size:25pt; color:#0000ff;">
    // <span style=" font-size:25pt; color:#0000ff; background-color:#ffffe0;">
    // <span style="  font-size:medium; color:#0000ff;">
    QRegularExpression ArtistRegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(medium|\\d+pt);[\\s\n]+color:#0000ff;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(ArtistRegExp, "<SPAN class=\"artist\">");
    QRegularExpression ArtistRegExp2("<SPAN[\\s\n]*style=[\\s\n]*\"[\\s\n]+font-size:(medium|\\d+pt);[\\s\n]+color:#0000ff;[\\s\n]*background-color:#ffffe0;\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(ArtistRegExp2, "<SPAN class=\"artist\">");

    // TITLE ---------
    // <SPAN style="font-family:'Arial Black'; font-size:x-large; color:#010101; background-color:#ffffe0;">
//    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Arial Black'; font-size:x-large;[\\s\n]*(font-weight:600;)*[\\s\n]*color:#010101;[\\s\n]*(background-color:#ffffe0;)*\">"),
//                             "<SPAN class=\"title\">");

    // <span    style=" font-family:'Verdana'; font-size:x-large; font-weight:699; color:#010101;   ">
    // <span style=" font-size:25pt; font-weight:699; color:#010101;">
    // <span style=" font-family:'Arial Black'; font-size:25pt; color:#010101;">
    // <span style="  font-size:25pt; color:#010101;">
//    QRegularExpression TitleRegExp("<SPAN[\\s\n]*style=[\\s\n]*\" font-family:'Verdana'; font-size:x-large; font-weight:699; color:#010101;[\\s\n]*\">",
//                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    QRegularExpression TitleRegExp("<SPAN[\\s\n]*style=[\\s\n]*\".* font-weight:699; color:#010101;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(TitleRegExp, "<SPAN class=\"title\">");
    QRegularExpression TitleRegExp2("<SPAN[\\s\n]*style=[\\s\n]*\".* font-size:\\d+pt; color:#010101;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(TitleRegExp2, "<SPAN class=\"title\">");

    // BOLD ---------
//    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Verdana'; font-size:large;[\\s\n]*font-weight:600;[\\s\n]*color:#000000;[\\s\n]*(background-color:#ffffe0;)*\">"),
//                                     "<SPAN style=\"font-weight: Bold;\">");

    // <span   style=" font-size:large; font-weight:700; color:#000000;">
    // <span style="  font-size:large; font-weight:700; color:#000000;">
    // <span style=" font-size:large; font-weight:700; color:#000000;">
    // <span style="  font-size:large; font-weight:700; color:#000000;">
    // <span style="  font-size:25pt; font-weight:600; color:#000000; background-color:#ffffe0;">
    QRegularExpression BoldRegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]*font-size:large; font-weight:700; color:#000000;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(BoldRegExp, "<SPAN style=\"font-weight: Bold;\">");

    // now replace <SPAN bold...>foo</SPAN> --> <B>foo</B>
    QRegularExpression boldRegExp1("<SPAN style=\"font-weight: Bold;\">(.*)</SPAN>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(boldRegExp1,"<B>\\1</B>");  // don't be greedy, and replace <SPAN bold> -> <B>

    // ITALIC ---------
    // <SPAN style="font-family:'Verdana'; font-size:large; font-style:italic; color:#000000;">
//    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Verdana'; font-size:large;[\\s\n]*font-style:italic;[\\s\n]*color:#000000;[\\s\n]*(background-color:#ffffe0;)*\">"),
//                                     "<SPAN style=\"font-style: Italic;\">");

    // <span  style=" font-size:large; font-style:italic; color:#000000;">
    QRegularExpression ItalicRegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]*font-size:large; font-style:italic; color:#000000;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(ItalicRegExp, "<SPAN style=\"font-style: Italic;\">");

    // <span style="  font-size:large; font-weight:700; font-style:italic; color:#000000;">

    // now do the same for Italic...
    // "<SPAN style=\"font-style: Italic;\">"
    QRegularExpression italicRegExp("<SPAN style=\"font-style: Italic;\">(.*)</SPAN>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
//    italicRegExp.setMinimal(true);
//    italicRegExp.setCaseSensitivity(Qt::CaseInsensitive);
    cuesheet3.replace(italicRegExp,"<I>\\1</I>");  // don't be greedy, and replace <SPAN italic> -> <B>

    // BOLD ITALIC -------
    //       <span style="  font-size:large; font-weight:700; font-style:italic; color:#000000;">
    // Bug:
    //    B then I then text then /I then /B renders properly in the editor and in Safari.
    //    I then B then text then /B then /I renders as I then text then /I (doesn't make the middle letters bold), but in Safari it is correct.
    QRegularExpression bolditalicRegExp("<SPAN style=\"[\\s\n]+font-size:large;[\\s\n]+font-weight:700;[\\s\n]+font-style:[\\s\n]*Italic;[\\s\n]+color:#000000;\">(.*)</SPAN>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(bolditalicRegExp,"<B><I>\\1</I></B>");  // don't be greedy, and replace <SPAN bold-italic or italic-bold> -> <B><I>

    // LYRICS ---------
    // <SPAN style="font-family:'Verdana'; font-size:large; color:#030303; background-color:#ffc0cb;">
//    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Verdana'; font-size:large; color:#030303; background-color:#ffc0cb;\">"),  // background-color required for lyrics
//                             "<SPAN class=\"lyrics\">");

    // <span    style=" font-size:large; color:#030303; background-color:#ffc0cb;">
    // <span    style=" font-size:large; color:#030303; background-color:#ffc0cb;">
    // <span style=" font-size:25pt; color:#030303; background-color:#ffc0cb;">
    // <span style="  font-size:large; color:#030303; background-color:#ffc0cb;">
    QRegularExpression LyricsRegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(large|\\d+pt);[\\s\n]+color:#030303;[\\s\n]+background-color:#ffc0cb;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(LyricsRegExp, "<SPAN class=\"lyrics\">");

    // LYRICS2 (alternate lyrics highlighting, e.g. second singer in a duet, issue #1660) ---------
    // <span    style=" font-size:large; color:#040404; background-color:#c0d9ff;">
    QRegularExpression Lyrics2RegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(large|\\d+pt);[\\s\n]+color:#040404;[\\s\n]+background-color:#c0d9ff;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(Lyrics2RegExp, "<SPAN class=\"lyrics2\">");

    // LYRICS3 (second alternate lyrics highlighting, issue #1660) ---------
    // <span    style=" font-size:large; color:#050505; background-color:#c0ffd9;">
    QRegularExpression Lyrics3RegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(large|\\d+pt);[\\s\n]+color:#050505;[\\s\n]+background-color:#c0ffd9;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(Lyrics3RegExp, "<SPAN class=\"lyrics3\">");

    return cuesheet3;
}

// postProcessHTMLtoSemanticHTML(): drop the leftover (black text, empty paragraph) spans and paragraphs
static QString removeLeftoverSpansAndParagraphs(QString cuesheet3)
{
    // BLANK STYLES ON <P> --------

    QRegularExpression PRegExp("<P style=\"[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(PRegExp, "<P>\n    ");

    // <BR/> --> <BR/>\n for readability --------
    cuesheet3.replace("<br />", "<br />\n    ");
    cuesheet3.replace(QRegularExpression("<br />[\\s\n]*</span>", QRegularExpression::CaseInsensitiveOption), "<BR></span>");
    cuesheet3.replace(QRegularExpression("white-space: pre-wrap;"), "white-space:normal;");  // messes up line spacing
    cuesheet3.replace("<BR/><", "<BR>\n    <");
    cuesheet3.replace("<BR><", "<BR>\n    <");
    cuesheet3.replace("<br />", "<BR>");
//    cuesheet3.replace("<P>\n", "");   // there is only one of these, and it's not needed.
//    cuesheet3.replace("</p>", "");  // there is only one of these, and it's not needed.

    // <span style=" font-size:large; color:#000000;">
    // <span style="  font-size:large; color:#000000;">
    // <span style="  font-size:large; color:#000000;">
    // <span style="  font-size:large; color:#000000;">
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-size:large;[\\s\n]+color:#000000;\">",QRegularExpression::CaseInsensitiveOption), "<span>");
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-family:'Verdana';[\\s\n]+font-size:large;[\\s\n]+color:#000000;[\\s\n]+background-color:#ffffe0;\">",QRegularExpression::CaseInsensitiveOption), "<span>"); // more crap
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-family:'Verdana';[\\s\n]+font-size:large;[\\s\n]+color:#000000;\">",QRegularExpression::CaseInsensitiveOption), "<span>");  // kludge at this point
    cuesheet3.replace(QRegularExpression("<span style=\"[\\s\n]+font-size:\\d+pt;[\\s\n]+color:#000000;[\\s\n]+background-color:#ffffe0;\">",
                                         QRegularExpression::CaseInsensitiveOption), "<span>");  // more kludge
    // <span style=" font-size:large; color:#000000; background-color:#ffffe0;">
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-size:(large|\\d+pt);[\\s\n]+color:#000000;[\\s\n]+background-color:#ffffe0;\">",
                                         QRegularExpression::CaseInsensitiveOption), "<span>");  // kludge at this point
    // <span style=" font-size:25pt; color:#000000;">
    // <span style=" font-size:25pt; color:#000000;">
    // <span style=" font-size:21pt; color:#000000;">
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-size:\\d+pt;[\\s\n]+color:#000000;\">",
                                         QRegularExpression::CaseInsensitiveOption), "<span>");  // kludge at this point

    QRegularExpression spanRegExp("<span>(.*)</span>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(spanRegExp,"\\1");  // don't be greedy, and replace <span>anything</span> with anything.  This gets rid of the crappy color:#000000 stuff.

    // <p style="-qt-paragraph-type:empty;        font-size:large; color:#000000; background-color:#ffffe0;"><BR></p>
    // <p style="-qt-paragraph-type:empty;       font-size:large; color:#000000;"><BR>    </p>
    // <p style="-qt-paragraph-type:empty;      "><BR>   </p>
    // <p style="-qt-paragraph-type:empty;        font-family:'Verdana'; font-size:large; color:#000000;">
    // <p style="-qt-paragraph-type:empty;        font-size:25pt; color:#000000; background-color:#ffffe0;">
    cuesheet3.replace("font-family:'Verdana';", ""); // this is specified elsewhere
    QRegularExpression emptyRegExp1("<p style=\"-qt-paragraph-type:empty;[\\s\n]*font-size:(large|\\d+pt); color:#000000; background-color:#ffffe0;\">(.*)</p>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(emptyRegExp1,"\\2");  // don't be greedy, and replace <span>anything</span> with anything.  This gets rid of the crappy empty paragraph stuff.
    QRegularExpression emptyRegExp2("<p style=\"-qt-paragraph-type:empty;[\\s\n]*font-size:large; color:#000000;\">(.*)</p>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(emptyRegExp2,"\\1");  // don't be greedy, and replace <span>anything</span> with anything.  This gets rid of the crappy empty paragraph stuff.
    QRegularExpression emptyRegExp3("<p style=\"-qt-paragraph-type:empty;[\\s\n]*\">(.*)</p>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(emptyRegExp3,"\\1");  // don't be greedy, and replace <span>anything</span> with anything.  This gets rid of the crappy empty paragraph stuff.

    // -------------
    // <p style="        background-color:#ffffe0;">
    cuesheet3.replace(QRegularExpression("<P style=\"[\\s\n]*background-color:#ffffe0;\">", QRegularExpression::CaseInsensitiveOption),"<P>");  // background color already defaults via the BODY statement

    return cuesheet3;
}

// postProcessHTMLtoSemanticHTML(): BODY, HEAD, TITLE and friends in upper case, one per line, without their styles
static QString normalizeDocumentTags(QString cuesheet3)
{
    // BODY -----------
    // <body style=" font-family:'.AppleSystemUIFont'; font-size:23pt; font-weight:400; font-style:normal;" bgcolor="#ffffe0">
//    cuesheet3.replace("<BODY bgcolor=\"#FFFFE0\" style=\"font-family:'.SF NS Text'; font-size:13pt; font-weight:400; font-style:normal;\">","<BODY>");  // must go back to USER'S choices in cuesheet2.css

    // NOTE: this used to match only the exact tag above (Mac system font, font-size:2[0-9]pt, that
    //   exact bgcolor).  The cuesheet zoom level plus the per-cuesheet font size offset (#1682) can
    //   put the exported font-size anywhere from about 1pt to 57pt, and the font family differs by
    //   platform, so the narrow match let a "<body style=...font-size:NNpt...>" tag through to disk.
    //   That absolute point size is inherited by every character in the file when it's read back in,
    //   which pins the whole cuesheet to one zoom level forever (#1716).  Match ANY opening BODY tag
    //   that has attributes, so the styling always goes back to the USER'S choices in cuesheet2.css.
    //   (a bare "<BODY>" has no attributes, so it is left alone, rather than being re-indented.)
    QRegularExpression BodyRegExp("<body\\s[^>]*>",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption );
    cuesheet3.replace(BodyRegExp, "\n\n<BODY>");  // must go back to USER'S choices in cuesheet2.css
    cuesheet3.replace("</body>", "\n</BODY>");
    cuesheet3.replace("<head>", "\n<HEAD>\n");
    cuesheet3.replace("</head>", "</HEAD>");
    cuesheet3.replace("<html>", "\n<HTML>");
    cuesheet3.replace("</html>", "\n</HTML>");
    cuesheet3.replace("<title>", "    <TITLE>");
    cuesheet3.replace("</title>", "</TITLE>");
    cuesheet3.replace("<style", "\n<STYLE");
    cuesheet3.replace("</style>", "\n</STYLE>");
    cuesheet3.replace("</span>", "</SPAN>");

    cuesheet3.replace("<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0//EN\" \"http://www.w3.org/TR/REC-html40/strict.dtd\">",
                      "<!DOCTYPE html>");  // get rid of old style, replace with new style for better W3 compliance

    cuesheet3.replace(QRegularExpression("<STYLE type=\"text/css\">.*</STYLE>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::DotMatchesEverythingOption), "");  // delete entire STYLE section

    // multi-step replacement
//    qDebug().noquote() << "***** REALLY BEFORE:\n" << cuesheet3;
    //      <SPAN style="font-family:'Verdana'; font-size:large; color:#000000; background-color:#ffffe0;">
    cuesheet3.replace(QRegularExpression("\"font-family:'Verdana'; font-size:large; color:#000000;( background-color:#ffffe0;)*\""),"\"XXXXX\""); // must go back to USER'S choices in cuesheet2.css
//    qDebug().noquote() << "***** BEFORE:\n" << cuesheet3;
    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"XXXXX\">"),"<SPAN>");
//    qDebug().noquote() << "***** AFTER:\n" << cuesheet3;

    // now replace null SPAN tags
    QRegularExpression nullStyleRegExp("<SPAN>(.*)</SPAN>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
//    nullStyleRegExp.setMinimal(true);
//    nullStyleRegExp.setCaseSensitivity(Qt::CaseInsensitive);
    cuesheet3.replace(nullStyleRegExp,"\\1");  // don't be greedy, and replace <SPAN>foo</SPAN> with foo

    // TODO: bold -- <SPAN style="font-family:'Verdana'; font-size:large; font-weight:600; color:#000000;">
    // TODO: italic -- TBD
    // TODO: get rid of style="background-color:#ffffe0;, yellowish, put at top once
    // TODO: get rid of these, use body: <SPAN style="font-family:'Verdana'; font-size:large; color:#000000;">

    QRegularExpression P2BRRegExp("<p>(.*)</p>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(P2BRRegExp,"\\1<BR>");  // don't be greedy, and replace the unneeded <P>...</P>
    QRegularExpression BRTableRegExp("<BR>[\\s\n]*(</?t[ard])", QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(BRTableRegExp,"\\1");  // replace the unneeded <BR> before <table or <td or <tr
    cuesheet3.replace("<BR>\n    \n", "<BR>\n");
    cuesheet3.replace("<BR>\n\n", "<BR>\n");
    cuesheet3.replace("<BODY>\n\n", "<BODY>\n");

    cuesheet3.replace("<SPAN class=\"hdr\">", "\n    <SPAN class=\"hdr\">"); // a little extra space to make it easier to read
    cuesheet3.replace("    <BR>\n</BODY>", "</BODY>"); // cleanup on aisle 7
    cuesheet3.replace("<BR>\n</BODY>", "\n</BODY>"); // get rid of that last NL-equivalent at the end of the file (is this OK?)

    return cuesheet3;
}

// postProcessHTMLtoSemanticHTML(): the TITLE from the user's title and label, and the SquareDesk version that wrote the file
static QString updateTitleAndVersion(QString cuesheet3)
{
    // Let's update the TITLE
    QRegularExpressionMatch match2;
    QRegularExpression oldTitle("<TITLE>(.*)</TITLE>", QRegularExpression::DotMatchesEverythingOption);
    bool b2 = cuesheet3.contains(oldTitle, &match2);
   if (b2) {
       // qDebug() << "Found TITLE: " << match2.captured(1);
       cuesheet3.replace("<TITLE>", "<META charset=\"UTF-8\">\n    <TITLE>");  // W3 likes to see a character encoding
                                                                           //  should be only 1 in the whole document
   }

    QString userTitle;
    QRegularExpressionMatch match3;
    bool b3 = cuesheet3.contains(QRegularExpression("<SPAN class=\"title\">(.*)</SPAN>",
                                                    QRegularExpression::InvertedGreedinessOption),  // don't be greedy
                                 &match3); // find user-selected Title
    if (b3) {
        userTitle = match3.captured(1);
//        qDebug() << "Found userTitle: " << userTitle;
    }

    QString userLabel;
    QRegularExpressionMatch match4;
    bool b4 = cuesheet3.contains(QRegularExpression("<SPAN class=\"label\">(.*)</SPAN>",
                                                    QRegularExpression::InvertedGreedinessOption),  // don't be greedy
                                 &match4); // find user-selected Label
    if (b4) {
        userLabel= match4.captured(1);
//        qDebug() << "Found userLabel: " << userLabel;
    }

    QString newTitleString = QString("<TITLE>") + userTitle + " " + userLabel + QString("</TITLE>");
    if (b2) {
        // if there was a TITLE section, replace it
        cuesheet3.replace(oldTitle, newTitleString);
    } else {
        // else, add in a new TITLE section
        cuesheet3.replace("<HEAD>", QString("<HEAD>\n    ") + newTitleString + "\n");
    }

    // put the <link rel="STYLESHEET" type="text/css" href="cuesheet2.css"> back in
    // TODO: replace this with inline STYLE inside HEAD
    if (!cuesheet3.contains("<link",Qt::CaseInsensitive)) {
//        qDebug() << "Putting the <LINK> back in...";
        cuesheet3.replace("</TITLE>","</TITLE>\n    <LINK rel=\"STYLESHEET\" type=\"text/css\" href=\"cuesheet2.css\">");
    }

    // remove the link now, since the stylesheet is made internal to each file (and removed and replaced when edited)
    QRegularExpression linkRegex("<LINK[\\s\n]+rel=\"STYLESHEET\"[\\s\n]+type=\"text/css\"[\\s\n]+href=\"cuesheet2.css\">", QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(linkRegex, "");

    // let's always stick in a version number when we write, just in case we need to debug.
//    qDebug() << "cuesheetSquareDeskVersion: " << cuesheetSquareDeskVersion; // version number of SquareDesk that wrote the file we read in
    QString newVersionString = QString("<!-- squaredesk:version = ") + QString(VERSIONSTRING) + QString(" -->");
//    qDebug() << "newVersionString: " << newVersionString; // current version of SquareDesk
    cuesheet3.replace("<HEAD>", QString("<HEAD> ") + newVersionString); // always write version number

    return cuesheet3;
}

// ------------------------
QString MainWindow::postProcessHTMLtoSemanticHTML(QString cuesheet) {
    QString cuesheet3 = removeQtEditorFormatting(cuesheet);
    cuesheet3 = spansToSemanticMarkup(cuesheet3);
    cuesheet3 = removeLeftoverSpansAndParagraphs(cuesheet3);
    cuesheet3 = normalizeDocumentTags(cuesheet3);
    cuesheet3 = updateTitleAndVersion(cuesheet3);

    // Now, insert the stylesheet into the file, so that it can be viewed standalone in a browser.
    QString cssStylesheet = ui->textBrowserCueSheet->document()->defaultStyleSheet();
    cssStylesheet.replace("\n", "\n        ");
    QRegularExpression endTitle1("</TITLE>\n");
    QString newCSS = QString("</TITLE>\n    <STYLE>\n        ") + cssStylesheet + "\n    </STYLE>";
    cuesheet3.replace(endTitle1, newCSS);

    return(cuesheet3);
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

    // qDebug() << "HTML:\n" << HTML;
    return(HTML);
}
