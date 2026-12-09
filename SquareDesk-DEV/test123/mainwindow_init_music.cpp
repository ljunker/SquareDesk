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

// MainWindow construction: setting up the Music tab -- playback controls, the palette
//   and playlists, search, and the song table.

#include "globaldefines.h"

#include <QActionGroup>
#include <QDateTime>
#include <QMenu>
#include <QProcess>
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "calllistdatedelegate.h"
#include "songlistmodel.h"
#include "mytablewidget.h"
#include "playlistnumberdelegate.h"
#include "playlistlevelsdelegate.h"

#include "svgWaveformSlider.h"

using namespace std;


// ====================================================
// Music tab initialization
void MainWindow::initializeMusicPlaybackControls() {
    lastWidgetBeforePlaybackWasSongTable = false;
    firstTimeSongIsPlayed = false;
    loadingSong = false;
    lastMinuteInHour = -1;
    lastSessionID = -2; // initial startup
    pathsOfCalledSongs.clear(); // no songs (that we know of) have been used recently
    loopingWasEnabledBeforeHover = false;


    lastAudioDeviceName = "";

    // Recall any previous flashcards file
    lastFlashcardsUserFile = prefsManager.Getlastflashcalluserfile();
    lastFlashcardsUserDirectory = prefsManager.Getlastflashcalluserdirectory();
    flashCallsVisible = false;

    filewatcherShouldIgnoreOneFileSave = false;
    filewatcherIsTemporarilyDisabled = false;

    justWentActive = false;

    soundFXfilenames.clear();
    soundFXname.clear();

    //    qDebug() << "preferences recentFenceDateTime: " << prefsManager.GetrecentFenceDateTime();
    recentFenceDateTime = QDateTime::fromString(prefsManager.GetrecentFenceDateTime(),
                                                "yyyy-MM-dd'T'hh:mm:ss'Z'");
    // recentFenceDateTime.setTimeSpec(Qt::UTC);  // set timezone (all times are UTC) <-- deprecated soon
    recentFenceDateTime.setTimeZone(QTimeZone::UTC);  // set timezone (all times are UTC)
    // qDebug() << "recent fence time (definition of 'recent'): " << recentFenceDateTime;

    songLoaded = false;     // no song is loaded, so don't update the currentLocLabel

    ui->playButton->setEnabled(false);
    ui->stopButton->setEnabled(false);

    currentPitch = 0;
    tempoIsBPM = false;

    cBass->SetVolume(100);

    currentVolume = 100;
    previousVolume = 100;
    Info_Volume();

    // VU Meter -----
    vuMeterTimer = new QTimer(this);
    connect(vuMeterTimer, SIGNAL(timeout()), this, SLOT(on_vuMeterTimerTick()));
    vuMeterTimer->start(100);           // adjust from GUI with timer->setInterval(newValue)

    on_monoButton_toggled(prefsManager.Getforcemono());
    on_actionNormalize_Track_Audio_toggled(prefsManager.GetnormalizeTrackAudio());


    ui->theSVGClock->setTimerLabel(ui->warningLabelCuesheet, ui->warningLabelSD, ui->warningLabel);  // tell the clock which labels to use for the main patter timer

    // restore the Flash Calls menu checkboxes state -----
    on_flashcallbasic_toggled(prefsManager.Getflashcallbasic());
    on_flashcallmainstream_toggled(prefsManager.Getflashcallmainstream());
    on_flashcallplus_toggled(prefsManager.Getflashcallplus());
    on_flashcalla1_toggled(prefsManager.Getflashcalla1());
    on_flashcalla2_toggled(prefsManager.Getflashcalla2());
    on_flashcallc1_toggled(prefsManager.Getflashcallc1());
    on_flashcallc2_toggled(prefsManager.Getflashcallc2());
    on_flashcallc3a_toggled(prefsManager.Getflashcallc3a());
    on_flashcallc3b_toggled(prefsManager.Getflashcallc3b());
    on_flashcalluserfile_toggled(prefsManager.Getflashcalluserfile());

    currentSongTypeName = "";
    currentSongCategoryName = "";
    currentSongTitle = "";
    // currentSongLabel = "";

    // mutually exclusive items in Flash Call Timing menu
    flashCallTimingActionGroup = new QActionGroup(this);
    ui->action5_seconds->setActionGroup(flashCallTimingActionGroup);
    ui->action10_seconds->setActionGroup(flashCallTimingActionGroup);
    ui->action15_seconds->setActionGroup(flashCallTimingActionGroup);
    ui->action20_seconds->setActionGroup(flashCallTimingActionGroup);
    ui->action15_seconds->setChecked(true);

    // mutually exclusive items in Music > Snap To menu
    snapActionGroup = new QActionGroup(this);
    ui->actionDisabled->setActionGroup(snapActionGroup);
    ui->actionNearest_Beat->setActionGroup(snapActionGroup);
    ui->actionNearest_Measure->setActionGroup(snapActionGroup);

    QString flashCallTimingSecs = prefsManager.Getflashcalltiming();
    if (flashCallTimingSecs == "5") {
        ui->action5_seconds->setChecked(true);
    } else if (flashCallTimingSecs == "10") {
        ui->action10_seconds->setChecked(true);
    } else if (flashCallTimingSecs == "15") {
        ui->action15_seconds->setChecked(true);
    } else {
        ui->action20_seconds->setChecked(true);
    }
    updateFlashFileMenu();
    readFlashCallsList();

    QString snapSetting = prefsManager.Getsnap();
    if (snapSetting == "disabled") {
        ui->actionDisabled->setChecked(true);
    } else if (snapSetting == "beat") {
        ui->actionNearest_Beat->setChecked(true);
    } else {
        // "measure"
        ui->actionNearest_Measure->setChecked(true);
    }

    // ============= DARKMODE INIT ================
    // QString darkTextColor = "#C0C0C0";
    QString darkTextColor = "black";
    if (darkmode) {
        darkTextColor = "#C0C0C0";
    }

    // DARK MODE UI TESTING --------------------

    ui->warningLabel->setToolTip("Shows Time-in-Tip (Patter) in MM:SS, and Section-in-Tip (Singer).\nClick here to reset.");
    ui->currentLocLabel3->setToolTip("Shows Position-in-Song in MM:SS.");
    ui->songLengthLabel2->setToolTip("Shows Length-of-Song in MM:SS.");

    // LOOP CONTROLS =========
    // NOTE: startLoopButton/endLoopButton tooltips are set dynamically by updateHotkeyTooltips()

    // Install event filter to handle hover on endLoopButton
    ui->endLoopButton->installEventFilter(this);

    // layout the QDials in QtDesigner, promote to svgDial's, and then make sure to init all 3 parameters (in this order)
    ui->trebleKnob->setKnobFile("knobs/knob_bg_regular.svg");
    ui->trebleKnob->setNeedleFile("knobs/knob_indicator_regular_grey.svg");
    ui->trebleKnob->setArcColor("#909090"); // no longer triggers finish of init
    ui->trebleKnob->setToolTip("Treble\nControls the amount of high frequencies in this song.");

    ui->midKnob->setKnobFile("knobs/knob_bg_regular.svg");
    ui->midKnob->setNeedleFile("knobs/knob_indicator_regular_grey.svg");
    ui->midKnob->setArcColor("#909090"); // no longer triggers finish of init
    ui->midKnob->setToolTip("Midrange\nControls the amount of midrange frequencies in this song.");

    ui->bassKnob->setKnobFile("knobs/knob_bg_regular.svg");
    ui->bassKnob->setNeedleFile("knobs/knob_indicator_regular_grey.svg");
    ui->bassKnob->setArcColor("#909090"); // no longer triggers finish of init
    ui->bassKnob->setToolTip("Bass\nControls the amount of low frequencies in this song.");

#ifndef DEBUG_LIGHT_MODE
    ui->label_T->setStyleSheet("color: " + darkTextColor);
    ui->label_M->setStyleSheet("color: " + darkTextColor);
    ui->label_B->setStyleSheet("color: " + darkTextColor);
#endif

    // sliders ==========

    // VOLUME:
    ui->volumeSlider->setBgFile("sliders/slider_volume_deck.svg");
    ui->volumeSlider->setHandleFile("sliders/knob_volume_deck.svg");
    ui->volumeSlider->setVeinColor("#00797B");
    ui->volumeSlider->setDefaultValue(100.0);
    ui->volumeSlider->setIncrement(1.0);
    ui->volumeSlider->setCenterVeinType(false);
    // NOTE: volumeSlider tooltip is set dynamically by updateHotkeyTooltips()

#ifndef DEBUG_LIGHT_MODE
    ui->volumeLabel->setStyleSheet("color: " + darkTextColor);
#endif

    // TEMPO:
    ui->tempoSlider->setBgFile("sliders/slider_pitch_deck2.svg");
    ui->tempoSlider->setHandleFile("sliders/knob_volume_deck.svg");
    ui->tempoSlider->setVeinColor("#CA4E09");
    ui->tempoSlider->setDefaultValue(0.0);
    ui->tempoSlider->setIncrement(1.0);
    ui->tempoSlider->setCenterVeinType(true);
    // NOTE: tempoSlider tooltip is set dynamically by updateHotkeyTooltips()

    // Connect tempo slider +/- buttons to actions
    connect(ui->tempoSlider, &svgSlider::incrementRequested, ui->actionSpeed_Up, &QAction::trigger);
    connect(ui->tempoSlider, &svgSlider::decrementRequested, ui->actionSlow_Down, &QAction::trigger);

#ifndef DEBUG_LIGHT_MODE
    ui->tempoLabel->setStyleSheet("color: " + darkTextColor);
#endif

    // PITCH:
    ui->pitchSlider->setBgFile("sliders/slider_pitch_deck2.svg");
    ui->pitchSlider->setHandleFile("sliders/knob_volume_deck.svg");
    ui->pitchSlider->setVeinColor("#177D0F");
    ui->pitchSlider->setDefaultValue(0.0);
    ui->pitchSlider->setIncrement(1.0);
    ui->pitchSlider->setCenterVeinType(true);
    // NOTE: pitchSlider tooltip is set dynamically by updateHotkeyTooltips()

    // Connect pitch slider +/- buttons to actions
    connect(ui->pitchSlider, &svgSlider::incrementRequested, ui->actionPitch_Up, &QAction::trigger);
    connect(ui->pitchSlider, &svgSlider::decrementRequested, ui->actionPitch_Down, &QAction::trigger);

#ifndef DEBUG_LIGHT_MODE
    ui->pitchLabel->setStyleSheet("color: " + darkTextColor);
#endif

    // VUMETER:
    ui->vuMeter->levelChanged(0, 0, false);  // initialize the VUmeter

    // TITLE:
    setProp(ui->title, "flashcall", false);
    ui->title->setText(""); // get rid of the placeholder text

    // TOOLBUTTONS:
    QString toolButtonIconColor = "#A0A0A0";

    QStyle* style = QApplication::style();
    QPixmap pixmap = style->standardPixmap(QStyle::SP_MediaPlay);
    //#ifndef DEBUG_LIGHT_MODE
    QBitmap mask = pixmap.createMaskFromColor(QColor("transparent"), Qt::MaskInColor);
    pixmap.fill((QColor(toolButtonIconColor)));
    pixmap.setMask(mask);
    //#endif
    //    pixmap.save("darkPlay.png");

    playIcon = new QIcon(pixmap);

    pixmap = style->standardPixmap(QStyle::SP_MediaPause);
    //#ifndef DEBUG_LIGHT_MODE
    mask = pixmap.createMaskFromColor(QColor("transparent"), Qt::MaskInColor);
    pixmap.fill((QColor(toolButtonIconColor)));
    pixmap.setMask(mask);
    //#endif
    //    pixmap.save("darkPause.png");

    pauseIcon = new QIcon(pixmap);

    pixmap = style->standardPixmap(QStyle::SP_MediaStop);
    //#ifndef DEBUG_LIGHT_MODE
    mask = pixmap.createMaskFromColor(QColor("transparent"), Qt::MaskInColor);
    pixmap.fill((QColor(toolButtonIconColor)));
    pixmap.setMask(mask);
    //#endif

    //    pixmap.save("darkStop.png");

    stopIcon = new QIcon(pixmap);

    ui->stopButton->setIcon(*stopIcon);  // SET THE INITIAL STOP BUTTON ICON
    ui->playButton->setIcon(*playIcon);  // SET THE INITIAL PLAY BUTTON ICON

    // Note: I don't do it this way below, because changing color then requires editing the resource files.
    //  Instead, the above method allows me to change colors at any time by regenerating the cached icons from pixmaps.
    //    QPixmap pixmap2(":/graphics/darkPlay.png");
    //    QIcon playPixmap2(pixmap2);

    //    QIcon dd(":/graphics/darkPlay.png"); // I can't stick this in the MainWindow object without getting errors either...

    waveform = new float[WAVEFORMSAMPLES];

    auditionInProgress = false;
    auditionSingleShotTimer.setSingleShot(true);
    connect(&auditionSingleShotTimer, &QTimer::timeout, this,
            [this]() {
                // if the timer ever times out, it will set auditionInProgress to false;
                // qDebug() << "setting auditionInProgress to false";
                auditionInProgress = false;
            });

    ui->theSVGClock->finishInit();

    ui->seekBar->finishInit();  // load everything up!

    ui->trebleKnob->finishInit();
    ui->midKnob->finishInit();
    ui->bassKnob->finishInit();

    ui->pitchSlider->finishInit();
    ui->tempoSlider->finishInit();
    ui->volumeSlider->finishInit();

    ui->FXbutton->setVisible(false); // if USE_JUCE is enabled, and if LoudMax AU is present, this button will be made visible
    ui->FXbutton->setChecked(false); // checked = LoudMaxWin is visible

}

