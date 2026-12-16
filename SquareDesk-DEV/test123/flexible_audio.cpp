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

// NOTE: The BASS audio backend (bass_audio.cpp) has been removed; this file is
//   now the audio implementation on all platforms.

#include "flexible_audio.h"
#include <algorithm>
#include "svgWaveformSlider.h"
#include <math.h>
#include <stdio.h>
#include <QDebug>
#include <QTimer>
#include <utility>
//#include "perftimer.h"
// GLOBALS =========

// QMediaDevices md;

//PerfTimer gPT("flexible_audio::StreamCreate", 0);

// ------------------------------------------------------------------
flexible_audio::flexible_audio(void)
{
    connect(&decoder, SIGNAL(done(QString)), this, SLOT(decoderDone(QString)));  //
    connect(&decoder, SIGNAL(beatMapReady()), this, SIGNAL(beatMapReady()));  // #1604: just forward it along

    currentSoundEffectID = 0;
    soundEffect.setAudioOutput(new QAudioOutput);
    connect(&soundEffect, SIGNAL(mediaStatusChanged(QMediaPlayer::MediaStatus)), this, SLOT(FXChannelStatusChanged(QMediaPlayer::MediaStatus)));

    QList<QAudioDevice> audioOutputList = QMediaDevices::audioOutputs();

    //    QAudioDevice ad;
    //    for (const auto &ad : std::as_const(audioOutputList)) {
    //    }
    Q_UNUSED(audioOutputList)

    QAudioDevice defaultAD = QMediaDevices::defaultAudioOutput();

    currentAudioDevice = defaultAD.description();  // this will show up in the statusBar

    bool b = connect(&md, SIGNAL(audioOutputsChanged()), this, SLOT(systemAudioOutputsChanged()));
    Q_UNUSED(b)

    // #1683: don't swap the audio sink from inside the audioOutputsChanged() handler itself.  See
    //   systemAudioOutputsChanged() for why.
    audioDeviceChangeTimer.setSingleShot(true);
    audioDeviceChangeTimer.setInterval(250);  // ms
    connect(&audioDeviceChangeTimer, SIGNAL(timeout()), this, SLOT(applySystemAudioOutputsChange()));
}

// ------------------------------------------------------------------
flexible_audio::~flexible_audio(void)
{
    decoder.disconnect();  // no more signals from you that will crash everything (new to 6.5.1)
    decoder.stop();
}

// ------------------------------------------------------------------
void flexible_audio::systemAudioOutputsChanged()
{

    // #1683: SquareDesk used to tear down and rebuild the QAudioSink right here, synchronously inside
    //   Qt's own device-notification delivery.  On macOS that is exactly when Qt's CoreAudio backend has
    //   a device-disconnect continuation in flight: the HAL thread has already posted a queued call that
    //   captures a raw QCoreAudioSinkStream pointer, and destroying the stream before that call is
    //   delivered leaves it pointing at freed memory (crash in AudioObjectRemovePropertyListenerBlock).
    //   A sleep/wake fires the disconnect and audioOutputsChanged() at essentially the same moment, which
    //   is why an overnight sleep would kill the app.
    //
    //   Deferring the swap lets those in-flight continuations be delivered while their streams are still
    //   alive, and restarting the timer debounces the burst of device changes that a wake produces, so we
    //   swap once at the end instead of once per notification.  This narrows the window a lot, but the
    //   real fix is the Qt-side rework landing in Qt 6.11.2 (QTBUG-142939); revisit when we upgrade.
    audioDeviceChangeTimer.start();  // (re)start: single-shot, 250ms
}

