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

#include "playerthread.h"   // includes, macros, and the PlayerThread class

QElapsedTimer timer1;

PlayerThread myPlayer;  // singleton

// ===========================================================================
AudioDecoder::AudioDecoder()
{
//    qDebug() << "In AudioDecoder() constructor";

    connect(&m_decoder, &QAudioDecoder::bufferReady,
            this, &AudioDecoder::bufferReady);
    connect(&m_decoder, QOverload<QAudioDecoder::Error>::of(&QAudioDecoder::error),
            this, QOverload<QAudioDecoder::Error>::of(&AudioDecoder::error));
    connect(&m_decoder, &QAudioDecoder::isDecodingChanged,
            this, &AudioDecoder::isDecodingChanged);
    connect(&m_decoder, &QAudioDecoder::finished,
            this, &AudioDecoder::finished);
    connect(&m_decoder, &QAudioDecoder::positionChanged,
            this, &AudioDecoder::updateProgress);
    connect(&m_decoder, &QAudioDecoder::durationChanged,
            this, &AudioDecoder::updateProgress);

    m_progress = -1.0;
    
    m_data = new QByteArray();      // raw data, starts out at zero size, will be expanded when m_input is append()'ed
    m_input = new QBuffer(m_data);  // QIODevice interface

//    QString t = QString("0x%1").arg((quintptr)(m_data->data()), QT_POINTER_SIZE * 2, 16, QChar('0'));
//    qDebug() << "audio data is at:" << t;

    myPlayer.assignDataAndTotalFrames((unsigned char *)(m_data->data()), 0);

    m_audioSink = 0;                        // nothing yet
    m_currentAudioOutputDeviceName = "";    // nothing yet

    newSystemAudioOutputDevice();  // this will make m_audiosink and m_currentAudioOutputDeviceName valid

    myPlayer.start();  // starts the playback thread (in STOPPED mode)
    myPlayer.setPriority(QThread::TimeCriticalPriority);  // this stops audio dropouts on older X86 macbook when screensaver kicks in

    wholeTrackPeak = 0.0;
}

// Stop the playback thread for good, and make it forget the LoudMax plugin.
//   Call this before anything the thread points at is destroyed. (Issue #1266)
void AudioDecoder::shutdownAudioThread()
{
    myPlayer.stopThread();
#ifdef USE_JUCE
    myPlayer.forgetLoudMaxPlugin();  // only safe now that the thread is stopped
#endif
}

AudioDecoder::~AudioDecoder()
{
    if (myPlayer.isRunning()) {
        myPlayer.Stop();
    }

    // was myPlayer.quit(), which did nothing at all: quit() only unwinds a Qt event loop, and
    //   PlayerThread::run() is a plain while() loop that never calls exec(). The thread ran on
    //   until static destruction, calling processBlock() on a LoudMax plugin that ~MainWindow
    //   had already destroyed. (Issue #1266)
    shutdownAudioThread();

    if (m_data) {
        delete m_data;
    }
    if (m_input) {
        delete m_input;
    }
}

