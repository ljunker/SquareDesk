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

// MainWindow: loading a song, and loading/saving its per-song settings
//   (pitch, tempo, loop points, cuesheet, ...).

#include "globaldefines.h"
#include "playlist_constants.h"

#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "exportdialog.h"

#include "svgWaveformSlider.h"
#include "songtempo.h"

using namespace std;



void MainWindow::secondHalfOfLoad(QString songTitle) {
    // This function is called when the files is actually loaded into memory, and the filelength is known.
    // qDebug() << "***** secondHalfOfLoad()" << loadTimer.elapsed();

    // qDebug() << "secondHalfOfLoad: clearing the secondsPlayed for the loaded song";
    currentSongSecondsPlayed = 0; // reset the counter, because this is a new session
    currentSongSecondsPlayedRecorded = false; // not reported yet, because this is a new session

    // We are NOT doing automatic start-of-song finding right now.
    startOfSong_sec = 0.0;
    endOfSong_sec = cBass->FileLength;  // used by setDefaultIntroOutroPositions below

    // qDebug() << "***** secondHalfOfLoad(): " << startOfSong_sec << endOfSong_sec;

    // song is loaded now, so init the seekbar min/max (once)
    InitializeSeekBar(ui->seekBarCuesheet);

    ui->seekBar->setMinimum(0);
    ui->seekBar->setMaximum(static_cast<int>(cBass->FileLength)-1); // tricky! see InitializeSeekBar


    Info_Seekbar(true);  // update the slider and all the text

    ui->dateTimeEditIntroTime->setTime(QTime(0,0,0,0));
    ui->startLoopTime->setTime(QTime(0,0,0,0));

    ui->dateTimeEditOutroTime->setTime(QTime(23,59,59,0));
//    qDebug() << "second half of load!";
    ui->endLoopTime->setTime(QTime(23,59,59,0));

    // ------------------------------------
    // let's do a quick preview (takes <1ms), to see if the intro/outro are already set.
    SongSetting settings1;

    songSettings.loadSettings(currentMP3filenameWithPath, settings1);
    bool isSetIntro1 = settings1.isSetIntroPos();
    bool isSetOutro1 = settings1.isSetOutroPos();

    uint32_t sampleRate = getMP3SampleRate(currentMP3filenameWithPath);

    // qDebug() << "secondHalfOfLoad checking ID3v2 tags ------";
    printID3Tags(currentMP3filenameWithPath);

    double bpm = 0.0;
    double tbpm = 0.0;
    uint32_t loopStartSamples = 0;
    uint32_t loopLengthSamples = 0;

    int result = readID3Tags(currentMP3filenameWithPath, &bpm, &tbpm, &loopStartSamples, &loopLengthSamples);
    // qDebug() << "secondHalfOfLoad result: " << result << loopStartSamples << loopLengthSamples << sampleRate;

    // #1604: remember the producer's loop points, so we can color the loop brackets by alignment
    currentSongHasID3Loop = (result != -1 && loopLengthSamples != 0 && sampleRate > 0);
    if (currentSongHasID3Loop) {
        id3LoopStart_sec = (double)loopStartSamples/(double)sampleRate;
        id3LoopEnd_sec   = (double)(loopStartSamples + loopLengthSamples)/(double)sampleRate;
    } else {
        id3LoopStart_sec = id3LoopEnd_sec = 0.0;
    }

    // enable the "Restore Loop Points from ID3v2 Tag" menu item ONLY if
    //   the LOOPLENGTH (in samples) is non-zero.  It's OK for the loopStart to be zero,
    //   since a loop can indeed start at the beginning of the song.
    //
    ui->actionIn_Out_Loop_points_to_default->setEnabled(loopLengthSamples != 0);

    if (sampleRate > 0 && (double)(cBass->FileLength) > 0.0 && result != -1 && loopLengthSamples != 0 && (!isSetIntro1 || !isSetOutro1)) {
        // There is a Music Provider loop available!
        //    AND the user has NOT set one or both of intro/outro yet
        // NOTE: it's OK (although uncommon) for the loopStart to be zero.
        // So, set the default loop to be the Music Provider's LOOPSTART/LOOPLENGTH

        double iFrac = ((double)loopStartSamples/(double)sampleRate)/(double)(cBass->FileLength);
        double oFrac = ((double)(loopStartSamples + loopLengthSamples)/(double)sampleRate)/(double)(cBass->FileLength);

        // qDebug() << "Music Provider loop available!" << loopStartSamples << loopLengthSamples << iFrac << oFrac;

        ui->seekBarCuesheet->SetIntro(iFrac);
        ui->seekBarCuesheet->SetOutro(oFrac);

        qDebug() << "secondHalfOfLoad:" << iFrac;
        ui->seekBar->setIntro(iFrac); // note lowercase 's'
        ui->seekBar->setOutro(oFrac);

        snapDefaultLoopPointsToBars = false;  // #1604: ID3 loop points are exact, don't touch them
    } else {
        // The user has set Intro/Outro, OR the MP3 file did NOT contain LOOPSTART/LOOPLENGTH,
        //   OR there was a problem trying to read the ID3v2 tags, or this isn't an MP3 file.
        // So, let's go with a guess (algorithm in SetDefaultIntroOutroPositions)
        //
        // THIS IS A MYSLIDER
        ui->seekBarCuesheet->SetDefaultIntroOutroPositions(tempoIsBPM, cBass->Stream_BPM,
                                                           currentSongIsSinger || currentSongIsVocal,
                                                           startOfSong_sec, endOfSong_sec, cBass->FileLength);
        // set the defaults, but only for one of the two seekBars
        // THIS IS A SVGWAVEFORMSLIDER
        ui->seekBar->SetDefaultIntroOutroPositions(tempoIsBPM, cBass->Stream_BPM,
                                                       currentSongIsSinger || currentSongIsVocal,
                                                       startOfSong_sec, endOfSong_sec, cBass->FileLength);

        // #1604: first-time load of a patter song (no ID3 loop, no saved loop points): the guess above
        //   is often way off, so snap it to the nearest bars when beat/bar detection results arrive
        //   (they're not available yet at this point; updateLoopAlignmentIndicators consumes this flag)
        snapDefaultLoopPointsToBars = currentSongIsPatter && !isSetIntro1 && !isSetOutro1;
    }

    // in case loadSettings fails (no settings on the very first load!), we need to set these edit fields
//    qDebug() << "*** secondHalfOfLoad now needs to set these default times into edit fields:" << ui->seekBarCuesheet->GetIntro() << ui->seekBarCuesheet->GetOutro();
    double introFrac = ui->seekBarCuesheet->GetIntro();
    double outroFrac = ui->seekBarCuesheet->GetOutro();
    double length = cBass->FileLength;

    QTime iTime = QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*introFrac*length+0.5));
    QTime oTime = QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*outroFrac*length+0.5));

    ui->dateTimeEditIntroTime->setTime(iTime); // milliseconds --> cuesheet edit fields
    ui->dateTimeEditOutroTime->setTime(oTime);

    if (darkmode) {
        ui->startLoopTime->setTime(iTime); // milliseconds
        ui->endLoopTime->setTime(oTime);   // milliseconds
    }

    // -------------------
    ui->dateTimeEditIntroTime->setEnabled(true);
    ui->dateTimeEditOutroTime->setEnabled(true);

    ui->pushButtonSetIntroTime->setEnabled(true);  // always enabled now, because anything CAN be looped now OR it has an intro/outro
    ui->pushButtonSetOutroTime->setEnabled(true);
    ui->pushButtonTestLoop->setEnabled(true);

    ui->startLoopTime->setEnabled(true);
    ui->endLoopTime->setEnabled(true);

    ui->startLoopButton->setEnabled(true);  // always enabled now, because anything CAN be looped now OR it has an intro/outro
    ui->endLoopButton->setEnabled(true);
    ui->loopToggleButton->setEnabled(true);
    ui->testLoopButton->setEnabled(true);

    cBass->SetVolume(100);
    currentVolume = 100;
    previousVolume = 100;
    Info_Volume();

