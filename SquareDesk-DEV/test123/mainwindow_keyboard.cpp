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

// MainWindow: keyboard shortcuts -- hotkey mappings, the global key event filter,
//   and the actions that keys and menu accelerators trigger.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QAction>        // for the QActions customTreeWidgetMenuRequested() holds on to
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#include "songlistmodel.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "mytablewidget.h"

using namespace std;



void MainWindow::SetKeyMappings(const QHash<QString, KeyAction *> &hotkeyMappings, QHash<QString, QVector<QShortcut* > > hotkeyShortcuts)
{
    QStringList hotkeys(hotkeyMappings.keys());
    QVector<KeyAction *> availableActions = KeyAction::availableActions();
    QHash<QString, int> keysSetPerAction;
    for (auto action : availableActions)
    {
        keysSetPerAction[action->name()] = -1;
        for (int keypress = 0; keypress < MAX_KEYPRESSES_PER_ACTION; ++keypress)
        {
            hotkeyShortcuts[action->name()][keypress]->setEnabled(false);
            hotkeyShortcuts[action->name()][keypress]->setKey(0);
        }
    }

    std::sort(hotkeys.begin(), hotkeys.end(), LongStringsFirstThenAlpha);

    for (const QString &hotkey : hotkeys)
    {
        auto mapping = hotkeyMappings.find(hotkey);
        QKeySequence keySequence(mapping.key());
        QString actionName(mapping.value()->name());
        int index = keysSetPerAction[actionName];

        if (index < 0 && keybindingActionToMenuAction.contains(mapping.value()->name()))
        {
            keybindingActionToMenuAction[actionName]->setShortcut(keySequence);
            keysSetPerAction[actionName] = 0;
            continue;
        }

        if (index < 0) index = 0;
        
        if (index < hotkeyShortcuts[actionName].length())
        {
            hotkeyShortcuts[actionName][index]->setKey(keySequence);
            hotkeyShortcuts[actionName][index]->setEnabled(true);
        }
        ++index;
        keysSetPerAction[actionName] = index;
        }
    }
    
// Returns all key sequences currently bound to a hotkey action (menu shortcut plus
//   Hotkeys-tab shortcuts), rendered as native text (e.g. "u", "⌘U"), shortest first.
QStringList MainWindow::hotkeySequencesForAction(const QString &actionName)
{
    QStringList keys;

    if (keybindingActionToMenuAction.contains(actionName)) {
        QAction *menuAction = keybindingActionToMenuAction[actionName];
        if (menuAction && !menuAction->shortcut().isEmpty()) {
            keys.append(menuAction->shortcut().toString(QKeySequence::NativeText));
        }
    }

    if (hotkeyShortcuts.contains(actionName)) {
        const QVector<QShortcut *> &shortcuts = hotkeyShortcuts[actionName];
        for (QShortcut *shortcut : shortcuts) {
            if (shortcut->isEnabled() && !shortcut->key().isEmpty()) {
                keys.append(shortcut->key().toString(QKeySequence::NativeText));
            }
        }
    }

    keys.removeDuplicates();
    std::sort(keys.begin(), keys.end(), [](const QString &a, const QString &b) {
        return (a.length() != b.length()) ? (a.length() < b.length()) : (a < b);
    });
    return keys;
}

// Rebuilds the tooltips that mention keyboard shortcuts, using the actual current
//   key bindings (issue #1644).  Called at startup and whenever the user changes
//   hotkeys in the Preferences dialog.
void MainWindow::updateHotkeyTooltips()
{
    // START LOOP: plain keys set Start; Shift-variant keys (e.g. "{") set Start AND End
    QStringList startKeys = hotkeySequencesForAction(keyActionName_StartLoop);
    QStringList plainStartKeys, shiftStartKeys;
    for (const QString &k : startKeys) {
        if (k.contains("Shift+") || k.contains(QChar(0x21e7)) || k == "{") {
            shiftStartKeys.append(k);
        } else {
            plainStartKeys.append(k);
        }
    }
    QString startTip("Sets start point of a loop (Patter) or Intro point (Singing Call)");
    QStringList startParts;
    if (!plainStartKeys.isEmpty()) {
        startParts.append("set Start " + plainStartKeys.join(","));
    }
    if (!shiftStartKeys.isEmpty()) {
        startParts.append("set Start and End: " + shiftStartKeys.join(","));
    }
    if (!startParts.isEmpty()) {
        startTip += "\n\nShortcuts: " + startParts.join(", ");
    }
    ui->startLoopButton->setToolTip(startTip);

    // END LOOP
    QStringList endKeys = hotkeySequencesForAction(keyActionName_EndLoop);
    QString endTip("Sets end point of a loop (Patter) or Outro point (Singing Call)");
    if (!endKeys.isEmpty()) {
        endTip += "\n\nShortcuts: set End " + endKeys.join(",");
    }
    ui->endLoopButton->setToolTip(endTip);

    // VOLUME
    QStringList volumeUpKeys   = hotkeySequencesForAction(keyActionName_VolumePlus);
    QStringList volumeDownKeys = hotkeySequencesForAction(keyActionName_VolumeMinus);
    QString volumeTip("Volume (in %)\nControls the loudness of this song.");
    QStringList volumeParts;
    if (!volumeUpKeys.isEmpty()) {
        volumeParts.append("volume up " + volumeUpKeys.join(","));
    }
    if (!volumeDownKeys.isEmpty()) {
        volumeParts.append("volume down " + volumeDownKeys.join(","));
    }
    if (!volumeParts.isEmpty()) {
        volumeTip += "\n\nShortcuts: " + volumeParts.join(", ");
    }
    ui->volumeSlider->setToolTip(volumeTip);

    // TEMPO
    QStringList tempoUpKeys   = hotkeySequencesForAction(keyActionName_TempoPlus);
    QStringList tempoDownKeys = hotkeySequencesForAction(keyActionName_TempoMinus);
    QString tempoTip("Tempo (in BPM)\nControls the tempo of this song (independent from Pitch).");
    QStringList tempoParts;
    if (!tempoUpKeys.isEmpty()) {
        tempoParts.append("faster " + tempoUpKeys.join(","));
    }
    if (!tempoDownKeys.isEmpty()) {
        tempoParts.append("slower " + tempoDownKeys.join(","));
    }
    if (!tempoParts.isEmpty()) {
        tempoTip += "\n\nShortcuts: " + tempoParts.join(", ");
    }
    ui->tempoSlider->setToolTip(tempoTip);

    // PITCH
    QStringList pitchUpKeys   = hotkeySequencesForAction(keyActionName_PitchPlus);
    QStringList pitchDownKeys = hotkeySequencesForAction(keyActionName_PitchMinus);
    QString pitchTip("Pitch (in semitones)\nControls the pitch of this song (relative to song's original pitch).");
    QStringList pitchParts;
    if (!pitchUpKeys.isEmpty()) {
        pitchParts.append("pitch up " + pitchUpKeys.join(","));
    }
    if (!pitchDownKeys.isEmpty()) {
        pitchParts.append("pitch down " + pitchDownKeys.join(","));
    }
    if (!pitchParts.isEmpty()) {
        pitchTip += "\n\nShortcuts: " + pitchParts.join(", ");
    }
    ui->pitchSlider->setToolTip(pitchTip);
}