// ------------------------------------------------------------------
void flexible_audio::applySystemAudioOutputsChange()
{
    QList<QAudioDevice> audioOutputList = QMediaDevices::audioOutputs();
    Q_UNUSED(audioOutputList)

    // Qt BUG:  This function should be called whenever I change the default in the Sound Preferences panel.
    //   However, it actually only changes right now when the devices list itself in the Sound Preferences panel changes.
    //   This happens when I plug or unplug something into the headphone jack, but it does NOT happen when I change the default.
    //   It seems to me that this is a bug.
    //   Also, ALL of the isDefault() flags are false, regardless of what I do, headphones plugged in or not, and
    //     default device changed or not.  That's probably the root cause of the bug.

    // The above is no longer true.  The isDefault appears to work.  BUT, sometimes when switching dynamically (while music is playing)
    //   playback will switch to the new device, and sometimes it doesn't.

    //    QAudioDevice ad;
    //    for (const auto &ad : std::as_const(audioOutputList)) {
    //    }

    uint32_t currentState = currentStreamState();
    if (currentState != BASS_ACTIVE_STOPPED) {
        decoder.Pause();
    }

    // decoder must be stopped to do this, otherwise we risk a crash
    decoder.newSystemAudioOutputDevice(); // this should switch us over, since we know we might need to switch
    currentAudioDevice = decoder.currentOutputDeviceName();

    if (currentState == BASS_ACTIVE_PLAYING) {
        decoder.Play();  // if it was playing, restart it.  If it was paused or stopped, we're already still paused/stopped.
    }
}


// ------------------------------------------------------------------
// Plays through the output device with this description ("" = the system default), issue #38.
void flexible_audio::setOutputDevice(const QString &description)
{
    decoder.setPreferredOutputDevice(description);
    applySystemAudioOutputsChange();  // reopens the sink on the chosen device, pausing around it
}

// ------------------------------------------------------------------
void flexible_audio::Init(void)
{
}

// ------------------------------------------------------------------
void flexible_audio::Exit(void)
{
}

// ------------------------------------------------------------------
void flexible_audio::SetVolume(int inVolume)  // inVolume range: {0, 100}
{
    decoder.setVolume(inVolume);
}

// ------------------------------------------------------------------
void flexible_audio::SetTempo(int newTempoPercent)  // range: {80, 120}
{
    Stream_Tempo = newTempoPercent;
    decoder.setTempo(newTempoPercent);
}

// ------------------------------------------------------------------
void flexible_audio::SetPitch(int newPitch)  // range: {-5, 5}
{
    Stream_Pitch = newPitch;
    decoder.setPitch(newPitch);
}

// ------------------------------------------------------------------
void flexible_audio::SetPan(double newPan)  // range: {-1.0,1.0}
{
    decoder.setPan(newPan);
}

// ------------------------------------------------------------------
// SetEq (band = 0,1,2), value = -15..15 (double)
void flexible_audio::SetEq(int band, double val)
{
    Stream_Eq[band] = val;

    switch (band) {
    case 0:
        decoder.setBassBoost(val);
        break;
    case 1:
        decoder.setMidBoost(val);
        break;
    case 2:
        decoder.setTrebleBoost(val);
        break;
    default:
        break;
    }
}

void flexible_audio::SetNormalizeTrackAudio(bool b)
{
    decoder.setNormalizeTrack(b);
}

double flexible_audio::GetWholeTrackPeak() {
    return(decoder.getWholeTrackPeak());
}

// ------------------------------------------------------------------
// which = (FREQ_KHZ, BW_OCT, GAIN_DB)
void flexible_audio::SetIntelBoost(unsigned int which, float val)
{
    Global_IntelBoostEq[which] = val;
    decoder.SetIntelBoost(which, val);
}

void flexible_audio::SetIntelBoostEnabled(bool enable)
{
    IntelBoostShouldBeEnabled = enable;
    decoder.SetIntelBoostEnabled(enable);
}

void flexible_audio::SetGlobals()
{
    // global EQ, like Intelligibility Boost, can only be set AFTER the song is loaded.
    //   before that, there is no Stream to set EQ on.
    // So, call this from loadMP3File() after song is loaded, so that global EQ is set, too,
    //   from the Global_IntelBoostEq parameters.
    SetIntelBoost(FREQ_KHZ, Global_IntelBoostEq[FREQ_KHZ]);
    SetIntelBoost(BW_OCT, Global_IntelBoostEq[BW_OCT]);
    SetIntelBoost(GAIN_DB, Global_IntelBoostEq[GAIN_DB]);
}

// ------------------------------------------------------------------
void flexible_audio::SetPanEQVolumeCompensation(float val)
{
    decoder.SetPanEQVolumeCompensation(val);
}

void flexible_audio::songStartDetector(const char *filepath, double  *pSongStart, double  *pSongEnd) {
    Q_UNUSED(filepath)
    Q_UNUSED(pSongStart)
    Q_UNUSED(pSongEnd)
}

