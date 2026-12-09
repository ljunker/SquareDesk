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

#ifndef PLAYERTHREAD_H
#define PLAYERTHREAD_H

// PlayerThread is AudioDecoder's playback thread: it pulls decoded audio through the EQ,
//   pitch/tempo (SoundTouch) and volume stages and out to the audio device.  It is private to
//   AudioDecoder: only audiodecoder*.cpp include this header.  (Moved here, unchanged, from
//   audiodecoder.cpp, so that the analysis code in audiodecoder_analysis.cpp can reach myPlayer.)


#include "globaldefines.h"

#include "audiodecoder.h"
#include "svgWaveformSlider.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <stdio.h>
#if defined(Q_OS_LINUX)
#include <QtMultimedia/QMediaDevices>
#include <QtMultimedia/QAudioDevice>
#else /* end of Q_OS_LINUX */
#include <QMediaDevices>
#include <QAudioDevice>
#endif /* else if defined Q_OS_LINUX */
#include <QElapsedTimer>
#include <QMessageBox>
#include <QProcess>
#include <QThread>
#include <QTemporaryFile>
#include <QUuid>
#include <QDateTime>
#include <QDir>
#include <QSaveFile>
#include <QMutex>

// EQ ----------
// Disable unused parameter warnings (kfr has a lot of them)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"

#include <kfr/base.hpp>
#include <kfr/dsp.hpp>
#include <kfr/io.hpp>
#include <kfr/math.hpp>
#include <kfr/dsp/biquad.hpp>

#pragma GCC diagnostic pop

using namespace kfr;

#ifdef Q_OS_LINUX
#include <mcheck.h>
#endif

inline void DoAMemoryCheck() {
//    mcheck(0);
}

class LockHolder {
private:
    QMutex &myMutex;
public :
    LockHolder(QMutex &mutex) : myMutex(mutex) {
        myMutex.lock();
    }
    ~LockHolder() {
        myMutex.unlock();
    }
};



// BPM Estimation ==========

// SoundTouch BPM estimation ----------
// #include "BPMDetect.h"

// BreakfastQuay BPM detection --------
#include "MiniBpm.h"
using namespace breakfastquay;

// PITCH/TEMPO ==============
// SoundTouch BPM detection and pitch/tempo changing --------
#include "SoundTouch.h"

// BEAT/BAR DETECTION =======
#include "wav_file.h"

#include "perftimer.h"

// Processing chunk size (size chosen to be divisible by 2, 4, 6, etc. channels ...)
#define SOUNDTOUCH_BUFF_SIZE           6720
#define SAMPLE_RATE 44100
using namespace soundtouch;

// TODO: VU METER (kfr) ********
// TODO: SOUND EFFECTS (later) ********
// TODO: allow changing the output device (new feature!) *****

// ===========================================================================
class PlayerThread : public QThread
{
    //Q_OBJECT

public:
    PlayerThread()  {
        playPosition_frames = 0;
        activelyPlaying = false;
        currentState = BASS_ACTIVE_STOPPED;
        threadDone = false;
        m_volume = 100;
        bytesPerFrame = 0;
        sampleRate = 0;

        currentFadeFactor = 1.0;
        fadeFactorDecrementPerFrame = 0.0;

        StopVolumeDucking();

// #ifdef USE_JUCE
//         fadeIsStop = false; // when true, overrides volume to zero
// #endif
        clearLoop();

        // EQ settings
        bassBoost_dB   =  0.0;  // +/-15dB
        midBoost_dB    =  0.0;  // +/-15dB
        trebleBoost_dB =  0.0;  // +/-15dB

        intelligibilityBoost_fKHz = 1.6;
        intelligibilityBoost_widthOctaves = 2.0;
        intelligibilityBoost_dB = 0.0;  // also turns this off
        intelligibilityBoost_enabled = false;

        updateEQ();  // update the bq[4], based on the current *Boost_* settings

        // PITCH/TEMPO ---------
        tempoSpeedup_percent = 0.0;
        pitchUp_semitones = 0.0;

        soundTouch.setSampleRate(SAMPLE_RATE);
        soundTouch.setChannels(2);  // we are already setup for stereo processing, just don't copy-to-mono.

        soundTouch.setTempoChange(tempoSpeedup_percent);  // this is in PERCENT
        soundTouch.setPitchSemiTones(pitchUp_semitones); // this is in SEMITONES
        soundTouch.setRateChange(0.0);   // this is in PERCENT (always ZERO, because no sample rate change

        soundTouch.setSetting(SETTING_USE_QUICKSEEK, false);  // NO QUICKSEEK (better quality)
        soundTouch.setSetting(SETTING_USE_AA_FILTER, true);   // USE AA FILTER (better quality)

        m_peakLevelL_mono = 0.0;
        m_peakLevelR      = 0.0;
        m_resetPeakDetector = true;

#ifdef USE_JUCE
        pLoudMaxPluginRaw = nullptr;
#endif
    }

    // Stop the run() loop and do not return until the thread has actually exited.
    //   Safe to call more than once.
    //
    // This has to be callable on demand, not just from ~PlayerThread, because myPlayer is a
    //   file-scope global ("singleton", below), so its destructor does not run until static
    //   destruction -- after main() has returned. Anything the thread holds a raw pointer to
    //   and that dies with the MainWindow (the LoudMax plugin, in particular) is long gone by
    //   then. Note also that QThread::quit(), which ~AudioDecoder used to call, is a no-op
    //   here: it only unwinds a Qt event loop, and run() below is a plain while() loop that
    //   never calls exec(). So nothing actually stopped this thread. (Issue #1266)
    void stopThread() {
        threadDone = true;

        // from: https://stackoverflow.com/questions/28660852/qt-qthread-destroyed-while-thread-is-still-running-during-closing
        if(!this->wait(300))    // Wait until it actually has terminated (max. 300 msec)
        {
//            qDebug() << "force terminating the PlayerThread";
            this->terminate();  // Thread didn't exit in time, probably deadlocked, terminate it!
            this->wait();       // We have to wait again here!
        }
    }

