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

// MainWindow: preferences, the startup wizard, first-run setup of the music folder
//   (required folders, templates, reference files, sound effects), and checking for updates.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "clubinfo.h"
#include "startupwizard.h"

using namespace std;



// --------------------------------------------------------
void MainWindow::on_actionPreferences_triggered()
{
    RecursionGuard dialog_guard(inPreferencesDialog);
    trapKeypresses = false;
//    on_stopButton_clicked();  // stop music, if it was playing...
    QHash<QString, KeyAction *> hotkeyMappings;

    AddHotkeyMappingsFromShortcuts(hotkeyMappings);
    AddHotkeyMappingsFromMenus(hotkeyMappings);

    prefDialog = new PreferencesDialog(&soundFXname, this);

    setDynamicPropertyRecursive(prefDialog, "theme", currentThemeString);

    prefsManager.SetHotkeyMappings(hotkeyMappings);
    prefsManager.setTagColors(songSettings.getTagColors());
    prefsManager.populatePreferencesDialog(prefDialog);
    prefDialog->songTableReloadNeeded = false;  // nothing has changed...yet.

    prefDialog->swallowSoundFX = false;  // OK to play soundFX now

    prefDialog->setClubInfoList(songSettings.getClubInfo());   // the first time, seeded from the sessions (issue #1721)
    prefDialog->setSelectedClubId(prefsManager.GetprefsDialogLastClubId());   // the club selected last time

    // modal dialog
    int dialogCode = prefDialog->exec();
    trapKeypresses = true;

    // Remember the selected club, on Cancel too: it's where the user was, not a setting.  A club
    //   added in this visit has no rowid yet; that case is handled after it's saved, below.
    int selectedClubRow = prefDialog->getSelectedClubRow();
    if (selectedClubRow >= 0 && prefDialog->getClubInfoList()[selectedClubRow].id != -1) {
        prefsManager.SetprefsDialogLastClubId(prefDialog->getClubInfoList()[selectedClubRow].id);
    }

    QString oldMusicRootPath = prefsManager.GetmusicPath();

    // the other prefs that change what findMusic() produces (see below, issue #1774)
    bool oldEnableAppleMusic      = prefsManager.GetenableAppleMusic();
    bool oldEnableCuesheetSearch  = prefsManager.GetenableCuesheetSearch();
    bool oldEnableNewFileWatcher  = prefsManager.GetenableNewFileWatcher();
    QString oldAppleMusicSettings = AppleMusicFilter::settingsSignature(prefsManager);  // issue #1805

    // act on dialog return code
    if(dialogCode == QDialog::Accepted) {
        // OK clicked

        // Applying settings can take a noticeable while: the Apple Music library is re-read, the
        //   song table is rebuilt, and the palette slots are reloaded.  Until now that was a
        //   silent pause with the dialog already dismissed and nothing to look at.
        // Add one dot per phase, the same idiom findMusic() uses during a scan, so the pause
        //   visibly makes progress instead of looking frozen.  The phases are NOT equal slices
        //   of time -- they just show forward motion.
        // ExcludeUserInputEvents for the same reason findMusic() uses it: the event loop needs to
        //   run far enough to repaint the status bar, but not far enough to deliver a click that
        //   would re-enter any of this.
        // (issue #1743)
        int applyPhase = 0;
        auto applyProgress = [&]() {
            ui->statusBar->showMessage("Applying settings" + QString(++applyPhase, '.'));
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        };

        applyProgress(); // "." -- settings being written out

        // Save the new value for musicPath --------
        prefsManager.extractValuesFromPreferencesDialog(prefDialog);
        songSettings.setTagColors(prefsManager.getTagColors());

        // #1724: the auto-scroll default changes what EVERY non-overridden cuesheet does, and
        //   changes the auto-scroll button's icon (not just its background) for the open one.
        autoScrollCuesheetsByDefault = prefsManager.Getenableautoscrolllyrics();
        updateAutoScrollButton();
        QHash<QString, KeyAction *> hotkeyMappings = prefsManager.GetHotkeyMappings();
        SetKeyMappings(hotkeyMappings, hotkeyShortcuts);
        updateHotkeyTooltips(); // tooltips reflect the actual current key bindings (issue #1644)
        songSettings.setDefaultTagColors( prefsManager.GettagsBackgroundColorString(), prefsManager.GettagsForegroundColorString());

        QString newMusicRootPath = prefsManager.GetmusicPath();

        if (oldMusicRootPath != newMusicRootPath) {
//            qDebug() << "MUSIC ROOT PATH CHANGED!";
            // before we actually make the change to the music root path,

            // Flush anything the playlistSlotWatcherTimer hasn't written yet, while musicRootPath still
            //   points at the OLD music directory, then empty out the slots.
            // NOTE: as at quit time, we don't ask the user about unsaved 'Untitled playlists' anymore.  We
            //   pass false to clearSlot() so their autosaves stay behind in the OLD music directory, and so
            //   they come back if the user ever switches back to it (issue #1688)
            for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
                if (slotModified[i]) {
                    saveSlotNow(i);
                }
                clearSlot(i, false);  // clear out the slot, mark not modified, and no relPathInSlot
            }

            // and do NOT reload these slots when app restarts
            prefsManager.SetlastPlaylistLoaded("");
            prefsManager.SetlastPlaylistLoaded2("");
            prefsManager.SetlastPlaylistLoaded3("");

            // if the cuesheet was edited, allow last minute save
            maybeSaveCuesheet(2);  // 2 options: don't save or save, no cancel

            // 1) release the lock on the old music directory (if it exists), before we change the music root path
            clearLockFile(oldMusicRootPath);

            musicRootPath = prefsManager.GetmusicPath(); // FROM HERE ON IN, IT'S THE NEW MUSICDIR ---------

            // 2) take a lock on the new music directory
            checkLockFile();

            maybeMakeAllRequiredFolders(); // make all the required folders (if needed) in the NEW musicDir

            maybeInstallSoundFX();
            maybeInstallReferencefiles();

            // 3) TODO: clear out the cuesheet from the UI
            // 4) TODO: clear out the reference tab from the UI and reload
        }

        // USER SAID "OK", SO HANDLE THE UPDATED PREFS ---------------
        musicRootPath = prefsManager.GetmusicPath();

        songSettings.setClubInfo(prefDialog->getClubInfoList());   // issue #1721
        if (selectedClubRow >= 0 && prefDialog->getClubInfoList()[selectedClubRow].id == -1) {
            QList<ClubInfo> savedClubs = songSettings.getClubInfo();   // same order, now with rowids
            if (selectedClubRow < savedClubs.size()) {
                prefsManager.SetprefsDialogLastClubId(savedClubs[selectedClubRow].id);
            }
        }

        clubsChanged();   // the clubs or their schedules may have changed

        // musicDirChanged is true iff a full scan actually ran, i.e. something changed on disk
        //   since the last scan -- the songTable must be reloaded in that case, or the new songs
        //   sit in the pathStack unseen (Issue #1719).
        // Only call findMusic() if a pref that changes what it produces actually changed (issue #1774).
        //   Every other pref just changes how the songTable is drawn, and songTableReloadNeeded
        //   covers those.  Calling it unconditionally reopened the database, re-read the whole
        //   Apple Music library, and rebuilt the treeWidget (collapsing its Apple Music section)
        //   on every OK.
        //   - the music directory: everything must be rescanned (and the database reopened)
        //   - Apple Music on/off: adds or removes the Apple Music tracks and playlists
        //   - ?call search on/off: findMusic() builds or frees the cuesheet search index
        //   - FileWatcher turned ON: pick up songs added while it was off (Issue #1719)
        //   - any Apple Music import setting (filter, Type mapping, Label field): each track's Type,
        //     Label and playlist membership are worked out once, at import, so a change there does
        //     nothing until Apple Music is re-imported.  Without this, the table kept showing Types
        //     from the old mapping, even though the Preferences preview showed the new one
        //     (issue #1805).
        const bool appleMusicSettingsChanged = prefsManager.GetenableAppleMusic()
            && (oldAppleMusicSettings != AppleMusicFilter::settingsSignature(prefsManager));
        bool rescanNeeded = (oldMusicRootPath != newMusicRootPath)
                            || appleMusicSettingsChanged
                            || (oldEnableAppleMusic != prefsManager.GetenableAppleMusic())
                            || (oldEnableCuesheetSearch != prefsManager.GetenableCuesheetSearch())
                            || (!oldEnableNewFileWatcher && prefsManager.GetenableNewFileWatcher());

        // Of those, only these need Apple Music read again.  The ?call search and FileWatcher prefs
        //   don't change anything Apple Music hands us, so findMusic() keeps what it has for those.
        //   A new music root means a new database, which hasn't had its Apple Music rows re-keyed
        //   or its Apple Music plays imported yet (issue #1784).
        if ((oldMusicRootPath != newMusicRootPath)
            || appleMusicSettingsChanged
            || (oldEnableAppleMusic != prefsManager.GetenableAppleMusic())) {
            invalidateAppleMusicImport();
        }

        bool musicDirChanged = false;
        if (rescanNeeded) {
            applyProgress(); // ".." -- about to re-scan (findMusic shows its own message if it really scans)
            musicDirChanged = findMusic(musicRootPath, true);
            applyProgress(); // "..." -- music directory and Apple Music re-read
        }

        // ?call cuesheet search (Issue #1598): findMusic() just built the index (with a progress
        //   dialog) if the checkbox was just turned on, or freed it if it was just turned off.
        //   Read the cuesheet text now too, while a wait is expected, rather than making the
        //   first ?call keystroke pay for it.
        if (prefsManager.GetenableCuesheetSearch()) {
            loadCuesheetSearchText();
        }
        updateSearchTooltip();
        on_search_textChanged(ui->search->text()); // a "?..." already in the search field changes meaning

        switchToLyricsOnPlay = prefsManager.GetswitchToLyricsOnPlay();
        updateAppleMusicMenuItems(); // the "Resync with Apple Music" item follows the Apple Music pref

        // FileWatcher on/off (Issue #1669): watch paths are only registered while the
        // "Rescan Music Directory when new songs are added" pref is ON (registering them
        // costs ~300ms on a large library, so startup skips it when the pref is OFF).
        if (prefsManager.GetenableNewFileWatcher()) {
            if (musicRootWatcher.directories().isEmpty()) {
                initializeMusicRootWatcher(); // user just turned it ON -- register the watch paths now
            }
        } else {
            if (!musicRootWatcher.directories().isEmpty()) {
                musicRootWatcher.removePaths(musicRootWatcher.directories()); // user just turned it OFF
            }
        }

        // Save the new value for music type colors --------
        patterColorString = prefsManager.GetpatterColorString();
        singingColorString = prefsManager.GetsingingColorString();
        calledColorString = prefsManager.GetcalledColorString();
        extrasColorString = prefsManager.GetextrasColorString();

        if (prefsManager.GetSwapSDTabInputAndAvailableCallsSides() != sdSliderSidesAreSwapped)
        {
            // if they are in the wrong swappage, swap them.  This is a toggle.
            sdSliderSidesAreSwapped = prefsManager.GetSwapSDTabInputAndAvailableCallsSides();
            ui->splitterSDTabHorizontal->addWidget(ui->splitterSDTabHorizontal->widget(0));
        }

        // ----------------------------------------------------------------
        // Show the Lyrics tab, if it is enabled now
//        lyricsTabNumber = (showTimersTab ? 2 : 1);

        ui->tabWidget->setTabText(lyricsTabNumber, CUESHEET_TAB_NAME);

        // -----------------------------------------------------------------------
        // Save the new settings for experimental break and patter timers --------
        tipLengthTimerEnabled = prefsManager.GettipLengthTimerEnabled();  // save new settings in MainWindow, too
        tipLength30secEnabled = prefsManager.GettipLength30secEnabled();
        tipLengthTimerLength = prefsManager.GettipLengthTimerLength();
        tipLengthAlarmAction = prefsManager.GettipLengthAlarmAction();

        breakLengthTimerEnabled = prefsManager.GetbreakLengthTimerEnabled();
        breakLengthTimerLength = prefsManager.GetbreakLengthTimerLength();
        breakLengthAlarmAction = prefsManager.GetbreakLengthAlarmAction();

        // and tell the clock, too.
        ui->theSVGClock->tipLengthTimerEnabled = tipLengthTimerEnabled;
        ui->theSVGClock->tipLength30secEnabled = tipLength30secEnabled;
        ui->theSVGClock->tipLengthAlarmMinutes = tipLengthTimerLength;
        ui->theSVGClock->tipLengthAlarm = tipLengthAlarmAction;

        ui->theSVGClock->breakLengthTimerEnabled = breakLengthTimerEnabled;
        ui->theSVGClock->breakLengthAlarmMinutes = breakLengthTimerLength;

        // ----------------------------------------------------------------
        // Save the new value for experimentalClockColoringEnabled --------
        clockColoringHidden = !prefsManager.GetexperimentalClockColoringEnabled();
        // analogClock->setHidden(clockColoringHidden);
        ui->theSVGClock->setHidden(clockColoringHidden);

        SetAnimationSpeed(static_cast<AnimationSpeed>(prefsManager.GetAnimationSpeed()));
        
        {
            QString value;
            value = prefsManager.GetMusicTypeSinging();
            songTypeNamesForSinging = value.toLower().split(";", Qt::KeepEmptyParts);

            value = prefsManager.GetMusicTypePatter();
            songTypeNamesForPatter = value.toLower().split(";", Qt::KeepEmptyParts);

            value = prefsManager.GetMusicTypeExtras();
            songTypeNamesForExtras = value.toLower().split(";", Qt::KeepEmptyParts);

            value = prefsManager.GetMusicTypeCalled();
            songTypeNamesForCalled = value.split(";", Qt::KeepEmptyParts);

            value = prefsManager.GetToggleSingingPatterSequence();
            songTypeToggleList = value.toLower().split(';', Qt::KeepEmptyParts);
        }
        songFilenameFormat = static_cast<enum SongFilenameMatchingType>(prefsManager.GetSongFilenameFormat());

        // appleMusicSettingsChanged: findMusic() re-imported Apple Music above, but reports that
        //   nothing on disk changed, so the table and slots need telling separately (issue #1805).
        if (prefDialog->songTableReloadNeeded || musicDirChanged || appleMusicSettingsChanged) {
//            qDebug() << "LOAD MUSIC LIST TRIGGERED FROM PREFERENCES TRIGGERED";

            loadMusicList(nullptr, currentTypeFilter, true, true); // just refresh whatever is there
            filterMusic();  // and re-apply whatever is in the search field, because loadMusicList
                                //   makes every row visible again (Issue #1719).  This is the same
                                //   load-then-filter pair that musicRootModified() does.
            applyProgress();    // "...." -- song table rebuilt
            reloadPaletteSlots();
        }

        // The tip numbers vs. line numbers setting may have just changed, so relabel the # column
        //   of each palette slot right now, rather than waiting for the next reload (issue #1714)
        refreshAllPlaylists();
        applyProgress(); // "....." -- palette slots reloaded

        if (prefsManager.GetenableAutoAirplaneMode()) {
            // if the user JUST set the preference, turn Airplane Mode on RIGHT NOW (radios OFF).
            airplaneMode(true);
        } else {
            // if the user JUST set the preference, turn Airplane Mode OFF RIGHT NOW (radios ON).
            airplaneMode(false);
        }

        ui->statusBar->clearMessage(); // done applying: the status bar goes back to whatever it was
    }
    setInOutButtonState();

    delete prefDialog;
    prefDialog = nullptr;
}

