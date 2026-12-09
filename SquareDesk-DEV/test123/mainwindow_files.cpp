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

// MainWindow: the music folder -- watching it for changes, rescanning it, finding files,
//   showing them in Finder, and the flash drive wizard.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QCoreApplication>
#include <QHostInfo>
#include <QProcess>
#include <QProgressDialog>
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "makeflashdrivewizard.h"
#include "songlistmodel.h"

using namespace std;



void MainWindow::fileWatcherTriggered() {
    // qDebug() << "fileWatcherTriggered()";
    musicRootModified(QString("DONE"));
}

void MainWindow::fileWatcherDisabledTriggered() {
    // qDebug() << "***** fileWatcherDisabledTriggered(): FileWatcher is re-enabled now....";
    filewatcherIsTemporarilyDisabled = false;   // no longer disabled when this fires!
    fileWatcherDisabledTimer->stop();  // 5s expired, so we don't need to be notified again

}

void MainWindow::musicRootModified(QString s)
{
    // qDebug() << "musicRootModified() = " << s;

    if (s != "MANUAL_RESCAN") {
        if (!prefsManager.GetenableNewFileWatcher()) {
            // in the Preference UI, this is called "Rescan Music Directory when new songs are added"
            // qDebug() << "filewatcher is INTENTIONALLY disabled by User Preference, skipping the re-scan of songTable....";
            return;
        }

        if (filewatcherIsTemporarilyDisabled) {
            // qDebug() << "filewatcher is TEMPORARILY disabled, skipping the re-scan of songTable....";
            return;
        }

        if (s != "DONE") {
            // qDebug() << "(Re)triggering File Watcher for 2 seconds...";
            fileWatcherTimer->start(std::chrono::milliseconds(2000)); // wait 2000ms for things (like iCloud replication) to settle down
            // this timeout means that after a couple of seconds, after iCloud replication has happened,
            //  SquareDesk will rescan and pick up the new songs.  NOTE: If we use a shorter timeout, like 500ms, we actually end up
            //  the MusicDirectory rescanning 3 times, which wastes a lot of time.
            return;
        }

        fileWatcherTimer->stop();  // 500ms expired, so we don't need to be notified again.
    }


    // qDebug() << "Music root modified (File Watcher awakened for real!): " << s;
    if (s == "MANUAL_RESCAN" || !filewatcherShouldIgnoreOneFileSave) { // yes, we need this here, too...because root watcher watches playlists (don't ask me!)
        // NOTE: a MANUAL_RESCAN must never be suppressed by a stale filewatcherShouldIgnoreOneFileSave flag (#1648)
        // qDebug() << "*** File watcher awakens!!!";
        // reload the musicTable.  Note that it will switch to default sort order.
        //   TODO: At some point, this probably should save the sort order, and then restore it.
//        qDebug() << "WE ARE RELOADING THE SONG TABLE NOW ------";

        // // STATUS MESSAGE: START
        // ui->statusBar->showMessage("Scanning Music Directory....");
        // QCoreApplication::processEvents(); // show the message

        if (s == "MANUAL_RESCAN") {
            invalidateAppleMusicImport(); // the user's "re-read everything" escape hatch covers Apple Music too (issue #1784)
        }
        bool musicDirChanged = findMusic(musicRootPath, true, s == "MANUAL_RESCAN");  // get the filenames from the user's directories
                                                               // (a MANUAL_RESCAN bypasses the pathStack cache, so it's the
                                                               //  escape hatch if the cache ever goes stale -- Issue #1669)

        // Only reload the UI if the music directory actually changed (= a full scan ran).
        // A FileWatcher wakeup with a pathStack cache hit means nothing changed on disk --
        // e.g. iCloud's bird daemon updating extended attributes in a folder several
        // seconds AFTER a file was dropped in (and already rescanned) fires a second
        // directoryChanged event, which used to cause a second (identical) ~1s table
        // reload. Now that spurious wakeup is a ~50ms no-op with no table flicker. (Issue #1669)
        if (musicDirChanged) {
            loadMusicList(nullptr, currentTypeFilter, true, true); // also filter them into the songTable
            filterMusic();   // and redo the filtering (NOTE: might still scroll the songTable)
            // ui->songTable->horizontalHeader()->setSortIndicator(sortSection, sortOrder);

            refreshAllPlaylists(); // re-check file existence so deleted songs go red/strikethrough (#1589)
            adjustFontSizes(); // and make sure the playlist fonts don't change size
        }

        // STATUS MESSAGE: END
        // update the status message ------
        QString msg1 = QString("Songs found: %1")
                .arg(QString::number(pathStack->size()));
        ui->statusBar->showMessage(msg1);
    }
    filewatcherShouldIgnoreOneFileSave = false;
}