    virtual ~PlayerThread() {
        stopThread();
    }

    // SOUNDTOUCH LOOP
    void run() override {
        while (!threadDone) {
//            unsigned int bytesFree = m_audioSink->bytesFree();  // the audioSink has room to accept this many bytes
            unsigned int bytesFree = 0;
            m_audioSinkAssignmentMutex.lock();
            if ( activelyPlaying && (m_audioSink) && (bytesFree = bytesAvailable(m_audioSink)) > 0) {  // let's be careful not to dereference a null pointer
                m_audioSinkAssignmentMutex.unlock();
                LockHolder dataAndTotalFramesLockHolder(m_dataAndTotalFramesMutex);
                unsigned int framesFree = bytesFree/bytesPerFrame;  // One frame = LR
                if (framesFree > 100) {
                    // if we are actively playing, AND there are less than 100 frames (2.25ms) available in the m_audioSink, let's wait
                    //   5ms and try again.  This should get around the (currently theoretical) problem where bytesFree > 0, but
                    //   framesFree == 0, which I think might be messing up our straddlingLoopFromPoint calculation below,
                    //   and causing the loop back to the start loop point to be missed.

//                    qDebug() << "framesFree OK:" << framesFree; // most of the time it's 512 LR frames = 11.6ms

                    // write the smaller of bytesFree and how much we have left in the song
                    int bytesNeededToWrite = bytesFree;  // default is to write all we can
                    // qDebug() << "** bytesPerFrame/totalFramesInSong/playPosition_frames/bytesFree" <<
                        // bytesPerFrame << totalFramesInSong << playPosition_frames << bytesFree << (int)bytesPerFrame * ((int)totalFramesInSong - (int)playPosition_frames);
                    if ((int)bytesPerFrame * ((int)totalFramesInSong - (int)playPosition_frames) < (int)bytesFree) {
                        // but if the song ends sooner than that, just send the last samples in the song
                        // qDebug() << "ENDS SOONER:";
                        bytesNeededToWrite = (int)bytesPerFrame * ((int)totalFramesInSong - (int)playPosition_frames);
                    }

                    unsigned int loopStartpoint_frames = SAMPLE_RATE * loopTo_sec;
                    unsigned int loopEndpoint_frames = SAMPLE_RATE * loopFrom_sec;
                    bool straddlingLoopFromPoint =
                            !(loopFrom_sec == 0.0 && loopTo_sec == 0.0) &&
                            (playPosition_frames < loopEndpoint_frames) &&
                            (playPosition_frames + framesFree) >= loopEndpoint_frames;

                    // qDebug() << "    h: " << loopFrom_sec << loopTo_sec << straddlingLoopFromPoint << playPosition_frames << loopEndpoint_frames << framesFree;

                    if (straddlingLoopFromPoint) {
                        // but if the song loops here, just send the frames up to the loop point
                        // qDebug() << "STRADDLE:";
                        bytesNeededToWrite = bytesPerFrame * (loopEndpoint_frames - playPosition_frames);
                    }

                    if (bytesNeededToWrite > 0) {
                        // qDebug() << "    bytesNeededToWrite:" << bytesNeededToWrite;
                        // if we need bytes, let's go get them.  BUT, if processDSP only gives us less than that, then write just those.
                        numProcessedFrames = 0;
                        sourceFramesConsumed = 0;
                        DoAMemoryCheck();
                        ASSERT(playPosition_frames + (bytesNeededToWrite / bytesPerFrame) <= totalFramesInSong);
                        const char *p_data = (const char *)(m_data) + (bytesPerFrame * playPosition_frames);  // next samples to play
                        processDSP(p_data, bytesNeededToWrite);  // processes 8-byte-per-frame stereo to 8-byte-per-frame *processedData (dual mono)
                        DoAMemoryCheck();

                        int excessFramesPlayed = playPosition_frames - loopEndpoint_frames;
                        bool weSnuckPastTheLoopEndpoint = !(loopFrom_sec == 0.0 && loopTo_sec == 0.0) &&  // loop is NOT disabled
                                                          ((excessFramesPlayed >= 0) && (excessFramesPlayed < 8000));   //  AND we got beyond the endpoint (but the user didn't
                                                                                                           //  put us there intentionally, i.e. < 181.4ms after the endpoint)

                        if (straddlingLoopFromPoint || weSnuckPastTheLoopEndpoint) {

                            playPosition_frames = loopStartpoint_frames; // reset the playPosition to the loop start point, in both cases

                            if (weSnuckPastTheLoopEndpoint) {
                                // This can happen when the playPosition exactly equals or is slightly larger than the loopEndpoint, which can happen
                                //   when the tempo control is faster than normal, and so the number of frames consumed is just larger
                                //   that the number of frames free.
                                // I think this is the simplest possible solution, since the DSP has in_frames != out_frames.
                                // If we snuck past, then we need to move the play position later that the loop start by the number of frames
                                //   by which we went past the end point.  That should allow us to still be frame accurate.
//                                qDebug() << "***** WARNING: We snuck past the Loop endpoint: " << playPosition_frames << loopEndpoint_frames << loopFrom_sec << loopTo_sec;
                                playPosition_frames += excessFramesPlayed;
//                                qDebug() << "   New playPosition_frames: " << excessFramesPlayed << playPosition_frames << loopStartpoint_frames;
                            }
                        } else {
                            playPosition_frames += sourceFramesConsumed; // move the data pointer to the next place to read from
                                                                          // if at the end, this will point just beyond the last sample
                                                                          // these were consumed (sent to soundTouch) in any case.
//                            qDebug() << "consumed: " << sourceFramesConsumed;
                        }
                        if (numProcessedFrames > 0) {  // but, maybe we didn't get any back from soundTouch.
                            DoAMemoryCheck();
                            ASSERT((const char *)(processedData) + bytesPerFrame * numProcessedFrames < (const char *)(processedData + PROCESSED_DATA_BUFFER_SIZE));
                            // #1694: m_audioSinkAssignmentMutex was released above, and the main thread can
                            //   destroy the audio sink (and with it the QIODevice m_audioDevice points at) at
                            //   any moment, e.g. when headphones are unplugged.  Re-take the lock and re-check:
                            //   detachAudioSinkAndAudioDevice() nulls this out before anything is destroyed, so
                            //   a null here means "the sink went away, drop this buffer" instead of a write into
                            //   freed memory.
                            LockHolder audioSinkLockHolder(m_audioSinkAssignmentMutex);
                            if (m_audioDevice != nullptr) {
                                m_audioDevice->write((const char *)&processedData, bytesPerFrame * numProcessedFrames);  // DSP processed audio is 8 bytes/frame floats
                            }
                        }
                    } else {
                        Stop(); // we reached the end, so reset the player back to the beginning (disable the writing, move playback position to 0)
                    }
                } else {
//                    qDebug() << "***** framesFree was small: " << framesFree;
                }
            } // activelyPlaying
            else {
                m_audioSinkAssignmentMutex.unlock();
#ifdef USE_JUCE
                if (loudMaxDrainFramesRemaining > 0 && pLoudMaxPluginRaw != nullptr && !activelyPlaying) {
                    // We just stopped: feed silence to JUST the LoudMax plugin (nothing else in
                    //   the pipeline runs), so its meters drain to -Inf in approximately real time.
                    //   At the 50ms polling rate below, one block of SAMPLE_RATE/20 frames per
                    //   iteration is 50ms of audio, i.e. real-time.
                    int framesThisBlock = SAMPLE_RATE/20;
                    if (framesThisBlock > loudMaxDrainFramesRemaining) {
                        framesThisBlock = loudMaxDrainFramesRemaining;
                    }
                    memset(processedData,  0, framesThisBlock * sizeof(float));
                    memset(processedDataR, 0, framesThisBlock * sizeof(float));
                    juce::AudioBuffer<float> silentBuffer(dataToReferTo, 2, framesThisBlock);
                    juce::MidiBuffer emptyMidiBuffer; // not using MIDI
                    pLoudMaxPluginRaw->processBlock(silentBuffer, emptyMidiBuffer);
                    loudMaxDrainFramesRemaining -= framesThisBlock;
                }
#endif
            }
            msleep((activelyPlaying ? 5 : 50)); // sleep 10 milliseconds, this sets the polling rate for writing bytes to the audioSink  // CHECK THIS!
        } // while
    }

