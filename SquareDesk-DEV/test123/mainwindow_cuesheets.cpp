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
// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#include "downloadmanager.h"
#include "perftimer.h"
#include "songlistmodel.h"
#include "mytablewidget.h"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#include "labelparser.h"
#include "cuesheetmatchingdebugdialog.h"
#include "playlistlevelsdelegate.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "mainwindow_cuesheets_internal.h"
#include "utility.h"
#include <QCryptographicHash>
#include <QGraphicsItemGroup>
#include <QGraphicsTextItem>
#include <QCoreApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QSaveFile>
#include <QGuiApplication>
#include <QThread>
#include <QClipboard>
#include <QtSvg/QSvgGenerator>
#include <algorithm>  // for random_shuffle
#include <atomic>
#include <functional>
#include <thread>
#include <vector>
#include <utility>

#include <taglib/toolkit/tlist.h>
#include <taglib/fileref.h>
#include <taglib/toolkit/tfile.h>
#include <taglib/tag.h>
#include <taglib/toolkit/tpropertymap.h>

#include <taglib/mpeg/mpegfile.h>
#include <taglib/mp4/mp4file.h>
#include <taglib/mp4/mp4tag.h>
#include <taglib/mp4/mp4item.h>
#include <taglib/mpeg/id3v2/id3v2tag.h>
#include <taglib/mpeg/id3v2/id3v2frame.h>
#include <taglib/mpeg/id3v2/id3v2header.h>

#include <taglib/mpeg/id3v2/frames/unsynchronizedlyricsframe.h>
#include <taglib/mpeg/id3v2/frames/commentsframe.h>
#include <taglib/mpeg/id3v2/frames/textidentificationframe.h>
using namespace TagLib;

struct FilenameMatchers {
    QRegularExpression regex;
    int title_match;
    int label_match;
    int number_match;
    int additional_label_match;
    int additional_title_match;
};

struct FilenameMatchers *getFilenameMatchersForType(enum SongFilenameMatchingType songFilenameFormat)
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

// Public wrapper for filename parsing
bool MainWindow::parseFilenameIntoParts(const QString &s,
                                        QString &label, QString &labelnum,
                                        QString &labelnum_extra,
                                        QString &title, QString &shortTitle)
{
    return breakFilenameIntoParts(s, label, labelnum, labelnum_extra, title, shortTitle);
}

