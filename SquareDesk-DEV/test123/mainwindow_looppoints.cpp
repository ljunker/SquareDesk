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

// MainWindow: loop points -- intro/outro (loop start/end) times, the loop buttons,
//   test loop, snapping to beats/measures, and the loop alignment indicators.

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

#include "songtempo.h"

using namespace std;



// ----------------------------------------------------------------------
void MainWindow::on_loopButton_toggled(bool checked)
{
    Q_UNUSED(checked)
    if (checked) {
        ui->actionLoop->setChecked(true);

        // Block signals to prevent recursive calls
        ui->loopToggleButton->blockSignals(true);
        ui->loopToggleButton->setChecked(true);
        ui->loopToggleButton->blockSignals(false);

        ui->seekBarCuesheet->SetLoop(true);
        ui->seekBar->setLoop(true);

        double songLength = cBass->FileLength;
        cBass->SetLoop(songLength * static_cast<double>(ui->seekBar->getOutroFrac()),
                      songLength * static_cast<double>(ui->seekBar->getIntroFrac()));

    }
    else {
        ui->actionLoop->setChecked(false);

        // Block signals to prevent recursive calls
        ui->loopToggleButton->blockSignals(true);
        ui->loopToggleButton->setChecked(false);
        ui->loopToggleButton->blockSignals(false);

        ui->seekBarCuesheet->SetLoop(false);
        ui->seekBar->setLoop(false);

        cBass->ClearLoop();
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_loopToggleButton_toggled(bool checked)
{
    // Update the action state to stay in sync
    ui->actionLoop->setChecked(checked);

    // Directly implement loop logic (button state is already correct from the click)
    if (checked) {
        ui->seekBarCuesheet->SetLoop(true);
        ui->seekBar->setLoop(true);

        double songLength = cBass->FileLength;
        cBass->SetLoop(songLength * static_cast<double>(ui->seekBar->getOutroFrac()),
                      songLength * static_cast<double>(ui->seekBar->getIntroFrac()));
    }
    else {
        ui->seekBarCuesheet->SetLoop(false);
        ui->seekBar->setLoop(false);

        cBass->ClearLoop();
    }
}

// --------------------------------1--------------------------------------


double timeToDouble(const QString &str, bool *ok)
{
    double t = -1;
    static QRegularExpression regex = QRegularExpression("((\\d+)\\:)?(\\d+(\\.\\d+)?)");
    QRegularExpressionMatch match = regex.match(str);
    if (match.hasMatch())
    {
        t = match.captured(3).toDouble(ok);
        if (*ok)
        {
            if (match.captured(2).length())
            {
                t += 60 * match.captured(2).toDouble(ok);
            }
        }
    }
//    qDebug() << "timeToDouble: " << str << ", out: " << t;
    return t;
}

// --------------------------------1--------------------------------------
void MainWindow::on_pushButtonSetIntroTime_clicked()
{
    double position, length;
    getCurrentPointInStream(&position, &length);
//    qDebug() << "MainWindow::on_pushButtonSetIntroTime_clicked: " << position << length;

    QTime currentOutroTime = ui->dateTimeEditOutroTime->time();
    double currentOutroTimeSec = 60.0*currentOutroTime.minute() + currentOutroTime.second() + currentOutroTime.msec()/1000.0;
    position = fmax(0.0, fmin(position, static_cast<int>(currentOutroTimeSec)-6) );

    // snap to nothing/bar/beat, depending on current snap setting --------
    unsigned char granularity = GRANULARITY_NONE;
    if (ui->actionNearest_Beat->isChecked()) {
        granularity = GRANULARITY_BEAT;
    } else if (ui->actionNearest_Measure->isChecked()) {
        granularity = GRANULARITY_MEASURE;
    }

    position = cBass->snapToClosest(position, granularity);

    if (position < 0) {
        qDebug() << "***** on_pushButtonSetIntroTime_clicked: snap failed, turning off snapping!";
        // ui->actionDisabled->setChecked(true); // turn off snapping
        position *= -1; // and make it positive
    }

    // set in ms
    ui->dateTimeEditIntroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position+0.5))); // milliseconds
    ui->startLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position+0.5))); // milliseconds
    // set in fractional form
    double frac = position/length;
    ui->seekBarCuesheet->SetIntro(frac);  // after the events are done, do this.

    ui->seekBar->setIntro(frac);
    ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call

    on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)

    Qt::KeyboardModifiers modifiers = QGuiApplication::keyboardModifiers();

    if (modifiers & Qt::ShiftModifier) {
        // SHIFT-[ also sets the end point of the loop to:
        //   singer: position + 7 * 64 beats = 448 beats later

        // bool isSingingCall = songTypeNamesForSinging.contains(currentSongType) ||
        //                      songTypeNamesForCalled.contains(currentSongType);

        bool isSingingCall = currentSongIsSinger || currentSongIsVocal;

        // qDebug() << "on_pushButtonSetIntroTime_clicked(): isSingingCall = " << isSingingCall;

        if (!isSingingCall) {
            qDebug() << "***** INFO: We have not implemented SHIFT-[ for Patter yet.";
            return;  // we're done here.
        }

        double outroPosition;
        outroPosition = cBass->snapToClosest(position + (7 * 64 * (60.0/baseBPM)), granularity); // Always 7 sections of 64 beats in a singer
                                                                                                 //  If it's a weird singer that's different, don't use this feature.

        if (outroPosition < 0) {
            qDebug() << "***** setting outroPosition: snap failed, turning off snapping!";
            outroPosition *= -1; // and make it positive
        }

        // qDebug() << "SETTING THE OUTRO POSITION BECAUSE THIS IS A SINGING CALL! " << baseBPM << outroPosition;

        // set in ms
        ui->dateTimeEditOutroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*outroPosition+0.5))); // milliseconds
        ui->endLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*outroPosition+0.5))); // milliseconds
        // set in fractional form
        double frac = outroPosition/length;
        ui->seekBarCuesheet->SetOutro(frac);  // after the events are done, do this.

        // qDebug() << "pushButtonSetIntro:" << frac;
        ui->seekBar->setOutro(frac);
        ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call

        on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)
    }
}