    // ---------------------
    void Play() {
//        qDebug() << "PlayerThread::Play";

        // flush the state ------
        if (filter != NULL) {
            filter->reset();
        }
        if (filterR != NULL) {
            filterR->reset();
        }
        activelyPlaying = true;
        currentState = BASS_ACTIVE_PLAYING;

        // Play cancels FadeAndPause ------
        currentFadeFactor = 1.0;
        fadeFactorDecrementPerFrame = 0.0;

#ifdef USE_JUCE
        // fadeIsStop = false;
        loudMaxDrainFramesRemaining = 0; // playing again, no need to keep draining the LoudMax meters

        if (pLoudMaxPluginRaw != nullptr) {
            pLoudMaxPluginRaw->prepareToPlay(((double)(SAMPLE_RATE)), sizeof(processedData)/sizeof(float)); // 4 * 8192 is sizeof processedData/R, everything is 44.1K right now
        } else {
            qDebug() << "Play: pLoudMaxPluginRaw was null";
        }
#endif
    }

    void Stop() {
        // qDebug() << "PlayerThread::Stop";

#ifdef USE_JUCE
        //     for (int j = 0; j < 8192; j++) {
        //         processedData[j] = processedDataR[j] = 0.0;
        //     }
        //     juce::AudioBuffer<float> b(dataToReferTo, 2, 8192);
        //     juce::MidiBuffer emptyMidiBuffer; // not using MIDI
        //     for (int i = 0; i < 10; i++) {
        //         qDebug() << "processing block" << i;
        //         pLoudMaxPluginRaw->processBlock(b, emptyMidiBuffer); // processes IN PLACE (so outDataFloat/outDataFloatR are in play)
        //     }
        //     // pLoudMaxPluginRaw->releaseResources(); // no longer need internal buffers, OK to release them now
        // } else {
        //     qDebug() << "Stop: pLoudMaxPluginRaw was null";
        // }

        // NOTE: Nice try.  Allowing stop to be a volume=0.0 suppressed audio for 2 seconds
        //   allows the meters in the LoudMax plugin to drain.  BUT, if a new song is loaded
        //   during that 2 seconds, the PlayerThread crashes.
        //
        // if (activelyPlaying) {
        //     fadeIsStop = true; // forces volume to zero
        //     fadeOutAndPause(0.0, 2.0); // stop is now a 2s fade, to allow meters to go to zero
        //     return;
        // }
        // qDebug() << "second half of Stop()";

        // Instead: after Stop, the run() loop feeds 2 sec of silence to JUST the LoudMax plugin
        //   (no song data, no soundTouch, no audioSink), so its meters drain to -Inf without
        //   keeping the rest of the pipeline alive.
        if (activelyPlaying) {
            loudMaxDrainFramesRemaining = 2 * SAMPLE_RATE;
        }
#endif

        activelyPlaying = false;
        clearSoundTouch = true;  // at next opportunity, flush all the soundTouch buffers, because we're stopped now.
        playPosition_frames = 0;
        currentState = BASS_ACTIVE_STOPPED;

        // flush the state ------
        if (filter != NULL) {
            filter->reset();
        }
        if (filterR != NULL) {
            filterR->reset();
        }

        // Stop cancels FadeAndPause ------
        currentFadeFactor = 1.0;
        fadeFactorDecrementPerFrame = 0.0;
    }