// ====================================================
void MainWindow::initializeMusicPlaylists() {
    lastSavedPlaylist = "";  // no playlists saved yet in this session
    playlistHasBeenModified = false; // playlist hasn't been modified yet

    linesInCurrentPlaylist = 0;

    currentSongPlaylistTable = nullptr;
    currentSongPlaylistRow = 0;

    connect(ui->playlist1Table, &QTableWidget::itemDoubleClicked, this, &MainWindow::handlePlaylistDoubleClick);
    connect(ui->playlist2Table, &QTableWidget::itemDoubleClicked, this, &MainWindow::handlePlaylistDoubleClick);
    connect(ui->playlist3Table, &QTableWidget::itemDoubleClicked, this, &MainWindow::handlePlaylistDoubleClick);

    // PLAYLISTS:
    ui->playlist1Label->setText("<img src=\":/graphics/icons8-menu-64.png\" width=\"10\" height=\"9\">Jokers_2023.09.20");
    ui->playlist1Label->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->playlist1Label, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(customPlaylistMenuRequested(QPoint)));

    ui->playlist1Table->setMainWindow(this);
    ui->playlist1Table->setItemDelegateForColumn(COLUMN_NUMBER, new PlaylistNumberDelegate(this)); // tip numbers (issue #1714)
    ui->playlist1Table->setItemDelegateForColumn(COLUMN_LEVELS, new PlaylistLevelsDelegate(this)); // current cuesheet level (issue #1803)
    ui->playlist1Table->resizeColumnToContents(COLUMN_NUMBER); // number
    ui->playlist1Table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch); // title
    setPaletteLevelsColumnWidth(ui->playlist1Table, ui->playlist1Table->font()); // levels (Issue #1674)
    ui->playlist1Table->setColumnWidth(COLUMN_PITCH,20); // pitch
    ui->playlist1Table->setColumnWidth(COLUMN_TEMPO,45); // tempo
    ui->playlist1Table->setStyleSheet("::section { background-color: #393939; color: #A0A0A0; }");
    ui->playlist1Table->horizontalHeaderItem(0)->setTextAlignment( Qt::AlignCenter);
    ui->playlist1Table->horizontalHeaderItem(COLUMN_LEVELS)->setTextAlignment( Qt::AlignCenter);
    ui->playlist1Table->horizontalHeaderItem(COLUMN_PITCH)->setTextAlignment( Qt::AlignCenter);
    ui->playlist1Table->horizontalHeaderItem(COLUMN_TEMPO)->setTextAlignment( Qt::AlignCenter);
    ui->playlist1Table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->playlist1Table->verticalHeader()->setMaximumSectionSize(28);

    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_PATH, true); // hide fullpath
    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_LOADED, true); // hide loaded
    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_LEVELS, true); // levels column starts out hidden
    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_PITCH, false); // hide pitch
    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_TEMPO, false); // hide tempo

    // WARNING: THIS CODE IS ONLY FOR THE NUMBERS COLUMN OF PLAYLIST TABLES.
    //  THE NORMAL CONTEXT MENU IS IN PLAYLISTS.CPP SOURCE FILE.
    //
    // THIS IS THE CONTEXT MENU FOR THE WHOLE PLAYLIST1 TABLE (NOT INCLUDING THE TITLE FIELD) -------------
    ui->playlist1Table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->playlist1Table, &QTableWidget::customContextMenuRequested,
            this, [this](QPoint) {

                // qDebug() << "***** PLAYLIST 1 CONTEXT MENU REQUESTED";

                int rowCount = this->ui->playlist1Table->selectionModel()->selectedRows().count();
                if (rowCount < 1) {
                    return;  // if mouse clicked and nothing was selected (this should be impossible)
                }
                QMenu *plMenu = new QMenu(this);

                plMenu->setProperty("theme", currentThemeString);

                // can only move slot items if they are playlists, NOT tracks
                QString plural;
                if (rowCount == 1) {
                    plural = "item";
                } else {
                    plural = QString::number(rowCount) + " items";
                }

                // Move up/down/top/bottom in playlist
                if (!relPathInSlot[0].contains("/tracks/")) {
                    addPlaylistEditActions(plMenu, plural);  // #1792: Move/Remove items, with their shortcuts
                }

                if (rowCount == 1) {
                    // Reveal Audio File and Cuesheet in Finder
                    // #1797: use the selected row, NOT itemAt(q), which is nullptr when right-clicking an empty area
                    int theRow = this->ui->playlist1Table->selectionModel()->selectedRows().at(0).row();
                    plMenu->addSeparator();
                    QString fullPath = this->ui->playlist1Table->item(theRow, COLUMN_PATH)->text();
                    QString enclosingFolderName = QFileInfo(fullPath).absolutePath();
                    //                        qDebug() << "customContextMenu for playlist1Table" << fullPath << enclosingFolderName;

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

                    // if the current song has a cuesheet, offer to show it to the user -----
                    QString fullMP3Path = this->ui->playlist1Table->item(theRow, COLUMN_PATH)->text();
                    QString cuesheetPath;

                    SongSetting settings1;
                    if (songSettings.loadSettings(fullMP3Path, settings1)) {
                        cuesheetPath = settings1.getCuesheetName();
                    } else {
                        // qDebug() << "Tried to revealAttachedLyricsFile, but could not get settings for: " << currentMP3filenameWithPath;
                    }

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

                plMenu->popup(QCursor::pos());
                plMenu->exec();
            }
            );

    // -----
