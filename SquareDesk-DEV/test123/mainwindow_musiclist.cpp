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

// MainWindow: filling the song table from the path stack (loadMusicList), and
//   formatting its cells.

#include "globaldefines.h"

#include <QDateTime>
#include <QLocale>
#include <QSet>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "perftimer.h"
#include "tablenumberitem.h"
#include "songtitlelabel.h"
#include "songlistmodel.h"

#include "auditionbutton.h"

#include <algorithm>
#include <string>

#include <dirent.h>     // directoryFingerprint() reads directories with readdir() directly:
#include <sys/stat.h>   //   see the measurements in its comment (Issue #1703)

class InvisibleTableWidgetItem : public QTableWidgetItem {
private:
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
    QString text;
#pragma clang diagnostic pop
public:
    InvisibleTableWidgetItem(const QString &t);
    bool operator< (const QTableWidgetItem &other) const override;
    virtual ~InvisibleTableWidgetItem() override;
};

InvisibleTableWidgetItem::InvisibleTableWidgetItem(const QString &t) : QTableWidgetItem(), text(t) {}
InvisibleTableWidgetItem::~InvisibleTableWidgetItem() {}
bool InvisibleTableWidgetItem::operator< (const QTableWidgetItem &other) const
{
    const InvisibleTableWidgetItem *otherItem = dynamic_cast<const InvisibleTableWidgetItem*>(&other);
    //    return this->text < otherItem->text;
    return (QString::compare(text, otherItem->text, Qt::CaseInsensitive ) < 0 );
}

// --------------------------------------------------------------------------------
// filter from a pathStack into the songTable, BUT
//   nullptr: just refresh what's there (currentlyShowingPathStack)
//   pathStack, pathStackPlaylists: use one of these
//
// Note: if aPathStack == currentShowingPathStack, then don't do anything

// Where an Apple Music track's Label comes from (issue #1747).
//
// Precedence, not merging: the metadata field the user chose in Preferences > Apple Music wins
//   when it has something in it, and otherwise this says nothing at all and whatever
//   breakFilenameIntoParts() got from the filename stands.  The field is the one the user
//   curated; the filename is the one Music.app rewrites out from under them when a Title is
//   edited.  A song in the Music Directory never has an entry here, so it is unaffected.
bool MainWindow::appleMusicLabelFor(const QString &absPath,
                                    QString &label, QString &labelnum, QString &labelnum_extra) const
{
    auto it = appleMusicLabelByPath.constFind(absPath);
    if (it == appleMusicLabelByPath.constEnd()) {
        return false;   // not an Apple Music track, no Label field chosen, or that field is empty
    }

    label          = it.value().label;
    labelnum       = it.value().labelnum;
    labelnum_extra = it.value().labelnum_extra;
    return true;
}

// Both sources of a duration -- ITLibrary's totalTimeMS for an Apple Music track, and the file's
//   own header for a song in the Music Directory (issue #1753) -- give it in milliseconds.  The
//   Duration column wants "3:45", or "1:02:33" for the occasional long one.
static QString songDurationText(qint64 durationMS)
{
    if (durationMS <= 0) {
        return QString();   // not set, so show nothing rather than "0:00"
    }

    qint64 totalSeconds = (durationMS + 500) / 1000;   // nearest second
    qint64 hours   = totalSeconds / 3600;
    qint64 minutes = (totalSeconds / 60) % 60;
    qint64 seconds = totalSeconds % 60;

    if (hours > 0) {
        return QString("%1:%2:%3").arg(hours).arg(minutes, 2, 10, QChar('0')).arg(seconds, 2, 10, QChar('0'));
    }
    return QString("%1:%2").arg(minutes).arg(seconds, 2, 10, QChar('0'));
}

// ITLibrary reports a rating as 0-100 in steps of 20; the Rating column shows it the way the
//   Music app does, as five star slots (issue #1744).  Read-only: we never write back to the
//   Apple Music library.
static QString appleMusicRatingText(int rating)
{
    if (rating <= 0) {
        return QString();   // unrated, so show nothing rather than five empty stars
    }

    int stars = qBound(0, (rating + 10) / 20, 5);   // nearest star
    return QString(stars, QChar(0x2605)) + QString(5 - stars, QChar(0x2606));  // filled, then hollow
}

// The dates arrive as ISO 8601 from the ITLibrary reader.  Show them in the user's own short
//   format, e.g. "3/3/18, 1:39 PM" -- and sort on the parsed value, not on that text, which is
//   neither alphabetical nor numeric (issue #1744).
static QDateTime appleMusicDateOf(const std::string &iso8601)
{
    if (iso8601.empty()) {
        return QDateTime();
    }
    return QDateTime::fromString(QString::fromStdString(iso8601), Qt::ISODate).toLocalTime();
}

static QString appleMusicDateText(const QDateTime &when)
{
    if (!when.isValid()) {
        return QString();
    }
    return QLocale().toString(when, QLocale::ShortFormat);
}

// --------------------------------------------------------------------------------
// The Date Last Played cell (issue #1783).  Shown like Date Added, and for the same reason it is
//   a TableSortKeyItem: the text is in the user's own date format, so it sorts on the instant
//   instead.  A song that has never been played (in the clubs being shown) is not a missing
//   value, it is the oldest date of all (key 0), so it sorts at the BOTTOM of a most-recent-first
//   sort and the top of an oldest-first one.  Treating it as valueless put it at the TOP of a
//   descending sort, because Qt sorts descending by swapping the arguments to operator<
//   (issue #1815, the same bug as #1775 in the Rating column).
//
//   Always a fresh item rather than a setText(), because the sort key can't be changed on an
//   existing TableSortKeyItem.  Called when the list is loaded, when the ages are reloaded, and
//   when the current song is marked played.
//
//   The cell shows the DATE only, in the system's short date format -- QLocale::system() is the
//   one that follows the user's macOS date format preference (e.g. 2026/10/13 vs 10/13/26).  The
//   time is still there, in the tooltip, for anyone who wants it.
void MainWindow::setDateLastPlayedCell(int row, const QDateTime &lastPlayed, const QBrush &textBrush)
{
    const QLocale systemLocale = QLocale::system();
    const QString text = lastPlayed.isValid() ? systemLocale.toString(lastPlayed.date(), QLocale::ShortFormat)
                                              : QString();
    QTableWidgetItem *item = new TableSortKeyItem(text,
                                                  lastPlayed.isValid() ? static_cast<double>(lastPlayed.toMSecsSinceEpoch()) : 0.0);
    item->setForeground(textBrush);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    if (lastPlayed.isValid()) {
        item->setToolTip(systemLocale.toString(lastPlayed, QLocale::ShortFormat));  // date AND time
    }
    ui->songTable->setItem(row, kDateLastPlayedCol, item);
}

