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

// MainWindow: playback -- play/stop, the pitch/tempo/volume sliders, EQ knobs,
//   the seek bar, and the UI and VU-meter timers.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QDateTime>
#include <QThread>
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "perftimer.h"
#include "clubinfo.h"
#include "songlistmodel.h"

#include "svgWaveformSlider.h"
#include "songtempo.h"

using namespace std;

#include "typetracker.h"




void MainWindow::haveDuration2(const QString &decodedFilename) {
//    qDebug() << "MainWindow::haveDuration -- StreamCreate duration and songBPM now available! *****";

    // A decode is asynchronous, and nothing stops a second song being loaded before the first
    //   one's decode lands.  Everything below applies this decode's BPM and duration to whatever
    //   song is current RIGHT NOW, so a late completion from the previous song would set up this
    //   song's tempo slider -- mode, range, centre and default -- from the wrong audio, and
    //   secondHalfOfLoad() would then finish the load as though that were correct.
    //
    // The BPM is also what decides whether the tempo slider is in BPM or percent for this song,
    //   and the saved tempo is stored with a flag saying which.  Get the pairing wrong once and
    //   the stored setting is wrong from then on (issue #1757).
    //
    // An empty name means the decoder didn't say, in which case trust it rather than drop the
    //   load on the floor.
    if (!decodedFilename.isEmpty() && decodedFilename != currentMP3filenameWithPath) {
        // qDebug() << "haveDuration2: ignoring stale decode for" << decodedFilename
        //          << "because the current song is" << currentMP3filenameWithPath;
        return;
    }

    // NOTE: This function is called once at load time, and adds less than 1ms
    currentSongMP3SampleRate = getMP3SampleRate(currentMP3filenameWithPath);

    cBass->StreamGetLength();  // tell everybody else what the length of the stream is...
    InitializeSeekBar(ui->seekBarCuesheet);  // and now we can set the max of the seekbars, so they show up

    ui->seekBar->setMinimum(0);
    ui->seekBar->setMaximum(static_cast<int>(cBass->FileLength)-1); // tricky! see InitializeSeekBar

    cBass->getWaveform(waveform, WAVEFORMSAMPLES);
//    qDebug() << "updateBgPixmap called from haveDuration2";
//    ui->seekBar->updateBgPixmap(waveform, WAVEFORMSAMPLES);  // don't need this, because we call it in secondHalfOfLoad, too

//    qDebug() << "haveDuration2 BPM = " << cBass->Stream_BPM;

    handleDurationBPM();  // finish up the UI stuff, when we know duration and BPM

    secondHalfOfLoad(currentSongTitle);  // now that we have duration and BPM, can finish up asynchronous load.

//    qDebug() << "haveDuration2 snapToClosest starting";
    // #1604: this throwaway call initiates beat detection.  It used to happen ONLY if snapping was ON,
    //   but now we always do it, so that the loop alignment indicators (bracket colors) always work.
    double maybeError = cBass->snapToClosest(0.1, GRANULARITY_BEAT);
    // This is 0.1, so that if Vamp is not present, it will return -0.1 (error indication)
    //   it will take about 1/2 second to initiate the VAMP process, but the UX should already be updated at this point
    //   another 1.6 sec later, the beatMap and measureMap will be filled in.  User should see minimal delay.
//    qDebug() << "haveDuration2 snapToClosest returned" << maybeError;
    if (maybeError < 0.0) {
//        qDebug() << "haveDuration2: snap failed, turning off snapping!";
        ui->actionDisabled->setChecked(true); // turn off snapping
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_monoButton_toggled(bool checked)
{
    Q_UNUSED(checked)
    if (checked) {
        ui->actionForce_Mono_Aahz_mode->setChecked(true);
        cBass->SetMono(true);
    }
    else {
        ui->actionForce_Mono_Aahz_mode->setChecked(false);
        cBass->SetMono(false);
    }

    // the Force Mono (Aahz Mode) setting is persistent across restarts of the application
    prefsManager.Setforcemono(ui->actionForce_Mono_Aahz_mode->isChecked());
}

// ----------------------------------------------------------------------
void MainWindow::on_pitchSlider_valueChanged(int value)
{
    // qDebug() << "***** on_pitchSlider_valueChanged";

    cBass->SetPitch(value);
    currentPitch = value;
    QString plural;
    if (currentPitch == 1 || currentPitch == -1) {
        plural = "";
    }
    else {
        plural = "s";
    }
    QString sign = "";
    if (currentPitch > 0) {
        sign = "+";
    }

    if (sourceForLoadedSong == nullptr) {
        // not initialized yet, so just ignore
//        qDebug() << "sourceForLoadedSong not initialized yet...";
        return;
    }

    // The songTable is "the last pitch/tempo used on this song", so it is updated wherever the song was
    //   loaded from.  A song loaded from a playlist also updates that playlist's row (issue #1819).
    if ((sourceForLoadedSong == ui->playlist1Table && !relPathInSlot[0].startsWith("/tracks")) ||
        (sourceForLoadedSong == ui->playlist2Table && !relPathInSlot[1].startsWith("/tracks")) ||
        (sourceForLoadedSong == ui->playlist3Table && !relPathInSlot[2].startsWith("/tracks"))
        ) {
        // source was one of the playlists, so update this one playlist, too
        // first, find which playlist entry is the one that is loaded
        for (int i = 0; i < sourceForLoadedSong->rowCount(); i++) {
            if (sourceForLoadedSong->item(i, COLUMN_LOADED)->text() == "1") {
                // second, update the pitch in the playlist
                sourceForLoadedSong->item(i, COLUMN_PITCH)->setText(QString::number(currentPitch));

                // and mark the playlist modified ---------------
                int whichSlot = 0;
                if (sourceForLoadedSong == ui->playlist2Table) {
                    whichSlot = 1;
                } else if (sourceForLoadedSong == ui->playlist3Table) {
                    whichSlot = 2;
                }
                slotModified[whichSlot] = true; // this playlist was modified
                playlistSlotWatcherTimer->start(std::chrono::seconds(10)); // 10 secs after last change, playlist will be written onto disk

                break; // and break out of the loop (because we found the one item we were looking for)
            }
        }
    }

    {
        // update the songTable, and all the palette slots containing Track Filters (which show the songTable's values)
        saveCurrentSongSettings();

        // and update the songTable, too
        ui->songTable->setSortingEnabled(false);
        int songRow = getSelectionRowForFilename(currentMP3filenameWithPath);
        if (songRow != -1)
        {
            ui->songTable->item(songRow, kPitchCol)->setText(QString::number(currentPitch)); // already trimmed()
        }
        ui->songTable->setSortingEnabled(true);

        // if the pitch changed, update it in all palette slots that have TRACK FILTERS that contain the currently loaded song
        //   NOTE: Only one track filter can match, because track filters are mutually exclusive...
        for (int i = 0; i < 3; i++) {
            QString rPath = relPathInSlot[i];
            QString rPath2 = rPath;
            rPath2.replace("/tracks", "");
            rPath2 = rPath2 + "/";

            QTableWidget *theTables[3] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};
            QTableWidget *theTable = theTables[i];

            if (rPath.contains("/tracks/") &&
                currentMP3filenameWithPath.contains(rPath2)) {
                for (int j = 0; j < theTable->rowCount(); j++) {
                      if (theTable->item(j, COLUMN_PATH)->text() == currentMP3filenameWithPath) {
                        theTable->item(j, COLUMN_PITCH)->setText(QString::number(currentPitch)); // update pitch in palette slot table
                        break; // no need to look further, because only one item can match per track filter
                      }
                }
            }
        }
    }

    // special checking for playlist ------
    // if (targetNumber != "" && !loadingSong) {
    //     // THIS IS FOR THE LIGHT MODE SONGTABLE ONLY
    //     // current song is on a playlist, AND we're not doing the initial load
    //     // qDebug() << "current song is on playlist, and PITCH changed!" << targetNumber << loadingSong;
    //     markPlaylistModified(true); // turn ON the * in the status bar, because a playlist entry changed its tempo
    // }

    // update the label, too
    QString s = QString::number(value);
    if (value > 0) {
        s = "+" + s;
    }
    this->ui->pitchLabel->setText(s);

    showTempoPitchStatus();
}

// ----------------------------------------------------------------------
void MainWindow::Info_Volume(void)
{
}

// ----------------------------------------------------------------------
// Volume slider (0-100) --> the audio backend's volume (0-100), shared with Audition (issue #1817)
int voltageLevelForVolumeSlider(int value)
{
    int voltageLevelToSet = static_cast<int>(100.0*pow(10.0,(((value*0.8)+20)/2.0 - 50)/20.0));
    if (value == 0) {
        voltageLevelToSet = 0;  // special case for slider all the way to the left (MUTE)
    }
    return(voltageLevelToSet);
}

void MainWindow::on_volumeSlider_valueChanged(int value)
{
    Q_UNUSED(value)

    // CODE SMELL TEST --------------
//     if (value < minimumVolume) {
// //        qDebug() << "volume too low, setting volume to:" << minimumVolume;
//         ui->volumeSlider->setValue(minimumVolume); // this will NOT recurse more than once
//     }

    int voltageLevelToSet = voltageLevelForVolumeSlider(value);
    cBass->SetVolume(voltageLevelToSet);     // now logarithmic, 0 --> 0.01, 50 --> 0.1, 100 --> 1.0 (values * 100 for the audio backend)
    currentVolume = static_cast<unsigned short>(value);    // this will be saved with the song (0-100)

//    Info_Volume();  // update the slider text

    // and update the volumeLabel (NOT via connect and lambda)
    QString s = QString::number(value);
    if (value == 100) {
        s = "MAX";
    } else if (value == 0) {
        s = "MIN";
    }
    this->ui->volumeLabel->setText(s);
    setProp(ui->volumeLabel,"volumeIsMin", value == 0);

    // -------------------------------
    if (value == 0) {
        ui->actionMute->setText("Un&mute");
    }
    else {
        ui->actionMute->setText("&Mute");
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_actionMute_triggered()
{
    if (ui->volumeSlider->value() != 0) {
        previousVolume = ui->volumeSlider->value();
        ui->volumeSlider->setValue(0);
        ui->actionMute->setText("Un&mute");
    }
    else {
        ui->volumeSlider->setValue(previousVolume);
        ui->actionMute->setText("&Mute");
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_tempoSlider_valueChanged(int value)
{
    // qDebug() << "on_tempoSlider_valueChanged:" << value;
    // same conversion Audition uses, so they agree (issue #1817)
    int newBASStempo = tempoPercentForSliderValue(tempoIsBPM, baseBPM, value);
    cBass->SetTempo(newBASStempo);
    if (tempoIsBPM) {
        // ui->tempoLabel->setText(QString::number(value) + " BPM (" + QString::number(newBASStempo) + "%)");
        ui->tempoLabel->setText(QString::number(value));
        fitTempoLabelFont();
    }
    else {
        ui->tempoLabel->setText(QString::number(value) + "%");
        fitTempoLabelFont();
    }

    QString tempoText = QString::number(value) + (tempoIsBPM ? "" : "%");

    if (sourceForLoadedSong == nullptr) {
        // not initialized yet, so just ignore
        //        qDebug() << "sourceForLoadedSong not initialized yet...";
        return;
    }

    // The songTable is "the last pitch/tempo used on this song", so it is updated wherever the song was
    //   loaded from.  A song loaded from a playlist also updates that playlist's row (issue #1819).
    if ((sourceForLoadedSong == ui->playlist1Table && !relPathInSlot[0].startsWith("/tracks")) ||
        (sourceForLoadedSong == ui->playlist2Table && !relPathInSlot[1].startsWith("/tracks")) ||
        (sourceForLoadedSong == ui->playlist3Table && !relPathInSlot[2].startsWith("/tracks"))
        ) {
        // source was one of the playlists, so update this one playlist, too
        // first, find which playlist entry is the one that is loaded
        for (int i = 0; i < sourceForLoadedSong->rowCount(); i++) {
            if (sourceForLoadedSong->item(i, COLUMN_LOADED)->text() == "1") {
                // second, update the tempo in the playlist
                sourceForLoadedSong->item(i, COLUMN_TEMPO)->setText(tempoText);

                // and mark the playlist modified ---------------
                int whichSlot = 0;
                if (sourceForLoadedSong == ui->playlist2Table) {
                    whichSlot = 1;
                } else if (sourceForLoadedSong == ui->playlist3Table) {
                    whichSlot = 2;
                }
                slotModified[whichSlot] = true; // this playlist was modified
                playlistSlotWatcherTimer->start(std::chrono::seconds(10)); // 10 secs after last change, playlist will be written onto disk

                break; // and break out of the loop (because we found the one item we were looking for)
            }
        }
    }

    {
        // update the songTable, and all the palette slots containing Track Filters (which show the songTable's values)
        saveCurrentSongSettings();

        // and update the songTable, too
        ui->songTable->setSortingEnabled(false);

        int songRow = getSelectionRowForFilename(currentMP3filenameWithPath);
        if (songRow != -1)
        {
            ui->songTable->item(songRow, kTempoCol)->setText(tempoText);
        }

        ui->songTable->setSortingEnabled(true);

        // if the tempo changed, update it in all palette slots that have TRACK FILTERS that contain the currently loaded song
        //   NOTE: Only one track filter can match, because track filters are mutually exclusive...
        for (int i = 0; i < 3; i++) {
            QString rPath = relPathInSlot[i];
            QString rPath2 = rPath;
            rPath2.replace("/tracks", "");
            rPath2 = rPath2 + "/";

            QTableWidget *theTables[3] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};
            QTableWidget *theTable = theTables[i];

            if (rPath.contains("/tracks/") &&
                currentMP3filenameWithPath.contains(rPath2)) {
                for (int j = 0; j < theTable->rowCount(); j++) {
                      if (theTable->item(j, COLUMN_PATH)->text() == currentMP3filenameWithPath) {
                        theTable->item(j, COLUMN_TEMPO)->setText(tempoText); // update tempo in palette slot table
                        break; // no need to look further, because only one item can match per track filter
                      }
                }
            }
        }
    }

    ui->tempoLabel->setText(tempoText);
    fitTempoLabelFont();

    showTempoPitchStatus();
}

// ----------------------------------------------------------------------
QString MainWindow::position2String(int position, bool pad = false)
{
    int songMin = position/60;
    int songSec = position - 60*songMin;
    QString songSecString = QString("%1").arg(songSec, 2, 10, QChar('0')); // pad with zeros
    QString s(QString::number(songMin) + ":" + songSecString);

    // pad on the left with zeros, if needed to prevent numbers shifting left and right
    if (pad) {
        // NOTE: don't use more than 7 chars total, or Possum Sop (long) will cause weird
        //   shift left/right effects when the slider moves.
        switch (s.length()) {
            case 4:
                s = "   " + s; // 4 + 3 = 7 chars
                break;
            case 5:
                s = "  " + s;  // 5 + 2 = 7 chars
                break;
            default:
                break;
        }
    }

    return s;
}

void InitializeSeekBar(MySlider *seekBar)
{
    seekBar->setMinimum(0);
    seekBar->setMaximum(static_cast<int>(cBass->FileLength)-1); // NOTE: TRICKY, counts on == below
    seekBar->setTickInterval(10);  // 10 seconds per tick
}

void SetSeekBarPositionWithoutValueChanged(QSlider *seekBar, int currentPos_i)
{
    seekBar->blockSignals(true); // setValue should NOT initiate a valueChanged()
    seekBar->setValue(currentPos_i);
    seekBar->blockSignals(false);
}

//void SetSeekBarNoSongLoaded(MySlider *seekBar)
void SetSeekBarNoSongLoaded(QSlider *seekBar)
{
    seekBar->setMinimum(0);
    seekBar->setValue(0);
//    seekBar->ClearMarkers();
}

// ----------------------------------------------------------------------
#define NEWINFOSEEKBAR

// update the text, and optionally move the slide to match cBass's current position
void MainWindow::Info_Seekbar(bool forceSlider)
{
    static bool in_Info_Seekbar = false;
    if (in_Info_Seekbar) {
        qDebug() << "info seekbar recursive return";
        return;
    }
    RecursionGuard recursion_guard(in_Info_Seekbar);

    if (!songLoaded) {
        SetSeekBarNoSongLoaded(ui->seekBarCuesheet);
        SetSeekBarNoSongLoaded(ui->seekBar);
        return;
    }

    cBass->StreamGetPosition();  // update cBass->Current_Position

    // float currentPos_f = static_cast<float>(cBass->Current_Position);
    int currentPos_i   = static_cast<int>(cBass->Current_Position);

    // UPDATE TEXT FIELDS --------------------------------
    int fileLen_i = static_cast<int>(cBass->FileLength);

    if (prefsManager.GetuseTimeRemaining()) {
        // time remaining in song
        ui->currentLocLabel_2->setText(position2String(fileLen_i - currentPos_i, true));  // pad on the left
        ui->currentLocLabel3->setText(position2String(fileLen_i - currentPos_i, true));  // pad on the left
    } else {
        // current position in song
        ui->currentLocLabel_2->setText(position2String(currentPos_i, true));              // pad on the left
        ui->currentLocLabel3->setText(position2String(currentPos_i, true));              // pad on the left
    }

    ui->timeSlash->setVisible(true);
    ui->songLengthLabel2->setText(position2String(fileLen_i));          // no padding, intentionally no prefix "/"

    // SINGING CALL SECTIONS ----------------------------------------------
    if (currentSongIsSinger || currentSongIsVocal) {
        double introLength = static_cast<double>(ui->seekBar->getIntroFrac()) * cBass->FileLength; // seconds
        double outroTime = static_cast<double>(ui->seekBar->getOutroFrac()) * cBass->FileLength; // seconds
        double outroLength = fileLen_i - outroTime;

        double anticipateSectionChange_sec = 2.5; // change singingCallSection indicator in warningLabel slightly before we actually get there

        if (cBass->isPaused()) {
            anticipateSectionChange_sec = 0.0; // override, if we're not playing
        }

        int section;
        if (currentPos_i + anticipateSectionChange_sec < introLength) {
            section = 0; // intro
        } else if (currentPos_i + anticipateSectionChange_sec > outroTime) {
            section = 8;  // tag
        } else {
            section = static_cast<int>(1.0 + 7.0*(((currentPos_i + anticipateSectionChange_sec) - introLength)/(fileLen_i-(introLength+outroLength))));
            if (section > 8 || section < 0) {
                section = 0; // needed for the time before fields are fully initialized
            }
        }

        QStringList sectionName;
        sectionName << "Intro" << "Opener" << "Figure 1" << "Figure 2"
                    << "Break" << "Figure 3" << "Figure 4" << "Closer" << "Tag";

        // if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING && (currentSongIsSinger || currentSongIsVocal)) {
        if (currentSongIsSinger || currentSongIsVocal) {
            // if singing call OR called, then tell the clock to show the section type
            ui->theSVGClock->setSingingCallSection(sectionName[section]);
        } else {
            // else tell the clock that there isn't a section type
            ui->theSVGClock->setSingingCallSection("");
        }

       // qDebug() << "currentPos:" << currentPos_i << ", fileLen: " << fileLen_i
       //          << "outroFrac:" << ui->seekBar->getOutroFrac()
       //          << "outroTime:" << outroTime
       //          << "introLength:" << introLength
       //          << "outroLength:" << outroLength
       //          << "section: " << section
       //          << "sectionName[section]: " << sectionName[section];

    } else {
        // ui->warningLabel->setText(""); // not a singing call
        ui->theSVGClock->setSingingCallSection("");
    }

    // FLASHCALLS ------------------------------------------------------
    int flashCallEverySeconds = prefsManager.Getflashcalltiming().toInt();
    if (currentPos_i % flashCallEverySeconds == 0 && currentPos_i != 0) {
        // Now pick a new random number, but don't pick the same one twice in a row.
        // TODO: should really do a permutation over all the allowed calls, with no repeats
        //   but this should be good enough for now, if the number of calls is sufficiently
        //   large.
        randomizeFlashCall();
    }

    if (flashCalls.length() != 0) {
        // if there are flash calls on the list, then Flash Calls are enabled.
        if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING && (currentSongIsPatter || currentSongIsUndefined)) { // FLASH calls enabled if Patter OR Unknown type
             // if playing, and Patter type
             // TODO: don't show any random calls until at least the end of the first N seconds
             setNowPlayingLabelWithColor(flashCalls[randCallIndex], true);

             flashCallsVisible = true;
         } else {
             // flash calls on the list, but not playing, or not patter
             if (flashCallsVisible) {
                 // if they were visible, they're not now
                 setNowPlayingLabelWithColor(currentSongTitle);

                 flashCallsVisible = false;
             }
         }
    } else {
        // no flash calls on the list
        if (flashCallsVisible) {
            // if they were visible, they're not now
            setNowPlayingLabelWithColor(currentSongTitle);

            flashCallsVisible = false;
        }
    }

    // FORCIBLY MOVE THE SLIDER ----------------------------------------
    if (forceSlider) {
        // force the sliders to reflect current position in the song ----------------
        SetSeekBarPositionWithoutValueChanged(ui->seekBarCuesheet, currentPos_i); // don't generate a ValueChanged event
        // SetSeekBarPositionWithoutValueChanged(ui->seekBar, currentPos_i);     // don't generate a ValueChanged event
        // qDebug() << "Info_Seekbar needs to be moved to:" << currentPos_i;
        ui->seekBar->setValue(currentPos_i);

        // and do auto-scroll -------------------
        int minScroll = ui->textBrowserCueSheet->verticalScrollBar()->minimum();
        int maxScroll = ui->textBrowserCueSheet->verticalScrollBar()->maximum();
        int maxSeekbar = ui->seekBar->maximum();  // NOTE: minSeekbar is always 0
        double fracSeekbar = static_cast<double>(currentPos_i)/static_cast<double>(maxSeekbar);
        double targetScroll = 1.08 * fracSeekbar * (maxScroll - minScroll) + minScroll;  // FIX: this is heuristic and not right yet

        if (cuesheetIsTwoColumnRendered) {
            // 2-column view (#1650): the two halves of the cuesheet are side by side, so
            //   scroll down the LEFT column during the first part of the song, then jump
            //   back to the top when singing crosses into the RIGHT column (a "page turn").
            //   NOTE: no 1.08 fudge factor here; that would make the page turn too early.
            double columnFrac = -1.0;

            if (cuesheetTotalSections > 0) {
                // section-structured cuesheet whose split is on a section header: the n
                //   64-beat sections span the time between the Intro and Outro markers, and
                //   column 2 starts at section k+1. Turn the page 2 seconds before that
                //   section starts, i.e. about halfway through the last sung line of column 1.
                double introSec = static_cast<double>(ui->seekBar->getIntroFrac()) * cBass->FileLength;
                double outroSec = static_cast<double>(ui->seekBar->getOutroFrac()) * cBass->FileLength;
                double k = static_cast<double>(cuesheetSectionsBeforeSplit);
                double n = static_cast<double>(cuesheetTotalSections);
                double crossoverSec = introSec + (k/n) * (outroSec - introSec) - 2.0;
                if (outroSec - introSec > 60.0 &&      // sanity check: the sections never fit in less than a minute
                    crossoverSec - introSec > 5.0) {   // and column 1 must take a meaningful amount of time
                    double t = static_cast<double>(currentPos_i);
                    columnFrac = (t < crossoverSec) ? (t - introSec)    / (crossoverSec - introSec)
                                                    : (t - crossoverSec) / (outroSec - crossoverSec);
                    columnFrac = qBound(0.0, columnFrac, 1.0);
                } // else: bogus intro/outro markers, fall through to the sung-line estimate
            }

            if (columnFrac < 0.0) {
                // non-canonical cuesheet: cuesheetTwoColumnCrossoverFrac = the fraction of the
                //   song at which singing crosses into column 2, estimated by counting sung
                //   lines (guaranteed to be in [0.1, 0.9], so no divide-by-zero)
                double F = qBound(0.0, fracSeekbar, 1.0);
                columnFrac = (F < cuesheetTwoColumnCrossoverFrac)
                                 ? F / cuesheetTwoColumnCrossoverFrac
                                 : (F - cuesheetTwoColumnCrossoverFrac) / (1.0 - cuesheetTwoColumnCrossoverFrac);
            }

            targetScroll = columnFrac * (maxScroll - minScroll) + minScroll;
        }

        // NOTE: only auto-scroll when the lyrics are LOCKED (if not locked, you're probably editing).
        //   AND you must be playing.  If you're not playing, we're not going to override the InfoBar position.
        if (effectiveAutoScroll() &&
                !ui->pushButtonEditLyrics->isChecked() &&
                cBass->currentStreamState() == BASS_ACTIVE_PLAYING &&
                !lyricsForDifferentSong) {
            // lyrics scrolling at the same time as the InfoBar
            ui->textBrowserCueSheet->verticalScrollBar()->setValue(static_cast<int>(targetScroll));
        }
    }
}

// --------------------------------1--------------------------------------
void MainWindow::getCurrentPointInStream(double *pos, double *len) {
    double position, length;

//    if (cBass->Stream_State == BASS_ACTIVE_PLAYING) {
    if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING) {
        // if we're playing, this is accurate to sub-second.
        cBass->StreamGetPosition(); // snapshot the current position
        position = cBass->Current_Position;
        length = cBass->FileLength;  // always use the value with maximum precision

    } else {
        // if we're NOT playing, this is accurate to the second.  (This should be fixed!)
        position = static_cast<double>(ui->seekBarCuesheet->value());
        length = ui->seekBarCuesheet->maximum();
    }

    // return values
    *pos = position;
    *len = length;
}

// --------------------------------1--------------------------------------
void MainWindow::on_seekBarCuesheet_valueChanged(int value)
{
    // qDebug() << "*** on_seekBarCuesheet_valueChanged" << value;
    cBass->StreamSetPosition(value);
    Info_Seekbar(false);
}

// ----------------------------------------------------------------------
void MainWindow::on_seekBar_sliderMoved(int value)
{
    // These must happen in this order.
    // qDebug() << "*** on seekBar sliderMoved" << value;
    cBass->StreamSetPosition(value);
    Info_Seekbar(false);
}

// ----------------------------------------------------------------------
void MainWindow::on_seekBar_valueChanged(int value)
{
    Q_UNUSED(value)
}

// ----------------------------------------------------------------------
void MainWindow::on_UIUpdateTimerTick(void)
{
    if (!mainWindowReady) {
        return;
    }

    // NOTE: mp3Results is written by processOneFile() on the thread pool, under this same lock.
    //   Reading it here on the main thread without taking the lock was a data race on a QMap.
    mp3ResultsLock.lock();
    int xx = mp3Results.size();
    mp3ResultsLock.unlock();

    int outOf = mp3FilenamesToProcess.size();
    if (xx < outOf) {
        // xx is how many are DONE, but the status bar counts the song we're WORKING ON, so that
        //   2 songs read "1/2" then "2/2" rather than "0/2" then "1/2" and out -- the old version
        //   never showed the last song at all, because reaching outOf takes the else branch below.
        ui->statusBar->showMessage(QString("Calculating section info: " + QString::number(xx + 1) + "/" + QString::number(outOf)));
    } else {
        int n = QThread::idealThreadCount();
        if (QThreadPool::globalInstance()->maxThreadCount() < QThread::idealThreadCount()) {
            ui->statusBar->showMessage("");
            // qDebug() << "back to " << n << " threads";
            QThreadPool::globalInstance()->setMaxThreadCount(n); // allow use of all threads again

            ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case we now have section info on the loaded song, only update ONCE
        }
    }

    // This is called once per second, to update the seekbar and associated dynamic text

//    qDebug() << "VERTICAL SCROLL VALUE: " << ui->textBrowserCueSheet->verticalScrollBar()->value();

    Info_Seekbar(true);
    
    // update the session coloring analog clock
    QTime time = QTime::currentTime();
    int theType = NONE;
//    qDebug() << "Stream_State:" << cBass->Stream_State; //FIX
//    if (cBass->Stream_State == BASS_ACTIVE_PLAYING) {
    uint32_t Stream_State = cBass->currentStreamState();
    
    // Update Now Playing info when state changes, and less frequently during playback  
    static uint32_t lastStreamState = 0;
    static int nowPlayingUpdateCounter = 0;
    
    bool stateChanged = (Stream_State != lastStreamState);
    lastStreamState = Stream_State;
    
    if (songLoaded && (Stream_State == BASS_ACTIVE_PLAYING || Stream_State == BASS_ACTIVE_PAUSED || Stream_State == BASS_ACTIVE_STOPPED)) {
        // Update immediately if state changed (play/pause/stop)
        if (stateChanged) {
            // printf("Stream state changed from %u to %u, updating Now Playing immediately\n", lastStreamState, Stream_State);
            updateNowPlayingMetadata();
            nowPlayingUpdateCounter = 0;
        }
        // Update periodically during playback for position updates (every 10 seconds)
        else if (Stream_State == BASS_ACTIVE_PLAYING) {
            nowPlayingUpdateCounter++;
            if (nowPlayingUpdateCounter >= 10) {
                // printf("Periodic Now Playing update during playback\n");
                updateNowPlayingMetadata();
                nowPlayingUpdateCounter = 0;
            }
        }
    }
    
    if (Stream_State == BASS_ACTIVE_PLAYING) {
        // if it's currently playing (checked once per second), then color this segment
        //   with the current segment type
        if (currentSongIsPatter || currentSongIsUndefined) { // undefined songs are treated as patter
            theType = PATTER;
        }
        else if (currentSongIsSinger) {
            theType = SINGING;
        }
        else if (currentSongIsVocal) {
            theType = SINGING_CALLED;
        }
        else if (currentSongIsExtra) {
            theType = XTRAS;
        }
        else {
            theType = NONE;
        }

        ui->theSVGClock->breakLengthAlarm = false;  // if playing, then we can't be in break
//    } else if (cBass->Stream_State == BASS_ACTIVE_PAUSED) {
    } else if (Stream_State == BASS_ACTIVE_PAUSED || Stream_State == BASS_ACTIVE_STOPPED) {  // TODO: Check to make sure it doesn't mess up X86.
        // if we paused due to FADE, for example...
        // FIX: this could be factored out, it's used twice.
        ui->playButton->setIcon(*playIcon);  // change PAUSE to PLAY
        // ui->actionPlay->setText("Play");
        // qDebug() << "updateTimerTick: " << currentSongTitle;
        setNowPlayingLabelWithColor(currentSongTitle);

#ifdef USE_JUCE
        // JUCE ---------
        // if (paramThresh) {
            // qDebug() << "THRESHOLD: " << paramThresh->getValue()
            //          << paramThresh->getCurrentValueAsText().toStdString();
        // }
#endif
    }

#ifndef DEBUGCLOCK
    ui->theSVGClock->setSegment(static_cast<unsigned int>(time.hour()),
                                static_cast<unsigned int>(time.minute()),
                                static_cast<unsigned int>(time.second()),
                                static_cast<unsigned int>(theType));  // always called once per second

#else
    ui->theSVGClock->setSegment(static_cast<unsigned int>(time.minute()),
                            static_cast<unsigned int>(time.second()),
                            0,
                            static_cast<unsigned int>(theType));  // always called once per second
#endif

    // ------------------------
    // Sounds associated with Tip and Break Timers (one-shots)
    newTimerState = ui->theSVGClock->currentTimerState;

    if ((newTimerState & THIRTYSECWARNING)&&!(oldTimerState & THIRTYSECWARNING)) {
        // one-shot transition to 30 second warning
        if (tipLength30secEnabled) {
            playSFX("thirty_second_warning");  // play this file (once), if warning enabled and we cross T-30 boundary
        }
    }

    if ((newTimerState & LONGTIPTIMEREXPIRED) && !(oldTimerState & LONGTIPTIMEREXPIRED)) {
        // one-shot transition to Long Tip
        //  2 => visual indicator only
        //  3 => long_tip sound
        //  4 => play "1.*.mp3", the first item in the user-provided soundfx list
        //  ...
        //  11 => play "8.*.mp3", the 8th item in the user-provided soundfx list
//        qDebug() << "tipLengthAlarmAction:" << tipLengthAlarmAction;
        switch (tipLengthAlarmAction) {
            case 2:
                break;  // visual indicator only
            case 3:
                playSFX("long_tip");
                break;
            default:
                playSFX(QString::number(tipLengthAlarmAction-3));
                break;
        }
    }

    if ((newTimerState & BREAKTIMEREXPIRED) && !(oldTimerState & BREAKTIMEREXPIRED)) {
        // one-shot transition to End of Break
        //  2 => visual indicator only
        //  3 => break_over sound
        //  4 => play "1.*.mp3", the first item in the user-provided soundfx list
        //  ...
        //  11 => play "8.*.mp3", the 8th item in the user-provided soundfx list
//        qDebug() << "breakLengthAlarmAction:" << tipLengthAlarmAction;
        switch (breakLengthAlarmAction) {
            case 2:
                break;
            case 3:
                playSFX("break_over");
                break;
            default:
                playSFX(QString::number(breakLengthAlarmAction-3));
                break;
        }
    }
    oldTimerState = newTimerState;

    // check for Audio Device changes, and set UI status bar, if there's a change
    if ((cBass->currentAudioDevice != lastAudioDeviceName)||(lastAudioDeviceName == "")) {
//        qDebug() << "NEW CURRENT AUDIO DEVICE: " << cBass->currentAudioDevice;
        lastAudioDeviceName = cBass->currentAudioDevice;
        microphoneStatusUpdate();  // now also updates the audioOutputDevice status
//        ui->statusBar->showMessage("Audio output: " + lastAudioDeviceName);
    }

    // figure out which club's event we are in, once per minute (issue #1721)
    {
        int currentMinuteInHour = time.minute();
        if ((currentMinuteInHour != lastMinuteInHour) || (lastSessionID < 0)) { // or cached sessionID is invalid
            // this code is executed once per minute, we're now in a new minute
            int clubID = kClubNone;
            int currentSessionID = songSettings.currentSessionIDByClubs(QDateTime::currentDateTime(), &clubID);   // the session named after the club whose event is on
            bool clubChanged = clubForAges.setAutomatic(clubID);   // also ends a choice from the Clubs menu
            if (currentSessionID != lastSessionID || clubChanged) {
                // only happens at event boundaries, so update the Age and Recent columns
                applyClubForAges();                    // Age and Recent come from this club's events (or Other)
                setCurrentSessionId(currentSessionID); // save it in songSettings: plays and taught-on dates are still recorded by session
                populateMenuSessionOptions(); // update the Clubs menu with whatever is checked now
                reloadSongAges();
                on_comboBoxCallListProgram_currentIndexChanged(ui->comboBoxCallListProgram->currentIndex());
                lastSessionID = currentSessionID;
                currentSongSecondsPlayed = 0; // reset the counter, because this is a new session
                currentSongSecondsPlayedRecorded = false; // not reported yet, because this is a new session
                microphoneStatusUpdate(); // the "Club: ..." in the status bar
            }
            lastMinuteInHour = currentMinuteInHour;
        }
    }

    if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING) {
            currentSongSecondsPlayed++;  // goes from 0 to Inf, but only increments if we're playing
            // qDebug() << "currentSongSecondsPlayed:" << currentSongSecondsPlayed;
    }

    if (!currentSongSecondsPlayedRecorded && (currentSongSecondsPlayed >= 1)) { // GEMA compliance is 15 seconds
        // using 1 second here so that the Recent column is always saved, if playback was >= 1 second
        if (!ui->actionDon_t_Save_Plays->isChecked())
        {
            // qDebug() << "actionDon_t_Save_Plays was NOT checked.";
            // marking song "played", because it's been 15 or more seconds of playback in this session
            // qDebug() << "Marking PLAYED:" << currentMP3filename << " in session" << lastSessionID;
            songSettings.markSongPlayed(currentMP3filename, currentMP3filenameWithPath);  // this call is session-aware
            currentSongSecondsPlayedRecorded = true; // not reported yet, because this is a new session

            // now update the songTable because we have now "played" the song
            int row = getSelectionRowForFilename(currentMP3filenameWithPath);
            if (row != -1)
            {
                // update songTable with Recent * and Age 0, because it's been played!
                ui->songTable->item(row, kAgeCol)->setText("0");
                ui->songTable->item(row, kAgeCol)->setTextAlignment(Qt::AlignCenter);

                ui->songTable->item(row, kRecentCol)->setText(ageToRecent("0"));
                ui->songTable->item(row, kRecentCol)->setTextAlignment(Qt::AlignCenter);

                pathsOfCalledSongs.insert(ui->songTable->item(row, kPathCol)->data(Qt::UserRole).toString());
                // ((SongTitleLabel *)(ui->songTable->cellWidget(row,kTitleCol)))->setSongUsed(true);

                // Last, because with sorting on this can move the row, and row is not used again.
                setDateLastPlayedCell(row, QDateTime::currentDateTime(),
                                      ui->songTable->item(row, kAgeCol)->foreground());  // issue #1783
            }
        }
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_vuMeterTimerTick(void)
{
    double currentVolumeSlider = ui->volumeSlider->value();
    int levelR      = cBass->StreamGetVuMeterR();        // do not reset peak detector
    int levelL_mono = cBass->StreamGetVuMeterL_mono();   // get AND reset peak detector
    
#ifdef USE_JUCE
    // Update FX button LED based on LoudMax parameters
    if (loudMaxPlugin != nullptr) {
        float thresh = loudMaxPlugin->getHostedParameter(0)->getValue(); // Thresh parameter
        float output = loudMaxPlugin->getHostedParameter(1)->getValue(); // Output parameter
        bool isActive = (thresh != 1.0f || output != 1.0f); // 1.0 = 0dB
        // qDebug() << "vu says:" << thresh << output;
        updateFXButtonLED(isActive);
    } else {
        updateFXButtonLED(false);
    }
#endif

    // levelL_mono = 32768.0; // DEBUG DEBUG DEBUG

    double levelL_monof = (currentVolumeSlider/100.0)*levelL_mono/32768.0;
    double levelRf      = (currentVolumeSlider/100.0)*levelR/32768.0;

    bool isMono = cBass->GetMono();

    // TODO: iff music is playing.
    QString currentTabName = ui->tabWidget->tabText(ui->tabWidget->currentIndex());
    if (currentTabName == "Music") {
        ui->vuMeter->levelChanged(levelL_monof, levelRf, isMono);  // 10X/sec, update the vuMeter
    }
}

void MainWindow::on_actionAutostart_playback_triggered()
{
    // Guard against accessing UI widgets during early startup/shutdown
    if (!ui || !ui->actionAutostart_playback) {
        return;
    }

    // the Autostart on Playback mode setting is persistent across restarts of the application
    prefsManager.Setautostartplayback(ui->actionAutostart_playback->isChecked());
}

// HELPER FUNCTIONS ----------------------
// The Old Light Mode sliders are gone, but we need to convert to/from their ranges for settings.
// EQ Knob range is 0 to 100
// EQ Slider range is -15 to +15

int KnobToSlider(int knobValue) {
    int equivalentSliderValue = round(-15 + 30 * (knobValue/100.0)); // rounded to nearest int
    return(equivalentSliderValue);
}

int SliderToKnob(int sliderValue) {
    int equivalentKnobValue = round((sliderValue + 15) * (100.0/30.0));
    return(equivalentKnobValue);
}

void MainWindow::on_actionFade_Out_triggered()
{
    cBass->FadeOutAndPause();
}

// DARK MODE CONTROLS ----------------------
void MainWindow::on_stopButton_clicked()
{
    ui->playButton->setIcon(*playIcon);  // change PAUSE to PLAY

    cBass->Stop();                 // Stop playback, rewind to the beginning
    cBass->StopAllSoundEffects();  // and, it also stops ALL sound effects

#ifdef USE_JUCE
    if (loudMaxPlugin != nullptr) {
        // qDebug() << "Clearing LoudMax's buffers...";
        loudMaxPlugin->reset();  // clear out the LoudMax audio buffers
    }
#endif

    setNowPlayingLabelWithColor(currentSongTitle);
    
    // Update Now Playing info for remote control  
    updateNowPlayingMetadata();

    ui->seekBarCuesheet->setValue(0);
        ui->seekBar->setValue(0);

    int cindex = ui->tabWidget->currentIndex();  // get index of tab, so we can see which it is
    bool tabIsSD = (ui->tabWidget->tabText(cindex) == "SD");

     // if it's the SD tab, do NOT change focus to songTable, leave it in the Current Sequence pane
    if (!tabIsSD) {
        ui->songTable->setFocus();
    } else {
        qDebug() << "stopButtonClicked: Tab was SD, so NOT changing focus to songTable";
    }
}


void MainWindow::on_playButton_clicked()
{
    PerfTimer t("MainWindow::on_playButtonClicked", __LINE__);
    t.start(__LINE__);

    if (!songLoaded) {
        return;  // if there is no song loaded, no point in toggling anything.
    }

    int cindex = ui->tabWidget->currentIndex();  // get index of tab, so we can see which it is
    bool tabIsSD = (ui->tabWidget->tabText(cindex) == "SD");

    uint32_t Stream_State = cBass->currentStreamState();
    if (Stream_State != BASS_ACTIVE_PLAYING) {
        cBass->Play();  // currently stopped or paused or stalled, so try to start playing

        on_UIUpdateTimerTick();  // do an update, so we pick up clock coloring quicker

        // randomize the Flash Call, if PLAY (but not PAUSE) is pressed
        randomizeFlashCall();

        if (firstTimeSongIsPlayed)
        {
            PerfTimer t("MainWindow::on_playButtonClicked firstTimeSongIsPlayed", __LINE__);
            t.start(__LINE__);

            firstTimeSongIsPlayed = false;
            saveCurrentSongSettings();
            if (!ui->actionDon_t_Save_Plays->isChecked()) {
                ui->songTable->setSortingEnabled(false);

                int row;
                row = getSelectionRowForFilename(currentMP3filenameWithPath);

                if (row != -1)
                {
                        ui->songTable->item(row, kAgeCol)->setText("0");
                        ui->songTable->item(row, kAgeCol)->setTextAlignment(Qt::AlignCenter);

                        ui->songTable->item(row, kRecentCol)->setText(ageToRecent("0"));
                        ui->songTable->item(row, kRecentCol)->setTextAlignment(Qt::AlignCenter);

                        setDateLastPlayedCell(row, QDateTime::currentDateTime(),
                                              ui->songTable->item(row, kAgeCol)->foreground());  // issue #1783
                }

                ui->songTable->setSortingEnabled(true);
            }

            // qDebug() << "on_playButton_clicked(): " << switchToLyricsOnPlay << songTypeNamesForSinging << currentSongTypeName;

            // The setting is "Switch to Cuesheet tab on first play (when a cuesheet is available)",
            //   so switch when a cuesheet is actually available, embedded lyrics included.  This
            //   used to test the song's CATEGORY instead (singing call or vocal), so a song in any
            //   other folder never switched no matter what was in the dropdown -- the parenthetical
            //   in the setting's own label had never been true (issue #1740).
            //
            // ...but NOT for a cuesheet that came from the "peek".  Load a patter and the Cuesheet
            //   tab holds the cuesheet of the singing call that comes NEXT in the playlist, which
            //   is not what the caller asked to play, so first play stays put.  Reading ahead to
            //   the next singer is a deliberate act: that is what CMD-N is for.
            //
            // ...and NEVER for patter, even one with entries of its own: patter has no cuesheets, and
            //   its USLT "lyrics" frame can hold something else entirely, like the Suno AI prompt that
            //   generated the track (issue #1808).  Those entries stay in the dropdown, after the peek.
            if (switchToLyricsOnPlay && hasLyrics && !cuesheetIsPeekedFromNextSong && !currentSongIsPatter)
            {
                ui->tabWidget->setCurrentIndex(lyricsTabNumber);
            }
        }

        // If we just started playing, clear focus from all widgets
        if (QApplication::focusWidget() != nullptr) {
            oldFocusWidget = QApplication::focusWidget();

            if (!tabIsSD) {
//                qDebug() << "playButtonClicked: Tab was NOT SD, so clearing focus from existing widget";
                QApplication::focusWidget()->clearFocus();  // we don't want to continue editing the search fields after a STOP
                                                            //  or it will eat our keyboard shortcuts (like P, J, K, period, etc.)
            } else {
//                qDebug() << "playButtonClicked: Tab was SD, so NOT clearing focus from existing widget";
            }
        }
        ui->playButton->setIcon(*pauseIcon);  // change PLAY to PAUSE
        ui->actionPlay->setText("Pause");
        
        // Update Now Playing info for remote control  
        updateNowPlayingMetadata();


        // if it's the SD tab, do NOT change focus to songTable, leave it in the Current Sequence pane
        if (!tabIsSD) {
//            qDebug() << "playButtonClicked: Tab was NOT SD, so changing focus to songTable";
            ui->songTable->setFocus();
        } else {
//            qDebug() << "playButtonClicked: Tab was SD, so NOT changing focus to songTable";
        }

    }
    else {
        // TODO: we might want to restore focus here....
        // currently playing, so pause playback
        cBass->Pause();
        ui->playButton->setIcon(*playIcon);  // change PAUSE to PLAY
        ui->actionPlay->setText("Play");
        // qDebug() << "on_play" << currentSongTitle;
        setNowPlayingLabelWithColor(currentSongTitle);

        // Update Now Playing info for remote control  
        updateNowPlayingMetadata();

        // restore focus
        if (oldFocusWidget != nullptr  && !tabIsSD) { // only set focus back on pause when tab is NOT SD
            oldFocusWidget->setFocus();
        }

    }

}


void MainWindow::on_trebleKnob_valueChanged(int value)
{
    // FOR NOW: the range of the knob is alway 0 - 100
    //  we translate to -15 to 15 for the regular slider

    int translatedValue = round(-15 + 30 * (value/100.0)); // rounded to nearest int

    cBass->SetEq(2, static_cast<double>(translatedValue));
    saveCurrentSongSettings();
}

void MainWindow::on_midKnob_valueChanged(int value)
{
    // FOR NOW: the range of the knob is alway 0 - 100
    //  we translate to -15 to 15 for the regular slider
    int translatedValue = round(-15 + 30 * (value/100.0)); // rounded to nearest int

    cBass->SetEq(1, static_cast<double>(translatedValue));
    saveCurrentSongSettings();
}

void MainWindow::on_bassKnob_valueChanged(int value)
{
    // FOR NOW: the range of the knob is alway 0 - 100
    //  we translate to -15 to 15 for the regular slider
    int translatedValue = round(-15 + 30 * (value/100.0)); // rounded to nearest int

    cBass->SetEq(0, static_cast<double>(translatedValue));
    saveCurrentSongSettings();
}


void MainWindow::on_actionNormalize_Track_Audio_toggled(bool checked)
{
    if (checked) {
        ui->actionNormalize_Track_Audio->setChecked(true);
        cBass->SetNormalizeTrackAudio(true);
        ui->seekBar->setWholeTrackPeak(cBass->GetWholeTrackPeak()); // scale the waveform
    }
    else {
        ui->actionNormalize_Track_Audio->setChecked(false);
        cBass->SetNormalizeTrackAudio(false);
        ui->seekBar->setWholeTrackPeak(1.0); // disables waveform scaling
    }

    // the Normalize Track Audio setting is persistent across restarts of the application
    prefsManager.SetnormalizeTrackAudio(ui->actionNormalize_Track_Audio->isChecked());

    if (cBass->GetWholeTrackPeak() != 1.0) {
        ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call
    }
}

void MainWindow::on_actionMove_on_to_Next_Song_triggered()
{
    // qDebug() << "on_actionMove_on_to_Next_Song_triggered";

    // if (currentSongPlaylistTable == ui->playlist1Table) {
    //     qDebug() << "Loaded Playlist 1 from row " << currentSongPlaylistRow;
    // } else if (currentSongPlaylistTable == ui->playlist2Table) {
    //     qDebug() << "Loaded Playlist 2 from row " << currentSongPlaylistRow;
    // } else if (currentSongPlaylistTable == ui->playlist3Table) {
    //     qDebug() << "Loaded Playlist 3 from row " << currentSongPlaylistRow;
    // } else {
    //     qDebug() << "Playlist UNKNOWN, row " << currentSongPlaylistRow;
    // }

    if (currentSongPlaylistTable != nullptr) {
        int nextRow = currentSongPlaylistRow + 1;
        if (nextRow < currentSongPlaylistTable->rowCount()) {
            // count is say 5, row nums are 0 - 4
            // qDebug() << "going to row " << nextRow;
            handlePlaylistDoubleClick(currentSongPlaylistTable->item(currentSongPlaylistRow+1,0));
            currentSongPlaylistTable->clearSelection();   // deselect this one
            currentSongPlaylistTable->selectRow(nextRow); // and select the next one
            currentSongPlaylistRow = nextRow;
        }
    }
}

void MainWindow::on_actionReset_Patter_Timer_triggered()
{
    on_warningLabel_clicked();
}
