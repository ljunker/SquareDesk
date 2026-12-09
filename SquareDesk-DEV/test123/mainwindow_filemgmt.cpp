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

// FILE MANAGEMENT FUNCTIONS

#include "globaldefines.h"
#include "applemusicfilter.h"

#include <QActionGroup>
#include <QColorDialog>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QLocale>
//#include <QDesktopWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostInfo>
#include <QMap>
#include <QMapIterator>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProgressDialog>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QScreen>
#include <QScrollBar>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QThread>
#include <QStandardItemModel>
#include <QStandardItem>
#include <QWidget>
#include <QInputDialog>

#include <QPrinter>
#include <QPrintDialog>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
// #include "utility.h"
#include "perftimer.h"
#include "tablenumberitem.h"
// #include "tablelabelitem.h"
// #include "importdialog.h"
#include "exportdialog.h"
#include "songhistoryexportdialog.h"
#include "calllistcheckbox.h"
// #include "sessioninfo.h"
#include "songtitlelabel.h"
// #include "tablewidgettimingitem.h"
// #include "danceprograms.h"
#include "startupwizard.h"
#include "makeflashdrivewizard.h"
// #include "downloadmanager.h"
#include "songlistmodel.h"
#include "mytablewidget.h"

#include "svgWaveformSlider.h"
#include "auditionbutton.h"

// #include "src/communicator.h"


// #include <iostream>
// #include <sstream>
// #include <iomanip>

#include <taglib/toolkit/tlist.h>
#include <taglib/fileref.h>
#include <taglib/toolkit/tfile.h>
#include <taglib/tag.h>
#include <taglib/toolkit/tpropertymap.h>

#include <taglib/mpeg/mpegfile.h>
#include <taglib/mpeg/id3v2/id3v2tag.h>
#include <taglib/mpeg/id3v2/id3v2frame.h>
#include <taglib/mpeg/id3v2/id3v2header.h>

#include <taglib/mpeg/id3v2/frames/unsynchronizedlyricsframe.h>
#include <taglib/mpeg/id3v2/frames/commentsframe.h>
#include <taglib/mpeg/id3v2/frames/textidentificationframe.h>
#include <algorithm>
#include <string>

#include <dirent.h>     // directoryFingerprint() reads directories with readdir() directly:
#include <sys/stat.h>   //   see the measurements in its comment (Issue #1703)

// #include "typetracker.h"
using namespace TagLib;

#include <QProxyStyle>

// cBass, title_tags_prefix/suffix, title_tags_remover and spanPrefixRemover are declared
//   in mainwindow_internal.h.

// -----------------------------------------------------------------------------
void MainWindow::reloadCurrentMP3File() {
    // if there is a song loaded, reload it (to pick up, e.g. new cuesheets)
    if ((currentMP3filenameWithPath != "") && (currentSongTitle != "") && (currentSongTypeName != "")) {
//        qDebug() << "reloading song: " << currentMP3filename;
        // loadMP3File(currentMP3filenameWithPath, currentSongTitle, currentSongTypeName, currentSongLabel);
        loadMP3File(currentMP3filenameWithPath, currentSongTitle, currentSongTypeName, "NA");
    }
}