//    qDebug() << "**** NOTE: currentSongTitle = " << currentSongTitle;
    // qDebug() << "secondHalfOfLoad is calling loadSettingsForSong: " << songTitle;

    // loadSettingsForSong will set Intro/Outro, if there was one saved in the settings
    //   This will override the defaults possibly set above.
    loadSettingsForSong(songTitle); // also loads replayGain, if song has one; also loads tempo from DB (not necessarily same as songTable if playlist loaded)

    loadGlobalSettingsForSong(songTitle); // sets global eq (e.g. Intelligibility Boost), AFTER song is loaded

    // A song loaded from a playlist plays at that playlist row's pitch and tempo, not the songTable's
    //   (issue #1819).  They have to be applied down here, after loadSettingsForSong() has applied the
    //   DB's, and after handleDurationBPM() has decided this song's tempo units and range.
    bool loadedFromPlaylist = (playlistPitchTempoForPath != "" && playlistPitchTempoForPath == currentMP3filenameWithPath);
    playlistPitchTempoForPath = "";  // used up
    if (loadedFromPlaylist) {
        ui->pitchSlider->setValue(targetPitch.trimmed().toInt());

        // The tempo text says its own units: "138" is BPM, "105%" is percent.  "0" means "the default",
        //   which is what the slider already has if the DB has nothing better.  A tempo in the other
        //   units is ignored, exactly as a saved one would be (issue #1757).
        QString tempoText = targetTempo.trimmed();
        bool tempoTextIsPercent = tempoText.endsWith("%");
        int tempoValue = tempoText.remove("%").toInt();
        if (tempoValue != 0) {
            SongSetting playlistTempo;
            playlistTempo.setTempo(tempoValue);
            playlistTempo.setTempoIsPercent(tempoTextIsPercent);
            ui->tempoSlider->setValue(savedTempoForSlider(playlistTempo, tempoIsBPM,
                                                          ui->tempoSlider->minimum(), ui->tempoSlider->maximum(),
                                                          ui->tempoSlider->value()));
        }
    }

    // NOTE: this needs to be down here, to override the tempo setting loaded by loadSettingsForSong()
    // This is a preference, e.g. to "[X] set all songs to 125BPM"
    bool tryToSetInitialBPM = prefsManager.GettryToSetInitialBPM();
    int initialBPM = prefsManager.GetinitialBPM();

   // qDebug() << "tryToSetInitialBPM: " << tryToSetInitialBPM << initialBPM;

    if (tryToSetInitialBPM && tempoIsBPM) {
       // qDebug() << "tryToSetInitialBPM overrides tempoSlider to: " << initialBPM;
        // if the user wants us to try to hit a particular BPM target, use that value
        //  iff the tempo is actually measured in BPM for this song
        ui->tempoSlider->setValue(initialBPM);
        emit ui->tempoSlider->valueChanged(initialBPM);  // fixes bug where second song with same BPM doesn't update songtable::tempo
    }