// --------------------------------------------------------------------------------
// Fill in the Duration cells of the rows that are already in the songTable, for songs in
//   the Music Directory (issue #1753).
//
// Called when the Duration column goes NOT VISIBLE -> VISIBLE.  While the column was off,
//   loadMusicList() deliberately didn't open any audio files, so those cells are empty and
//   have to be caught up now.  Only the local songs: an Apple Music track's Duration came from
//   ITLibrary and was filled in at load time whether the column was showing or not.
void MainWindow::fillDurationColumn()
{
    if (!prefsManager.GetshowDurationColumn()) {
        return;
    }

    const int rowCount = ui->songTable->rowCount();

    // Which songs are these, and which of them do we have to read?
    QList<QString> pathByRow;
    pathByRow.reserve(rowCount);

    QStringList localSongPaths;
    for (int row = 0; row < rowCount; row++) {
        QTableWidgetItem *pathItem = ui->songTable->item(row, kPathCol);   // origPath lives here
        QString origPath = (pathItem == nullptr ? QString() : pathItem->data(Qt::UserRole).toString());
        pathByRow.append(origPath);

        if (!origPath.isEmpty() && !appleMusicMetaByPath.contains(origPath)) {
            localSongPaths.append(origPath);
        }
    }

    if (localSongPaths.isEmpty()) {
        return;   // e.g. an Apple Music playlist is showing, so there is nothing for us to do
    }

    warmDurationCache(localSongPaths);

    // Sorting MUST be off while we do this.  setItem() on a sorted table re-sorts as it goes,
    //   which would shuffle the rows out from under pathByRow.
    const bool wasSorting = ui->songTable->isSortingEnabled();
    ui->songTable->setSortingEnabled(false);
    ui->songTable->blockSignals(true);

    for (int row = 0; row < rowCount; row++) {
        const QString &origPath = pathByRow[row];
        if (origPath.isEmpty() || appleMusicMetaByPath.contains(origPath)) {
            continue;
        }

        const qint64 durationMS = cachedSongDurationMS(origPath);
        const QString durationText = songDurationText(durationMS);

        // Same kind of cell loadMusicList() would have made: "3:45" sorts neither
        //   alphabetically nor numerically, so the value to sort on rides alongside it.
        TableSortKeyItem *item = new TableSortKeyItem(durationText, static_cast<double>(durationMS),
                                                      !durationText.isEmpty());
        QTableWidgetItem *oldItem = ui->songTable->item(row, kDurationCol);
        if (oldItem != nullptr) {
            item->setForeground(oldItem->foreground());   // the row's Type color, set at load time
        }
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
        if (!durationText.isEmpty()) {
            item->setToolTip(durationText);   // this column is narrow and elides
        }

        ui->songTable->setItem(row, kDurationCol, item);
    }

    ui->songTable->blockSignals(false);
    ui->songTable->setSortingEnabled(wasSorting);
}

// The playlist name and item number inside a pathStack entry's type field, for issue #1750's
//   de-duplication.  Three entry shapes reach loadMusicList():
//     "PlaylistName%!%pitch,tempo,NNN#!#AbsPath"        -- SquareDesk playlists, and Apple Music
//                                                          playlists routed through Playlists
//     "PlaylistName$!$NNN$!$Title#!#AbsPath"            -- Apple Music, pathStackApplePlaylists
//     "type#!#AbsPath"                                  -- a plain track, which has no playlist
// Returns false for that third shape, which is how the Tracks view opts out of de-duplication
//   (one pathStack entry per file on disk, so there is nothing there to collapse anyway).
static bool playlistEntryParts(const QString &entry, QString &playlistNameOut, QString &itemNumberOut)
{
    const QString typeField = entry.section("#!#", 0, 0);

    if (typeField.contains("%!%")) {
        playlistNameOut = typeField.section("%!%", 0, 0);
        // "pitch,tempo,NNN" -- the item number is the third field
        itemNumberOut = typeField.section("%!%", 1).section(",", 2, 2);
        return true;
    }

    if (typeField.contains("$!$")) {
        playlistNameOut = typeField.section("$!$", 0, 0);
        itemNumberOut = typeField.section("$!$", 1, 1);
        return true;
    }

    return false;
}

// Issue #1750.  A song that is on more than one playlist has one pathStack entry PER PLAYLIST --
//   Apple's ITLibrary resolves each smart playlist's rules separately and hands back its own
//   track list, and SquareDesk playlists are read one file at a time -- so an aggregate view that
//   takes every entry showed the same file on disk once per playlist it belongs to.
// Collapses those to one row apiece, keeping the entry whose playlist name sorts first
//   (case-insensitively), then the lowest item number within that playlist.  A deterministic
//   winner matters because entries arrive in Apple's allPlaylists order, which is not ours and
//   can change between resyncs -- "keep whichever came first" would have shuffled the surviving
//   row's Playlist and # columns from launch to launch.
// playlistsByPathOut collects every playlist each surviving path is on, for the Playlist cell's
//   tooltip, so collapsing the rows doesn't silently throw that away.
// Entries with no playlist name (plain tracks) are passed through untouched and unsorted.
static QStringList dedupePlaylistEntriesByPath(const QStringList &entries,
                                               QHash<QString, QStringList> &playlistsByPathOut)
{
    QHash<QString, QString> bestEntryByPath;  // absolute path -> winning entry so far
    QHash<QString, QString> bestKeyByPath;    // absolute path -> that entry's sort key
    QStringList result;                       // non-playlist entries, in their original order

    for (const QString &entry : entries) {
        QString playlistName;
        QString itemNumber;
        if (!playlistEntryParts(entry, playlistName, itemNumber)) {
            result.append(entry); // a plain track -- nothing to de-dupe it against
            continue;
        }

        const QString absPath = entry.section("#!#", 1);
        // Item numbers are zero-padded to a fixed 3 digits by both writers, so comparing them
        //   as strings is the same as comparing them as numbers.
        const QString key = playlistName.toLower() + "\n" + itemNumber;

        playlistsByPathOut[absPath].append(playlistName);

        auto bestKey = bestKeyByPath.constFind(absPath);
        if (bestKey == bestKeyByPath.constEnd() || key < bestKey.value()) {
            bestKeyByPath[absPath] = key;
            bestEntryByPath[absPath] = entry;
        }
    }

    // Emit the survivors in the order their paths were first seen, so the table's pre-sort
    //   contents don't depend on QHash's iteration order.
    QSet<QString> emitted;
    for (const QString &entry : entries) {
        QString playlistName;
        QString itemNumber;
        if (!playlistEntryParts(entry, playlistName, itemNumber)) {
            continue; // already appended above
        }
        const QString absPath = entry.section("#!#", 1);
        if (emitted.contains(absPath)) {
            continue;
        }
        emitted.insert(absPath);
        result.append(bestEntryByPath.value(absPath));
    }

    for (auto it = playlistsByPathOut.begin(); it != playlistsByPathOut.end(); ++it) {
        it.value().sort(Qt::CaseInsensitive);
        it.value().removeDuplicates();  // a song listed twice in ONE playlist names it only once
    }

    return result;
}

// Everything loadMusicList() looks up once, before the loop, and then uses for every row.
struct MainWindow::SongTableLoadContext {
    // Are we showing the treeWidget's Apple Music section?  See loadMusicList().
    bool showingAppleMusic = false;

    QHash<QString, QStringList> playlistsByPath; // abs path -> every playlist it's on, for the tooltip

    // Batch-fetched SQLITE data, keyed by the music-root-relative path (Issue #1669)
    QHash<QString, SongSetting> settingsByFilename;
    QHash<QString, QString> agesByFilename;
    QHash<QString, QDateTime> lastPlayedByFilename;   // same query, issue #1783

    QFont songTableFont;  // for the QLabels that implement the Title-with-Tags field
    QIcon auditionIcon;   // decoded from the PNG resource ONCE, rather than once per row (Issue #1669)

    // canonicalPath() is a filesystem call (realpath), so don't make it once per SONG, just
    // once per DIRECTORY (many songs share a directory), cached here (Issue #1669)
    QHash<QString, bool> dirIsMusicRoot; // fi.path() -> (canonicalPath of that dir == musicRootPath)
};