    void Pause() {
        // qDebug() << "PlayerThread::Pause";
        activelyPlaying = false;
        currentState = BASS_ACTIVE_PAUSED;

        // Pause cancels FadeAndPause ------
        currentFadeFactor = 1.0;
        fadeFactorDecrementPerFrame = 0.0;
// #ifdef USE_JUCE
//         fadeIsStop = false;
// #endif
    }

    // ---------------------
    void setVolume(unsigned int vol) {
        m_volume = vol;
    }

    unsigned int getVolume() {
        return(m_volume);
    }

    void fadeOutAndPause(float finalVol, float secondsToGetThere) {
        Q_UNUSED(finalVol)
        currentFadeFactor           = 1.0;  // starts at 1.0 * m_volume, goes to 0.0 * m_volume
        fadeFactorDecrementPerFrame = 1.0 / (secondsToGetThere * sampleRate);  // when non-zero, starts fading.  when 0.0, pauses and restores fade factor to 1.0
    }

    void fadeComplete() {
        // qDebug() << "fadeComplete()";
// #ifdef USE_JUCE
//         if (fadeIsStop) {
//             // qDebug() << "fadeComplete() now calling Stop()";
//             activelyPlaying = false;
//             Stop();  // let Stop() do the rest of the shutdown
//         }
// #endif
        Pause();     // pause (which also explicitly cancels and reinits fadeFactor and decrement)
    }

    void StartVolumeDucking(float duckToPercent, float forSeconds) {
        currentDuckingFactor = ((float)duckToPercent)/100.0;
        duckingFactorFramesRemaining = forSeconds * sampleRate;  // FIX: really FRAME rate
    }

    void StopVolumeDucking() {
        currentDuckingFactor = 1.0;
        duckingFactorFramesRemaining = 0.0;  // FIX: really FRAME rate
    }

    // ---------------------
    void setPan(double pan) {
        m_pan = pan;
    }

    // ---------------------
    void setMono(bool on) {
//        qDebug() << "PlayerThread::setMono" << on;
        m_mono = on;
    }

    void setStreamPosition(double p) {
        playPosition_frames = (unsigned int)(sampleRate * p); // this should be atomic
    }

    double getStreamPosition() {
        return((double)playPosition_frames/(double)sampleRate);  // returns current position in seconds as double
    }

    unsigned char getCurrentState() {
// #ifdef USE_JUCE
//         return(fadeIsStop ? BASS_ACTIVE_STOPPED : currentState); // if we're fading to STOP, pretend we are already stopped, so PLAY works during fade
// #else
        return(currentState);  // returns current state as int {0,3}
// #endif
    }

    double getPeakLevelL_mono() {
        m_resetPeakDetector = true;  // we've used it, so start a new accumulation
        return(m_peakLevelL_mono);   // for VU meter, calculated when music is playing in DSP
    }

    double getPeakLevelR() { // ALWAYS CALL THIS FIRST, BECAUSE IT WILL NOT RESET THE PEAK DETECTOR
        if (m_mono) {
            return(m_peakLevelL_mono);           // if it's mono, R == L
        } else {
            return(m_peakLevelR);           // for VU meter, calculated when music is playing in DSP
        }
    }

    void setLoop(double from_sec, double to_sec) {
        loopFrom_sec = from_sec;
        loopTo_sec   = to_sec;
    }

    void clearLoop() {
        loopFrom_sec = loopTo_sec = 0.0;
    }

    // EQ --------------------------------------------------------------------------------
    void updateEQ() {
        LockHolder filterLock(m_filterParameterMutex);
        // given bassBoost_dB, etc., recreate the bq's.
        bq[0] = biquad_peak( 125.0/((double)(SAMPLE_RATE)),  4.0,   bassBoost_dB);    // tweaked Q to match Intel version
        bq[1] = biquad_peak(1000.0/((double)(SAMPLE_RATE)),  0.9,   midBoost_dB);     // tweaked Q to match Intel version
        bq[2] = biquad_peak(8000.0/((double)(SAMPLE_RATE)),  0.9,   trebleBoost_dB);  // tweaked Q to match Intel version

        float W0 = 2 * 3.14159265 * (1000.0 * intelligibilityBoost_fKHz/sampleRate);
        float Q = 1/(2.0 * sinhf( (logf(2.0)/2.0) * intelligibilityBoost_widthOctaves * (W0/sinf(W0)) ) );
//        qDebug() << "Q: " << Q << ", boost_dB: " << intelligibilityBoost_dB;
        bq[3] = biquad_peak(1000.0 * intelligibilityBoost_fKHz/((double)(SAMPLE_RATE)), Q, intelligibilityBoost_dB);

        newFilterNeeded = true;

        EQdisabled = bassBoost_dB == 0.0 && midBoost_dB == 0.0 && trebleBoost_dB == 0.0
                     && !(intelligibilityBoost_enabled && intelligibilityBoost_dB != 0.0);
        // qDebug() << "\tbiquad's are updated: ("<< bassBoost_dB << midBoost_dB << trebleBoost_dB << intelligibilityBoost_dB << EQdisabled << ")";
    }

    void setBassBoost(double b) {
        // qDebug() << "new BASS EQ value: " << b;
        bassBoost_dB = b;
        updateEQ();
    }

    void setMidBoost(double m) {
        // qDebug() << "new MID EQ value: " << m;
        midBoost_dB = m;
        updateEQ();
    }

