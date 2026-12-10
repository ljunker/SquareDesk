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

// MainWindow: a song's cuesheets -- finding the ones that match it, loading,
//   saving and printing them, and the lyrics embedded in a song.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#include "perftimer.h"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#include "cuesheetmatchingdebugdialog.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "mainwindow_cuesheets_internal.h"
#include "utility.h"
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


void MainWindow::betterFindPossibleCuesheets(const QString &MP3Filename, QStringList &possibleCuesheets) {

    // if it's a patter MP3, then do NOT match it against anything in the lyrics folder
    QString fileCategory = filepath2SongCategoryName(MP3Filename); // get the CATEGORY name
    bool fileCategoryIsPatter = (fileCategory == "patter");

    QFileInfo mp3FileInfo(MP3Filename);
    // QString mp3CanonicalPath = mp3FileInfo.canonicalPath();
    QString mp3CompleteBaseName = mp3FileInfo.completeBaseName();

    QList<CuesheetWithRanking *> possibleRankings;    // results go here

    QListIterator<QString> iter(*pathStackCuesheets); // search through Lyrics/Cuesheets
    while (iter.hasNext()) {
        QString s = iter.next();
        QStringList sl1 = s.split("#!#");
        QString type = sl1[0];  // the type (of original pathname, before following aliases)

        if (fileCategoryIsPatter && (type=="lyrics")) {
            // if it's a patter MP3, then do NOT match it against anything in the lyrics folder
            // qDebug() << "NOT maching patter MP3 vs cuesheet in lyrics folder" << sl1[1];
            continue;
        }

        QString cuesheetFilename = sl1[1];  // everything else
        QFileInfo cuesheetFileInfo(cuesheetFilename);
        QString cuesheetCompleteBaseName = cuesheetFileInfo.completeBaseName();

        int score = this->MP3FilenameVsCuesheetnameScore(mp3CompleteBaseName, cuesheetCompleteBaseName);
        if (score > 0) {
            CuesheetWithRanking *cswr = new CuesheetWithRanking();
            cswr->filename = cuesheetFilename;
            cswr->name = cuesheetCompleteBaseName;
            cswr->score = score;
            possibleRankings.append(cswr);
        }
    }

    // qDebug() << "betterFindPossibleCuesheets:" << possibleRankings;

    // for (const auto &s : possibleRankings) {
    //     qDebug() << s->score << s->name;
    // }

    std::sort(possibleRankings.begin(), possibleRankings.end(), CompareCuesheetWithRanking);
    QListIterator<CuesheetWithRanking *> iterRanked(possibleRankings);
    while (iterRanked.hasNext())
    {
        CuesheetWithRanking *cswr = iterRanked.next();
        QFileInfo winner(cswr->filename);
         // qDebug() << "betterFindPossibleCuesheets" << cswr->score << winner.completeBaseName();
        possibleCuesheets.append(cswr->filename);
        delete cswr;
    }

    // if the MP3 file contains lyrics in its ID3V2 section, add it to the list:
    QString mp3Lyrics = loadLyrics(MP3Filename);
    // qDebug() << "betterFindPossibleCuesheets mp3Lyrics:" << mp3Lyrics;
    if (mp3Lyrics.length())
    {
        possibleCuesheets.append(MP3Filename);
    }

    // qDebug() << "betterFindPossibleCuesheets:" << possibleCuesheets;
}