bool MainWindow::breakFilenameIntoParts(const QString &s,
                                        QString &label, QString &labelnum,
                                        QString &labelnum_extra,
                                        QString &title, QString &shortTitle )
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
                title = match.captured(matches[match_num].title_match);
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
        QRegularExpressionMatch match = regexLabelPlusNum.match(label);
        if (match.hasMatch())
        {
            label = match.captured(1);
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


bool CompareCuesheetWithRanking(CuesheetWithRanking *a, CuesheetWithRanking *b)
{
    if (a->score == b->score) {
        return a->name < b->name;  // if scores are equal, sort names lexicographically (note: should be QCollator numericMode() for natural sort order)
    }
    // else:
    return a->score > b->score;
}

// -----------------------------------------------------------------
QStringList splitIntoWords(const QString &str1)
{
    // let's ignore anything that is in parentheses
    //   e.g. RR 150 - Dream Lover (BECK)
    //        RR 150 - Dream Lover (no melody)

    // if (str1.contains("Want To Miss A Thing", Qt::CaseInsensitive)) {
    //     qDebug() << "DEBUG";
    // }

    QString str = str1;
    QRegularExpression regex("\\([^()]*\\)");

    // Keep replacing until no more matches are found
    QRegularExpressionMatch match;
    while ((match = regex.match(str)).hasMatch()) {
        str.remove(match.capturedStart(), match.capturedLength());
    }

    str = str.simplified(); // AND, trim space at start/end, consolidate other whitespace

    // -----------------------
//    static QRegularExpression regexNotAlnum(QRegularExpression("\\W+"));
    static QRegularExpression regexNotAlnum(QRegularExpression("[^a-zA-Z0-9_']+"));

    QStringList words = str.split(regexNotAlnum);

    static QRegularExpression LetterNumber("[A-Z][0-9]|[0-9][A-Z]"); // do we need to split?  Most of the time, no.
    QRegularExpressionMatch quickmatch(LetterNumber.match(str));

    if (quickmatch.hasMatch()) {
        static QRegularExpression regexLettersAndNumbers("^([A-Z]+)([0-9].*)$");
        static QRegularExpression regexNumbersAndLetters("^([0-9]+)([A-Z].*)$");
//        qDebug() << "quickmatch!";
        // we gotta split it one word at a time
//        words = str.split(regexNotAlnum);
        for (int i = 0; i < words.length(); ++i)
        {
            bool splitFurther = true;

            while (splitFurther)
            {
                splitFurther = false;
                QRegularExpressionMatch match(regexLettersAndNumbers.match(words[i]));
                if (match.hasMatch())
                {
                    words.append(match.captured(1));
                    words[i] = match.captured(2);
                    splitFurther = true;
                }
                match = regexNumbersAndLetters.match(words[i]);
                if (match.hasMatch())
                {
                    splitFurther = true;
                    words.append(match.captured(1));
                    words[i] = match.captured(2);
                }
            }
        }
    }
    // else no splitting needed (e.g. it's already split, as is the case for most cuesheets)
    //   so we skip the per-word splitting, and go right to sorting
    words.sort(Qt::CaseInsensitive);
    return words;
}

int compareSortedWordListsForRelevance(const QStringList &l1, const QStringList l2)
{
    int i1 = 0, i2 = 0;
    int score = 0;

    while (i1 < l1.length() &&  i2 < l2.length())
    {
        int comp = l1[i1].compare(l2[i2], Qt::CaseInsensitive);

        if (comp == 0)
        {
            ++score;
            ++i1;
            ++i2;
        }
        else if (comp < 0)
        {
            ++i1;
        }
        else
        {
            ++i2;
        }
    }

    // qDebug() << "compareSortedWordLists:" << score << l1.length() << l2.length();

    if (l1.length() >= 2 && l2.length() >= 2 &&
        (
            (score > ((l1.length() + l2.length()) / 4))
            || ((score >= ((l1.length() + l2.length() - 4) / 2)) &&
                (l1.length() >= 4) &&
                (l2.length() >= 4)) // 1/2 or more of the words matched, NOT including the label and label#, e.g. "RIV 123 - Dream Lover"
                                   // AND these are not 1-word titles
            || (score >= l1.length())                       // all of l1 words matched something in l2
            || (score >= l2.length())                       // all of l2 words matched something in l1
            || score >= 4)
        )
    {
//        QString s1 = l1.join("-");
//        QString s2 = l2.join("-");
        return score * 100 + 50 * (abs(l1.length() - l2.length()));
    }
    else
        return 0;
}

// ---------------------------------------------------------------------------------------------
// The steps of MP3FilenameVsCuesheetnameScore().
//
// Every QRegularExpression in these is static const: the score is computed millions of
//   times (once per song x cuesheet pair) when building the Levels column and the ?call
//   search index, and rebuilding 7 regexes per call made it 2.7x slower, with identical
//   results (Issue #1598). Static locals are initialized thread-safely, and const matching
//   is safe to do from several threads at once, which buildCuesheetSearchIndex() relies on.

// Helper function to calculate Levenshtein distance
static int levenshteinDistance(const QString &s1, const QString &s2) {
    const int len1 = s1.size();
    const int len2 = s2.size();

    QVector<QVector<int>> d(len1 + 1, QVector<int>(len2 + 1));

    for (int i = 0; i <= len1; i++)
        d[i][0] = i;

    for (int j = 0; j <= len2; j++)
        d[0][j] = j;

    for (int i = 1; i <= len1; i++) {
        for (int j = 1; j <= len2; j++) {
            int cost = (s1[i-1].toLower() == s2[j-1].toLower()) ? 0 : 1;

            d[i][j] = qMin(qMin(
                d[i-1][j] + 1,     // deletion
                d[i][j-1] + 1),    // insertion
                d[i-1][j-1] + cost // substitution
            );

            // Check for transposition (adjacent character swap)
            if (i > 1 && j > 1 &&
                s1[i-1].toLower() == s2[j-2].toLower() &&
                s1[i-2].toLower() == s2[j-1].toLower()) {
                d[i][j] = qMin(d[i][j], d[i-2][j-2] + cost);
            }
        }
    }
    return d[len1][len2];
}

// Helper function to check if words are "fuzzy equal"
static bool fuzzyWordEqual(const QString &w1, const QString &w2) {
    // First check exact match
    if (w1.compare(w2, Qt::CaseInsensitive) == 0)
        return true;

    // Different length check (one character added/removed)
    int lenDiff = w1.length() - w2.length();
    if (qAbs(lenDiff) > 1)
        return false;

    // Check for transposed letters
    if (w1.length() == w2.length() && w1.length() >= 2) {
        for (int i = 0; i < w1.length() - 1; i++) {
            QString transposed = w1;
            // Swap adjacent characters
            QChar temp = transposed[i];
            transposed[i] = transposed[i+1];
            transposed[i+1] = temp;

            if (transposed.compare(w2, Qt::CaseInsensitive) == 0)
                return true;
        }
    }

    // Calculate Levenshtein distance
    int distance = levenshteinDistance(w1, w2);

    // Allow 1 edit (character changed, added, or removed)
    return distance <= 1;
}

// Helper function to check if two labels are "fuzzy equal", using the labelName <-> labelID map
static bool labelWordEqual(const QMultiMap<QString, QString> &labelName2labelID, const QString &w1, const QString &w2) {
    // check it both ways
    // qDebug() << "labelWordEqual" << w1 << w2;
    // qDebug() << "labelName2labelID" << labelName2labelID;

    if (w1 == w2) {
        return(true); // if both are two-word label names, they DO match
    }

    // way 1:
    QStringList sl1 = labelName2labelID.values(w1.toLower());
    if (sl1.contains(w2.toLower())) {
        // example:  "RR" in w1 matches either "Rhythm" or "Rhythm Records" in w2
        return true;
    }
    // way 2:
    QStringList sl2 = labelName2labelID.values(w2.toLower());
    if (sl2.contains(w1.toLower())) {
        // example:  "RR" in w2 matches either "Rhythm" or "Rhythm Records" in w1
        return true;
    }
    return false;
}

// Function to filter words that are 1-2 characters long
static QStringList filterShortWords(const QStringList &words) {
    QStringList filtered;
    for (const QString &word : words) {
        if (word.length() > 2) {
            filtered.append(word);
        }
    }
    return filtered;
}

// Remove text in parentheses
static QString removeParentheses(QString str) {
    static const QRegularExpression regex("\\([^()]*\\)");
    QRegularExpressionMatch match;
    while ((match = regex.match(str)).hasMatch()) {
        str.remove(match.capturedStart(), match.capturedLength());
    }
    return str;
}

// Step 1: Preprocess both filenames
static void preprocessNamesForScore(const QString &fn, const QString &cn, QString &mp3Name, QString &cuesheetName,
                                    QTextEdit *debugOut)
{
    // Remove text in parentheses
    mp3Name = removeParentheses(fn);
    cuesheetName = removeParentheses(cn);

    if (debugOut != nullptr) {
        debugOut->append("Step 1: Preprocessing - Remove parentheses");
        debugOut->append(QString("  MP3:      '%1' -> '%2'").arg(fn, mp3Name));
        debugOut->append(QString("  Cuesheet: '%1' -> '%2'").arg(cn, cuesheetName));
    }

    // Step 1b. Trim and simplify (collapse multiple spaces)
    mp3Name = mp3Name.simplified();
    cuesheetName = cuesheetName.simplified();

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("After simplifying whitespace:");
        debugOut->append(QString("  MP3:      '%1'").arg(mp3Name));
        debugOut->append(QString("  Cuesheet: '%1'").arg(cuesheetName));
    }

    // Step 1c. I like to use cuesheet filenames like "Blue.2.html"
    //   this removes the .2 part, for matching purposes
    QString beforeDotRemoval = cuesheetName;
    static const QRegularExpression dotNumAtEnd("\\.[0-9]?$");
    cuesheetName.replace(dotNumAtEnd, ""); // THIS IS NOT WORKING HERE

    if (debugOut != nullptr && beforeDotRemoval != cuesheetName) {
        debugOut->append(QString("After removing dot-number: '%1' -> '%2'").arg(beforeDotRemoval, cuesheetName));
    }

    // Step 1d. Special processing for New Beat's use of double dashes.
    //   e.g. "Only You - NB-303"
    QString beforeNewBeatProcessing = cuesheetName;
    static const QRegularExpression NewBeatAndNumber("NB-([0-9]?)");

    // do cuesheet
    cuesheetName.replace(NewBeatAndNumber, "NB \\1");

    if (debugOut != nullptr && beforeNewBeatProcessing != cuesheetName) {
        debugOut->append(QString("Cuesheet after New Beat processing: '%1' -> '%2'").arg(beforeNewBeatProcessing, cuesheetName));
    }

    // do mp3 filename
    beforeNewBeatProcessing = mp3Name;
    mp3Name.replace(NewBeatAndNumber, "NB \\1");

    if (debugOut != nullptr && beforeNewBeatProcessing != mp3Name) {
        debugOut->append(QString("Audio filename after New Beat processing: '%1' -> '%2'").arg(beforeNewBeatProcessing, mp3Name));
    }
}

