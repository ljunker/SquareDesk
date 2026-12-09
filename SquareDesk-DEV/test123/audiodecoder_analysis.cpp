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

// AudioDecoder: analysing a song with vamp -- section (segment) detection, beat and bar
//   detection and its cache, snapping to beats and bars, and the waveform.

#include "playerthread.h"   // includes, macros, and the PlayerThread class

// BEAT/BAR DETECTION =======
// NOTE: wav_file.h contains function definitions, so it must be included by exactly one .cpp file
#include "wav_file.h"


// ========================================================================================================================
// ========================================================================================================================
// set to 0 to persist the in/out files to/from vamp, for debugging purposes
// WARNING: These will be persisted in "/Users/mpogue", which is probably not where you want them.
#define USETEMPFILES 1

// ========================================================================================================================
QString AudioDecoder::makeExternalAudioFile(QString WAVfilename) {
    // makes an audio file on disk, for external processing with VAMP (beat/bar detection or segmentation)
    //  returns the pathname to that file (it might be a temp file or the one specified)
    // qDebug() << "makeExternalAudioFile" << WAVfilename;

    // CREATE MONO VERSION OF AUDIO DATA -------------------------------------
    unsigned char *p_data = (unsigned char *)(m_data->data());
    unsigned int framesInSong = m_data->size()/myPlayer.getBytesPerFrame(); // pre-mixdown is 2 floats per frame = 8
    const float *songPointer = (const float *)p_data;  // these are floats, range: -1.0 to 1.0

    float *monoBuffer = new float[framesInSong];

    for (unsigned int i = 0; i < framesInSong; i++) {
        monoBuffer[i] = 0.5*(songPointer[2*i] + songPointer[2*i+1]); // mixdown ENTIRE SONG to mono
    }

    t->elapsed(__LINE__); // toMono takes 11ms

#ifdef BEATBARTIMINGMEASUREMENT
    if (beatBarTimer.isValid()) beatBarMono_ms = beatBarTimer.elapsed();
#endif

    // LOW PASS FILTER IT, TO ELIMINATE THE CHUCK of BOOM-CHUCK -------------------------------------
    biquad_section<float> bq[] = { biquad_lowpass(1500.0 / ((double)(SAMPLE_RATE)), 0.5) };
    iir_filter<float> filter(iir_params<float>(bq, 1));
    filter.apply(monoBuffer, framesInSong);   // NOTE: applies IN PLACE

    t->elapsed(__LINE__); // LPF takes 57ms

#ifdef BEATBARTIMINGMEASUREMENT
    if (beatBarTimer.isValid()) beatBarLPF_ms = beatBarTimer.elapsed();
#endif

// WRITE MONO VERSION OF FILE OUT TO DISK -------------------------------------
    // Make a temp file name (or not) -----------
#if USETEMPFILES==1
    QTemporaryFile temp1;           // use a temporary file
    bool errOpen = temp1.open();    // this creates the WAV file
    WAVfilename = temp1.fileName(); // the open created it, if it's a temp file
    temp1.setAutoRemove(false);  // don't remove it until after we process it asynchronously

    // qDebug() << "WAVfilename: " << WAVfilename;

    if (!errOpen) {
        qDebug() << "ERROR: beatBarDetection could not open temporary WAV file!" << WAVfilename;
        delete[] monoBuffer;
        return("error: beatBarDetection could not open temporary WAV file!"); // ERROR
    }
#else
    QFile temp1(WAVfilename);  // use a file in a known location
    if (!temp1.open(QIODevice::WriteOnly)) {
        qDebug() << "ERROR: beatBarDetection could not open temporary WAV file!" << WAVfilename;
        delete[] monoBuffer;
        return("error: beatBarDetection could not open temporary WAV file!");
    }
#endif

    // qDebug() << "Temp WAV filename: " << WAVfilename;

    WAV_FILE_INFO wavInfo2 = wav_set_info(SAMPLE_RATE, framesInSong,1,16,2,1);   // assumes 44.1KHz sample rate, floats, range: -1.0 to 1.0
    wav_write_file_float1(monoBuffer, WAVfilename.toStdString().c_str(), wavInfo2, framesInSong);   // write entire song as mono to a file

    delete[] monoBuffer;  // we don't need the data anymore (until we decide to call the library directly, instead of via QProcess)

    t->elapsed(__LINE__); // write WAV file takes 484ms (these can be pretty big, 27Mb or so)

#ifdef BEATBARTIMINGMEASUREMENT
    if (beatBarTimer.isValid()) beatBarWAV_ms = beatBarTimer.elapsed();
#endif

    return(WAVfilename);
}