    void setTrebleBoost(double t) {
        // qDebug() << "new TREBLE EQ value: " << t;
        trebleBoost_dB = t;
        updateEQ();
    }

    void setTrackPeak(double t) {
        // qDebug() << "new TRACK PEAK value: " << t;
        trackPeak = t;
    }

    void setNormalizeTrack(bool b) {
        // qDebug() << "new NORMALIZE TRACK value: " << b;
        normalizeTrack = b;
    }

    void SetIntelBoost(unsigned int which, float val) {
//        qDebug() << "INTEL BOOST: (" << which << ", " << val << ")";

        switch (which) {
            case 0: intelligibilityBoost_fKHz            = val;  break;
            case 1: intelligibilityBoost_widthOctaves    = val;  break;
            case 2: intelligibilityBoost_dB              = -val; break; // NOTE MINUS SIGN (control is positive, but Boost is negative (suppression)
            default:
//                qDebug() << "ERROR: UNKNOWN INTEL BOOST: (" << which << ", " << val << ")";
                break;
        }
        updateEQ();
    }

    void SetIntelBoostEnabled(bool enable) {
//        qDebug() << "INTEL BOOST ENABLED: " << enable;
        intelligibilityBoost_enabled = enable;
        updateEQ();
    }

    void SetPanEQVolumeCompensation(float val) { // val is signed dB
        currentPanEQFactor = pow(10.0, val/20.0);
//        qDebug() << "AudioDecoder::setPanEQVolumeCompensation:" << val << currentPanEQFactor;
    }

    void setPitch(float newPitchSemitones) {
//        qDebug() << "new Pitch value: " << newPitchSemitones << " semitones";
        LockHolder soundTouchLockHolder(m_soundTouchMutex);
        soundTouch.setPitchSemiTones(newPitchSemitones);
    }

    void setTempo(float newTempoPercent) {
//        qDebug() << "new Tempo value: " << newTempoPercent;
        LockHolder soundTouchLockHolder(m_soundTouchMutex);
        soundTouch.setTempo(newTempoPercent/100.0);
    }

#ifdef USE_JUCE
    void setLoudMaxPlugin(std::unique_ptr<juce::AudioPluginInstance> &p) { // pass by reference
        // qDebug() << "PlayerThread::setLoudMaxPlugin";
        pLoudMaxPluginRaw = p.get();
    }

    // Forget the plugin. MUST be called before the plugin itself is destroyed, or the
    //   processBlock() calls in run() and processDSP() are left holding a dangling pointer --
    //   their "!= nullptr" guards test a stale pointer, not a null one, so they do not help.
    //   Call stopThread() first: this is only safe once the audio thread is no longer running.
    //   (Issue #1266)
    void forgetLoudMaxPlugin() {
        pLoudMaxPluginRaw = nullptr;
    }
#endif