void MainWindow::loadMusicList(QList<QString> *aPathStack, QString typeFilter, bool forceFilter, bool reloadPaletteSlots, bool suppressSelectionChange)
{
    // qDebug() << "loadMusicList: " << typeFilter << forceFilter << reloadPaletteSlots;

    // if (aPathStack != nullptr) {
    //     int size0 = aPathStack->size();
    //     qDebug() << "aPathStack.size" << size0;
    //     if (size0 > 0) {
    //             // qDebug() << "aPathStack[0]" << pathStack[0];
    //     }
    // } else {
    //     qDebug() << "aPathStack == nullptr";
    // }

    // if (currentlyShowingPathStack != nullptr) {
    //     int sizeA = currentlyShowingPathStack->size();
    //     qDebug() << "currentlyShowingPathStack.size" << sizeA;
    //     if (sizeA > 0) {
    //             // qDebug() << "pathStack[0]" << pathStack[0];
    //     }
    // } else {
    //     qDebug() << "currentlyShowingPathStack == nullptr";
    // }

    // if (pathStack != nullptr) {
    //     int size1 = pathStack->size();
    //     qDebug() << "pathStack.size" << size1;
    //     if (size1 > 0) {
    //             // qDebug() << "pathStack[0]" << pathStack[0];
    //     }
    // } else {
    //     qDebug() << "pathStack == nullptr";
    // }

    // if (pathStackPlaylists != nullptr) {
    //     int size2 = pathStackPlaylists->size();
    //     qDebug() << "pathStackPlaylists.size" << size2;
    //     if (size2 > 0) {
    //             // qDebug() << "pathStackPlaylists[0]" << pathStackPlaylists[0];
    //     }
    // } else {
    //     qDebug() << "pathStackPlaylists == nullptr";
    // }

    // if (pathStackApplePlaylists != nullptr) {
    //     int size3 = pathStackApplePlaylists->size();
    //     qDebug() << "pathStackApplePlaylists.size" << size3;
    //     if (size3 > 0) {
    //             // qDebug() << "pathStackApplePlaylists[0]" << pathStackApplePlaylists[0];
    //     }
    // } else {
    //     qDebug() << "pathStackApplePlaylists == nullptr";
    // }

    // if ((currentlyShowingPathStack != nullptr) && (aPathStack == currentlyShowingPathStack)) {
    //     return; // just return, because it's already up to date
    // }

    if (!forceFilter && (currentTypeFilter == typeFilter)) {
        return; // nothing to do, if not a forced refresh and what's showing is what was asked for
    }

    // if we get here, for sure we are refreshing the contents of the songTable --------

    // qDebug() << "***** loadMusicList()";
    PerfTimer t("loadMusicList", __LINE__);
    t.start(__LINE__);

    clearSongTableForReload();

    // if we passed in nullptr, just use whatever is currently loaded
    if (aPathStack == nullptr) {
        aPathStack = currentlyShowingPathStack; // just refresh the one that's already there (forced reload to pick up changes)
    }

    SongTableLoadContext ctx;

    // Are we showing the treeWidget's Apple Music section?  Every entry in that stack came from
    //   Apple Music and no entry in any other stack did, so this is the per-row answer too
    //   (issue #1751).
    // It has to be asked of the VIEW rather than of the song's path: a local SquareDesk playlist
    //   is free to contain a file that Apple Music also has in a playlist, and a row in THAT
    //   playlist is not an Apple Music row -- it should keep its filename-derived title and its
    //   plain Type, exactly as it did before Apple Music was ever turned on.
    ctx.showingAppleMusic = (aPathStack == pathStackNewApplePlaylists);

    bool takeAll = (typeFilter == "") || (typeFilter == "Tracks") || (typeFilter == "Playlists") || (typeFilter == "Apple Music"); // NOTE: lack of final slash, means this is top level request
    // qDebug() << "loadMusicList filtering:" << typeFilter << takeAll;

    // first, filter down to just those string that are the type we are looking for -------
    QStringList justMyType = pathStackEntriesOfType(*aPathStack, typeFilter, takeAll);
    t.elapsed(__LINE__);

    // qDebug() << "justMyType.size() = " << justMyType.size();

    // second, make sure that only audio files are left  -------
    // iterate over every item in the pathStack, and stick songs into the songTable
    //   with their SQLITE DB info populated later (when songs are visible)
    static QRegularExpression musicRegex(".*\\.(mp3|m4a|wav|flac)$", QRegularExpression::CaseInsensitiveOption); // match with music extensions
    QStringList justMusic = justMyType.filter(musicRegex); // we are interested only in songs here
    t.elapsed(__LINE__);

    // third, collapse a song that is on several playlists down to a single row (issue #1750) -----
    // ONLY in the views that span more than one playlist.  Two of those: the top-level nodes
    //   (takeAll), and a playlist FOLDER, whose type filter ends in "/" because
    //   on_treeWidget_itemSelectionChanged() appends one to any node with children -- e.g.
    //   selecting the folder "Smarties" shows the contents of "Smarties/Hello", "Smarties/Jai",
    //   and so on, and a song on two of those was still showing twice.
    // A LEAF playlist is excluded, and must be: it is already narrowed to one playlist by the
    //   type filter above, and has to keep every entry, because that IS the playlist -- item
    //   numbers, repeats and all.
    if (takeAll || typeFilter.endsWith("/")) {
        justMusic = dedupePlaylistEntriesByPath(justMusic, ctx.playlistsByPath);
    }
    t.elapsed(__LINE__);

    // qDebug() << "justMusic.size() = " << justMusic.size();

    ui->songTable->setRowCount(justMusic.length()); // make all the rows at once for speed

    // From here until the rows are filled in, don't let each cell we write notify the view --
    //   with macOS accessibility active, every one of those rebuilt the table's whole row list,
    //   which made Tracks take seconds (issue #1770).  Turned off again after the loop.
    ui->songTable->setBulkLoading(true);
    t.elapsed(__LINE__);

    warmDurationCacheForSongTable(justMusic);
    t.elapsed(__LINE__);

    // Batch-fetch the SQLITE data for all songs up front in just 2 queries (Issue #1669),
    // instead of ~3 single-row queries per song inside the loop below (SQLite is much
    // faster at one big SELECT than at thousands of small ones). The loop then does
    // cheap hash lookups, keyed by the music-root-relative path (see removeRootDirs()).
    songSettings.loadSettingsForAllSongs(ctx.settingsByFilename);
    songSettings.getSongAges(ctx.agesByFilename, &ctx.lastPlayedByFilename);

    t.elapsed(__LINE__);

    // The font that we'll use for the QLabels that are used to implement the Title-with-Tags field.
    // Use the current zoomed font (kept up-to-date by setSongTableFont), so that the Title column
    //   reflects the current zoom level when the table is repopulated, e.g. by clicking in the
    //   treeWidget (Issue #1654).
    ctx.songTableFont = currentSongTableFont;

    // int totalNumberOfSquareDeskSongs = 0;
    // int totalNumberOfAppleSongs = 0;

    // The audition button icon, decoded from the PNG resource ONCE, rather than once per row (Issue #1669)
    ctx.auditionIcon = QIcon(":/graphics/icons8-square-play-button-100.png");

    int i = 0;
    for (const auto &s : justMusic) {
        // qDebug() << "s:" << s;
        if (fillSongTableRow(i, s, ctx)) {
            i++;
        }
    }

    t.elapsed(__LINE__);

    // filterMusic(); // I don't think this is needed here.

    sizeAndSortSongTableAfterReload();

        ui->songTable->show();

    if (!suppressSelectionChange) {
        selectFirstSongTableRowAfterReload();
    } else {
        // qDebug() << "SELECTION/FOCUS CHANGE SUPPRESSED";
    }

    t.elapsed(__LINE__);

    if (reloadPaletteSlots) {
        reloadTracksPaletteSlots();
    }

    t.stop(__LINE__);

    if (aPathStack != nullptr) {
        currentlyShowingPathStack = aPathStack; // we're showing either the one we were given (pathStack, pathStackPlaylists), or we just refreshed the currently showing one
    }

    currentTypeFilter = typeFilter;

    ui->songTable->updateSlackColumn();  // resizeColumnToContents() above changed the slack
}