// ==========================================================
void MainWindow::on_actionStartup_Wizard_triggered()
{
    StartupWizard wizard;
    int dialogCode = wizard.exec();

    if(dialogCode == QDialog::Accepted) {
        // must setup internal variables, from updated Preferences..
        musicRootPath = prefsManager.GetmusicPath();

        QString value;
        value = prefsManager.GetMusicTypeSinging();
        songTypeNamesForSinging = value.toLower().split(";", Qt::KeepEmptyParts);

        value = prefsManager.GetMusicTypePatter();
        songTypeNamesForPatter = value.toLower().split(";", Qt::KeepEmptyParts);

        value = prefsManager.GetMusicTypeExtras();
        songTypeNamesForExtras = value.toLower().split(';', Qt::KeepEmptyParts);

        value = prefsManager.GetMusicTypeCalled();
        songTypeNamesForCalled = value.toLower().split(';', Qt::KeepEmptyParts);

        value = prefsManager.GetToggleSingingPatterSequence();
        songTypeToggleList = value.toLower().split(';', Qt::KeepEmptyParts);
        
        // used to store the file paths
        invalidateAppleMusicImport(); // the wizard can change the music root, so the new database needs Apple Music keys and plays too (issue #1784)
        findMusic(musicRootPath, true);  // get the filenames from the user's directories
        filterMusic(); // and filter them into the songTable
//        qDebug() << "LOAD MUSIC LIST FROM STARTUP WIZARD TRIGGERED";
        loadMusicList(nullptr, kCharStarStringTracks, true, true); // just refresh whatever is showing

        // install soundFX if not already present
        maybeInstallSoundFX();

        // FIX: When SD directory is changed, we need to kill and restart SD, or SD output will go to the old directory.
        // initSDtab();  // sd directory has changed, so startup everything again.
    }
}


