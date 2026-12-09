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

// MainWindow construction: setting up the other tabs -- Cuesheet, SD, Taminations,
//   Dance Programs and Reference.

#include "globaldefines.h"

#include <QActionGroup>
#include <QButtonGroup>
#include <QMenu>
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"

using namespace std;

// ====================================================
// Other tabs initialization
void MainWindow::initializeCuesheetTab() {
    lastCuesheetSavePath = "";
    cuesheetEditorReactingToCursorMovement = false;
    cuesheetIsUnlockedForEditing = false;

    lyricsCopyIsAvailable = false;
    lyricsTabNumber = 1;
    lyricsForDifferentSong = false;
    cuesheetIsPeekedFromNextSong = false;
    cueSheetLoaded = false;
    cuesheetIsMagicCleaned = false;
    override_filename = "";
    override_cuesheet = "";

    loadedCuesheetNameWithPath = "";
    cuesheetDebugDialog = nullptr;

    // switchToLyricsOnPlay = false;
    switchToLyricsOnPlay = prefsManager.GetswitchToLyricsOnPlay();

    updateAppleMusicMenuItems(); // hide File > "Resync with Apple Music" if sync is off (issue #1740)

    ui->textBrowserCueSheet->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->textBrowserCueSheet, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(customLyricsMenuRequested(QPoint)));

    // LYRICS TAB ------------
    ui->pushButtonSetIntroTime->setEnabled(false);  // initially not singing call, buttons will be greyed out on Lyrics tab
    ui->pushButtonSetOutroTime->setEnabled(false);

    ui->startLoopButton->setEnabled(false);  // initially not singing call, buttons will be greyed out on Lyrics tab
    ui->endLoopButton->setEnabled(false);

    ui->dateTimeEditIntroTime->setEnabled(false);  // initially not singing call, buttons will be greyed out on Lyrics tab
    ui->dateTimeEditOutroTime->setEnabled(false);

    ui->startLoopTime->setEnabled(false);  // initially not singing call, buttons will be greyed out on Lyrics tab
    ui->endLoopTime->setEnabled(false);

    ui->pushButtonTestLoop->setHidden(false); // ALWAYS VISIBLE NOW
    ui->pushButtonTestLoop->setEnabled(false);

    //    ui->testLoopButton->setHidden(true);
    ui->testLoopButton->setEnabled(false);
    ui->loopToggleButton->setEnabled(false);

    lastCuesheetSavePath = prefsManager.MySettings.value("lastCuesheetSavePath").toString();

    maybeLoadCSSfileIntoTextBrowser(true);

    ui->textBrowserCueSheet->setFocusPolicy(Qt::NoFocus);  // lyrics editor can't get focus until unlocked

    lockForEditing();

    // 1-column vs 2-column cuesheet view buttons (#1650) ---------
    //   (icons are set per-theme in Themes.qss, these are the fallback if no QSS is active)
    cuesheetIsTwoColumnRendered = false;
    cuesheetTwoColumnCrossoverFrac = 0.5;
    cuesheetSectionsBeforeSplit = 0;
    cuesheetTotalSections = 0;
    ui->toolButtonCuesheet1Col->setIcon(QIcon(":/graphics/one_column.svg"));
    ui->toolButtonCuesheet2Col->setIcon(QIcon(":/graphics/two_column.svg"));

    QButtonGroup *columnModeGroup = new QButtonGroup(this);
    columnModeGroup->setExclusive(true);
    columnModeGroup->addButton(ui->toolButtonCuesheet1Col, 1);  // id = number of columns
    columnModeGroup->addButton(ui->toolButtonCuesheet2Col, 2);

    bool twoColumnMode = (prefsManager.GetcuesheetColumnMode() == "2");
    ui->toolButtonCuesheet1Col->setChecked(!twoColumnMode);
    ui->toolButtonCuesheet2Col->setChecked(twoColumnMode);

    connect(columnModeGroup, &QButtonGroup::idClicked,
            this, [this](int nColumns) { setCuesheetColumnMode(nColumns); });

    // per-cuesheet font size buttons (#1650, #1682) ---------
    //   (icons are set per-theme in Themes.qss, these are the fallback if no QSS is active)
    //   NOTE: cuesheetFontOffset/cuesheetAppliedZoom are initialized way up in initializeUI(),
    //     because usePersistentFontSize() applies the cuesheet zoom long before we get here.
    ui->toolButtonCuesheetFontBigger->setIcon(QIcon(":/graphics/font_increase.svg"));
    ui->toolButtonCuesheetFontSmaller->setIcon(QIcon(":/graphics/font_decrease.svg"));

    connect(ui->toolButtonCuesheetFontBigger,  &QToolButton::clicked,
            this, [this]() { adjustCuesheetFontOffset(2); });
    connect(ui->toolButtonCuesheetFontSmaller, &QToolButton::clicked,
            this, [this]() { adjustCuesheetFontOffset(-2); });

    // Magic Clean & Save button (#1789) ---------
    //   (icons are set per-theme in Themes.qss, this is the fallback if no QSS is active)
    //   on_pushButtonCueSheetMagicClean_clicked() does the work; updateMagicCleanButton() enables it
    //   It's an icon-only QPushButton (not a QToolButton), so that the layout gives it exactly the
    //   same height as the Clear Formatting push button next to it; eventFilter() keeps its width
    //   (and icon) in proportion to that height.
    ui->pushButtonCueSheetMagicClean->setIcon(QIcon(":/graphics/magic_clean.svg"));
    ui->pushButtonCueSheetMagicClean->installEventFilter(this);

    // per-cuesheet auto-scroll button (#1724) ---------
    //   (icons are set per-theme in Themes.qss, keyed on the autoScrollIcon dynamic property)
    //   NOTE: the button is checkable, but it is NOT a plain toggle -- it cycles three states,
    //     and its checked state reflects the EFFECTIVE auto-scroll, so it is always driven by
    //     updateAutoScrollButton() rather than by the click itself.
    ui->toolButtonCuesheetAutoScroll->setIcon(QIcon(":/graphics/cuesheet_autoscroll_inherit_on.svg"));

    connect(ui->toolButtonCuesheetAutoScroll, &QToolButton::clicked,
            this, [this]() { cycleCuesheetAutoScroll(); });

    // activated() is emitted only when the USER picks a cuesheet (never for setCurrentIndex()),
    //   which makes that cuesheet a real choice again, to be saved as the song's preferred
    //   cuesheet even if a ?call search had auto-selected it (Issue #1598).
    connect(ui->comboBoxCuesheetSelector, &QComboBox::activated,
            this, [this](int) { cuesheetSearchAutoSelectedCuesheet.clear(); });

    updateAutoScrollButton();

    connect(ui->textBrowserCueSheet, SIGNAL(copyAvailable(bool)),
            this, SLOT(LyricsCopyAvailable(bool)));

    ui->seekBarCuesheet->setFusionMode(true); // allow click-to-move-there
    updateSongTableColumnView();

    // set up Template menu ---------
    templateMenu = new QMenu(this);

    // find all template HTML files, and add to the menu
    QString templatesDir = musicRootPath + "/lyrics/templates";
    QString templatePattern = "*template*html";
    QDir currentDir(templatesDir);
    // const QString prefix = templatesDir + "/";
    for (const auto &match : currentDir.entryList(QStringList(templatePattern), QDir::Files | QDir::NoSymLinks)) {
        // qDebug() << "FOUND ONE: " << match;
        QString s = match;
        s.replace(".html", "");
        QAction *a = templateMenu->addAction(s, this, [this] { newFromTemplate(); });
        a->setProperty("name", s); // e.g. "lyrics.template"
    }

    ui->pushButtonNewFromTemplate->setMenu(templateMenu);

    ui->pushButtonEditLyrics->setVisible(false); // don't show this button until there are cuesheets available to edit
    ui->pushButtonNewFromTemplate->setVisible(false); // don't show this button until there is a song loaded

    // Initialize Cuesheet menu
    setupCuesheetMenu();

}