// loadMusicList(): empty the song table, and set up its columns and headers.
void MainWindow::clearSongTableForReload()
{
    // for performance ---
    ui->songTable->hide();
    ui->songTable->setSortingEnabled(false);
    ui->songTable->blockSignals(true);  // block signals, so changes are not recursive

    // clear out the table
    ui->songTable->setRowCount(0);
    ui->songTable->setColumnCount(kNumSongTableCols);

    QStringList m_TableHeader;
    m_TableHeader << "" << "Type" << "Label" << "Title" << "Levels" << "Recent" << "Age" << "Pitch" << "Tempo"
                  << "Album" << "Album Artist" << "Composer" << "Comments" << "Year" << "Duration"
                  << "Artist" << "Rating" << "Date Added" << "Date Last Played"
                  << "Playlist" << "#";
    ui->songTable->setHorizontalHeaderLabels(m_TableHeader);
    // AlignLeft on its own says nothing about the vertical, which then defaults to the TOP.  The
    //   older columns don't show it because updateSongTableColumnView() sets an explicit
    //   alignment on their header items, and setHorizontalHeaderLabels() reuses existing items
    //   rather than replacing them -- so only newly added columns, i.e. the Apple Music ones,
    //   came out top-aligned.  Fixed in the default, so any column added later is right too.
    ui->songTable->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    ui->songTable->horizontalHeader()->setVisible(true);
}

// loadMusicList(): the entries of a path stack that belong in the view selected by typeFilter.
//   takeAll is true for the top-level nodes, which show everything.
QStringList MainWindow::pathStackEntriesOfType(const QList<QString> &aPathStack, const QString &typeFilter, bool takeAll)
{
    // QString startsWithTypeFilter(QString("^") + typeFilter + ".*");
    // static QRegularExpression typeFilterRegex(startsWithTypeFilter);
    // QStringList justMyType = aPathStack->filter(typeFilterRegex);

    // NOTE: Items can look like:
    // "patter#!#/Users/mpogue/Library/Mobile Documents/com~apple~CloudDocs/SquareDance/squareDanceMusic_iCloud/patter/RIV 842 - Bluegrass Swing.mp3"
    // "singing#!#/Users/mpogue/Library/Mobile Documents/com~apple~CloudDocs/SquareDance/squareDanceMusic_iCloud/singing/HH 5363 -  I Just Called To Say I Love You.mp3"
    // "StarEights/StarEights_2024.07.21%!%0,126,03#!#/Users/mpogue/Library/Mobile Documents/com~apple~CloudDocs/SquareDance/squareDanceMusic_iCloud/patter/TBT 918 - Bad Guy.mp3"
    // "Second Playlist$!$04$!$Butterfly (Instrumental)#!#/Users/mpogue/Music/iTunes/iTunes Media/Music/Swingrowers/Butterfly - Single/02 Butterfly (Instrumental).m4a"

    QStringList justMyType;
    QString typeFilterNarrow  = typeFilter + "#!#"; // type must exactly equal, not just a prefix of
    QString typeFilterNarrow2 = typeFilter + "%!%"; // special delimiter for SquareDesk playlists
    QString typeFilterNarrow2b = typeFilter;        // special case for non-leaf nodes of SquareDesk playlists
    QString typeFilterNarrow3 = typeFilter + "$!$"; // special delimiter for Apple playlists

    for (auto const &item : aPathStack) {
        // qDebug() << "ITEM:" << item;
        if (takeAll
                || item.startsWith(typeFilterNarrow) // Tracks
                || item.startsWith(typeFilterNarrow2) // SquareDesk playlists (e.g. "Jokers/2024/Jokers_2024.01.23")
                || item.startsWith(typeFilterNarrow3) // Apple playlists
                || (typeFilter.endsWith("/") && item.startsWith(typeFilterNarrow2b))  // SquareDesk non-leaf playlists (e.g. "Jokers/2024")
            ) {
            // qDebug() << "TAKEN:" << item;
            justMyType.append(item);
        }
    }
    return justMyType;
}

// loadMusicList(): read the durations of the songs about to be shown, if the Duration column is on.
void MainWindow::warmDurationCacheForSongTable(const QStringList &justMusic)
{
    // DURATION for songs in the Music Directory (issue #1753) -----
    // Only when the Duration column is actually showing.  Reading a duration means opening the
    //   audio file, and a user who leaves the column off -- which is the default -- should never
    //   pay for that.
    // Test the PREFERENCE, not isColumnHidden(): at startup this function runs BEFORE
    //   updateSongTableColumnView() has hidden anything, so isColumnHidden() would answer false
    //   for every column and we would scan the whole Music Directory on every launch.
    // Apple Music tracks are left out: ITLibrary already handed us their totalTimeMS, and some of
    //   them are cloud-only or DRM'd and not ours to open.  Viewing an Apple Music playlist
    //   therefore reads nothing at all.
    if (prefsManager.GetshowDurationColumn()) {
        QStringList localSongPaths;
        localSongPaths.reserve(justMusic.length());
        for (const auto &s : justMusic) {
            QString origPath = s.section("#!#", 1);   // "type#!#/path/to/song.mp3"
            if (!origPath.isEmpty() && !appleMusicMetaByPath.contains(origPath)) {
                localSongPaths.append(origPath);
            }
        }
        warmDurationCache(localSongPaths);   // almost always a no-op; see the cache in mainwindow.h
    }
}