void MainWindow::on_actionCheck_for_Updates_triggered()
{
    QString latestVersionURL = "https://raw.githubusercontent.com/mpogue2/SquareDesk/master/latest";

    QNetworkAccessManager* manager = new QNetworkAccessManager();

    QUrl murl = latestVersionURL;
    QNetworkReply *reply = manager->get(QNetworkRequest(murl));

    QEventLoop loop;
    connect(reply, SIGNAL(finished()), &loop, SLOT(quit()));

    QTimer timer;
    connect(&timer, SIGNAL(timeout()), &loop, SLOT(quit())); // just in case
    timer.start(5000);

    loop.exec();

    QByteArray result = reply->readAll();

    if ( reply->error() != QNetworkReply::NoError ) {
        QMessageBox msgBox;
        msgBox.setIcon(QMessageBox::Warning);
        msgBox.setText("<B>ERROR</B><P>Sorry, the update server is not reachable right now.<P>" + reply->errorString());
        msgBox.exec();
        return;
    }

    // "latest" is of the form "X.Y.Z\n", so trim off the NL
    QString latestVersionNumber = QString(result).trimmed();

    // extract the pieces of the latest one
    static QRegularExpression rxVersion("^(\\d+)\\.(\\d+)\\.(\\d+)");
    QRegularExpressionMatch match1 = rxVersion.match(latestVersionNumber);
    unsigned int major1 = static_cast<unsigned int>(match1.captured(1).toInt());
    unsigned int minor1 = static_cast<unsigned int>(match1.captured(2).toInt());
    unsigned int little1 = static_cast<unsigned int>(match1.captured(3).toInt());
    unsigned int iVersionLatest = 100*(100*major1 + minor1) + little1;

    // extract the pieces of the current one
    QRegularExpressionMatch match2 = rxVersion.match(VERSIONSTRING);
    unsigned int major2 = static_cast<unsigned int>(match2.captured(1).toInt());
    unsigned int minor2 = static_cast<unsigned int>(match2.captured(2).toInt());
    unsigned int little2 = static_cast<unsigned int>(match2.captured(3).toInt());
    unsigned int iVersionCurrent = 100*(100*major2 + minor2) + little2;

//    qDebug() << "***** iVersionLatest: " << iVersionLatest << match1.captured(1) << match1.captured(2) << match1.captured(3);
//    qDebug() << "***** iVersionCurrent: " << iVersionCurrent << match2.captured(1) << match2.captured(2) << match2.captured(3);

    QMessageBox msgBox;
    msgBox.setIcon(QMessageBox::Information);

    if (iVersionLatest == iVersionCurrent) {
        msgBox.setText("<B>You are running the latest version of SquareDesk.</B>");
    } else if (iVersionLatest < iVersionCurrent) {
        msgBox.setText("<H2>You are ahead of the latest version.</H2>\nYour version of SquareDesk: " + QString(VERSIONSTRING) +
                       "<P>Latest version of SquareDesk: " + latestVersionNumber);
    } else {
        msgBox.setText("<H2>Newer version available</H2>\nYour version of SquareDesk: " + QString(VERSIONSTRING) +
                       "<P>Latest version of SquareDesk: " + latestVersionNumber +
                       "<P><a href=\"https://github.com/mpogue2/SquareDesk/releases\">Download new version</a>");
    }

    msgBox.exec();
}

