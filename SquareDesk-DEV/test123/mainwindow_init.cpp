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
#include "globaldefines.h"

#include <QActionGroup>
#include <QButtonGroup>
#include <QColorDialog>
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHostInfo>
#include <QMap>
#include <QMapIterator>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProgressDialog>
#include <QRandomGenerator>
#include <QScreen>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QThread>
#include <QStandardItemModel>
#include <utility>
#include <QStandardItem>
#include <QWidget>
#include <QInputDialog>

#include <QPrinter>
#include <QPrintDialog>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#include "cuesheetmatchingdebugdialog.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "perftimer.h"
#include "exportdialog.h"
#include "songhistoryexportdialog.h"
#include "calllistcheckbox.h"
#include "calllistdatedelegate.h"
#include "sessioninfo.h"
#include "startupwizard.h"
#include "makeflashdrivewizard.h"
#include "songlistmodel.h"
#include "mytablewidget.h"
#include "playlistnumberdelegate.h"
#include "playlistlevelsdelegate.h"

#include "svgWaveformSlider.h"



// extern bool comparePlaylistExportRecord(const PlaylistExportRecord &a, const PlaylistExportRecord &b);

// experimental removal of silence at the beginning of the song
// disabled right now, because it's not reliable enough.
//#define REMOVESILENCE 1

// REMINDER TO FUTURE SELF: (I forget how to do this every single time) -- to set a layout to fill a single tab:
//    In designer, you should first in form preview select requested tab,
//    than in tree-view click to PARENT QTabWidget and set the layout as for all tabs.
//    Really this layout appears as new properties for selected tab only. Every tab has own layout.
//    And, the tab must have at least one widget on it already.
// https://stackoverflow.com/questions/3492739/auto-expanding-layout-with-qt-designer

// #include <iostream>
// #include <sstream>
// #include <iomanip>
using namespace std;

#include <taglib/toolkit/tlist.h>
#include <taglib/fileref.h>
#include <taglib/toolkit/tfile.h>
#include <taglib/tag.h>
#include <taglib/toolkit/tpropertymap.h>

#include <taglib/mpeg/mpegfile.h>
#include <taglib/mpeg/id3v2/id3v2tag.h>
#include <taglib/mpeg/id3v2/id3v2frame.h>
#include <taglib/mpeg/id3v2/id3v2header.h>

#include <taglib/mpeg/id3v2/frames/unsynchronizedlyricsframe.h>
#include <taglib/mpeg/id3v2/frames/commentsframe.h>
#include <taglib/mpeg/id3v2/frames/textidentificationframe.h>
// #include <string>

#include "typetracker.h"

using namespace TagLib;

extern flexible_audio *cBass;

// ----------------------------------------------------------------------
// MAINWINDOW CONSTRUCTOR -----
// ----------------------------------------------------------------------