//    qDebug() << "setting stream position to: " << startOfSong_sec;
    cBass->StreamSetPosition(startOfSong_sec);  // last thing we do is move the stream position to 1 sec before start of music

    songLoaded = true;  // now seekBar can be updated
    setInOutButtonState();
    loadingSong = false;

    if (loadedFromPlaylist) {
        // The playlist's pitch and tempo are now the last ones used on this song, so the songTable
        //   (the DB) gets them too.  This couldn't happen above: saves are ignored while loadingSong.
        saveCurrentSongSettings();
    }

    updateLoopAlignmentIndicators();  // #1604: color the loop brackets, now that intro/outro are set

    // Update Now Playing info with new song metadata
    updateNowPlayingMetadata();

    // UPDATE THE WAVEFORM since load is complete! ---------------
//    qDebug() << "end of second half of load...";
//    ui->seekBar->updateBgPixmap(waveform, WAVEFORMWIDTH);
    // qDebug() << "updateBgPixmap called from secondHalfOfLoad";
    if (ui->actionNormalize_Track_Audio->isChecked()) {
        ui->seekBar->setWholeTrackPeak(cBass->GetWholeTrackPeak()); // scale the waveform
    } else {
        ui->seekBar->setWholeTrackPeak(1.0); // don't scale the waveform
    }
    // qDebug() << "now updating BgPixmap";

    ui->seekBar->setAbsolutePathToSegmentFile(sectionResultsPathForSong(currentMP3filenameWithPath));
    ui->seekBar->updateBgPixmap(waveform, WAVEFORMSAMPLES);
    // ------------------
    if (ui->actionAutostart_playback->isChecked()) {
//        qDebug() << "----- AUTO START PRESSING PLAY, BECAUSE SONG IS NOW LOADED";
        on_playButton_clicked();
    }

    if (currentSongIsSinger) {
        QString cuesheet = ui->comboBoxCuesheetSelector->currentText();
        // qDebug() << "current cuesheet! " << cuesheet;

        QRegularExpression regex(" \\[L:.*\\]$", QRegularExpression::CaseInsensitiveOption); // e.g. " [L: Plus]"
        QRegularExpressionMatch match = regex.match(cuesheet);
        if (match.hasMatch()) {
            QString levelStr = match.captured(0);
            // qDebug() << "found match: " << levelStr;
            currentSongTitle += levelStr; // Note: this will get saved in the DB, but that shouldn't hurt anything
            // NOTE: I now remove the levelStr before it gets shoved into the DB, even though I think that DB column
            //   is no longer in use.
        }
    }

    ui->theSVGClock->resetPatter();     // ALL songs (patter, singer, etc.)
                                        //   will reset the patter timer at load time now.
}