void MainWindow::loadMP3File(QString MP3FileName, QString songTitle, QString songType, QString songLabel, QString nextFilename)
{
    Q_UNUSED(songLabel)
    loopingWasEnabledBeforeHover = false; // a hover over ']' on the OLD song must not turn looping back on for this one when the mouse leaves (#1809)
    on_loopButton_toggled(false); // when we load a new file, make sure looping is turned OFF (turn it on when needed for patter)

    // loadTimer.start();
    // qDebug() << "loadMP3File: nextFilename = " << nextFilename;
    override_filename = "";
    override_cuesheet = "";

#ifdef DEBUG_LIGHT_MODE
    svgClockStateChanged("UNINITIALIZED");
#endif
    // allow ID3 only on MP3 files right now!
    ui->actionUpdate_ID3_Tags->setEnabled(MP3FileName.endsWith(".mp3", Qt::CaseInsensitive));

    PerfTimer t("loadMP3File", __LINE__);
    t.start(__LINE__);

    // ***** NO. We decided that the first part after the musicRootPath is the type, and that's the songType passed in to us in loadMP3File.
    // // override songType, and just look at the path now
    // QStringList pathParts = MP3FileName.split("/");
    // songType = pathParts[pathParts.size()-2]; // second-to-last path part is the assumed type

    // The songType passed in HERE is often the Type column's text.  A playlist row's Type used to
    //  be "<GREEK XI> PlaylistName 003" rather than a real type, and was replaced here by the first
    //  folder of the path.  It is the real type now, for SquareDesk and Apple Music playlist rows
    //  alike, so that override is gone (issue #1799).
    //  Apple Music tracks used to be forced to "EXTRAS" here; they now carry whatever Type the
    //  metadata mapping in Preferences > Apple Music gave them, handled first below.

    // qDebug() << "loadMP3File::songType: " << songType << songType[0];

    // An Apple Music track lives in the iTunes media folder, not the Music Directory, so there is
    //   no type folder in its path to recover a Type from.  Preferences > Apple Music
    //   already worked the Type out from the track's metadata at import time, so use that.  This
    //   is what makes an Apple Music patter actually BEHAVE like patter -- looping, clock
    //   coloring, tip timers -- instead of falling through to "extras" (issue #1740, item 6).
    const QString appleMusicSongType = appleMusicTypeByPath.value(MP3FileName);

    if (!appleMusicSongType.isEmpty()) {
        // The mapping produces the canonical category names, but setCurrentSongMetadata() matches
        //   against the user's OWN type names from the Music Types tab, which they are free to
        //   edit (a user whose patter list is just "hoedown" would otherwise get no match at all).
        //   So hand it their first word for the category, the way loadMusicList() picks
        //   default folder names.
        if (appleMusicSongType == "patter") {
            songType = songTypeNamesForPatter.value(0, "patter");
        } else if (appleMusicSongType == "singing") {
            songType = songTypeNamesForSinging.value(0, "singing");
        } else if (appleMusicSongType == "called") {
            songType = songTypeNamesForCalled.value(0, "called");
        } else {
            songType = songTypeNamesForExtras.value(0, "extras");
        }
    }

    setCurrentSongMetadata(songType); // set current* based on the type extracted from the pathname, for later use all over the place

    //currentSongTypeName = songType;     // save it for session coloring on the analog clock later...
    // currentSongType is referenced in loadCuesheets
    if (!loadCuesheets(MP3FileName, "", nextFilename)) {
        // load cuesheets up here first, so that the original pathname is used, rather than the pointed-to (rewritten) pathname.
        //   A symlink or alias in the Singing folder pointing at the real file in the Patter folder should work now.
        //   A symlink or alias in the Patter folder pointing at the real file in the Singing folder should also work now.
        //   In both cases: as Singer, it has lyrics, and as Patter, it has looping and no lyrics.
        return;  // if the user cancelled the load in the "you have unsaved cuesheet changes" dialog, abort the load.
    }

    songLoaded = false;  // seekBar updates are disabled, while we are loading

    ui->seekBar->setWholeTrackPeak(1.0); // disable waveform scaling until after we know scale

    filewatcherIsTemporarilyDisabled = true;  // disable the FileWatcher for a few seconds to workaround the Ventura extended attribute problem
    fileWatcherDisabledTimer->start(std::chrono::milliseconds(5000)); // re-enable the FileWatcher after 5s
//    qDebug() << "***** filewatcher is disabled for 5 seconds!";

//    qDebug() << "MainWindow::loadMP3File: songTitle: " << songTitle << ", songType: " << songType << ", songLabel: " << songLabel;
//    RecursionGuard recursion_guard(loadingSong);
    loadingSong = true;
    firstTimeSongIsPlayed = true;

    if (MP3FileName != playlistPitchTempoForPath) {
        playlistPitchTempoForPath = "";  // this load is not the playlist load that set it (issue #1819)
    }

    currentMP3filenameWithPath = MP3FileName;

    // currentSongLabel = songLabel;   // remember it, in case we need it later

    // resolve aliases at load time, rather than findFilesRecursively time, because it's MUCH faster
    QFileInfo fi(MP3FileName);
    QString resolvedFilePath = fi.symLinkTarget(); // path with the symbolic links followed/removed
    if (resolvedFilePath != "") {
        MP3FileName = resolvedFilePath;
    }

    QFileInfo f(MP3FileName);
    if (!f.exists()) {
        // sometimes an old playlist will point at items that do not exist anymore
        QMessageBox msgBox;
        msgBox.setText(QString("ERROR: Can't find:\n") + MP3FileName);
        msgBox.setIcon(QMessageBox::Critical);
        msgBox.exec();
        return;
    }

    t.elapsed(__LINE__);

    ui->pushButtonEditLyrics->setChecked(false); // lyrics/cuesheets of new songs when loaded default to NOT editable

    ui->pushButtonCueSheetEditSave->hide();   // the two save buttons are now invisible
    ui->actionSave_Cuesheet->setEnabled(false);  // if locked, we can't Cuesheet > Save Cuesheet

    ui->pushButtonCueSheetEditSaveAs->hide();
    ui->actionSave_Cuesheet->setEnabled(false);  // FIX: we can Cuesheet > Save Cuesheet As, if there is a cuesheet

    ui->pushButtonRevertEdits->hide();   // the revert edits buttons is also now invisible

    ui->pushButtonEditLyrics->show();  // and the "unlock for editing" button shows up!
    ui->pushButtonNewFromTemplate->show(); // allow creating new cuesheets from templates in the "lyrics" directory

    QStringList pieces = MP3FileName.split( "/" );
    QString filebase = pieces.value(pieces.length()-1);
    currentMP3filename = filebase;
    int lastDot = currentMP3filename.lastIndexOf('.');
    if (lastDot > 1)
    {
        // Strip the extension.  This was right(lastDot - 1), which takes from the END: instead of
        //   removing the extension it removed (extension length + 1) characters from the FRONT and
        //   left the extension on, so "RYL 601 - Tennessee River.mp3" became
        //   "01 - Tennessee River.mp3" (issue #1758).
        //
        // That mattered beyond the songname column it is written to.  This is also the bare-filename
        //   argument to getSongIDFromFilename(), whose legacy fallback matches a song whose row is
        //   keyed by a bare name with no extension ("RIV 250 - YMCA").  A mangled name still
        //   carrying ".mp3" could never match one, so that fallback did nothing.
        currentMP3filename = currentMP3filename.left(lastDot);
    }

    if (songTitle != "") {
        // qDebug() << "loadMP3File: " << songTitle;
        setNowPlayingLabelWithColor(songTitle);
    }
    else {
        setNowPlayingLabelWithColor(currentMP3filename);
    }
    currentSongTitle = ui->title->text();  // save, in case we are Flash Calling

    // now clear out the waveform (if there is one)
    // qDebug() << "updateBgPixmap called from loadMP3File with nullptr, 0 to clear out";
    ui->seekBar->updateBgPixmap(nullptr, 0); // this means clear it out!
//    QDir md(MP3FileName);
//    QString canonicalFN = md.canonicalPath();

    t.elapsed(__LINE__);

    // let's do a quick preview (takes <1ms), to see if the intro/outro are already set.
    SongSetting settings1;
    double intro1 = 0.0;
    double outro1 = 0.0;
    // bool isSetIntro1 = false;
    // bool isSetOutro1 = false;
    if (songSettings.loadSettings(currentMP3filenameWithPath, settings1)) {
        if (settings1.isSetIntroPos()) {
            intro1 = settings1.getIntroPos();
            // isSetIntro1 = true;
            // qDebug() << "loadMP3File: intro was set to: " << intro1 << isSetIntro1;
        }
        if (settings1.isSetOutroPos()) {
            outro1 = settings1.getOutroPos();
            // isSetOutro1 = true;
            // qDebug() << "loadMP3File: outtro was set to: " << outro1 << isSetOutro1;
        }
    }

    // TODO: intro1 and outro1 are NOT used in cBass anymore
    cBass->StreamCreate(MP3FileName.toStdString().c_str(), &startOfSong_sec, &endOfSong_sec, intro1, outro1);  // load song, and figure out where the song actually starts and ends

    t.elapsed(__LINE__);

    // OK, by this time we always have an introOutro
    //   if DB had one, we didn't scan, and just used that one
    //   if DB did not have one, we scanned

    //    qDebug() << "song starts: " << startOfSong_sec << ", ends: " << endOfSong_sec;

#ifdef REMOVESILENCE
        startOfSong_sec = (startOfSong_sec > 1.0 ? startOfSong_sec - 1.0 : 0.0);  // start 1 sec before non-silence
#endif

    QStringList ss = MP3FileName.split('/');
    QString fn = ss.at(ss.size()-1);
    // Just the app name after the filename: on macOS the title bar names the DOCUMENT, and a
    //   tagline both dilutes that and goes stale every time the feature set grows.  "MP3
    //   Player/Editor" was wrong twice over by now: SquareDesk plays mp3/m4a/wav/flac, and it
    //   edits cuesheets and sequences, not audio files -- pitch/tempo/EQ are non-destructive
    //   playback effects.  The tagline lives on the no-song-loaded title instead, in
    //   mainwindow_init.cpp, where there is no document to name (issue #1740).
    this->setWindowTitle(fn + QString(" - SquareDesk"));

    t.elapsed(__LINE__);

    fileModified = false;

    ui->playButton->setEnabled(true);
    ui->stopButton->setEnabled(true);
    ui->actionPlay->setEnabled(true);
    ui->actionStop->setEnabled(true);
    ui->actionSkip_Forward->setEnabled(true);
    ui->actionSkip_Backward->setEnabled(true);

    ui->seekBarCuesheet->setEnabled(true);

    // emit ui->mixSlider->valueChanged(ui->mixSlider->value());        // force mix change, if mix slider preset before load

    ui->actionMute->setEnabled(true);
    ui->actionLoop->setEnabled(true);
    ui->actionTest_Loop->setEnabled(true);
    ui->actionIn_Out_Loop_points_to_default->setEnabled(true);

    ui->actionVolume_Down->setEnabled(true);
    ui->actionVolume_Up->setEnabled(true);
    ui->actionSpeed_Up->setEnabled(true);
    ui->actionSlow_Down->setEnabled(true);
    ui->actionForce_Mono_Aahz_mode->setEnabled(true);
    ui->actionPitch_Down->setEnabled(true);
    ui->actionPitch_Up->setEnabled(true);

    cBass->Stop();

#ifdef Q_OS_MACOS
    // Update Now Playing info immediately after loading to register as active media app
    // This allows F8 to work even before the first play
    updateNowPlayingMetadata();
    // printf("Updated Now Playing metadata after song load to enable F8 key\n");
#endif

}