MainWindow::MainWindow(SplashScreen *splash, bool dark, QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow),
    sd_redo_stack(new SDRedoStack())
{
    Q_UNUSED(dark)

    // NEW INITIALIZATION STUFF ==============
    PerfTimer t("MainWindow::MainWindow", __LINE__);
    t.start(__LINE__);

    splash->setProgress(5, "Initializing the playback engine...");
    theSplash = splash;

#if defined(Q_OS_LINUX)
#define OS_FALLTHROUGH [[fallthrough]]
#else
    // already defined on Mac OS X
#endif

    // INITIALIZE AUDIO SUBSYSTEM UP FRONT -----------
    initializeAudioEngine();

    // General UI initialization ----------------------
    splash->setProgress(10, "Setting up SquareDesk for you...");
    initializeUI();

    // Music tab initialization
    splash->setProgress(15, "Initializing the Music tab...");
    initializeMusicPlaybackControls();

    splash->setProgress(20, "Finding your music...");
    initializeMusicSearch();

    splash->setProgress(40, "Loading your music...");
    initializeMusicSongTable();

    splash->setProgress(50, "Loading your playlists...");
    initializeMusicPlaylists();

    // Other tabs initialization
    splash->setProgress(55, "Initializing the Cuesheet tab...");
    initializeCuesheetTab();

    splash->setProgress(60, "Loading SD and Taminations...");
    initializeSDTab();
    initializeTaminationsTab();

    splash->setProgress(65, "Initializing the Dance Programs Tab...");
    initializeDanceProgramsTab();

    splash->setProgress(70, "Initializing the Reference Tab...");
    initializeReferenceTab();

    // OLD INITIALIZATION STUFF ==============


    // NOTE: This MUST be down here at the end of the constructor now.
    //   The startup sequence takes longer now, and we don't want the
    //   timer to start too early, or it won't affect the focus.
    //
    // startup the file watcher, AND make sure that focus has gone to the Title search field
    QTimer::singleShot(100, [this]{
        // qDebug("Starting up FileWatcher now (intentionally delayed from app startup, to avoid Box.net locks retriggering loadMusicList)");
        QObject::connect(&musicRootWatcher, SIGNAL(directoryChanged(QString)), this, SLOT(musicRootModified(QString)));

        if (!ui->search->hasFocus()) {
            // qDebug() << "HACK: DARK SEARCH DOES NOT HAVE FOCUS. FIXING THIS.";
            ui->search->setFocus();
        }

        ui->songTable->selectRow(0);
        ui->songTable->scrollToItem(ui->songTable->item(0, kTitleCol)); // EnsureVisible row 0 (which is highlighted)
        // Title, not Type: QTableView::scrollTo() does nothing at all for a cell in a hidden column, and
        //   Type can be hidden now; Title never can be (issue #1776).
    });

    // NOTE: Splitter restoration moved to showEvent() to fix Issue #1558
    splittersRestored = false; // will be set to true when showEvent() restores them

    splash->setProgress(90, "Almost there...");

    mainWindowReady = true;

    initializeSessions();

    // this is down here intentionally.
    // loadMusicList will either:
    //  a) not have a previous sort order, so it will sort by label/title/type
    //  b) it will have a previous sort order, so it will set that up.
    // Now that it's initialized, this connect will allow FUTURE clicks on the darksongTable's header to
    //   persist the NEW sort order, based on any FUTURE changes to it.
    connect(ui->songTable, SIGNAL(newStableSort(QString)),
            this, SLOT(handleNewSort(QString))); // for persisting stable sort of songTable

    connect(ui->songTable, &MyTableWidget::columnWidthsChanged,
            this, &MainWindow::handleNewColumnWidths); // and the same for its column widths

    // if the user wants to go back to the default sort order
    ui->songTable->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->songTable->horizontalHeader(), &QTableWidget::customContextMenuRequested,
            this, [this]() {
                QMenu *hdrMenu = new QMenu(this);
                hdrMenu->setProperty("theme", currentThemeString);
                hdrMenu->addAction(QString("Reset Sort Order"),
                                   [this]() {   // qDebug() << "Resetting sort order...";
                                       sortByDefaultSortOrder(); } );
                hdrMenu->popup(QCursor::pos());
                hdrMenu->exec();
                // delete hdrMenu; // done with it

            });

// This needs to be down here
#ifdef USE_JUCE
    // JUCE ---------------
    juce::initialiseJuce_GUI(); // not sure this is needed
    scanForPlugins();
#endif

    initializeLightDarkTheme();

    // Startup completed without dying, so the caches we just read are known-good: clear the
    //   breadcrumb, so the next launch is allowed to use them again. (Issue #1685)
    endStartupBreadcrumb();
}
// END CONSTRUCTOR ---------