void MainWindow::on_actionOpen_MP3_file_triggered()
{
    on_stopButton_clicked();  // if we're loading a new MP3 file, stop current playback

    saveCurrentSongSettings();

    // http://stackoverflow.com/questions/3597900/qsettings-file-chooser-should-remember-the-last-directory
    QString startingDirectory = prefsManager.Getdefault_dir();

    QString MP3FileName =
        QFileDialog::getOpenFileName(this,
                                     tr("Import Audio File"),
                                     startingDirectory,
                                     tr("Audio Files (*.mp3 *.m4a *.wav *.flac)"));
    if (MP3FileName.isNull()) {
        return;  // user cancelled...so don't do anything, just return
    }

    // not null, so save it in Settings (File Dialog will open in same dir next time)
    QDir CurrentDir;
    prefsManager.Setdefault_dir(CurrentDir.absoluteFilePath(MP3FileName));

    // ui->nextSongButton->setEnabled(false);  // and, next/previous song buttons are disabled
    // ui->previousSongButton->setEnabled(false);

    // --------
    loadMP3File(MP3FileName, QString(""), QString(""), QString(""));  // "" means use title from the filename
}

// ----------------------------------------------------------------------
void MainWindow::saveCurrentSongSettings()
{
    if (loadingSong) {
        // qDebug() << "***** WARNING: MainWindow::saveCurrentSongSettings tried to save while loadingSong was true";
        return;
    }

    // Guard against accessing UI widgets during early startup/shutdown
    if (!ui || !ui->title || !ui->pitchSlider || !ui->tempoSlider ||
        !ui->comboBoxCuesheetSelector || !ui->seekBarCuesheet ||
        !ui->trebleKnob || !ui->bassKnob || !ui->midKnob || !ui->actionLoop) {
        return;
    }

//    qDebug() << "MainWindow::saveCurrentSongSettings trying to save settings...";
    QString currentSong = ui->title->text();

    if (!currentSong.isEmpty()) {
        int pitch = ui->pitchSlider->value();
        int tempo = ui->tempoSlider->value();
        int cuesheetIndex = ui->comboBoxCuesheetSelector->currentIndex();
        QString cuesheetFilename = !lyricsForDifferentSong && cuesheetIndex >= 0 ?
            ui->comboBoxCuesheetSelector->itemData(cuesheetIndex).toString()
            : "";

        // qDebug() << "saveCurrentSongSettings: " << currentMP3filename << " | " << cuesheetFilename;
        SongSetting setting;
        setting.setFilename(currentMP3filename);
        setting.setFilenameWithPath(currentMP3filenameWithPath);
        setting.setSongname(currentSong);
        setting.setVolume(currentVolume);
        setting.setPitch(pitch);
        setting.setTempo(tempo);
        setting.setTempoIsPercent(!tempoIsBPM);
        setting.setIntroPos(ui->seekBarCuesheet->GetIntro());
        setting.setOutroPos(ui->seekBarCuesheet->GetOutro());
//        qDebug() << "saveCurrentSongSettings: " << ui->seekBarCuesheet->GetIntro() << ui->seekBarCuesheet->GetOutro();
        setting.setIntroOutroIsTimeBased(false);
        // A cuesheet that a ?call search picked automatically is NOT the user's choice, so it must
        //   not replace the song's preferred cuesheet: leave that DB field untouched (Issue #1598).
        //   Picking it from the dropdown by hand clears cuesheetSearchAutoSelectedCuesheet.
        bool autoSelectedBySearch = !cuesheetSearchAutoSelectedCuesheet.isEmpty() &&
                                    cuesheetFilename == cuesheetSearchAutoSelectedCuesheet;
        // Nor is a cuesheet peeked from the next song, which is not this (patter) song's at all (issue #1808).
        if (!lyricsForDifferentSong && !cuesheetIsPeekedFromNextSong && !autoSelectedBySearch) {
            setting.setCuesheetName(cuesheetFilename);
        }
        setting.setSongLength(static_cast<double>(ui->seekBarCuesheet->maximum()));

        // qDebug() << "saveCurrentSongSettings:" << ui->trebleKnob->value() << KnobToSlider(ui->trebleKnob->value());
        // qDebug() << "saveCurrentSongSettings:" << ui->midKnob->value() << KnobToSlider(ui->midKnob->value());
        // qDebug() << "saveCurrentSongSettings:" << ui->bassKnob->value() << KnobToSlider(ui->bassKnob->value());

        setting.setTreble(   KnobToSlider(ui->trebleKnob->value()) );
        setting.setBass(     KnobToSlider(ui->bassKnob->value())   );
        setting.setMidrange( KnobToSlider(ui->midKnob->value())    );
        // setting.setMix( ui->mixSlider->value() );

//        setting.setReplayGain();  // TODO:

        // only update the LoudMax setting if the LoudMax plugin is present.
        //  otherwise, leave it alone.  This prevents SquareDesk from erasing previous
        //  LoudMax settings, if transferring to a laptop that temporarily does not
        //  have LoudMax installed.
#ifdef USE_JUCE
        if (loudMaxPlugin != nullptr) {
            setting.setVSTsettings(getCurrentLoudMaxSettings()); // get parameters from LoudMax plugin, and persist them
        }
#endif
        // Hovering ']' turns looping off only temporarily (see eventFilter), and clicking ']'
        //   saves from in here while that's happening, so the user's real choice is the
        //   pre-hover one.  Saving the hover state stored loop=-1 for patter (#1809).
        if (ui->actionLoop->isChecked() || loopingWasEnabledBeforeHover) {
            setting.setLoop( 1 );
        } else {
            setting.setLoop( -1 );
        }

//        // When it comes time to save the replayGain value, it should be done being calculated.
//        // So, save it, whatever it is.  This will fail, if the song is quickly clicked through.
//        // We guard against this by NOT saving, if it's exactly 0.0 dB (meaning not calculated yet).
//        if (cBass->Stream_replayGain_dB != 0.0) {
////            qDebug() << "***** saveCurrentSongSettings: saving replayGain value for" << currentSong << "= " << cBass->Stream_replayGain_dB;
//            setting.setReplayGain(cBass->Stream_replayGain_dB);
//        } else {
////            qDebug() << "***** saveCurrentSongSettings: NOT saving replayGain value for" << currentSong << ", because it's 0.0dB, so not set yet";
//        }

        songSettings.saveSettings(currentMP3filenameWithPath,
                                  setting);

//        if (ui->checkBoxAutoSaveLyrics->isChecked())
//        {
//            //writeCuesheet(cuesheetFilename);
//        }
    }


}

