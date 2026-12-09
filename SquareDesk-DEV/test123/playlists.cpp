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

// PLAYLIST MANAGEMENT -------------------------------

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
// #include "tablelabelitem.h"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "utility.h"
#include "songlistmodel.h"
#include "tablenumberitem.h"
#include "playlistnumberdelegate.h"
#include "songtitlelabel.h"
#include "playlist_constants.h"
#include "playlistexport.h"
#include "playlistprinter.h"
#include "mytreewidget.h"
#include "mainwindow_applemusic.h"
#include "applemusicfilter.h"
#include <algorithm>
#include <functional>
#include <utility>
#include <QElapsedTimer>
#include <QTextBlock>
#include <QTextDocument>

#include "palettetablebulkupdate.h"

#if defined(Q_OS_LINUX)
#define OS_FALLTHROUGH [[fallthrough]]
#else
    // already defined on Mac OS X
#endif

// CONSTANTS moved to common_enums.h for global access

// FORWARD DECLS ---------
extern QString getTitleColTitle(MyTableWidget *songTable, int row);

extern flexible_audio *cBass;  // make this accessible to PreferencesDialog

// CSV parsing (used only here) -----------------------------------------
// Adapted from: https://github.com/hnaohiro/qt-csv/blob/master/csv.cpp
QStringList MainWindow::parseCSV(const QString &string)
{
    enum State {Normal, Quote} state = Normal;
    QStringList fields;
    QString value;

    for (int i = 0; i < string.size(); i++)
    {
        QChar current = string.at(i);

        // Normal state
        if (state == Normal)
        {
            // Comma
            if (current == ',' || current == ';') // semicolon may be used in non-en_us locales
            {
                // Save field
                fields.append(value);
                value.clear();
            }

            // Double-quote
            else if (current == '"')
                state = Quote;

            // Other character
            else
                value += current;
        }

        // In-quote state
        else if (state == Quote)
        {
            // Another double-quote
            if (current == '"')
            {
                if (i+1 < string.size())
                {
                    QChar next = string.at(i+1);

                    // A double double-quote?
                    if (next == '"')
                    {
                        value += '"';
                        i++;
                    }
                    else
                        state = Normal;
                }
            }

            // Other character
            else
                value += current;
        }
    }
    if (!value.isEmpty())
        fields.append(value);

    return fields;
}

// ----------------------------------------------------------------------
// Helper function to handle common playlist movement operations
void MainWindow::movePlaylistItems(std::function<bool(MyTableWidget*)> moveOperation) {
    if (!darkmode) return;

    MyTableWidget* tables[] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};
    bool anyModified = false;

    for (int i = 0; i < MAX_PLAYLIST_SLOTS; ++i) {
        if (!relPathInSlot[i].startsWith(TRACKS_PATH_PREFIX)) {
            bool modified = moveOperation(tables[i]);
            slotModified[i] = modified || slotModified[i];
            if (slotModified[i]) {
                saveSlotNow(i);
                anyModified = true;
            }
        }
    }

    // Refresh indentation after move operations (issue #1547)
    if (anyModified) {
        refreshAllPlaylists();
    }
}

// ----------------------------------------------------------------------
// Helper function to get table widget and label for a given slot number
std::pair<QTableWidget*, QLabel*> MainWindow::getSlotWidgets(int slotNumber) {
    switch (slotNumber) {
        case SLOT_1: return {ui->playlist1Table, ui->playlist1Label};
        case SLOT_2: return {ui->playlist2Table, ui->playlist2Label};
        case SLOT_3: return {ui->playlist3Table, ui->playlist3Label};
        default: return {ui->playlist1Table, ui->playlist1Label};
    }
}

// ----------------------------------------------------------------------
// Helper function to clear any existing slots that contain the same playlist
// Helper function to set last playlist loaded preference for any slot
void MainWindow::setLastPlaylistLoaded(int slotNumber, const QString& playlistPath) {
    switch (slotNumber) {
        case SLOT_1: prefsManager.SetlastPlaylistLoaded(playlistPath); break;
        case SLOT_2: prefsManager.SetlastPlaylistLoaded2(playlistPath); break;
        case SLOT_3: prefsManager.SetlastPlaylistLoaded3(playlistPath); break;
        default: break; // Invalid slot number
    }
}

void MainWindow::clearDuplicateSlots(const QString& relPath) {
    for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
        if (relPath == relPathInSlot[i]) {
            saveSlotNow(i);
            clearSlot(i);
            setLastPlaylistLoaded(i, "");
        }
    }
}

// ----------------------------------------------------------------------
// Helper function to set palette slot visibility
void MainWindow::setPaletteSlotVisibility(int numSlots) {
    ui->action0paletteSlots->setChecked(numSlots == 0);
    ui->action1paletteSlots->setChecked(numSlots == 1);
    ui->action2paletteSlots->setChecked(numSlots == 2);
    ui->action3paletteSlots->setChecked(numSlots == 3);
    
    ui->playlist1Label->setVisible(numSlots >= 1);
    ui->playlist1Table->setVisible(numSlots >= 1);
    ui->playlist2Label->setVisible(numSlots >= 2);
    ui->playlist2Table->setVisible(numSlots >= 2);
    ui->playlist3Label->setVisible(numSlots >= 3);
    ui->playlist3Table->setVisible(numSlots >= 3);
    
    prefsManager.Setnumpaletteslots(QString::number(numSlots));
}