// Steps 3 and 4: 95 if the cuesheet name contains all the words of the audio filename in
//   order, 90 if it is the other way around, 0 otherwise
static int wordContainmentScore(const QString &mp3Name, const QString &cuesheetName, QTextEdit *debugOut)
{
    static const QRegularExpression wsRegex("\\s+");

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 3: Split filenames into words and filter");
    }

    // Step 3: Split filenames into words for comparison and filter short words
    QStringList mp3AllWords = mp3Name.split(wsRegex);
    QStringList cuesheetAllWords = cuesheetName.split(wsRegex);

    QStringList mp3Words = filterShortWords(mp3AllWords);
    QStringList cuesheetWords = filterShortWords(cuesheetAllWords);

    if (debugOut != nullptr) {
        debugOut->append(QString("  MP3 all words: [%1]").arg(mp3AllWords.join(", ")));
        debugOut->append(QString("  MP3 filtered words (>2 chars): [%1]").arg(mp3Words.join(", ")));
        debugOut->append(QString("  Cuesheet all words: [%1]").arg(cuesheetAllWords.join(", ")));
        debugOut->append(QString("  Cuesheet filtered words (>2 chars): [%1]").arg(cuesheetWords.join(", ")));
    }

    // If filtering removed all words, use the original lists
    if (mp3Words.isEmpty() && !mp3AllWords.isEmpty()) {
        mp3Words = mp3AllWords;
        if (debugOut != nullptr) {
            debugOut->append("  Using original MP3 words (filtering removed all)");
        }
    }
    if (cuesheetWords.isEmpty() && !cuesheetAllWords.isEmpty()) {
        cuesheetWords = cuesheetAllWords;
        if (debugOut != nullptr) {
            debugOut->append("  Using original cuesheet words (filtering removed all)");
        }
    }

    mp3Words.sort(Qt::CaseInsensitive);
    cuesheetWords.sort(Qt::CaseInsensitive);

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 4: Check if cuesheet words contained in mp3 words or vise-versa (with FUZZY word matching)");
        debugOut->append(QString("  mp3Words:      [%1]").arg(mp3Words.join(";")));
        debugOut->append(QString("  cuesheetWords: [%1]").arg(cuesheetWords.join(";")));
    }

    // Step 4: Check if one contains all words of the other in same order (with fuzzy matching)
    bool mp3ContainsAllCuesheet = true;
    bool cuesheetContainsAllMp3 = true;
    int mp3Index = 0;
    int cuesheetIndex = 0;

    // Check if cuesheet contains all mp3 words in order
    while (mp3Index < mp3Words.size() && cuesheetIndex < cuesheetWords.size()) {
        if (fuzzyWordEqual(mp3Words[mp3Index], cuesheetWords[cuesheetIndex])) {
            mp3Index++;
            cuesheetIndex++;
        } else {
            cuesheetIndex++;
            cuesheetContainsAllMp3 = false;
        }
    }
    if (mp3Index < mp3Words.size()) {
        cuesheetContainsAllMp3 = false; // Didn't find all mp3 words
    }

    // Reset and check if mp3 contains all cuesheet words in order
    mp3Index = 0;
    cuesheetIndex = 0;
    while (cuesheetIndex < cuesheetWords.size() && mp3Index < mp3Words.size()) {
        if (fuzzyWordEqual(cuesheetWords[cuesheetIndex], mp3Words[mp3Index])) {
            cuesheetIndex++;
            mp3Index++;
        } else {
            mp3Index++;
            mp3ContainsAllCuesheet = false;
        }
    }
    if (cuesheetIndex < cuesheetWords.size()) {
        mp3ContainsAllCuesheet = false; // Didn't find all cuesheet words
    }

    if (cuesheetContainsAllMp3 && mp3Words.size() >= 2) {
        if (debugOut != nullptr) {
            debugOut->append(QString("✓ Cuesheet contains all %1 MP3 words in order -> SCORE: 95").arg(mp3Words.size()));
        }
        return 95;
    }
    if (mp3ContainsAllCuesheet && cuesheetWords.size() >= 2) {
        if (debugOut != nullptr) {
            debugOut->append(QString("✓ MP3 contains all %1 cuesheet words in order -> SCORE: 90").arg(cuesheetWords.size()));
        }
        return 90;
    }

    if (debugOut != nullptr) {
        debugOut->append("✗ No complete word containment pattern found");
    }
    return 0;
}