// Scans a cuesheet file for an "L:<levelName>" tag, and returns levelName if found
// (e.g. "Plus"), or "" if not found or the file can't be opened.
// As a startup-time optimization, only cuesheets that were edited by SquareDesk
// (marked with a "squaredesk:version" comment within the first 5 lines) are scanned
// any further, since hand-authored cuesheets are very unlikely to contain an "L:" tag.
QString detectCuesheetLevel(const QString &absoluteFilePath)
{
    QFile file(absoluteFilePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return "";
    }

    static const QRegularExpression levelRegex("(^|\\s+|>)(L|LEVEL):(.*?)([a-zA-Z]:|,|;|<|$)",
                                                 QRegularExpression::CaseInsensitiveOption);

    QTextStream in(&file);
    QStringList firstLines;
    bool isSquareDeskCuesheet = false;

    while (!in.atEnd() && firstLines.size() < 5) {
        QString line = in.readLine();
        firstLines.append(line);
        if (line.contains("squaredesk:version")) {
            isSquareDeskCuesheet = true;
        }
    }

    if (!isSquareDeskCuesheet) {
        return ""; // not a SquareDesk cuesheet, so skip further scanning
    }

    for (const QString &line : firstLines) {
        QRegularExpressionMatch match = levelRegex.match(line);
        if (match.hasMatch()) {
            return match.captured(3).simplified();
        }
    }

    int lineCount = firstLines.size();
    while (!in.atEnd() && lineCount < 25) {
        QString line = in.readLine();
        lineCount++;

        QRegularExpressionMatch match = levelRegex.match(line);
        if (match.hasMatch()) {
            return match.captured(3).simplified();
        }
    }

    return "";
}
