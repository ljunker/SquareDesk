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

#include "labelparser.h"

#include <QRegularExpression>

// The dashed label names, and the dash-free stand-in each one hides behind.  The stand-ins are
//   deliberately all-caps and wordlike, so they sail through the label regexes as an ordinary
//   label would.
namespace {
struct DashedLabel {
    const char *pattern;
    const char *standIn;
};

const DashedLabel dashedLabels[] = {
    { "(4-[Bb][Aa][Rr]-[Bb])",                        "FOURBARB"  },  // 4-Bar-B
    { "([Cc][Ii][Rr][Cc][Ll][Ee]-[Dd])",              "CIRCLED"   },  // Circle-D
    { "([Jj][Aa][Yy]-[Bb][Aa][Rr]-[Kk][Aa][Yy])",     "JAYBARKAY" },  // Jay-Bar-Kay
};
const int numDashedLabels = sizeof(dashedLabels)/sizeof(dashedLabels[0]);
}

QString DashedLabelMask::apply(const QString &s)
{
    // Built once and reused; the patterns are compile-time constants.
    static QRegularExpression regexes[numDashedLabels] = {
        QRegularExpression(dashedLabels[0].pattern),
        QRegularExpression(dashedLabels[1].pattern),
        QRegularExpression(dashedLabels[2].pattern),
    };

    QString masked = s;
    for (int i = 0; i < numDashedLabels; ++i) {
        QRegularExpressionMatch match;
        if (masked.contains(regexes[i], &match)) {
            original[i] = match.captured(1);
            masked.replace(original[i], dashedLabels[i].standIn);
        }
    }
    return masked;
}

QString DashedLabelMask::unmask(const QString &s) const
{
    QString out = s;
    for (int i = 0; i < numDashedLabels; ++i) {
        if (!original[i].isEmpty()) {
            out.replace(dashedLabels[i].standIn, original[i]);  // original capitalization
        }
    }
    return out;
}

bool parseLabelFieldIntoParts(const QString &s,
                              QString &label, QString &labelnum, QString &labelnum_extra)
{
    label = "";
    labelnum = "";
    labelnum_extra = "";

    const QString trimmed = s.simplified();
    if (trimmed.isEmpty()) {
        return false;
    }

    DashedLabelMask mask;
    const QString masked = mask.apply(trimmed);

    // Non-greedy name, then an optional space/dash separator, then the number, then up to three
    //   trailing letters ("117b", "2534a", "4936B").  Anchored at both ends: this field holds a
    //   label and nothing else, so a partial match would be a misread rather than a find.
    static QRegularExpression regexLabelAndNumber(
        "^(.*?)[\\s\\-]*(\\d{1,5})([A-Za-z]{0,3})$");

    QRegularExpressionMatch match = regexLabelAndNumber.match(masked);
    if (match.hasMatch()) {
        const QString namePart = mask.unmask(match.captured(1)).simplified();

        // A label with no letter in it is not a label -- same reasoning as breakFilenameIntoParts().
        //   Here it means the field held a bare number, so treat the whole thing as the label
        //   rather than inventing a nameless one.
        static QRegularExpression regexHasALetter("[A-Za-z]");
        if (namePart.contains(regexHasALetter)) {
            label          = namePart;
            labelnum       = match.captured(2);
            labelnum_extra = match.captured(3);
            return true;
        }
    }

    // No number in there (or no name in front of it).  The user pointed us at this field and
    //   said it holds the label, so believe them and show it as-is.
    label = mask.unmask(masked).simplified();
    return false;
}

// ---------------------------------------------------------------------------------------------
// breakFilenameIntoParts(), moved here from MainWindow so that it can be unit tested (issue #5).

namespace {
struct FilenameMatchers {
    QRegularExpression regex;
    int title_match;
    int label_match;
    int number_match;
    int additional_label_match;
    int additional_title_match;
};
}