void AudioDecoder::newSystemAudioOutputDevice() {
    // we want a format that will be no resampling for 99% of the MP3 files, but is float for kfr/rubberband processing
    QAudioFormat desiredAudioFormat; // = device.preferredFormat();  // 48000, 2ch, float = WHY?  Why not 16-bit int?  Less memory used.
    desiredAudioFormat.setSampleRate(SAMPLE_RATE);
    desiredAudioFormat.setChannelConfig(QAudioFormat::ChannelConfigStereo);
    desiredAudioFormat.setSampleFormat(QAudioFormat::Float);  // Note: 8 bytes per frame

    myPlayer.setBytesPerFrameAndSampleRate(8,SAMPLE_RATE);

//    qDebug() << "desiredAudioFormat: " << desiredAudioFormat << " )";

    QString defaultADName = QMediaDevices::defaultAudioOutput().description();
//    qDebug() << "newSystemAudioOutputDevice -- LAST AUDIO OUTPUT DEVICE NAME" << m_currentAudioOutputDeviceName << ", CURRENT AUDIO OUTPUT DEVICE NAME: " << defaultADName;

    // Also when there is no sink yet: on a machine with no audio output at all (a server, CI), the
    //   default device's name is "", the same as m_currentAudioOutputDeviceName starts out, and
    //   without a sink the state() call below dereferences nullptr.
    if (m_audioSink == nullptr || defaultADName != m_currentAudioOutputDeviceName) {
        if (m_audioSink != 0) {
            // if we already have an AudioSink, make a new one

            // #1694: the PlayerThread polls this sink every 5ms and writes into the QIODevice that
            //   m_audioSink->start() handed us.  Nothing below takes its mutex, so without this the
            //   swap races the audio thread: it calls bytesFree() on a QAudioSink we are about to
            //   delete, and write()s into the freed ringbuffer QIODevice.  Detaching first takes that
            //   mutex (so we know the audio thread is not inside either call right now) and nulls both
            //   pointers (so it cannot re-enter them until we hand it the new ones at the end of this
            //   function).  decoder.Pause() in the caller is NOT sufficient: it only clears a bool, it
            //   does not wait for the thread to leave the write path.
            myPlayer.detachAudioSinkAndAudioDevice();
            m_audioDevice = nullptr;

            // #1807: reset(), NOT stop().  Every write() from the PlayerThread posts a queued readyRead
            //   call to the main thread, and those calls hold a raw pointer to Qt's internal sink stream.
            //   stop() drains the ringbuffer, so the stream (and its QIODevice) stay alive with their parent
            //   pointer nulled, and an already-posted readyRead is still delivered after we return to the
            //   event loop: null deref in QPlatformAudioEndpointBase::updateStreamIdle().  reset() discards
            //   the ringbuffer, so the stream and its QIODevice are destroyed right here, and Qt purges any
            //   calls still queued to them.  We don't want the old device's buffered audio anyway.
            m_audioSink->reset();
            QAudioSink *oldOne = m_audioSink;
//            qDebug() << "     making a new one atomically...";
            m_audioSink = new QAudioSink(desiredAudioFormat);  // uses the current default audio device, ATOMIC
            delete oldOne;
        } else {
//            qDebug() << "     making a new one for the first time...";
            m_audioSink = new QAudioSink(desiredAudioFormat);  // uses the current default audio device, ATOMIC
        }
        m_currentAudioOutputDeviceName = defaultADName;    // assuming that succeeded, this is the one we are sending audio to
    }

    // qDebug() << "m_audioSink state = " << m_audioSink->state();
    if (m_audioSink->state() == QAudio::StoppedState) {
        // start it again only if it was Stopped (this prevents a crash when coming back from sleep or back into clamshell mode)
        //   when it crases, m_audioDevice was set to nullptr.  Don't try to start when it's already started!
        m_audioDevice = m_audioSink->start();  // do write() to this to play music
    }

    m_audioBufferSize = m_audioSink->bufferSize();
//    qDebug() << "BUFFER SIZE: " << m_audioBufferSize;

    m_decoder.setAudioFormat(desiredAudioFormat);

    // give the data pointers to myPlayer
    myPlayer.assignAudioDeviceAudioSinkAndZeroBufferSize(m_audioDevice, m_audioSink);
}


void AudioDecoder::setSource(const QString &fileName, const QString &rootPath)
{
    currentlyLoadedFilename = fileName; // .replace(musicRootPath,"");
    musicRootPath = rootPath;

    if (m_decoder.isDecoding()) {
//        qDebug() << "*** had to stop decoding...";
        m_decoder.stop();
    }
    if (m_input->isOpen()) {
//        qDebug() << "*** had to close m_input...";
        m_input->close();
    }
    if (!m_data->isEmpty()) {
//        qDebug() << "*** had to throw away m_data...";
        delete(m_data);  // throw the whole thing away
        m_data = new QByteArray();
        m_input->setBuffer(m_data); // and make a new one (empty)
    }
//    qDebug() << "***** m_input now has " << m_input->size() << " bytes (should be zero).";
    m_decoder.setSource(QUrl::fromLocalFile(fileName));
//    qDebug() << "***** back from setSource()";
}

void AudioDecoder::start()
{
//    qDebug() << "AudioDecoder::start -- starting to decode...";
    if (!m_input->isOpen()) {
//        qDebug() << "\thad to open m_input...";
        m_input->open(QIODeviceBase::ReadWrite);
    }
    m_progress = -1;  // reset the progress bar to the beginning, because we're about to start.
    timer1.start();
    BPM = -1.0;  // -1 means "no BPM yet"
    m_decoder.start(); // starts the decode process
}