// ========
void MainWindow::rescanForSDDances() {
    QMenu *oldMenu = ui->actionDance->menu(); // get the current one

    // set up Dances menu, items are mutually exclusive
    sdActionGroupDances = new QActionGroup(this);  // Dances are mutually exclusive
    sdActionGroupDances->setExclusive(true);
    connect(sdActionGroupDances, SIGNAL(triggered(QAction*)), this, SLOT(sdActionTriggeredDances(QAction*)));

    QString parentFolder = musicRootPath + "/sd/dances";
    QStringList allDances;
    //    QStringList allDancesShortnames;
    QDirIterator directories(parentFolder, QDir::Dirs | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);

    while(directories.hasNext()){
        directories.next();
        QString thePath = directories.filePath();
        QString shortName = thePath.split('/').takeLast();
        allDances << shortName;
    }

    auto dances = allDances;

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);

    std::sort(dances.begin(), dances.end(), collator); // sort by natural alphanumeric order

    // qDebug() << "rescanForSDDances: " << dances;

    QMenu *dancesSubmenu = new QMenu("Load Dance"); // This is the NEW one
    QString lastDance = prefsManager.GetlastDance();
    QAction *matchAction = NULL;	// which item to be made selected
    int whichItem = 0;
    frameName = "";
    for (const auto& shortName : dances) {
        //        qDebug() << "shortName: " << shortName;
        QAction *actionOne = dancesSubmenu->addAction(shortName);
        actionOne->setActionGroup(sdActionGroupDances);
        actionOne->setCheckable(true);
        actionOne->setChecked(false);	// one will be checked below
        if (whichItem == 0 || lastDance == shortName) {
            frameName = shortName;
            matchAction = actionOne;
        }
        whichItem++;
    }
    if (matchAction != NULL) {
        sdActionTriggeredDances(matchAction); // call the init function for the last dance if found else the first one
        matchAction->setChecked(true);        // make it selected
    } // else there were not dances found at all (should be caught by test below)

    if (frameName == "") {
        // if ZERO dances found, make one
        sdLoadDance("SampleDance"); // TODO: is there a better name for this?
        // NOTE: if there was SOME frame (dance) found, then don't load it until later, when we make the menu
    }

    // ui->menuSequence->insertMenu(ui->actionDance, dancesSubmenu);
    // ui->actionDance->setVisible(false);  // TODO: This is a kludge, because it's just a placeholder, so I could stick the Dances item at the top

    ui->actionDance->setMenu(dancesSubmenu);
    if (oldMenu) {
        delete oldMenu; // clean up the old one
    }
}