// ----------------------------------------------------------------------
void MainWindow::PlaylistItemsToTop() {
    movePlaylistItems([](MyTableWidget* table) { return table->moveSelectedItemsToTop(); });
}

// --------------------------------------------------------------------
void MainWindow::PlaylistItemsToBottom() {
    movePlaylistItems([](MyTableWidget* table) { return table->moveSelectedItemsToBottom(); });
}

// --------------------------------------------------------------------
void MainWindow::PlaylistItemsMoveUp() {
    movePlaylistItems([](MyTableWidget* table) { return table->moveSelectedItemsUp(); });
}

// --------------------------------------------------------------------
void MainWindow::PlaylistItemsMoveDown() {
    movePlaylistItems([](MyTableWidget* table) { return table->moveSelectedItemsDown(); });
}

// --------------------------------------------------------------------
void MainWindow::PlaylistItemsRemove() {
    movePlaylistItems([](MyTableWidget* table) { return table->removeSelectedItems(); });
}

// --------------------------------------------------------------------
// #1792: DELETE in a palette table removes its selected items from the playlist.
//   Unlike PlaylistItemsRemove(), this only touches the FOCUSED table, so a stale selection
//   in some other palette can't be removed by a stray DELETE.
//   Returns false if no palette table has focus, so the key is processed normally.
bool MainWindow::removeFromFocusedPlaylist() {
    MyTableWidget* tables[] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};

    for (int i = 0; i < MAX_PLAYLIST_SLOTS; ++i) {
        if (tables[i]->hasFocus()) {
            if (darkmode && !relPathInSlot[i].startsWith(TRACKS_PATH_PREFIX)) {  // tracks can't be edited
                bool modified = tables[i]->removeSelectedItems();
                slotModified[i] = modified || slotModified[i];
                if (slotModified[i]) {
                    saveSlotNow(i);
                    refreshAllPlaylists();  // refresh indentation (issue #1547)
                }
            }
            return true;
        }
    }

    return false;
}

// --------------------------------------------------------------------
// #1792: the Move/Remove items of a palette slot's context menu, with their keyboard shortcuts
//   shown so they are discoverable.  The keys themselves are handled in GlobalEventFilter.
void MainWindow::addPlaylistEditActions(QMenu *menu, const QString &plural) {
    auto addWithShortcut = [menu](const QString &text, const QKeySequence &shortcut, std::function<void()> action) {
        QAction *a = menu->addAction(text, action);
        a->setShortcut(shortcut);
        a->setShortcutVisibleInContextMenu(true);  // macOS hides context menu shortcuts by default
    };

    addWithShortcut("Move " + plural + " to TOP of playlist",    QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Left),  [this]() { this->PlaylistItemsToTop();    } );
    addWithShortcut("Move " + plural + " UP in playlist",        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Up),    [this]() { this->PlaylistItemsMoveUp();   } );
    addWithShortcut("Move " + plural + " DOWN in playlist",      QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Down),  [this]() { this->PlaylistItemsMoveDown(); } );
    addWithShortcut("Move " + plural + " to BOTTOM of playlist", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Right), [this]() { this->PlaylistItemsToBottom(); } );
    menu->addSeparator();
    addWithShortcut("Remove " + plural + " from playlist",       QKeySequence(Qt::Key_Backspace),                    [this]() { this->PlaylistItemsRemove(); } );
}

// ============================================================================================================
// Detect if a filename is a playlist marker/separator (issue #1547)
// Returns true if filename contains 3+ consecutive separator chars (=, -, _, or +)
bool MainWindow::isPlaylistMarker(const QString &filename) {
    // Extract short title (filename without path/extension)
    static QRegularExpression dotMusicSuffix(SUPPORTED_AUDIO_EXTENSIONS_REGEX,
                                              QRegularExpression::CaseInsensitiveOption);
    QString shortTitle = filename.split('/').last().replace(dotMusicSuffix, "");

    // Check for 3+ consecutive separator characters
    static QRegularExpression markerPattern("[=\\-_+]{3,}");
    return markerPattern.match(shortTitle).hasMatch();
}

// ============================================================================================================
// Helper function to determine if a row should be indented based on previous rows (issue #1547)
// Scans backwards from rowNum to find the most recent marker
bool MainWindow::shouldIndentPlaylistRow(QTableWidget *table, int rowNum) {
    if (rowNum < 0 || table == nullptr) {
        return false;
    }

    // Check if current row is a marker - markers themselves are never indented
    if (table->item(rowNum, COLUMN_PATH) != nullptr) {
        QString currentPath = table->item(rowNum, COLUMN_PATH)->text();
        if (isPlaylistMarker(currentPath)) {
            return false;  // Markers are not indented
        }
    }

    // Scan backwards to find if we're under a marker
    for (int i = rowNum - 1; i >= 0; i--) {
        if (table->item(i, COLUMN_PATH) != nullptr) {
            QString path = table->item(i, COLUMN_PATH)->text();
            if (isPlaylistMarker(path)) {
                return true;  // Found a marker above us, so we should be indented
            }
        }
    }

    return false;  // No marker found above us
}