void AudioDecoder::stop()
{
//    qDebug() << "stopping...";
    m_decoder.stop();
//    m_input->close();
}

QAudioDecoder::Error AudioDecoder::getError()
{
//    qDebug() << "getError...";
    return m_decoder.error();
}

void AudioDecoder::bufferReady()
{
//    qDebug() << "audioDecoder::bufferReady";
    // read a buffer from audio decoder
    QAudioBuffer buffer = m_decoder.read();
    if (!buffer.isValid()) {
        return;
    }
    
    m_input->write(buffer.constData<char>(), buffer.byteCount());  // append bytes to m_input

//    // Force Mono is ON, so let's mixdown right here, and write a single array of float to the m_input
//    unsigned int numFrames = buffer.byteCount()/(2*myPlayer.bytesPerFrame); // this is the PRE-mixdown bytesPerFrame, which is 2X
//    float * outArray = new float[numFrames];
//    const float *inArray = (const float *)(buffer.constData<char>());
//    for (unsigned int i = 0; i < numFrames; i++) {
//        outArray[i] = (0.5*inArray[2*i]) + (0.5*inArray[2*i + 1]); // mixdown
//    }

//    m_input->write((const char *)outArray, buffer.byteCount()/2);  // append to m_input (half the number of bytes because 1 channel now)

//    delete [] outArray;
}

void AudioDecoder::error(QAudioDecoder::Error error)
{
//    qDebug() << "audiodecoder:: error";
    switch (error) {
    case QAudioDecoder::NoError:
        return;
    case QAudioDecoder::ResourceError:
        qDebug() << "Resource error";
        break;
    case QAudioDecoder::FormatError:
        qDebug() << "Format error";
        break;
    case QAudioDecoder::AccessDeniedError:
        qDebug() << "Access denied error";
        break;
    case QAudioDecoder::NotSupportedError:
        qDebug() << "Service missing error";
        break;
    }

//    emit done();  // I'm not sure that this is right, so commenting out.
}

void AudioDecoder::isDecodingChanged(bool isDecoding)
{
    if (isDecoding) {
//        qDebug() << "Decoding...";
    } else {
//        qDebug() << "Decoding stopped...";
    }
}

float AudioDecoder::BPMsample(float sampleStart_sec, float sampleLength_sec, float BPMbase, float BPMtolerance) {
    // returns BPM if in range
    // return zero if not in range

    unsigned char *p_data = (unsigned char *)(m_data->data());
    myPlayer.assignDataAndTotalFrames(p_data,  m_data->size()/myPlayer.getBytesPerFrame()); // pre-mixdown is 2 floats per frame = 8
//    qDebug() << "** AudioDecoder::BPMsample totalFramesInSong: " << myPlayer.totalFramesInSong;  // TODO: this is really frames

//    qDebug() << "BPMsample: " << m_data->size()/myPlayer.bytesPerFrame << p_data;

    return(estimateBPM((const float *)p_data, myPlayer.getTotalFramesInSong(),
                       sampleStart_sec, sampleLength_sec, BPMbase, BPMtolerance));
}