// --------------------------------1--------------------------------------
void MainWindow::on_pushButtonSetOutroTime_clicked()
{
    double position, length;
    getCurrentPointInStream(&position, &length);
//    qDebug() << "MainWindow::on_pushButtonSetOutroTime_clicked: " << position << length;

    QTime currentIntroTime = ui->dateTimeEditIntroTime->time();
    double currentIntroTimeSec = 60.0*currentIntroTime.minute() + currentIntroTime.second() + currentIntroTime.msec()/1000.0;
    position = fmin(length, fmax(position, static_cast<int>(currentIntroTimeSec)+6) );

    // snap to nothing/bar/beat, depending on current snap setting --------
    //   this call dups that of setIntroTimeClicked above, in case we need to snap in and out points separately
    //   so I am intentionally NOT putting this into getCurrentPointInStream() right now...
    unsigned char granularity = GRANULARITY_NONE;
    if (ui->actionNearest_Beat->isChecked()) {
        granularity = GRANULARITY_BEAT;
    } else if (ui->actionNearest_Measure->isChecked()) {
        granularity = GRANULARITY_MEASURE;
    }

    position = cBass->snapToClosest(position, granularity);

    if (position < 0) {
//        qDebug() << "on_pushButtonSetOutroTime_clicked: snap failed, turning off snapping!";
        ui->actionDisabled->setChecked(true); // turn off snapping
        position *= -1; // and make it positive
    }

    // set in ms
    ui->dateTimeEditOutroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position+0.5))); // milliseconds
    ui->endLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position+0.5))); // milliseconds
    // set in fractional form
    double frac = position/length;
    ui->seekBarCuesheet->SetOutro(frac);  // after the events are done, do this.

    // qDebug() << "pushButtonSetOutro:" << frac;
    ui->seekBar->setOutro(frac);
    ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call

    on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)
}

// ----------------------------------------------------------------------
void MainWindow::on_actionLoop_triggered()
{
    on_loopButton_toggled(ui->actionLoop->isChecked());
}