void MainWindow::maybeInstallReferencefiles() {

#if defined(Q_OS_MAC)
    QString pathFromAppDirPathToResources = "/../Resources";

    // Let's make a "reference" directory in the Music Directory, if it doesn't exist already
    QString musicDirPath = prefsManager.GetmusicPath();
    QString referenceDir = musicDirPath + "/reference";

    // // if the reference directory doesn't exist, create it (always, automatically)
    // QDir dir(referenceDir);
    // if (!dir.exists()) {
    //     dir.mkpath(".");  // make it
    // }

    // ---------------
    // and populate it with the SD doc, if it didn't exist (somewhere) already
    bool hasSDpdf = false;
    bool hasNOSD = false;
    QString latestSDFilename = "197.SD_V";
    latestSDFilename = latestSDFilename + SD_VERSION + ".pdf";

    QDirIterator it(referenceDir);
    while(it.hasNext()) {
        QString s2 = it.next();
        QString s1 = it.fileName();

        // if already has a "196.SD.pdf" don't copy the latest SD doc into the Resources folder in musicDir
        if (s1.contains(latestSDFilename)) {
           hasSDpdf = true;
        } else if (s1.contains("NOSD", Qt::CaseInsensitive)) {  // if user has done "touch NOSD", then they do NOT want the latest SD_doc.pdf copied in to "196.SD_V<version>.pdf"
            hasNOSD = true;
        }
        // qDebug() << "Resource: " << s1 << hasSDpdf << hasNOSD;
    }

    if (!hasSDpdf && !hasNOSD) {
        // qDebug() << "Copying in...";
        QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToResources + "/sd_doc.pdf";
        QString destination = referenceDir + "/" + latestSDFilename;
        QFile::copy(source, destination);
    }
#endif
}