// ========================================================================================================================
QString AudioDecoder::runVamp(QString whichModule, QString WAVfilename, QString resultsFilename) {
    // qDebug() << "runVamp" << whichModule << WAVfilename << resultsFilename;

    QString pathNameToVamp(QCoreApplication::applicationDirPath());
    pathNameToVamp.append("/vamp-simple-host");

    // qDebug() << "VAMP path: " << pathNameToVamp;

    if (!QFileInfo::exists(pathNameToVamp) ) {
#if !defined(Q_OS_LINUX)
        QMessageBox msgBox;
        msgBox.setText(QString("ERROR: Could not find Vamp executable.<P>Snapping is disabled."));
        msgBox.setStandardButtons(QMessageBox::Ok);
        msgBox.setDefaultButton(QMessageBox::Ok);
        msgBox.exec();
#endif
        return("error: vamp does not exist"); // ERROR, VAMP DOES NOT EXIST
    }

    t->elapsed(__LINE__);

#if USETEMPFILES==1
    QUuid uuid = QUuid::createUuid();
    QString resultsFilenameTemp = QDir::toNativeSeparators(QDir::tempPath() + "/" + qApp->applicationName().replace(" ", "") + "_" + uuid.toString(QUuid::WithoutBraces) + ".txt");
    resultsFilename = resultsFilenameTemp;
#endif

    // qDebug() << "runVamp:" << whichModule << resultsFilename;

    if (whichModule == "beatbardetect") {
        vamp.disconnect();  // disconnect all previous connections, so we can start up a new one below (just one)

        QString workDir = QCoreApplication::applicationDirPath();
        vamp.setWorkingDirectory(workDir);
        // qDebug() << "working dir: " << workDir;

        // vamp.setStandardOutputFile("/Users/mpogue/beatDetect.so.txt"); // DEBUG
        // vamp.setStandardErrorFile("/Users/mpogue/beatDetect.se.txt");  // DEBUG

        vamp.start(pathNameToVamp, QStringList() << "-s" << "qm-vamp-plugins:qm-barbeattracker" << WAVfilename << "-o" << resultsFilename);

        if (vamp.waitForStarted()) {
            // qDebug() << "beatbardetect process started successfully.";
        } else {
            qDebug() << "beatbardetect process didn't start successfully.";
        }

#ifdef BEATBARTIMINGMEASUREMENT
        if (beatBarTimer.isValid()) beatBarVampStart_ms = beatBarTimer.elapsed();
#endif

        // // SYNCHRONOUS: wait for vamp to finish
        // if (vamp.waitForFinished()) {
        //     qDebug() << "beatbardetect FINISHED";
        // } else {
        //     qDebug() << "beatbardetect ERROR"; // timed out, or error, or already finished
        //     return("noResultsAvailable");
        // }
        // qDebug() << "Process finished.";
    } else if (whichModule == "segmentdetect") {
        // NOTE this code is not used anymore, I think.  The mainwindow_bulk code is now what does this, even if just one file.
        vampSegment.disconnect();  // disconnect all previous connections, so we can start up a new one below (just one)

        QString workDir = QCoreApplication::applicationDirPath();
        vampSegment.setWorkingDirectory(workDir);
        // qDebug() << "SEGMENT working dir: " << workDir;

        // vampSegment.setStandardOutputFile("/Users/mpogue/beatDetect.so.txt");  // DEBUG
        // vampSegment.setStandardErrorFile("/Users/mpogue/beatDetect.se.txt");   // DEBUG

        vampSegment.start(pathNameToVamp, QStringList() << "-s" << "segmentino:segmentino" << WAVfilename << "-o" << resultsFilename);

        if (vamp.waitForStarted()) {
            qDebug() << "segmentdetect process started successfully.";
        } else {
            qDebug() << "segmentdetect process didn't start successfully.";
        }

        // // SYNCHRONOUS: wait for vamp to finish
        // if (vamp.waitForFinished()) {
        //     qDebug() << "segmentdetect FINISHED";
        // } else {
        //     qDebug() << "segmentdetect ERROR"; // timed out, or error, or already finished
        //     return("noResultsAvailable");
        // }
    }

    return(resultsFilename); // return where we will put the results (when it is finished)
}