// ============================================================================================================
// Duplicate song warnings in a playlist slot (issue #1794)
//
// When the pref is ON, every row whose song is in the slot more than once gets a warning triangle
//   at the left of its title.  Markers are skipped, because they're repeated on purpose.  This
//   looks at the whole slot each time, so removing one copy clears the warning on the other, and a
//   saved playlist that already has duplicates shows them when it's loaded.
void MainWindow::updatePlaylistDuplicateWarnings(QTableWidget *theTable) {
    if (theTable == nullptr) {
        return;
    }

    bool warn = prefsManager.GetwarnDuplicateSongs();

    // row numbers (1-based, as shown) of each song, keyed by its absolute path
    QHash<QString, QList<int>> rowsByPath;
    if (warn) {
        for (int i = 0; i < theTable->rowCount(); i++) {
            QTableWidgetItem *pathItem = theTable->item(i, COLUMN_PATH);
            if (pathItem != nullptr && !isPlaylistMarker(pathItem->text())) {
                rowsByPath[pathItem->text()].append(i + 1);
            }
        }
    }

    for (int i = 0; i < theTable->rowCount(); i++) {
        PaletteSongTitleLabel *titleLabel = dynamic_cast<PaletteSongTitleLabel*>(theTable->cellWidget(i, COLUMN_TITLE));
        if (titleLabel == nullptr) {
            continue;
        }

        QString tip;
        QTableWidgetItem *pathItem = theTable->item(i, COLUMN_PATH);
        if (warn && pathItem != nullptr) {
            const QList<int> rows = rowsByPath.value(pathItem->text());
            if (rows.size() > 1) {
                QStringList rowNumbers;
                for (int row : rows) {
                    rowNumbers.append(QString::number(row));
                }
                QString lastRow = rowNumbers.takeLast();
                tip = QString("This song is in this playlist %1 times (rows %2 and %3)")
                          .arg(rows.size()).arg(rowNumbers.join(", "), lastRow);
            }
        }
        titleLabel->setDuplicateWarning(tip);
    }
}

// ============================================================================================================
// Tip numbers in the # column of a playlist slot (issue #1714)
//
// The # item's text stays the true sequential line number, because MyTableWidget's move/reorder
//   code swaps those numbers and then sortItems(0)'s on them.  What the user SEES is stashed in
//   PLAYLIST_TIPNUMBER_ROLE and painted by PlaylistNumberDelegate instead.  Clearing that role
//   puts the line number back on screen.
//
// When the pref is ON and the playlist contains at least one marker, each marker row shows the
//   next tip number (1, 2, 3, ...) and every song row shows nothing at all.
void MainWindow::updatePlaylistTipNumbers(QTableWidget *theTable) {
    if (theTable == nullptr) {
        return;
    }

    bool useTipNumbers = prefsManager.GetuseTipNumbers();

    // Does this playlist have any markers in it?  If not, line numbers are all we can show.
    bool hasMarkers = false;
    if (useTipNumbers) {
        for (int i = 0; i < theTable->rowCount(); i++) {
            QTableWidgetItem *pathItem = theTable->item(i, COLUMN_PATH);
            if (pathItem != nullptr && isPlaylistMarker(pathItem->text())) {
                hasMarkers = true;
                break;
            }
        }
    }

    int tipNumber = 0;
    for (int i = 0; i < theTable->rowCount(); i++) {
        QTableWidgetItem *numItem = theTable->item(i, COLUMN_NUMBER);
        if (numItem == nullptr) {
            continue;  // a row with no # item has nothing to relabel, but it must not crash us either
        }

        if (!useTipNumbers || !hasMarkers) {
            numItem->setData(PLAYLIST_TIPNUMBER_ROLE, QVariant());  // clear it, show the line number
            continue;
        }

        QTableWidgetItem *pathItem = theTable->item(i, COLUMN_PATH);
        if (pathItem != nullptr && isPlaylistMarker(pathItem->text())) {
            tipNumber++;
            numItem->setData(PLAYLIST_TIPNUMBER_ROLE, QString::number(tipNumber));
        } else {
            numItem->setData(PLAYLIST_TIPNUMBER_ROLE, QString(""));  // songs show nothing in the # column
        }
    }

    theTable->resizeColumnToContents(COLUMN_NUMBER);
}