void MainWindow::maybeInstallSoundFX() {

#if defined(Q_OS_MAC)
    QString pathFromAppDirPathToStarterSet = "/../soundfx";
#elif defined(Q_OS_LINUX)
    // WARNING: untested
    QString pathFromAppDirPathToStarterSet = "/soundfx";
#endif

    // Let's make a "soundfx" directory in the Music Directory, if it doesn't exist already
    QString musicDirPath = prefsManager.GetmusicPath();
    QString soundfxDir = musicDirPath + "/soundfx";

    // and populate it with the starter set, if it didn't exist already
    // check for break_over.mp3 and copy it in, if it doesn't exist already
    QFile breakOverSound(soundfxDir + "/break_over.mp3");
    if (!breakOverSound.exists()) {
        QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToStarterSet + "/break_over.mp3";
        QString destination = soundfxDir + "/break_over.mp3";
        //            qDebug() << "COPY from: " << source << " to " << destination;
        QFile::copy(source, destination);
    }

    // check for long_tip.mp3 and copy it in, if it doesn't exist already
    QFile longTipSound(soundfxDir + "/long_tip.mp3");
    if (!longTipSound.exists()) {
        QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToStarterSet + "/long_tip.mp3";
        QString destination = soundfxDir + "/long_tip.mp3";
        QFile::copy(source, destination);
    }

    // check for thirty_second_warning.mp3 and copy it in, if it doesn't exist already
    QFile thirtySecSound(soundfxDir + "/thirty_second_warning.mp3");
    if (!thirtySecSound.exists()) {
        QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToStarterSet + "/thirty_second_warning.mp3";
        QString destination = soundfxDir + "/thirty_second_warning.mp3";
        QFile::copy(source, destination);
    }

    // check for individual soundFX files, and copy in a starter-set sound, if one doesn't exist,
    // which is checked when the App starts, and when the Startup Wizard finishes setup.  In which case, we
    //   only want to copy files into the soundfx directory if there aren't already files there.
    //   It might seem like overkill right now (and it is, right now).
    bool foundSoundFXfile[NUMBEREDSOUNDFXFILES];
    for (int i=0; i<NUMBEREDSOUNDFXFILES; i++) {
        foundSoundFXfile[i] = false;
    }

    QDirIterator it(soundfxDir);
    while(it.hasNext()) {
        QString s1 = it.next();

        QString baseName = s1.replace(soundfxDir + "/","");
        QStringList sections = baseName.split(".");

        if (sections.length() == 3 &&
            sections[0].toInt() >= 1 &&
            sections[0].toInt() <= NUMBEREDSOUNDFXFILES &&   // don't allow accesses to go out-of-bounds (e.g. "9.foo.mp3")
            sections[2].compare("mp3",Qt::CaseInsensitive) == 0) {
            foundSoundFXfile[sections[0].toInt() - 1] = true;  // found file of the form <N>.<something>.mp3
//            qDebug() << "Found soundfx[" << sections[0].toInt() << "]";
        }
    } // while

    QString starterSet[] = {
        "1.whistle.mp3",
        "2.clown_honk.mp3",
        "3.submarine.mp3",
        "4.applause.mp3",
        "5.fanfare.mp3",
        "6.fade.mp3",
        "7.short_bell.mp3",
        "8.ding_ding.mp3"
    };
    for (int i=0; i<NUMBEREDSOUNDFXFILES; i++) {
        if (!foundSoundFXfile[i]) {
            QString destination = soundfxDir + "/" + starterSet[i];
            QFile dest(destination);
            if (!dest.exists()) {
                QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToStarterSet + "/" + starterSet[i];
                QFile::copy(source, destination);
            }
        }
    } // for

}