// Step 5: the label, label number, label extra and title of a (preprocessed) filename
namespace {
struct ParsedName {
    QString label;
    QString labelNum;
    QString labelExtra;
    QString title;
    bool reversed = false;
};
}

static ParsedName parseFilenameForScore(const QString &name, QTextEdit *debugOut) {
    ParsedName result;

    // Try standard format: LABEL NUM[EXTRA] - TITLE
    static const QRegularExpression stdFormat("^([A-Za-z ]{1,20})\\s*([0-9]{1,5})([A-Za-z]{0,4})?\\s*-\\s*(.+)$",
                                QRegularExpression::CaseInsensitiveOption);

    // Try reversed format: TITLE - LABEL NUM[EXTRA]
    static const QRegularExpression revFormat("^(.+)\\s*-\\s*([A-Za-z ]{1,20})\\s*([0-9]{1,5})([A-Za-z]{0,4})?$",
                                QRegularExpression::CaseInsensitiveOption);

    QRegularExpressionMatch match = stdFormat.match(name);
    if (match.hasMatch()) {
        result.label = match.captured(1);
        result.labelNum = match.captured(2);
        result.labelExtra = match.captured(3);
        result.title = match.captured(4);
        result.reversed = false;
        // qDebug() << "NORMAL ORDER: " << name;
        if (debugOut != nullptr) {
            debugOut->append(QString("  '%1' appears to be NORMAL order.").arg(name));
        }
        return result;
    }

    match = revFormat.match(name);
    if (match.hasMatch()) {
        result.title = match.captured(1);
        result.label = match.captured(2);
        result.labelNum = match.captured(3);
        result.labelExtra = match.captured(4);
        result.reversed = true;
        // qDebug() << "REVERSED ORDER: " << name;
        if (debugOut != nullptr) {
            debugOut->append(QString("  '%1' appears to be REVERSED order.").arg(name));
        }
        return result;
    }

    // If no match, just consider the whole thing as title
    result.title = name;
    // qDebug() << "NEITHER ORDER: " << name;
    if (debugOut != nullptr) {
        debugOut->append(QString("  '%1': could not determine normal vs reversed order.").arg(name));
    }
    return result;
}