// ========================================================================================================================
// splits the patter record into segments, for better loop creation
int AudioDecoder::segmentDetection() {
    // NOTE: this can only be called after the file is completely loaded into memory!
    // returns -1 if no vamp

    QString infile = makeExternalAudioFile("/Users/mpogue/segmentDetect.wav");                              // last argument used only if USETEMPFILES is 0
    // qDebug() << "***** segmentDetection" << infile;

    QString resultsFilename = runVamp("segmentdetect", infile, "/Users/mpogue/segmentDetect.results.txt");  // last argument used only if USETEMPFILES is 0


    if (resultsFilename.contains("error")) {
        qDebug() << "ERROR IN SEGMENT DETECTION: " << infile << resultsFilename;
        return(-1);
    }

    QObject::connect(&vampSegment, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
                     [=](int exitCode, QProcess::ExitStatus exitStatus)
                     {
                         // qDebug() << "***** VAMP SEGMENTATION FINISHED:" << exitCode << exitStatus;

                         if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                             // READ IN THE RESULTS, AND SETUP THE SEGMENT MAPs =====================

                             // qDebug() << "Processing:" << resultsFilename;

                             QFile resultsFile(resultsFilename);
                             if (!resultsFile.open(QFile::ReadOnly | QFile::Text)) {
                                 qDebug() << "ERROR 7: Could not open results of Vamp from file:" << resultsFilename;
                                 return; // ERROR from lambda
                             }
                             // qDebug() << "OPEN SUCCEEDED:" << resultsFilename;

                             QTextStream in(&resultsFile);
                             for (QString line = in.readLine(); !line.isNull(); line = in.readLine()) {
                                 // example: "168960,945152: 2 B"
                                 QStringList p1 = line.split(":");              // [0] = "168960,945152", [1] = " 2 B"
                                 QStringList p2 = p1[0].split(",");             // [0] = 168960, [1] = 945152
                                 QStringList p3 = p1[1].trimmed().split(" ");   // [0] = "2", [1] "B"

                                 bool ok1;
                                 unsigned long start_s    = p2[0].toULong(&ok1);    // start of segment, in samples
                                 //unsigned long duration_s = p2[1].toULong(&ok2);    // duration of segment, in samples
                                 QString segmentName = p3[1][0];                    // name, e.g. "A", "B", "N", etc. (NOTE: N7 --> N)

                                 // qDebug() << "Line: " << line << start_s << segmentName;

                                 if (ok1) {
                                     // qDebug() << "OK" << line;
                                     segmentMap.push_back(start_s/((double)(SAMPLE_RATE))); // time_sec
                                     segmentMapName.push_back(segmentName); // "A", "B", "N", etc.
                                 } else {
                                     qDebug() << "ERROR IN CONVERSION: " << line << ok1;
                                 }
                             }

                             resultsFile.close();  // done with it, so close it

                             // qDebug() << "segmentMap:" << segmentMap;
                             // qDebug() << "segmentMapName:" << segmentMapName;

#if USETEMPFILES==1
                             // delete the temp files
                             QFile WAVfile(infile);
                             if (!WAVfile.remove()) {
                                 qDebug() << "ERROR: Had trouble removing the WAV file:" << WAVfile.fileName();
                                 return; // ERROR from lambda
                             }

                             if (!resultsFile.remove()) {
                                 qDebug() << "ERROR: Had trouble removing the RESULTS file:" << resultsFile.fileName();
                                 return; // ERROR from lambda
                             }
#endif
                             t->elapsed(__LINE__);
                         } else {
                             qDebug() << "ERROR: BAD EXIT FROM VAMP: " << exitCode << exitStatus;
                             return; // ERROR from lambda
                         }

                         return;  // NO ERROR from lambda
                     });

    return(0);
}