// The old matching algorithm, no longer called: betterFindPossibleCuesheets() replaced it.  Label numbers
//   with a letter suffix ("RR103B - Rocky Top.mp3" vs "RR103 - Rocky Top.html") are handled there, see
//   cuesheetMatchScore() and tests/tst_cuesheetmatcher.
void MainWindow::findPossibleCuesheets(const QString &MP3Filename, QStringList &possibleCuesheets)
{
    PerfTimer t("findPossibleCuesheets", __LINE__);
    t.start(__LINE__);

    QString fileCategory = filepath2SongCategoryName(MP3Filename); // get the CATEGORY name
    bool fileCategoryIsPatter = (fileCategory == "patter");

    // qDebug() << "findPossibleCuesheets: fileTypeIsPatter = " << fileTypeIsPatter << ", fileTypeIsSinging = " << fileTypeIsSinging;

    t.elapsed(__LINE__);

    QFileInfo mp3FileInfo(MP3Filename);
    QString mp3CanonicalPath = mp3FileInfo.canonicalPath();
    QString mp3CompleteBaseName = mp3FileInfo.completeBaseName();
    QString mp3Label = "";
    QString mp3Labelnum = "";
    QString mp3Labelnum_short = "";
    QString mp3Labelnum_extra = "";
    QString mp3Title = "";
    QString mp3ShortTitle = "";

    t.elapsed(__LINE__);

    breakFilenameIntoParts(mp3CompleteBaseName, mp3Label, mp3Labelnum, mp3Labelnum_extra, mp3Title, mp3ShortTitle);
    QList<CuesheetWithRanking *> possibleRankings;

    QStringList mp3Words = splitIntoWords(mp3CompleteBaseName);
    mp3Labelnum_short = mp3Labelnum;
    while (mp3Labelnum_short.length() > 0 && mp3Labelnum_short[0] == '0')
    {
        mp3Labelnum_short.remove(0,1);
    }

    t.elapsed(__LINE__);
    // patterTemplateCuesheets.clear();
    lyricsTemplateCuesheets.clear();

    QListIterator<QString> iter(*pathStackCuesheets); // search through Lyrics/Cuesheets
    while (iter.hasNext()) {

        QString s = iter.next();

        QStringList sl1 = s.split("#!#");
        QString type = sl1[0];  // the type (of original pathname, before following aliases)
        QString filename = sl1[1];  // everything else

        int extensionIndex = 0;

        if (filename.endsWith("htm", Qt::CaseInsensitive)) {
            // nothing
        } else if (filename.endsWith("html", Qt::CaseInsensitive)) {
            extensionIndex = 1;
        } else if (filename.endsWith("txt", Qt::CaseInsensitive)) {
            extensionIndex = 2;
        } else {
            continue;
        }

        // if (filename.contains("patter.template")) {
        //     // qDebug() << "found patter template:" << filename;
        //     patterTemplateCuesheets.append(filename);
        // } else
        if (filename.contains("lyrics.template")) {
            // qDebug() << "found singing call template:" << filename;
            lyricsTemplateCuesheets.append(filename);
        } // else do nothing

//        qDebug() << "possibleCuesheets(): " << fileTypeIsPatter << filename << filepath2SongType(filename) << type;
        if (fileCategoryIsPatter && (type=="lyrics")) {
            // if it's a patter MP3, then do NOT match it against anything in the lyrics folder
            continue;
        }

//        if (type=="choreography" || type == "sd" || type=="reference") {
//            // if it's a dance program .txt file, or an sd sequence file, or a reference .txt file, don't bother trying to match
//            continue;
//        }

        QFileInfo fi(filename);

        QString label = "";
        QString labelnum = "";
        QString title = "";
        QString labelnum_extra;
        QString shortTitle = "";


        QString completeBaseName = fi.completeBaseName(); // e.g. "/Users/mpogue/__squareDanceMusic/patter/RIV 307 - Going to Ceili (Patter).mp3" --> "RIV 307 - Going to Ceili (Patter)"
        breakFilenameIntoParts(completeBaseName, label, labelnum, labelnum_extra, title, shortTitle);
        QStringList words = splitIntoWords(completeBaseName);

        QString labelnum_short = labelnum;
        while (labelnum_short.length() > 0 && labelnum_short[0] == '0')
        {
            labelnum_short.remove(0,1);
        }

//        qDebug() << "Comparing: " << completeBaseName << " to " << mp3CompleteBaseName;
//        qDebug() << "           " << type;
//        qDebug() << "           " << title << " to " << mp3Title;
//        qDebug() << "           " << shortTitle << " to " << mp3ShortTitle;
//        qDebug() << "    label: " << label << " to " << mp3Label <<
//            " and num " << labelnum << " to " << mp3Labelnum <<
//            " short num " << labelnum_short << " to " << mp3Labelnum_short;
//        qDebug() << "    title: " << mp3Title << " to " << QString(label + "-" + labelnum);
        int score = 0;

        // // DEBUG:
        // QString fn = filename;
        // fn.replace(musicRootPath, "");

        // qDebug() << "*** working on: " << completeBaseName;

        // if (completeBaseName.contains("Want To Miss A Thing", Qt::CaseInsensitive) ||
        //     completeBaseName.contains("Want To Cry", Qt::CaseInsensitive)) {
        //     qDebug() << "DREAM";
        // }

        // Minimum criteria:
        if (completeBaseName.compare(mp3CompleteBaseName, Qt::CaseInsensitive) == 0
            || title.compare(mp3Title, Qt::CaseInsensitive) == 0
            || (shortTitle.length() > 0
                && shortTitle.compare(mp3ShortTitle, Qt::CaseInsensitive) == 0)
            || (labelnum_short.length() > 0 && label.length() > 0
                &&  labelnum_short.compare(mp3Labelnum_short, Qt::CaseInsensitive) == 0
                && label.compare(mp3Label, Qt::CaseInsensitive) == 0
                )
            || (labelnum.length() > 0 && label.length() > 0
                && mp3Title.length() > 0
                && mp3Title.compare(label + "-" + labelnum, Qt::CaseInsensitive) == 0)
            )
        {
            score = extensionIndex
                + (mp3CanonicalPath.compare(fi.canonicalPath(), Qt::CaseInsensitive) == 0 ? 10000 : 0)
                + (mp3CompleteBaseName.compare(fi.completeBaseName(), Qt::CaseInsensitive) == 0 ? 3000 : 0)
                + (title.compare(mp3Title, Qt::CaseInsensitive) == 0 ? 3000 : 0)
                + (shortTitle.compare(mp3ShortTitle, Qt::CaseInsensitive) == 0 ? 50 : 0)
                + (labelnum.compare(mp3Labelnum, Qt::CaseInsensitive) == 0 ? 10 : 0)
                + (labelnum_short.compare(mp3Labelnum_short, Qt::CaseInsensitive) == 0 ? 7 : 0)
                + (mp3Label.compare(mp3Label, Qt::CaseInsensitive) == 0 ? 5 : 0);
            // qDebug() << "MIN CRITERIA: " << score << completeBaseName << fn;
            CuesheetWithRanking *cswr = new CuesheetWithRanking();
            cswr->filename = filename;
            cswr->name = completeBaseName;
            cswr->score = score;
            possibleRankings.append(cswr);
        } /* end of if we minimally included this cuesheet */
        else if ((score = compareSortedWordListsForRelevance(mp3Words, words)) > 0)
        {
            CuesheetWithRanking *cswr = new CuesheetWithRanking();
            cswr->filename = filename;
            cswr->name = completeBaseName;
            cswr->score = score;

            // qDebug() << "RANKED:" << score << completeBaseName << fn;
            possibleRankings.append(cswr);
        }
    } /* end of looping through all files we know about */

    t.elapsed(__LINE__);

//    qSort(possibleRankings.begin(), possibleRankings.end(), CompareCuesheetWithRanking);
    std::sort(possibleRankings.begin(), possibleRankings.end(), CompareCuesheetWithRanking);
    QListIterator<CuesheetWithRanking *> iterRanked(possibleRankings);
    while (iterRanked.hasNext())
    {
        CuesheetWithRanking *cswr = iterRanked.next();
        // qDebug() << "findPossibleCuesheets" << cswr->score << cswr->filename;
        possibleCuesheets.append(cswr->filename);
        delete cswr;
    }

    // append the MP3 filename itself, IF it contains lyrics, but do this at the end,
    //  after all the other (scored/ranked) cuesheets are added to the list of possibleCuesheets,
    //  so that the default for a new song will be a real cuesheet, rather than the lyrics inside the MP3 file.

    //    qDebug() << "findPossibleCuesheets():";
    QString mp3Lyrics = loadLyrics(MP3Filename);
    //    qDebug() << "mp3Lyrics:" << mp3Lyrics;
    if (mp3Lyrics.length())
    {
        possibleCuesheets.append(MP3Filename);
    }

    // // Now append the template files, in case we want to use one of those...
    // if (fileTypeIsPatter && !patterTemplateCuesheets.isEmpty()) {
    //     possibleCuesheets.append(patterTemplateCuesheets);
    // } else if (fileTypeIsSinging && !lyricsTemplateCuesheets.isEmpty()) {
    //     possibleCuesheets.append(lyricsTemplateCuesheets);
    // }
}