// initializeUI(): the 4-part status bar (messages, club, SD level and dance, audio device)
void MainWindow::initializeStatusBar()
{
    QWidget *statusParts = new QWidget();
    QGridLayout *statusGrid = new QGridLayout(statusParts);
    statusGrid->setContentsMargins(0, 0, 0, 0);

    statusMessageLabel = new QLabel();
    statusMessageLabel->setTextFormat(Qt::RichText);
    statusMessageLabel->setContentsMargins(8, 0, 0, 0); // a little space from the window edge, for every message
    statusMessageLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // a long message is clipped, rather than pushing the club off center
    statusClubLabel = new QLabel();
    statusClubLabel->setTextFormat(Qt::RichText);

    QWidget *statusRightParts = new QWidget();
    QHBoxLayout *statusRightLayout = new QHBoxLayout(statusRightParts);
    statusRightLayout->setContentsMargins(0, 0, 0, 0);
    statusSDLabel = new QLabel();
    statusSDLabel->setTextFormat(Qt::RichText);
    statusSDLabel->setToolTip("SD level and dance");
    statusSDDivider = new QFrame();
    statusSDDivider->setFrameShape(QFrame::VLine);
    statusAudioLabel = new QLabel();
    statusAudioLabel->setTextFormat(Qt::RichText);
    statusAudioLabel->setToolTip("Audio output device");
    statusRightLayout->addStretch(1);
    statusRightLayout->addWidget(statusSDLabel);
    statusRightLayout->addWidget(statusSDDivider);
    statusRightLayout->addWidget(statusAudioLabel);
    statusSDLabel->hide();
    statusSDDivider->hide();

    statusGrid->addWidget(statusMessageLabel, 0, 0);
    statusGrid->addWidget(statusClubLabel, 0, 1, Qt::AlignHCenter);
    statusGrid->addWidget(statusRightParts, 0, 2);
    statusGrid->setColumnStretch(0, 1);  // equal stretch on both sides keeps the club centered
    statusGrid->setColumnStretch(2, 1);
    ui->statusBar->addPermanentWidget(statusParts, 1);

    connect(ui->statusBar, &QStatusBar::messageChanged, this, [this](const QString &message) {
        // the label is always rich text (for the tempo/pitch icons), so a plain message is escaped, e.g. "R&B"
        statusMessageLabel->setText(Qt::mightBeRichText(message) ? message : message.toHtmlEscaped());
    });
    ui->statusBar->showMessage("");
}

// initializeUI(): menu actions for key bindings, and the shortcuts for all hotkeys
void MainWindow::initializeHotkeys()
{
    keybindingActionToMenuAction[keyActionName_StopSong] = ui->actionStop;
    //   keybindingActionToMenuAction[keyActionName_RestartSong] = ;
    keybindingActionToMenuAction[keyActionName_Forward15Seconds] = ui->actionSkip_Forward;
    keybindingActionToMenuAction[keyActionName_Backward15Seconds] = ui->actionSkip_Backward;
    keybindingActionToMenuAction[keyActionName_VolumePlus] = ui->actionVolume_Up;
    keybindingActionToMenuAction[keyActionName_VolumeMinus] = ui->actionVolume_Down;
    keybindingActionToMenuAction[keyActionName_TempoPlus] = ui->actionSpeed_Up;
    keybindingActionToMenuAction[keyActionName_TempoMinus] = ui->actionSlow_Down;
    // keybindingActionToMenuAction[keyActionName_PlayPrevious] = ui->actionPrevious_Playlist_Item;
    // keybindingActionToMenuAction[keyActionName_PlayNext] = ui->actionNext_Playlist_Item;
    keybindingActionToMenuAction[keyActionName_Mute] = ui->actionMute;
    keybindingActionToMenuAction[keyActionName_PitchPlus] = ui->actionPitch_Up;
    keybindingActionToMenuAction[keyActionName_PitchMinus] = ui->actionPitch_Down;
    keybindingActionToMenuAction[keyActionName_FadeOut ] = ui->actionFade_Out;
    keybindingActionToMenuAction[keyActionName_LoopToggle] = ui->actionLoop;
    keybindingActionToMenuAction[keyActionName_TestLoop] = ui->actionTest_Loop;
    keybindingActionToMenuAction[keyActionName_PlaySong] = ui->actionPlay;

    keybindingActionToMenuAction[keyActionName_SDSquareYourSets] = ui->actionSDSquareYourSets;
    keybindingActionToMenuAction[keyActionName_SDHeadsStart] = ui->actionSDHeadsStart;
    keybindingActionToMenuAction[keyActionName_SDHeadsSquareThru] = ui->actionSDHeadsSquareThru;
    keybindingActionToMenuAction[keyActionName_SDHeads1p2p] = ui->actionSDHeads1p2p;

    keybindingActionToMenuAction[keyActionName_PlaySong] = ui->actionPlay;

    // This lets us set default hotkeys in the menus so that the default button in the dialog box works.
    QHash<QString, KeyAction*> menuHotkeyMappings;
    AddHotkeyMappingsFromMenus(menuHotkeyMappings);
    KeyAction::setKeybindingsFromMenuObjects(menuHotkeyMappings);

    QHash<QString, KeyAction *> hotkeyMappings = prefsManager.GetHotkeyMappings();
    AddHotkeyMappingsFromMenus(hotkeyMappings);

    QVector<KeyAction *> availableActions = KeyAction::availableActions();
    for (auto action : availableActions)
    {
        action->setMainWindow(this);
        for (int keypress = 0; keypress < MAX_KEYPRESSES_PER_ACTION; ++keypress)
        {
            QString what("%1 - %2");
            QShortcut *shortcut(new QShortcut(this));
            shortcut->setEnabled(false);
            shortcut->setWhatsThis(what.arg(action->name()).arg(keypress));
            //            qDebug() << "availableAction:" << action->name() << "," << keypress;
            //            qDebug() << "shortcut: " << shortcut;
            hotkeyShortcuts[action->name()].append(shortcut);
            connect(shortcut, SIGNAL(activated()), action, SLOT(do_activated()));
            connect(shortcut, SIGNAL(activatedAmbiguously()), action, SLOT(do_activated()));
        }
    }

    SetKeyMappings(hotkeyMappings, hotkeyShortcuts);
    updateHotkeyTooltips(); // tooltips reflect the actual current key bindings (issue #1644)
}