void MainWindow::on_actionTest_Loop_triggered()
{

    if (!songLoaded) {
        return;  // if there is no song loaded, no point in doing anything.
    }

    cBass->Stop();  // always pause playback

    // If we clicked on Test Loop, we want to make sure that looping is enabled.
    //  Doesn't really make sense otherwise, right?
    on_loopButton_toggled(true);

    double songLength = cBass->FileLength;
    double outro = ui->seekBar->getOutroFrac(); // 0.0 - 1.0

    double startPosition_sec = fmax(0.0, songLength*outro - 5.0);

    cBass->StreamSetPosition(startPosition_sec);
    Info_Seekbar(false);  // update just the text

//    on_playButton_clicked();  // play, starting 5 seconds before the loop

    cBass->Play();  // currently paused, so start playing at new location
}

void MainWindow::on_dateTimeEditIntroTime_timeChanged(const QTime &time)
{
//    qDebug() << "on_dateTimeEditIntroTime_timeChanged: " << time;

    double position_sec = 60*time.minute() + time.second() + time.msec()/1000.0;
    double length = cBass->FileLength;
//    double t_ms = position_ms/length;

//    ui->seekBarCuesheet->SetIntro((float)t_ms/1000.0);

//    on_loopButton_toggled(ui->actionLoop->isChecked()); // call this, so that cBass is told what the loop points are (or they are cleared)

    QTime currentOutroTime = ui->dateTimeEditOutroTime->time();
    double currentOutroTimeSec = 60.0*currentOutroTime.minute() + currentOutroTime.second() + currentOutroTime.msec()/1000.0;
    position_sec = fmax(0.0, fmin(position_sec, static_cast<int>(currentOutroTimeSec)-6) );

    // set in ms
//    qDebug() << "dateTimeEditIntro changed: " << currentOutroTimeSec << "," << position_sec;
    ui->dateTimeEditIntroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position_sec+0.5))); // milliseconds NOTE: THIS ONE MUST BE FIRST
    ui->startLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position_sec+0.5))); // milliseconds NOTE: THIS ONE MUST BE SECOND

    // set in fractional form
    double frac = position_sec/length;
    ui->seekBarCuesheet->SetIntro(frac);  // after the events are done, do this.
    ui->seekBar->setIntro(frac);
    on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)
    saveCurrentSongSettings();
    if (!loadingSong) {
        snapDefaultLoopPointsToBars = false;  // #1604: user changed a loop point, so a pending snap-to-bars must not override it
    }
    updateLoopAlignmentIndicators();  // #1604
}

void MainWindow::on_dateTimeEditOutroTime_timeChanged(const QTime &time)
{
//    qDebug() << "on_dateTimeEditOutroTime_timeChanged: " << time;

    double position_sec = 60*time.minute() + time.second() + time.msec()/1000.0;
    double length = cBass->FileLength;
//    double t_ms = position_ms/length;

//    ui->seekBarCuesheet->SetOutro((float)t_ms/1000.0);

//    on_loopButton_toggled(ui->actionLoop->isChecked()); // call this, so that cBass is told what the loop points are (or they are cleared)

    QTime currentIntroTime = ui->dateTimeEditIntroTime->time();
    double currentIntroTimeSec = 60.0*currentIntroTime.minute() + currentIntroTime.second() + currentIntroTime.msec()/1000.0;
    position_sec = fmin(length, fmax(position_sec, static_cast<int>(currentIntroTimeSec)+6) );

    // set in ms
//    qDebug() << "dateTimeEditOutro changed: " << currentIntroTimeSec << "," << position_sec << time << length;
    ui->dateTimeEditOutroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position_sec+0.5))); // milliseconds NOTE: THIS ONE MUST BE FIRST
    ui->endLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position_sec+0.5))); // milliseconds NOTE: THIS ONE MUST BE SECOND

    // set in fractional form
    double frac = position_sec/length;
    // qDebug() << "dateTimeEditOutro:" << frac;
    ui->seekBarCuesheet->SetOutro(frac);  // after the events are done, do this.

    ui->seekBar->setOutro(frac);

    on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)
    saveCurrentSongSettings();
    if (!loadingSong) {
        snapDefaultLoopPointsToBars = false;  // #1604: user changed a loop point, so a pending snap-to-bars must not override it
    }
    updateLoopAlignmentIndicators();  // #1604
}