// Save just the cuesheet.  This is called when "Load Cuesheets" has been called and
// using the dropdown menu a different cuesheet has been selected.
// We need to do it here because this song (songFilename) is different
// from the current song playing (currentMP3filenameWithPath).
void MainWindow::saveCuesheet(const QString songFilename, const QString cuesheetFilename) {
//    SongSetting oldSettings;
//    QString prevcuesheetName = "";
//    if (songSettings.loadSettings(songFilename, oldSettings)) {
//        if (oldSettings.isSetCuesheetName()) {
//            prevcuesheetName = oldSettings.getCuesheetName();
//            qDebug() << "Cuesheet for " << songFilename
//                     << " was " << prevcuesheetName;
//        }
//    }
    SongSetting setting;
    setting.setCuesheetName(cuesheetFilename);
    songSettings.saveSettings(songFilename, setting);
//    qDebug() << "Cuesheet for " << songFilename
//             << " changed to " << cuesheetFilename;
}


QString MainWindow::convertCuesheetPathNameToCurrentRoot(QString str1) {
    // attempts to converts any pathname (even one from an old musicRoot) to a full absolute pathname
    //   in the CURRENT musicRoot.  The file is guaranteed to exist, and is (presumably)
    //   the new location of the file.
    //
    // returns the ABSOLUTE pathname, if everything was OK
    //   or "", if the pathname couldn't be mapped to an existing file in the current musicRoot.

    if (str1 == "") {
        return str1;
    }
    QFileInfo fi1(str1);

    if (str1.startsWith(musicRootPath) && fi1.exists()) {
        // str1 was already an absolute pathname in the CURRENT root, and the file exists, all is well
        return str1;
    }

    // OK, now we're in the more complicated case, where we need to try to peel off parts off the front of the abs pathname
    //   to see if we can find the file in the current musicRoot.
    //
    // leverage the function that does this for Export Song Data ----
    //   let's have it look in called/vocals and patter folders, too, since some people stick cuesheets there as well.
    QString leftOverPiece = removeCuesheetDirs(str1, songTypeNamesForSinging + songTypeNamesForCalled + songTypeNamesForPatter);
    // qDebug() << "convertCuesheetPathNameToCurrentRoot leftOverPiece " << musicRootPath + leftOverPiece;
    return(musicRootPath + leftOverPiece);
}