// this function stores the absolute paths of each file in a QVector
// finds music and cuesheets, but NOT Local playlists or Apple playlists

void MainWindow::checkLockFile() {
//    qDebug() << "checkLockFile()";
    QString musicRootPath = prefsManager.GetmusicPath();

    QString databaseDir(musicRootPath + "/.squaredesk");

    QString lockFilePath = databaseDir + "/lock.txt";
    QFileInfo checkFile(lockFilePath);
    if (checkFile.exists()) {

        // get the hostname of who is using it
        QFile file(lockFilePath);
        file.open(QIODevice::ReadOnly | QIODevice::Text);
        QTextStream lockfile(&file);
        QString hostname = lockfile.readLine();
        file.close();

        QString myHostName = QHostInfo::localHostName();

        if (hostname != myHostName) {
            // there's probably another instance of SquareDesk somewhere, and we're sharing the database using a Cloud service
            hostname.replace(".local", ""); // let's make the hostname more friendly to the user
            QMessageBox msgBox(QMessageBox::Warning,
                               "TITLE",
                               QString("The SquareDesk database is currently being used by '") + hostname + QString("'.")
                               );
            msgBox.setInformativeText(QString("If you continue, any unsaved changes made by '") + hostname + QString("' might be lost."));
            QAbstractButton *continueButton =
                    msgBox.addButton(tr("&Continue anyway"), QMessageBox::AcceptRole);
            Q_UNUSED(continueButton)
            QAbstractButton *quitButton = msgBox.addButton(tr("&Quit"), QMessageBox::RejectRole);
            theSplash->close();  // if we have a lock problem, let's close the splashscreen before this dialog goes up,
                              //   so splashscreen doesn't cover up the dialog.

            msgBox.exec();
            if (msgBox.clickedButton() == quitButton) {
                exit(-1);
            }
            // else user clicked on "Continue Anyway" button
        } else {
            // probably a recent crash of SquareDesk on THIS device
            // so we're already locked.  Just return, since we already have the lock.
            return;
        }
    }

    // Lock file does NOT exist yet: create a new lock file with our hostname inside
    QFile file2(databaseDir + "/lock.txt");
    file2.open(QIODevice::WriteOnly | QIODevice::Text);
    QTextStream outfile(&file2);
//    qDebug() << "localHostName: " << QHostInfo::localHostName();
    outfile << QHostInfo::localHostName();
    file2.close();
}

void MainWindow::clearLockFile(QString musicRootPath) {
//    qDebug() << "clearLockFile()";
//    QString musicRootPath = prefsManager.GetmusicPath();

    QString databaseDir(musicRootPath + "/.squaredesk");
    QFileInfo checkFile(databaseDir + "/lock.txt");
    if (checkFile.exists()) {
        QFile file(databaseDir + "/lock.txt");
        file.remove();
    }
}

QString MainWindow::removePrefix(QString prefix, QString s)
{
    QString s2 = s.remove( prefix );
    return s2;
}

bool MainWindow::compareRelative(QString relativePlaylistPath, QString absolutePathstackPath) {
    // compare paths with MusicDir stripped off of the left (relative compare to root of MusicDir)
    QString stripped2 = absolutePathstackPath.replace(musicRootPath, "");
//    return(relativePlaylistPath == stripped2);
    return(QString::compare(relativePlaylistPath, stripped2, Qt::CaseInsensitive) == 0); // 0 if they are equal -> return true
}

// ---------------------------------------------------------
void MainWindow::showInFinderOrExplorer(QString filePath)
{
// From: http://lynxline.com/show-in-finder-show-in-explorer/
#if defined(Q_OS_MAC)
    QStringList args;
    args << "-e";
    args << "tell application \"Finder\"";
    args << "-e";
    args << "activate";
    args << "-e";
    args << "select POSIX file \""+filePath+"\"";
    args << "-e";
    args << "end tell";

//    QProcess::startDetached("osascript", args);

    // same as startDetached, but suppresses output from osascript to console
    //   as per: https://www.qt.io/blog/2017/08/25/a-new-qprocessstartdetached
    QProcess process;
    process.setProgram("osascript");
    process.setArguments(args);
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    qint64 pid;
    process.startDetached(&pid);
#endif

#ifdef Q_OS_LINUX
    QStringList args;
    args << QFileInfo(filePath).absoluteDir().canonicalPath();
    QProcess::startDetached("xdg-open", args);
#endif // ifdef Q_OS_LINUX
}