// #1604: Loop alignment indicators ----------------------------------
//   Classify a single loop point:
//     ID3ALIGNEDCOLOR:  exactly matches (at ms resolution) the producer's LOOPSTART/LOOPLENGTH ID3v2 tags
//     BARALIGNEDCOLOR:  within LOOPALIGNMENTTOLERANCE_SEC of a detected bar (beat 1 of a measure)
//     BEATALIGNEDCOLOR: within LOOPALIGNMENTTOLERANCE_SEC of a detected beat
//     UNALIGNEDCOLOR:   none of the above
//   If beat detection results aren't available (yet), we default to BARALIGNEDCOLOR; the brackets
//   will be recolored when the beatMapReady signal fires.
QColor MainWindow::colorForLoopPoint(double time_sec) {
    if (currentSongHasID3Loop) {
        // loop times are stored at millisecond resolution (QTime), so "exact match" means within 1 ms
        if (fabs(time_sec - id3LoopStart_sec) <= 0.001 || fabs(time_sec - id3LoopEnd_sec) <= 0.001) {
            return(QColor(ID3ALIGNEDCOLOR));
        }
    }
    if (cBass->isAlignedToBar(time_sec, LOOPALIGNMENTTOLERANCE_SEC)) {
        return(QColor(BARALIGNEDCOLOR));
    }
    if (cBass->isAlignedToBeat(time_sec, LOOPALIGNMENTTOLERANCE_SEC)) {
        return(QColor(BEATALIGNEDCOLOR));
    }
    if (!cBass->hasBeatMap()) {
        return(QColor(BARALIGNEDCOLOR));  // don't know yet, so show the default color
    }
    return(QColor(UNALIGNEDCOLOR));
}

void MainWindow::updateLoopAlignmentIndicators() {
    if (cBass->FileLength <= 0.0 || loadingSong) {
        return;  // no song fully loaded yet; secondHalfOfLoad will call us at the right time
    }

    QTime iTime = ui->dateTimeEditIntroTime->time();
    QTime oTime = ui->dateTimeEditOutroTime->time();
    double intro_sec = 60.0*iTime.minute() + iTime.second() + iTime.msec()/1000.0;
    double outro_sec = 60.0*oTime.minute() + oTime.second() + oTime.msec()/1000.0;

    // #1604: first-time load of a patter song, and beat/bar detection results just arrived:
    //   the default guess is often way off, so snap both loop points to the nearest bar.
    //   They might still be wrong, but they'll be closer to right than before.
    if (snapDefaultLoopPointsToBars && cBass->hasBeatMap()) {
        snapDefaultLoopPointsToBars = false;  // one-shot
        double snappedIntro_sec = cBass->snapToClosest(intro_sec, GRANULARITY_MEASURE);
        double snappedOutro_sec = cBass->snapToClosest(outro_sec, GRANULARITY_MEASURE);
        if (snappedIntro_sec >= 0.0 && snappedOutro_sec > snappedIntro_sec) {
            // setting the time fields triggers the timeChanged handlers, which update both seekbars,
            //   save the settings, and call us again (flag is already cleared, so no infinite loop)
            ui->dateTimeEditIntroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*snappedIntro_sec+0.5)));
            ui->dateTimeEditOutroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*snappedOutro_sec+0.5)));
            return;
        }
    }

    // NOTE: each bracket is classified independently, so they can have different colors
    QColor introColor = colorForLoopPoint(intro_sec);
    QColor outroColor = colorForLoopPoint(outro_sec);

    ui->seekBarCuesheet->SetIntroColor(introColor);
    ui->seekBarCuesheet->SetOutroColor(outroColor);
    ui->seekBar->setIntroColor(introColor);
    ui->seekBar->setOutroColor(outroColor);
}

void MainWindow::on_pushButtonTestLoop_clicked()
{
    on_actionTest_Loop_triggered();
}