// Step 6: points for matching label + label number (36), and label extras (2)
static int labelMatchScore(const ParsedName &mp3Parsed, const ParsedName &cuesheetParsed,
                           const QMultiMap<QString, QString> &labelName2labelID, QTextEdit *debugOut)
{
    int score = 0;

    bool labelMatch = false;
    bool labelNumberMatch = false;

    // Check if labels match (use fuzzy matching)
    if (!mp3Parsed.label.isEmpty() && !cuesheetParsed.label.isEmpty()) {
        if (false && fuzzyWordEqual(mp3Parsed.label, cuesheetParsed.label)) {
            // disabled with false &&, because too many false positives, e.g. AEGO/EGO, RR/BR, etc.
            labelMatch = true;
            if (debugOut != nullptr) {
                debugOut->append("  ✓ Labels match (fuzzy)");
            }
        } else if (labelWordEqual(labelName2labelID, mp3Parsed.label, cuesheetParsed.label)) {
            labelMatch = true;
            if (debugOut != nullptr) {
                debugOut->append("  ✓ Labels match (labelName2labelID match)");
            }
        } else {
            if (debugOut != nullptr) {
                debugOut->append("  ✗ Labels don't match");
            }
        }
    } else if (debugOut != nullptr) {
        debugOut->append("  ✗ Labels don't match: one or both were empty");
    }

    // Check if label numbers match (ignore leading zeros)
    if (!mp3Parsed.labelNum.isEmpty() && !cuesheetParsed.labelNum.isEmpty()) {
        int mp3Num = mp3Parsed.labelNum.toInt();
        int cuesheetNum = cuesheetParsed.labelNum.toInt();
        if (mp3Num == cuesheetNum) {
            // score += 20;
            labelNumberMatch = true;
            if (debugOut != nullptr) {
                debugOut->append(QString("  ✓ Label numbers match (%1 == %2)").arg(mp3Num).arg(cuesheetNum));
            }
        } else if (debugOut != nullptr) {
            debugOut->append(QString("  ✗ Label numbers don't match (%1 != %2)").arg(mp3Num).arg(cuesheetNum));
        }
    } else if (debugOut != nullptr) {
        debugOut->append("  - No label numbers to compare");
    }

    if (labelMatch && labelNumberMatch) {
        score += 36;
        if (debugOut != nullptr) {
            debugOut->append("  → Adding 36 points for label+number match");
        }
    }

    // qDebug() << ">>> " << score;

    // Check if label extras match (use fuzzy matching)
    if (!mp3Parsed.labelExtra.isEmpty() && !cuesheetParsed.labelExtra.isEmpty() &&
        fuzzyWordEqual(mp3Parsed.labelExtra, cuesheetParsed.labelExtra)) {
        if (debugOut != nullptr) {
            debugOut->append("  → Adding 2 points for label extras match");
        }
        score += 2;
    }

    return score;
}

