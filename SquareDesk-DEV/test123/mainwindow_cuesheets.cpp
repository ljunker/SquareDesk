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
#include "cuesheetmatcher.h"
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

int MainWindow::MP3FilenameVsCuesheetnameScore(QString fn, QString cn, QTextEdit *debugOut) {
    if (debugOut == nullptr) {
        return cuesheetMatchScore(fn, cn, labelName2labelID);
    }
    QStringList lines;
    int score = cuesheetMatchScore(fn, cn, labelName2labelID, &lines);
    for (const QString &line : std::as_const(lines)) {
        debugOut->append(line);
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
