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

// MainWindow: auditioning songs (preview playback), and the vamp check.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QCoreApplication>
#include <QProcess>
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "songlistmodel.h"

#include "songtempo.h"

using namespace std;



void MainWindow::auditionSetStartMs(QString auditionSongFilePath) {
    // now get Loop Point (patter) or Figure 1 Start Point (singer)
    SongSetting settings;
    double intro = 0.0;
    double songLen_sec = 0.0;
    double songBPM = 125.0;

    auditionStartHere_ms = 0; // always start at the beginning, unless there's an intro/loop point set

    if (songSettings.loadSettings(auditionSongFilePath, settings)) {
        if (settings.isSetIntroPos()) {
            intro = settings.getIntroPos();
        }

        if (settings.isSetSongLength()) {
            songLen_sec = settings.getSongLength();
        }

        // note: tempo is what it's currently set to, NOT what is the base tempo of the file
        // if (settings.isSetTempo()) {
        //     if (settings.isSetTempoIsPercent()) {
        //         songBPM = 125.0;
        //     } else {
        //         songBPM = settings.getTempo();
        //     }
        // }

        songBPM = 125.0; // we're gonna assume that the base tempo is approx 125 for all songs.
                         //   it's OK if this is not precisely correct.

        double oneMeasure_ms = 4.5 * (60.0/songBPM) * 1000.0; // approx. to get idea of lead-up to start point

        // NOTE: depending on exactly which beat was selected by bar/beat detection to be beat 1
        //  of a measure, and the ACTUAL BPM of the song (which might not be 125),
        //  the user might hear 4, 5, or even 6 beats before the start of the measure.  I think
        //  this is acceptable.  Note that when bar detection is one beat off, it's one beat off
        //  on both ends, so the loop still sounds seamless.

        if (intro >= 0.0 && intro <= 1.0 && songLen_sec > 1.0) {
            // if everything looks valid, change the start playback point
            auditionStartHere_ms = (qint64)(intro * songLen_sec * 1000.0 - oneMeasure_ms);
            if (auditionStartHere_ms < 0) {
                auditionStartHere_ms = 0;
            }
        }
    }

    // qDebug() << "auditionSetStartMs:" << auditionStartHere_ms;
}

void MainWindow::auditionByKeyPress(void) {
    // qDebug() << "***** auditionByKeyPress";

    QModelIndexList list1 = ui->playlist1Table->selectionModel()->selectedRows();
    QList<int> rowsPaletteSlot1;
    for (const auto &m : std::as_const(list1)) {
        rowsPaletteSlot1.append(m.row());
    }

    QModelIndexList list2 = ui->playlist2Table->selectionModel()->selectedRows();
    QList<int> rowsPaletteSlot2;
    for (const auto &m : std::as_const(list2)) {
        rowsPaletteSlot2.append(m.row());
    }

    QModelIndexList list3 = ui->playlist3Table->selectionModel()->selectedRows();
    QList<int> rowsPaletteSlot3;
    for (const auto &m : std::as_const(list3)) {
        rowsPaletteSlot3.append(m.row());
    }

    QModelIndexList list4 = ui->songTable->selectionModel()->selectedRows();
    QList<int> rowsSongTable;
    for (const auto &m : std::as_const(list4)) {
        rowsSongTable.append(m.row());
    }

    // qDebug() << rowsSongTable.count() << rowsPaletteSlot1.count() << rowsPaletteSlot2.count() << rowsPaletteSlot3.count();

    QString auditionSongFilePath = "";
    QString playlistPitch = "";  // a playlist row's own pitch and tempo (empty for the songTable)
    QString playlistTempo = "";

    if (rowsSongTable.count() >= 1) {
        auditionInProgress = true;
        int row = list4.at(0).row();
        auditionSongFilePath = this->ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
    } else if (rowsPaletteSlot1.count() >= 1) {
        int row = list1.at(0).row();
        auditionSongFilePath = ui->playlist1Table->item(row,COLUMN_PATH)->text();
        playlistPitch = ui->playlist1Table->item(row,COLUMN_PITCH)->text();
        playlistTempo = ui->playlist1Table->item(row,COLUMN_TEMPO)->text();
    } else if (rowsPaletteSlot2.count() >= 1) {
        int row = list2.at(0).row();
        auditionSongFilePath = ui->playlist2Table->item(row,COLUMN_PATH)->text();
        playlistPitch = ui->playlist2Table->item(row,COLUMN_PITCH)->text();
        playlistTempo = ui->playlist2Table->item(row,COLUMN_TEMPO)->text();
    } else if (rowsPaletteSlot3.count() >= 1) {
        int row = list3.at(0).row();
        auditionSongFilePath = ui->playlist3Table->item(row,COLUMN_PATH)->text();
        playlistPitch = ui->playlist3Table->item(row,COLUMN_PITCH)->text();
        playlistTempo = ui->playlist3Table->item(row,COLUMN_TEMPO)->text();
    } else {
        return;  // nothing was selected, so nothing to do
    }
    // qDebug() << "selection = auditionSongFilePath:" << auditionSongFilePath;

    auditionInProgress = true;
    // qDebug() << "setting auditionInProgress to true";

    auditionStart(auditionSongFilePath, playlistPitch, playlistTempo);
}