// Step 7: points (at most 54) for the longest run of matching words in the titles.
//   score is the running score so far, only used for the debug output.
static int titleMatchScore(const ParsedName &mp3Parsed, const ParsedName &cuesheetParsed, int score,
                           QTextEdit *debugOut)
{
    static const QRegularExpression wsRegex("\\s+");

    // Step 7: Calculate longest common sequence of words in title
    QStringList mp3TitleAllWords = mp3Parsed.title.split(wsRegex);
    QStringList cuesheetTitleAllWords = cuesheetParsed.title.split(wsRegex);

    // Filter short words
    QStringList mp3TitleWords = filterShortWords(mp3TitleAllWords);
    QStringList cuesheetTitleWords = filterShortWords(cuesheetTitleAllWords);

    // if (cuesheetParsed.title.contains("Blue")) {
    //     // qDebug() << "after filter:"  << cuesheetParsed.title << cuesheetTitleWords.join(".") << mp3TitleWords.join(".");
    // }

    // If filtering removed all words, use the original lists
    if (mp3TitleWords.isEmpty() && !mp3TitleAllWords.isEmpty()) {
        mp3TitleWords = mp3TitleAllWords;
    }
    if (cuesheetTitleWords.isEmpty() && !cuesheetTitleAllWords.isEmpty()) {
        cuesheetTitleWords = cuesheetTitleAllWords;
    }

    // Calculate longest common subsequence (LCS) of words with fuzzy matching
    QVector<QVector<int>> lcs(mp3TitleWords.size() + 1, QVector<int>(cuesheetTitleWords.size() + 1, 0));
    int maxLength = 0;

    for (int i = 1; i <= mp3TitleWords.size(); i++) {
        for (int j = 1; j <= cuesheetTitleWords.size(); j++) {
            if (fuzzyWordEqual(mp3TitleWords[i-1], cuesheetTitleWords[j-1])) {
                lcs[i][j] = lcs[i-1][j-1] + 1;
                maxLength = qMax(maxLength, lcs[i][j]);
            } else {
                lcs[i][j] = 0;
            }
        }
    }

    // Score based on the proportion of matching words in the title
    int titleWordMatchPercent = 0;
    int maxWordCount = qMax(mp3TitleWords.size(), cuesheetTitleWords.size());
    if (maxWordCount > 0) {
        titleWordMatchPercent = (maxLength * 100) / maxWordCount;
    }

    // if (cuesheetParsed.title.contains("Blue")) {
    //     qDebug() << "   maxLength:" << maxLength << cuesheetParsed.title << titleWordMatchPercent;
    // }

    // Scale the title match score to be at most 54 (so total can't exceed 89)
    int titleMatchScore = qMin(54, titleWordMatchPercent * 54 / 100);
    score += titleMatchScore;

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 7: Title word matching results");
        debugOut->append(QString("  mp3TitleWords:      [%1]").arg(mp3TitleWords.join(";")));
        debugOut->append(QString("  cuesheetTitleWords: [%1]").arg(cuesheetTitleWords.join(";")));
        debugOut->append(QString("  Title word match percentage: %1%").arg(titleWordMatchPercent));
        debugOut->append(QString("  Title match score: %1").arg(titleMatchScore));
        debugOut->append(QString("  Running score: %1").arg(score));
    }

    return titleMatchScore;
}