// loadMusicList(): fill in row i of the song table from one path stack entry s.
//   Returns false, and fills in nothing, for an entry that is not a song (Issue #298).
bool MainWindow::fillSongTableRow(int i, const QString &s, SongTableLoadContext &ctx)
{
    QStringList sl1 = s.split("#!#");

    QString type     = sl1[0];  // the type (of original pathname, before following aliases)
    QString origPath = sl1[1];  // everything else

    // NO:
    // QStringList pathParts = origPath.split("/");
    // QString typeFromPath = pathParts[pathParts.size()-2]; // second-to-last path part is the assumed type

    // YES:
    QString typeFromPath = filepath2SongCategoryName(origPath);

    QFileInfo fi(origPath);
    QString dirPath = fi.path();
    auto dirIter = ctx.dirIsMusicRoot.constFind(dirPath);
    if (dirIter == ctx.dirIsMusicRoot.constEnd()) {
        dirIter = ctx.dirIsMusicRoot.insert(dirPath, QFileInfo(dirPath).canonicalFilePath() == musicRootPath);
    }
    if (dirIter.value()) {
        typeFromPath = ""; // song lives directly in the music root dir, so it has no type
    }

    // qDebug() << "origPath: " << origPath;
    // double check that type is non-music type (see Issue #298)
    if (type == "reference" || type == "soundfx" || type == "sd") {
        return false;
    }

    // --------------------------------
    QString label = "";
    QString labelnum = "";
    QString labelnum_extra = "";
    QString title = "";
    QString shortTitle = "";
    QString baseName = fi.completeBaseName();

    // e.g. "/Users/mpogue/__squareDanceMusic/patter/RIV 307 - Going to Ceili (Patter).mp3" --> "RIV 307 - Going to Ceili (Patter)"
    breakFilenameIntoParts(baseName, label, labelnum, labelnum_extra, title, shortTitle);

    // An Apple Music track whose chosen metadata field holds its Label overrides what the
    //   filename said.  Deliberately BEFORE labelnum_extra is folded in below, so that both
    //   sources end up spelled the same way (issue #1747).
    appleMusicLabelFor(origPath, label, labelnum, labelnum_extra);

    labelnum += labelnum_extra;

    // "patter"/"singing"/"called"/"extras", for an Apple Music track whose Type was worked
    //   out from its metadata by Preferences > Apple Music.  Empty for everything else, and
    //   for Apple Music tracks when no Type field has been chosen (issue #1740, item 6).
    QString appleMusicType;

    applyPlaylistEntryTypeAndTitle(origPath, ctx.showingAppleMusic, type, title, shortTitle, appleMusicType);

    QColor textCol = songTableTextColor(typeFromPath, appleMusicType);
    QBrush textBrush(textCol); // make a brush for most of the widgets

    // PLAYLIST HANDLING -----
    // NOTE: PLAYLISTS NOT IN DARK SONG TABLE!
    // look up origPath in the path2playlistNum map, and reset the s2 text to the user's playlist # setting (if any)
    // QString s2("");
    // if (path2playlistNum.contains(origPath)) {
    //     s2 = path2playlistNum[origPath];
    // }
    // TableNumberItem *newTableItem4 = new TableNumberItem(s2);

    // newTableItem4->setTextAlignment(Qt::AlignCenter);
    // newTableItem4->setForeground(textCol);
    // // # items are editable by default
    // ui->songTable->setItem(i, kNumberCol, newTableItem4);

    // # COLUMN IS NOW USED FOR AUDITION BUTTONS -----
    addAuditionButtonToSongTableRow(i, origPath, ctx.auditionIcon);

    // TYPE FIELD -----
    QTableWidgetItem *twi1 = new QTableWidgetItem(type);
    twi1->setForeground(textBrush);
    twi1->setFlags(twi1->flags() & ~Qt::ItemIsEditable);      // not editable
    QStringList typeTooltipLines;
    if (!appleMusicType.isEmpty()) {
        // e.g. 'Apple Music: Grouping = "Hoedown", so Type is patter'.  Without this there is
        //   no way to see WHY a track came out the Type it did (issue #1740).
        typeTooltipLines << appleMusicTypeReasonByPath.value(origPath);
    }
    if (!typeTooltipLines.isEmpty()) {
        twi1->setToolTip(typeTooltipLines.join("\n"));
    }
    ui->songTable->setItem(i, kTypeCol, twi1);

    setSongTablePlaylistCells(i, s, origPath, ctx.playlistsByPath, textBrush);

    // LABEL + LABELNUM FIELD -----
    QTableWidgetItem *twi2 = new QTableWidgetItem((label + " " + labelnum).simplified());
    twi2->setForeground(textBrush);
    twi2->setFlags(twi2->flags() & ~Qt::ItemIsEditable);      // not editable
    {
        // e.g. 'Apple Music: Album = "RYL-220"'.  Without this there is no way to see WHERE a
        //   Label came from, which matters now that it can come from either the filename or a
        //   metadata field (issue #1747).
        const QString labelReason = appleMusicLabelReasonByPath.value(origPath);
        if (!labelReason.isEmpty()) {
            twi2->setToolTip(labelReason);
        }
    }
    ui->songTable->setItem(i, kLabelCol, twi2);

    setSongTableMetadataCells(i, origPath, ctx.songTableFont, textBrush);

//         INVISIBLE TABLE WIDGET ITEM -----
//         FYI: THIS IS FOR SORTING...
    InvisibleTableWidgetItem *titleItem(new InvisibleTableWidgetItem(title));
    titleItem->setFlags(titleItem->flags() & ~Qt::ItemIsEditable);      // not editable
    ui->songTable->setItem(i, kTitleCol, titleItem);

    // TITLE WIDGET (WITH TAGS) -----
    // The songs.filename key for this row: the music-root-relative path for a Music Directory
    //   song, or the persistentID for an Apple Music track (issue #1747).  Has to match what
    //   loadSettingsForAllSongs()/getSongAges() keyed their hashes by, which is that column.
    QString normalizedPath = songSettings.songKeyFor(origPath);
    SongSetting settings = ctx.settingsByFilename.value(normalizedPath); // batch-fetched above (default SongSetting, if not in the DB)
    if (settings.isSetTags()) {
        songSettings.addTags(settings.getTags());
    }

    // format the title string --
    QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), textCol.name()));
    SongTitleLabel *titleLabel = new SongTitleLabel(this);
    titleLabel->setTextFormat(Qt::RichText);
    titleLabel->setText(titlePlusTags);
    titleLabel->textColor = textCol.name();  // remember the text color, so we can restore it when deselected
    titleLabel->setFont(ctx.songTableFont);

    ui->songTable->setCellWidget(i, kTitleCol, titleLabel);

    // LEVELS FIELD -----
    QTableWidgetItem *twiLevels = new QTableWidgetItem(songLevelsByPath.value(origPath, ""));
    twiLevels->setForeground(textBrush);
    twiLevels->setTextAlignment(Qt::AlignCenter);
    twiLevels->setFlags(twiLevels->flags() & ~Qt::ItemIsEditable);      // not editable
    ui->songTable->setItem(i, kLevelsCol, twiLevels);

    setSongTablePlayHistoryCells(i, origPath, normalizedPath, fi.completeBaseName(), ctx, textBrush);

    // ((SongTitleLabel *)(ui->songTable->cellWidget(i, kTitleCol)))->setSongUsed(true || recentString != ""); // rewrite the song's title to be strikethrough and/or green background

    setSongTablePitchTempoCells(i, settings, textBrush);

    // PATH FIELD (VARIANT SAVED IN INVISIBLE LOCATION) -----
    // keep the path around, for loading in when we double click on it
    ui->songTable->item(i, kPathCol)->setData(Qt::UserRole, QVariant(origPath)); // path set on cell in col 0

//        if (i < 10) {
//            qDebug() << type << label << labelnum << title << shortTitle; // << titlePlusTags;
//        }

    return true;
}

// fillSongTableRow(): for an Apple Music or SquareDesk playlist entry, override the Type and
//   Title that the filename gave.  type comes in as the part of the entry before "#!#".
void MainWindow::applyPlaylistEntryTypeAndTitle(const QString &origPath, bool showingAppleMusic,
                                                QString &type, QString &title, QString &shortTitle,
                                                QString &appleMusicType)
{
    QString pitchOverride = "";
    QString tempoOverride = "";

    if (type.contains("$!$")) {
        // This is Apple Music, so we're going to override everything that breakFilenameIntoParts did (or tried to do)
        // e.g. "ApplePlaylistName$!$lineNumber$!$Short Title from Apple Music#!#FullPathname"
        QStringList sl10 = type.split("$!$");
        title = sl10[2];
        shortTitle = title;

        // The Type its metadata says it is, or blank -- see the playlist branch below (issue #1799).
        appleMusicType = appleMusicTypeByPath.value(origPath);
        type = appleMusicType;

        // The Label used to be forced to the literal "Apple Music" here, with the number
        //   blanked -- which collapsed every Apple Music track into one bucket, so the Label
        //   column couldn't be sorted or filtered by an actual label, and disagreed with the
        //   playlist branch below, which has always kept what the filename said.  Both
        //   branches now go through breakFilenameIntoParts() plus appleMusicLabelFor() above,
        //   so the same song gets the same Label in either view (issue #1747).
        // totalNumberOfAppleSongs++;
    } else if (type.contains("%!%")) {
        // This is a SquareDesk Playlist, so we're going to override everything that breakFilenameIntoParts did (or tried to do)
        // e.g. "SquareDeskPlaylistName%!%pitch,tempo#!#FullPathname"
        QStringList sl11 = type.split("%!%");
        QString pitchTempo = sl11[1];
        QStringList sl12 = pitchTempo.split(",");
        QString pitchOverride = sl12[0]; // TODO: implement this!
        QString tempoOverride = sl12[1]; // not "" if there is an override because playlist
        // label = "Playlist";
        // title = lineNumber + " - " + title; // use the default SquareDesk name (from the FullPathname), but prepend the line number and a dash
        shortTitle = title;

        // Apple Music rows.  This used to be decided by looking for an Apple symbol on the
        //   playlist NAME, which is how these entries were told apart back when they shared
        //   pathStackPlaylists with the local playlists.  Their names are plain now, and the
        //   section they are in is what identifies them (issue #1751).
        if (showingAppleMusic) {
            // Use the title Apple Music knows, not the one derived from the filename: it has
            //   no track number in front of it, and it can contain colons.
            // Straight out of the hash, rather than by scanning allAppleMusicPlaylists for a
            //   matching path once per row, as this used to do.
            auto appleTitle = appleMusicTitleByPath.constFind(origPath);
            if (appleTitle != appleMusicTitleByPath.constEnd()) {
                title = appleTitle.value();
                title.replace("/", QChar(APPLE_MUSIC_SLASH_UNICODE)); // same character the palette slots use, so the title matches there (issue #1778)
                shortTitle = title;
            }

            // An Apple Music track's Type is the Type its metadata says it is, per Preferences >
            //   Apple Music (issue #1740, item 6), and blank when no Type field has been chosen.
            //   It used to be "<GREEK XI> <APPLE> PlaylistName 003", with the Type put in front
            //   or not as a Preferences setting chose; the playlist name and number were only
            //   there to keep the rows in playlist order, which the Playlist and # columns do
            //   now, so that setting is gone too (issue #1799).
            appleMusicType = appleMusicTypeByPath.value(origPath);
            type = appleMusicType;
        } else {
            // A SquareDesk playlist row's Type is the song's own Type, the same word the
            //   Tracks view shows for it: the first folder under the Music Directory (see
            //   findFilesRecursively()), and blank for a song that sits in the Music Directory
            //   itself.  It used to be "<GREEK XI> PlaylistName 003", which was only there to
            //   keep the rows in playlist order; the Playlist and # columns do that now
            //   (issue #1799).
            type = "";
            if (origPath.startsWith(musicRootPath + "/")) {
                const QString relPath = origPath.mid(musicRootPath.length() + 1);
                if (relPath.contains("/")) {
                    type = relPath.section("/", 0, 0);
                }
            }
        }
        // labelnum = "";
        // labelnum_extra = "";
    } else {
        // totalNumberOfSquareDeskSongs++; // only count songs, not playlist entries
    }
}