// ------------------------------------------------------------------
void flexible_audio::StreamCreate(const char *filepath)
{
    decoder.setSource(filepath, musicRootPath);  // decode THIS file, with THIS musicRoot
    Stream_BPM = -1;  // means "not available yet"
    decoder.start();              // start the decode
}

qint64 flexible_audio::readData(char* data, qint64 maxlen)
{
    Q_UNUSED(data);
    Q_UNUSED(maxlen);
    return(0);
}

qint64 flexible_audio::writeData(const char* data, qint64 len)
{
    Q_UNUSED(data);
    Q_UNUSED(len);
    return 0;
}

void flexible_audio::decoder_error()
{
}

void flexible_audio::posChanged(qint64 a)
{
    Q_UNUSED(a)
}

void flexible_audio::durChanged(qint64 a)
{
    Q_UNUSED(a)
}

void flexible_audio::decoderDone(const QString &filename) // SLOT
{
    Stream_BPM = decoder.getBPM();  // -1 = not ready yet, 0 = undetectable, else returns double
    emit haveDuration(filename);  // tell others that we have a valid duration and Stream_BPM now
}

void flexible_audio::bufferReady() // SLOT
{
}

void flexible_audio::finished() // SLOT
{
}
// ------------------------------------------------------------------
bool flexible_audio::isPaused(void)
{
    return(bPaused);
}

// ------------------------------------------------------------------
void flexible_audio::StreamSetPosition(double Position_sec)
{
    decoder.setStreamPosition(Position_sec);  // tell the decoder, which will tell myPlayer
}

// ------------------------------------------------------------------
void flexible_audio::StreamGetLength(void)
{
    FileLength = decoder.getStreamLength();
}

// ------------------------------------------------------------------
void flexible_audio::StreamGetPosition(void)
{
    Current_Position = decoder.getStreamPosition(); // double in seconds
}

// always asks the engine what the state is (NOT CACHED), then returns one of:
//    BASS_ACTIVE_STOPPED, BASS_ACTIVE_PLAYING, BASS_ACTIVE_STALLED, BASS_ACTIVE_PAUSED
uint32_t flexible_audio::currentStreamState()
{
    return(decoder.getCurrentState());
}

// ------------------------------------------------------------------
int flexible_audio::StreamGetVuMeterL_mono(void)
{
    uint32_t Stream_State = currentStreamState();

    if (Stream_State == BASS_ACTIVE_PLAYING) {
        return(decoder.getPeakLevelL_mono());
    }
    else {
        return 0;
    }
}

// ------------------------------------------------------------------
int flexible_audio::StreamGetVuMeterR(void)
{
    uint32_t Stream_State = currentStreamState();

    if (Stream_State == BASS_ACTIVE_PLAYING) {
        return(decoder.getPeakLevelR());
    }
    else {
        return 0;
    }
}

// ------------------------------------------------------------------
void flexible_audio::SetLoop(double fromPoint_sec, double toPoint_sec)
{
    loopFromPoint_sec = fromPoint_sec;
    loopToPoint_sec = toPoint_sec;

    decoder.setLoop(loopFromPoint_sec, loopToPoint_sec);
}

void flexible_audio::ClearLoop()
{
    loopFromPoint_sec = loopToPoint_sec = 0.0;  // both 0.0 means disabled
    decoder.clearLoop();
}

// ------------------------------------------------------------------
void flexible_audio::SetMono(bool on)
{
    StreamIsMono = on;
    decoder.setMono(on);
}

// ------------------------------------------------------------------
bool flexible_audio::GetMono(void)
{
    return(StreamIsMono);
}

// ------------------------------------------------------------------
void flexible_audio::Play(void)
{
    //    QAudioDevice defaultAD = QMediaDevices::defaultAudioOutput();

    if (decoder.isPlaying()) {
        decoder.Pause();
    } else {
        decoder.Play();
    }
    bPaused = false;
    StreamGetPosition();  // tell the position bar in main window where we are
}

void flexible_audio::Stop(void)
{
    decoder.Stop();
    StreamSetPosition(0);
    StreamGetPosition();  // tell the position bar in main window where we are
    bPaused = true;
}

void flexible_audio::Pause(void)
{
    decoder.Pause();
    StreamGetPosition();  // tell the position bar in main window where we are
    bPaused = true;
}