#ifndef DEBUG_LIGHT_MODE
    ui->playlist2Label->setStyleSheet("font-size: 11pt; background-color: #404040; color: #AAAAAA;");
#endif
    ui->playlist2Label->setText("<img src=\":/graphics/icons8-menu-64.png\" width=\"10\" height=\"9\">Jokers_2023.09.20");
    ui->playlist2Label->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->playlist2Label, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(customPlaylistMenuRequested(QPoint)));

    ui->playlist2Table->setMainWindow(this);
    ui->playlist2Table->setItemDelegateForColumn(COLUMN_NUMBER, new PlaylistNumberDelegate(this)); // tip numbers (issue #1714)
    ui->playlist2Table->setItemDelegateForColumn(COLUMN_LEVELS, new PlaylistLevelsDelegate(this)); // current cuesheet level (issue #1803)
    ui->playlist2Table->resizeColumnToContents(COLUMN_NUMBER); // number
    ui->playlist2Table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch); // title
    setPaletteLevelsColumnWidth(ui->playlist2Table, ui->playlist2Table->font()); // levels (Issue #1674)
    ui->playlist2Table->setColumnWidth(COLUMN_PITCH,20); // pitch
    ui->playlist2Table->setColumnWidth(COLUMN_TEMPO,45); // tempo
    ui->playlist2Table->setStyleSheet("::section { background-color: #393939; color: #A0A0A0; }");
    ui->playlist2Table->horizontalHeaderItem(0)->setTextAlignment( Qt::AlignCenter );
    ui->playlist2Table->horizontalHeaderItem(COLUMN_LEVELS)->setTextAlignment( Qt::AlignCenter );
    ui->playlist2Table->horizontalHeaderItem(COLUMN_PITCH)->setTextAlignment( Qt::AlignCenter );
    ui->playlist2Table->horizontalHeaderItem(COLUMN_TEMPO)->setTextAlignment( Qt::AlignCenter );
    ui->playlist2Table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->playlist2Table->verticalHeader()->setMaximumSectionSize(28);

    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_PATH, true); // hide fullpath
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_LOADED, true); // hide loaded
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_LEVELS, true); // levels column starts out hidden
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_PITCH, false); // hide pitch
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_TEMPO, false); // hide tempo

    // WARNING: THIS CODE IS ONLY FOR THE NUMBERS COLUMN OF PLAYLIST TABLES.
    //  THE NORMAL CONTEXT MENU IS IN PLAYLISTS.CPP SOURCE FILE.
    //
    // THIS IS THE CONTEXT MENU FOR THE WHOLE PLAYLIST2 TABLE (NOT INCLUDING THE TITLE FIELD) -------------
    ui->playlist2Table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->playlist2Table, &QTableWidget::customContextMenuRequested,
            this, [this](QPoint) {

                // qDebug() << "***** PLAYLIST 2 CONTEXT MENU REQUESTED";

                int rowCount = this->ui->playlist2Table->selectionModel()->selectedRows().count();
                if (rowCount < 1) {
                    return;  // if mouse clicked and nothing was selected (this should be impossible)
                }
                QString plural;
                if (rowCount == 1) {
                    plural = "item";
                } else {
                    plural = QString::number(rowCount) + " items";
                }

                QMenu *plMenu = new QMenu(this);
                plMenu->setProperty("theme", currentThemeString);

                // Move up/down/top/bottom in playlist
                if (!relPathInSlot[1].contains("/tracks/")) {
                    addPlaylistEditActions(plMenu, plural);  // #1792: Move/Remove items, with their shortcuts
                }

                if (rowCount == 1) {
                    // Reveal Audio File and Cuesheet in Finder
                    // #1797: use the selected row, NOT itemAt(q), which is nullptr when right-clicking an empty area
                    int theRow = this->ui->playlist2Table->selectionModel()->selectedRows().at(0).row();
                    plMenu->addSeparator();
                    QString fullPath = this->ui->playlist2Table->item(theRow, COLUMN_PATH)->text();
                    QString enclosingFolderName = QFileInfo(fullPath).absolutePath();
                    //                        qDebug() << "customContextMenu for playlist1Table" << fullPath << enclosingFolderName;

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

                    // if the current song has a cuesheet, offer to show it to the user -----
                    QString fullMP3Path = this->ui->playlist2Table->item(theRow, COLUMN_PATH)->text();
                    QString cuesheetPath;

                    SongSetting settings1;
                    if (songSettings.loadSettings(fullMP3Path, settings1)) {
                        cuesheetPath = settings1.getCuesheetName();
                    } else {
                        // qDebug() << "Tried to revealAttachedLyricsFile, but could not get settings for: " << currentMP3filenameWithPath;
                    }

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

                plMenu->popup(QCursor::pos());
                plMenu->exec();
            }
            );

    // -----
    ui->playlist3Table->setMainWindow(this);
    ui->playlist3Table->setItemDelegateForColumn(COLUMN_NUMBER, new PlaylistNumberDelegate(this)); // tip numbers (issue #1714)
    ui->playlist3Table->setItemDelegateForColumn(COLUMN_LEVELS, new PlaylistLevelsDelegate(this)); // current cuesheet level (issue #1803)