void MainWindow::maybeLoadCuesheets(const QString &MP3FileName, const QString cuesheetFilename) {
    loadCuesheets(MP3FileName, cuesheetFilename);
    override_filename = MP3FileName;
    override_cuesheet = cuesheetFilename;
    actionSwitchToTab("Cuesheet");
}

bool MainWindow::loadCuesheets(const QString &MP3FileName, const QString prefCuesheet, QString nextFilename)
{
    // qDebug() << "loadCuesheets" << MP3FileName << prefCuesheet << nextFilename;

    // if we're loading cuesheets, check to make sure we were not in the process
    //  of editing one already, and if so, ask what to do.
    // qDebug() << "loadCuesheets: nextFilename = " << nextFilename;
    if (!maybeSaveCuesheet(3))
    {
//            qDebug() << "USER CANCELLED LOAD, returning FALSE";
        return false; // user clicked CANCEL, so do NOT do the load
    }

    hasLyrics = false;
    cuesheetIsPeekedFromNextSong = false;
    patterOwnCuesheets.clear();
    bool isPatter;

    QString preferredCuesheet = prefCuesheet;
    QString filenameToCheck = MP3FileName;
    lyricsForDifferentSong = false;

    // PATTER DOES NOT HAVE CUESHEETS OF ITS OWN.  The Cuesheet tab, while a patter is playing,
    //   is the "peek": it shows the cuesheet of the singing call that comes NEXT in the playlist,
    //   so the caller can read ahead while the patter runs.  CMD-N therefore takes you to the
    //   FOLLOWING singer's cuesheet, not to anything belonging to the patter.  Anything that
    //   looks like support for patter cuesheets is a leftover, and the "No cuesheet for this
    //   patter song." placeholder below is what a patter with nothing to peek at gets.
    //
    // We may search twice:  for a patter with no lyrics we see if next is singer with lyrics
    for(int attempt=0; attempt<2; attempt++) {
//    QString HTML;

        QStringList possibleCuesheets;
        // findPossibleCuesheets(filenameToCheck, possibleCuesheets);    // THE OLD ALGORITHM
        betterFindPossibleCuesheets(filenameToCheck, possibleCuesheets); // THE NEW ALGORITHM

        // A patter can still turn up entries of its own, most often a USLT "lyrics" frame in the
        //   MP3 that is not lyrics at all: Suno AI leaves its generation prompt there ("[Instrumental]",
        //   "[Intro]", ...).  Those must not take the place of the peek, so the peek always runs for
        //   patter, and the patter's own entries go at the END of the dropdown, after the next
        //   singer's cuesheets: still there to pick, but never the default (issue #1808).
        if (attempt == 0) {
            if (currentSongIsPatter) {
                patterOwnCuesheets = possibleCuesheets;
            }
        } else {
            if (possibleCuesheets.isEmpty()) {
                break;  // nothing to peek at, so keep what attempt 0 put in the dropdown
            }
            possibleCuesheets.append(patterOwnCuesheets);
            possibleCuesheets.removeDuplicates();
        }

        // qDebug() << "attempt:" << attempt;
        // qDebug() << "possibleCuesheets:" << possibleCuesheets;
        // qDebug() << "preferredCuesheet:" << preferredCuesheet;

        ui->comboBoxCuesheetSelector->clear();
        
        if (attempt) {
            SongSetting settings;
            if (songSettings.loadSettings(filenameToCheck, settings)) {
                QString cuesheetName = settings.getCuesheetName();
                // qDebug() << "cuesheetName:" << cuesheetName;
                if (cuesheetName.length() > 0) {
                    preferredCuesheet = cuesheetName;
                    lyricsForDifferentSong = true;
                    mp3ForDifferentCuesheet = filenameToCheck;
                    // qDebug() << "*** lyricsForDifferentSong " << mp3ForDifferentCuesheet << ": " << preferredCuesheet;
                }
            }
        }
        
        int defaultCuesheetIndex = 0;
        int firstCuesheetSearchMatchIndex = -1; // first cuesheet containing the ?call search phrase (Issue #1598)
        loadedCuesheetNameWithPath = ""; // nothing loaded yet

//    QString firstCuesheet(preferredCuesheet);

        for (const auto &cuesheet : std::as_const(possibleCuesheets)) {
                RecursionGuard guard(cuesheetEditorReactingToCursorMovement);
            // qDebug() << "checking: " << cuesheet << preferredCuesheet;
                if ((!preferredCuesheet.isNull()) && preferredCuesheet.length() >= 0
                    && cuesheet == preferredCuesheet)
                    {
                        defaultCuesheetIndex = ui->comboBoxCuesheetSelector->count();
                        // qDebug() << "defaultCuesheetIndex: " << defaultCuesheetIndex;
                    }

                QString displayName = cuesheet;
                if (displayName.startsWith(musicRootPath)) {
                    displayName.remove(0, musicRootPath.length());
                } else {
                    // A cuesheet outside the music directory has no musicRootPath prefix to trim,
                    //   so it would show its entire absolute path.  That happens for lyrics
                    //   embedded in an Apple Music song, whose path is long enough to swamp the
                    //   dropdown, e.g. "/Users/mpogue/Music/iTunes/iTunes Media/Music/Compilations/
                    //   Founding Father of the Bluegrass Banjo/10 Five Foot Two Eyes of Blue.m4a".
                    //   Show just the filename (issue #1740, item 5).
                    displayName = displayName.split('/').last();
                }
                // qDebug() << "displayName:" << displayName << maybeCuesheetLevel(displayName);
                QString maybeLevelString = maybeCuesheetLevel(displayName);
                if (maybeLevelString != "") {
                    displayName += " [L: " + maybeLevelString + "]";
                }

                // During a ?call search, mark each cuesheet that contains the phrase with a leading
                //   "*" (Issue #1598). A PREFIX, because the code that reads currentText() back only
                //   looks for the " [L: ...]" SUFFIX.
                if (cuesheetMatchesCuesheetSearch(cuesheet)) {
                    if (firstCuesheetSearchMatchIndex == -1) {
                        firstCuesheetSearchMatchIndex = ui->comboBoxCuesheetSelector->count();
                    }
                    displayName = "* " + displayName;
                }

                ui->comboBoxCuesheetSelector->addItem(displayName,
                                                      cuesheet);
        }

        // ...and open the first matching cuesheet, since that's the one being looked for. This
        //   deliberately overrides the song's preferred cuesheet, but only while a ?call search
        //   is active. (Issue #1598)
        // Not for the patter "peek" (attempt 1), nor while override_filename is set: selecting a
        //   cuesheet in either of those cases SAVES it as some song's cuesheet (see
        //   on_comboBoxCuesheetSelector_currentIndexChanged()), and an automatic choice must never
        //   do that. For the same reason, remember what was auto-selected, so that
        //   saveCurrentSongSettings() doesn't store it as this song's preferred cuesheet either.
        cuesheetSearchAutoSelectedCuesheet.clear();
        if (firstCuesheetSearchMatchIndex != -1 && !lyricsForDifferentSong && override_filename.isEmpty()) {
            defaultCuesheetIndex = firstCuesheetSearchMatchIndex;
            cuesheetSearchAutoSelectedCuesheet = ui->comboBoxCuesheetSelector->itemData(defaultCuesheetIndex).toString();
        }

        bool hasCuesheets = ui->comboBoxCuesheetSelector->count() > 0;
        if (hasCuesheets)
        {
            ui->comboBoxCuesheetSelector->setCurrentIndex(defaultCuesheetIndex);
            // if it was zero, we didn't load it because the index didn't change,
            // and we skipped loading it above. Sooo...
            if (0 == defaultCuesheetIndex)
                on_comboBoxCuesheetSelector_currentIndexChanged(0);
            hasLyrics = true;

            // attempt 1 is the "peek": these cuesheets belong to the NEXT song in the playlist,
            //   not to the one that is loaded.  Remember that, because first play must not jump to
            //   the Cuesheet tab for a peeked cuesheet -- the caller asked to see the patter's own
            //   cuesheet, and it hasn't got one.  CMD-N still takes them there deliberately.
            //   lyricsForDifferentSong is NOT this flag: it is only set when the peeked song has a
            //   SAVED cuesheet preference, so a next singer with only embedded lyrics leaves it
            //   false (issue #1740, item 5).
            cuesheetIsPeekedFromNextSong = (attempt != 0);
        }

        // only allow editing (and show the Unlock button), or creating a New cuesheet from template,
        //  when there actually is a cuesheet in the dropdown menu (which means that some cuesheet will be loaded).
        ui->pushButtonEditLyrics->setVisible(hasCuesheets);

        // NOTE: This code does not work yet.
        // if (0 == defaultCuesheetIndex) {
        //     // nothing matched out preferredCuesheet name
        //     if (ui->comboBoxCuesheetSelector->count() > 0)
        //     {
        //         // but if there are cuesheets in there, select the first one
        //         ui->comboBoxCuesheetSelector->setCurrentIndex(0);
        //         // in this case, we have DO NOT actually "have lyrics", so keep looking in the next singer
        //     }
        // } else {
        //     // something DID match, so we definitely have lyrics that the user wanted
        //     ui->comboBoxCuesheetSelector->setCurrentIndex(defaultCuesheetIndex);
        //     hasLyrics = true;
        // }


        // THIS IS THE "PEEK" CODE ----------
        //
        // be careful here.  The Lyrics tab can now be the Patter tab.
        // isPatter = songTypeNamesForPatter.contains(currentSongType);
        isPatter = currentSongIsPatter;

        // qDebug() << "loadCuesheets2: isPatter = " << isPatter;

        if (attempt == 0) {
            // Checking the real file;  continue only if patter, even when the patter has entries
            //   of its own, since those don't replace the peek (issue #1808)
            if (!isPatter) {
                break;
            }
            if (nextFilename == "") {
                break;          // no next song
            }
            filenameToCheck = nextFilename;

            QString theCategory = filepath2SongCategoryName(filenameToCheck); // get the CATEGORY, e.g. "singing" for all singing call types (e.g. "singer", "singing", "Singing Call", etc.)

            // An Apple Music song has no SquareDesk category to find: it lives in the Apple Music
            //   library, not in a patter/singing/vocals folder, so filepath2SongCategoryName()
            //   returns "unknown" and the peek used to stop right here.  That broke the case of a
            //   patter followed by an Apple Music singing call with embedded lyrics, which is
            //   exactly what the peek is for.  Peek at it anyway: the cuesheet search below only
            //   finds something if the song really does have a cuesheet or embedded lyrics, so
            //   peeking at a non-singer costs nothing (issue #1740, item 5).
            bool nextIsAppleMusic = appleMusicTitleByPath.contains(filenameToCheck);

            // if (filenameToCheck.contains("/singing/")) {
            if (theCategory == "singing" || nextIsAppleMusic) {
                // Try this song
//              qDebug() << "loadCuesheets: now trying " << filenameToCheck;
            } else {
                break;  // it's not a singer
            }
        } else {
            // Second time around, whether or not we found lyrics the actual song played is patter
            isPatter = true;
        }               
    }
//    qDebug() << "loadCuesheets: " << currentSongType << isPatter;

    ui->tabWidget->setTabText(lyricsTabNumber, CUESHEET_TAB_NAME);
    if (isPatter) {
        // ----- PATTER -----
//        ui->menuLyrics->setTitle("Patter");
//        ui->actionFilePrint->setText("Print Patter...");
//        ui->actionSave_Lyrics->setText("Save Patter");
//        ui->actionSave_Lyrics_As->setText("Save Patter As...");

        if (!hasLyrics || lyricsTabNumber == -1) {

            // if there is a cuesheet loaded, leave it alone
            if (!cueSheetLoaded) {
                // ------------------------------------------------------------------
                // get pre-made patter.template.html file, if it exists
                QString patterTemplate = getResourceFile("patter.template.html");
//              qDebug() << "patterTemplate: " << patterTemplate;
                if (true || patterTemplate.isEmpty()) {
                    ui->textBrowserCueSheet->setHtml("No cuesheet for this patter song.");
                    cuesheetIsTwoColumnRendered = false; // placeholder replaced any 2-column view
                    loadedCuesheetNameWithPath = "";
                    loadCuesheetSettings(loadedCuesheetNameWithPath); // no cuesheet: back to the plain global zoom and the default auto-scroll (#1682, #1724)
                } else {
                }
            }

        } // else (sequence could not be found)
    } else /* if (currentSongIsSinger || currentSongIsVocal) */ {
        // ----- SINGING CALL OR RATHER "NOT PATTER" -----
//        ui->menuLyrics->setTitle("Cuesheet");

        if (!hasLyrics || lyricsTabNumber == -1) {

            // ------------------------------------------------------------------
            // get pre-made lyrics.template.html file, if it exists
            QString lyricsTemplate = getResourceFile("lyrics.template.html");
//            qDebug() << "lyricsTemplate: " << lyricsTemplate;
            if (true || lyricsTemplate.isEmpty()) {
                ui->textBrowserCueSheet->setHtml("No cuesheet found for this song.");
                cuesheetIsTwoColumnRendered = false; // placeholder replaced any 2-column view
                loadedCuesheetNameWithPath = "";
                loadCuesheetSettings(loadedCuesheetNameWithPath); // no cuesheet: back to the plain global zoom and the default auto-scroll (#1682, #1724)
            } else {
                // ui->textBrowserCueSheet->setHtml(lyricsTemplate);
                loadedCuesheetNameWithPath = musicRootPath + "/lyrics/templates/lyrics.template.html";  // this is now allowed to be the full path
                loadCuesheet(loadedCuesheetNameWithPath);
            }
        } // else (lyrics could not be found)
    } /*else {
        ui->textBrowserCueSheet->setHtml("No cuesheet found for this song.");
        loadedCuesheetNameWithPath = "";
    }*/

    updateMagicCleanButton();  // the cuesheet (and whether it's this song's own) may have changed (#1789)
    return true;  // ALL IS WELL
}