// ============================================================================================================
void MainWindow::setTitleField(QTableWidget *whichTable, int whichRow, QString relativePath,
                               bool isPlaylist, QString PlaylistFileName, QString theRealPath,
                               bool shouldIndent, const QHash<QString, SongSetting> *settingsCache) {

    // relativePath is relative to the MusicRootPath, and it might be fake (because it was reversed, like Foo Bar - RIV123.mp3,
    //     we reversed it for presentation
    // theRealPath is the actual relative path, used to determine whether the file exists or not

    // Apple Music's media folder is "~/Music/iTunes/iTunes Media/" on libraries created before the
    //   iTunes-to-Music rename in macOS Catalina, and "~/Music/Music/Media/" on ones created after
    //   it -- and the user can relocate it anywhere they like.  So ask Apple Music first: any path
    //   we actually got from it is an Apple Music file wherever it lives.  The two path tests stay
    //   as a fallback for when that table isn't populated, e.g. Apple Music syncing is turned off
    //   but a playlist saved earlier still refers to a file over there (issue #1740).
    bool isAppleMusicFile = appleMusicTitleByPath.contains(theRealPath)
                            || theRealPath.contains("/iTunes/iTunes Media/")
                            || theRealPath.contains("/Music/Music/Media/");
    bool isSongTable = (whichTable == ui->songTable);

    static QRegularExpression dotMusicSuffix(SUPPORTED_AUDIO_EXTENSIONS_REGEX, QRegularExpression::CaseInsensitiveOption); // match with music extensions
    QString shortTitle = relativePath.split('/').last().replace(dotMusicSuffix, "");

    // qDebug() << "setTitleField:" << isPlaylist << whichRow << relativePath << PlaylistFileName << theRealPath << shortTitle;

    // example:
    // list1[0] = "/singing/BS 2641H - I'm Beginning To See The Light.mp3"
    // type = "singing"
    QString cType = relativePath.split('/').at(1).toLower();
    // qDebug() << "cType:" << cType;

    QColor textCol; // = QColor::fromRgbF(0.0/255.0, 0.0/255.0, 0.0/255.0);  // defaults to Black

    // An Apple Music track whose Type came from its metadata is colored by that Type, exactly as
    //   loadMusicList() colors it, so the same song doesn't look like patter in the song
    //   table and like an extra in a palette slot (issue #1740, item 6).  With no Type mapping
    //   configured there is nothing better to go on, so it falls back to the extras color below,
    //   the way it always has.
    const QString appleMusicType = isAppleMusicFile ? appleMusicTypeByPath.value(theRealPath) : QString();

    if (!appleMusicType.isEmpty()) {
        if (appleMusicType == "patter") {
            textCol = QColor(patterColorString);
        } else if (appleMusicType == "singing") {
            textCol = QColor(singingColorString);
        } else if (appleMusicType == "called") {
            textCol = QColor(calledColorString);
        } else {
            textCol = QColor(extrasColorString);
        }
    }
    else if (songTypeNamesForExtras.contains(cType) || isAppleMusicFile) {  // special case for Apple Music items
        textCol = QColor(extrasColorString);
    }
    else if (songTypeNamesForPatter.contains(cType)) {
        textCol = QColor(patterColorString);
    }
    else if (songTypeNamesForSinging.contains(cType)) {
        textCol = QColor(singingColorString);
    }
    else if (songTypeNamesForCalled.contains(cType)) {
        textCol = QColor(calledColorString);
    } else {
        textCol = QColor(extrasColorString);
    }

    // PaletteSongTitleLabel *title = new PaletteSongTitleLabel(this, (MyTableWidget *)whichTable);
    PaletteSongTitleLabel *title = new PaletteSongTitleLabel(this);
    // PaletteSongTitleLabel *title = new PaletteSongTitleLabel(slotNumber);
    title->setTextFormat(Qt::RichText);
    // title->textColor = "red";  // remember the text color, so we can restore it when deselected

    // figure out colors
    SongSetting settings;
    // QString origPath = musicRootPath + relativePath;
    // theRealPath is already absolute for Apple Music items, which live outside musicRootPath
    //   (same rule as realPath below).  Prepending musicRootPath to those made songKeyFor() miss
    //   the persistentID lookup, so their tags never showed up in palette slots (issue #1782).
    QString origPath = theRealPath.startsWith("/Users/") ? theRealPath : musicRootPath + theRealPath;
    if (settingsCache != nullptr) {
        // Bulk caller already SELECTed every song's settings in one query, so skip the per-row
        //   one.  A miss leaves 'settings' default-constructed, exactly as loadSettings() does
        //   when the song has no row in the DB.  (issue #1695)
        settings = settingsCache->value(songSettings.songKeyFor(origPath));  // songs.filename key (issue #1747)
    } else {
        songSettings.loadSettings(origPath,
                                  settings);
    }
    if (settings.isSetTags())
        songSettings.addTags(settings.getTags());
    // qDebug() << "origPath:" << origPath << settings;

    // format the title string -----
    QString appleSymbol = QChar(APPLE_SYMBOL_UNICODE);
    if (isAppleMusicFile && !isSongTable && !shortTitle.startsWith(appleSymbol)) {  // an Apple Music slot already added it
        shortTitle = appleSymbol + " " + shortTitle; // add Apple space as prefix to actual short title
    }

    QString titlePlusTags(FormatTitlePlusTags(shortTitle, settings.isSetTags(), settings.getTags(), textCol.name()));

    // Check if this is a marker row (issue #1547)
    bool isMarker = isPlaylistMarker(relativePath);

    // Make marker rows bold using HTML (issue #1547)
    if (isMarker) {
        titlePlusTags = "<b>" + titlePlusTags + "</b>";
    }

    // Add indentation for non-marker rows following markers (issue #1547)
    if (shouldIndent) {
        QString indentSpaces;
        for (int i = 0; i < PLAYLIST_INDENT_SPACES; i++) {
            indentSpaces += "&nbsp;";  // HTML non-breaking space
        }
        titlePlusTags = indentSpaces + titlePlusTags;
    }

    // qDebug() << "setTitleField:" << shortTitle << titlePlusTags;
    title->setText(titlePlusTags);

    QTableWidgetItem *blankItem = new QTableWidgetItem;
    whichTable->setItem(whichRow, COLUMN_TITLE, blankItem); // null item so I can get the row() later

    whichTable->setCellWidget(whichRow, 1, title);

    // Also make the number column bold for markers (issue #1547)
    if (isMarker && whichTable->item(whichRow, COLUMN_NUMBER) != nullptr) {
        QFont f = whichTable->item(whichRow, COLUMN_NUMBER)->font();
        f.setBold(true);
        whichTable->item(whichRow, COLUMN_NUMBER)->setFont(f);
    }

    // qDebug() << "setTitleField: " << relativePath;

    QString absPath = musicRootPath + relativePath;

    if (relativePath.startsWith("/Users/")) {
        absPath = relativePath; // SPECIAL HANDLING for items that point into the local Apple Music library
    }

    QString realPath = absPath;  // the usual case
    if (theRealPath != "") {
        // A real path was specified, so use it to point at the real file.  theRealPath is already
        //   absolute for Apple Music items, which live outside musicRootPath, and is relative to
        //   musicRootPath for everything else -- same distinction the absPath test above makes.
        //   Getting this wrong made every Apple Music song dragged into a palette slot show up as
        //   black-on-red "file not found", because the existence check ran against the fake
        //   "/xtras/<title>" path we display rather than against the actual file (issue #1740).
        realPath = theRealPath.startsWith("/Users/") ? theRealPath : musicRootPath + theRealPath;
    }

    // DDD(realPath)

    // QFileInfo fi(absPath);
    QFileInfo fi(realPath);
    if (isPlaylist && !fi.exists()) {
        QFont f = title->font();
        f.setStrikeOut(true);
        title->setFont(f); // strikethrough the text until it's fixed

        // set background color of the title portion to RED
        QString badText = title->text(); // e.g. <span style="color: #a364dc;">ESP 450 - Ricochet2</span>

        int colonLoc = badText.indexOf(":");
        badText.remove(colonLoc, 10); // <span style="color">ESP 450 - Ricochet2</span>
        badText.insert(colonLoc, ":black;background-color:red;"); // now: <span style="color:black;background-color:red;">ESP 450 - Ricochet2</span>

        title->setText(badText);

        // title->setBackground(QBrush(Qt::red));  // does not exist, tell the user!  // FIX FIX FIX NEED TO ADD THIS TO OUR WIDGET *******
        // TODO: provide context menu to get dialog with reasons why
        QString shortPlaylistName = PlaylistFileName.split('/').last().replace(CSV_FILE_EXTENSION,"");
        title->setToolTip(QString("File '%1'\nin playlist '%2' does not exist.\n\nFIX: RIGHT CLICK in the playlist header, and select 'Edit %2 in text editor' to edit manually.\nWhen done editing, save it, and then reload the playlist.").arg(absPath, shortPlaylistName));
    }

    // context menu for the TITLE QLABEL palette slot item that is in a PLAYLIST -----
    title->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(title, &QLabel::customContextMenuRequested,
            this, [this, whichTable, isPlaylist](QPoint q) {
                Q_UNUSED(q)
                // qDebug() << "PLAYLIST *QLABEL* CONTEXT MENU!";

                int rowCount = whichTable->selectionModel()->selectedRows().count();
                if (rowCount < 1) {
                    return;  // if mouse clicked and nothing was selected (this should be impossible)
                }
                QString plural;
                if (rowCount == 1) {
                    plural = "item";
                } else {
                    plural = QString::number(rowCount) + " items";
                }

                // qDebug() << "QLABEL CONTEXT MENU: " << rowCount;

                QMenu *plMenu = new QMenu(this);
                plMenu->setProperty("theme", currentThemeString);

                // Move up/down/top/bottom in playlist
                if (isPlaylist) {
                    addPlaylistEditActions(plMenu, plural);  // #1792: Move/Remove items, with their shortcuts
                }

                if (rowCount == 1) {
                    // ONLY A SINGLE ROW SELECTED

                    // Reveal Audio File and Cuesheet in Finder
                    // First, let's figure out which row was clicked.  It's the row that is currently selected.
                    //   NOTE: This is a kludge, but I don't know how better to get the row number of a double-clicked
                    //   cellWidget inside a QTableWidget.

                    plMenu->addSeparator();

                    QItemSelectionModel *selectionModel = whichTable->selectionModel();
                    QModelIndexList selected = selectionModel->selectedRows();
                    int theRow = -1;

                    if (selected.count() == 1) {
                        // exactly 1 row was selected (good)
                        QModelIndex index = selected.at(0);
                        theRow = index.row();
                        // qDebug() << "the row was: " << theRow;
                    }

                    QString fullPath = whichTable->item(theRow, COLUMN_PATH)->text();
                    QString enclosingFolderName = QFileInfo(fullPath).absolutePath();

                    // qDebug() << "customContextMenu: " << theRow << fullPath << enclosingFolderName;

                    QFileInfo fi(fullPath);
                    QString menuString = "Reveal Audio File In Finder";
                    QString thingToOpen = fullPath;

                    if (!fi.exists()) {
                        menuString = "Reveal Enclosing Folder In Finder";
                        thingToOpen = enclosingFolderName;
                    }

                    plMenu->addAction(QString(menuString),
                                      [thingToOpen]() {
            // opens either the folder and highlights the file (if file exists), OR
            // opens the folder where the file was SUPPOSED to exist.
    #if defined(Q_OS_MAC)
                                          QStringList args;
                                          args << "-e";
                                          args << "tell application \"Finder\"";
                                          args << "-e";
                                          args << "activate";
                                          args << "-e";
                                          args << "select POSIX file \"" + thingToOpen + "\"";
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

                                      });

                    if (isPlaylist) {
                        // if the current song has a cuesheet, offer to show it to the user -----
                        // QString fullMP3Path = this->ui->playlist1Table->item(this->ui->playlist1Table->itemAt(q)->row(), 4)->text();
                        QString fullMP3Path = fullPath;
                        QString cuesheetPath;

                        SongSetting settings1;
                        if (songSettings.loadSettings(fullMP3Path, settings1)) {
                            // qDebug() << "here are the settings: " << settings1;
                            cuesheetPath = settings1.getCuesheetName();
                        } else {
                            // qDebug() << "Tried to revealAttachedLyricsFile, but could not get settings for: " << fullMP3Path;
                        }

                        // qDebug() << "cuesheetPath: " << cuesheetPath;

                        // qDebug() << "convertCuesheetPathNameToCurrentRoot BEFORE:" << cuesheetPath;
                        cuesheetPath = convertCuesheetPathNameToCurrentRoot(cuesheetPath);
                        // qDebug() << "convertCuesheetPathNameToCurrentRoot AFTER:" << cuesheetPath;

                        if (cuesheetPath != "") {
                            plMenu->addAction(QString("Reveal Current Cuesheet in Finder"),
                                              [this, cuesheetPath]() {
                                                  showInFinderOrExplorer(cuesheetPath);
                                              }
                                              );
                            plMenu->addAction(QString("Load Cuesheets"),
                                              [this, fullMP3Path, cuesheetPath]() {
                                                  maybeLoadCuesheets(fullMP3Path, cuesheetPath);
                                              }
                                              );
                        }
                    }

#if defined(Q_OS_MAC)
                    // SECTIONS STUFF (single row) ============
                    plMenu->addSeparator();
                    plMenu->addAction("Calculate Section Info for this song...",
                                      [this, fullPath]() {
                                          EstimateSectionsForThisSong(fullPath);
                                      });
                    plMenu->addAction("Remove Section info for this song....",
                                      [this, fullPath]() {
                                          RemoveSectionsForThisSong(fullPath);
                                      });
#endif

                    // TAGS STUFF (all platforms) ============
                    plMenu->addSeparator();
                    plMenu->addAction("Edit Tags...",
                                      [this, fullPath]() {
                                          editTagsForPath(fullPath);
                                      });

                    // Load tags to check if song has any (for "Remove all tags" menu item)
                    SongSetting settingsForRemove;
                    bool songHasTags = false;
                    if (songSettings.loadSettings(fullPath, settingsForRemove)) {
                        if (settingsForRemove.isSetTags()) {
                            QString tagsString = settingsForRemove.getTags();
                            QStringList tagsList = tagsString.split(" ", Qt::SkipEmptyParts);
                            songHasTags = (tagsList.count() > 0 && !(tagsList.count() == 1 && tagsList[0] == ""));
                        }
                    }

                    // Add "Remove all tags" menu item if song has tags
                    if (songHasTags) {
                        plMenu->addAction("Remove all Tags from this song",
                                          [this, fullPath]() {
                                              removeAllTagsForPath(fullPath);
                                          });
                    }

                    // Tags submenu with checkable items
                    QMenu *tagsMenu(new QMenu("Tags", this));
                    tagsMenu->setProperty("theme", currentThemeString);

                    // Load tags for the selected song
                    SongSetting settings1;
                    QString tagsAsString;
                    if (songSettings.loadSettings(fullPath, settings1)) {
                        tagsAsString = settings1.getTags();
                    }
                    QStringList currentTags = tagsAsString.split(" ", Qt::SkipEmptyParts);

                    // Get all available tags
                    QHash<QString,QPair<QString,QString>> tagColors(songSettings.getTagColors());
                    QStringList tags(tagColors.keys());
                    tags.sort(Qt::CaseInsensitive);

                    // Create checkable menu items
                    for (const auto &tagUntrimmed : tags) {
                        QString tag(tagUntrimmed.trimmed());
                        if (tag.length() <= 0) continue;

                        // Check if this tag is set on current song
                        bool set = false;
                        for (const auto &t : currentTags) {
                            if (t.compare(tag) == 0) {
                                set = true;
                                break;
                            }
                        }

                        QAction *action(new QAction(tag));
                        action->setCheckable(true);
                        action->setChecked(set);
                        connect(action, &QAction::triggered,
                                [this, set, tag, fullPath]() {
                                    changeTagForPath(fullPath, tag, !set);
                                });
                        tagsMenu->addAction(action);
                    }
                    plMenu->addMenu(tagsMenu);

                } else {
                    // MULTIPLE ROWS SELECTED
                    // Extract all selected file paths
                    QStringList selectedPaths;
                    QItemSelectionModel *selectionModel = whichTable->selectionModel();
                    QModelIndexList selected = selectionModel->selectedRows();

                    for (const auto &index : selected) {
                        int row = index.row();
                        QString path = whichTable->item(row, COLUMN_PATH)->text();
                        selectedPaths.append(path);
                    }

#if defined(Q_OS_MAC)
                    // SECTIONS STUFF (multiple rows) ============
                    plMenu->addSeparator();
                    plMenu->addAction("Calculate Section Info for these " + QString::number(rowCount) + " songs...",
                                      [this, selectedPaths]() {
                                          EstimateSectionsForThesePaths(selectedPaths);
                                      });
                    plMenu->addAction("Remove Section info for these " + QString::number(rowCount) + " songs....",
                                      [this, selectedPaths]() {
                                          RemoveSectionsForThesePaths(selectedPaths);
                                      });
#endif

                    // TAGS STUFF (multiple rows, all platforms) ============
                    addMultiSongTagActions(plMenu, selectedPaths);  // #1782
                } // if there's just one row in the selection

                plMenu->popup(QCursor::pos());
                plMenu->exec();
            }
            );
}