#ifndef DEBUG_LIGHT_MODE
    ui->playlist3Label->setStyleSheet("font-size: 11pt; background-color: #404040; color: #AAAAAA;");
#endif
    ui->playlist3Label->setText("<img src=\":/graphics/icons8-menu-64.png\" width=\"10\" height=\"9\">Jokers_2023.09.20");
    ui->playlist3Label->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->playlist3Label, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(customPlaylistMenuRequested(QPoint)));

    ui->playlist3Table->resizeColumnToContents(COLUMN_NUMBER); // number
    ui->playlist3Table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch); // title
    setPaletteLevelsColumnWidth(ui->playlist3Table, ui->playlist3Table->font()); // levels (Issue #1674)
    ui->playlist3Table->setColumnWidth(COLUMN_PITCH,20); // pitch
    ui->playlist3Table->setColumnWidth(COLUMN_TEMPO,45); // tempo
    ui->playlist3Table->setStyleSheet("::section { background-color: #393939; color: #A0A0A0; }");
    ui->playlist3Table->horizontalHeaderItem(0)->setTextAlignment( Qt::AlignCenter );
    ui->playlist3Table->horizontalHeaderItem(COLUMN_LEVELS)->setTextAlignment( Qt::AlignCenter );
    ui->playlist3Table->horizontalHeaderItem(COLUMN_PITCH)->setTextAlignment( Qt::AlignCenter );
    ui->playlist3Table->horizontalHeaderItem(COLUMN_TEMPO)->setTextAlignment( Qt::AlignCenter );
    ui->playlist3Table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->playlist3Table->verticalHeader()->setMaximumSectionSize(28);

    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_PATH, true); // hide fullpath
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_LOADED, true); // hide loaded
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_LEVELS, true); // levels column starts out hidden
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_PITCH, false); // hide pitch
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_TEMPO, false); // hide tempo

    // WARNING: THIS CODE IS ONLY FOR THE NUMBERS COLUMN OF PLAYLIST TABLES.
    //  THE NORMAL CONTEXT MENU IS IN PLAYLISTS.CPP SOURCE FILE.
    //
    // THIS IS THE CONTEXT MENU FOR THE WHOLE PLAYLIST3 TABLE (NOT INCLUDING THE TITLE FIELD) -------------
    ui->playlist3Table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->playlist3Table, &QTableWidget::customContextMenuRequested,
            this, [this](QPoint) {

                // qDebug() << "***** PLAYLIST 3 CONTEXT MENU REQUESTED";

                int rowCount = this->ui->playlist3Table->selectionModel()->selectedRows().count();
                if (rowCount < 1) {
                    return;  // if mouse clicked and nothing was selected (this should be impossible)
                }
                QString plural;
                if (rowCount == 1) {
                    plural = "item";
                } else {
                    plural = QString::number(rowCount) + " items";
                }

                QMenu *plMenu = new QMenu(this);
                plMenu->setProperty("theme", currentThemeString);

                // Move up/down/top/bottom in playlist
                if (!relPathInSlot[2].contains("/tracks/")) {
                    addPlaylistEditActions(plMenu, plural);  // #1792: Move/Remove items, with their shortcuts
                }

                if (rowCount == 1) {
                    // Reveal Audio File and Cuesheet in Finder
                    // #1797: use the selected row, NOT itemAt(q), which is nullptr when right-clicking an empty area
                    int theRow = this->ui->playlist3Table->selectionModel()->selectedRows().at(0).row();
                    plMenu->addSeparator();
                    QString fullPath = this->ui->playlist3Table->item(theRow, COLUMN_PATH)->text();
                    QString enclosingFolderName = QFileInfo(fullPath).absolutePath();
                    //                        qDebug() << "customContextMenu for playlist1Table" << fullPath << enclosingFolderName;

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
            // if the current song has a cuesheet, offer to show it to the user -----
            QString fullMP3Path = this->ui->playlist3Table->item(theRow, COLUMN_PATH)->text();
            QString cuesheetPath;

            SongSetting settings1;
            if (songSettings.loadSettings(fullMP3Path, settings1)) {
                cuesheetPath = settings1.getCuesheetName();
            } else {
                // qDebug() << "Tried to revealAttachedLyricsFile, but could not get settings for: " << currentMP3filenameWithPath;
            }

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

        plMenu->popup(QCursor::pos());
        plMenu->exec();
    }
            );

    ui->toggleShowPaletteTables->setVisible(false);
    ui->splitterMusicTabHorizontal->setCollapsible(1, false); // TEST TEST TEST

    clearSlot(0, false);   // false: don't delete the Untitled playlist autosaves, reloadPaletteSlots() needs them
    clearSlot(1, false);
    clearSlot(2, false);

    reloadPaletteSlots();  // reload all the palette slots, based on the last time we ran SquareDesk
    adjustFontSizes();      // and adjust their font sizes

    for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
        // Everything we just reloaded matches what's on disk, EXCEPT a restored Untitled playlist, which is
        //   still unnamed and unsaved, so it stays marked modified (issue #1688).
        auto [theTableWidget, theLabel] = getSlotWidgets(i);
        Q_UNUSED(theLabel)
        slotModified[i] = (relPathInSlot[i] == "" && theTableWidget->rowCount() > 0);
    }

    // remember what we had set last time the app ran -----
    QString numPaletteSlots = prefsManager.Getnumpaletteslots();
    if (numPaletteSlots == "0") {
        on_action0paletteSlots_triggered();
    } else if (numPaletteSlots == "1") {
        on_action1paletteSlots_triggered();
    } else if (numPaletteSlots == "2") {
        on_action2paletteSlots_triggered();
    } else {
        on_action3paletteSlots_triggered();
    }

}

