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

// Turns the HTML that QTextEdit writes for an edited cuesheet into the semantic HTML that
//   SquareDesk saves: class="hdr", "title", ... spans, <B>/<I>, and one stylesheet in the HEAD.
//   Moved out of lyricsEditor_html.cpp so that it can be tested (issue #37).

#include "cuesheethtml.h"

#include <QRegularExpression>

// postProcessHTMLtoSemanticHTML(): remove the margins, fonts and other formatting that QTextEdit adds
static QString removeQtEditorFormatting(QString cuesheet)
{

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
        .replace(QRegularExpression("-qt-block-indent:[0-9]+;"), "");

    // get rid of unwanted QTextEdit tags
    QRegularExpression styleRegExp("(<STYLE.*</STYLE>)|(<META.*>)", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    //    styleRegExp.setMinimal(true);
    //    styleRegExp.setCaseSensitivity(Qt::CaseInsensitive);
    cuesheet.replace(styleRegExp, ""); // don't be greedy

    QString cuesheet3 = cuesheet; // NOTE: no longer using libtidy here

    cuesheet3.replace("Arial Black", "Verdana"); // get rid of that!
    cuesheet3.replace(".SF NS Text", "Verdana"); // get rid of that one, too!
    cuesheet3.replace("Helvetica Neue", "Verdana"); // yep.
    cuesheet3.replace("Minion", "Verdana"); // where did this one come from?
    cuesheet3.replace("Arial,Helvetica,sans-serif", "Verdana");
    cuesheet3.replace("arial,sans-serif", "Verdana");
    cuesheet3.replace("Menlo", "Verdana");
    cuesheet3.replace("ArialMT", "Verdana");

    cuesheet3.replace("font-family:'Verdana';", ""); // eliminate all the fonts (CSS will take care of this)

    return cuesheet3;
}

// <SPAN style="...font-weight:600+...">text</SPAN> -> <B>text</B>, and font-style:italic -> <I>
static QString boldItalicSpansToTags(const QString &in)
{
    static const QRegularExpression span(
        "<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]*(?:font-size:(?:[a-z-]+|\\d+pt);[\\s\n]*)?"
        "(?:font-weight:(\\d+);[\\s\n]*)?(?:font-style:(italic);[\\s\n]*)?"
        "(?:color:#000000;[\\s\n]*)?\">(.*)</SPAN>",
        QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);

    QString out;
    qsizetype last = 0;
    QRegularExpressionMatchIterator it = span.globalMatch(in);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const bool bold = !m.captured(1).isEmpty() && m.captured(1).toInt() >= 600;
        const bool italic = !m.captured(2).isEmpty();
        if (!bold && !italic) {
            continue; // plain text spans are removed later
        }
        out += in.mid(last, m.capturedStart() - last);
        QString text = m.captured(3);
        if (italic) {
            text = "<I>" + text + "</I>";
        }
        if (bold) {
            text = "<B>" + text + "</B>";
        }
        out += text;
        last = m.capturedEnd();
    }
    out += in.mid(last);
    return out;
}