void MainWindow::maybeLyricsChanged() {
//    qDebug() << "maybeLyricsChanged()";
    // AND, just in case the list of matching cuesheets for the current song has been
    //   changed by the recent addition of cuesheets...
//    if (!filewatcherShouldIgnoreOneFileSave) {
//        // don't rescan, if this is a SAVE or SAVE AS Lyrics (those get added manually to the pathStack)
//        // RESCAN THE ENTIRE MUSIC DIRECTORY FOR LYRICS FILES (and music files that might match) ------------
//        findMusic(musicRootPath,"","main", true);  // get the filenames from the user's directories
//        loadMusicList(); // and filter them into the songTable

//        // reload only if this isn't a SAVE LYRICS FILE
////        reloadCurrentMP3File();
//    }
    filewatcherShouldIgnoreOneFileSave = false;
}

// =======================
// invoked from context menu on Lyrics tab
void MainWindow::revealLyricsFileInFinder() {
    showInFinderOrExplorer(loadedCuesheetNameWithPath);
}

// ------------------------------------------------
void MainWindow::on_actionSave_Cuesheet_triggered()
{
    // This is the Cuesheet > Save Cuesheet
    on_pushButtonCueSheetEditSave_clicked();
}

void MainWindow::on_actionSave_Cuesheet_As_triggered()
{
    // This is Cuesheet > Save Cuesheet As
    on_pushButtonCueSheetEditSaveAs_clicked();
}