// fillSongTableRow(): the text color of a row, from the user's color preferences for its Type.
QColor MainWindow::songTableTextColor(const QString &typeFromPath, const QString &appleMusicType)
{
    QColor textCol;

    // User preferences for colors
    // qDebug() << "origPath/typeFromPath:" << typeFromPath << origPath;
    QString cType = typeFromPath.toLower();  // type for Color purposes
    if (cType.right(1)=="*") {
        cType.chop(1);  // remove the "*" for the purposes of coloring
    }

    // An Apple Music track has no type folder in its path, so typeFromPath is empty and it
    //   used to fall through to the xtras color no matter what it actually was.  Now that
    //   its Type comes from its metadata, color it like any other song of that Type.
    if (!appleMusicType.isEmpty()) {
        cType = appleMusicType;
    }

    // if (songTypeNamesForExtras.contains(cType)) {
    //     textCol = QColor(extrasColorString);
    // }
    // else if (songTypeNamesForPatter.contains(cType)) {
    //     textCol = QColor(patterColorString);
    // }
    // else if (songTypeNamesForSinging.contains(cType)) {
    //     textCol = QColor(singingColorString);
    // }
    // else if (songTypeNamesForCalled.contains(cType)) {
    //     textCol = QColor(calledColorString);
    // } else {
    //     // textCol = QColor(QColor("#A0A0A0"));  // if not a recognized type, color it white-ish
    //     textCol = QColor(extrasColorString);  // if not a recognized type, color it the xtras color (so user can control it)
    // }

    if (cType == "patter") {
        textCol = QColor(patterColorString);
    } else if (cType == "singing") {
        textCol = QColor(singingColorString);
    } else if (cType == "called") {
        textCol = QColor(calledColorString);
    } else if (cType == "extras") {
        textCol = QColor(extrasColorString);
    } else {
        textCol = QColor(extrasColorString); // if not a recognized type, color it the xtras color (so user can control it)
    }

    return textCol;
}

// fillSongTableRow(): the audition (preview) button in the # column of a row.
void MainWindow::addAuditionButtonToSongTableRow(int i, const QString &origPath, const QIcon &auditionIcon)
{
    QTableWidgetItem *auditionItem = new QTableWidgetItem();

    // parented to the table, so the button always has an owner. setCellWidget() below
    //   reparents it to the table's viewport, which is where it ends up either way --
    //   this just means it is never briefly a parentless top-level widget. (Issue #1687)
    auditionButton *auditionButton1 = new auditionButton(ui->songTable);
    auditionButton1->setFlat(true);
    auditionButton1->setObjectName("auditionButton");
    auditionButton1->origPath = origPath;

    connect(auditionButton1, &QPushButton::pressed, this,
            [this]() {
                auditionSingleShotTimer.stop();
                auditionInProgress = true;
                // qDebug() << "setting auditionInProgress to true";

                QString origPath = ((auditionButton *)(sender()))->origPath;
                // qDebug() << "AUDITION PATH:" << origPath;

                auditionStart(origPath);
            });

    connect(auditionButton1, &QPushButton::released, this,
            [this]() {
                // QModelIndexList list = this->ui->songTable->selectionModel()->selectedRows();
                // int row = list.at(0).row();
                // QString origPath = this->ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
                // qDebug() << "QPushButton released, row:" << row << origPath;
                this->auditionPlayer.stop();
                this->ui->songTable->setFocus(); // just released a button, so set focus back to the songTable

                auditionSingleShotTimer.start(1000);
                // qDebug() << "KLUDGE: setting auditionInProgress to false 1000 ms in the future";
                //  While this is kludgey, I'm not sure that there's an alternative.  If you press an audition button,
                //  and move off the button (with Left Mouse Button still down), it will initiate a drag and drop, which
                //  we do not want.  This timer gives you one second to let the left button up, before a drag and drop is inferred.
                //  In my testing, that seemed about right.  No false drag and drops, but normal drag and drop still works as expected.
            });

    // QIcon playbackIcon = QIcon::fromTheme(QIcon::ThemeIcon::MultimediaPlayer);

    auditionButton1->setIcon(auditionIcon); // shared QIcon, decoded once before the loop (Issue #1669)

    // auditionButton1->setIconSize(QSize(26,26));

    ui->songTable->setItem(i, kNumberCol, auditionItem);
    ui->songTable->setCellWidget(i, kNumberCol, auditionButton1);
}