// postProcessHTMLtoSemanticHTML(): the QTextEdit spans for header, label, artist, title, bold, italic and lyrics become
//   semantic classes and tags
static QString spansToSemanticMarkup(QString cuesheet3)
{
    // The yellowish background of the page is set once, on BODY (in the stylesheet in the HEAD), so it
    //   is removed from the inline styles of the spans and paragraphs (issue #37).
    cuesheet3.replace(QRegularExpression("[\\s\n]*background-color:#ffffe0;", QRegularExpression::CaseInsensitiveOption), "");

    // now the semantic replacement.
    // assumes that QTextEdit spits out spans in a consistent way
    // Spaces and line breaks (from line wrapping) between the declarations are allowed: [\\s\n]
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
                                     QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(HeaderRegExp1, "<SPAN class=\"hdr\">");
    QRegularExpression HeaderRegExp2("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(large|x-large|\\d+pt);[\\s\n]+color:#ff0002;[\\s\n]+background-color:#ffffe0;\">",
                                     QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(HeaderRegExp2, "<SPAN class=\"hdr\">");

    // LABEL ---------
    //    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Verdana'; font-size:medium; color:#60c060;[\\s\n]*(background-color:#ffffe0;)*\">"),
    //                             "<SPAN class=\"label\">");

    // <span    style=" font-size:medium; color:#60c060;   ">
    // <span style=" font-size:25pt; color:#60c060;">
    // <span style=" font-size:25pt; color:#60c060; background-color:#ffffe0;">
    // <span style="  font-size:medium; color:#60c060;">
    QRegularExpression LabelRegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(medium|\\d+pt);[\\s\n]+color:#60c060;[\\s\n]*\">",
                                   QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(LabelRegExp, "<SPAN class=\"label\">");
    QRegularExpression LabelRegExp2("<SPAN[\\s\n]*style=[\\s\n]*\"[\\s\n]+font-size:(medium|\\d+pt);[\\s\n]+color:#60c060;[\\s\n]+background-color:#ffffe0;\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(LabelRegExp2, "<SPAN class=\"label\">");

    // ARTIST ---------
    //    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Verdana'; font-size:medium; color:#0000ff;[\\s\n]*(background-color:#ffffe0;)*\">"),
    //                             "<SPAN class=\"artist\">");

    // <span    style=" font-size:medium; color:#0000ff;   ">
    // <span style=" font-size:25pt; color:#0000ff;">
    // <span style=" font-size:25pt; color:#0000ff; background-color:#ffffe0;">
    // <span style="  font-size:medium; color:#0000ff;">
    QRegularExpression ArtistRegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(medium|\\d+pt);[\\s\n]+color:#0000ff;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(ArtistRegExp, "<SPAN class=\"artist\">");
    QRegularExpression ArtistRegExp2("<SPAN[\\s\n]*style=[\\s\n]*\"[\\s\n]+font-size:(medium|\\d+pt);[\\s\n]+color:#0000ff;[\\s\n]*background-color:#ffffe0;\">",
                                     QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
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
                                   QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(TitleRegExp, "<SPAN class=\"title\">");
    QRegularExpression TitleRegExp2("<SPAN[\\s\n]*style=[\\s\n]*\".* font-size:\\d+pt; color:#010101;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(TitleRegExp2, "<SPAN class=\"title\">");

    // BOLD, ITALIC, BOLD ITALIC ---------
    // Ordinary (black) text that is bold and/or italic becomes <B> and <I>, whatever its size:
    //   <span style=" font-size:large; font-weight:700; color:#000000;">
    //   <span style="  font-size:25pt; font-weight:600; color:#000000;">
    //   <span style=" font-size:large; font-style:italic; color:#000000;">
    //   <span style="  font-size:large; font-weight:700; font-style:italic; color:#000000;">
    // B outside I: "I then B" renders wrong in QTextEdit (B is lost), "B then I" is right everywhere.
    cuesheet3 = boldItalicSpansToTags(cuesheet3);

    // LYRICS ---------
    // <SPAN style="font-family:'Verdana'; font-size:large; color:#030303; background-color:#ffc0cb;">
    //    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"font-family:'Verdana'; font-size:large; color:#030303; background-color:#ffc0cb;\">"),  // background-color required for lyrics
    //                             "<SPAN class=\"lyrics\">");

    // <span    style=" font-size:large; color:#030303; background-color:#ffc0cb;">
    // <span    style=" font-size:large; color:#030303; background-color:#ffc0cb;">
    // <span style=" font-size:25pt; color:#030303; background-color:#ffc0cb;">
    // <span style="  font-size:large; color:#030303; background-color:#ffc0cb;">
    QRegularExpression LyricsRegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(large|\\d+pt);[\\s\n]+color:#030303;[\\s\n]+background-color:#ffc0cb;[\\s\n]*\">",
                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(LyricsRegExp, "<SPAN class=\"lyrics\">");

    // LYRICS2 (alternate lyrics highlighting, e.g. second singer in a duet, issue #1660) ---------
    // <span    style=" font-size:large; color:#040404; background-color:#c0d9ff;">
    QRegularExpression Lyrics2RegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(large|\\d+pt);[\\s\n]+color:#040404;[\\s\n]+background-color:#c0d9ff;[\\s\n]*\">",
                                     QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(Lyrics2RegExp, "<SPAN class=\"lyrics2\">");

    // LYRICS3 (second alternate lyrics highlighting, issue #1660) ---------
    // <span    style=" font-size:large; color:#050505; background-color:#c0ffd9;">
    QRegularExpression Lyrics3RegExp("<SPAN[\\s\n]+style=[\\s\n]*\"[\\s\n]+font-size:(large|\\d+pt);[\\s\n]+color:#050505;[\\s\n]+background-color:#c0ffd9;[\\s\n]*\">",
                                     QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(Lyrics3RegExp, "<SPAN class=\"lyrics3\">");

    return cuesheet3;
}

// postProcessHTMLtoSemanticHTML(): drop the leftover (black text, empty paragraph) spans and paragraphs
static QString removeLeftoverSpansAndParagraphs(QString cuesheet3)
{
    // BLANK STYLES ON <P> --------

    QRegularExpression PRegExp("<P style=\"[\\s\n]*\">",
                               QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(PRegExp, "<P>\n    ");

    // <BR/> --> <BR/>\n for readability --------
    cuesheet3.replace("<br />", "<br />\n    ");
    cuesheet3.replace(QRegularExpression("<br />[\\s\n]*</span>", QRegularExpression::CaseInsensitiveOption), "<BR></span>");
    cuesheet3.replace(QRegularExpression("white-space: pre-wrap;"), "white-space:normal;"); // messes up line spacing
    cuesheet3.replace("<BR/><", "<BR>\n    <");
    cuesheet3.replace("<BR><", "<BR>\n    <");
    cuesheet3.replace("<br />", "<BR>");
    //    cuesheet3.replace("<P>\n", "");   // there is only one of these, and it's not needed.
    //    cuesheet3.replace("</p>", "");  // there is only one of these, and it's not needed.

    // <span style=" font-size:large; color:#000000;">
    // <span style="  font-size:large; color:#000000;">
    // <span style="  font-size:large; color:#000000;">
    // <span style="  font-size:large; color:#000000;">
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-size:large;[\\s\n]+color:#000000;\">", QRegularExpression::CaseInsensitiveOption), "<span>");
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-family:'Verdana';[\\s\n]+font-size:large;[\\s\n]+color:#000000;[\\s\n]+background-color:#ffffe0;\">", QRegularExpression::CaseInsensitiveOption), "<span>"); // more crap
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-family:'Verdana';[\\s\n]+font-size:large;[\\s\n]+color:#000000;\">", QRegularExpression::CaseInsensitiveOption), "<span>"); // kludge at this point
    cuesheet3.replace(QRegularExpression("<span style=\"[\\s\n]+font-size:\\d+pt;[\\s\n]+color:#000000;[\\s\n]+background-color:#ffffe0;\">",
                                         QRegularExpression::CaseInsensitiveOption),
                      "<span>"); // more kludge
    // <span style=" font-size:large; color:#000000; background-color:#ffffe0;">
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-size:(large|\\d+pt);[\\s\n]+color:#000000;[\\s\n]+background-color:#ffffe0;\">",
                                         QRegularExpression::CaseInsensitiveOption),
                      "<span>"); // kludge at this point
    // <span style=" font-size:25pt; color:#000000;">
    // <span style=" font-size:25pt; color:#000000;">
    // <span style=" font-size:21pt; color:#000000;">
    cuesheet3.replace(QRegularExpression("<span[\\s\n]+style=\"[\\s\n]+font-size:\\d+pt;[\\s\n]+color:#000000;\">",
                                         QRegularExpression::CaseInsensitiveOption),
                      "<span>"); // kludge at this point

    QRegularExpression spanRegExp("<span>(.*)</span>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(spanRegExp, "\\1"); // don't be greedy, and replace <span>anything</span> with anything.  This gets rid of the crappy color:#000000 stuff.

    // <p style="-qt-paragraph-type:empty;        font-size:large; color:#000000; background-color:#ffffe0;"><BR></p>
    // <p style="-qt-paragraph-type:empty;       font-size:large; color:#000000;"><BR>    </p>
    // <p style="-qt-paragraph-type:empty;      "><BR>   </p>
    // <p style="-qt-paragraph-type:empty;        font-family:'Verdana'; font-size:large; color:#000000;">
    // <p style="-qt-paragraph-type:empty;        font-size:25pt; color:#000000; background-color:#ffffe0;">
    cuesheet3.replace("font-family:'Verdana';", ""); // this is specified elsewhere
    QRegularExpression emptyRegExp1("<p style=\"-qt-paragraph-type:empty;[\\s\n]*font-size:(large|\\d+pt); color:#000000; background-color:#ffffe0;\">(.*)</p>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(emptyRegExp1, "\\2"); // don't be greedy, and replace <span>anything</span> with anything.  This gets rid of the crappy empty paragraph stuff.
    QRegularExpression emptyRegExp2("<p style=\"-qt-paragraph-type:empty;[\\s\n]*font-size:large; color:#000000;\">(.*)</p>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(emptyRegExp2, "\\1"); // don't be greedy, and replace <span>anything</span> with anything.  This gets rid of the crappy empty paragraph stuff.
    QRegularExpression emptyRegExp3("<p style=\"-qt-paragraph-type:empty;[\\s\n]*\">(.*)</p>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(emptyRegExp3, "\\1"); // don't be greedy, and replace <span>anything</span> with anything.  This gets rid of the crappy empty paragraph stuff.

    // -------------
    // <p style="        background-color:#ffffe0;">
    cuesheet3.replace(QRegularExpression("<P style=\"[\\s\n]*background-color:#ffffe0;\">", QRegularExpression::CaseInsensitiveOption), "<P>"); // background color already defaults via the BODY statement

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
                                  QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(BodyRegExp, "\n\n<BODY>"); // must go back to USER'S choices in cuesheet2.css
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
                      "<!DOCTYPE html>"); // get rid of old style, replace with new style for better W3 compliance

    cuesheet3.replace(QRegularExpression("<STYLE type=\"text/css\">.*</STYLE>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::DotMatchesEverythingOption), ""); // delete entire STYLE section

    // multi-step replacement
    //      <SPAN style="font-family:'Verdana'; font-size:large; color:#000000; background-color:#ffffe0;">
    cuesheet3.replace(QRegularExpression("\"[\\s\n]*(font-family:'Verdana';[\\s\n]*)?font-size:large;[\\s\n]*color:#000000;[\\s\n]*\""), "\"XXXXX\""); // must go back to USER'S choices in cuesheet2.css
    cuesheet3.replace(QRegularExpression("<SPAN style=[\\s\n]*\"XXXXX\">"), "<SPAN>");

    // now replace null SPAN tags
    QRegularExpression nullStyleRegExp("<SPAN>(.*)</SPAN>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption);
    //    nullStyleRegExp.setMinimal(true);
    //    nullStyleRegExp.setCaseSensitivity(Qt::CaseInsensitive);
    cuesheet3.replace(nullStyleRegExp, "\\1"); // don't be greedy, and replace <SPAN>foo</SPAN> with foo

    // Bold and italic are <B> and <I> by now (spansToSemanticMarkup()), the yellowish background is
    //   set once on BODY, and black body-text spans were removed in removeLeftoverSpansAndParagraphs().

    QRegularExpression P2BRRegExp("<p>(.*)</p>", QRegularExpression::InvertedGreedinessOption | QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cuesheet3.replace(P2BRRegExp, "\\1<BR>"); // don't be greedy, and replace the unneeded <P>...</P>
    QRegularExpression BRTableRegExp("<BR>[\\s\n]*(</?t[ard])", QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(BRTableRegExp, "\\1"); // replace the unneeded <BR> before <table or <td or <tr
    cuesheet3.replace("<BR>\n    \n", "<BR>\n");
    cuesheet3.replace("<BR>\n\n", "<BR>\n");
    cuesheet3.replace("<BODY>\n\n", "<BODY>\n");

    cuesheet3.replace("<SPAN class=\"hdr\">", "\n    <SPAN class=\"hdr\">"); // a little extra space to make it easier to read
    cuesheet3.replace("    <BR>\n</BODY>", "</BODY>"); // cleanup on aisle 7
    cuesheet3.replace("<BR>\n</BODY>", "\n</BODY>"); // get rid of that last NL-equivalent at the end of the file (is this OK?)

    return cuesheet3;
}

// postProcessHTMLtoSemanticHTML(): the TITLE from the user's title and label, and the SquareDesk version that wrote the file
static QString updateTitleAndVersion(QString cuesheet3, const QString &version)
{
    // Let's update the TITLE
    QRegularExpressionMatch match2;
    QRegularExpression oldTitle("<TITLE>(.*)</TITLE>", QRegularExpression::DotMatchesEverythingOption);
    bool b2 = cuesheet3.contains(oldTitle, &match2);
    if (b2) {
        cuesheet3.replace("<TITLE>", "<META charset=\"UTF-8\">\n    <TITLE>"); // W3 likes to see a character encoding
            //  should be only 1 in the whole document
    }

    QString userTitle;
    QRegularExpressionMatch match3;
    // The title and label may be wrapped onto several lines (embedded NL), so . matches NL here
    //   and the whitespace is collapsed for the TITLE.
    bool b3 = cuesheet3.contains(QRegularExpression("<SPAN class=\"title\">(.*)</SPAN>",
                                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::DotMatchesEverythingOption),
                                 &match3); // find user-selected Title
    if (b3) {
        userTitle = match3.captured(1).simplified();
    }

    QString userLabel;
    QRegularExpressionMatch match4;
    bool b4 = cuesheet3.contains(QRegularExpression("<SPAN class=\"label\">(.*)</SPAN>",
                                                    QRegularExpression::InvertedGreedinessOption | QRegularExpression::DotMatchesEverythingOption),
                                 &match4); // find user-selected Label
    if (b4) {
        userLabel = match4.captured(1).simplified();
    }

    QString newTitleString = QString("<TITLE>") + userTitle + " " + userLabel + QString("</TITLE>");
    if (b2) {
        // if there was a TITLE section, replace it
        cuesheet3.replace(oldTitle, newTitleString);
    } else {
        // else, add in a new TITLE section
        cuesheet3.replace("<HEAD>", QString("<HEAD>\n    ") + newTitleString + "\n");
    }

    // The stylesheet is put inline into the HEAD by toSemanticHtml(), so a link to the external
    //   cuesheet2.css (from older files) is dropped.
    QRegularExpression linkRegex("<LINK[\\s\n]+rel=\"STYLESHEET\"[\\s\n]+type=\"text/css\"[\\s\n]+href=\"cuesheet2.css\">", QRegularExpression::CaseInsensitiveOption);
    cuesheet3.replace(linkRegex, "");

    // let's always stick in a version number when we write, just in case we need to debug.
    QString newVersionString = QString("<!-- squaredesk:version = ") + version + QString(" -->");
    cuesheet3.replace("<HEAD>", QString("<HEAD> ") + newVersionString); // always write version number

    return cuesheet3;
}

namespace CuesheetHtml {
QString toSemanticHtml(const QString &qtHtml, const QString &css, const QString &version)
{
    QString cuesheet3 = removeQtEditorFormatting(qtHtml);
    cuesheet3 = spansToSemanticMarkup(cuesheet3);
    cuesheet3 = removeLeftoverSpansAndParagraphs(cuesheet3);
    cuesheet3 = normalizeDocumentTags(cuesheet3);
    cuesheet3 = updateTitleAndVersion(cuesheet3, version);

    // one STYLE block in the HEAD, right after the TITLE
    QString cssStylesheet = css;
    cssStylesheet.replace("\n", "\n        ");
    cuesheet3.replace(QRegularExpression("</TITLE>\n"), "</TITLE>\n    <STYLE>\n        " + cssStylesheet + "\n    </STYLE>");

    return cuesheet3;
}
} // namespace CuesheetHtml