bool MainWindow::compareCuesheetPathNamesRelative(QString str1, QString str2) {
    // returns true, if str1 and str2 have equal RELATIVE pathnames, even though
    //   the musicRoots might have been different.
    // This is to fix a bug where the last_cuesheet field in the sqlite3 DB is absolute,
    //   instead of relative (#1379).
    //
    // EXAMPLE: these string are all identical RELATIVE to the roots, which are different:
    // /Users/mpogue/Dropbox/__squareDanceMusic/lyrics/BS 2623 - Besame Mucho.html
    // /Users/mpogue/Library/CloudStorage/Box-Box/__squareDanceMusic_Box/lyrics/BS 2623 - Besame Mucho.html
    // /Users/mpogue/Library/Mobile Documents/com~apple~CloudDocs/SquareDance/squareDanceMusic_iCloud/lyrics/BS 2623 - Besame Mucho.html
    //
    // The current musicRootPath could be any of these three folders, which makes this a hard problem to solve.
    //   We don't have a record of what the other musicRootPaths might have been.
    //   And, cuesheets could have been residing in subdirectories of the musicRoot.
    //
    // So, this implementation is probably not 100% correct for some cases where files have
    //   copies with the same name in other subdirectories, but it's probably close enough for now to get around bug #1379.

    if (str1 == str2) {
        // simplest case, the two strings are identical
        return true;
    }

    // but, if they didn't match, we need to check for matching with possibly different musicRootPaths,
    //  which is more complicated

    int len1 = str1.length();
    int len2 = str2.length();
    int maxlen = (len1 < len2 ? len1 : len2); // the smaller of the two
    QString commonStr = "";  // what the strings have in common

    // look at the string in backwards order
    int i;
    for (i = 0; i < maxlen; i++) {
        QChar c1 = str1[len1 - i - 1];
        QChar c2 = str2[len2 - i - 1];
        if (c1 != c2) {
            break; // if they don't match, exit the for loop, we're done.
        }
        commonStr = c1 + commonStr; // tack this matching character on at the BEGINNING of the string
    }

    // qDebug() << "-----------------------------------------";
    // qDebug() << "compareCuesheetPathNamesRelative str1: " << str1;
    // qDebug() << "compareCuesheetPathNamesRelative str2: " << str2;
    // qDebug() << "compareCuesheetPathNamesRelative commonStr:" << commonStr;
    // qDebug() << "-----------------------------------------";

    bool result = false;  // default answer is false.

    if (commonStr.startsWith(".")) {
        // common case: the basenames don't match at all, so the matching part at the end of the strings is just ".html"
        //   so don't bother to look further
        return false;
    } else if (commonStr.startsWith("/lyrics/")) {
        // another simple case: different roots, but both cuesheets were in /lyrics, so they are RELATIVE equal
        //   they might be in a subdirectory of /lyrics, but they are in the SAME subdirectory, relative to the musicRoot
        // str1 is the correct pathname in the current musicRoot
        result = true;
    } else if (commonStr.startsWith("/singing/")) {
        // a common case: different roots, but both cuesheets were in /singing/, probably along with the MP3 file
        // str1 is the correct pathname in the current musicRoot
        result = true;
    } else if (commonStr.startsWith("/singers/")) {
        // a common case: different roots, but both cuesheets were in /singers/, probably along with the MP3 file in a subdirectory
        // str1 is the correct pathname in the current musicRoot
        result = true;
    }

    // if you changed the names of the singing call folders in Preferences, this function will fail, and you'll need
    //   to manually change the cuesheetComboBox to the correct item in the new musicRoot.

    // qDebug() << "result: " << result;
    return result;
}