// fillSongTableRow(): the Playlist and # cells of a row.
void MainWindow::setSongTablePlaylistCells(int i, const QString &s, const QString &origPath,
                                           const QHash<QString, QStringList> &playlistsByPath,
                                           const QBrush &textBrush)
{
    // PLAYLIST and # FIELDS (issue #1799) -----
    // The playlist this row came from, and its position in it, straight out of the pathStack
    //   entry.  Both blank for a plain track.  An Apple Music smart playlist is numbered too, in
    //   the order Music hands its tracks back, which is its Playlist Order.
    // # is a TableSortKeyItem keyed 0 when blank, so a blank sorts before 1 (as an unrated
    //   song does in the Rating column), and 10 sorts after 9.
    QString playlistName;
    QString itemNumberString;
    int itemNumber = 0;
    if (playlistEntryParts(s, playlistName, itemNumberString)) {
        static const QRegularExpression nonDigits("[^0-9]");
        itemNumberString.remove(nonDigits); // the old "$!$" entries spell 100+ as "!100"
        itemNumber = itemNumberString.toInt();
    } else {
        playlistName.clear();
    }

    QTableWidgetItem *playlistItem = new QTableWidgetItem(playlistName);
    playlistItem->setForeground(textBrush);
    playlistItem->setFlags(playlistItem->flags() & ~Qt::ItemIsEditable);      // not editable
    if (!playlistName.isEmpty()) {
        QStringList playlistTooltipLines;
        playlistTooltipLines << playlistName;   // hierarchical names get long, and this column elides

        // The Playlist column can only name ONE playlist, but in an aggregate view this row
        //   may be standing in for the song's membership in several (issue #1750).  Say so
        //   here, since collapsing the rows is otherwise a silent loss of information.
        //   This was on the Type cell, back when the Type named the playlist (issue #1799).
        const QStringList onPlaylists = playlistsByPath.value(origPath);
        if (onPlaylists.size() > 1) {
            playlistTooltipLines << "On " + QString::number(onPlaylists.size())
                                        + " playlists: " + onPlaylists.join(", ");
        }
        playlistItem->setToolTip(playlistTooltipLines.join("\n"));
    }
    ui->songTable->setItem(i, kPlaylistNameCol, playlistItem);

    QTableWidgetItem *itemNumberItem = new TableSortKeyItem(itemNumber > 0 ? QString::number(itemNumber) : QString(),
                                                            static_cast<double>(itemNumber));
    itemNumberItem->setForeground(textBrush);
    itemNumberItem->setTextAlignment(Qt::AlignCenter);
    itemNumberItem->setFlags(itemNumberItem->flags() & ~Qt::ItemIsEditable);  // not editable
    ui->songTable->setItem(i, kItemNumberCol, itemNumberItem);
}

// fillSongTableRow(): the Album, Album Artist, Composer, Comments, Year, Duration, Artist,
//   Rating and Date Added cells of a row.
void MainWindow::setSongTableMetadataCells(int i, const QString &origPath, const QFont &songTableFont,
                                           const QBrush &textBrush)
{
    // APPLE MUSIC METADATA FIELDS -----
    // Only tracks that came from an Apple Music playlist have most of these.  A song in the
    //   Music Directory keeps the same metadata in its own file tags, and only Duration is
    //   read from there so far (issue #1753); the rest of its cells are left empty rather
    //   than guessed at (issue #1740, item 2).
    const AppleMusicTrackMeta meta = appleMusicMetaByPath.value(origPath);
    const QDateTime addedWhen = appleMusicDateOf(meta.addedDate);

    // Duration is the one column that both kinds of song can fill in (issue #1753): an
    //   Apple Music track from ITLibrary, a song in the Music Directory from its own
    //   header, read above.  0 means we have no duration -- either the column is off, or
    //   the file wouldn't tell us -- and the cell stays blank.
    const qint64 durationMS = appleMusicMetaByPath.contains(origPath)
                                  ? static_cast<qint64>(meta.totalTimeMS)
                                  : cachedSongDurationMS(origPath);

    // Three kinds of cell:
    //   Text    - compared as text, the usual case.
    //   Numeric - Year, where the text is a plain number but an empty cell would
    //             otherwise land in the middle of the years.
    //   SortKey - Duration, Rating and Date Added, whose displayed text ("3:45", stars,
    //             and a date in the user's own locale format) is neither alphabetical nor
    //             numeric, so the value to sort on is carried alongside it.
    enum CellKind { Text, Numeric, SortKey };
    struct { int col; QString text; CellKind kind; double sortKey; } metaCells[] = {
        { kAlbumCol,       QString::fromStdString(meta.album),       Text,    0 },
        { kAlbumArtistCol, QString::fromStdString(meta.albumArtist), Text,    0 },
        { kComposerCol,    QString::fromStdString(meta.composer),    Text,    0 },
        { kCommentsCol,    QString::fromStdString(meta.comments),    Text,    0 },
        { kYearCol,        meta.year > 0 ? QString::number(meta.year) : QString(), Numeric, 0 },
        { kDurationCol,    songDurationText(durationMS),            SortKey,
                           static_cast<double>(durationMS) },
        { kArtistCol,      QString::fromStdString(meta.artist),      Text,    0 },
        { kRatingCol,      appleMusicRatingText(meta.rating),        SortKey, static_cast<double>(meta.rating) },
        { kDateAddedCol,   appleMusicDateText(addedWhen),            SortKey,
                           addedWhen.isValid() ? static_cast<double>(addedWhen.toMSecsSinceEpoch()) : 0.0 },
    };

    for (const auto &metaCell : metaCells) {
        QTableWidgetItem *item = nullptr;
        switch (metaCell.kind) {
            case Numeric: item = new TableNumberItem(metaCell.text);  break;
            // An unrated track is not a missing value, it is a rating below one star
            //   (ITLibrary reports it as 0, one star as 20), so it sorts as the lowest
            //   rating in either direction.  Treating it as valueless put it at the TOP
            //   of a descending sort, because Qt sorts descending by swapping the
            //   arguments to operator< (issue #1775).
            case SortKey: item = new TableSortKeyItem(metaCell.text, metaCell.sortKey,
                                                      metaCell.col == kRatingCol ||
                                                      !metaCell.text.isEmpty());  break;
            default:      item = new QTableWidgetItem(metaCell.text); break;
        }
        item->setForeground(textBrush);
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
        if (!metaCell.text.isEmpty()) {
            item->setToolTip(metaCell.text);   // these columns are narrow and elide
        }
        if (metaCell.col == kRatingCol) {
            item->setFont(songTableRatingFont(songTableFont));  // stars run large
        }
        ui->songTable->setItem(i, metaCell.col, item);
    }

    // Stars are not a useful tooltip.  Say the number, and say so when Apple worked the
    //   rating out from the album rather than the user choosing it -- the Music app draws
    //   those dimmed, and we'd otherwise present the two as identical.
    if (meta.rating > 0) {
        int stars = qBound(0, (meta.rating + 10) / 20, 5);
        QString tip = (stars == 1) ? QString("1 star") : QString("%1 stars").arg(stars);
        if (meta.ratingComputed) {
            tip += " (computed from the album rating)";
        }
        ui->songTable->item(i, kRatingCol)->setToolTip(tip);
    }
}

// fillSongTableRow(): the Age, Recent and Date Last Played cells of a row.
void MainWindow::setSongTablePlayHistoryCells(int i, const QString &origPath, const QString &normalizedPath,
                                              const QString &completeBaseName,
                                              const SongTableLoadContext &ctx, const QBrush &textBrush)
{
    // AGE FIELD -----
    QString ageString = ctx.agesByFilename.value(normalizedPath); // batch-fetched above
    QDateTime lastPlayed = ctx.lastPlayedByFilename.value(normalizedPath);
    if (ageString.isEmpty() && !appleMusicPersistentIDByPath.contains(origPath)) {
        // fallback for legacy DB rows keyed by base filename instead of relative path
        // (same fallback order as getSongAge())
        //
        // Deliberately NOT for an Apple Music track: those filenames are things like
        //   "01 Track.m4a" and collide constantly, so this would show some unrelated song's
        //   age.  An Apple Music track is found by its persistentID or not at all, which is
        //   the same rule getSongIDFromFilename() follows (issue #1747).
        ageString = ctx.agesByFilename.value(completeBaseName);
        lastPlayed = ctx.lastPlayedByFilename.value(completeBaseName);
    }
    QString ageAsIntString = ageToIntString(ageString, lastPlayed);
    QTableWidgetItem *twi4 = new TableNumberItem(ageAsIntString); // TableNumberItem so it's numerically sortable
    twi4->setForeground(textBrush);
    twi4->setTextAlignment(Qt::AlignCenter);
    twi4->setFlags(twi4->flags() & ~Qt::ItemIsEditable);      // not editable
    // qDebug() << "TITLE/AGE:" << title << ageString << ageAsIntString;
    ui->songTable->setItem(i, kAgeCol, twi4);

    // RECENT FIELD (must come after AGE field, because it uses age to determine recent string) -----
    QString recentString = ageToRecent(ageString);  // passed as double string
    QTableWidgetItem *twi4b = new QTableWidgetItem(recentString);
    twi4b->setForeground(textBrush);
    twi4b->setTextAlignment(Qt::AlignCenter);
    twi4b->setFlags(twi4b->flags() & ~Qt::ItemIsEditable);      // not editable
    ui->songTable->setItem(i, kRecentCol, twi4b);

    // DATE LAST PLAYED FIELD (issue #1783) -----
    setDateLastPlayedCell(i, lastPlayed, textBrush);
}