// initializeUI(): watchers and timers for the music directory, themes and playlist slots
void MainWindow::initializeFileWatchers()
{
    // Only pay the cost of registering all the watch paths (~300ms on a large library)
    // if the FileWatcher is actually enabled ("Rescan Music Directory when new songs are
    // added" in Preferences > Experimental). If the user enables it later, the paths get
    // registered at that time (see the Preferences handling). (Issue #1669)
    if (prefsManager.GetenableNewFileWatcher()) {
        initializeMusicRootWatcher();
    }

    fileWatcherTimer = new QTimer();            // Retriggerable timer for file watcher events
    QObject::connect(fileWatcherTimer, SIGNAL(timeout()), this, SLOT(fileWatcherTriggered())); // this calls musicRootModified again (one last time!)

    fileWatcherDisabledTimer = new QTimer();    // 5 sec timer for working around the Venture extended attribute problem
    QObject::connect(fileWatcherDisabledTimer, SIGNAL(timeout()), this, SLOT(fileWatcherDisabledTriggered())); // this calls musicRootModified again (one last time!)

#ifdef DEBUG_LIGHT_MODE
    QString qssDir = qApp->applicationDirPath() + "/../Resources";
    // qDebug() << "WATCHING: " << qssDir;
    lightModeWatcher.addPath(qssDir); // watch for add/deletes for light mode QSS file changing

    QObject::connect(&lightModeWatcher, SIGNAL(directoryChanged(QString)),
                     this, SLOT(themesFileModified()));

#endif

    playlistSlotWatcherTimer = new QTimer();            // Retriggerable timer for slot watcher events
    QObject::connect(playlistSlotWatcherTimer, SIGNAL(timeout()),
                     this, SLOT(playlistSlotWatcherTriggered()));

    // make sure that the "downloaded" directory exists, so that when we sync up with the Cloud,
    //   it will cause a rescan of the songTable and dropdown

    // QDir dir(musicRootPath + "/lyrics/downloaded");
    // if (!dir.exists()) {
    //     dir.mkpath(".");
    // }

    // ---------------------------------------
//    qDebug() << "Dirs 1:" << musicRootWatcher.directories();
//    qDebug() << "Dirs 2:" << lyricsWatcher.directories();
}