// ====================================================
void MainWindow::initializeMusicSearch() {
    currentTreePath = "Tracks/";

    ui->search->setFocus();  // this should be the intial focus

    // TREEWIDGET:
    QList<QTreeWidgetItem *> trackItem = ui->treeWidget->findItems("Tracks", Qt::MatchExactly);
    doNotCallLoadMusicList = true;
    trackItem[0]->setSelected(true); // entire Tracks was already loaded by actionTags
    doNotCallLoadMusicList = false;

    // remember which treeWidget items the user expands/collapses, across rebuilds of the tree and
    //   across restarts (issue #1774).  updateTreeWidget() puts them back.
    const QStringList savedExpandedPaths = prefsManager.GettreeWidgetExpandedPaths().split("\n", Qt::SkipEmptyParts);
    treeWidgetExpandedPaths = QSet<QString>(savedExpandedPaths.begin(), savedExpandedPaths.end());
    connect(ui->treeWidget, &QTreeWidget::itemExpanded,  this, [this](QTreeWidgetItem *) { saveTreeWidgetExpandedPaths(); });
    connect(ui->treeWidget, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem *) { saveTreeWidgetExpandedPaths(); });

    // enable context menus for TreeWidget
    ui->treeWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->treeWidget, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(customTreeWidgetMenuRequested(QPoint)));

    // Initialize MyTreeWidget for drag and drop support
    ui->treeWidget->setMainWindow(this);
    ui->treeWidget->setMusicRootPath(musicRootPath);
    connect(ui->treeWidget, &MyTreeWidget::statusMessage, this, [this](const QString &message, int timeout) {
        ui->statusBar->showMessage(message, timeout);
    });

    // SEARCH BOX:
    updateSearchTooltip(); // includes the ?call examples iff that's turned on in Preferences (Issue #1598)

    // SEARCH -----------
    typeSearch = labelSearch = titleSearch = ""; // no filters at startup
    searchAllFields = true; // search is OR, not AND

}