void MainWindow::handleDurationBPM() {
//    qDebug() << "***** handleDurationBPM()";
    int length_sec = static_cast<int>(cBass->FileLength);
    int songBPM = static_cast<int>(round(cBass->Stream_BPM));  // MiniBPM's idea of the BPM
//    qDebug() << "***** handleDurationBPM(): " << songBPM;

    // The units, range and default come from tempoRangeForSong(), which Audition also uses (issue #1817).
    //   An ID3 TBPM tag, if there is one, overrides the MiniBPM auto-detect of BPM.
    double songBPM_ID3 = getID3BPM(currentMP3filenameWithPath);  // returns 0.0, if not found or not understandable
    SongTempoRange tempoRange = tempoRangeForSong(songBPM, songBPM_ID3, currentSongCategoryName);

    baseBPM = tempoRange.baseBPM;  // remember the base-level BPM of this song, for when the Tempo slider changes later

    // Switching the tempo slider over to this song is ONE change of three things that have to
    //   agree: the mode flag (tempoIsBPM), the range, and the value.  They cannot be changed
    //   atomically, because setMinimum()/setMaximum() emit valueChanged() whenever they clamp
    //   what the slider is currently holding -- and what it is holding right now is the PREVIOUS
    //   song's tempo, in the previous song's units.
    //
    // Anything that ran on those intermediate emissions would see this song's mode flag paired
    //   with the last song's number.  on_tempoSlider_valueChanged() is one of those things,
    //   and it calls saveCurrentSongSettings(), which stores tempo together with
    //   tempoIsPercent = !tempoIsBPM.  Store that pair once with the units wrong and every later
    //   load of the song reads a value in the wrong units (issue #1757).
    //
    // So: block the slider's signals, settle mode + range + value, then emit once, deliberately.
    const bool sliderWasBlocked = ui->tempoSlider->blockSignals(true);

    tempoIsBPM = tempoRange.tempoIsBPM;
    int newTempoMinimum = tempoRange.minimum;
    int newTempoMaximum = tempoRange.maximum;
    int newTempoValue   = tempoRange.defaultValue;

    // Range first, then value: setValue() clamps to the range, so setting the value against the
    //   PREVIOUS song's range would silently pin it to that range's nearest end.  setRange()
    //   rather than setMinimum()+setMaximum(), because the latter pair passes through a moment
    //   where the new minimum is above the old maximum and Qt drags the maximum along with it.
    ui->tempoSlider->setRange(newTempoMinimum, newTempoMaximum);
    ui->tempoSlider->setValue(newTempoValue);
    ui->tempoSlider->setDefaultValue(newTempoValue);  // when double-clicked, goes here

    ui->tempoSlider->blockSignals(sliderWasBlocked);

    // Mode, range and value now agree, so it is safe to let everyone hear about it.  This is
    //   emitted unconditionally rather than relying on setValue() above, because setValue() stays
    //   silent when the number happens to be unchanged -- which is how a second song with the
    //   same BPM as the first used to leave the tempo label and the song table's tempo column
    //   showing the previous song's values.
    emit ui->tempoSlider->valueChanged(newTempoValue);

    // NOTE: we need to set the bounds BEFORE we set the actual positions
//    qDebug() << "MainWindow::handleDurationBPM: length_sec = " << length_sec;
    ui->dateTimeEditIntroTime->setTimeRange(QTime(0,0,0,0), QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*length_sec+0.5)));
    ui->dateTimeEditOutroTime->setTimeRange(QTime(0,0,0,0), QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*length_sec+0.5)));

    bool isSinger = currentSongIsSinger || currentSongIsVocal;

    if (darkmode) {
        ui->startLoopTime->setTimeRange(QTime(0,0,0,0), QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*length_sec+0.5)));
        ui->endLoopTime->setTimeRange(QTime(0,0,0,0), QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*length_sec+0.5)));
        ui->seekBar->setSingingCall(currentSongIsSinger || currentSongIsVocal);
    }

    ui->seekBarCuesheet->SetSingingCall(isSinger); // if singing call, color the seek bar

    if (currentSongIsPatter || currentSongIsUndefined) {
        on_loopButton_toggled(currentSongIsPatter); // default is to ENABLE LOOPING if type is patter (but defaults to OFF if Undefined type)
        ui->pushButtonSetIntroTime->setText("Start Loop");
        ui->pushButtonSetOutroTime->setText("End Loop");
        ui->pushButtonTestLoop->setHidden(false);
        if (darkmode) {
            ui->testLoopButton->setHidden(false);
        }
        // analogClock->setSingingCallSection("");
        ui->theSVGClock->setSingingCallSection("");
    } else {
        // Either it's a SINGER, VOCAL (also a type of SINGER), or XTRA
        on_loopButton_toggled(false); // default is to loop, if type is patter
        ui->pushButtonSetIntroTime->setText("In");
        ui->pushButtonSetOutroTime->setText("Out");
    }

}