int MainWindow::MP3FilenameVsCuesheetnameScore(QString fn, QString cn, QTextEdit *debugOut) {
    // qDebug() << fn << cn;  // fn and cn are basenames only, e.g. "ESP 1041 - All Of Me" and "RIV 426 - Lion Sleeps Tonight MS"
    if (debugOut != nullptr) {
        debugOut->append("=== MP3 FILENAME vs CUESHEET NAME SCORING DEBUG ===");
        debugOut->append(QString("Song filename: %1").arg(fn));
        debugOut->append(QString("Cuesheet filename: %1").arg(cn));
        debugOut->append("");
        debugOut->append("--- Starting MP3 vs Cuesheet scoring analysis ---");
    }

    // Step 1: Preprocess both filenames
    QString mp3Name;
    QString cuesheetName;
    preprocessNamesForScore(fn, cn, mp3Name, cuesheetName, debugOut);

    // Step 2: Check for exact match after preprocessing
    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 2: Check for exact match after preprocessing");
    }

    if (mp3Name.compare(cuesheetName, Qt::CaseInsensitive) == 0) {
        if (debugOut != nullptr) {
            debugOut->append("✓ EXACT MATCH after preprocessing -> SCORE: 100");
        }
        return 100;
    } else {
        if (debugOut != nullptr) {
            debugOut->append("✗ Not an exact match after preprocessing");
            debugOut->append(QString("  MP3:      '%1'").arg(mp3Name));
            debugOut->append(QString("  Cuesheet: '%1'").arg(cuesheetName));
        }
    }

    // Steps 3 and 4: one contains all the words of the other
    int containmentScore = wordContainmentScore(mp3Name, cuesheetName, debugOut);
    if (containmentScore > 0) {
        return containmentScore;
    }

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 5: Parse filenames to extract components");
    }

    // Step 5: Parse the filenames to extract components
    // Try to identify label, label number, label extra, and title
    auto mp3Parsed = parseFilenameForScore(mp3Name, debugOut);
    auto cuesheetParsed = parseFilenameForScore(cuesheetName, debugOut);

    mp3Parsed.label = mp3Parsed.label.simplified();             // simplify whitespace
    cuesheetParsed.label = cuesheetParsed.label.simplified();   // simplify whitespace

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append(QString("  MP3 parsed - Label: '%1', Number: '%2', Title: '%3'")
                         .arg(mp3Parsed.label, mp3Parsed.labelNum, mp3Parsed.title));
        debugOut->append(QString("  Cuesheet parsed - Label: '%1', Number: '%2', Title: '%3'")
                         .arg(cuesheetParsed.label, cuesheetParsed.labelNum, cuesheetParsed.title));
        debugOut->append("");
        debugOut->append("Step 6: Calculate score based on matching components");
    }

    // Step 6: Calculate score based on matching components
    int score = labelMatchScore(mp3Parsed, cuesheetParsed, labelName2labelID, debugOut);

    // Step 7: Calculate longest common sequence of words in title
    score += titleMatchScore(mp3Parsed, cuesheetParsed, score, debugOut);

    // Ensure score doesn't exceed 89 (reserving 90+ for special cases already handled)
    score = qMin(89, score);

    // If score is too low, consider it no match

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append(QString("=== FINAL SCORE: %1 ===").arg(score));
    }

    if (score <= 35) {
        if (debugOut != nullptr) {
            debugOut->append("");
            debugOut->append(QString("Final score %1 is too low (≤35) -> returning 0").arg(score));
        }
        return 0;
    }

    if (debugOut != nullptr) {
            debugOut->append("✓ MATCH (score > 35)");
    }

    return score;
}

// Maps a detected cuesheet "L:<levelName>" string to one of the 4 Levels-column
// categories ('M'=Mainstream/SSD/Class, 'P'=Plus, 'A'=A1/A2, 'C'=any Challenge level),
// or a null QChar if levelName doesn't match any known category.
// NOTE: "Class" must be checked before the generic Challenge "starts with C" check,
// since "Class ..." also starts with the letter C.
QChar levelNameToCategory(const QString &levelName) {
    QString firstWord = levelName.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts).value(0);
    // Some cuesheets append the program's revision year (e.g. "MS26", "Plus26"); treat those
    // the same as the bare program name.
    static const QRegularExpression msRegex("^MS\\d*$", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression plusRegex("^Plus\\d*$", QRegularExpression::CaseInsensitiveOption);
    if (firstWord.startsWith("Class", Qt::CaseInsensitive) || firstWord.compare("SSD", Qt::CaseInsensitive) == 0) {
        return QChar('S');
    } else if (msRegex.match(firstWord).hasMatch()) {
        return QChar('M');
    } else if (plusRegex.match(firstWord).hasMatch()) {
        return QChar('P');
    } else if (firstWord.compare("A1", Qt::CaseInsensitive) == 0 || firstWord.compare("A2", Qt::CaseInsensitive) == 0) {
        return QChar('A');
    } else if (firstWord.startsWith("C", Qt::CaseInsensitive)) {
        return QChar('C');
    }
    return QChar();
}