// ========================================================================================================================
// #1662: beat/bar detection results cache
//   Cache files live in <musicRoot>/.squareDesk/beatCache/<relativePath>.beatResults.txt and hold a 3-line
//   validity header ('#' lines: version, source file size, source file mtime) followed by the raw vamp output.
//   Any mismatch or parse problem is just a cache miss: we recompute and overwrite.
//   Bump BEATCACHE_VERSION whenever the detection pipeline changes (LPF cutoff, plugin, file format, ...),
//   which automatically invalidates all previously cached results.
#define BEATCACHE_VERSION 1

QString AudioDecoder::beatBarCacheFilename() {
    if (musicRootPath.isEmpty() || !currentlyLoadedFilename.startsWith(musicRootPath)) {
        return(QString()); // not under the music root, so not cacheable
    }
    return(QString(currentlyLoadedFilename).replace(musicRootPath, musicRootPath + "/.squareDesk/beatCache") + ".beatResults.txt");
}

bool AudioDecoder::parseBeatResultsFile(const QString &filename) {
    // reads vamp qm-barbeattracker output (samplenum: beatnum) into beatMap/measureMap,
    //   skipping any '#' header lines (present in cache files, absent in raw vamp output)
    QFile resultsFile(filename);
    if (!resultsFile.open(QFile::ReadOnly | QFile::Text)) {
        qDebug() << "ERROR 7: Could not open results of Vamp from file:" << filename;
        return(false);
    }

    QTextStream in(&resultsFile);
    for (QString line = in.readLine(); !line.isNull(); line = in.readLine()) {
        if (line.startsWith("#")) {
            continue;
        }
        QStringList pieces = line.split(":");
        if (pieces.size() < 2) {
            qDebug() << "ERROR IN CONVERSION: " << line;
            continue;
        }
        bool ok1, ok2;
        unsigned long sampleNum = pieces[0].toULong(&ok1);
        unsigned int beatNum = pieces[1].trimmed().toUInt(&ok2);
        // qDebug() << "Line: " << line << sampleNum << beatNum;

        if (ok1 && ok2) {
            // qDebug() << "OK" << line;
            beatMap.push_back(sampleNum/((double)(SAMPLE_RATE))); // time_sec
            if (beatNum == 1) {
                measureMap.push_back(sampleNum/((double)(SAMPLE_RATE))); // time_sec for beat 1's of each measure (NOTE: TODO assumes 4/4 time for all!)
            }
        } else {
            qDebug() << "ERROR IN CONVERSION: " << line << ok1 << ok2;
        }
    }
    resultsFile.close();

    return(!beatMap.empty());
}

bool AudioDecoder::loadBeatMapFromCache() {
    QString cacheFilename = beatBarCacheFilename();
    if (cacheFilename.isEmpty() || !QFileInfo::exists(cacheFilename)) {
        return(false);
    }

    QFile cacheFile(cacheFilename);
    if (!cacheFile.open(QFile::ReadOnly | QFile::Text)) {
        return(false);
    }
    QTextStream in(&cacheFile);
    QString versionLine = in.readLine();
    QString sizeLine    = in.readLine();
    QString mtimeLine   = in.readLine();
    cacheFile.close();

    QFileInfo sourceInfo(currentlyLoadedFilename);
    if (versionLine != QString("# beatCacheVersion=%1").arg(BEATCACHE_VERSION) ||
        sizeLine    != QString("# sourceSize=%1").arg(sourceInfo.size()) ||
        mtimeLine   != QString("# sourceMtime=%1").arg(sourceInfo.lastModified().toMSecsSinceEpoch())) {
        return(false); // stale (source file or pipeline changed) or damaged: recompute and overwrite
    }

    return(parseBeatResultsFile(cacheFilename));
}