bool MainWindow::someWebViewHasFocus() {
    bool hasFocus = false;
    QListIterator<SDWebView*> i(webViews);
    while (!hasFocus && i.hasNext()) {
        hasFocus = hasFocus || (i.next()->hasFocus());
    }
    return(hasFocus);
}

// eventFilter(): OPTION and SHIFT keys update the Lyrics button's alternate color preview.
//   Returns true, with the eventFilter() result in result, if the event is fully handled.
bool GlobalEventFilter::handleOptionAndShiftKeys(QObject *Object, QEvent *Event, bool &result)
{
    QKeyEvent *keyEvent = static_cast<QKeyEvent*>(Event);
    if (keyEvent->key() == Qt::Key_Alt || keyEvent->key() == Qt::Key_Shift) {
        if (keyEvent->key() == Qt::Key_Alt && keyEvent->isAutoRepeat()) {
            result = true;  // ignore ALT auto-repeats
            return true;
        }
        MainWindow *maybeMainWindow = dynamic_cast<MainWindow *>((dynamic_cast<QApplication *>(Object))->activeWindow());
        if (maybeMainWindow == nullptr) {
            result = QObject::eventFilter(Object,Event);
            return true;
        }
        if (keyEvent->key() == Qt::Key_Alt) {
            maybeMainWindow->optionCurrentlyPressed = (Event->type() == QEvent::KeyPress);
        }

        // while OPTION is held, the Lyrics button previews the alternate "lyrics2" highlight color;
        //   with SHIFT also held, it previews the "lyrics3" color (issue #1660)
        // NOTE: uses a dynamic property + rules in Themes.qss (NOT a widget-level stylesheet),
        //   so the button stays styled by the app-level theme and its geometry never changes
        Qt::KeyboardModifiers mods = QApplication::queryKeyboardModifiers();  // current hardware state
        QString altPreview = "0";
        if ((mods & Qt::AltModifier) && ui->pushButtonCueSheetEditLyrics->isEnabled()) {
            altPreview = (mods & Qt::ShiftModifier) ? "3" : "2";
        }
        if (ui->pushButtonCueSheetEditLyrics->property("altpreview").toString() != altPreview) {
            ui->pushButtonCueSheetEditLyrics->setProperty("altpreview", altPreview);
            ui->pushButtonCueSheetEditLyrics->style()->unpolish(ui->pushButtonCueSheetEditLyrics);
            ui->pushButtonCueSheetEditLyrics->style()->polish(ui->pushButtonCueSheetEditLyrics);
        }
    }
    return false;
}

// eventFilter(): key releases (OPTION or SLASH released stops audition playback)
bool GlobalEventFilter::handleKeyRelease(QObject *Object, QEvent *Event)
{
    QKeyEvent *KeyEvent = dynamic_cast<QKeyEvent *>(Event);
    int theKey = KeyEvent->key();

    MainWindow *maybeMainWindow = dynamic_cast<MainWindow *>((dynamic_cast<QApplication *>(Object))->activeWindow());
    if (maybeMainWindow == nullptr) {
        // if the PreferencesDialog is open, for example, do not dereference the NULL pointer (duh!).
        return QObject::eventFilter(Object,Event);
    }

    // if (KeyEvent->key() == Qt::Key_Alt) {
    //     maybeMainWindow->optionCurrentlyPressed = false;
    // }

    // Qt::ControlModifier == CMD on MacOS
    // Qt::AltModifier     == OPT on MacOS
    // Qt::ShiftModifier   == SHIFT on MacOS


    if (maybeMainWindow->auditionPlaying && (KeyEvent->modifiers() & Qt::AltModifier)) {
        maybeMainWindow->auditionPlaying = false;
        maybeMainWindow->auditionByKeyRelease(); // stop audition playback
        return true;
    }

    if (maybeMainWindow->auditionPlaying && theKey == Qt::Key_Slash) {
        maybeMainWindow->auditionPlaying = false;
        maybeMainWindow->auditionByKeyRelease(); // stop audition playback
        return true;
    }
    return QObject::eventFilter(Object,Event);
}