    // ================================================================================
    unsigned int processDSP(const char *inData, unsigned int inLength_bytes) {

        // INS and OUTS ----------
        const float *inDataFloat   = (const float *)inData;     // input is stereo float interleaved (8 bytes per frame)
        // const float *inDataFloatEndOfBuffer = (const float *)(inData + inLength_bytes);
        float *outDataFloat  = (float *)(&processedData);       // final output is stereo float interleaved (8 bytes per frame), also used as intermediate
        float *outDataFloatR  = (float *)(&processedDataR);     // intermediate output is R channel mono float (4 bytes per frame)

        const unsigned int inLength_frames = inLength_bytes/bytesPerFrame;  // pre-mixdown frames are 8 bytes

        // So, the AudioSink can take X frames, but after stretch/squish, we will have processed Y = K * X frames.
        //    scaled_inLength_frames is how many frames we need to process, so that we get the request inLength_frames output (which
        //    is what the AudioSink needs.  We have to scale the number of samples for BOTH the EQ processing (which has state)
        //    and the SoundTouch processing (which also has state).
        m_soundTouchMutex.lock();
        double inOutRatio = soundTouch.getInputOutputSampleRatio();
        m_soundTouchMutex.unlock();
        unsigned int scaled_inLength_frames = floor(((double)inLength_frames) / inOutRatio);
        if (scaled_inLength_frames < 1) {
            scaled_inLength_frames = 1; // this can happen at the very end of the song, if inOutRatio = say 1.02
        }
        // qDebug() << "inOutRatio:" << inOutRatio << "scaled_inLength_frames" << scaled_inLength_frames << "inLength_frames" << inLength_frames;

        // PAN/VOLUME/FORCE MONO/EQ --------
        float KL, KR;

// #define SINCOSPANLAW
#ifdef SINCOSPANLAW
        // -3dB @ center sin/cos constant power pan law (the original one that SquareDesk used)
        const float PI_OVER_2 = 3.14159265f/2.0f;
        float theta = PI_OVER_2 * (m_pan + 1.0f)/2.0f;  // convert to 0-PI/2
        KL = cos(theta);
        KR = sin(theta);
#else
        // 0dB @ center stereo balance control
        if (fabs(m_pan) < 0.01) {
            KL = KR = 1.0;
        } else if (m_pan < 0.0) {
            // panning to the left
            KL = 1.0;
            KR = (1 + m_pan);
        } else {
            // panning to the right
            KR = 1.0;
            KL = (1 - m_pan);
        }
#endif
        // qDebug() << "KL/R: " << m_pan << KL << KR;
        float scaleFactor;  // volume and mono scaling
        float currentNormalizeFactor = 1.0;

        if (normalizeTrack && trackPeak > 0.1) {
            // if user told us to normalize, AND the track peak is > 0.1, then bump up the scaleFactor
            //  the 0.1 is protection against divide-by-zero and trying to normalize tracks that
            //  consist of silence (or near-silence).  In those cases, there's probably something else gone wrong.
            currentNormalizeFactor = (1.0 / trackPeak);
            // qDebug() << "currentNormalizeFactor:" << trackPeak << currentNormalizeFactor;
        }

        // EQ -----------
        // if the EQ has changed, make a new filter, but do it here only, just before it's used,
        //   to avoid crashing the thread when EQ is changed.
        if (newFilterNeeded) {
            LockHolder filterLock(m_filterParameterMutex);
//            qDebug() << "making a new filter...";
            if (filter != NULL) {
                delete filter;
            }

            size_t biquadCount = (intelligibilityBoost_enabled ? 4 : 3); // the intelligibility boost must always be the 4th biquad_params

            filter = new iir_filter<float>(iir_params{bq, biquadCount});  // (re)initialize the mono/L filter from the latest bq coefficients
            if (filterR != NULL) {
                delete filterR;
            }
            filterR = new iir_filter<float>(iir_params{bq, biquadCount});  // (re)initialize the R filter from the latest bq coefficients
            newFilterNeeded = false;
        }

        float thePeakLevelL_mono = 0.0;
        float thePeakLevelR = 0.0;
        if (m_mono) {
            // Force Mono is ENABLED
            scaleFactor = currentNormalizeFactor * currentPanEQFactor * currentDuckingFactor * currentFadeFactor * m_volume / (100.0 * 2.0);  // divide by 2, to avoid overflow; fade factor goes from 1.0 -> 0.0
            ASSERT(scaled_inLength_frames <= PROCESSED_DATA_BUFFER_SIZE);
// #ifdef USE_JUCE
//             scaleFactor = (fadeIsStop ? 0.0 : scaleFactor); // force volume to zero, if we are doing a JUCE-style stop
// #endif
//    qDebug() << "scaleFactor: " << scaleFactor;
            for (int i = 0; i < (int)scaled_inLength_frames; i++) {
                // output data is MONO (de-interleaved)
                outDataFloat[i] = (float)(scaleFactor*KL*inDataFloat[2*i] + scaleFactor*KR*inDataFloat[2*i+1]); // stereo to 2ch mono + volume + pan
            }

//            if (outDataFloat[0] != 0.0) {
//                for (int i = 0; i < 40; i++) { // DEBUG DEBUG DEBUG
//                    qDebug() << "B-outDataFloat[" << i << "]: " << outDataFloat[i];
//                }
//            }

            // APPLY EQ TO MONO (4 biquads, including B/M/T and Intelligibility Boost) ----------------------
            if (!EQdisabled) {
                LockHolder filterLock(m_filterParameterMutex);
                filter->apply(outDataFloat, scaled_inLength_frames);   // NOTE: applies IN PLACE
            }

#ifdef USE_JUCE
            memcpy(outDataFloatR, outDataFloat, scaled_inLength_frames*sizeof(float)); // copy L to R so meters look right
            juce::AudioBuffer<float> buffer(dataToReferTo, 2, scaled_inLength_frames); // stereo AUDIO
            juce::MidiBuffer emptyMidiBuffer; // not using MIDI
            if (pLoudMaxPluginRaw != nullptr) {
                pLoudMaxPluginRaw->processBlock(buffer, emptyMidiBuffer); // processes IN PLACE (so outDataFloat/outDataFloatR are in play)
            } else {
                // qDebug() << "ERROR: tried to call processBlock, but pLoudMaxPluginRaw was zero.";
            }
#endif

//            if (outDataFloat[0] != 0.0) {
//                for (int i = 0; i < 40; i++) { // DEBUG DEBUG DEBUG
//                    qDebug() << "A-outDataFloat[" << i << "]: " << outDataFloat[i];
//                }
//            }
            // output data is INTERLEAVED DUAL MONO (Stereo with L and R identical) -- re-interleave to the outDataFloat buffer (which is the final output buffer)
            for (int i = scaled_inLength_frames-1; i >= 0; i--) {
                outDataFloat[2*i] = outDataFloat[2*i+1] = max(min(1.0f, outDataFloat[i]),-1.0);  // hard limiter
                thePeakLevelL_mono = fmaxf(thePeakLevelL_mono, outDataFloat[2*i]);
            }
        } else {
            // stereo (Force Mono is DISABLED)
            scaleFactor = currentNormalizeFactor * currentPanEQFactor * currentDuckingFactor * currentFadeFactor * m_volume / (100.0);
// #ifdef USE_JUCE
//             scaleFactor = (fadeIsStop ? 0.0 : scaleFactor); // force volume to zero, if we are doing a JUCE-style stop
// #endif
            // qDebug() << "scaleFactor:" << scaleFactor;
            if (scaled_inLength_frames > sizeof(processedData)) {
                // I don't want to dynamically size processedData, because this error really should never happen, if
                //   we size this output buffer big enough.  I think it needed to get bigger because of changes
                //   in Qt 6.9 .
                // BUT, if it DOES happen again, I want an error message to be printed, so it's way easier to track down.
                // Note: inDataFloat is dynamically sized based on the MP3 length, so no problem with accessing
                //   beyond the array bounds there.
                qDebug() << "ERROR 8192:" << scaled_inLength_frames << sizeof(processedData);
                scaled_inLength_frames = sizeof(processedData);  // if this happens, I think we'll at least get a stack trace
                                                                 //    in my testing, it still crashes.
            }

            ASSERT(scaled_inLength_frames <= PROCESSED_DATA_BUFFER_SIZE);
            for (unsigned int i = 0; i < scaled_inLength_frames; i++) {
                // output data is de-interleaved into first and second half of outDataFloat buffer
//                outDataFloat[2*i]   = (float)(scaleFactor*KL*inDataFloat[2*i]);   // L: stereo to 2ch stereo + volume + pan
//                outDataFloat[2*i+1] = (float)(scaleFactor*KR*inDataFloat[2*i+1]); // R: stereo to 2ch stereo + volume + pan
                outDataFloat[i]  = (float)(scaleFactor*KL*inDataFloat[2*i]);   // L:
                outDataFloatR[i] = (float)(scaleFactor*KR*inDataFloat[2*i+1]); // R:
            }
            // APPLY EQ TO EACH CHANNEL SEPARATELY (4 biquads, including B/M/T and Intelligibility Boost) ----------------------
            ASSERT(outDataFloat + scaled_inLength_frames <= (float *)(processedData + PROCESSED_DATA_BUFFER_SIZE));
            ASSERT(outDataFloatR + scaled_inLength_frames <= (float *)(processedDataR + PROCESSED_DATA_BUFFER_SIZE));

            if (!EQdisabled) {
                LockHolder filterLock(m_filterParameterMutex);
                filter->apply(outDataFloat,   scaled_inLength_frames);    // NOTE: applies L filter IN PLACE (filter and storage used for mono and L)
                filterR->apply(outDataFloatR, scaled_inLength_frames);    // NOTE: applies R filter IN PLACE (separate filter for R, because has separate state)
            }

#ifdef USE_JUCE
            juce::AudioBuffer<float> buffer(dataToReferTo, 2, scaled_inLength_frames); // stereo AUDIO
            juce::MidiBuffer emptyMidiBuffer; // not using MIDI
            if (pLoudMaxPluginRaw != nullptr) {
                pLoudMaxPluginRaw->processBlock(buffer, emptyMidiBuffer); // processes IN PLACE (so outDataFloat/outDataFloatR are in play)
            } else {
                // qDebug() << "ERROR: tried to call processBlock, but pLoudMaxPluginRaw was zero.";
            }
#endif

            // output data is INTERLEAVED STEREO (normal LR stereo) -- re-interleave to the outDataFloat buffer (which is the final output buffer)
            ASSERT((outDataFloat + (2 * scaled_inLength_frames)) <= (float *)(processedData + PROCESSED_DATA_BUFFER_SIZE)); 
            for (int i = scaled_inLength_frames-1; i >= 0; i--) {
                outDataFloat[2*i]   = max(min(1.0f, outDataFloat[i]),-1.0);  // L + hard limiter
                outDataFloat[2*i+1] = max(min(1.0f, outDataFloatR[i]),-1.0); // R + hard limiter
                thePeakLevelL_mono = fmaxf(thePeakLevelL_mono, outDataFloat[2*i]);   // peakL
                thePeakLevelR      = fmaxf(thePeakLevelR,      outDataFloat[2*i+1]); // peakR
            }
        }
        if (thePeakLevelL_mono < 1E-20) {   // ignore very small numbers
            thePeakLevelL_mono = 0.0;
        }
        if (thePeakLevelR < 1E-20) {        // ignore very small numbers
            thePeakLevelR = 0.0;
        }
//        if (thePeakLevel != 0.0) {
//            qDebug() << "peak: " << thePeakLevel;
//        }

        if (m_resetPeakDetector) {
            m_peakLevelL_mono = 32768.0 * thePeakLevelL_mono;
            m_peakLevelR      = 32768.0 * thePeakLevelR;
            m_resetPeakDetector = false;
        } else {
            m_peakLevelL_mono = fmaxf((float)(32768.0 * thePeakLevelL_mono), (float)m_peakLevelL_mono);
            m_peakLevelR      = fmaxf((float)(32768.0 * thePeakLevelR),      (float)m_peakLevelR);
        }

        { // sound touch mutex scope
        LockHolder soundTouchLockHolder(m_soundTouchMutex);
        // SOUNDTOUCH PITCH/TEMPO -----------
        if (clearSoundTouch) {
            // don't try to clear while the soundTouch buffers are in use.  Clear HERE, which is safe, because
            //   we know we're NOT currently using the soundTouch buffers until putSamples() point in time.
            soundTouch.clear();
            clearSoundTouch = false;
        }
        DoAMemoryCheck();
        soundTouch.putSamples(outDataFloat, scaled_inLength_frames);  // Feed the samples into SoundTouch processor
                                                               //  NOTE: it always takes ALL of them in, so outDataFloat is now unused.
        DoAMemoryCheck();

//        qDebug() << "unprocessed: " << soundTouch.numUnprocessedSamples() << ", ready: " << soundTouch.numSamples() << "scaled_frames: " << scaled_inLength_frames;
        ASSERT(inLength_frames <= PROCESSED_DATA_BUFFER_SIZE);
        int nFrames = soundTouch.receiveSamples(outDataFloat, inLength_frames);  // this is how many frames the AudioSink wants
//        qDebug() << "    room to write: " << inLength_frames <<  ", received: " << nFrames;
        // get ready to return --------------
        numProcessedFrames   = nFrames;         // it gave us this many frames back (might be less thatn inLength_frames)
        sourceFramesConsumed = scaled_inLength_frames; // we consumed all the input frames we were given
        } // end of sound touch mutex scope

        currentFadeFactor -= numProcessedFrames * fadeFactorDecrementPerFrame;  // fade takes place here
        if (currentFadeFactor <= 0.0) {
            fadeComplete();  // if we reached final volume, pause the whole playback
        }

        duckingFactorFramesRemaining -= numProcessedFrames;  // it's assumed that we decrement one FrameRemaining for every frame processed (which is what we hear)
        if (duckingFactorFramesRemaining <= 0) {
            StopVolumeDucking();  // resets duckingFactor to 1.0, ducking stops
        }

        return(0);  // TODO: remove
}

public:
    void assignDataAndTotalFrames(unsigned char *data, unsigned int totalFrames) {
        LockHolder dataAndTotalFramesLockHolder(m_dataAndTotalFramesMutex);
        m_data = data;
        totalFramesInSong = totalFrames;
    }
    unsigned int getBytesPerFrame() { return bytesPerFrame; }
    void setBytesPerFrameAndSampleRate(unsigned int bytesPerFrame, unsigned int sampleRate) {
        this->bytesPerFrame = bytesPerFrame;
        this->sampleRate = sampleRate;
    }