void MainWindow::loadSettingsForSong(QString songTitle)
{
    Q_UNUSED(songTitle)

    // qDebug() << "loadSettingsForSong" << songTitle;

    int pitch = ui->pitchSlider->value();
    int tempo = ui->tempoSlider->value();  // qDebug() << "loadSettingsForSong, current tempo slider: " << tempo;
    int volume = ui->volumeSlider->value();
    double intro = ui->seekBarCuesheet->GetIntro();
    double outro = ui->seekBarCuesheet->GetOutro();
    QString cuesheetName = "";

    SongSetting settings;
    settings.setFilename(currentMP3filename);
    settings.setFilenameWithPath(currentMP3filenameWithPath);
    settings.setSongname(songTitle);
    settings.setVolume(volume);
    settings.setPitch(pitch);
    settings.setTempo(tempo);
    settings.setIntroPos(intro);
    settings.setOutroPos(outro);

    if (songSettings.loadSettings(currentMP3filenameWithPath,
                                  settings))
    {
        if (settings.isSetPitch()) { pitch = settings.getPitch(); }

        // handleDurationBPM() has already chosen this load's units (tempoIsBPM) and sized the
        //   slider to match; a saved tempo in the other units is ignored (issue #1757).
        tempo = savedTempoForSlider(settings, tempoIsBPM,
                                    ui->tempoSlider->minimum(), ui->tempoSlider->maximum(), tempo);
        if (settings.isSetVolume()) { volume = settings.getVolume(); }
        if (settings.isSetIntroPos()) { intro = settings.getIntroPos(); }
        if (settings.isSetOutroPos()) { outro = settings.getOutroPos(); }

        if (settings.isSetCuesheetName()) { cuesheetName = settings.getCuesheetName(); } // ADDED *****

        // double length = (double)(ui->seekBarCuesheet->maximum());  // This is not correct, results in non-round-tripping
        double length = cBass->FileLength;  // This seems to work better, and round-tripping looks like it is working now.
        if (settings.isSetIntroOutroIsTimeBased() && settings.getIntroOutroIsTimeBased())
        {
            // qDebug() << "INTRO/OUTRO ARE IN SECONDS, CONVERTING TO FRACTION NOW..."; // I think this is old
            intro = intro / length;
            outro = outro / length;
        }
        // qDebug() << "loadSettingsForSong: INTRO/OUTRO ARE: " << intro << outro;

        // setup Markers for this song in the seekBar ----------------------------------
        // TODO: key to toggle a marker at (OR NEAR WITHIN A THRESHOLD) the current song position
        // TODO: repurpose |<< and >>| to jump to the next/previous marker (and if at beginning, go to prev song, at end, go to next song)
        // TODO: load from/store to DB for this song
        // -----------------------------------------------------------------------------

        ui->pitchSlider->setValue(pitch);
        ui->tempoSlider->setValue(tempo); // qDebug() << "loadSettingsForSong: just set tempo slider to: " << tempo;
        ui->volumeSlider->setValue(volume);

        ui->seekBarCuesheet->SetIntro(intro);
        ui->seekBarCuesheet->SetOutro(outro);

        ui->seekBar->setIntro(intro);
        ui->seekBar->setOutro(outro);

        QTime iTime = QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*intro*length+0.5));
        QTime oTime = QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*outro*length+0.5));
        ui->dateTimeEditIntroTime->setTime(iTime); // milliseconds
        ui->dateTimeEditOutroTime->setTime(oTime);
#ifdef DARKMODE
        ui->startLoopTime->setTime(iTime); // milliseconds
        ui->endLoopTime->setTime(oTime); // milliseconds