// eventFilter(): ENTER in a dancer name field moves to the next field in TAB order, in a ring
//   (Girl4 goes back to Boy1)
void GlobalEventFilter::moveFocusToNextDancerNameField()
{
    if (ui->boy1->hasFocus()) {
        ui->girl1->setFocus();
        ui->girl1->selectAll();
    } else if (ui->girl1->hasFocus()) {
        ui->boy2->setFocus();
        ui->boy2->selectAll();
    } else if (ui->boy2->hasFocus()) {
        ui->girl2->setFocus();
        ui->girl2->selectAll();
    } else if (ui->girl2->hasFocus()) {
        ui->boy3->setFocus();
        ui->boy3->selectAll();
    } else if (ui->boy3->hasFocus()) {
        ui->girl3->setFocus();
        ui->girl3->selectAll();
    } else if (ui->girl3->hasFocus()) {
        ui->boy4->setFocus();
        ui->boy4->selectAll();
    } else if (ui->boy4->hasFocus()) {
        ui->girl4->setFocus();
        ui->girl4->selectAll();
    } else if (ui->girl4->hasFocus()) {
        ui->boy1->setFocus();
        ui->boy1->selectAll();
    }
}

// eventFilter(): key presses on the SD tab
bool GlobalEventFilter::handleSDTabKeyPress(QObject *Object, QEvent *Event, MainWindow *maybeMainWindow)
{
    QKeyEvent *KeyEvent = dynamic_cast<QKeyEvent *>(Event);
    int theKey = KeyEvent->key();


    // TODO(#35): Move this stuff to handleSDFunctionKey()....
    if (ui->lineEditSDInput->hasFocus() && theKey == Qt::Key_Tab) {
        maybeMainWindow->do_sd_tab_completion();
        return true;
    } else if ((theKey >= Qt::Key_F1 && theKey <= Qt::Key_F12) ||
               (!ui->lineEditSDInput->hasFocus() &&
                !ui->sdCurrentSequenceTitle->hasFocus() &&
                !ui->boy1->hasFocus() &&
                !ui->boy2->hasFocus() &&
                !ui->boy3->hasFocus() &&
                !ui->boy4->hasFocus() &&
                !ui->girl1->hasFocus() &&
                !ui->girl2->hasFocus() &&
                !ui->girl3->hasFocus() &&
                !ui->girl4->hasFocus() &&
                (theKey == Qt::Key_G || theKey == Qt::Key_B))
               ) {
        // this has to come first.
        return (maybeMainWindow->handleSDFunctionKey(KeyEvent->keyCombination(), KeyEvent->text()));
    } else if (ui->tableWidgetCurrentSequence->hasFocus() && theKey == Qt::Key_Left) {
        // NOTE: for this to work, the LEFT ARROW must not be assigned to Move -15 sec in Hot Keys
        QKeyCombination combo1(KeyEvent->modifiers(), Qt::Key_F11); // LEFT --> F11, and SHIFT-LEFT --> SHIFT-F11, if on SD page
        return (maybeMainWindow->handleSDFunctionKey(combo1, QString("LEFT_ARROW")));
    } else if (ui->tableWidgetCurrentSequence->hasFocus() && theKey == Qt::Key_Right) {
        // NOTE: for this to work, the RIGHT ARROW must not be assigned to Move +15 sec in Hot Keys
        QKeyCombination combo2(KeyEvent->modifiers(), Qt::Key_F12); // RIGHT --> F12, and SHIFT-RIGHT --> SHIFT-F12, if on SD page
        return (maybeMainWindow->handleSDFunctionKey(combo2, QString("RIGHT_ARROW")));
    } else if (ui->tableWidgetCurrentSequence->hasFocus()) {
        // this has to be second.
        return QObject::eventFilter(Object,Event); // let the tableWidget handle UP/DOWN normally
    } else if (
               (ui->boy1->hasFocus() || ui->boy2->hasFocus() || ui->boy3->hasFocus() || ui->boy4->hasFocus() ||
               ui->girl1->hasFocus() || ui->girl2->hasFocus() || ui->girl3->hasFocus() || ui->girl4->hasFocus())
               ) {
        // Handles TAB from field to field.
        // Arrows won't work (they move from sequence to sequence)
        // TODO(#35): If ENTER is pressed, move to the next field in order.
        if (theKey == Qt::Key_Return) {
            // ENTER moves between fields in TAB order, in a ring (Girl4 goes back to Boy1)
            // Note: This is hard-coded, so TAB order and this code must be manually matched.
            moveFocusToNextDancerNameField();
            return(true);
        } else {
            // TAB moves between fields in TAB order
            return QObject::eventFilter(Object,Event); // let the lineEditWidget handle it normally
        }
    }
    return QObject::eventFilter(Object,Event);
}