QList<QString> MainWindow::getListOfMusicFiles()
{
    QList<QString> list;

    QListIterator<QString> iter(*pathStack); // iterate over list of SONGS
    while (iter.hasNext()) {
        QString s = iter.next();
        QStringList sl1 = s.split("#!#");
        QString type = sl1[0].toLower();      // the type (of original pathname, before following aliases)
        QString filename = sl1[1];  // everything else

        // qDebug() << "getListOfMusicFiles(): type = " << type;

        // TODO: should we allow "patter" to match cuesheets?
        // if ((type == "singing" || type == "vocals") &&
        if ((songTypeNamesForSinging.contains(type) || songTypeNamesForCalled.contains(type)) &&
                                                        (filename.endsWith("mp3", Qt::CaseInsensitive) ||
                                                         filename.endsWith("m4a", Qt::CaseInsensitive) ||
                                                         filename.endsWith("flac", Qt::CaseInsensitive) ||
                                                        filename.endsWith("wav", Qt::CaseInsensitive))) {
            QFileInfo fi(filename);
            QString justFilename = fi.fileName();
            list.append(justFilename);
//            qDebug() << "music that might have a cuesheet: " << type << ":" << justFilename;
        }
    }

    return(list);
}

int MainWindow::getRsyncFileCount(QString sourceDir, QString destDir) {
#if defined(Q_OS_MAC)
    QString rsyncCommand = "/usr/bin/rsync";
//    qDebug() << "sourceDir" << sourceDir;
//    qDebug() << "destDir" << destDir;

    QStringList parmsDryRun;
    parmsDryRun << "-avn" << "--no-times" << "--no-perms" << "--size-only" << sourceDir << destDir;
    // parms1DryRun << "-avn" << "--modify-window=2" << sourceDir << destDir;

    QProcess rsync;
    rsync.start(rsyncCommand, parmsDryRun);
    rsync.waitForFinished();
    QString outputString(rsync.readAllStandardOutput());
    QStringList pieces = outputString.split( "\n" );

//    qDebug() << outputString << pieces << pieces4.length()-5;
//    qDebug() << pieces.length() << pieces;

    return(pieces.length());
#else
    Q_UNUSED(sourceDir)
    Q_UNUSED(destDir)
    return(0);
#endif
}