// The BPM detection itself, on 44.1kHz interleaved stereo float frames.  Static, so that
//   Audition (issue #1817) can run exactly the same detection on its own decoded copy of a song.
float AudioDecoder::estimateBPM(const float *songPointer, unsigned int totalFrames,
                                float sampleStart_sec, float sampleLength_sec, float BPMbase, float BPMtolerance) {
    // returns BPM if in range
    // return zero if not in range

    float finalBPMresult;

    // BPM detection -------
    //   this estimate will be based on mono mixed-down samples from T={30,40} sec
    float sampleEnd_sec = sampleStart_sec + sampleLength_sec;
    float songLength_sec = ((double)(totalFrames))/(double)(SAMPLE_RATE);

    // if song is longer than 40, end_sec will be 40; else end_sec will be the end of the song.
    float end_sec = (songLength_sec >= sampleEnd_sec ? sampleEnd_sec : songLength_sec);

    // if end_sec going backward by sampleLength is within the song, then use that point for the start_sec
    //   else, just use the start of the song
    float start_sec = (end_sec - sampleLength_sec > 0.0 ? end_sec - sampleLength_sec : 0.0 );

    unsigned int offsetIntoSong_samples = SAMPLE_RATE * start_sec;            // start looking at time T = 10 sec
    unsigned int numSamplesToLookAt = SAMPLE_RATE * (end_sec - start_sec);    //   look at 10 sec of samples

    //    qDebug() << "***** BPM DEBUG: " << songLength_sec << start_sec << end_sec << offsetIntoSong_samples << numSamplesToLookAt;

    // ==================
    float *monoBuffer = new float[numSamplesToLookAt];

    for (unsigned int i = 0; i < numSamplesToLookAt; i++) {
        // mixdown to mono
        monoBuffer[i] = 0.5*songPointer[2*(i+offsetIntoSong_samples)] + 0.5*songPointer[2*(i+offsetIntoSong_samples)+1];
    }

    MiniBPM BPMestimator(((double)(SAMPLE_RATE)));
    BPMestimator.setBPMRange(BPMbase-BPMtolerance, BPMbase+BPMtolerance);  // limited range for square dance songs, else use percent
    finalBPMresult = BPMestimator.estimateTempoOfSamples(monoBuffer, numSamplesToLookAt); // 10 seconds of samples

//    qDebug() << "finalBPMresult: " << finalBPMresult;

    if (end_sec - start_sec < 10.0) {
        // if we don't have enough song left to really know what the BPM is, just say "I don't know"
        finalBPMresult = 0.0;
    }

    delete[] monoBuffer;

    return finalBPMresult;
}

void AudioDecoder::finished()
{
//    qDebug() << "AudioDecoder::finished()" << m_decoder.isDecoding();
//    qDebug() << "Decoding progress:  100%; m_input:" << m_input->size() << " bytes, m_data:" << m_data->size() << " bytes";
//    qDebug() << timer1.elapsed() << "milliseconds to decode";  // currently about 250ms to fully read in, decode, and save to the buffer.

    if ((m_input->size() == 0) && (m_data->size() == 0)) {
        // if really it's just getting started, just return, and finished() will be called a second time.
        //  This seems to me to be a bug that was introduced in Qt6.5 .
//        qDebug() << "***** IGNORING FINISHED(), BECAUSE IT'S NOT REALLY FINISHED";
        return;
    }

    t = new PerfTimer("AudioDecoder", __LINE__);
    t->start(__LINE__);

    BPM = BPMsample(60,30,125,15);  // this was the best compromise, now gets almost all of the problematic songs right

    t->elapsed(__LINE__); // 74ms

//    qDebug() << "======================================================";
//    qDebug() << "AudioDecoder::finished is calling beatBarDetection...";

    beatMap.clear();  // when a new audio file is loaded, it has no beatMap or measureMap calculated yet
    measureMap.clear();
//    beatBarDetection(); // NOTE: can only call this when the audio is completely in memory, this calculates beatMap and measureMap

    t->elapsed(__LINE__); // 583ms, so starting up the process takes about 0.6sec every time a song is loaded

    updateWaveformMap();

    emit done(currentlyLoadedFilename); // triggers haveDuration, which invokes haveDuration2, which initiates beat detection and power/max detection (ONLY if enabled).
}

void AudioDecoder::updateProgress()
{
    qint64 position = m_decoder.position();
    qint64 duration = m_decoder.duration();
    qreal progress = m_progress;
    if (position >= 0 && duration > 0)
        progress = position / (qreal)duration;

    if (progress >= m_progress + 0.1) {
//        qDebug() << "Decoding progress: " << (int)(progress * 100.0) << "%; m_input:" << m_input->size() << " bytes, m_data:" << m_data->size() << " bytes";
        m_progress = progress;
    }
}

// --------------------------------------------------------------------------------
void AudioDecoder::Play() {
//    qDebug() << "AudioDecoder::Play";

    QString defaultADName = QMediaDevices::defaultAudioOutput().description();
//    qDebug() << "AudioDecoder::Play -- LAST AUDIO OUTPUT DEVICE NAME" << m_currentAudioOutputDeviceName << ", CURRENT AUDIO OUTPUT DEVICE NAME: " << defaultADName;

    if (defaultADName != m_currentAudioOutputDeviceName) {
//        qDebug() << "AudioDecoder::Play -- making a new audio output device";
        newSystemAudioOutputDevice();
    }

    myPlayer.Play();
}