void AudioDecoder::saveBeatMapToCache(QString vampResultsFilename) {
    QString cacheFilename = beatBarCacheFilename();
    if (cacheFilename.isEmpty()) {
        return;
    }

    QFile resultsFile(vampResultsFilename);
    if (!resultsFile.open(QFile::ReadOnly)) {
        qDebug() << "BEATBAR CACHE: could not read vamp results to cache them:" << vampResultsFilename;
        return;
    }
    QByteArray results = resultsFile.readAll();
    resultsFile.close();

    QDir().mkpath(QFileInfo(cacheFilename).absolutePath()); // make sure e.g. .squareDesk/beatCache/patter exists

    // QSaveFile, not QFile: written to a temp file and atomically renamed into place by
    //   commit(), so a crash part way through can never leave a truncated .beatResults.txt
    //   whose 3-line validity header looks good but whose beat data is incomplete. (Issue #1685)
    QSaveFile cacheFile(cacheFilename);
    if (!cacheFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qDebug() << "BEATBAR CACHE: could not write cache file:" << cacheFilename;
        return;
    }
    QFileInfo sourceInfo(currentlyLoadedFilename);
    QTextStream out(&cacheFile);
    out << "# beatCacheVersion=" << BEATCACHE_VERSION << "\n";
    out << "# sourceSize="       << sourceInfo.size() << "\n";
    out << "# sourceMtime="      << sourceInfo.lastModified().toMSecsSinceEpoch() << "\n";
    out << results;

    out.flush();         // push the QTextStream's buffer into the QSaveFile...
    cacheFile.commit();  // ...then atomically rename the temp file into place
}