// initializeUI(): song type colors for the songTable and the clock
void MainWindow::initializeSongTypeColors()
{
    // set initial colors for text in songTable, also used for shading the clock
    patterColorString = prefsManager.GetpatterColorString();
    singingColorString = prefsManager.GetsingingColorString();
    calledColorString = prefsManager.GetcalledColorString();
    extrasColorString = prefsManager.GetextrasColorString();

    // Tell the clock what colors to use for session segments
    ui->theSVGClock->setColorForType(NONE, QColor(Qt::red));
    ui->theSVGClock->setColorForType(PATTER, QColor(patterColorString));
    ui->theSVGClock->setColorForType(SINGING, QColor(singingColorString));
    ui->theSVGClock->setColorForType(SINGING_CALLED, QColor(calledColorString));
    ui->theSVGClock->setColorForType(XTRAS, QColor(extrasColorString));
}

// initializeUI(): the names that mark a song as singing, patter, extras or called
void MainWindow::readSongTypeNames()
{
    // define type names (before reading in the music filenames!) ------------------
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
}

// initializeUI(): tip and break timer settings, for MainWindow and the clock
void MainWindow::applyTipAndBreakTimerSettings()
{
    tipLengthTimerEnabled = prefsManager.GettipLengthTimerEnabled();  // save new settings in MainWindow, too
    tipLength30secEnabled = prefsManager.GettipLength30secEnabled();
    tipLengthTimerLength = prefsManager.GettipLengthTimerLength();
    tipLengthAlarmAction = prefsManager.GettipLengthAlarmAction();

    breakLengthTimerEnabled = prefsManager.GetbreakLengthTimerEnabled();
    breakLengthTimerLength = prefsManager.GetbreakLengthTimerLength();
    breakLengthAlarmAction = prefsManager.GetbreakLengthAlarmAction();

    ui->theSVGClock->tipLengthTimerEnabled = tipLengthTimerEnabled;
    ui->theSVGClock->tipLength30secEnabled = tipLength30secEnabled;
#ifdef DEBUGCLOCK
    ui->theSVGClock->tipLengthAlarmMinutes = 10; // FIX FIX FIX
#else
    ui->theSVGClock->tipLengthAlarmMinutes = tipLengthTimerLength;
#endif
    ui->theSVGClock->tipLengthAlarm = tipLengthAlarmAction;

    ui->theSVGClock->breakLengthTimerEnabled = breakLengthTimerEnabled;
#ifdef DEBUGCLOCK
    ui->theSVGClock->breakLengthAlarmMinutes = 10; // FIX FIX FIX
#else
    ui->theSVGClock->breakLengthAlarmMinutes = breakLengthTimerLength;
#endif
}

