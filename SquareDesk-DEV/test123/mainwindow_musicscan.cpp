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

// MainWindow: scanning the music folder -- finding music and cuesheet files, and the
//   path stack cache that makes startup fast.

#include "globaldefines.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QMap>
#include <QSaveFile>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "perftimer.h"
#include "exportdialog.h"
#include "songhistoryexportdialog.h"

#include <algorithm>
#include <string>

#include <dirent.h>     // directoryFingerprint() reads directories with readdir() directly:
#include <sys/stat.h>   //   see the measurements in its comment (Issue #1703)

static const char *music_file_extensions[] = { "mp3", "wav", "m4a", "flac" };       // NOTE: must use Qt::CaseInsensitive compares for these
static const char *cuesheet_file_extensions[3] = { "htm", "html", "txt" };          // NOTE: must use Qt::CaseInsensitive compares for these

// ======================================================================
void findFilesRecursively(QDir rootDir, QList<QString> *pathStack, QList<QString> *pathStackCuesheets, QList<QString> *pathStackReference, QString suffix, Ui::MainWindow *ui, QMap<int, QString> *soundFXarray, QMap<int, QString> *soundFXname)
{
    QDirIterator it(rootDir, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
    while(it.hasNext()) {
        QString s1 = it.next();
        QString resolvedFilePath=s1;

        QFileInfo fi(s1);

        // Option A: first sub-folder is the type of the song.
        // Examples:
        //    <musicDir>/foo/*.mp3 is of type "foo"
        //    <musicDir>/foo/bar/music.mp3 is of type "foo"
        //    <musicDir>/foo/bar/ ... /baz/music.mp3 is of type "foo"
        //    <musicDir>/music.mp3 is of type ""

        QString newType = (fi.path().replace(rootDir.path() + "/","").split("/"))[0];
        QStringList section = fi.path().split("/");

        //        QString type = section[section.length()-1] + suffix;  // must be the last item in the path
        //                                                              // of where the alias is, not where the file is, and append "*" or not
        if (section[section.length()-1] != "soundfx") {
            //            qDebug() << "findFilesRecursively() adding " + type + "#!#" + resolvedFilePath + " to pathStack";
            //            pathStack->append(type + "#!#" + resolvedFilePath);

            // add to the pathStack iff it's not a sound FX .mp3 file (those are internal) AND iff it's not sd, choreography, playlists, or reference
            if (newType == "reference") {
                // qDebug() << "pathStackReference adding:" << resolvedFilePath;
                pathStackReference->append(newType + "#!#" + resolvedFilePath);
            } else if (newType != "sd" && newType != "choreography" && newType != "playlists") {
                // NOTE: "playlists" holds .csv playlist files, which updateTreeWidget() loads by
                //   itself into pathStackPlaylists -- nothing in there belongs on these stacks.
                //   It is excluded BY NAME (like sd/ and choreography/) rather than by relying on
                //   its contents never matching, so that Tier 1 can skip fingerprinting it: a
                //   directory the scan ignores must also be a directory the cache check ignores,
                //   or a stray .txt/.html dropped in there would go into pathStackCuesheets and
                //   then never be noticed again. Cuesheets belong in lyrics/. (Issue #1703)
                if (newType == "lyrics" || resolvedFilePath.endsWith(".html") || resolvedFilePath.endsWith(".htm")) {
                    QString levelName = detectCuesheetLevel(resolvedFilePath);
                    pathStackCuesheets->append(newType + "#!#" + resolvedFilePath + "#!#" + levelName);
                } else {
                    pathStack->append(newType + "#!#" + resolvedFilePath);
                }
            }
        } else {
            if (suffix != "*") {
                // if it IS a sound FX file, then let's squirrel away the paths so we can play them later
                QString path1 = resolvedFilePath;
                QString baseName = resolvedFilePath.replace(rootDir.absolutePath(),"").replace("/soundfx/","");
                QStringList sections = baseName.split(".");
                if (sections.length() == 3 &&
                    sections[0].toInt() >= 1 &&
                    sections[2].compare("mp3",Qt::CaseInsensitive) == 0) {

                    soundFXname->insert(sections[0].toInt()-1, sections[1]);  // save for populating Preferences dropdown later

                    switch (sections[0].toInt()) {
                    case 1: ui->action_1->setText(sections[1]); break;
                    case 2: ui->action_2->setText(sections[1]); break;
                    case 3: ui->action_3->setText(sections[1]); break;
                    case 4: ui->action_4->setText(sections[1]); break;
                    case 5: ui->action_5->setText(sections[1]); break;
                    case 6: ui->action_6->setText(sections[1]); break;
                    default:
                        // ignore all but the first 6 soundfx
                        break;
                    } // switch

                    soundFXarray->insert(sections[0].toInt()-1, path1);  // remember the path for playing it later
                } // if
            } // if
        } // else
        }
}

// ============================================================================
// PATHSTACK CACHE (Issue #1669)
//
// findFilesRecursively() -- a full QDirIterator walk of the music directory,
// including opening every cuesheet to detect its dance level -- is a large
// chunk of startup time (~1.3s on a large iCloud library), but its results only
// change when the music directory changes, which is rare. So we persist its
// outputs (pathStack, pathStackCuesheets incl. detected levels,
// pathStackReference, and the soundfx maps) to a key/value cache file, along
// with a FINGERPRINT of every directory whose contents the scan actually depends
// on (see isUnscannedSubtree()). At startup (and on every FileWatcher wakeup) we
// just re-fingerprint that flat list of directories -- one readdir() each, a few
// hundred total -- instead of walking the whole tree.
//
// A directory's fingerprint is a hash of the names it currently contains: its
// subdirectories, plus only those files that findFilesRecursively() would
// actually scan (see directoryFingerprint()). Adding, deleting or renaming any
// music file, cuesheet or subdirectory changes the fingerprint of its parent,
// and a deleted directory fails outright, so any structural change forces a
// normal full rescan (which then rewrites the cache).
//
// WHY A LISTING AND NOT AN mtime (Issue #1703): this check used to store each
// directory's mtime. But an mtime records an EVENT, not a state, and it never
// goes back down: a temp file that is created and then deleted bumps its parent's
// mtime twice and leaves the directory's contents completely unchanged. Sync
// clients do exactly that constantly -- a NextCloud user saw a full rescan every
// ~5 seconds, forever, because chunked-upload temp files kept bumping directory
// mtimes while nothing the scan cares about ever changed. Comparing the listing
// instead compares STATE, so churn that undoes itself is invisible by
// construction, while a real new .mp3 still invalidates immediately. (The music
// root itself was already validated this way, for this same reason.)
//
// Note that filtering could not have solved the mtime version of this: an mtime
// is a single number carrying no record of WHICH entry bumped it, so there is
// nothing to filter. That is also why ignoring dot-files does not help -- hidden
// entries were already excluded here, and not all sync noise is dot-prefixed.
// The fingerprint's filter is an allowlist (music + cuesheet extensions), so
// anything a sync client invents that is not a music/cuesheet file is ignored
// regardless of what it is named.
//
// Known accepted staleness: an EXTERNAL editor rewriting a cuesheet in place
// (same filename, contents replaced) won't be noticed, so its detected dance
// level may be stale until the next real rescan. Cuesheets edited within
// SquareDesk are fine: updateCuesheetLevelInPathStack() patches them in memory
// AND re-saves this cache, so the new level survives a restart.
// The escape hatch is Menu > Rescan Music Directory, which forces a full scan.

static const char *kPathStackCacheVersion = "4"; // bump if the cache file format or scan semantics change
                                                 // 3: symlinked dirs are no longer walked or recorded (Issue #1685)
                                                 // 4: D records hold a listing fingerprint, not an mtime (Issue #1703)

// "type#!#<absolute path>[#!#level]" -> "type#!#<path relative to root>[#!#level]",
// or "" if the path isn't under root (shouldn't happen for scanned entries)
static QString relativizePathStackEntry(const QString &entry, const QString &root) {
    QStringList parts = entry.split("#!#");
    if (parts.size() < 2 || !parts[1].startsWith(root + "/")) {
        return QString();
    }
    parts[1] = parts[1].mid(root.length());
    return parts.join("#!#");
}

// The file suffixes that count when fingerprinting a directory: exactly the music +
// cuesheet extensions that findMusic() hands to findFilesRecursively(). Parity matters
// in one direction -- any file whose appearance/disappearance would change the scan
// results MUST also change a fingerprint, or we would cache a stale pathStack forever.
static const QStringList &fingerprintFileSuffixes() {
    static const QStringList suffixes = []{
        QStringList sl;
        QString dot(".");
        for (size_t i = 0; i < sizeof(music_file_extensions) / sizeof(*music_file_extensions); ++i) {
            sl.append(dot + music_file_extensions[i]);
        }
        for (size_t i = 0; i < sizeof(cuesheet_file_extensions) / sizeof(*cuesheet_file_extensions); ++i) {
            sl.append(dot + cuesheet_file_extensions[i]);
        }
        return sl;
    }();
    return suffixes;
}

// findFilesRecursively() ignores everything below sd/, choreography/ and playlists/ by
// name, so nothing in those subtrees can ever change a scan's results and there is no
// reason to fingerprint them. On a real library that is half of all the directories in
// the tree (sd/ alone was 42 of 141). Deleting or renaming one of those folders ITSELF is
// still caught, because the music root's own fingerprint lists them by name.
//
// This list MUST stay in step with the exclusions in findFilesRecursively(): a directory
// the scan reads but this skips would let the cache go permanently stale. (Issue #1703)
static bool isUnscannedSubtree(const QString &relativeDirPath) {
    return relativeDirPath == "/sd"           || relativeDirPath.startsWith("/sd/")
        || relativeDirPath == "/choreography" || relativeDirPath.startsWith("/choreography/")
        || relativeDirPath == "/playlists"    || relativeDirPath.startsWith("/playlists/");
}

// True iff this file's name means findFilesRecursively() would have looked at it.
static bool isScannedFileName(const QString &name) {
    for (const QString &suffix : fingerprintFileSuffixes()) {
        if (name.endsWith(suffix, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

// Hash of the entry names one directory contains right now: its subdirectories (kept
// unconditionally -- that is what catches a brand new subdirectory, which has no cache
// record of its own yet), plus only the files findFilesRecursively() would scan. Returns
// "" iff the directory could not be read at all, which must invalidate the cache exactly
// as a failed stat used to. Hidden entries and symlinks are excluded, matching the scan
// and the D-record walk. Adds this directory's entry count to *entryCount, for the log.
//
// A hash rather than the names themselves: a few hundred fixed-width D records keep the
// cache file small and its per-wakeup parse cost flat, where storing every filename would
// roughly double the file. SHA-1 makes a false "unchanged" verdict (which would silently
// hide a newly added song) not a realistic concern.
//
// PERFORMANCE (Issue #1703). This is the hot loop of the entire FileWatcher path, so
// it calls readdir() directly instead of using QDirIterator / QDir::entryList.
// That is not a micro-optimization: measured over one real 69-directory, 11832-entry
// music library, doing identical work in every case --
//     readdir() + d_type + extension filter + sort + SHA-1      6.8 ms
//     QDirIterator, two passes, fileName() only               237.1 ms
//     QDirIterator, ONE pass, fileName() only                 121.7 ms
//     QDirIterator, ONE pass, QDir::NoFilter                   151.3 ms
//     QDir::entryList, two passes, unsorted                   239.2 ms
//     the sort + SHA-1 alone                                    2.0 ms
//     the extension filter alone                                0.4 ms
// -- i.e. ~10us per entry inside Qt's iteration machinery regardless of which filters are
// asked for (QDir::NoFilter is no cheaper), and roughly 18x the cost of readdir(). Our own
// filtering and hashing is 2.4ms of it. Since this runs on EVERY watcher wakeup, and a
// sync client can generate wakeups every few seconds indefinitely, 240ms vs 7ms matters.
static QString directoryFingerprint(const QString &dirPath, int *entryCount) {
    QStringList names;

    DIR *dir = opendir(QFile::encodeName(dirPath).constData());
    if (dir == nullptr) {
        return QString(); // deleted, or unreadable -> treat as changed
    }

    while (struct dirent *entry = readdir(dir)) {
        if (entry->d_name[0] == '.') {
            continue; // "." and ".." and dotfiles, matching NoDotAndDotDot + no QDir::Hidden
        }

        bool isDir = false;
        switch (entry->d_type) {
        case DT_DIR: isDir = true;  break;
        case DT_REG: isDir = false; break;
        case DT_UNKNOWN: {
            // some filesystems don't fill in d_type; pay for one lstat() on just those
            struct stat st;
            if (lstat(QFile::encodeName(dirPath + "/" + QFile::decodeName(entry->d_name)).constData(), &st) != 0) {
                continue;
            }
            if (S_ISLNK(st.st_mode)) { continue; } // QDir::NoSymLinks
            if (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) { continue; }
            isDir = S_ISDIR(st.st_mode);
            break;
        }
        default:
            continue; // symlinks (QDir::NoSymLinks), fifos, sockets, devices
        }

        QString name = QFile::decodeName(entry->d_name);
        if (isDir || isScannedFileName(name)) {
            names.append(name);
        }
    }
    closedir(dir);

    // NOTE: on macOS Qt also treats UF_HIDDEN-flagged (chflags hidden) entries as hidden,
    //   where this sees them. The disagreement is harmless and in the safe direction: the
    //   fingerprint would notice a file the scan ignores, costing one redundant rescan
    //   that finds nothing -- never a stale cache.

    if (entryCount != nullptr) {
        *entryCount += names.size();
    }

    // any deterministic order will do (readdir order is not guaranteed stable between calls),
    // so this is a plain byte-wise sort rather than QDir::Name's locale-aware collation
    std::sort(names.begin(), names.end());

    QCryptographicHash hash(QCryptographicHash::Sha1);
    for (const QString &name : names) {
        hash.addData(name.toUtf8());
        hash.addData(QByteArrayView("\n", 1)); // separator, so {"ab","c"} and {"a","bc"} can't collide
    }
    return QString::fromLatin1(hash.result().toHex());
}

// inverse of relativizePathStackEntry()
static QString absolutizePathStackEntry(const QString &entry, const QString &root) {
    QStringList parts = entry.split("#!#");
    if (parts.size() < 2) {
        return QString();
    }
    parts[1] = root + parts[1];
    return parts.join("#!#");
}

// Writes the results of a just-completed findFilesRecursively() scan to
// <musicDir>/.squaredesk/cache/pathStack.cache. Line format (tab-separated):
//   version=N
//   D <relativeDirPath> <fingerprint>    -- one per directory, INCLUDING the music root
//   P <type#!#relativePath>              -- pathStack entry
//   Q <type#!#relativePath#!#level>      -- pathStackCuesheets entry
//   R <type#!#relativePath>              -- pathStackReference entry
//   S <index> <name> <relativePath>      -- soundfx entry
// The music root is just the D record whose relative path is empty. It used to need a
// record type of its own (E), because it was the one directory validated by listing
// rather than by mtime; now that every directory is validated by listing, that special
// case is gone.
//
// Safe to call at any point in the session, not only right after a scan: the only other
// things that ever append to these three stacks are the post-import fast path (which adds
// real files that do exist on disk) and Apple Music / playlists, which append to
// pathStackApplePlaylists / pathStackPlaylists / pathStackNewApplePlaylists instead --
// and relativizePathStackEntry() drops anything outside the music root as a backstop.
void MainWindow::savePathStackCache()
{
    QDir().mkpath(musicRootPath + "/.squaredesk/cache");

    // QSaveFile, not QFile: the cache is written to a temp file and renamed into place by
    //   commit(), so a crash (or a power loss) part way through this function can never leave
    //   a half-written pathStack.cache behind for the next startup to read. (Issue #1685)
    QSaveFile file(musicRootPath + "/.squaredesk/cache/pathStack.cache");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return; // not writable -- no cache, but no harm either (we'll just rescan next time)
    }
    QTextStream out(&file);
    out << "version=" << kPathStackCacheVersion << "\n";

    // D records: the music root (empty relative path), then every directory below it.
    // Hidden dirs (including our own .squaredesk, whose cache/DB writes must not
    // self-invalidate this cache) are excluded, matching what findFilesRecursively() scans.
    // NOTE: symlinks are neither listed nor followed, exactly as in findFilesRecursively()
    //   (which passes QDir::NoSymLinks). This walk used to pass FollowSymlinks, so a symlink
    //   in the music tree pointing at a large local/network/iCloud tree made it walk far
    //   outside the music directory -- a beachball on every full rescan, and because that
    //   happened INSIDE this function the cache never got written, so the next launch did
    //   the same thing again. (Issue #1685)
    // NOTE: an empty fingerprint means the directory could not be listed, and must never be
    //   written: a missing directory also fingerprints as "", so an empty stored value would
    //   compare EQUAL to it and keep validating a cache for a tree that no longer exists.
    QString rootFingerprint = directoryFingerprint(musicRootPath, nullptr);
    if (rootFingerprint.isEmpty()) {
        return; // music root unreadable -- write no cache at all, and just rescan next time
    }
    out << "D\t\t" << rootFingerprint << "\n";

    QDirIterator dirIt(musicRootPath, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                       QDirIterator::Subdirectories);
    while (dirIt.hasNext()) {
        dirIt.next();
        QString dirPath = dirIt.fileInfo().filePath();
        QString relativePath = dirPath.mid(musicRootPath.length());
        if (isUnscannedSubtree(relativePath)) {
            continue; // nothing in here can affect the scan results
        }
        QString fingerprint = directoryFingerprint(dirPath, nullptr);
        if (fingerprint.isEmpty()) {
            continue; // deleted out from under the walk; its parent's fingerprint covers that
        }
        out << "D\t" << relativePath << "\t" << fingerprint << "\n";
    }

    for (const QString &e : *pathStack) {
        QString rel = relativizePathStackEntry(e, musicRootPath);
        if (!rel.isEmpty()) { out << "P\t" << rel << "\n"; }
    }
    for (const QString &e : *pathStackCuesheets) {
        QString rel = relativizePathStackEntry(e, musicRootPath);
        if (!rel.isEmpty()) { out << "Q\t" << rel << "\n"; }
    }
    for (const QString &e : *pathStackReference) {
        QString rel = relativizePathStackEntry(e, musicRootPath);
        if (!rel.isEmpty()) { out << "R\t" << rel << "\n"; }
    }

    for (auto it = soundFXfilenames.constBegin(); it != soundFXfilenames.constEnd(); ++it) {
        QString path = it.value();
        if (path.startsWith(musicRootPath + "/")) {
            out << "S\t" << it.key() << "\t" << soundFXname.value(it.key())
                << "\t" << QStringView(path).mid(musicRootPath.length()) << "\n";
        }
    }

    out.flush();    // push the QTextStream's buffer into the QSaveFile...
    file.commit();  // ...then atomically rename the temp file into place (Issue #1685)
}

// ============================================================================
// UNCLEAN-STARTUP DETECTION (Issue #1685)
//
// The caches above are the only state SquareDesk carries from one launch to the
// next through the music directory, and they are consumed during startup. If one
// of them ever makes startup hang or crash, the user is stuck in a loop: the app
// dies before it can rewrite the cache, so the next launch reads the same bad
// cache and dies the same way, forever. 1.1.11 was immune only because it did not
// know these files existed.
//
// So: drop a breadcrumb file just before the cache-consuming part of startup, and
// remove it once the MainWindow is fully constructed. Finding the breadcrumb still
// there at launch means the previous launch never finished starting up, so we
// delete the startup caches and do a clean full scan this time. One bad launch,
// then self-healed.
//
// NOTE: the beat/bar cache (.squareDesk/beatCache, Issue #1662) is deliberately NOT
//   deleted here. It is only read when a song is loaded, never during startup, so it
//   cannot be implicated in a startup failure -- and deleting it would force a slow
//   Vamp re-run for every song in the library, for no safety benefit.

QString MainWindow::startupBreadcrumbPath()
{
    if (musicRootPath.isEmpty()) {
        return QString();
    }
    return musicRootPath + "/.squaredesk/cache/startup.inprogress";
}

void MainWindow::beginStartupBreadcrumb()
{
    QString breadcrumb = startupBreadcrumbPath();
    if (breadcrumb.isEmpty()) {
        return; // no music directory yet (very first run) -- nothing cached, nothing to protect
    }

    QDir().mkpath(musicRootPath + "/.squaredesk/cache");

    if (QFileInfo::exists(breadcrumb)) {
        // The previous launch died during startup. Throw away the caches it left behind,
        //   so this launch does a normal full scan instead of reading them again.
        qDebug() << "STARTUP: previous launch did not finish starting up; discarding startup caches";
        QFile::remove(musicRootPath + "/.squaredesk/cache/pathStack.cache");
        QFile::remove(songLevelsCacheFilename());
    }

    QFile file(breadcrumb);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        file.close(); // contents don't matter; only its existence does
    }
}

void MainWindow::endStartupBreadcrumb()
{
    QString breadcrumb = startupBreadcrumbPath();
    if (!breadcrumb.isEmpty()) {
        QFile::remove(breadcrumb);
    }
}

// TIER 1 (Issue #1703). If pathStack.cache exists and every directory in it still has
// the same fingerprint (= same contents) as when it was written, appends the cached scan
// results to the pathStacks/soundfx maps (exactly what findFilesRecursively() would have
// produced) and returns true. Any mismatch, missing directory, or parse problem returns
// false, and the caller does a normal full rescan (Tier 2).
//
// This runs on every FileWatcher wakeup, so it is deliberately cheap: one readdir() per
// directory, and no file is ever opened. Tier 2 is the expensive one -- it opens and
// reads EVERY cuesheet to detect its dance level (~1.3s on a large library), then rewrites
// this cache and reloads the song table.
//
// Timing/verdict logging is left in place but commented out (see tier1Log below); uncomment it
// if a library ever starts rescanning on every wakeup and you need to know which directory
// keeps changing.
bool MainWindow::loadPathStackCacheIfValid()
{
    QElapsedTimer tier1;
    tier1.start();
    int dirCount = 0;
    int entryCount = 0;

    auto tier1Log = [&](const QString &verdict) {
        Q_UNUSED(verdict)
        // Uncomment to trace which directory keeps triggering a rescan:
        // qDebug().noquote() << QString("FILEWATCHER Tier 1: %1 dirs, %2 entries, %3 ms -> %4")
        //                           .arg(dirCount).arg(entryCount).arg(tier1.elapsed()).arg(verdict);
    };

    QFile file(musicRootPath + "/.squaredesk/cache/pathStack.cache");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        tier1Log("NO CACHE (full rescan)");
        return false; // no cache yet
    }
    QTextStream in(&file);
    if (in.readLine() != QString("version=") + kPathStackCacheVersion) {
        tier1Log("CACHE VERSION CHANGED (full rescan)");
        return false;
    }

    // parse (and validate D records) into locals first, so a mid-file mismatch
    // can't leave the real pathStacks half-populated
    QList<QString> newPathStack, newPathStackCuesheets, newPathStackReference;
    QMap<int, QString> newSoundFXpaths, newSoundFXnames;

    while (!in.atEnd()) {
        QString line = in.readLine();
        QStringList fields = line.split('\t');

        if (fields[0] == "D" && fields.size() == 3) {
            // fields[1] is "" for the music root itself, "/sub/dir" for everything below it
            dirCount++;
            if (directoryFingerprint(musicRootPath + fields[1], &entryCount) != fields[2]) {
                // contents added/removed/renamed here, or the directory is gone entirely
                // (fingerprint "" never matches a stored hash) -> full rescan needed
                tier1Log(QString("CHANGED at \"%1\" (full rescan)")
                             .arg(fields[1].isEmpty() ? QString("<music root>") : fields[1]));
                return false;
            }
        } else if ((fields[0] == "P" || fields[0] == "Q" || fields[0] == "R") && fields.size() == 2) {
            QString abs = absolutizePathStackEntry(fields[1], musicRootPath);
            if (abs.isEmpty()) {
                tier1Log("CORRUPT ENTRY (full rescan)");
                return false; // corrupt entry
            }
            if      (fields[0] == "P") { newPathStack.append(abs); }
            else if (fields[0] == "Q") { newPathStackCuesheets.append(abs); }
            else                       { newPathStackReference.append(abs); }
        } else if (fields[0] == "S" && fields.size() == 4) {
            newSoundFXnames.insert(fields[1].toInt(), fields[2]);
            newSoundFXpaths.insert(fields[1].toInt(), musicRootPath + fields[3]);
        } else {
            tier1Log("CORRUPT LINE (full rescan)");
            return false; // corrupt line
        }
    }

    if (dirCount == 0) {
        tier1Log("NO DIRECTORY RECORDS (full rescan)");
        return false; // not even the music root's own record -- don't trust it
    }

    tier1Log("UNCHANGED (no rescan)");

    // every directory's contents match: commit, mirroring what findFilesRecursively() appends
    pathStack->append(newPathStack);
    pathStackCuesheets->append(newPathStackCuesheets);
    pathStackReference->append(newPathStackReference);

    for (auto it = newSoundFXpaths.constBegin(); it != newSoundFXpaths.constEnd(); ++it) {
        soundFXfilenames.insert(it.key(), it.value());
    }
    for (auto it = newSoundFXnames.constBegin(); it != newSoundFXnames.constEnd(); ++it) {
        soundFXname.insert(it.key(), it.value());
        switch (it.key() + 1) { // same 1-based numbering as findFilesRecursively()
        case 1: ui->action_1->setText(it.value()); break;
        case 2: ui->action_2->setText(it.value()); break;
        case 3: ui->action_3->setText(it.value()); break;
        case 4: ui->action_4->setText(it.value()); break;
        case 5: ui->action_5->setText(it.value()); break;
        case 6: ui->action_6->setText(it.value()); break;
        default: break; // ignore all but the first 6 soundfx
        }
    }
    return true;
}

// Returns true iff a full findFilesRecursively() scan actually ran; false means the
// pathStack cache was valid (nothing changed in the music directory), which callers
// like musicRootModified() can use to skip reloading the UI (Issue #1669).
bool MainWindow::findMusic(QString mainRootDir, bool refreshDatabase, bool forceRescan)
{
    // qDebug() << "***** findMusic";
    PerfTimer t("findMusic", __LINE__);
    t.start(__LINE__);

    QString databaseDir(mainRootDir + "/.squaredesk");

    if (refreshDatabase)
    {
        // A user's first Clubs are made from their Sessions when the database opens.  They get the
        //   sessions' days and times as schedules only if those were in use (issue #1721).
        songSettings.setSeedClubSchedules(prefsManager.GetSessionDefault() != SessionDefaultPractice);
        songSettings.openDatabase(databaseDir, mainRootDir, false);
    }
    t.elapsed(__LINE__);

    // // always gets rid of the old pathstack and pathStackCuesheets
    pathStack->clear();
    pathStackCuesheets->clear();
    pathStackReference->clear();  // this one was missing, so every rescan appended ANOTHER copy of
                                  //   the reference files, and the Dance Program pulldown grew a
                                  //   duplicate entry per program per rescan (Issue #1680)

    // looks for files in the mainRootDir --------
    QDir rootDir1(mainRootDir);
    rootDir1.setFilter(QDir::Files | QDir::Dirs | QDir::NoDot | QDir::NoDotDot);

    QStringList qsl;
    QString starDot("*.");
    for (size_t i = 0; i < sizeof(music_file_extensions) / sizeof(*music_file_extensions); ++i)
    {
        qsl.append(starDot + music_file_extensions[i]);
    }
    for (size_t i = 0; i < sizeof(cuesheet_file_extensions) / sizeof(*cuesheet_file_extensions); ++i)
    {
        // qDebug() << "findMusic():" << cuesheet_file_extensions[i];
        qsl.append(starDot + cuesheet_file_extensions[i]);
    }

    rootDir1.setNameFilters(qsl);

    t.elapsed(__LINE__);

    // If nothing in the music directory changed since the last scan (checked via
    // each directory's entry listing), load the scan results from the pathStack cache instead of
    // walking the whole tree (Issue #1669). A MANUAL_RESCAN bypasses the cache.
    bool didFullScan = forceRescan || !loadPathStackCacheIfValid();

    // STATUS MESSAGE: START (and progress)
    // Add one more dot to "Scanning Music Directory" as each phase of the scan finishes, so a
    //   long scan grows "." -> "....." instead of sitting frozen on a fixed message.
    // Phases rather than a percentage: findFilesRecursively() discovers the tree as it walks it,
    //   so nothing here knows the total up front.  The dots are therefore NOT equal slices of
    //   time -- they just show that we are still making forward progress.
    // Nothing is shown on the cache-hit path: that is a ~50ms no-op, and flashing a scan message
    //   for it is exactly the flicker that Issue #1669 got rid of.
    // ExcludeUserInputEvents: we need the event loop to run far enough to repaint the status bar,
    //   but NOT far enough to deliver a click or a menu action that would re-enter findMusic()
    //   from inside the scan.
    int scanPhase = 0;
    auto scanProgress = [&]() {
        if (!didFullScan) {
            return;
        }
        ui->statusBar->showMessage("Scanning Music Directory" + QString(++scanPhase, '.'));
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    };

    scanProgress(); // "." -- starting the disk walk
    if (didFullScan) {
        findFilesRecursively(rootDir1, pathStack, pathStackCuesheets, pathStackReference, "", ui, &soundFXfilenames, &soundFXname);  // appends to the pathstack
        scanProgress(); // ".." -- tree walked, every cuesheet opened and levelled

        savePathStackCache(); // must happen BEFORE Apple Music / playlist entries get appended below
        scanProgress(); // "..." -- cache rewritten
    }

    t.elapsed(__LINE__);

    // Only pay the cost of computing the Levels column if it's actually visible (or was already
    // computed this session, e.g. the user toggled it on then off again) -- this is the dominant
    // cost of a rescan, so most users (who never enable the Levels column) skip it entirely.
    if (prefsManager.GetshowLevelsColumn() || songLevelsComputed) {
        computeSongLevels(); // figure out which songs have cuesheets at which dance levels, for the Levels column
        songLevelsComputed = true;
    } else {
        songLevelsByPath.clear();
    }
    scanProgress(); // "...." -- Levels column computed (or skipped, if it's not in use)

    // Bring the ?call cuesheet search index up to date (Issue #1598). Must happen BEFORE the
    //   Apple Music songs are appended below. A no-op if ?call searches aren't turned on, and
    //   only incremental (milliseconds) once the index has been built.
    updateCuesheetSearchIndex();

    t.elapsed(__LINE__);

    // APPLE MUSIC ------------
    // Re-read only when what we have is stale.  This used to run on EVERY call, including the
    //   ~50ms cache-hit path that every FileWatcher wakeup takes, and a large Apple Music library
    //   costs seconds to read -- for a change in the Music Directory, which can't change anything
    //   in Apple Music.  The callers that DO want a fresh read call invalidateAppleMusicImport()
    //   first: startup, Resync to Apple Music, Manual Rescan, the startup wizard, and the Apple
    //   Music, music root and Apple Music import settings in Preferences (issue #1784).
    if (prefsManager.GetenableAppleMusic()) {
#ifdef OLDAPPLEMUSICPLAYLISTS
        getAppleMusicPlaylists(); // and add them to the pathStackPlaylists, with newType == "AppleMusicPlaylistName$!$AppleMusicTitle", and fullPath = path to MP3 file on disk
#endif
#ifdef NEWAPPLEMUSICINTEGRATION
        if (!appleMusicImportCurrent) {
            getAppleMusicInfo(); // fills pathStackApplePlaylists and pathStackNewApplePlaylists, and the appleMusic*ByPath hashes
        }
#endif
    } else {
        // Sync is off, so nobody reads these.  Let the memory go, and make sure turning sync back
        //   on later reads Apple Music afresh rather than trusting a stale copy.
        appleMusicAllTracks.clear();
        appleMusicAllTracks.shrink_to_fit();
        appleMusicImportCurrent = false;
    }
    scanProgress(); // "....." -- Apple Music read (or skipped, if it's not enabled)

    t.elapsed(__LINE__);

    // LOCAL SQUAREDESK PLAYLISTS -------
    // getLocalPlaylists();  // and add them to the pathStackPlaylists, with newType == "PlaylistName%!% ", and fullPath = path to MP3 file on disk
    // t.elapsed(__LINE__);

    // // updateTreeWidget will reload the local Playlists, just clear it out first  NO
    // pathStackPlaylists->clear();  NO

    // updateTreeWidget() now clears the pathStackPlaylists, because it always reloads it
    updateTreeWidget(); // this will also show the Apple Music playlists, found just now
    t.elapsed(__LINE__);
    t.stop(__LINE__);

    // STATUS MESSAGE: END
    // If we put up the "Scanning Music Directory...." message above, we must take it back down
    //   again here.  Most callers overwrite the status bar themselves right after we return, but
    //   the Preferences dialog and the startup wizard did not, so the message stayed up forever
    //   (Issue #1719).  Doing it here means every caller is covered; the ones that set their own
    //   message afterwards simply overwrite this one, exactly as before.
    if (didFullScan) {
        ui->statusBar->showMessage(QString("Songs found: %1").arg(QString::number(pathStack->size())));
    }

    return didFullScan;

    // // DEBUG DEBUG DEBUG =========
    // for (const auto &a : *pathStack) {
    //     if (a.contains("Baker")) {
    //         qDebug() << "pathStack:" << a;
    //     }
    // }
    // for (const auto &a : *pathStackCuesheets) {
    //     if (a.contains("Baker")) {
    //         qDebug() << "pathStackCuesheets:" << a;
    //     }
    // }
    // // ===========================
}

// Incrementally add files that were just copied INTO the music directory (e.g. by
// drag/drop import from the Finder) to the pathStacks, and refresh the songTable,
// WITHOUT waiting for the FileWatcher's 2s debounce + full findFilesRecursively()
// disk walk (Issue #1664). Each entry is built exactly as findFilesRecursively()
// would have built it, so search/load/cuesheet-matching behave identically.
void MainWindow::addFilesToPathStacks(const QStringList &copiedFilePaths)
{
    for (const QString &finalPath : copiedFilePaths) {
        QFileInfo fi(finalPath);
        QString ext = fi.suffix().toLower();

        // mirror the nameFilters that findMusic() applies to the recursive scan
        bool knownExtension = false;
        for (size_t i = 0; i < sizeof(music_file_extensions) / sizeof(*music_file_extensions); ++i) {
            knownExtension = knownExtension || (ext == music_file_extensions[i]);
        }
        for (size_t i = 0; i < sizeof(cuesheet_file_extensions) / sizeof(*cuesheet_file_extensions); ++i) {
            knownExtension = knownExtension || (ext == cuesheet_file_extensions[i]);
        }
        if (!knownExtension) {
            continue;
        }

        // same "first sub-folder below the music root is the type" convention as findFilesRecursively()
        QString newType = (fi.path().replace(musicRootPath + "/", "").split("/"))[0];

        if (newType == "soundfx" || newType == "sd" || newType == "choreography" || newType == "reference") {
            continue; // never import destinations; findFilesRecursively() keeps these off the song pathStacks
        }

        if (newType == "lyrics" || finalPath.endsWith(".html") || finalPath.endsWith(".htm")) {
            QString entry = newType + "#!#" + finalPath + "#!#" + detectCuesheetLevel(finalPath);
            // a Replace copy re-imports an existing cuesheet, whose detected level may have
            // changed with the new contents: update the existing entry instead of duplicating it
            QString prefix = newType + "#!#" + finalPath + "#!#";
            bool found = false;
            for (int i = 0; i < pathStackCuesheets->size(); ++i) {
                if (pathStackCuesheets->at(i).startsWith(prefix)) {
                    (*pathStackCuesheets)[i] = entry;
                    found = true;
                    break;
                }
            }
            if (!found) {
                pathStackCuesheets->append(entry);
            }
        } else {
            QString entry = newType + "#!#" + finalPath;
            if (!pathStack->contains(entry)) { // a Replace copy already has an entry
                pathStack->append(entry);
            }
        }
    }

    // The steps below run even if the pathStacks did not change (e.g. every copy was a
    // "Replace" of an existing file): a Replace still sets the NEW tag, so the table must
    // refresh. (Since Issue #1703 a pure Replace no longer invalidates the cache at all --
    // the filename is unchanged, so no directory's fingerprint moves -- but re-saving it
    // is harmless, and keeps this path correct whatever the copies turned out to be.)

    // Keep the startup cache valid: the copies just added filenames to their destination
    // directories, which would otherwise invalidate the pathStack cache and force a full
    // scan at the next launch (Issue #1669). This also makes any later spurious FileWatcher
    // wakeup (e.g. iCloud's bird daemon touching xattrs after our 5s disable window) a cheap
    // no-op instead of a full rescan. Apple Music entries appended to pathStack after the
    // initial scan are excluded automatically: relativizePathStackEntry() drops paths not
    // under the root.
    savePathStackCache();

    // same Levels-column policy as findMusic(): only pay for it if it's in use
    if (prefsManager.GetshowLevelsColumn() || songLevelsComputed) {
        computeSongLevels();
        songLevelsComputed = true;
    }
    updateCuesheetSearchIndex(); // match just the new files, for ?call searches (Issue #1598)

    loadMusicList(nullptr, currentTypeFilter, true, true); // refresh whichever pathStack is showing
    filterMusic();                                         // and re-apply the current search filter

    ui->statusBar->showMessage(QString("Songs found: %1").arg(QString::number(pathStack->size())));
}