void AudioDecoder::Pause() {
//    qDebug() << "AudioDecoder::Pause";
    myPlayer.Pause();
}

void AudioDecoder::Stop() {  // FIX: why are there 2 of these, stop and Stop?
//    qDebug() << "AudioDecoder::Stop";
    myPlayer.Stop();
}

bool AudioDecoder::isPlaying() {
    return(getCurrentState() == BASS_ACTIVE_PLAYING);
}

void AudioDecoder::setVolume(unsigned int v) {
    myPlayer.setVolume(v);
}

void AudioDecoder::setPan(double p) {
    myPlayer.setPan(p);
}

void AudioDecoder::setMono(bool on) {
    myPlayer.setMono(on);
}

void AudioDecoder::setStreamPosition(double p) {
    myPlayer.setStreamPosition(p);
}

double AudioDecoder::getStreamPosition() {
    return(myPlayer.getStreamPosition());
}

double AudioDecoder::getStreamLength() {
    return(((double)(myPlayer.getTotalFramesInSong()))/((double)(SAMPLE_RATE)));
}

unsigned char AudioDecoder::getCurrentState() {
    unsigned int currentState = myPlayer.getCurrentState();
    return(currentState);
}

void AudioDecoder::setBassBoost(float b) {
    myPlayer.setBassBoost(b);
}

void AudioDecoder::setMidBoost(float m) {
    myPlayer.setMidBoost(m);
}

void AudioDecoder::setTrebleBoost(float t) {
    myPlayer.setTrebleBoost(t);
}

void AudioDecoder::setNormalizeTrack(bool b) {
    myPlayer.setNormalizeTrack(b);
}

double AudioDecoder::getWholeTrackPeak() {
    return(wholeTrackPeak);
}

void AudioDecoder::SetIntelBoost(unsigned int which, float val) {
    myPlayer.SetIntelBoost(which, val);
}

void AudioDecoder::SetIntelBoostEnabled(bool enable) {
    myPlayer.SetIntelBoostEnabled(enable);
}

void AudioDecoder::SetPanEQVolumeCompensation(float val) {
    myPlayer.SetPanEQVolumeCompensation(val);
}


double AudioDecoder::getBPM() {
    return (BPM);  // -1 = no BPM yet, 0 = out of range or undetectable, else returns a BPM
}

// ------------------------------------------------------------------
void AudioDecoder::setTempo(float newTempoPercent)
{
//    qDebug() << "AudioDecoder::setTempo: " << newTempoPercent << "%";
    myPlayer.setTempo(newTempoPercent);
}

// ------------------------------------------------------------------
void AudioDecoder::setPitch(float newPitchSemitones)
{
//    qDebug() << "AudioDecoder::setPitch: " << newPitchSemitones << " semitones";
    myPlayer.setPitch(newPitchSemitones);
}

// ------------------------------------------------------------------
void AudioDecoder::setLoop(double fromPoint_sec, double toPoint_sec)
{
//    qDebug() << "AudioDecoder::SetLoop: (" << fromPoint_sec << "," << toPoint_sec << ")";
    myPlayer.setLoop(fromPoint_sec, toPoint_sec);
}

void AudioDecoder::clearLoop()
{
//    qDebug() << "AudioDecoder::ClearLoop";
    myPlayer.clearLoop();
}

double AudioDecoder::getPeakLevelL_mono() {
    return(myPlayer.getPeakLevelL_mono());
}

double AudioDecoder::getPeakLevelR() {
    return(myPlayer.getPeakLevelR());
}

void AudioDecoder::fadeOutAndPause(float finalVol, float secondsToGetThere) {
    myPlayer.fadeOutAndPause(finalVol, secondsToGetThere);
}

void AudioDecoder::StartVolumeDucking(int duckToPercent, double forSeconds) {
    myPlayer.StartVolumeDucking(duckToPercent, forSeconds);
}

void AudioDecoder::StopVolumeDucking() {
    myPlayer.StopVolumeDucking();
}