static struct FilenameMatchers *getFilenameMatchersForType(enum SongFilenameMatchingType songFilenameFormat)
{
    static struct FilenameMatchers best_guess_matches[] = {
        { QRegularExpression("^([A-Za-z]{1,9})[\\- ]?(\\d{3,5}[A-Za-z]{0,3})\\s*-\\s*(.*[^0-9]\\d{1,2})$"), 3, 1, 2, -1, -1}, // e.g. "ARROW 946 - Studio 54.mp3"
                                                                                                            // ambiguity breaker: LABEL + 3-5 digit number on the left,
                                                                                                            //   title ending in a 1-2 digit number on the right (numbers
                                                                                                            //   in titles are short; label numbers are 3+ digits)
        { QRegularExpression("^(.*) - ([A-Za-z]{1,9})[\\- ]?([0-9]{1,5}[A-Za-z]{0,3})$"), 1, 2, 3, -1, -1}, // e.g. "Play It Cool - BS 2534a.mp3"
                                                                                                            // e.g. "Strings Galore - Chaparral 117b.mp3"
        { QRegularExpression("^([Oo][Gg][Rr][Mm][Pp]3\\s*\\d{1,5})\\s*-\\s*(.*)$"), 2, 1, -1, -1, -1 },    // e.g. "OGRMP3 04 - Addam's Family.mp3"
        { QRegularExpression("^(4-[Bb][Aa][Rr]-[Bb]\\s*\\d{1,5})\\s*-\\s*(.*)$"), 2, 1, -1, -1, -1 },    // e.g. "4-bar-b 123 - Chicken Plucker"
        { QRegularExpression("^(.*) - ([A-Za-z]+[\\- ]\\d+)( *-?[VMA-C]|\\-\\d+)?$"), 1, 2, -1, 3, -1 },
        { QRegularExpression("^([A-Za-z]+[\\- ]\\d+)(-?[VvMA-C]?) - (.*)$"), 3, 1, -1, 2, -1 },
        { QRegularExpression("^([A-Za-z]+ ?\\d+)([MVmv]?)[ -]+(.*)$/"), 3, 1, -1, 2, -1 },
        { QRegularExpression("^([A-Za-z]?[0-9][A-Z]+[\\- ]?\\d+)([MVmv]?)[ -]+(.*)$"), 3, 1, -1, 2, -1 },
        { QRegularExpression("^(.*) - ([A-Za-z]{1,5}+)[\\- ](\\d+)( .*)?$"), 1, 2, 3, -1, 4 },
        { QRegularExpression("^([A-Za-z]+ ?\\d+)([ABab])?[ -]+(.*)$/"), 3, 1, -1, 2, -1 },
        { QRegularExpression("^([A-Za-z]+\\-\\d+)\\-(.*)/"), 2, 1, -1, -1, -1 },
//    { QRegularExpression("^(\\d+) - (.*)$"), 2, -1, -1, -1, -1 },         // first -1 prematurely ended the search (typo?)
//    { QRegularExpression("^(\\d+\\.)(.*)$"), 2, -1, -1, -1, -1 },         // first -1 prematurely ended the search (typo?)
        { QRegularExpression("^(\\d+)\\s*-\\s*(.*)$"), 2, 1, -1, -1, -1 },  // e.g. "123 - Chicken Plucker"
        { QRegularExpression("^(\\d+\\.)(.*)$"), 2, 1, -1, -1, -1 },            // e.g. "123.Chicken Plucker"
//        { QRegularExpression("^(.*?) - (.*)$"), 2, 1, -1, -1, -1 },           // ? is a non-greedy match (So that "A - B - C", first group only matches "A")
        { QRegularExpression("^([A-Za-z]{1,5}+[\\- ]*\\d+[A-Za-z]*)\\s*-\\s*(.*)$"), 2, 1, -1, -1, -1 }, // e.g. "ABC 123-Chicken Plucker"
        { QRegularExpression("^([A-Za-z]{1,5}+[\\- ]*\\d+[A-Za-z0-9]*)\\s*-\\s*(.*)$"), 2, 1, -1, -1, -1 }, // e.g. "ABC 123h1-Chicken Plucker"
        { QRegularExpression("^([A-Za-z0-9]{1,5}+)\\s*(\\d+)([A-Za-z]{1,2})?\\s*-\\s*(.*?)\\s*(\\(.*\\))?$"), 4, 1, 2, 3, 5 }, // SIR 705b - Papa Was A Rollin Stone (Instrumental).mp3
        { QRegularExpression("^([A-Za-z0-9]{1,5}+)\\s*-\\s*(.*)$"), 2, 1, -1, -1, -1 },    // e.g. "POP - Chicken Plucker" (if it has a dash but fails all other tests,
        { QRegularExpression("^(.*?)\\s*\\-\\s*([A-Za-z]{1,5})(\\d{1,5})\\s*(\\(.*\\))?$"), 1, 2, 3, -1, 4 },    // e.g. "A Summer Song - CHIC3002 (female vocals)
        { QRegularExpression("^(.*?)\\s*\\-\\s*([A-Za-z]{1,7}|4-[Bb][Aa][Rr]-[Bb])-(\\d{1,5})(\\-?([ABab]))?$"), 1, 2, 3, 5, -1 },    // e.g. "Paper Doll - Windsor-4936B"
        { QRegularExpression("^(.*?)\\s*\\-\\s*([A-Za-z]{1,7}|4-[Bb][Aa][Rr]-[Bb]) (\\d{1,5})(\\-?([ABab]))?$"), 1, 2, 3, 5, -1 },    // e.g. "Paper Doll - Windsor 4936B"
        { QRegularExpression("^(.*)\\s*\\-\\s*([A-Za-z ]+)\\s*([0-9]{1,5}[A-Za-z]{0,3})$"), 1, 2, 3, -1, -1}, // e.g. "Streets of London - New Beat 203a.mp3"