// ========================================================================================================================
int AudioDecoder::beatBarDetection() {
// NOTE: this can only be called after the file is completely loaded into memory!
// returns -1 if no vamp

#ifdef BEATBARTIMINGMEASUREMENT
    beatBarTimer.start();
    beatBarMono_ms = beatBarLPF_ms = beatBarWAV_ms = beatBarVampStart_ms = 0;
#endif

    // #1662: if we have a valid cached result for this song, use it and skip the whole vamp pipeline
    if (loadBeatMapFromCache()) {
#ifdef BEATBARTIMINGMEASUREMENT
        // qDebug().noquote() << QString("BEATBAR CACHE HIT: \"%1\" load=%2ms").arg(currentlyLoadedFilename).arg(beatBarTimer.elapsed());
#endif
        emit beatMapReady();  // #1604: tell listeners they can query beat/bar alignment now
        return(0);
    }

    QString infile = makeExternalAudioFile("/Users/mpogue/beatDetect.wav");
    // qDebug() << "***** beatBarDetection: " << infile;

    QString resultsFilename = runVamp("beatbardetect", infile, "/Users/mpogue/beatDetect.results.txt"); // last argument used only if USETEMPFILES is 0

    // TEST: ./vamp-simple-host -s qm-vamp-plugins:qm-barbeattracker hawk_LPF1500.wav -o beats.lpf1500.txt

    // TO BUILD VAMP ON MAC OS X:
    //   add "." to path list on PluginHostAdapter.cpp:L87  <-- this allows the vamp-simple-host to find the .dylib, if in the same folder as the executable
    //   in Makefile.osx, change "./lib/vamp-plugin-sdk/libvamp-sdk.a" to "../vamp-plugin-sdk/libvamp-sdk.a"
    //   NOTE: This will be an X86 executable, that will run on either M1 or X86 Mac
    //
    //   cd qm_vamp-plugins-1.8.0
    //   make -f build/osx/Makefile.osx
    //
    //   cd /Users/mpogue/_____BarBeatDetect/qm-vamp-plugins-1.8.0/lib/vamp-plugin-sdk
    //   make -f build/Makefile.osx
    //
    // TO INSTALL VAMP:
    // cd host
    // cp ../../../qm-vamp-plugins.dylib .
    // ./vamp-simple-host should already be there (because it's built here)
    //
    // Manually copy the dylib and the executable to the folder where the SquareDesk executable lives
    // cp *.dylib /Users/mpogue/clean3/SquareDesk/build-SquareDesk-Qt_6_4_3_for_macOS-Release/test123/SquareDesk.app/Contents/MacOS
    // cp vamp-simple-host /Users/mpogue/clean3/SquareDesk/build-SquareDesk-Qt_6_4_3_for_macOS-Release/test123/SquareDesk.app/Contents/MacOS
    //
    // TEST IT:
    //   cd host   OR cd /Users/mpogue/clean3/SquareDesk/build-SquareDesk-Qt_6_4_3_for_macOS-Release/test123/SquareDesk.app/Contents/MacOS
    //   ./vamp-simple-host -l
    //       should include "." in the path (so we know you got the one we just built)
    //       AND it should list "qm-barbeattracker" (so we know it found the dylib)
    //
    // NOTE: at this point, Vamp and the qm_*.dylib MUST be in the Contents/MacOS folder.  Otherwise we'll get an exit code == 1
    //   because the plugin could not be found.  The "." is relative to our SquareDesk executable, so we can't just put the vamp
    //   executable into Contents/MacOS/vamp .

    // by this point, we know that the Vamp executable exists -----

    // ASYNCHRONOUS: beatMap and measureMap will have non-zero lengths when we're done processing.
    QObject::connect(&vamp, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
                     [=](int exitCode, QProcess::ExitStatus exitStatus)
                     {
        // Q_UNUSED(exitCode)
        // qDebug() << "***** VAMP BEAT DETECTION FINISHED:" << exitCode << exitStatus;

        t->elapsed(__LINE__); // 1600ms to have VAMP process the file

#ifdef BEATBARTIMINGMEASUREMENT
        qint64 beatBarVampDone_ms = beatBarTimer.elapsed();
        Q_UNUSED(beatBarVampDone_ms)
#endif

        if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            // READ IN THE RESULTS, AND SETUP THE BEATMAP AND THE MEASUREMAP =====================

            // qDebug() << "Processing:" << resultsFilename;

            bool parseOK = parseBeatResultsFile(resultsFilename);

            if (parseOK) {
                saveBeatMapToCache(resultsFilename); // #1662: cache the results, so next load of this song skips vamp
                emit beatMapReady();  // #1604: tell listeners they can query beat/bar alignment now
            }

#ifdef BEATBARTIMINGMEASUREMENT
            // one greppable summary line per song, all times in ms; stages are deltas, TOTAL is end-to-end
            qint64 total_ms = beatBarTimer.elapsed();
            double songLen_s = (m_data->size()/myPlayer.getBytesPerFrame())/((double)(SAMPLE_RATE));
            Q_UNUSED(total_ms)
            Q_UNUSED(songLen_s)
            // qDebug().noquote() << QString("BEATBAR TIMING: \"%1\" len=%2s mono=%3ms lpf=%4ms wav=%5ms vampStartup=%6ms vamp=%7ms parse=%8ms TOTAL=%9ms")
            //                           .arg(currentlyLoadedFilename)
            //                           .arg(songLen_s, 0, 'f', 1)
            //                           .arg(beatBarMono_ms)
            //                           .arg(beatBarLPF_ms - beatBarMono_ms)
            //                           .arg(beatBarWAV_ms - beatBarLPF_ms)
            //                           .arg(beatBarVampStart_ms - beatBarWAV_ms)
            //                           .arg(beatBarVampDone_ms - beatBarVampStart_ms)
            //                           .arg(total_ms - beatBarVampDone_ms)
            //                           .arg(total_ms);
#endif

           //  // DEBUG: show me the results -----
           // for (unsigned long i = 0; i < beatMap.size(); i+=4)
           // {
           //     qDebug() << "BEAT:" << beatMap[i] << beatMap[i+1] << beatMap[i+2] << beatMap[i+3];
           // }

           // for (unsigned long i = 0; i < measureMap.size(); i+=4)
           // {
           //     qDebug() << "MEASURE: " << measureMap[i] << measureMap[i+1] << measureMap[i+2] << measureMap[i+3];
           // }

            t->elapsed(__LINE__);

#if USETEMPFILES==1
            // delete the temp files
            QFile WAVfile(infile);
            if (!WAVfile.remove()) {
                qDebug() << "ERROR: Had trouble removing the WAV file:" << WAVfile.fileName();
                return; // ERROR from lambda
            }

            if (!QFile::remove(resultsFilename)) {
                qDebug() << "ERROR: Had trouble removing the RESULTS file:" << resultsFilename;
                return; // ERROR from lambda
            }

#endif
            t->elapsed(__LINE__);
        } else {
            qDebug() << "ERROR: BAD EXIT FROM VAMP: " << exitCode << exitStatus;
            return; // ERROR from lambda
        }

        return;  // NO ERROR from lambda
                     });

    return(0);  // no error from beatBarDetection()
}