void MainWindow::addPlaylistItemAt(int whichSlot, const QString &trackName, const QString &thePitch, const QString &theTempo, const QString &theFullPath, const QString &extra, int insertRowNum) {
    Q_UNUSED(trackName)
    Q_UNUSED(extra)

    // qDebug() << "addPlaylistItemAt:" << whichSlot << trackName << extra << theFullPath << insertRowNum;

    MyTableWidget *destTableWidget;
    QString PlaylistFileName = "foobar";
    switch (whichSlot) {
    default:
    case 0: destTableWidget = ui->playlist1Table; break;
    case 1: destTableWidget = ui->playlist2Table; break;
    case 2: destTableWidget = ui->playlist3Table; break;
    }

    // insertRow() quietly does nothing when insertRowNum is out of range, and then every setItem()
    //   below quietly does nothing too, so the new song would just vanish.  insertRowNum is the drop
    //   position, which is -1 when a drop arrives with no preceding dragMoveEvent (issue #1701).
    insertRowNum = std::clamp(insertRowNum, 0, destTableWidget->rowCount());

    // make a new row, after all the other ones, and fill it in with the new info
    destTableWidget->insertRow(insertRowNum); // always make a new row
    int songCount = destTableWidget->rowCount();

    // # column
    QTableWidgetItem *num = new TableNumberItem(QString::number(insertRowNum+1)); // use TableNumberItem so that it sorts numerically
    destTableWidget->setItem(insertRowNum, COLUMN_NUMBER, num);

    // Now we have to renumber all the rows BELOW insertRowNum, to add 1 to them
    for (int i = insertRowNum+1; i < songCount; i++) {
        QTableWidgetItem *numItem = destTableWidget->item(i, COLUMN_NUMBER);
        if (numItem == nullptr) {
            continue; // a row with no # item can't be renumbered, but it must not crash us either (issue #1701)
        }
        int currentNum = numItem->text().toInt();
        // qDebug() << "currentNum:" << currentNum;
        numItem->setText(QString::number(currentNum+1));
    }

    // TITLE column
    QString theRelativePath = theFullPath;
    QString absPath = theFullPath; // already is fully qualified

    theRelativePath.replace(musicRootPath, "");
    // qDebug() << "addPlaylistItemAt calling setTitleField" << theRelativePath;

    QString theCanonicalRelativePath = makeCanonicalRelativePath(theRelativePath);

    // For Apple Music files, use the actual title (no track number, has colons) instead of
    //   deriving it from the filename.
    QString appleRelativePath = appleMusicTitleAsRelativePath(absPath);
    if (!appleRelativePath.isEmpty()) {
        theCanonicalRelativePath = appleRelativePath;
    }

    // First set the PATH column so shouldIndentPlaylistRow() can check it
    // PATH column (set early for indentation calculation)
    QTableWidgetItem *tempPath = new QTableWidgetItem(absPath);
    destTableWidget->setItem(insertRowNum, COLUMN_PATH, tempPath);

    // Determine if this row should be indented (issue #1547)
    bool shouldIndent = shouldIndentPlaylistRow(destTableWidget, insertRowNum);

    setTitleField(destTableWidget, insertRowNum, theCanonicalRelativePath, true, PlaylistFileName, theRelativePath, shouldIndent); // whichTable, whichRow, fullPath, bool isPlaylist, PlaylistFilename (for errors)

    // LEVELS column
    QTableWidgetItem *lev = new QTableWidgetItem(songLevelsByPath.value(absPath, ""));
    lev->setTextAlignment(Qt::AlignCenter);
    destTableWidget->setItem(insertRowNum, COLUMN_LEVELS, lev);

    // PITCH column
    QTableWidgetItem *pit = new QTableWidgetItem(thePitch);
    destTableWidget->setItem(insertRowNum, COLUMN_PITCH, pit);

    // TEMPO column
    QTableWidgetItem *tem = new QTableWidgetItem(theTempo);
    destTableWidget->setItem(insertRowNum, COLUMN_TEMPO, tem);

    // PATH column already set above for indentation calculation

    // LOADED column
    QTableWidgetItem *loaded = new QTableWidgetItem("");
    destTableWidget->setItem(insertRowNum, COLUMN_LOADED, loaded);

    destTableWidget->resizeColumnToContents(COLUMN_NUMBER); // FIX: perhaps only if this is the first row?
    updatePlaylistTipNumbers(destTableWidget); // issue #1714
    updatePlaylistDuplicateWarnings(destTableWidget); // issue #1794
    updatePlaylistCurrentLevels(destTableWidget, absPath); // just the inserted song's rows (issue #1803)
    //    theTableWidget->resizeColumnToContents(COLUMN_PITCH);
    //    theTableWidget->resizeColumnToContents(COLUMN_TEMPO);

    // QTimer::singleShot(250, [destTableWidget]{
    //     // NOTE: We have to do it this way with a single-shot timer, because you can't scroll immediately to a new item, until it's been processed
    //     //   after insertion by the table.  So, there's a delay.  Yeah, this is kludgey, but it works.

    //     // theTableWidget->selectRow(songCount-1); // for some reason this has to be here, or it won't scroll all the way to the bottom.
    //     // theTableWidget->scrollToItem(theTableWidget->item(songCount-1,1), QAbstractItemView::PositionAtCenter); // ensure that the new item is visible

    //     // same thing, but without forcing us to select the last item in the playlist
    //     // theTableWidget->verticalScrollBar()->setSliderPosition(theTableWidget->verticalScrollBar()->maximum());
    //     });

    slotModified[whichSlot] = true;
    // playlistSlotWatcherTimer->start(std::chrono::seconds(10)); // no need for this now, always done via saveSlotNow elsewhere

}