// ====================================================
void MainWindow::initializeSDTab() {
    sd_animation_running = false;
    sdLastLine = -1;
    sdWasNotDrawingPicture = true;
    sdHasSubsidiaryCallContinuation = false;
    sdLastLineWasResolve = false;
    sdOutputtingAvailableCalls = false;
    sdLineEditSDInputLengthWhenAvailableCallsWasBuilt = -1;
    shortcutSDTabUndo = nullptr;
    shortcutSDTabRedo = nullptr;
    shortcutSDCurrentSequenceSelectAll = nullptr;
    shortcutSDCurrentSequenceCopy = nullptr;

    // SD ------
    readAbbreviations();

    // -----------------------------
    sdViewActionGroup = new QActionGroup(this);
    sdViewActionGroup->setExclusive(true);  // exclusivity is set up below here...
    connect(sdViewActionGroup, SIGNAL(triggered(QAction*)), this, SLOT(sdViewActionTriggered(QAction*)));

    sessionActionGroup = new QActionGroup(this);
    sessionActionGroup->setExclusive(true);

    sdActionGroup1 = new QActionGroup(this);  // checker styles
    sdActionGroup1->setExclusive(true);
    connect(sdActionGroup1, SIGNAL(triggered(QAction*)), this, SLOT(sdActionTriggered(QAction*)));

    sdActionGroupColors = new QActionGroup(this);  // checker styles: colors
    sdActionGroupColors->setExclusive(true);
    connect(sdActionGroupColors, SIGNAL(triggered(QAction*)), this, SLOT(sdActionTriggeredColors(QAction*)));

    sdActionGroupNumbers = new QActionGroup(this);  // checker styles: numbers
    sdActionGroupNumbers->setExclusive(true);
    connect(sdActionGroupNumbers, SIGNAL(triggered(QAction*)), this, SLOT(sdActionTriggeredNumbers(QAction*)));

    sdActionGroupGenders = new QActionGroup(this);  // checker styles: genders
    sdActionGroupGenders->setExclusive(true);
    connect(sdActionGroupGenders, SIGNAL(triggered(QAction*)), this, SLOT(sdActionTriggeredGenders(QAction*)));

    // let's look through the items in the SD menu (this method is less fragile now)
    QStringList ag1;
    ag1 << "Normal" << "Color only" << "Mental image" << "Sight" << "Random" << "Tam" << "Random Color only"; // OK to have one be prefix of another

    QStringList ag2;
    ag2 << "Sequence Designer" << "Dance Arranger";

    // ITERATE THRU MENU SETTING UP EXCLUSIVITY -------
    QString submenuName;
    for (const auto &action : ui->menuSequence->actions()) {
        if (action->isSeparator()) {  // top level separator
            //            qDebug() << "separator";
        } else if (action->menu()) {  // top level menu
            //            qDebug() << "item with submenu: " << action->text();
            submenuName = action->text();  // remember which submenu we're in
            // iterating just one level down
            for (const auto &action2 : action->menu()->actions()) {
                if (action2->isSeparator()) {  // one level down separator
                    //                    qDebug() << "     separator";
                } else if (action2->menu()) {  // one level down sub-menu
                    //                    qDebug() << "     item with second-level submenu: " << action2->text();
                } else {
                    //                    qDebug() << "     item: " << action2->text() << "in submenu: " << submenuName;  // one level down item
                    if (submenuName == "Colors") {
                        sdActionGroupColors->addAction(action2);
                    } else if (submenuName == "Labels") {
                        //                        qDebug() << "init labels into actionGroupNumbers " << action2;
                        sdActionGroupNumbers->addAction(action2);  // set up the mutual exclusivity
                        ui->actionNormal_3->setChecked(true); // KLUDGE: because sdViewActionTriggered happens before the actionGroupNumbers is set up, this does the init to "NUMBERS"
                    } else if (submenuName == "Genders") {
                        sdActionGroupGenders->addAction(action2);
                    }
                }
            }
        } else {
            if (ag1.contains(action->text()) ) {
                sdActionGroup1->addAction(action); // ag1 items are all mutually exclusive, and are all at top level
                // qDebug() << "ag1 item: " << action->text(); // top level item
            } else if (ag2.contains(action->text())) {
                sdViewActionGroup->addAction(action); // ag2 items are all mutually exclusive, and are all at top level
                //                qDebug() << "ag2 item: " << action->text(); // top level item
                //                if (action->text() == "Sequence Designer") {
                if (action->text() == "Dance Arranger") {
                    //                    qDebug() << "sdViewActionTriggered";
                    sdViewActionTriggered(action); // make sure this gets run at startup time
                }
            }
        }
    }
    // END ITERATION -------

    initialize_internal_sd_tab();

    currentSDVUILevel      = "Plus"; // one of sd's names: {basic, mainstream, plus, a1, a2, c1, c2, c3a} // DEPRECATED
    currentSDKeyboardLevel = "UNK"; // one of sd's names: {basic, mainstream, plus, a1, a2, c1, c2, c3a}

    startSDThread(get_current_sd_dance_program());

    on_actionShow_group_station_toggled(prefsManager.Getenablegroupstation());
    on_actionShow_order_sequence_toggled(prefsManager.Getenableordersequence());

    {
        // SD TAB VERTICAL SPLITTER IS PERSISTENT ---------
        QString sizesStr = prefsManager.GetSDTabVerticalSplitterPosition();
        // sizesStr = "";  // DEBUG ONLY
        // qDebug() << "Vertical sizes: " << sizesStr;
        QList<int> sizes;
        if (!sizesStr.isEmpty())
        {
            // override the current sizes with the previously saved sizes
            for (const QString &sizeStr : sizesStr.split(","))
            {
                sizes.append(sizeStr.toInt());
            }
        } else {
            sizes.append(300);
            sizes.append(140);
        }
        // NOTE: assumes two widgets
        if (sizes[0] == 0) {
            sizes[0] += 300;
            sizes[1] -= 300;  // please, oh Layout Manager, pay attention to the minheight of the checkers widget
            //   so that user is not confused when the checkers widget disappears by dragging upward
            //   and they don't notice the tiny little splitter handle.
        }
        if (sizes[1] == 0) {
            sizes[0] -= 300;
            sizes[1] += 300;  // please, oh Layout Manager, pay attention to the minheight of the menu options widget
            //   so that user is not confused when the menu options widget disappears by dragging downward
            //   and they don't notice the tiny little splitter handle.
        }
        // qDebug() << "    Vertical using: " << sizes;
        ui->splitterSDTabVertical->setSizes(sizes);
    }

    {
        // SD TAB HORIZONTAL SPLITTER IS PERSISTENT ---------
        QString sizesStr = prefsManager.GetSDTabHorizontalSplitterPosition();
        // sizesStr = "";  // DEBUG ONLY
        // qDebug() << "Horizontal sizes: " << sizesStr;
        QList<int> sizes;
        if (!sizesStr.isEmpty())
        {
            // override the current sizes with the previously saved sizes
            for (const QString &sizeStr : sizesStr.split(","))
            {
                sizes.append(sizeStr.toInt());
            }
        } else {
            sizes.append(400);
            sizes.append(440);
        }
        // NOTE: assumes two widgets
        if (sizes[0] == 0) {
            sizes[0] += 300;
            sizes[1] -= 300;  // please, oh Layout Manager, pay attention to the minwidth of the current sequence widget
            //   so that user is not confused when the current sequence widget disappears by dragging leftward
            //   and they don't notice the tiny little splitter handle.
        }
        if (sizes[1] == 0) {
            sizes[0] -= 300;
            sizes[1] += 300;  // please, oh Layout Manager, pay attention to the minwidth of the checkers widget
            //   so that user is not confused when the menu options widget disappears by dragging rightward
            //   and they don't notice the tiny little splitter handle.
        }
        // qDebug() << "    Horizontal using: " << sizes;
        ui->splitterSDTabHorizontal->setSizes(sizes);
    }

    sdSliderSidesAreSwapped = false;  // start out NOT swapped
    if (prefsManager.GetSwapSDTabInputAndAvailableCallsSides())
    {
        // if we SHOULD be swapped, swap them...
        sdSliderSidesAreSwapped = true;
        ui->splitterSDTabHorizontal->addWidget(ui->splitterSDTabHorizontal->widget(0));
    }

    on_actionSD_Output_triggered(); // initialize visibility of SD Output tab in SD tab
    on_actionShow_Frames_triggered(); // show or hide frames
    //    ui->actionSequence_Designer->setChecked(true);
    ui->actionDance_Arranger->setChecked(true);  // this sets the default view

    // hide both menu items for now
    ui->actionSequence_Designer->setVisible(false);
    ui->actionDance_Arranger->setVisible(false);

    connect(ui->boy1,  &QLineEdit::textChanged, this, &MainWindow::dancerNameChanged);
    connect(ui->girl1, &QLineEdit::textChanged, this, &MainWindow::dancerNameChanged);
    connect(ui->boy2,  &QLineEdit::textChanged, this, &MainWindow::dancerNameChanged);
    connect(ui->girl2, &QLineEdit::textChanged, this, &MainWindow::dancerNameChanged);
    connect(ui->boy3,  &QLineEdit::textChanged, this, &MainWindow::dancerNameChanged);
    connect(ui->girl3, &QLineEdit::textChanged, this, &MainWindow::dancerNameChanged);
    connect(ui->boy4,  &QLineEdit::textChanged, this, &MainWindow::dancerNameChanged);
    connect(ui->girl4, &QLineEdit::textChanged, this, &MainWindow::dancerNameChanged);

    ui->boy1->setStyleSheet(QString("QLineEdit {background-color: ") + COUPLE1COLOR.name() + "; color: #000000;}");
    ui->girl1->setStyleSheet(QString("QLineEdit {background-color: ") + COUPLE1COLOR.name() + "; color: #000000;}");
    ui->boy2->setStyleSheet(QString("QLineEdit {background-color: ") + COUPLE2COLOR.name() + "; color: #000000;}");
    ui->girl2->setStyleSheet(QString("QLineEdit {background-color: ") + COUPLE2COLOR.name() + "; color: #000000;}");
    ui->boy3->setStyleSheet(QString("QLineEdit {background-color: ") + COUPLE3COLOR.name() + "; color: #000000;}");
    ui->girl3->setStyleSheet(QString("QLineEdit {background-color: ") + COUPLE3COLOR.name() + "; color: #000000;}");
    ui->boy4->setStyleSheet(QString("QLineEdit {background-color: ") + COUPLE4COLOR.name() + "; color: #000000;}");
    ui->girl4->setStyleSheet(QString("QLineEdit {background-color: ") + COUPLE4COLOR.name() + "; color: #000000;}");

    // restore SD's Coloring, Numbering, and Gendering schemes from saved -------

    QString sdColorTheme = prefsManager.GetSDColoringScheme();
    QString sdNumberTheme = prefsManager.GetSDNumberingScheme();
    QString sdGenderTheme = prefsManager.GetSDGenderingScheme();

    if (sdColorTheme == "Normal") {
        ui->actionNormal_2->setChecked(true);
    } else if (sdColorTheme == "Mental Image") {
        ui->actionMental_Image->setChecked(true);
    } else if (sdColorTheme == "Sight") {
        ui->actionSight_2->setChecked(true);
    } else if (sdColorTheme == "Randomize") {
        ui->actionRandomize->setChecked(true);
    } else if (sdColorTheme == "Tam") {
        ui->actionTam->setChecked(true);
    } else {
        qDebug() << "unknown color theme: " << sdColorTheme;
    }

    setSDCoupleColoringScheme(sdColorTheme);

    if (sdNumberTheme == "None") {
        ui->actionInvisible->setChecked(true);
    } else if (sdNumberTheme == "Numbers") {
        ui->actionNormal_3->setChecked(true);
    } else if (sdNumberTheme == "Names") {
        ui->actionNames->setChecked(true);
    } else {
        qDebug() << "unknown numbering theme: " << sdNumberTheme;
    }

    setSDCoupleNumberingScheme(sdNumberTheme);

    if (sdGenderTheme == "Normal") {
        ui->actionNormal_4->setChecked(true);
    } else if (sdGenderTheme == "Arky (reversed)") {
        ui->actionArky_reversed->setChecked(true);
    } else if (sdGenderTheme == "Randomize") {
        ui->actionRandomize_3->setChecked(true);
    } else if (sdGenderTheme == "None (hex)") {
        ui->actionNone_hex->setChecked(true);
    } else {
        qDebug() << "unknown gendering theme: " << sdGenderTheme;
    }

    setSDCoupleGenderingScheme(sdGenderTheme);

    // restore SD level from saved
    QString sdLevel = prefsManager.GetSDLevel();
    //    qDebug() << "RESTORING SD LEVEL TO: " << sdLevel;
    if (sdLevel == "Mainstream") {
        ui->actionSDDanceProgramMainstream->setChecked(true);
    } else if (sdLevel == "Plus") {
        ui->actionSDDanceProgramPlus->setChecked(true);
    } else if (sdLevel == "A1") {
        ui->actionSDDanceProgramA1->setChecked(true);
    } else if (sdLevel == "A2") {
        ui->actionSDDanceProgramA2->setChecked(true);
    } else if (sdLevel == "C1") {
        ui->actionSDDanceProgramC1->setChecked(true);
    } else if (sdLevel == "C2") {
        ui->actionSDDanceProgramC2->setChecked(true);
    } else if (sdLevel == "C3a") {
        ui->actionSDDanceProgramC3A->setChecked(true);
    } else if (sdLevel == "C3") {
        ui->actionSDDanceProgramC3->setChecked(true);
    } else if (sdLevel == "C3x") {
        ui->actionSDDanceProgramC3x->setChecked(true);
    } else if (sdLevel == "C4") {
        ui->actionSDDanceProgramC4->setChecked(true);
    } else if (sdLevel == "C4x") {
        ui->actionSDDanceProgramC4x->setChecked(true);
    } else {
        qDebug() << "ERROR: Can't restore SD to level: " << sdLevel;
    }

    dance_level currentLevel = get_current_sd_dance_program(); // quick way to translate from string("Plus") to dance_level l_plus
    setCurrentSDDanceProgram(currentLevel);

    //    // INIT SD FRAMES ----------------
    //    frameName = "hoedown1";
    //    frameFiles   << "biggie"           << "easy"           << "medium"            << "hard";
    //    frameVisible << "sidebar"          << "central"        << "sidebar"           << "sidebar";
    //    frameCurSeq  << 1                  << 1                << 1                   << 1;          // These are persistent in /sd/.current.csv
    //    frameMaxSeq  << 1                  << 1                << 1                   << 1;          // These are updated at init time by scanning.


    //    QString pathToFrameFolder(musicRootPath + "/sd/frames/" + frameName);
    //    if (!QDir(pathToFrameFolder).exists()) {
    //        // if the frameName folder does not exist, make it.
    //        qDebug() << "frameName: " << frameName << "does not exist, so making it.";
    //        QDir().mkpath(pathToFrameFolder); // now the other file creators below should work
    //    }

    //    // TODO: Do these whenever a new frame is loaded...
    //    SDMakeFrameFilesIfNeeded(); // if there aren't any files in <frameName>, make some
    //    SDGetCurrentSeqs();   // get the frameCurSeq's for each of the frameFiles (this must be
    //    SDScanFramesForMax(); // update the framMaxSeq's with real numbers (MUST BE DONE AFTER GETCURRENTSEQS)
    //    SDReadSequencesUsed();  // update the local cache with the status that was persisted in this sequencesUsed.csv

    SDtestmode = false;
    //    refreshSDframes();

    // ------------------
    // When we start the app, these must be false, because we cannot be editing anything yet...
    newSequenceInProgress = editSequenceInProgress = false; // no sequence being edited right now

    // set up Dances menu, items are mutually exclusive
    rescanForSDDances(); // calls ultimately to sdLoadDance, which checks to see if something is being edited
    // ------------------

    // TODO: if any frameVisible = {central, sidebar} file is not found, disable all the edit buttons for now
    if (SDtestmode) {
        ui->pushButtonSDSave->setVisible(false);
        ui->actionSave_Sequence->setEnabled(false);
        ui->pushButtonSDUnlock->setVisible(false);
        ui->pushButtonSDNew->setVisible(false);
    }

    QMenu *saveSDMenu = new QMenu(this);

    // TODO: passing parameters in the SLOT portion?  THIS IS THE IDIOMATIC WAY TO DO IT **********
    //   from: https://stackoverflow.com/questions/5153157/passing-an-argument-to-a-slot

    // TODO: These strings must be dynamically created, based on current selections for F1-F7 frame files
    QMenu* submenuMove = saveSDMenu->addMenu("Move Sequence to");
    submenuMove->addAction(QString("F1 ") + frameFiles[0] + " ", QKeyCombination(Qt::ShiftModifier, Qt::Key_F1), this, [this]{ SDMoveCurrentSequenceToFrame(0); });
    submenuMove->addAction(QString("F2 ") + frameFiles[1] + " ", QKeyCombination(Qt::ShiftModifier, Qt::Key_F2), this, [this]{ SDMoveCurrentSequenceToFrame(1); });
    submenuMove->addAction(QString("F3 ") + frameFiles[2] + " ", QKeyCombination(Qt::ShiftModifier, Qt::Key_F3), this, [this]{ SDMoveCurrentSequenceToFrame(2); });
    submenuMove->addAction(QString("F4 ") + frameFiles[3] + " ", QKeyCombination(Qt::ShiftModifier, Qt::Key_F4), this, [this]{ SDMoveCurrentSequenceToFrame(3); });

    QMenu* submenuCopy = saveSDMenu->addMenu("Append Sequence to");
    submenuCopy->addAction(QString("F1 ") + frameFiles[0] + " ", QKeyCombination(Qt::AltModifier | Qt::ShiftModifier, Qt::Key_F1), this, [this]{ SDAppendCurrentSequenceToFrame(0); });
    submenuCopy->addAction(QString("F2 ") + frameFiles[1] + " ", QKeyCombination(Qt::AltModifier | Qt::ShiftModifier, Qt::Key_F2), this, [this]{ SDAppendCurrentSequenceToFrame(1); });
    submenuCopy->addAction(QString("F3 ") + frameFiles[2] + " ", QKeyCombination(Qt::AltModifier | Qt::ShiftModifier, Qt::Key_F3), this, [this]{ SDAppendCurrentSequenceToFrame(2); });
    submenuCopy->addAction(QString("F4 ") + frameFiles[3] + " ", QKeyCombination(Qt::AltModifier | Qt::ShiftModifier, Qt::Key_F4), this, [this]{ SDAppendCurrentSequenceToFrame(3); });

    for (const auto &action : submenuCopy->actions()){ // enable shortcuts for all Copy actions
        action->setShortcutVisibleInContextMenu(true);
    }
    for (const auto &action : submenuMove->actions()){ // enable shortcuts for all Move actions
        action->setShortcutVisibleInContextMenu(true);
    }

    ui->pushButtonSDMove->setMenu(saveSDMenu);
    ui->pushButtonSDMove->setVisible(false);

    SDExitEditMode(); // make sure buttons are visible/invisible

    selectFirstItemOnLoad = true; // TEST

    getMetadata();

    //    debugCSDSfile("plus"); // DEBUG DEBUG DEBUG THIS HELPS TO DEBUG IMPORT OF CSDS SEQUENCES TO SD FORMAT *********

    on_actionFormation_Thumbnails_triggered(); // make sure that the thumbnails are turned OFF, if Formation Thumbnails is not initially checked

    // also watch the abbrevs.txt file for changes, and reload the abbreviations if it changed
    abbrevsWatcher.addPath(musicRootPath + "/sd/abbrevs.txt");
    QObject::connect(&abbrevsWatcher, SIGNAL(fileChanged(QString)), this, SLOT(readAbbreviations()));

}

// ====================================================
void MainWindow::initializeTaminationsTab() {
    // embedded HTTP server for Taminations
    startTaminationsServer();
}

// ====================================================
void MainWindow::initializeDanceProgramsTab() {

}

// ====================================================
void MainWindow::initializeReferenceTab() {
    // Reference tab ---
    webViews.clear();

    initReftab();
}
