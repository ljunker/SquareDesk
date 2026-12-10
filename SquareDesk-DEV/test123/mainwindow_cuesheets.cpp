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
    return ::breakFilenameIntoParts(s, songFilenameFormat, label, labelnum, labelnum_extra, title, shortTitle);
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