// Helper function (only used below in this file)
unsigned int find_closest(const std::vector<double>& sorted_array, double x) {

    auto iter_geq = std::lower_bound(
        sorted_array.begin(),
        sorted_array.end(),
        x
        );

    if (iter_geq == sorted_array.begin()) {
        return 0;
    }

    double a = *(iter_geq - 1);
    double b = *(iter_geq);

    if (fabs(x - a) < fabs(x - b)) {
        return iter_geq - sorted_array.begin() - 1;
    }

    return iter_geq - sorted_array.begin();
}

// -----------------------------------
double AudioDecoder::snapToClosest(double time_sec, unsigned char granularity) {
    // returns -time_sec, if Vamp error of some kind
    // passing in 0.1 means a post-load init (not an actual snap)
//    qDebug() << "AudioDecoder::snapToClosest: " << time_sec;
    if (granularity == GRANULARITY_NONE) {
        // don't bother to calculate the beatMap and measureMap, if snapping is disabled
        return(time_sec);    // no snapping, just return the time we were given
    }

    // SNAPPING IS ON ==============================
    // if no beapMap has been calculated, do it now
    if (beatMap.empty()) {
       // qDebug() << "AudioDecoder::snapToClosest, beatMap is empty, so calculating it now...";
        int maybeError = beatBarDetection(); // calculate both the beatMap and the measureMap

        if (maybeError != 0) {
            return(-time_sec);
        }
    }

    // if it's a post-load init of beat detection (time_sec == 0.0), just return (beatMap will get filled in after 2 sec)
    if (time_sec == 0.1) {
        // 0.1 means post-load init
       // qDebug() << "Post-load init of beat detection...";
        return(0.0);
    }

    // OOPS: if beatMap is empty here, that means that the Vamp executable wasn't found, and we really can't do anything
    if (beatMap.empty()) {
       // qDebug() << "ERROR: beatMap is empty, maybe VAMP could not be run?";
        return(-time_sec);  // no snapping, just return the time we were given (times -1 to signal that Vamp needs to be disabled)
    }

    double result_sec = time_sec;
    unsigned int result_index = 0;

    switch (granularity) {
       case GRANULARITY_NONE:
        // should never get here, we exited early in this case
        qDebug() << "ERROR 122: unexpected GRANULARITY_NONE";
        result_sec = -time_sec;  // error return
        break;
       case GRANULARITY_BEAT:
        result_index = find_closest(beatMap, time_sec);
        result_sec = beatMap[result_index];
        break;
       case GRANULARITY_MEASURE:
        result_index = find_closest(measureMap, time_sec);
        result_sec = measureMap[result_index];
        break;
       default:
        qDebug() << "ERROR 123: unexpected Granularity" << granularity;
        result_sec = -time_sec;  // error return
        break;
    }

//    qDebug() << "AudioDecoder::snapToClosest: " << time_sec << granularity << ", returns: " << result_index << result_sec;
    return(result_sec); // normal return
}