// ========================================================================================================
// ========================================================================================================
// General UI initialization
void MainWindow::initializeUI() {
    oldFocusWidget = nullptr;
    trapKeypresses = true;
    totalZoom = 0;
    // cuesheet zoom accounting (#1682) must be valid before usePersistentFontSize() below, which
    //   is the first thing to call applyCuesheetZoom()
    cuesheetFontOffset = 0;
    cuesheetAppliedZoom = 0;
    // likewise for auto-scroll (#1724): loadCuesheetSettings() can run before the button is set
    //   up further down, and effectiveAutoScroll() reads both of these
    cuesheetAutoScrollState = -1;
    autoScrollCuesheetsByDefault = prefsManager.Getenableautoscrolllyrics();
    // darkmode = dark; // true if we're using the new dark UX
    darkmode = true; // true if we're using the new dark UX

    checkLockFile(); // warn, if some other copy of SquareDesk has database open

    // Disable extra (Native Mac) tab bar
#if defined(Q_OS_MAC)
    macUtils.disableWindowTabbing();
#endif

    prefDialog = nullptr;      // no preferences dialog created yet

    ui->setupUi(this);

    // Manually connect the loop toggle button signal
    connect(ui->loopToggleButton, &QToolButton::toggled, this, &MainWindow::on_loopToggleButton_toggled);

    // The status bar has 4 parts (issue #1812): temporary messages on the left, the club centered,
    //   then the SD level and dance (SD tab only) and the audio device on the right.  They all live in
    //   one full-width permanent widget, which leaves QStatusBar no room to paint its own (plain text)
    //   message, so showMessage()/clearMessage() keep working everywhere, and show up in our left label.
    initializeStatusBar();

    usePersistentFontSize(); // sets the font of the songTable, which is used by adjustFontSizes to scale other font sizes

    // No song is loaded, so there is no document to name -- this is the one place a tagline earns
    //   its keep, being what shows up on first launch and in screenshots.  "Caller's Workstation"
    //   rather than a list of file formats: the unifying thing across music, cuesheets, sequences,
    //   reference materials and Taminations is who it is for, so it won't go stale (issue #1740).
    this->setWindowTitle(QString("SquareDesk - Square Dance Caller's Workstation"));

    ui->menuFile->addSeparator();

    QAction *aboutAct = new QAction(QIcon(), tr("&About SquareDesk..."), this);
    aboutAct->setStatusTip(tr("SquareDesk Information"));
    connect(aboutAct, SIGNAL(triggered()), this, SLOT(aboutBox()));
    ui->menuFile->addAction(aboutAct);

    initializeHotkeys();

#if !defined(Q_OS_MAC)
    // disable this menu item for WIN and LINUX, until
    //   the rsync stuff is ported to those platforms
    ui->actionMake_Flash_Drive_Wizard->setVisible(false);
#endif

    // setup playback timer
    UIUpdateTimer = new QTimer(this);
    connect(UIUpdateTimer, SIGNAL(timeout()), this, SLOT(on_UIUpdateTimerTick()));
    UIUpdateTimer->start(1000);           //adjust from GUI with timer->setInterval(newValue)

    closeEventHappened = false;

    Info_Seekbar(false);

    connect(ui->theSVGClock, SIGNAL(newState(QString)), this, SLOT(svgClockStateChanged(QString)));

    // CLOCK COLORING =============
    ui->theSVGClock->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->theSVGClock, SIGNAL(customContextMenuRequested(QPoint)), ui->theSVGClock, SLOT(customMenuRequested(QPoint)));

    // where is the root directory where all the music is stored?
    pathStack = new QList<QString>();
    pathStackCuesheets      = new QList<QString>();
    pathStackPlaylists      = new QList<QString>();
    pathStackNewApplePlaylists = new QList<QString>();
    pathStackApplePlaylists = new QList<QString>();
    pathStackReference      = new QList<QString>();
    currentlyShowingPathStack = nullptr; // nothing is showing yet

    musicRootPath = prefsManager.GetmusicPath();      // defaults to ~/squareDeskMusic at very first startup

    cBass->musicRootPath = musicRootPath; // tell cBass where the musicRoot is for caching by AudioDecoder and Vamp

    // From here to the end of the MainWindow constructor is the part of startup that reads the
    //   caches in .squaredesk/cache. If we die in there, the next launch must not read those same
    //   caches again, or it will die in exactly the same place, forever. (Issue #1685)
    beginStartupBreadcrumb();

    // make required folders in the MusicDir, if and only if they are not there already --------
    maybeMakeAllRequiredFolders();
    maybeInstallSoundFX();
    maybeInstallReferencefiles();
    maybeInstallTemplates();

    // ERROR LOGGING ------
    logFilePath = musicRootPath + "/.squaredesk/debug.log";

//#define DISABLEFILEWATCHER 1
#ifndef DISABLEFILEWATCHER
    initializeFileWatchers();