// ====================================================
void MainWindow::initializeMusicSongTable() {
    doNotCallLoadMusicList = false;

    migrateSortOrderForPlaylistColumns();  // before the first loadMusicList() applies the saved order (issue #1799)

    longSongTableOperationCount = 0;  // initialize counter to zero (unblocked)
    startLongSongTableOperation("MainWindow");

    // The .ui declares only 8 columns for songTable, and they are Designer placeholders that
    //   don't even match the real indices (they read #/Type/Label/Title/Age/Pitch/Tempo, with
    //   Levels and Recent missing).  Every label is overwritten by setHorizontalHeaderLabels()
    //   anyway, so the only thing the .ui really contributes here is a column COUNT that is
    //   wrong, and until now kNumSongTableCols columns didn't exist until loadMusicList()
    //   called setColumnCount() much later.  Two things went wrong because of that:
    //
    //   - setColumnWidth() bounds-checks and silently does nothing, so the initial widths set
    //     below for the Apple Music columns were being discarded, and those columns came up at
    //     Qt's default width instead.
    //   - QHeaderView::setSectionResizeMode() does NOT bounds-check.  It asserts in a debug
    //     build and indexes its section list with -1 in a release one, so updateSongTableColumnView()
    //     was only safe by virtue of running after the first loadMusicList().
    //
    // Create the real columns up front instead.  loadMusicList() still calls setColumnCount()
    //   with the same value, which is then a no-op that leaves these widths alone (issue #1744).
    ui->songTable->setColumnCount(kNumSongTableCols);

    // Must happen before the setColumnHidden() below, and before anything else hides a column.
    //   QHeaderViewPrivate::hasAutoResizeSections() counts stretchLastSection, and
    //   setSectionHidden() only zeroes the section's width when that is false -- otherwise it
    //   defers to a relayout that then finds nothing to lay out, and the hidden column keeps its
    //   full width while painting nothing.  The .ui ships this as true.  See the longer comment
    //   in updateSongTableColumnView() (issue #1744).
    ui->songTable->horizontalHeader()->setStretchLastSection(false);

    // Establish these two up front rather than later, because MyTableWidget decides which column
    //   widths are worth persisting from the resize mode and the slack column -- and the first
    //   loadMusicList() restores widths before updateSongTableColumnView() has ever run.
    //   Without this, Audition and Title would both look like ordinary user-resizable columns at
    //   exactly the wrong moment (issue #1744).  Both are set again later; that is harmless.
    ui->songTable->horizontalHeader()->setSectionResizeMode(kNumberCol, QHeaderView::Fixed);
    ui->songTable->setSlackColumn(kTitleCol);

    connect(ui->songTable->horizontalHeader(), &QHeaderView::sortIndicatorChanged,
            ui->songTable, &MyTableWidget::onHeaderClicked);

    ui->songTable->setColumnWidth(kNumberCol,40);  // NOTE: This must remain a fixed width, due to a bug in Qt's tracking of its width.
    ui->songTable->setColumnWidth(kTypeCol,96);
    ui->songTable->setColumnWidth(kLabelCol,80);

    ui->songTable->setColumnWidth(kTitleCol,350);
    //  TODO: kTitleCol should be always expandable, so don't set width here

    ui->songTable->setColumnWidth(kLevelsCol, 60);
    ui->songTable->setColumnWidth(kRecentCol, 70);
    ui->songTable->setColumnWidth(kAgeCol, 60);
    ui->songTable->setColumnWidth(kPitchCol,60);
    ui->songTable->setColumnWidth(kTempoCol,60);

    ui->songTable->setColumnWidth(kAlbumCol, 140);
    ui->songTable->setColumnWidth(kAlbumArtistCol, 120);
    ui->songTable->setColumnWidth(kComposerCol, 120);
    ui->songTable->setColumnWidth(kCommentsCol, 140);
    ui->songTable->setColumnWidth(kYearCol, 50);
    ui->songTable->setColumnWidth(kDurationCol, 60);

    ui->songTable->setColumnWidth(kArtistCol, 140);
    ui->songTable->setColumnWidth(kRatingCol, 80);     // 5 stars
    ui->songTable->setColumnWidth(kDateAddedCol, 130); // e.g. "3/3/18, 1:39 PM"
    ui->songTable->setColumnWidth(kDateLastPlayedCol, 90);  // date only, e.g. "10/13/26"

    // kDateLastPlayedCol had to be appended (see songlistmodel.h), but it belongs beside Date
    //   Added.  Only the VISUAL order changes here; every kXxxCol stays a logical index, which is
    //   what the code and the saved sort order use (issue #1783).
    ui->songTable->horizontalHeader()->moveSection(
        ui->songTable->horizontalHeader()->visualIndex(kDateLastPlayedCol),
        ui->songTable->horizontalHeader()->visualIndex(kDateAddedCol) + 1);

    // Same again for Playlist and #, which belong just right of the Audition column, in that
    //   order (issue #1799).
    ui->songTable->setColumnWidth(kPlaylistNameCol, 160);
    ui->songTable->setColumnWidth(kItemNumberCol, 40);
    ui->songTable->horizontalHeader()->moveSection(
        ui->songTable->horizontalHeader()->visualIndex(kPlaylistNameCol),
        ui->songTable->horizontalHeader()->visualIndex(kNumberCol) + 1);
    ui->songTable->horizontalHeader()->moveSection(
        ui->songTable->horizontalHeader()->visualIndex(kItemNumberCol),
        ui->songTable->horizontalHeader()->visualIndex(kPlaylistNameCol) + 1);

    ui->songTable->setColumnHidden(kLevelsCol, true); // levels column starts out hidden, same as the playlist Levels column

    // The Audition column's header is a blank square in the top left corner.  It was sortable,
    //   which is worse than useless: every row has an audition button and the item behind it has
    //   no text, so sorting by it does nothing -- but onHeaderClicked() still pushes it into the
    //   sort FIFO, which holds only 4 entries, so a stray click there silently evicted one of the
    //   user's real sorts.  Take the space back for the column-visibility menu instead
    //   (issue #1740, item 2).
    ui->songTable->setColumnNotSortable(kNumberCol);
    ui->songTable->setCornerMenu(ui->menuColumns);

    zoomInOut(0);  // trigger reloading of all fonts, including horizontalHeader of songTable()

    findMusic(musicRootPath, true);  // get the filenames from the user's directories

    // At this point, the pathStack was populated by findMusic, so we can do the status message:
    vampStatus = -1;  // UNKNOWN
    vampStatus = testVamp();  // 0 = GOOD, otherwise positive integer error code
    // qDebug() << "testVamp:" << testVamp();

    // QString vampIndicator = (vampStatus == 0 ? QString(QChar(0x263a)) + " " : QString(QChar(0x26a0)) + " "); // smiley vs ! warning triangle
    QString vampIndicator = (vampStatus == 0 ? "" : QString(QChar(0x26a0))); // <nothing> vs ! warning triangle
    QString msg1 = QString("%1Songs found: %2")
                       .arg(vampIndicator, QString::number(pathStack->size()));
    ui->statusBar->showMessage(msg1);

    if (vampStatus != 0) {
        ui->statusBar->setToolTip(QString("Bar/Beat detection and Segmentation disabled: please report error ") + (QString::number(100 + vampStatus)));
    } else {
        ui->statusBar->setToolTip(""); // no problems, so no tooltip for you
    }

    doNotCallLoadMusicList = false; // We want it to load the songTable

    currentlyShowingPathStack = pathStack;  // IMPORTANT: the very first time, we must work with the pathStack (Tracks)
    ui->actionViewTags->setChecked(prefsManager.GetshowSongTags()); // this can invoke loadMusicList, so currentlyShowingPathStack must be set to pathStack by here
    on_actionViewTags_toggled(prefsManager.GetshowSongTags()); // NOTE: Calls loadMusicList() to load songs, but it will be shortcutted, because it was (probably) already called above

    updateSongTableColumnView(); // update the actual view of Age/Pitch/Tempo in the songTable view

    on_actionType_toggled(prefsManager.GetshowTypeColumn());
    on_actionLabel_toggled(prefsManager.GetshowLabelColumn());
    on_actionLevels_toggled(prefsManager.GetshowLevelsColumn());
    on_actionRecent_toggled(prefsManager.GetshowRecentColumn());
    on_actionAge_toggled(prefsManager.GetshowAgeColumn());
    on_actionPitch_toggled(prefsManager.GetshowPitchColumn());
    on_actionTempo_toggled(prefsManager.GetshowTempoColumn());

    on_actionAlbum_toggled(prefsManager.GetshowAlbumColumn());
    on_actionAlbumArtist_toggled(prefsManager.GetshowAlbumArtistColumn());
    on_actionComposer_toggled(prefsManager.GetshowComposerColumn());
    on_actionComments_toggled(prefsManager.GetshowCommentsColumn());
    on_actionYear_toggled(prefsManager.GetshowYearColumn());
    on_actionDuration_toggled(prefsManager.GetshowDurationColumn());

    on_actionArtist_toggled(prefsManager.GetshowArtistColumn());
    on_actionRating_toggled(prefsManager.GetshowRatingColumn());
    on_actionDateAdded_toggled(prefsManager.GetshowDateAddedColumn());
    on_actionDateLastPlayed_toggled(prefsManager.GetshowDateLastPlayedColumn());
    on_actionPlaylistName_toggled(prefsManager.GetshowPlaylistNameColumn());   // issue #1799
    on_actionItemNumber_toggled(prefsManager.GetshowItemNumberColumn());

    {
        // Now that the current_session_id is setup, we can load the call lists,
        //  and they will reflect the current session ID
#if defined(Q_OS_MAC)
        ui->tableWidgetCallList->setColumnWidth(kCallListOrderCol,67);
        ui->tableWidgetCallList->setColumnWidth(kCallListCheckedCol, 34);
        ui->tableWidgetCallList->setColumnWidth(kCallListTimingCol, 200);
#elif defined(Q_OS_LINUX)
        ui->tableWidgetCallList->setColumnWidth(kCallListOrderCol,40);
        ui->tableWidgetCallList->setColumnWidth(kCallListCheckedCol, 24);
        ui->tableWidgetCallList->setColumnWidth(kCallListTimingCol, 200);
#endif
        ui->tableWidgetCallList->verticalHeader()->setVisible(false);  // turn off row numbers (we already have the Teach order, which is #'s)

        // #define kCallListNameCol        2
        QHeaderView *headerView = ui->tableWidgetCallList->horizontalHeader();
        headerView->setSectionResizeMode(kCallListOrderCol, QHeaderView::Fixed);
        headerView->setSectionResizeMode(kCallListCheckedCol, QHeaderView::Fixed);
        headerView->setSectionResizeMode(kCallListNameCol, QHeaderView::Stretch);
        headerView->setSectionResizeMode(kCallListWhenCheckedCol, QHeaderView::ResizeToContents); // fit the dates (#1766)
        headerView->setSectionResizeMode(kCallListTimingCol, QHeaderView::Stretch);
        headerView->setStretchLastSection(true);

        // double-click a Completed date to change it, e.g. when calls are checked off after the fact (#1766)
        ui->tableWidgetCallList->setItemDelegateForColumn(kCallListWhenCheckedCol,
            new CallListDateDelegate(kCallListNameCol,
                                     [this](const QString &callName, const QDate &date) { return tableWidgetCallList_dateEdited(callName, date); },
                                     ui->tableWidgetCallList));
        if (QTableWidgetItem *completedHeader = ui->tableWidgetCallList->horizontalHeaderItem(kCallListWhenCheckedCol)) {
            completedHeader->setToolTip("Double-click a date to change it");
        }

        QString lastDanceProgram(prefsManager.MySettings.value("lastCallListDanceProgram").toString());
        loadDanceProgramList(lastDanceProgram);

        ui->tableWidgetCallList->resizeColumnToContents(kCallListNameCol);  // and force resizing of column width to match names
    }

    lastSongTableRowSelected = -1;  // meaning "no selection"

    if (ui->songTable->rowCount() >= 1) {
        // ui->songTable->selectRow(0); // select row 1 after initial load of the songTable (if there are rows)
        ui->search->setFocus();
    }

    // SONGTABLE:
    ui->songTable->setAutoScroll(true); // Ensure that selection is always visible

    QHeaderView *verticalHeader = ui->songTable->verticalHeader();
    verticalHeader->setSectionResizeMode(QHeaderView::ResizeToContents);

    ui->songTable->setAlternatingRowColors(true);

#ifndef DEBUG_LIGHT_MODE
    ui->songTable->setStyleSheet("::section { background-color: #393939; color: #A0A0A0; }");
#endif

//    splash->setProgress(45, "Adjusting the column layout...");

    ui->songTable->resizeColumnToContents(kNumberCol);  // and force resizing of column widths to match songs
    ui->songTable->resizeColumnToContents(kTypeCol);
    ui->songTable->resizeColumnToContents(kLabelCol);
    ui->songTable->resizeColumnToContents(kPitchCol);
    ui->songTable->resizeColumnToContents(kTempoCol);

    // AFTER the resizes above, which would otherwise overwrite them (issue #1744).
    ui->songTable->setColumnWidthsFromString(prefsManager.GetsongTableColumnWidths());

    ui->songTable->setMainWindow(this);

    stopLongSongTableOperation("MainWindow");

}
