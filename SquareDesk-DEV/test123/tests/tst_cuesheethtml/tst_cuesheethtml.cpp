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

#include <QtTest>

#include "cuesheethtml.h"

// Input shaped like QTextEdit::toHtml() of an edited cuesheet.
static QString qtDocument(const QString &body)
{
    return QStringLiteral(
               "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0//EN\" \"http://www.w3.org/TR/REC-html40/strict.dtd\">\n"
               "<html><head><meta name=\"qrichtext\" content=\"1\" /><title>old</title><style type=\"text/css\">\n"
               "p, li { white-space: pre-wrap; }\n"
               "</style></head><body style=\" font-family:'Verdana'; font-size:25pt; font-weight:400;\" bgcolor=\"#ffffe0\">\n") +
        body + QStringLiteral("</body></html>");
}

static QString convert(const QString &body)
{
    return CuesheetHtml::toSemanticHtml(qtDocument(body), QStringLiteral("body { color: black; }"),
                                        QStringLiteral("9.9.9"));
}

class TestCuesheetHtml : public QObject
{
    Q_OBJECT

private slots:
    void boldOfAnySizeBecomesB();
    void italicBecomesI();
    void boldItalicNestsBOutsideI();
    void backgroundColorIsSetOnceNotInline();
    void wrappedTitleGoesIntoTitleElement();
    void oneStyleBlockInHeadAndNoLink();
    void versionIsWritten();
};

void TestCuesheetHtml::boldOfAnySizeBecomesB()
{
    const QString out = convert(
        "<p><span style=\"  font-size:25pt; font-weight:600; color:#000000; background-color:#ffffe0;\">LOUD</span></p>\n"
        "<p><span style=\" font-size:large; font-weight:700; color:#000000;\">louder</span></p>\n");
    QVERIFY2(out.contains("<B>LOUD</B>"), qPrintable(out));
    QVERIFY2(out.contains("<B>louder</B>"), qPrintable(out));
}

void TestCuesheetHtml::italicBecomesI()
{
    const QString out = convert("<p><span style=\" font-size:large; font-style:italic; color:#000000;\">soft</span></p>\n");
    QVERIFY2(out.contains("<I>soft</I>"), qPrintable(out));
}

void TestCuesheetHtml::boldItalicNestsBOutsideI()
{
    const QString out = convert(
        "<p><span style=\"  font-size:large; font-weight:700; font-style:italic; color:#000000;\">both</span></p>\n");
    QVERIFY2(out.contains("<B><I>both</I></B>"), qPrintable(out));
}

void TestCuesheetHtml::backgroundColorIsSetOnceNotInline()
{
    const QString out = convert(
        "<p style=\"        background-color:#ffffe0;\"><span style=\" font-size:x-large; color:#ff0002; background-color:#ffffe0;\">OPENER</span></p>\n");
    QVERIFY2(!out.contains("#ffffe0", Qt::CaseInsensitive), qPrintable(out));
    QVERIFY2(out.contains("<SPAN class=\"hdr\">OPENER</SPAN>"), qPrintable(out));
}

void TestCuesheetHtml::wrappedTitleGoesIntoTitleElement()
{
    const QString out = convert(
        "<p><span style=\" font-size:x-large; font-weight:699; color:#010101;\">A Very\nLong Title</span></p>\n"
        "<p><span style=\" font-size:medium; color:#60c060;\">RYL 123</span></p>\n");
    QVERIFY2(out.contains("<TITLE>A Very Long Title RYL 123</TITLE>"), qPrintable(out));
}

void TestCuesheetHtml::oneStyleBlockInHeadAndNoLink()
{
    const QString out = convert("<p>x</p>\n");
    QCOMPARE(out.count("<STYLE>"), 1);
    QVERIFY(out.contains("body { color: black; }"));
    QVERIFY(!out.contains("<LINK", Qt::CaseInsensitive));
    QVERIFY(out.indexOf("<STYLE>") < out.indexOf("</HEAD>"));
}

void TestCuesheetHtml::versionIsWritten()
{
    QVERIFY(convert("<p>x</p>\n").contains("<!-- squaredesk:version = 9.9.9 -->"));
}

QTEST_GUILESS_MAIN(TestCuesheetHtml)
#include "tst_cuesheethtml.moc"