// eventFilter(): true if no text field (or web view) wants this key, or it is one of the keys that the
//   text fields pass on (ESC, and RETURN/arrows/SPACE/PERIOD in some of them), so MainWindow handles it
bool GlobalEventFilter::keyGoesToMainWindow(int theKey, MainWindow *maybeMainWindow)
{
    return !(
           ui->search->hasFocus() ||
           (ui->textBrowserCueSheet->hasFocus() && ui->pushButtonEditLyrics->isChecked()) ||
           ui->dateTimeEditIntroTime->hasFocus() ||
           ui->dateTimeEditOutroTime->hasFocus() ||
           ui->startLoopTime->hasFocus() ||
           ui->endLoopTime->hasFocus() ||
           ui->lineEditSDInput->hasFocus() ||
#ifdef EXPERIMENTAL_CHOREOGRAPHY_MANAGEMENT
           ui->lineEditCountDownTimer->hasFocus() ||
           ui->lineEditChoreographySearch->hasFocus() ||
#endif // ifdef EXPERIMENTAL_CHOREOGRAPHY_MANAGEMENT
           maybeMainWindow->someWebViewHasFocus() ) ||           // safe now (won't crash, if there are no webviews!)

         ( (
            ui->search->hasFocus() ||

            ui->dateTimeEditIntroTime->hasFocus() ||
            ui->dateTimeEditOutroTime->hasFocus() ||
                 ui->startLoopTime->hasFocus() ||
                 ui->endLoopTime->hasFocus() ||
            ui->lineEditSDInput->hasFocus() || 
            ui->textBrowserCueSheet->hasFocus()) &&
            (theKey == Qt::Key_Escape
#if defined(Q_OS_MACOS)
             // on MAC OS X, backtick is equivalent to ESC (e.g. devices that have TouchBar)
             || theKey == Qt::Key_QuoteLeft
#endif
                                                      ) )  ||
              // OR, IF ONE OF THE SEARCH FIELDS HAS FOCUS, AND RETURN/UP/DOWN_ARROW IS PRESSED
         ( (
                 ui->search->hasFocus()
           ) &&
           (theKey == Qt::Key_Return || theKey == Qt::Key_Up || theKey == Qt::Key_Down || theKey == Qt::Key_Left || theKey == Qt::Key_Right)
         )
              // These next 3 help work around a problem where going to a different non-SDesk window and coming back
              //   puts the focus into a the Type field, where there was NO FOCUS before.  But, that field usually doesn't
              //   have any characters in it, so if the user types SPACE, the right thing happens, and it goes back to NO FOCUS.
              // I think this is a reasonable tradeoff right now.
              // OR, IF THE DARK TITLE SEARCH FIELD HAS FOCUS, AND IT HAS NO CHARACTERS OF TEXT YET, AND SPACE OR PERIOD IS PRESSED
              || (ui->search->hasFocus() && ui->search->text().length() == 0 && (theKey == Qt::Key_Space || theKey == Qt::Key_Period))

               // OR, IF THE LYRICS TAB SET INTRO FIELD HAS FOCUS, AND SPACE OR PERIOD IS PRESSED
               || (ui->dateTimeEditIntroTime->hasFocus() && (theKey == Qt::Key_Space || theKey == Qt::Key_Period))
               // OR, IF THE LYRICS TAB SET OUTRO FIELD HAS FOCUS, AND SPACE OR PERIOD IS PRESSED
               || (ui->dateTimeEditOutroTime->hasFocus() && (theKey == Qt::Key_Space || theKey == Qt::Key_Period))
               // OR, IF THE LYRICS TAB SET INTRO FIELD HAS FOCUS, AND SPACE OR PERIOD IS PRESSED
               || (ui->startLoopTime->hasFocus() && (theKey == Qt::Key_Space || theKey == Qt::Key_Period))
               // OR, IF THE LYRICS TAB SET OUTRO FIELD HAS FOCUS, AND SPACE OR PERIOD IS PRESSED
               || (ui->endLoopTime->hasFocus() && (theKey == Qt::Key_Space || theKey == Qt::Key_Period));
}