        { QRegularExpression(), -1, -1, -1, -1, -1 }
    };
    static struct FilenameMatchers label_first_matches[] = {
        { QRegularExpression("^(.*)\\s*-\\s*(.*)$"), 2, 1, -1, -1, -1 },    // e.g. "ABC123X - Chicken Plucker"
        { QRegularExpression(), -1, -1, -1, -1, -1 }
    };
    static struct FilenameMatchers filename_first_matches[] = {
        { QRegularExpression("^(.*)\\s*-\\s*(.*)$"), 1, 2, -1, -1, -1 },    // e.g. "Chicken Plucker - ABC123X"
        { QRegularExpression(), -1, -1, -1, -1, -1 }
    };

    switch (songFilenameFormat) {
        case SongFilenameNameDashLabel :
            return filename_first_matches;
        case SongFilenameBestGuess :
            return best_guess_matches;
        case SongFilenameLabelDashName :
//        default:  // all the cases are covered already (default is not needed here)
            return label_first_matches;
    }
    // Shut up the warnings, all the returns happen in the switch above
    return label_first_matches;
}

bool breakFilenameIntoParts(const QString &s, SongFilenameMatchingType songFilenameFormat,
                            QString &label, QString &labelnum,
                            QString &labelnum_extra,
                            QString &title, QString &shortTitle)
{
    // DDD(s)
    bool foundParts = true;
    int match_num = 0;
    struct FilenameMatchers *matches = getFilenameMatchersForType(songFilenameFormat);

    // special pre-processing for labels with dashes in their names ("4-Bar-B", "Circle-D",
    //   "Jay-Bar-Kay").  Hoisted into DashedLabelMask so that parseLabelFieldIntoParts() --
    //   which reads a label out of an Apple Music metadata field rather than out of a filename --
    //   handles those same names identically (issue #1747).
    DashedLabelMask dashMask;
    QString s2 = dashMask.apply(s);

    for (match_num = 0;
         matches[match_num].label_match >= 0
             && matches[match_num].title_match >= 0;
         ++match_num) {
        QRegularExpressionMatch match = matches[match_num].regex.match(s2);
        if (match.hasMatch()) {
            if (matches[match_num].label_match >= 0) {
                label = dashMask.unmask(match.captured(matches[match_num].label_match)); // keeps original capitalization
            }
            if (matches[match_num].title_match >= 0) {
                // unmasked too: with the title-first format, the "title" can be a dashed label
                title = dashMask.unmask(match.captured(matches[match_num].title_match));
                shortTitle = title;
            }
            if (matches[match_num].number_match >= 0) {
                labelnum = match.captured(matches[match_num].number_match);
            }
            if (matches[match_num].additional_label_match >= 0) {
                labelnum_extra = match.captured(matches[match_num].additional_label_match);
            }
            if (matches[match_num].additional_title_match >= 0
                && !match.captured(matches[match_num].additional_title_match).isEmpty()) {
                title += " " + match.captured(matches[match_num].additional_title_match);
            }
            break;
        } else {
//                qDebug() << s << "didn't match" << matches[match_num].regex;
        }
    }
    if (!(matches[match_num].label_match >= 0
          && matches[match_num].title_match >= 0)) {
        label = "";
        title = s;
        foundParts = false;
    }

    label = label.simplified();

    if (labelnum.length() == 0)
    {
        static QRegularExpression regexLabelPlusNum = QRegularExpression("^(\\w+)[\\- ](\\d+)(\\w?)$");
        // Masked again, so that "4-Bar-B 6039" splits like "RIV 307" does
        DashedLabelMask labelMask;
        QRegularExpressionMatch match = regexLabelPlusNum.match(labelMask.apply(label));
        if (match.hasMatch())
        {
            label = labelMask.unmask(match.captured(1));
            labelnum = match.captured(2);
            if (labelnum_extra.length() == 0)
            {
                labelnum_extra = match.captured(3);
            }
            else
            {
                labelnum = labelnum + match.captured(3);
            }
        }
    }
    // A bare number is never a real record label, so don't pretend it is one.  Filenames like
    //   "7 - The Awe And Wonder Of Innocence.m4a" match the generic "^(\d+)\s*-\s*(.*)$" rule
    //   above and used to show up with a Label of "7".  Real labels always contain a letter
    //   ("RIV 307", "4-Bar-B 123"), so if this one doesn't, drop the label entirely and keep
    //   just the title (issue #1740).
    static QRegularExpression regexHasALetter("[A-Za-z]");
    if (!label.isEmpty() && !label.contains(regexHasALetter)) {
        label = "";
        labelnum = "";
        labelnum_extra = "";
    }

    labelnum = labelnum.simplified();
    title = title.simplified();
    shortTitle = shortTitle.simplified();

    return foundParts;
}