// SNAP actions (mutually exclusive) ---------------------
void MainWindow::on_actionDisabled_triggered()
{
    prefsManager.Setsnap("disabled");
}

void MainWindow::on_actionNearest_Beat_triggered()
{
    prefsManager.Setsnap("beat");
    if (songLoaded) {
        // if a song is loaded, and we're just switching to BEAT detect ON,
        //   initiate a VAMP beat detection in the background (it'll be done after 2 sec)
        double maybeError = cBass->snapToClosest(0.1, GRANULARITY_BEAT);  // intentionally 0.1, so that -0.1 is error flag
        if (maybeError < 0.0) {
           // error! vamp didn't work
//           qDebug() << "on_actionNearest_Beat_triggered: snap didn't work, disabling snapping.";
           ui->actionDisabled->setChecked(true);
        }
    }
}

void MainWindow::on_actionNearest_Measure_triggered()
{
    prefsManager.Setsnap("measure");
    if (songLoaded) {
        // if a song is loaded, and we're just switching to BEAT detect ON,
        //   initiate a VAMP beat detection in the background (it'll be done after 2 sec)
        double maybeError = cBass->snapToClosest(0.1, GRANULARITY_MEASURE);  // intentionally 0.1, so that -0.1 is error flag
        if (maybeError < 0.0) {
           // error! vamp didn't work
//           qDebug() << "on_actionNearest_Beat_triggered: snap didn't work, disabling snapping.";
           ui->actionDisabled->setChecked(true);
        }
    }
}


void MainWindow::on_startLoopButton_clicked()
{
    on_pushButtonSetIntroTime_clicked();
}


void MainWindow::on_endLoopButton_clicked()
{
    on_pushButtonSetOutroTime_clicked();
}


void MainWindow::on_testLoopButton_clicked()
{
    on_pushButtonTestLoop_clicked();
}

void MainWindow::on_startLoopTime_timeChanged(const QTime &time)
{
    QTime otherTime = (const QTime)(ui->dateTimeEditIntroTime->time());
    qint64 dTime_ms = abs(otherTime.msecsTo(time));

    // bool isSingingCall = songTypeNamesForSinging.contains(currentSongType) ||
    //                      songTypeNamesForCalled.contains(currentSongType);

    bool isSingingCall = currentSongIsSinger || currentSongIsVocal;

    if (dTime_ms != 0) {
        on_dateTimeEditIntroTime_timeChanged(time); // just call over there to set the times on both
    }

    if (isSingingCall && !loadingSong) {
        ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call
    }
}

void MainWindow::on_endLoopTime_timeChanged(const QTime &time)
{
    QTime otherTime = (const QTime)(ui->dateTimeEditOutroTime->time());
    qint64 dTime_ms = abs(otherTime.msecsTo(time));

    // bool isSingingCall = songTypeNamesForSinging.contains(currentSongType) ||
    //                      songTypeNamesForCalled.contains(currentSongType);

    bool isSingingCall = currentSongIsSinger || currentSongIsVocal;

    if (dTime_ms != 0) {
        on_dateTimeEditOutroTime_timeChanged(time); // just call over there to set the times on both
    }

    if (isSingingCall && !loadingSong) {
        ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call
    }
}