// #1604: loop alignment queries -----------
//   These are pure lookups: unlike snapToClosest(), they never kick off beat detection.
bool AudioDecoder::hasBeatMap() {
    return(!beatMap.empty());
}

bool AudioDecoder::isAlignedToBeat(double time_sec, double tolerance_sec) {
    if (beatMap.empty()) {
        return(false);
    }
    unsigned int i = find_closest(beatMap, time_sec);
    return(fabs(beatMap[i] - time_sec) <= tolerance_sec);
}

bool AudioDecoder::isAlignedToBar(double time_sec, double tolerance_sec) {
    if (measureMap.empty()) {
        return(false);
    }
    unsigned int i = find_closest(measureMap, time_sec);
    return(fabs(measureMap[i] - time_sec) <= tolerance_sec);
}

void AudioDecoder::updateWaveformMap()
{
    waveformMap.clear();

    unsigned char *p_data = (unsigned char *)(m_data->data());
    int totalFramesInSong = m_data->size()/myPlayer.getBytesPerFrame(); // pre-mixdown is 2 floats per frame = 8
    const float *songPointer = (const float *)p_data; // THIS is where the audio data is. They are interleaved floats.  I think.
//    float secondsInSong = totalFramesInSong / ((double)(SAMPLE_RATE));

//    qDebug() << "AudioDecoder::updateWaveformMap" << totalFramesInSong << myPlayer.bytesPerFrame << secondsInSong << WAVEFORMWIDTH; // should be 44.1kHz at this point

//    int framesPerWaveformPixel = totalFramesInSong / WAVEFORMWIDTH; // truncated down, so as not to overrun
    int framesPerWaveformPixel = totalFramesInSong / WAVEFORMSAMPLES; // truncated down, so as not to overrun
    int framesInCurrentPixel = 0;
    float Laccum = 0.0;
    float Raccum = 0.0;
    float result = 0.0; // peak for this audio segment

    float wholeSongPeak = 0.0; // peak for the whole song

#ifdef FINDZEROCROSSINGS
    int zeroCrossingsFound = 0;  // TEST TEST TEST *****
#endif
    for (int i = 0; i < totalFramesInSong; i++) {
        float L = songPointer[2*i + 0];
        float R = songPointer[2*i + 1];

#ifdef FINDZEROCROSSINGS
        // TEST TEST TEST *************************
        float Lplus2 = songPointer[2*(i+2) + 0];

        if ((zeroCrossingsFound < 5) && (L > 0.05) && (Lplus2 <= 0.0)) {
            // we found a negative going zero crossing where the first sample was above 0.05
            qDebug() << "***** Neg ZC @ frame " << i+1; // zc is one AFTER the last L that was above threshold
            zeroCrossingsFound++;
        }

        // TEST TEST TEST *************************
#endif

        // algorithm: MAX
        Laccum = max(Laccum, fabs(L));
        Raccum = max(Raccum, fabs(R));
        result = max(Laccum, Raccum);

        framesInCurrentPixel++;
        if (framesInCurrentPixel >= framesPerWaveformPixel) {
            waveformMap.push_back(result);
            wholeSongPeak = max(wholeSongPeak, result);
            Laccum = Raccum = 0.0;
            framesInCurrentPixel = 0;
        }
    }

    // qDebug() << "wholeSongPeak:" << wholeSongPeak;
    myPlayer.setTrackPeak(wholeSongPeak);
    wholeTrackPeak = wholeSongPeak;

//    qDebug() << "waveformMap: " << waveformMap;
}

#ifdef USE_JUCE
void AudioDecoder::setLoudMaxPlugin(std::unique_ptr<juce::AudioPluginInstance> &p) { // pass by reference
    // qDebug() << "AudioDecoder::setLoudMaxPlugin()";
    myPlayer.setLoudMaxPlugin(p);
}
#endif