    unsigned int getTotalFramesInSong() {
        LockHolder dataAndTotalFramesLockHolder(m_dataAndTotalFramesMutex);
        unsigned int total = totalFramesInSong;
        return total;
    }

    void assignAudioDeviceAudioSinkAndZeroBufferSize(QIODevice *audioDevice, QAudioSink *audioSink) {
        LockHolder lockHolder(m_audioSinkAssignmentMutex);
        m_audioDevice = audioDevice;
        m_audioSink   = audioSink;
        m_audioSinkBufferSize = 0;
    }

    // #1694: call this on the main thread BEFORE stopping/deleting the audio sink.  Taking the same
    //   mutex the run() loop uses guarantees we are not inside bytesAvailable()/write() right now, and
    //   nulling the pointers means the run() loop cannot re-enter them afterwards.  Without this, a
    //   device swap (headphones unplugged) races the 5ms polling loop, which then calls bytesFree() on
    //   a deleted QAudioSink and writes into the freed ringbuffer QIODevice.
    void detachAudioSinkAndAudioDevice() {
        LockHolder lockHolder(m_audioSinkAssignmentMutex);
        m_audioDevice = nullptr;
        m_audioSink   = nullptr;
        m_audioSinkBufferSize = 0;
    }
private:
    unsigned int bytesAvailable(QAudioSink *audioSink) {
        DoAMemoryCheck();
        if (0 == m_audioSinkBufferSize) {
            m_audioSinkBufferSize = audioSink->bytesFree();
        }
        const unsigned int wantedBufferSize =  8 * sampleRate / 10;
        unsigned int padding = m_audioSinkBufferSize > wantedBufferSize ? (m_audioSinkBufferSize - wantedBufferSize) : 0;
        unsigned int bytesFree = audioSink->bytesFree();
        if (bytesFree > padding) {
            unsigned int toSend =  bytesFree - padding;
            if (wantedBufferSize < toSend) {
                return wantedBufferSize;
            }
            return toSend;
        }
        return 0;
    }

    
private:
    QMutex m_audioSinkAssignmentMutex;
    QIODevice      *m_audioDevice;
    QAudioSink     *m_audioSink;
    unsigned int    m_audioSinkBufferSize;