#endif

       
        if (lyricsForDifferentSong || cuesheetIsPeekedFromNextSong) {
            // A peek defaults to the next singer's cuesheet, so the patter's saved preference (e.g. its own
            //   Suno USLT text, saved back when that was the default) must not override it (issue #1808).
            // qDebug() << "loadSettingsForSong: ignoring cuesheet for " << songTitle << " because lyricsForDifferentSong";
        } else {
        
            // qDebug() << "***** loadSettingsForSong cuesheetName: " << cuesheetName;
            if (cuesheetName.length() > 0)
                {
                    for (int i = 0; i < ui->comboBoxCuesheetSelector->count(); ++i)
                        {
                            QString itemName = ui->comboBoxCuesheetSelector->itemData(i).toString();
                            // qDebug() << "***** loadSettingsForSong itemName:" << itemName;
                            bool relativeEqual = compareCuesheetPathNamesRelative(itemName, cuesheetName); // ignore the musicRootPath parts

                            // if (itemName == cuesheetName)
                            if (relativeEqual)
                                {
                                    // qDebug() << "RELATIVE EQUAL --------";
                                    ui->comboBoxCuesheetSelector->setCurrentIndex(i);  // This will always select a cuesheet in the CURRENT MusicRootPath
                                    break;
                                }
                        }
                }
        }
        // qDebug() << "***** loadSettingsForSong:" << currentMP3filename;
        // qDebug() << "loadSettingsForSong:" << settings.isSetTreble() << settings.getTreble();
        // qDebug() << "loadSettingsForSong:" << settings.isSetMidrange() << settings.getMidrange();
        // qDebug() << "loadSettingsForSong:" << settings.isSetBass() << settings.getBass();

        if (settings.isSetTreble())
        {
            ui->trebleKnob->setValue( SliderToKnob(settings.getTreble()) );
        }
        else
        {
            ui->trebleKnob->setValue( SliderToKnob(0) ) ;
        }
        if (settings.isSetBass())
        {
            ui->bassKnob->setValue( SliderToKnob(settings.getBass()) );
        }
        else
        {
            ui->bassKnob->setValue( SliderToKnob(0) );
        }
        if (settings.isSetMidrange())
        {
            ui->midKnob->setValue( SliderToKnob(settings.getMidrange()) );
        }
        else
        {
            ui->midKnob->setValue( SliderToKnob(0) );
        }

        // Looping is similar to Mix, but it's a bit more complicated:
        //   If the DB says +1, turn on loop.
        //   If the DB says -1, turn looping off.
        //   otherwise, the DB says "NULL", so use the default that we currently have (patter = loop).
        if (settings.isSetLoop())
        {
            if (settings.getLoop() == -1) {
                on_loopButton_toggled(false);
            } else if (settings.getLoop() == 1) {
                on_loopButton_toggled(true);
            } else {
                // DO NOTHING
                qDebug() << "ERROR 103: isSetLoop was true, but getLoop was not -1 or 1.";
            }
        } else {
            qDebug() << "NOTE: isSetLoop was false, so using default loop setting for this song type.";
        }

        // LoudMax settings for this song -----------------
#ifdef USE_JUCE
        if (settings.isSetVSTsettings()) {
            // qDebug() << "Calling setLoudMaxFromPersistedSettings for:" << settings.getFilename();
            // qDebug() << "Calling setLoudMaxFromPersistedSettings from loadSettingsFor Song...";
            setLoudMaxFromPersistedSettings(settings.getVSTsettings());
        }
        // qDebug() << "done with settings for" << settings.getFilename();
#endif
    }
    else
    {
        // qDebug() << "song" << currentMP3filename << "not seen before.";
        ui->trebleKnob->setValue(SliderToKnob(0)); // song not seen before, so T/M/B = (0 Slider, 50 Knob) = 0dB
        ui->bassKnob->setValue(SliderToKnob(0));
        ui->midKnob->setValue(SliderToKnob(0));
        // ui->mixSlider->setValue(0);

#ifdef USE_JUCE
        resetLoudMax(); // reset back to initial conditions, because song not seen before
#endif
    }

}

void MainWindow::loadGlobalSettingsForSong(QString songTitle) {
   Q_UNUSED(songTitle)
//   qDebug() << "loadGlobalSettingsForSong";
   cBass->SetGlobals();
}

void MainWindow::on_actionOpen_Audio_File_triggered()
{
    // This is Music > Open Audio File
    on_actionOpen_MP3_file_triggered();
}

// sets the current* from the pathname
void MainWindow::setCurrentSongMetadata(QString type) {
    // qDebug() << "setCurrentSongMetadata: " << type;
    currentSongTypeName = type.toLower();  // e.g "hoedown"

    currentSongIsPatter = songTypeNamesForPatter.contains(currentSongTypeName);
    currentSongIsSinger = songTypeNamesForSinging.contains(currentSongTypeName);
    currentSongIsVocal  = songTypeNamesForCalled.contains(currentSongTypeName);
    currentSongIsExtra  = songTypeNamesForExtras.contains(currentSongTypeName);
    currentSongIsUndefined = !(currentSongIsPatter || currentSongIsSinger || currentSongIsVocal || currentSongIsExtra); // none of the existing categories

    // now set the category name, e.g. "hoedown", et.al. --> "patter"
    // NOTE: this must match filepath2SongCategoryName()
    if (currentSongIsPatter) {
        currentSongCategoryName = "patter";
    } else if (currentSongIsSinger) {
        currentSongCategoryName = "singing";
    } else if (currentSongIsVocal) {
        currentSongCategoryName = "called";
    } else if (currentSongIsExtra) {
        currentSongCategoryName = "extras";
    } else {
        currentSongCategoryName = "unknown";
    }

    // qDebug() << "setCurrentSongMetadata(): " << currentSongTypeName  << currentSongCategoryName << currentSongIsPatter << currentSongIsSinger << currentSongIsVocal << currentSongIsExtra << currentSongIsUndefined;
}