// --------------


void MainWindow::on_actionSwitch_to_Light_Mode_triggered()
{
    QString newMode = "Dark";
    if (darkmode) {
        newMode = "Light";
    }

#ifdef TESTRESTARTINGSQUAREDESK
    if (!testRestartingSquareDesk) {
#endif
        QMessageBox msgBox;
        msgBox.setText("Switch to " + newMode + " Mode requires restarting SquareDesk.");
        msgBox.setIcon(QMessageBox::Question);
        msgBox.setInformativeText("OK to restart SquareDesk now?");
        msgBox.setStandardButtons(QMessageBox::No | QMessageBox::Yes);
        msgBox.setDefaultButton(QMessageBox::Yes);
        int ret = msgBox.exec();

        if (ret == QMessageBox::No) {
            return;
        }
#ifdef TESTRESTARTINGSQUAREDESK
    }
#endif

    // OK to switch!
    // set prefs so we come up in the right mode next time ----
    if (darkmode) {
        // switch to LIGHT mode (OLD)
        prefsManager.SetdarkMode(false);
    } else {
        // switch to DARK mode (NEW)
        prefsManager.SetdarkMode(true);
    }

    // now restart the app
    qApp->exit(RESTART_SQUAREDESK); // special exit code understood by main.cpp
}