void MainWindow::on_actionPrint_Cuesheet_triggered()
{
    // Cuesheet > Print Cuesheet...
    QPrinter printer;
    QPrintDialog printDialog(&printer, this);

    // qDebug() << "on_actionPrint_Cuesheet_triggered(): currentSongTypeName = " << currentSongTypeName;

    // PRINT CUESHEET FOR PATTER OR SINGER -------------------------------------------------------
    // if (currentSongType == "singing") {
    if (currentSongIsSinger || currentSongIsVocal) {
        printDialog.setWindowTitle("Print Cuesheet");
    } else {
        printDialog.setWindowTitle("Print Patter");
    }

    if (printDialog.exec() == QDialog::Rejected) {
        return;
    }

    if (cuesheetIsTwoColumnRendered) {
        // print the real 1-column cuesheet, not the on-screen 2-column table
        QTextDocument printDoc;
        printDoc.setHtml(cuesheetOneColumnHTML);
        printDoc.print(&printer);
    } else {
        ui->textBrowserCueSheet->print(&printer);
    }
}

void MainWindow::on_pushButtonRevertEdits_clicked()
{
    on_actionLyricsCueSheetRevert_Edits_triggered(true);
}

// --------------
// follows this example: https://doc.qt.io/qt-6/qtwidgets-mainwindows-application-example.html
bool MainWindow::maybeSaveCuesheet(int optionCount) {

//    bool isBeingModified = ui->pushButtonEditLyrics->isChecked();
    bool isBeingModified = cuesheetIsUnlockedForEditing;
//    qDebug() << "maybeSaveCuesheet::isBeingModified = " << isBeingModified << optionCount;

    if (!isBeingModified) {
//        qDebug() << "maybeSaveCuesheet() returning, because cuesheet is not being edited...";
        return true;
    }

    QFileInfo fi(loadedCuesheetNameWithPath);
    QString shortCuesheetName = fi.baseName();

    if (shortCuesheetName == "") {
//        qDebug() << "maybeSaveCuesheet() returning, because no cuesheet loaded...";
        return true;
    }

//    qDebug() << "maybeSaveCuesheet continuing with the save (ask the user):" << shortCuesheetName;

    // QMessageBox::StandardButton ret;

    // if (optionCount == 3) {
    //     ret = QMessageBox::warning(this, "SquareDesk",
    //                                QString("The cuesheet '") + shortCuesheetName + "' is being edited.\n\nDo you want to save your changes?",
    //                                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    // } else if (optionCount == 2) {
    //     ret = QMessageBox::warning(this, "SquareDesk",
    //                                QString("The cuesheet '") + shortCuesheetName + "' is being edited.\n\nDo you want to save your changes?",
    //                                QMessageBox::Save | QMessageBox::Discard );
    // } else {
    //     qDebug() << "maybeSaveCuesheet::optionCount error";
    //     return false;
    // }

    QMessageBox msgBox;

    if (optionCount == 3) {
        // ret = QMessageBox::warning(this, "SquareDesk",
        //                            QString("The cuesheet '") + shortCuesheetName + "' is being edited.\n\nDo you want to save your changes?",
        //                            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        msgBox.setText(QString("The cuesheet '") + shortCuesheetName + "' is being edited.");
        msgBox.setIcon(QMessageBox::Question);
        msgBox.setInformativeText("Do you want to save your changes?");
        msgBox.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        msgBox.setDefaultButton(QMessageBox::Save);
    } else if (optionCount == 2) {
        // ret = QMessageBox::warning(this, "SquareDesk",
        //                            QString("The cuesheet '") + shortCuesheetName + "' is being edited.\n\nDo you want to save your changes?",
        //                            QMessageBox::Save | QMessageBox::Discard );
        msgBox.setText(QString("The cuesheet '") + shortCuesheetName + "' is being edited.");
        msgBox.setIcon(QMessageBox::Question);
        msgBox.setInformativeText("Do you want to save your changes?");
        msgBox.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        msgBox.setDefaultButton(QMessageBox::Save);
    } else {
        qDebug() << "maybeSaveCuesheet::optionCount error";
        return false;
    }

    int ret = msgBox.exec();

    switch (ret) {
        case QMessageBox::Save:
//            qDebug() << "User clicked SAVE";
            on_actionSave_Cuesheet_triggered(); // Cuesheet > Save 'filename'
            // TODO: should we provide a Save As option here?
            return true; // all is well

        case QMessageBox::Cancel:
//            qDebug() << "User clicked CANCEL, returning FALSE";
            return false; // don't load the new song or don't quit!

        default:
//            qDebug() << "DON'T SAVE";
            break;
    }

//    qDebug() << "RETURNING TRUE, ALL IS WELL.";
    return true;
}