    QMutex m_dataAndTotalFramesMutex;
    unsigned char  *m_data;
    unsigned int   totalFramesInSong;

    unsigned int bytesPerFrame;
    unsigned int sampleRate;  // rename - this is FRAME rate

    float  currentFadeFactor;               // goes from 1.0 to zero in say 6 seconds
    float  fadeFactorDecrementPerFrame;     // decrements the fadeFactor, then resets itself

    float  currentDuckingFactor;            // goes from 1.0 to something like 0.75 (75%), then resets to 1.0
    float  duckingFactorFramesRemaining;    // decrements each until 0.0, then resets itself

    float currentPanEQFactor;   // compensates for the PAN (0.707) and EQ (0.767) volume losses

    // EQ -----------------
    float bassBoost_dB = 0.0;
    float midBoost_dB = 0.0;
    float trebleBoost_dB = 0.0;

    bool EQdisabled; // true if bassBoost/midBoost/trebleBoost are all at zero

    double trackPeak = 0.0; // always calculated
    bool normalizeTrack = false; // true if user preference said to normalize (based on PEAK)

    // INTELLIGIBILITY BOOST ----------
    float intelligibilityBoost_fKHz = 1.6;
    float intelligibilityBoost_widthOctaves = 2.0;
    float intelligibilityBoost_dB = 0.0;
    bool  intelligibilityBoost_enabled = false;

    QMutex m_filterParameterMutex;
    biquad_section<float> bq[4];
    iir_filter<float> *filter;   // filter initialization (also holds context between apply calls), for mono and L stereo
    iir_filter<float> *filterR;  // filter initialization (also holds context between apply calls), for R stereo only

    // PITCH/TEMPO ============
    QMutex m_soundTouchMutex;
    SoundTouch soundTouch;  // SoundTouch
    float tempoSpeedup_percent = 0.0;
    float pitchUp_semitones    = 0.0;
    bool clearSoundTouch = false;

private:
    unsigned int m_volume;
    double       m_pan = 0.0; // currently MIX is not used, so make sure it's set to zero
    bool         m_mono;  // true when Force Mono is on

    double       m_peakLevelL_mono;     // for VU meter
    double       m_peakLevelR;          // for VU meter
    bool         m_resetPeakDetector;

    unsigned int currentState;
    bool         activelyPlaying;

    unsigned int   playPosition_frames;
    double       loopFrom_sec;  // when both From and To are zero, that means "no looping"
    double       loopTo_sec;

    float       processedData[4 * 8192];
    float       processedDataR[4 * 8192];
#ifdef USE_JUCE
    float * const dataToReferTo[2] = {processedData, processedDataR}; // array of pointers to the float data
    juce::AudioPluginInstance *pLoudMaxPluginRaw;
    int loudMaxDrainFramesRemaining = 0; // when > 0 and stopped, feed silence to LoudMax so its meters drain to -Inf
    // bool fadeIsStop; // true, if we're using FadeToPause to Stop playback
#endif

    unsigned int numProcessedFrames;   // number of frames in the processedData array that are VALID
    unsigned int sourceFramesConsumed; // number of source (input) frames used to create those processed (output) frames

    bool newFilterNeeded;
    bool threadDone;
};

extern PlayerThread myPlayer;  // singleton, defined in audiodecoder.cpp

#endif // PLAYERTHREAD_H