// Functions moved from mainwindow.cpp

// deleteUntitledAutosave is false only when we're initializing the (empty) slot widgets at app
//   start, where the autosave cache must survive long enough for reloadPaletteSlots() to read it.
void MainWindow::clearSlot(int slotNumber, bool deleteUntitledAutosave) {
    auto [theTableWidget, theLabel] = getSlotWidgets(slotNumber);

    theTableWidget->setRowCount(0); // delete all the rows in the slot
    theLabel->setText(QString("<img src=\":/graphics/icons8-menu-64.png\" width=\"%1\" height=\"%2\">Untitled playlist").arg(PLAYLIST_ICON_WIDTH).arg(PLAYLIST_ICON_HEIGHT)); // clear out the label
    slotModified[slotNumber] = false;  // not modified now
    relPathInSlot[slotNumber] = "";    // nobody home now

    if (deleteUntitledAutosave) {
        deleteUntitledSlotCache(slotNumber); // nothing in the slot now, so nothing to restore later (issue #1688)
    }
    // qDebug() << "clearSlot" << slotNumber;
}

void MainWindow::on_action0paletteSlots_triggered()
{
    setPaletteSlotVisibility(0);
}

void MainWindow::on_action1paletteSlots_triggered()
{
    setPaletteSlotVisibility(1);
}