// Extracts the first 1-5 digit run from a filename (e.g. "426" from "RIV 426 - Lion
// Sleeps Tonight"), normalized as an int (so leading zeros don't matter), for use as
// a cheap pre-filter before calling the much more expensive
// MP3FilenameVsCuesheetnameScore(). Returns -1 if no digit run is found.
static int quickExtractCatalogNumber(const QString &completeBaseName) {
    static const QRegularExpression numRegex("\\d{1,5}");
    QRegularExpressionMatch match = numRegex.match(completeBaseName);
    if (!match.hasMatch()) {
        return -1;
    }
    return match.captured(0).toInt();
}

// Cheap (non-fuzzy) word set for a filename, used only to decide whether the
// expensive scorer is worth calling -- see computeSongLevels().
static QSet<QString> quickWordSet(const QString &completeBaseName) {
    QSet<QString> words;
    for (const QString &w : completeBaseName.split(QRegularExpression("[^A-Za-z0-9]+"), Qt::SkipEmptyParts)) {
        if (w.length() > 2) {
            words.insert(w.toLower());
        }
    }
    return words;
}


LeveledCuesheet makeLeveledCuesheet(const QString &type, const QString &absoluteFilePath, QChar category) {
    QString completeBaseName = QFileInfo(absoluteFilePath).completeBaseName();
    return {absoluteFilePath, completeBaseName, type, category,
            quickExtractCatalogNumber(completeBaseName), quickWordSet(completeBaseName)};
}


SongMatchInfo MainWindow::makeSongMatchInfo(const QString &origPath) {
    QString completeBaseName = QFileInfo(origPath).completeBaseName();
    bool isPatter = (filepath2SongCategoryName(origPath) == "patter");
    return {origPath, isPatter, completeBaseName,
            quickExtractCatalogNumber(completeBaseName), quickWordSet(completeBaseName)};
}

// Single source of truth for "does this cuesheet fuzzy-match this song?", shared by
// the full computeSongLevels() pass and the incremental single-cuesheet update in
// updateSongLevelsForOneCuesheet(), so the two can never disagree. Before calling
// the (expensive) fuzzy scorer, a cheap pre-filter skips pairs that can't plausibly
// match: if both names have a parseable catalog number and they differ, AND the
// names don't share even one word in common, there's no way the full fuzzy scorer's
// containment or label+number paths could succeed, so the expensive comparison is
// skipped. Sharing a word is enough to fall through to the full scorer, so this
// can't drop any real match (the scorer's title-containment path itself requires
// the names to share words).
// The cheap part of that predicate: false means the full scorer can't possibly return a score > 0.
bool cuesheetCouldMatchSong(const SongMatchInfo &song, const LeveledCuesheet &cuesheet) {
    if (song.isPatter && cuesheet.type == "lyrics") {
        // if it's a patter MP3, don't match it against anything in the lyrics folder
        return false;
    }
    if (song.catalogNumber != -1 && cuesheet.catalogNumber != -1 && song.catalogNumber != cuesheet.catalogNumber &&
        !song.words.intersects(cuesheet.words)) {
        return false; // cheap pre-filter: numbers differ and no shared words, so the full scorer can't succeed
    }
    return true;
}

bool MainWindow::cuesheetMatchesSong(const SongMatchInfo &song, const LeveledCuesheet &cuesheet) {
    return cuesheetCouldMatchSong(song, cuesheet) &&
           MP3FilenameVsCuesheetnameScore(song.completeBaseName, cuesheet.completeBaseName) > 0;
}

// Returns the categories present in levelsFound, in the canonical "SMPAC" order.
QString orderCategories(const QString &levelsFound) {
    QString orderedLevels;
    for (QChar c : QString("SMPAC")) {
        if (levelsFound.contains(c)) {
            orderedLevels += c;
        }
    }
    return orderedLevels;
}