#endif

    initializeSongTypeColors();
    // ----------------------------------------------
    // Save the new settings for experimental break and patter timers --------
    tipLengthTimerEnabled = prefsManager.GettipLengthTimerEnabled();
    tipLength30secEnabled = prefsManager.GettipLength30secEnabled();
    // int tipLengthTimerLength = prefsManager.GettipLengthTimerLength();
    tipLengthAlarmAction = prefsManager.GettipLengthAlarmAction();

    breakLengthTimerEnabled = prefsManager.GetbreakLengthTimerEnabled();
    breakLengthTimerLength = prefsManager.GetbreakLengthTimerLength();
    breakLengthAlarmAction = prefsManager.GetbreakLengthAlarmAction();

    ui->theSVGClock->tipLengthTimerEnabled = tipLengthTimerEnabled;      // tell the clock whether the patter alarm is enabled
    ui->theSVGClock->tipLength30secEnabled = tipLength30secEnabled;      // tell the clock whether the patter 30 sec warning is enabled
    ui->theSVGClock->breakLengthTimerEnabled = breakLengthTimerEnabled;  // tell the clock whether the break alarm is enabled

    songFilenameFormat = static_cast<SongFilenameMatchingType>(prefsManager.GetSongFilenameFormat());

    SetAnimationSpeed(static_cast<AnimationSpeed>(prefsManager.GetAnimationSpeed()));

    readSongTypeNames();

    loadChoreographyList();

    clockColoringHidden = !prefsManager.GetexperimentalClockColoringEnabled();
    ui->theSVGClock->setHidden(clockColoringHidden);

    ui->actionAutostart_playback->setChecked(prefsManager.Getautostartplayback());

    // in the Designer, these have values, making it easy to visualize there
    //   must clear those out, because a song is not loaded yet.
    ui->currentLocLabel3->setText("");
    ui->timeSlash->setVisible(false);
    ui->songLengthLabel2->setText("");

    inPreferencesDialog = false;

    ui->tabWidget->setCurrentIndex(0); // DARK MODE tab is primary, regardless of last setting in Qt Designer
    on_tabWidget_currentChanged(0);    // update the menu item names

    // NOTE: Initial 70% window sizing removed (Issue #1558)
    // The window geometry is now restored from saved settings in main.cpp via restoreGeometry()
    // This allows proper persistence of user-selected window sizes

    applyTipAndBreakTimerSettings();

    ui->warningLabelCuesheet->setText("");
    ui->warningLabelSD->setText("");
    ui->warningLabel->setText("");
#ifndef DEBUG_LIGHT_MODE
    ui->warningLabel->setStyleSheet("QLabel { color : red; }");
#endif

#ifdef DEBUG_LIGHT_MODE
    themesActionGroup = new QActionGroup(this);  // themes: light, dark, etc.
    themesActionGroup->setExclusive(true);
    connect(themesActionGroup, SIGNAL(triggered(QAction*)), this, SLOT(themeTriggered(QAction*)));

    themesActionGroup->addAction(ui->actionLight);
    themesActionGroup->addAction(ui->actionDark);
#endif

    if (prefsManager.GetenableAutoAirplaneMode()) {
        airplaneMode(true);
    }

    connect(QApplication::instance(), SIGNAL(applicationStateChanged(Qt::ApplicationState)),
            this, SLOT(changeApplicationState(Qt::ApplicationState)));
    connect(QApplication::instance(), SIGNAL(focusChanged(QWidget*,QWidget*)),
            this, SLOT(focusChanged(QWidget*,QWidget*)));


    songSettings.setDefaultTagColors( prefsManager.GettagsBackgroundColorString(), prefsManager.GettagsForegroundColorString());

    // NOTE: Music Tab splitter restoration moved to constructor (after window is shown)
    //       to fix Issue #1558: window resizing problem with large zoom levels

    // THEME STUFF -------------
    svgClockStateChanged("UNINITIALIZED");

    // initial stylesheet loaded here -----------
    QString modeString = QString("Setting up %1 Theme...").arg(themePreference);
    // splash->setProgress(65, modeString); // Setting up {Light, Dark} theme...

    themesFileModified(); // load the Themes.qss file for the first time

    // // and set the dynamic properties for LIGHT mode to start with
    // themeTriggered(ui->actionLight); // start out with the mandatory "Light" theme (do NOT delete "Light")

    ui->actionSwitch_to_Light_Mode->setVisible(false);  // in NEW LIGHT/DARK MODES, don't show the old Switch to X Mode menu item

    // Initialize Preview Playback Device menu
    populatePlaybackDeviceMenu();

    // read label names and IDs
    readLabelNames();

    // Initialize Now Playing integration for iOS/watchOS remote control
    setupNowPlaying();
    setAcceptDrops(true);
}