// fillSongTableRow(): the Pitch and Tempo cells of a row.
void MainWindow::setSongTablePitchTempoCells(int i, const SongSetting &settings, const QBrush &textBrush)
{
    // PITCH FIELD -----
    int pitch = 0;
    if (settings.isSetPitch()) { pitch = settings.getPitch(); }

    QTableWidgetItem *twi5 = new QTableWidgetItem(QString("%1").arg(pitch));
    twi5->setForeground(textBrush);
    twi5->setTextAlignment(Qt::AlignCenter);
    twi5->setFlags(twi5->flags() & ~Qt::ItemIsEditable);      // not editable
    ui->songTable->setItem(i, kPitchCol, twi5);

    // TEMPO FIELD -----
    int tempo = 0;
    bool loadedTempoIsPercent(false);
    if (settings.isSetTempo()) { tempo = settings.getTempo(); }
    if (settings.isSetTempoIsPercent()) { loadedTempoIsPercent = settings.getTempoIsPercent(); }
    QString tempoStr = QString("%1").arg(tempo);
    if (loadedTempoIsPercent) tempoStr += "%";
    //        qDebug() << "loadMusicList() is setting the kTempoCol to: " << tempoStr;

    QTableWidgetItem *twi6 = new QTableWidgetItem(QString("%1").arg(tempoStr));
    twi6->setForeground(textBrush);
    twi6->setTextAlignment(Qt::AlignCenter);
    twi6->setFlags(twi6->flags() & ~Qt::ItemIsEditable);      // not editable
    ui->songTable->setItem(i, kTempoCol, twi6);
}

// loadMusicList(): column widths and sort order, once all the rows are in.
void MainWindow::sizeAndSortSongTableAfterReload()
{
    ui->songTable->resizeColumnToContents(kNumberCol);  // and force resizing of column widths to match songs
    ui->songTable->resizeColumnToContents(kTypeCol);
    ui->songTable->resizeColumnToContents(kLabelCol);
    ui->songTable->resizeColumnToContents(kPitchCol);
    ui->songTable->resizeColumnToContents(kTempoCol);

    // Every reload re-runs the resizes above, which would otherwise throw away the widths the
    //   user chose -- switching playlists used to silently re-auto-size five columns (#1744).
    ui->songTable->setColumnWidthsFromString(prefsManager.GetsongTableColumnWidths());

    ui->songTable->setBulkLoading(false); // one dataChanged() for the whole table (issue #1770)
    ui->songTable->blockSignals(false);  // unblock signals
    ui->songTable->setSortingEnabled(true);

    // performance -----
    // these must be in "backwards" order to get the right order, which
    //   is that Type is primary, Title is secondary, Label is tertiary
    // qDebug() << "loadMusicList::sortItems";

    // NOTE: here is where we set the sort order

    QString desiredSortOrder = prefsManager.GetcurrentSortOrder();
    // qDebug() << "loadMusicList desiredSortOrder: " << desiredSortOrder;
    if (desiredSortOrder == "") {
        // it hasn't been set yet!
        // ui->songTable->sortItems(kLabelCol);  // sort last by label/label #
        // ui->songTable->sortItems(kTitleCol);  // sort second by title in alphabetical order
        // ui->songTable->sortItems(kTypeCol);   // sort first by type (singing vs patter)
        // qDebug() << "setting to default sort order!";
        sortByDefaultSortOrder();  // this will be persisted...
    } else {
        // qDebug() << "setting to new sort order!" << desiredSortOrder;
        ui->songTable->setOrderFromString(desiredSortOrder);
    }

    // qDebug() << "loadMusicList::DONE with sortItems";
}

// loadMusicList(): select the first row and put the focus back where it was.
void MainWindow::selectFirstSongTableRowAfterReload()
{
    ui->songTable->selectRow(0); // DEBUG
    ui->songTable->scrollToItem(ui->songTable->item(0, kTitleCol)); // EnsureVisible row 0 (which is highlighted)
    // Title, not Type: QTableView::scrollTo() does nothing at all for a cell in a hidden column, and
    //   Type can be hidden now; Title never can be (issue #1776).

// // PERFORMANCE TESTING --------
// QFile file("/Users/mpogue/pathStack.txt");
// if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
//     QTextStream out(&file);
//     for (const QString &str : *pathStack) {
//         out << str << "\n";
//     }
//     file.close();
// } else {
//     // Handle file opening error
//     qDebug() << "Error opening file for pathStack:" << file.errorString();
// }

// QString msg1 = QString::number(ui->songTable->rowCount()) + QString(" audio files found");
// QString msg1 = QString("Songs found: %1 SquareDesk + %2 Apple Music, pathStack: %3")
//         .arg(QString::number(totalNumberOfSquareDeskSongs))
//         .arg(QString::number(totalNumberOfAppleSongs))
//         .arg(pathStack->size());
// QString msg1 = QString("Songs found: %1 SquareDesk + %2 Apple Music")
//         .arg(QString::number(totalNumberOfSquareDeskSongs))
//         .arg(QString::number(totalNumberOfAppleSongs));
// ui->statusBar->showMessage(msg1);

    // do this only if we WANT the selection and focus to go to the search or songTable
    //   when reloading songTable + filter because of a playlist change, do NOT change focus or selection
    lastSongTableRowSelected = -1;  // don't modify previous one, just set new selected one to color
    on_songTable_itemSelectionChanged();  // to re-highlight the selection, if music was reloaded while an item was selected
    lastSongTableRowSelected = 0; // first row is highlighted now

    ui->songTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->songTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    bool searchHasFocus = ui->search->hasFocus();
    bool songTableHasFocus = ui->songTable->hasFocus();
    // qDebug() << "yeah, I don't want to go to row 0 here";
    // ui->songTable->selectRow(0);
    if (searchHasFocus) {
        ui->search->setFocus();
    } else if (songTableHasFocus) {
        ui->songTable->setFocus();
    }

    // ui->songTable->scrollToItem(ui->songTable->item(0, kTypeCol)); // EnsureVisible row 0 (which is highlighted)
    ui->search->setFocus();
}

// loadMusicList(): reload the palette slots that show a Track filter, since the songs changed.
void MainWindow::reloadTracksPaletteSlots()
{
    // now, if we just loaded the musicList, we have to check the palette slots, to see if they need to
    //  be reloaded, too.  This normally happens just when the fileWatcher is triggered.
    // qDebug() << "reloading the palette slots too";
    for (int i = 0; i < 3; i++) {
//        qDebug() << "TRACKS? " << relPathInSlot[i];
        if (relPathInSlot[i].startsWith("/tracks")) {
            QString playlistFilePath = musicRootPath + relPathInSlot[i] + ".csv";
            playlistFilePath.replace("/tracks/", "/Tracks/"); // FIX: someday I'll make this one capitalization
//            qDebug() << "NEED TO RELOAD THIS SLOT BECAUSE TRACKS" << i << playlistFilePath;
            int songCount;
            loadPlaylistFromFileToPaletteSlot(playlistFilePath, i, songCount);
        }
    }
}