// eventFilter(): key presses
bool GlobalEventFilter::handleKeyPress(QObject *Object, QEvent *Event)
{
    QKeyEvent *KeyEvent = dynamic_cast<QKeyEvent *>(Event);
    int theKey = KeyEvent->key();


    MainWindow *maybeMainWindow = dynamic_cast<MainWindow *>((dynamic_cast<QApplication *>(Object))->activeWindow());
    if (maybeMainWindow == nullptr) {
        // if the PreferencesDialog is open, for example, do not dereference the NULL pointer (duh!).
        return QObject::eventFilter(Object,Event);
    }

    // if (KeyEvent->key() == Qt::Key_Alt) {
    //     maybeMainWindow->optionCurrentlyPressed = true;
    // }

    // special handling for OPT-Slash, which is AUDITION HIGHLIGHTED ITEM
    if (theKey == Qt::Key_Slash) {
        if (KeyEvent->isAutoRepeat()) {
            return true;  // ignore auto-repeated slashes
        } else if ((KeyEvent->modifiers() & Qt::AltModifier) && !(KeyEvent->modifiers() & Qt::ControlModifier)) {
            maybeMainWindow->auditionPlaying = true;
            maybeMainWindow->auditionByKeyPress(); // start audition playback
            return true;  // was exactly OPT-SLASH.
        }
        // else do regular processing with /, e.g. CMD-/, CMD-SHIFT-/, CMD-OPT-/
    }


    int cindex = ui->tabWidget->currentIndex();  // get index of tab, so we can see which it is
    bool tabIsCuesheet = (ui->tabWidget->tabText(cindex) == CUESHEET_TAB_NAME);
    bool tabIsSD = (ui->tabWidget->tabText(cindex) == "SD");
    bool tabIsTaminations = (ui->tabWidget->tabText(cindex) == "Taminations");
    bool tabIsDarkMode = (ui->tabWidget->tabText(cindex) == "Music");

    bool cmdC_KeyPressed = (KeyEvent->modifiers() & Qt::ControlModifier) && KeyEvent->key() == Qt::Key_C;


    // if any of these widgets has focus, let them process the key
    //  otherwise, we'll process the key
    // UNLESS it's one of the search/timer edit fields and the ESC key is pressed (we must still allow
    //   stopping of music when editing a text field).  Sorry, can't use the SPACE BAR
    //   when editing a search field, because " " is a valid character to search for.
    //   If you want to do this, hit ESC to get out of edit search field mode, then SPACE.

    if (tabIsSD) {
        return handleSDTabKeyPress(Object, Event, maybeMainWindow);
    } else if (tabIsTaminations) {
        if (!(KeyEvent->modifiers() & Qt::ControlModifier)) {
            // if it's NOT a CMD key, let it go through to Taminations
            return QObject::eventFilter(Object,Event); // let the lineEditWidget handle it normally
        }
    }    else if (tabIsCuesheet &&  // we're on the Lyrics editor tab
             cmdC_KeyPressed &&      // When CMD-C is pressed
             maybeMainWindow->lyricsCopyIsAvailable    // and the lyrics edit widget told us that copy was available
             ) {
        ui->textBrowserCueSheet->copy();  // Then let's do the copy to clipboard manually anyway, even though we might not have focus
        return true;
    }
    else if (tabIsDarkMode && (theKey == Qt::Key_F) && (KeyEvent->modifiers() & Qt::ControlModifier)) {
        // CMD-F moves focus to the dark search field, if we're on the DarkMode tab
        ui->search->setFocus();
        ui->search->setSelection(0, ui->search->text().length());  // select the whole thing when CMD-F is pressed
    }
    else if (KeyEvent->matches(QKeySequence::SelectAll) && maybeMainWindow->selectAllInFocusedTable()) {
        // #1795: CMD-A selects all rows of the focused song/palette table.  Must come before the
        //   handleKeypress() path below, which would otherwise swallow it.
        return true;
    }
    else if ((theKey == Qt::Key_Backspace || theKey == Qt::Key_Delete) &&
             (KeyEvent->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier &&
             maybeMainWindow->removeFromFocusedPlaylist()) {
        // #1792: DELETE removes the selected items from the focused palette table.  Must come before
        //   the handleKeypress() path below, which would otherwise swallow it.
        return true;
    }
    else if (keyGoesToMainWindow(theKey, maybeMainWindow)) {
        // call handleKeypress on the Applications's active window ONLY if this is a MainWindow
        // THEN HANDLE IT AS A SPECIAL KEY

        if ((KeyEvent->modifiers() & Qt::ControlModifier) && (KeyEvent->modifiers() & Qt::ShiftModifier)) {
            switch (theKey) {
                case Qt::Key_Up:        maybeMainWindow->PlaylistItemsMoveUp();           return true; break;
                case Qt::Key_Down:      maybeMainWindow->PlaylistItemsMoveDown();         return true; break;
                case Qt::Key_Left:      maybeMainWindow->PlaylistItemsToTop();            return true; break;
                case Qt::Key_Right:     maybeMainWindow->PlaylistItemsToBottom();         return true; break;
                case Qt::Key_Backspace: maybeMainWindow->PlaylistItemsRemove();           return true; break;
                case Qt::Key_1:         maybeMainWindow->addPlaylistItemsToBottom(0); return true; break; // THIS DOES NOT WORK YET except in certain contexts
                case Qt::Key_2:         maybeMainWindow->addPlaylistItemsToBottom(1); return true; break;
                case Qt::Key_3:         maybeMainWindow->addPlaylistItemsToBottom(2); return true; break;
                default: break;
            }
        }
        return (maybeMainWindow->handleKeypress(KeyEvent->key(), KeyEvent->text()));
    }
    return QObject::eventFilter(Object,Event);
}

// ------------------------------------------------------------------------
// http://www.codeprogress.com/cpp/libraries/qt/showQtExample.php?key=QApplicationInstallEventFilter&index=188
bool GlobalEventFilter::eventFilter(QObject *Object, QEvent *Event)
{
    // // OPTION key monitoring
    // MainWindow *maybeMainWindow = dynamic_cast<MainWindow *>((dynamic_cast<QApplication *>(Object))->activeWindow());

    // if (maybeMainWindow != nullptr) {
    //     if (Event->type() == QEvent::KeyPress || Event->type() == QEvent::KeyRelease) {
    //         QKeyEvent *keyEvent = static_cast<QKeyEvent*>(Event);
    //         if (keyEvent->key() == Qt::Key_Alt) {
    //             maybeMainWindow->optionCurrentlyPressed = (Event->type() == QEvent::KeyPress);
    //             // qDebug() << "optionCurrentlyPressed:" << maybeMainWindow->optionCurrentlyPressed;
    //         }
    //     }
    // }

    if (Event->type() == QEvent::KeyPress || Event->type() == QEvent::KeyRelease) {
        bool result;
        if (handleOptionAndShiftKeys(Object, Event, result)) {
            return result;
        }
    }

    if (Event->type() == QEvent::KeyRelease) {
        return handleKeyRelease(Object, Event);
    } else if (Event->type() == QEvent::KeyPress) {
        return handleKeyPress(Object, Event);
    }
    return QObject::eventFilter(Object,Event);
}

void MainWindow::actionTempoPlus()
{
    ui->tempoSlider->setValue(ui->tempoSlider->value() + 1);
    on_tempoSlider_valueChanged(ui->tempoSlider->value());
}

void MainWindow::actionTempoMinus()
{
    ui->tempoSlider->setValue(ui->tempoSlider->value() - 1);
    on_tempoSlider_valueChanged(ui->tempoSlider->value());
}

void MainWindow::actionFadeOutAndPause()
{
    cBass->FadeOutAndPause();
}

void MainWindow::actionNextTab()
{
    int currentTabNumber = ui->tabWidget->currentIndex();

    if (currentTabNumber == 0) {
        ui->tabWidget->setCurrentIndex(lyricsTabNumber);
    } else {
        ui->tabWidget->setCurrentIndex(0); // Dark Music tab (name: "Music")
    }
}

void MainWindow::actionSwitchToTab(const char *tabname)
{
    for (int tabnum = 0; tabnum < ui->tabWidget->count(); ++tabnum)
    {
        QString tabTitle = ui->tabWidget->tabText(tabnum);
        if (tabTitle.contains(tabname))
        {
            ui->tabWidget->setCurrentIndex(tabnum);
            return;
        }
    }
    qDebug() << "Could not find tab " << tabname;
}


void MainWindow::actionFilterSongsPatterSingersToggle()
{
    QList<QTreeWidgetItem *> items = ui->treeWidget->selectedItems();
    QString currentFilter(items.length() > 0 ? items[0]->text(0) : "");
    if (songTypeToggleList.length() > 1)
    {
        int nextToggle = 0;
        QTreeWidgetItem *trackItem = treeWidgetTrackItem();
        
        for (int i = 0; i < songTypeToggleList.length(); ++i)
        {
            QString s = songTypeToggleList[i];
            if (currentFilter.contains(s, Qt::CaseInsensitive))
            {
                nextToggle = i + 1;
            }
        }
        if (nextToggle >= songTypeToggleList.length()) {
            nextToggle = 0;
        }
        QString nextSearch = songTypeToggleList[nextToggle];
        for (int i = 0; i < trackItem->childCount(); ++i) {
            QTreeWidgetItem *item = trackItem->child(i);
            QString t = item->text(0);
            if (t.contains(nextSearch, Qt::CaseInsensitive)) {
                ui->treeWidget->setCurrentItem(item);
                break;
            }
        }
        
        return;
    }
    else
    {
        for (const QString &s : songTypeNamesForPatter)
        {
            if (0 == s.compare(currentFilter, Qt::CaseInsensitive))
            {
                actionFilterSongsToSingers();
                return;
            }
        }
    }
    actionFilterSongsToPatter();
}

QTreeWidgetItem * MainWindow::treeWidgetTrackItem() {
    QList<QTreeWidgetItem *> trackItems = ui->treeWidget->findItems(kCharStarStringTracks, Qt::MatchExactly);
    return trackItems[0];
}

void MainWindow::filterSongsToFirstItemInList(QStringList &list) {
    QTreeWidgetItem *trackItem = treeWidgetTrackItem();
    for (int i = 0; i < trackItem->childCount(); ++i) {
        QTreeWidgetItem *item = trackItem->child(i);
        QString t = item->text(0);
        for (int j = 0; j < list.length(); ++j) {
            QString s = list[j];
            if (t.contains(s, Qt::CaseInsensitive)) {
                ui->treeWidget->setCurrentItem(item);
                return;
            }
        }
    }
}

void MainWindow::actionFilterSongsToPatter()
{
    filterSongsToFirstItemInList(songTypeNamesForPatter);
}

void MainWindow::actionFilterSongsToSingers()
{
    filterSongsToFirstItemInList(songTypeNamesForSinging);
}

void MainWindow::actionToggleCuesheetAutoscroll()
{
    // cycle THIS cuesheet through: follow the Preferences default -> always -> never (#1724)
    cycleCuesheetAutoScroll();
}


// ----------------------------------------------------------------------
// #1795: CMD-A in the songTable or a palette table selects all of its rows.
//   Returns false if none of those tables has focus, so the key is processed normally.
bool MainWindow::selectAllInFocusedTable()
{
    if (ui->songTable->hasFocus()) {
        // Don't use QTableWidget::selectAll(), which also selects rows hidden by the search filter.
        //   Build the selection from runs of visible rows instead, and apply it in one call so
        //   there is only one selectionChanged signal, even for a large library.
        QItemSelection visibleRows;
        int rows = ui->songTable->rowCount();
        int lastCol = ui->songTable->columnCount() - 1;
        int runStart = -1;
        for (int row = 0; row <= rows; row++) {
            bool visible = (row < rows) && !ui->songTable->isRowHidden(row);
            if (visible && runStart < 0) {
                runStart = row;
            } else if (!visible && runStart >= 0) {
                visibleRows.select(ui->songTable->model()->index(runStart, 0),
                                   ui->songTable->model()->index(row - 1, lastCol));
                runStart = -1;
            }
        }
        ui->songTable->selectionModel()->select(visibleRows, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        return true;
    }

    for (MyTableWidget *table : {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table}) {
        if (table->hasFocus()) {
            table->selectAll();  // palette tables never hide rows
            return true;
        }
    }

    return false;
}

bool MainWindow::handleKeypress(int key, QString text)
{
    Q_UNUSED(text)
    QString tabTitle;

    if (inPreferencesDialog || !trapKeypresses || (prefDialog != nullptr)) {
        return false;
    }

    QTreeWidgetItem *trackItem = treeWidgetTrackItem();

    switch (key) {

        case Qt::Key_Escape:
#if defined(Q_OS_MACOS)
        // on MAC OS X, backtick is equivalent to ESC (e.g. devices that have TouchBar)
        case Qt::Key_QuoteLeft:
#endif
            // ESC is special:  it always gets you out of editing a search field or timer field, and it can
            //   also STOP the music (second press, worst case)

            oldFocusWidget = nullptr;  // indicates that we want NO FOCUS on restore
            if (QApplication::focusWidget() != nullptr) {
                QApplication::focusWidget()->clearFocus();  // clears the focus from ALL widgets
            }
            oldFocusWidget = nullptr;  // indicates that we want NO FOCUS on restore, yes both of these are needed.

            ui->textBrowserCueSheet->clearFocus();  // ESC should always get us out of editing lyrics/patter

            // clear the Search field, and set focus there
            ui->search->setText("");
            ui->search->setFocus();  // When Clear Search is clicked (or ESC ESC), set focus to the search field, so that UP/DOWN works

            // ESC also now clears out the selected filter in the TreeWidget
            ui->treeWidget->clearSelection(); // unselect all
            trackItem->setSelected(true); // and select just this one

            filterMusic();               // highlights first visible row (if there are any rows)

            // GET ME OUT OF HERE is now "Hit ESC".  (There is no "ESC ESC" sequence anymore...)
            //    and, CLEAR SEARCH is just ESC (or click on the Clear Search button).
            if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING) {
                on_playButton_clicked();  // we were playing, so PAUSE now.
            }

            cBass->StopAllSoundEffects();  // and, it also stops ALL sound effects
            break;

        case Qt::Key_PageDown:
            // only move the scrolled Lyrics area, if the Lyrics tab is currently showing, and lyrics are loaded
            //   or if Patter is currently showing and patter is loaded
            tabTitle = ui->tabWidget->tabText(ui->tabWidget->currentIndex());
            if (tabTitle == CUESHEET_TAB_NAME) {
                ui->textBrowserCueSheet->verticalScrollBar()->setValue(ui->textBrowserCueSheet->verticalScrollBar()->value() + 200);
            }
            break;

        case Qt::Key_PageUp:
            // only move the scrolled Lyrics area, if the Lyrics tab is currently showing, and lyrics are loaded
            //   or if Patter is currently showing and patter is loaded
            tabTitle = ui->tabWidget->tabText(ui->tabWidget->currentIndex());
            if (tabTitle == CUESHEET_TAB_NAME) {
                ui->textBrowserCueSheet->verticalScrollBar()->setValue(ui->textBrowserCueSheet->verticalScrollBar()->value() - 200);
            }
            break;

        case Qt::Key_Space:
            // SPECIAL CASE: do the "Play/Pause Song" (SPACE) action defined in keyactions.h
            KeyAction::actionByName("Play/Pause Song")->doAction(this);
            break;

        case Qt::Key_Period:
            // SPECIAL CASE: do the "Restart Song" (PERIOD) action defined in keyactions.h
            KeyAction::actionByName("Restart Song")->doAction(this);
            break;

        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (ui->search->hasFocus() || ui->songTable->hasFocus()) {
            // else if (ui->search->hasFocus() || (selectedSongRow() > 0)) {
                // also now allow pressing Return to load, if songTable or search field have focus
                int row = selectedSongRow();
                if (row < 0) {
                    // more than 1 row or no rows at all selected (BAD)
                    return true;
                }

                if (ui->songTable->isRowHidden(row)) {
                    // if the selected row isn't even visible on the screen, ENTER has no effect.
                    return true;
                }

                on_songTable_itemDoubleClicked(ui->songTable->item(row,1)); // note: alters focus

                //                lastWidget->setFocus(); // restore focus to widget that had it before
                ui->songTable->setFocus(); // THIS IS BETTER
            } else if (ui->playlist1Table->hasFocus() || ui->playlist2Table->hasFocus() || ui->playlist3Table->hasFocus()) {
                auto playlistTable = qobject_cast<QTableWidget*>(QApplication::focusWidget());
                if (playlistTable && playlistTable->selectedItems().count() > 0) {
                    handlePlaylistDoubleClick(playlistTable->selectedItems().at(0));
                }
            }
            break;

        case Qt::Key_Down:
        case Qt::Key_Up:
            if (ui->search->hasFocus() || ui->songTable->hasFocus()) {
                bool searchHasFocus = ui->search->hasFocus();
                if (key == Qt::Key_Up) {
                    int row = previousVisibleSongRow();
                    if (row < 0) {
                        // more than 1 row or no rows at all selected (BAD)
                        return true;
                    }
                    ui->songTable->selectRow(row); // select new row!
                } else {
                    int row = nextVisibleSongRow();
                    if (row < 0) {
                        // more than 1 row or no rows at all selected (BAD)
                        return true;
                    }
                    ui->songTable->selectRow(row); // select new row!
                }
                // now restore focus after selectRow()
                if (searchHasFocus) {
                    ui->search->setFocus();
                } else {
                    ui->songTable->setFocus();
                }

            } else if (ui->playlist1Table->hasFocus() || ui->playlist2Table->hasFocus() || ui->playlist3Table->hasFocus()) {
                if (key == Qt::Key_Up) {
                    ui->playlist1Table->moveSelectionUp();  // if this slot doesn't have anything selected, this call will be ignored.
                    ui->playlist2Table->moveSelectionUp();  // if this slot doesn't have anything selected, this call will be ignored.
                    ui->playlist3Table->moveSelectionUp();  // if this slot doesn't have anything selected, this call will be ignored.
                } else if (key == Qt::Key_Down){
                    ui->playlist1Table->moveSelectionDown();  // if this slot doesn't have anything selected, this call will be ignored.
                    ui->playlist2Table->moveSelectionDown();  // if this slot doesn't have anything selected, this call will be ignored.
                    ui->playlist3Table->moveSelectionDown();  // if this slot doesn't have anything selected, this call will be ignored.
                } else {
                    // nothing
                }
            }
            break;

    // Bluetooth Remote keys (mapped by Karabiner on Mac OS X to F18/19/20) -----------
    //    https://superuser.com/questions/554489/how-can-i-remap-a-play-button-keypress-from-a-bluetooth-headset-on-os-x
    //    https://pqrs.org/osx/karabiner/

    default:
        //        default:
        //            auto keyMapping = hotkeyMappings.find((Qt::Key)(key));
        //            if (keyMapping != hotkeyMappings.end())
        //            {
        //                keyMapping.value()->doAction(this);
        //            }
        break;
    }

    Info_Seekbar(true);
    return true;
}

// ------------------------------------------------------------------------
void MainWindow::on_actionSpeed_Up_triggered()
{
    ui->tempoSlider->setValue(ui->tempoSlider->value() + 1);
    on_tempoSlider_valueChanged(ui->tempoSlider->value());
}

void MainWindow::on_actionSlow_Down_triggered()
{
    ui->tempoSlider->setValue(ui->tempoSlider->value() - 1);
    on_tempoSlider_valueChanged(ui->tempoSlider->value());
}

// ------------------------------------------------------------------------
void MainWindow::on_actionSkip_Forward_triggered()
{
    cBass->StreamGetPosition();  // update the position
    // set the position to one second before the end, so that RIGHT ARROW works as expected
    cBass->StreamSetPosition(static_cast<int>(fmin(cBass->Current_Position + 10.0, cBass->FileLength-1.0)));
    Info_Seekbar(true);
}

void MainWindow::on_actionSkip_Backward_triggered()
{
    Info_Seekbar(true);
    cBass->StreamGetPosition();  // update the position
    cBass->StreamSetPosition(static_cast<int>(fmax(cBass->Current_Position - 10.0, 0.0)));
    Info_Seekbar(true);
}

// ------------------------------------------------------------------------
// Song markers (issue #38).  Positions are stored as fractions of the song length.
void MainWindow::actionToggleMarker()
{
    if (!songLoaded || cBass->FileLength <= 0.0) {
        return;
    }
    cBass->StreamGetPosition();
    const float pos = static_cast<float>(cBass->Current_Position / cBass->FileLength);
    const bool added = SongMarkers::toggle(songMarkers, pos);
    songSettings.setSongMarkers(currentMP3filenameWithPath, songMarkers);
    ui->seekBar->setMarkers(QList<double>(songMarkers.keyBegin(), songMarkers.keyEnd()));
    ui->statusBar->showMessage(added ? tr("Marker added") : tr("Marker removed"), 2000);
}

void MainWindow::actionJumpToMarker(bool forward)
{
    if (!songLoaded || cBass->FileLength <= 0.0) {
        return;
    }
    cBass->StreamGetPosition();
    const double length = cBass->FileLength;
    const float pos = static_cast<float>(cBass->Current_Position / length);
    // Going back: a marker passed less than a second ago is skipped, so that pressing the key
    //   twice goes back two markers (like the previous-track button of a CD player).
    const float gap = forward ? SongMarkers::kDefaultTolerance : static_cast<float>(1.0 / length);
    const float target = forward ? SongMarkers::next(songMarkers, pos, gap)
                                 : SongMarkers::previous(songMarkers, pos, gap);

    if (target >= 0.0f) {
        cBass->StreamSetPosition(target * length);
    } else if (!forward && cBass->Current_Position > 1.0) {
        cBass->StreamSetPosition(0.0); // before the first marker: to the start of the song first
    } else if (loadAdjacentSong(forward ? 1 : -1)) {
        return;
    }
    Info_Seekbar(true);
}

// Loads the song after (delta = +1) or before (delta = -1) the loaded song, among the visible rows
//   of the song table.  Returns false if there is no such song.
bool MainWindow::loadAdjacentSong(int delta)
{
    int row = -1;
    for (int r = 0; r < ui->songTable->rowCount(); ++r) {
        if (ui->songTable->item(r, kPathCol)->data(Qt::UserRole).toString() == currentMP3filenameWithPath) {
            row = r;
            break;
        }
    }
    if (row < 0) {
        return false;
    }
    for (int r = row + delta; r >= 0 && r < ui->songTable->rowCount(); r += delta) {
        if (!ui->songTable->isRowHidden(r)) {
            ui->songTable->selectRow(r);
            on_songTable_itemDoubleClicked(ui->songTable->item(r, kPathCol));
            return true;
        }
    }
    return false;
}

// ------------------------------------------------------------------------
void MainWindow::on_actionVolume_Up_triggered()
{
    ui->volumeSlider->setValue(ui->volumeSlider->value() + 5);
}

void MainWindow::on_actionVolume_Down_triggered()
{
    ui->volumeSlider->setValue(ui->volumeSlider->value() - 5);
}

// ------------------------------------------------------------------------
void MainWindow::on_actionPlay_triggered()
{
    on_playButton_clicked();
}

void MainWindow::on_actionStop_triggered()
{
    on_stopButton_clicked();
}

// ------------------------------------------------------------------------
void MainWindow::on_actionForce_Mono_Aahz_mode_triggered()
{
    on_monoButton_toggled(ui->actionForce_Mono_Aahz_mode->isChecked());
}

void MainWindow::on_actionPitch_Up_triggered()
{
    ui->pitchSlider->setValue(ui->pitchSlider->value() + 1);
}

void MainWindow::on_actionPitch_Down_triggered()
{
    ui->pitchSlider->setValue(ui->pitchSlider->value() - 1);
}

void MainWindow::AddHotkeyMappingsFromMenus(QHash<QString, KeyAction *> &hotkeyMappings)
{
    // Add the menu hotkeys back in.
    for (auto binding = keybindingActionToMenuAction.cbegin(); binding != keybindingActionToMenuAction.cend(); ++binding)
    {
        if (binding.value() && !hotkeyMappings.contains(binding.value()->shortcut().toString()))
        {
            hotkeyMappings[binding.value()->shortcut().toString()] =
                KeyAction::actionByName(binding.key());
        }
    }    
}

void MainWindow::AddHotkeyMappingsFromShortcuts(QHash<QString, KeyAction *> &hotkeyMappings)
{
    for (auto hotkey = hotkeyShortcuts.cbegin(); hotkey != hotkeyShortcuts.cend(); ++hotkey)
    {
        QVector<QShortcut *> shortcuts(hotkey.value());
        for (int keypress = 0; keypress < shortcuts.length(); ++keypress)
        {
            QShortcut *shortcut = shortcuts[keypress];
            if (shortcut->isEnabled())
            {
                hotkeyMappings[shortcut->key().toString()] = KeyAction::actionByName(hotkey.key());
            }
        }
    }
}