// ===================================================================================================
// make folderName as a subfolder of musicRootPath, if and only if it doesn't already exist
//  NOTE: folderName does NOT have a leading slash
void MainWindow::maybeMakeRequiredFolder(QString folderName) {
    if (musicRootPath == "") {
        // a bit of error checking, just in case...
        return;
    }

    QString fullPathToDir = musicRootPath + "/" + folderName;

    // if the directory doesn't exist, create it)
    QDir dir(fullPathToDir);
    if (!dir.exists()) {
        qDebug() << "Required folder created: " << folderName;
        dir.mkpath(".");  // make it
    }
}

void MainWindow::maybeMakeAllRequiredFolders() {
    maybeMakeRequiredFolder(".squaredesk");
    maybeMakeRequiredFolder(".squaredesk/bulk");
    maybeMakeRequiredFolder("lyrics");
    maybeMakeRequiredFolder("lyrics/downloaded");
    maybeMakeRequiredFolder("lyrics/templates");
    maybeMakeRequiredFolder("patter");
    maybeMakeRequiredFolder("playlists");
    maybeMakeRequiredFolder("playlists/templates");
    maybeMakeRequiredFolder("reference");
    maybeMakeRequiredFolder("sd");
    maybeMakeRequiredFolder("sd/dances");
    maybeMakeRequiredFolder("singing");
    maybeMakeRequiredFolder("soundfx");
    maybeMakeRequiredFolder("vocals");
    maybeMakeRequiredFolder("xtras");
}

void MainWindow::maybeInstallTemplates() {
    // qDebug() << "maybeInstallTemplates()";

#if defined(Q_OS_MAC)
        QString pathFromAppDirPathToResources = "/../Resources";
        QString templatesDir = musicRootPath + "/lyrics/templates";

        QStringList templateNames = {"lyrics.template.html", "lyrics.template.2col.html"};

        for (const auto &templateName : std::as_const(templateNames))
        {
            QString theName = templateName;
            QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToResources + "/" + theName;
            QString destination = templatesDir + "/" + theName;

            QFile dest(destination);
            if (!dest.exists()) {
                QFile::copy(source, destination);
            }

        }
#endif
}