void MainWindow::on_action2paletteSlots_triggered()
{
    setPaletteSlotVisibility(2);
}

void MainWindow::on_action3paletteSlots_triggered()
{
    setPaletteSlotVisibility(3);
}

// ================================================================================
// Add songs to a playlist file (from tree widget drag & drop)
// ================================================================================
bool MainWindow::addItemsToPlaylistFile(const QString &playlistRelPath, const QList<SongDragInfo> &songs)
{
    if (songs.isEmpty()) {
        return false;
    }

    // Build full path to the playlist file
    QString playlistFullPath = musicRootPath + "/playlists/" + playlistRelPath + ".csv";

    // qDebug() << "Adding" << songs.count() << "songs to playlist:" << playlistFullPath;

    // Read existing playlist contents
    QStringList existingLines;
    QFile readFile(playlistFullPath);

    if (readFile.exists() && readFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&readFile);
        while (!in.atEnd()) {
            existingLines.append(in.readLine());
        }
        readFile.close();
    } else {
        // File doesn't exist yet, create header
        existingLines.append(CSV_HEADER_STRING);
    }

    // Ensure we have the header
    if (existingLines.isEmpty() || existingLines.first() != CSV_HEADER_STRING) {
        existingLines.prepend(CSV_HEADER_STRING);
    }

    // Append new songs
    for (const auto &song : songs) {
        // Convert full path to relative path
        QString relPath = song.path;
        relPath = relPath.replace(musicRootPath, "");

        // Escape quotes in path
        relPath = relPath.replace("\"", "\"\"");

        // Format: "relpath",pitch,tempo
        QString line = QString("\"%1\",%2,%3").arg(relPath).arg(song.pitch).arg(song.tempo);
        existingLines.append(line);
    }

    // Write back to file
    QFile writeFile(playlistFullPath);
    if (!writeFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        qDebug() << "ERROR: Could not open playlist file for writing:" << playlistFullPath;
        return false;
    }

    QTextStream out(&writeFile);
    for (const auto &line : std::as_const(existingLines)) {
        out << line << ENDL;
    }
    writeFile.close();

    // Check if this playlist is currently loaded in any palette slot and refresh it
    for (int slot = 0; slot < 3; slot++) {
        QString slotRelPath = relPathInSlot[slot];
        if (!slotRelPath.isEmpty() && slotRelPath == playlistRelPath) {
            // This playlist is loaded in a slot, reload it
            // qDebug() << "Playlist is in slot" << slot << ", reloading...";

            int songCount = 0;
            loadPlaylistFromFileToPaletteSlot(playlistFullPath, slot, songCount);
            slotModified[slot] = false; // Mark as not modified since we just saved
        }
    }

    // Refresh the tree widget and song table if needed
    getLocalPlaylists(); // Refresh tree widget

    return true;
}