// Function to extract and return the dance level string from the cuesheet
QString MainWindow::maybeCuesheetLevel(QString relativeFilePath) {
    // Convert the relative path to an absolute path using musicRootPath
    QString absolutePath = musicRootPath + "/" + relativeFilePath;
    
    // Open the file
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return ""; // Return empty string if file can't be opened
    }
    
    // Read up to 30 lines of the file
    QTextStream in(&file);
    int lineCount = 0;
    
    while (!in.atEnd() && lineCount < 30) {
        QString line = in.readLine();
        lineCount++;
        
        // Look for "L:<level string>" with proper spacing and termination
        // Spacing: either preceded by at least one space OR at start of line
        // Termination: followed by a letter and colon, comma, semicolon, <BR, or end of line
        QRegularExpression levelRegex("(^|\\s+|>)(L|LEVEL):(.*?)([a-zA-Z]:|,|;|<|$)",
                                      QRegularExpression::CaseInsensitiveOption);
        
        QRegularExpressionMatch match = levelRegex.match(line);
        if (match.hasMatch()) {
            QString levelString = match.captured(3).simplified();
            return(levelString);
        }
    }
    
    file.close();
    
    // No dance level was found
    return "";
}

// Is this "cuesheet" actually lyrics embedded inside the song file itself, rather than a
//   standalone .html or .txt file?  .mp3 keeps them in an ID3v2 USLT frame, .m4a in the MP4
//   "\251lyr" atom.  Embedded lyrics are read-only to us: they live inside the audio file, so
//   there is nothing to save a cuesheet edit into (issue #1740, item 5).
bool MainWindow::isEmbeddedLyricsCuesheet(const QString &cuesheetFilename) {
    return (cuesheetFilename.endsWith(".mp3", Qt::CaseInsensitive) ||
            cuesheetFilename.endsWith(".m4a", Qt::CaseInsensitive));
}