// ====================================================
void MainWindow::initializeSessions() {
    // which club's event are we in to start with? (issue #1721)
    songSettings.ensureSessionsForClubs();   // a session for every club: plays and taught-on dates are still recorded by session
    int clubID;
    int currentSessionID = songSettings.currentSessionIDByClubs(QDateTime::currentDateTime(), &clubID);
    clubForAges.setAutomatic(clubID);
    applyClubForAges();                      // Age and Recent come from this club's events (or Other)
    setCurrentSessionId(currentSessionID); // save it in songSettings

    // splash->setProgress(25, "Looking up when songs were last played...");
    reloadSongAges();

    lastSessionID = currentSessionID;
    currentSongSecondsPlayed = 0; // reset the counter, because this is a new session
    currentSongSecondsPlayedRecorded = false; // not reported yet, because this is a new session

    populateMenuSessionOptions();  // update the Clubs menu

    // The call list was loaded by initializeMusicSongTable() before the session was known, so
    //   it showed no taught calls. Reload it now that current_session_id is set (#1766).
    on_comboBoxCallListProgram_currentIndexChanged(ui->comboBoxCallListProgram->currentIndex());
}

void MainWindow::initializeAudioEngine() {

    cBass = new flexible_audio();
    connect(cBass, SIGNAL(haveDuration(QString)), this, SLOT(haveDuration2(QString)));  // when decode complete, we know MP3 duration
    connect(cBass, SIGNAL(beatMapReady()), this, SLOT(updateLoopAlignmentIndicators()));  // #1604: recolor loop brackets when beat detection results arrive
    cBass->Init();

    cBass->SetIntelBoostEnabled(prefsManager.GetintelBoostIsEnabled());
    cBass->SetIntelBoost(FREQ_KHZ, static_cast<float>(prefsManager.GetintelCenterFreq_KHz()/10.0)); // yes, we have to initialize these manually
    cBass->SetIntelBoost(BW_OCT,   static_cast<float>(prefsManager.GetintelWidth_oct()/10.0));
    cBass->SetIntelBoost(GAIN_DB,  static_cast<float>(prefsManager.GetintelGain_dB()/10.0));  // expressed as positive number

    cBass->SetPanEQVolumeCompensation(static_cast<float>(prefsManager.GetpanEQGain_dB()/2.0)); // expressed as signed half-dB's
}

// Registers the music directory (and all interesting subdirectories, recursively) with
// musicRootWatcher, so that external changes trigger a rescan (musicRootModified()).
// This costs ~300ms on a large library, so it is only called when the FileWatcher is
// enabled: at startup, or when the user turns it on in Preferences (Issue #1669).
void MainWindow::initializeMusicRootWatcher() {
    PerfTimer t2("filewatcher init", __LINE__);
    t2.start(__LINE__);

    // ---------------------------------------
    // let's watch for changes in the musicDir, not only in its direct sub-folders, but recursively all the way down
    QDirIterator it(musicRootPath, QDir::Dirs | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    // qDebug() << "musicRootPath:" << musicRootPath;

    static QRegularExpression ignoreTheseDirs(musicRootPath + "/(reference|choreography|notes|playlists|sd|soundfx|lyrics)"); // and their children folders

    while (it.hasNext()) {
        QString aPath = it.next();
        // qDebug() << "aPath:" << aPath;
        if (!ignoreTheseDirs.match(aPath).hasMatch()) {
            musicRootWatcher.addPath(aPath); // watch for add/deletes to musicDir and interesting subdirs
            // qDebug() << "ADDING: " << aPath;
        }
        // else {
        //     qDebug() << "IGNORING: " << aPath;
        // }
    }

    // musicRootWatcher.addPath(musicRootPath); // watch for add/deletes to musicDir, too
    // qDebug() << "Also adding to musicRootWatcher: " << musicRootPath;

    t2.elapsed(__LINE__); // how much time did it take to initialize the filewatcher?
}

void MainWindow::initializeLightDarkTheme() {
    themePreference = prefsManager.GetactiveTheme();
    // qDebug() << "themePreference:" << themePreference;

    // set the theme, but do not call loadSongList again
    doNotCallLoadMusicList = true;  // avoid calling it twice at startup, but allow later for it to be called by both actionViewTags and ThemeToggled
    if (themePreference == "Light") {
        // qDebug() << "    setting to Light";
        ui->actionLight->setChecked(true);
        themeTriggered(ui->actionLight);
    } else if (themePreference == "Dark") {
        // qDebug() << "    setting to Dark";
        ui->actionDark->setChecked(true);
        themeTriggered(ui->actionDark);
    }
    doNotCallLoadMusicList = false;
}