// Start auditioning a song, at the pitch, tempo and volume a real load of it would use (issue #1817).
//   Shared by the songTable's audition buttons and OPT-/.  playlistPitch/playlistTempo are the
//   Pitch and Tempo columns of the playlist row being auditioned ("" when it's not from a playlist).
void MainWindow::auditionStart(const QString &auditionSongFilePath,
                               const QString &playlistPitch, const QString &playlistTempo) {
    auditionSetStartMs(auditionSongFilePath);

    SongSetting settings;
    bool haveSettings = songSettings.loadSettings(auditionSongFilePath, settings);

    // A playlist row carries its own pitch and tempo, which can differ from the song's saved
    //   settings, and those are what loading it from that row plays.  So they win here, too.
    //   The tempo text says its own units: "138" is BPM, "105%" is percent.  "0" means "default".
    if (!playlistPitch.trimmed().isEmpty()) {
        settings.setPitch(playlistPitch.trimmed().toInt());
        haveSettings = true;
    }
    QString tempoText = playlistTempo.trimmed();
    bool tempoIsPercent = tempoText.endsWith("%");
    int playlistTempoValue = tempoText.remove("%").toInt();
    if (playlistTempoValue != 0) {
        settings.setTempo(playlistTempoValue);
        settings.setTempoIsPercent(tempoIsPercent);
        haveSettings = true;
    }

    // PITCH and VOLUME: the saved values, through the same slider ranges a load puts them through
    int pitch = 0;
    if (haveSettings && settings.isSetPitch()) {
        pitch = qBound(ui->pitchSlider->minimum(), settings.getPitch(), ui->pitchSlider->maximum());
    }
    int volume = 100;
    if (haveSettings && settings.isSetVolume()) {
        volume = qBound(ui->volumeSlider->minimum(), settings.getVolume(), ui->volumeSlider->maximum());
    }
    double volumeGain = voltageLevelForVolumeSlider(volume) / 100.0;

    // TEMPO: the same three steps as a load -- handleDurationBPM() picks the units and range,
    //   loadSettingsForSong() applies the saved tempo, and then the "set all songs to N BPM"
    //   preference gets the last word.  The units can depend on the song's detected BPM, so this
    //   runs once the AuditionPlayer has decoded enough of the song to detect it.
    double id3BPM = getID3BPM(auditionSongFilePath);  // 0.0 if none
    QString categoryName = filepath2SongCategoryName(auditionSongFilePath);
    bool tryToSetInitialBPM = prefsManager.GettryToSetInitialBPM();
    int initialBPM = prefsManager.GetinitialBPM();

    auto tempoForDetectedBPM = [=](int detectedBPM) {
        SongTempoRange range = tempoRangeForSong(detectedBPM, id3BPM, categoryName);
        int tempo = range.defaultValue;
        if (haveSettings) {
            tempo = savedTempoForSlider(settings, range.tempoIsBPM, range.minimum, range.maximum, tempo);
        }
        tempo = qBound(range.minimum, tempo, range.maximum);  // the clamp tempoSlider->setValue() does
        if (tryToSetInitialBPM && range.tempoIsBPM) {
            tempo = qBound(range.minimum, initialBPM, range.maximum);
        }
        return(tempoPercentForSliderValue(range.tempoIsBPM, range.baseBPM, tempo));
    };

    // Use the selected audition playback device, or default if not set
    QAudioDevice selectedDevice;
    if (!auditionPlaybackDeviceName.isEmpty()) {
        selectedDevice = getAudioDeviceByName(auditionPlaybackDeviceName);
    } else {
        selectedDevice = QMediaDevices::defaultAudioOutput();
    }

    auditionPlayer.start(auditionSongFilePath, selectedDevice, auditionStartHere_ms,
                         pitch, volumeGain,
                         id3BPM == 0.0,  // an ID3 TBPM tag overrides detection, so no need to detect
                         tempoForDetectedBPM);
}

void MainWindow::auditionByKeyRelease(void) {
    // qDebug() << "***** auditionByKeyRelease";

    this->auditionPlayer.stop();
    auditionInProgress = false;
}

// =============================================================================
// check to see if a) vamp exists, b) vamp can be run, and c) vamp can find the beatbartracker and segmentino plugins
//   returns
//      0: everything is fine
//      1: could not find vamp executable
//      2: could not run vamp
//      3: vamp could not find either QM plugins (beatbartracker)
//      4: vamp could not find Segmentino
int MainWindow::testVamp() {

    // return(99); // DEBUG DEBUG DEBUG

    QString pathNameToVamp(QCoreApplication::applicationDirPath());
    pathNameToVamp.append("/vamp-simple-host");

    // a) Check to see if vamp-simple-host exists ------------------
    if (!QFileInfo::exists(pathNameToVamp) ) {
        return(1);
    }

    // b) Check to see if we can execute ./vamp-simple-host -l ------------------
    QProcess vamp;

    QString workDir = QCoreApplication::applicationDirPath();
    vamp.setWorkingDirectory(workDir);
    // qDebug() << "working dir: " << workDir;

    QStringList vampArgs;
    vampArgs << "-l"; //

    vamp.start(pathNameToVamp, vampArgs);
    if (!vamp.waitForFinished(2000)) { // Wait 2 sec max for vamp to finish
        return(2); // if we timed out, return 2
    }

    QStringList vampOutput = QString(vamp.readAllStandardOutput()).split("\n");
    // qDebug() << "vamp output:" << vampOutput;

    bool foundQM = false;
    bool foundSegmentino = false;
    for (const QString &str : vampOutput) {
        if (str.contains("./qm-vamp-plugins.dylib:")) {
            // qDebug() << "testVamp:" << str;
            foundQM = true;
        } else if (str.contains("./segmentino.dylib:")) {
            // qDebug() << "testVamp:" << str;
            foundSegmentino = true;
        }
    }

    if (!foundQM) {
        return(3); // can't do beat/bar detection
    } else if (!foundSegmentino) {
        return(4); // can't do segmentation
    }

    return(0); // all is well
}