// Function moved from mainwindow.cpp
QString MainWindow::loadLyrics(QString MP3FileName)
{
    QString USLTlyrics;

    if (MP3FileName.endsWith(".m4a", Qt::CaseInsensitive)) {
        // Apple Music/iTunes keeps lyrics in the MP4 "\251lyr" atom, not in an ID3v2 USLT frame,
        //   so an .m4a needs an entirely different reader.  Without this, embedded lyrics in songs
        //   that live in the Apple Music library never appeared in the cuesheet dropdown, while
        //   the same lyrics in an .mp3 in the music directory did (issue #1740, item 5).
        MP4::File m4afile(MP3FileName.toStdString().c_str());
        MP4::Tag *mp4tag = (m4afile.isValid() ? m4afile.tag() : nullptr);

        if (mp4tag != nullptr && mp4tag->contains("\251lyr")) {
            TagLib::StringList lyricsList = mp4tag->item("\251lyr").toStringList();
            if (!lyricsList.isEmpty()) {
                USLTlyrics = QString::fromUtf8(lyricsList.front().toCString(true)); // true == UTF-8
            }
        }

        return(USLTlyrics);
    }

    if (!MP3FileName.endsWith(".mp3", Qt::CaseInsensitive)) {
        // WAV, FLAC, etc can have ID3 tags, but we don't support USLT in them right now
        return(QString(""));
    }

    MPEG::File mp3file(MP3FileName.toStdString().c_str());
    ID3v2::Tag *id3v2tag = mp3file.ID3v2Tag(true);

    ID3v2::FrameList::ConstIterator it = id3v2tag->frameList().begin();
    for (; it != id3v2tag->frameList().end(); it++)
    {
        // qDebug() << "FRAME FOUND: " << (*it)->frameID().data();
        if ((*it)->frameID() == "SYLT")
        {
//            qDebug() << "LOAD LYRICS -- found an SYLT frame!";
        }

        if ((*it)->frameID() == "USLT" || (*it)->frameID() == "ULT") // ULT == id3V2.2, USLT >= id3V2.3
        {
//            qDebug() << "LOAD LYRICS -- found a USLT frame!";

            ID3v2::UnsynchronizedLyricsFrame* usltFrame = dynamic_cast<ID3v2::UnsynchronizedLyricsFrame*>(*it);
            // UTF-8, not the Latin-1 default: Latin-1 keeps only the low byte of each character,
            //   so a curly apostrophe U+2019 became control char 0x19 and showed as a box (#1777).
            USLTlyrics = QString::fromUtf8(usltFrame->text().toCString(true)); // true == UTF-8
        }
    }
//    qDebug() << "Got lyrics:" << USLTlyrics;
    return (USLTlyrics);
}