// ------------------------------------------------------------------
void flexible_audio::FadeOutAndPause(void)
{
    decoder.fadeOutAndPause(0.0, 6.0);  // go to volume 0.0 in 6.0 seconds
}

// SOUND FX ------------------------------------------------------------------
void flexible_audio::StartVolumeDucking(int duckToPercent, double forSeconds)
{

    decoder.StartVolumeDucking(duckToPercent, forSeconds);
}

void flexible_audio::StopVolumeDucking()
{
    decoder.StopVolumeDucking();
}

void flexible_audio::FXChannelStartPlaying(const char *filename)
{
    soundEffect.setSource(QUrl::fromLocalFile(filename));

    QAudioOutput *audioOutput = new QAudioOutput; // always update the output device, based on the CURRENT default audio device
    soundEffect.setAudioOutput(audioOutput);

//    soundEffect.setVolume(1.0f);
    soundEffect.play();
}

void flexible_audio::FXChannelStopPlaying()
{
    soundEffect.stop();
}

bool flexible_audio::FXChannelIsPlaying()
{
    //    return(soundEffect.isPlaying());
    return(soundEffect.playbackState() == QMediaPlayer::PlayingState);
}

void flexible_audio::FXChannelStatusChanged(QMediaPlayer::MediaStatus status) {
    //    QMediaPlayer::MediaStatus status = soundEffect.mediaStatus();
    if (status == QMediaPlayer::EndOfMedia) {
        StopVolumeDucking();  // stop ducking early, if media finishes before 2.0 seconds
    }
}

void flexible_audio::PlayOrStopSoundEffect(int which, const char *filename, int volume) {
    Q_UNUSED(volume)

    if (which == currentSoundEffectID &&
        FXChannelIsPlaying()) {
        // if the user pressed the same key again, while playing back...
        FXChannelStopPlaying();      // stop the current FX stream
        currentSoundEffectID = 0;    // nothing playing anymore
        StopVolumeDucking();
        return;
    }

    FXChannelStartPlaying(filename);   // play sound effect file here...

    double FXLength_seconds = 10.0;  // LONGEST EXPECTED SOUND FX EVER (failsafe)
    StartVolumeDucking(20, FXLength_seconds);   // duck music to 20%
    currentSoundEffectID = which;               // keep track of which sound effect is playing
}

void flexible_audio::StopAllSoundEffects()
{

    FXChannelStopPlaying();     // stop any in-progress sound FX
    StopVolumeDucking();        // stop ducking of music, if it was in effect...
    currentSoundEffectID = 0;   // no sound effect is playing now
}

double flexible_audio::snapToClosest(double time_sec, unsigned char granularity)
{

    double result_sec = decoder.snapToClosest(time_sec, granularity);  // ask the AudioDecoder
    return(result_sec);  // NOTE: could be negative, if error
}

// #1604: loop alignment queries, just passed along to the AudioDecoder
bool flexible_audio::hasBeatMap() {
    return(decoder.hasBeatMap());
}

bool flexible_audio::isAlignedToBeat(double time_sec, double tolerance_sec) {
    return(decoder.isAlignedToBeat(time_sec, tolerance_sec));
}

bool flexible_audio::isAlignedToBar(double time_sec, double tolerance_sec) {
    return(decoder.isAlignedToBar(time_sec, tolerance_sec));
}

int flexible_audio::segmentDetection() {
    int e = decoder.segmentDetection();  // ask the AudioDecoder to start the VAMP segmentino segmenter
    return(e);
}

void flexible_audio::getWaveform(float *f, size_t t, int channel)
{
    const std::vector<float> &source = (channel == 1)   ? decoder.waveformMapL
                                       : (channel == 2) ? decoder.waveformMapR
                                                        : decoder.waveformMap;
    // A song shorter than WAVEFORMSAMPLES frames (or none at all) has fewer peaks than that.
    size_t n = std::min(t, source.size());
    std::copy_n(source.begin(), n, f);
    std::fill(f + n, f + t, 0.0f);
}

#ifdef USE_JUCE
void flexible_audio::setLoudMaxPlugin(std::unique_ptr<juce::AudioPluginInstance> &p)
{ // pass by reference
    decoder.setLoudMaxPlugin(p);
}
#endif

// ------------------------------------------------------------------
void flexible_audio::shutdownAudioThread() {
    decoder.shutdownAudioThread();
}