void MainWindow::on_actionMake_Flash_Drive_Wizard_triggered()
{
#if defined(Q_OS_MAC)
    MakeFlashDriveWizard wizard(this);
    int dialogCode = wizard.exec();

    if (dialogCode == QDialog::Accepted) {
        QString destVol = wizard.field("destinationVolume").toString();
//        qDebug() << "MAKE FLASH DRIVE WIZARD ACCEPTED." << destVol;

        // make the directory, if it doesn't already exist
        QDir dir(QString("/Volumes/%1/SquareDesk").arg(destVol));
        if (!dir.exists()) {
//            qDebug() << "Making it...";
            dir.mkpath(".");
        }

        // --------------------
        // DRY RUN for the app ----
        QString sourceDir1 = QCoreApplication::applicationDirPath();  // e.g.
        sourceDir1 += "/../..";
        QString destDir1 = QString("/Volumes/%1/SquareDesk/SquareDesk.app").arg(destVol); // e.g. /Volumes/PATRIOT/squareDesk

        int AppDryRunCount = getRsyncFileCount(sourceDir1, destDir1);
//        qDebug() << "AppDryRunCount: " << AppDryRunCount;

        // DRY RUN for the music files ----
        PreferencesManager prefs;
        QDir musicDir(prefs.GetmusicPath());
        QString sourceDir = musicDir.canonicalPath();  // e.g. /Users/mpogue/squareDanceMusic  (NOTE: no trailing '/')
        QString destDir = QString("/Volumes/%1/SquareDesk").arg(destVol); // e.g. /Volumes/PATRIOT/SquareDesk/ (NOTE: no trailing '/')

        int MusicDryRunCount = getRsyncFileCount(sourceDir, destDir);
//        qDebug() << "Music count:" << MusicDryRunCount;

        int filesToBeCopied = AppDryRunCount + MusicDryRunCount; // total files to be copied
        double p = 0;

        QProgressDialog progress("Copying SquareDesk...", "Abort Copy", 0, 10, this);
        progress.setRange(0,filesToBeCopied);
        progress.setValue(static_cast<int>(p));
        progress.setWindowModality(Qt::WindowModal);

        // COPY THE APP -----------
        QString rsyncCommand = "/usr/bin/rsync";
//        qDebug() << "Copying the SquareDesk.app files ....\n----------";

        QStringList appParms;
        appParms << "-av" << "--no-times" << "--no-perms" << "--size-only" << sourceDir1 << destDir1;

        QProcess rsync;
        rsync.start(rsyncCommand, appParms);

        if (!rsync.waitForStarted()) {
            return;
        }

        while(1) {
            if (rsync.waitForFinished(1000)) { // 1 sec at a time
                // rsync completed
                progress.setValue(AppDryRunCount); // finished copying just the app so far
                break;
            }

            while(rsync.canReadLine()) {
                QString line4 = QString::fromLocal8Bit(rsync.readLine());
                int count4 = line4.count("\n");
                p += count4;
//                qDebug() << count4 << line4;
                progress.setValue(static_cast<int>(p));
            }

            QCoreApplication::processEvents();
            if (progress.wasCanceled()) {
                // user manually cancelled the dialog
                return;  // get outta here, if the user cancelled the copy (no finish dialog)
            }
        }

        // COPY THE MUSIC FILES ==========
//        qDebug() << "Copying music files....\n----------";
        progress.setLabelText(QString("Copying Music..."));

        QStringList musicParms;

        musicParms << "-av" << "--no-times" << "--no-perms" << "--size-only"
                   << "--exclude" << "lock.txt"   // note: do NOT copy the 'lock.txt' file, because flash copy is never locked
                   << "--exclude" << "debug.log"  // note: do NOT copy the 'debug.log' file, because flash copy does not need it
                   << sourceDir << destDir;

        // ------- HERE IS THE REAL FILE COPY (takes a long time, maybe)
        QProcess rsync3;
        rsync3.start(rsyncCommand, musicParms);
        rsync3.setReadChannel(QProcess::StandardOutput);

        if (!rsync3.waitForStarted()) {
            return;
        }

        while(1) {
            if (rsync3.waitForFinished(1000)) { // 1 sec at a time
                // rsync completed
                progress.setValue(filesToBeCopied);  // all done!
//                qDebug() << "rsync of music finished.";
                break;
            }

            while(rsync3.canReadLine()) {
                QString line = QString::fromLocal8Bit(rsync3.readLine());
                int count = line.count("\n");
                p += count;
//                qDebug() << count << line;
                progress.setValue(static_cast<int>(p));
            }

            QCoreApplication::processEvents();
            if (progress.wasCanceled()) {
                // user manually cancelled the dialog
                return;  // get outta here, and don't show the final dialog
            }
        }

//        qDebug() << "Done with copy.\n----------";

        // FINAL DIALOG: copy is done, remember to Eject!
        //    TODO: provide a button to eject it!
        QMessageBox msgBox;
        msgBox.setText(QString("The SquareDesk application and your Music Directory have been copied to '%1'.").arg(destVol));
        msgBox.setInformativeText("NOTE: Be sure to use Finder to eject the flash drive before unplugging it.");
        msgBox.setStandardButtons(QMessageBox::Ok);
        msgBox.setDefaultButton(QMessageBox::Ok);
        msgBox.exec();

    } // if accepted
#endif
}

void MainWindow::revealInFinder()
{
    int row = selectedSongRow();
    if (row >= 0) {

        // exactly 1 row was selected (good)
        QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();

        QStringList pathPieces = pathToMP3.split("/");
        QString pathToOpen;
        bool fiExists;
        do {
            pathToOpen = pathPieces.join("/");
            QFile f(pathToOpen);
            QFileInfo fi(f);
            fiExists = fi.exists();
            pathPieces.removeLast();
            // qDebug() << "CHECKING: " << fiExists << pathToOpen;
        } while (!fiExists);

        // qDebug() << "FILE OR FOLDER TO OPEN TO FIX THIS PROBLEM: " << pathToOpen;

        showInFinderOrExplorer(pathToOpen);
    }
    else {
            // more than 1 row or no rows at all selected (BAD)
    }
}


void MainWindow::on_actionRescan_Music_Directory_triggered()
{
    // qDebug() << "on_actionRescan_Music_Directory_triggered";
    musicRootModified(QString("MANUAL_RESCAN"));
}