// ----------------------------------------------------------------
void MainWindow::setupCuesheetMenu()
{
    // Set initial state: hide the "Explore Cuesheet Matching..." menu item
    ui->actionExplore_Cuesheet_Matching->setVisible(false);    
}


// ----------------------------------------------------------------
void MainWindow::on_actionExplore_Cuesheet_Matching_triggered()
{
    // Create and show the debug dialog
    if (!cuesheetDebugDialog) {
        cuesheetDebugDialog = new CuesheetMatchingDebugDialog(this);
    }
    
    cuesheetDebugDialog->show();
    cuesheetDebugDialog->raise();
    cuesheetDebugDialog->activateWindow();
}

// ---------------------------------------------------------------
void MainWindow::readLabelNames(void) {
    // read the label names and label IDs and stick into a dictionary
    QString labelFilePath = qApp->applicationDirPath() + "/../Resources/squareDanceLabelIDs.csv";

    QFile inputFile(labelFilePath);
    if (inputFile.open(QIODevice::ReadOnly)) { // defaults to Text mode
        QTextStream in(&inputFile);

        QString header = in.readLine();  // read header (and throw away for now), should be "abspath,pitch,tempo"
        Q_UNUSED(header) // turn off the warning (actually need the readLine to happen);

        while (!in.atEnd()) {
            QString line = in.readLine();

            if (line == "") {
                // ignore, it's a blank line
            }
            else {
                QStringList list1 = parseCSV(line);  // This is more robust than split(). Handles commas inside double quotes, double double quotes, etc.

                if (list1.length() != 3) {
                    continue;  // skip lines that don't have exactly 3 fields
                }

                if (list1[2] == "?") {
                    continue;  // skip lines where we don't know what the labelID is
                }

                // qDebug() << "found a valid line:" << list1[0] << list1[2]; // e.g. "Wagon Wheel" "WW"
                labelName2labelID.insert(list1[2].toLower(), list1[0].toLower());  // key "WW" could have multiple values
            }
        }
    } else {
        qDebug() << "Could not open: " << labelFilePath;
    }
}
