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
#include "playlist_constants.h"

#include <QAction>        // for the QActions customTreeWidgetMenuRequested() holds on to
#include <QActionGroup>
#include <QColorDialog>
#include <QCoreApplication>
#include <QEventLoop>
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
#include <QTreeWidgetItemIterator>  // updateTreeWidget() walks the tree to save/restore its state (issue #1774)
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
#include "mainwindow_internal.h"
#include "utility.h"
#include "perftimer.h"
#include "tablenumberitem.h"
#include "tablelabelitem.h"
#include "importdialog.h"
//#include "embeddedserver.h"
#include "exportdialog.h"
#include "songhistoryexportdialog.h"
#include "calllistcheckbox.h"
#include "sessioninfo.h"
#include "clubinfo.h"
#include "clubsuggester.h"
#include "suggestclubsdialog.h"
#include "clubsai.h"
// #include "songtitlelabel.h"
#include "tablewidgettimingitem.h"
#include "danceprograms.h"
#include "startupwizard.h"
#include "makeflashdrivewizard.h"
// #include "downloadmanager.h"
#include "songlistmodel.h"
#include "mytablewidget.h"

#include "svgWaveformSlider.h"
// #include "auditionbutton.h"
#include "songtempo.h"

#if defined(USE_QWEBENGINE)
#include "src/communicator.h"
#endif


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

// GLOBALS:

// These are declared in mainwindow_internal.h, for the other mainwindow_*.cpp files.

// M1 Silicon Mac only:
flexible_audio *cBass;  // also used by PreferencesDialog

// TAGS
QString title_tags_prefix("&nbsp;<span style=\"background-color:%1; color: %2;\"> ");
QString title_tags_suffix(" </span>");
QRegularExpression title_tags_remover("(\\&nbsp\\;)*\\<\\/?span( .*?)?>");

// TITLE COLORS
QRegularExpression spanPrefixRemover("<span style=\"color:.*\">(.*)</span>", QRegularExpression::InvertedGreedinessOption);
const char *kCharStarStringTracks = "Tracks";
// The other two top-level treeWidget items.  Each is matched against in several places in this
//   file -- building the tree, the selection handler, the context menu -- so they are spelled
//   out once here (issue #1751).
const char *kCharStarStringPlaylists = "Playlists";
const char *kCharStarStringAppleMusic = "Apple Music";

#include <QProxyStyle>

class MySliderClickToMoveStyle : public QProxyStyle
{
public:
//    using QProxyStyle::QProxyStyle;

    int styleHint(QStyle::StyleHint hint, const QStyleOption* option = nullptr, const QWidget* widget = nullptr, QStyleHintReturn* returnData = nullptr) const
    {
        if (hint == QStyle::SH_Slider_AbsoluteSetButtons) {
            return (Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
        }
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
};

void MainWindow::changeApplicationState(Qt::ApplicationState state)
{
    currentApplicationState = state;
    microphoneStatusUpdate();  // this will disable the mics, if not Active state

    if (state == Qt::ApplicationActive) {
        justWentActive = true;
    }
}

void MainWindow::focusChanged(QWidget *old1, QWidget *new1)
{
    Q_UNUSED(old1)
    Q_UNUSED(new1)
}

// ----------------------------------------------------------------------
MainWindow::~MainWindow()
{
    cBass->Pause(); // if we don't do this, LoudMax will be called and will try to touch the window which will be dead already, and BOOM
    cBass->Stop();  // if we don't do this, LoudMax will be called and will try to touch the window which will be dead already, and BOOM

    // Pause() and Stop() above are NOT sufficient on their own -- in fact Stop() makes things
    //   worse. Stopping arms the LoudMax meter drain (loudMaxDrainFramesRemaining), and that
    //   drain loop in PlayerThread::run() runs precisely when we are NOT actively playing, so
    //   Stop() hands the audio thread a reason to keep calling processBlock() on its way out.
    //   Meanwhile nothing was actually stopping that thread, so it went on calling into a
    //   LoudMax plugin that this destructor had already freed -- confirmed by AddressSanitizer
    //   as a heap-use-after-free at audiodecoder.cpp, in PlayerThread::run().
    //
    // So shut the playback thread down for good, right here, before anything it points at is
    //   destroyed. This also clears its raw LoudMax pointer, because the "!= nullptr" guards
    //   around the processBlock() calls test a stale pointer, not a null one. (Issue #1266)
    cBass->shutdownAudioThread();

    // clearing the database lock as soon as possible, so that we don't put up scary messages later,
    //   if SD couldn't be killed.
    QString currentMusicRootPath = prefsManager.GetmusicPath();
    clearLockFile(currentMusicRootPath); // release the lock that we took (other locks were thrown away)

    // kill all the vamp subprocesses
    if (vampFuture.isRunning()) {
        vampFuture.cancel();  // ASAP stop any more Vamp jobs from starting
        killAllVamps = true;  // tell the running Vamps to kill themselves
        sleep(5);  // give them a few seconds to go away
    }

    if (darkmode) {
        playlistSlotWatcherTimer->stop();
        playlistSlotWatcherTriggered(); // auto-save anything that hasn't been saved yet
    }

    SDSetCurrentSeqs(0);  // this doesn't take very long

    // bug workaround: https://bugreports.qt.io/browse/QTBUG-56448
    QColorDialog colorDlg(nullptr);
    colorDlg.setOption(QColorDialog::NoButtons);
    colorDlg.setCurrentColor(Qt::white);

    if (sdthread)
    {
        // Shut down the SD thread BEFORE 'delete ui', because the SD thread can
        // still emit signals into MainWindow slots that dereference ui (#1519).
        // ~SDThread does a cooperative shutdown (no terminate(), which is what
        // caused the "QWaitCondition: mutex destroy failure" messages, #1649).
        delete sdthread;
        sdthread = nullptr;
    }

    // MainWindow installs itself as an event filter, on itself (mainwindow_JUCE.cpp:423) and on
    //   ui->endLoopButton (mainwindow_init.cpp:754), and MainWindow::eventFilter()
    //   dereferences ui on every event it sees. Plenty of things below this line still deliver
    //   events to MainWindow -- 'delete sessionActionGroup' runs ~QActionGroup, which unparents
    //   each of its actions, and each unparenting sends a ChildRemoved event straight back here.
    //   So take the filter off first, and null ui out immediately after freeing it, so that
    //   anything still reaching eventFilter() sees a dead ui instead of reading freed memory.
    //   (Issue #1686)
    removeEventFilter(this);

    delete ui;
    ui = nullptr;  // checked by eventFilter(); MUST be set, not just left dangling

    delete sd_redo_stack;

    // Clean up debug dialog
    if (cuesheetDebugDialog) {
        delete cuesheetDebugDialog;
        cuesheetDebugDialog = nullptr;
    }
//    if (ps) {
//        ps->kill();
//    }

    if (prefsManager.GetenableAutoAirplaneMode()) {
        airplaneMode(false);
    }

    if (pathStack) {
        delete pathStack;
    }
    if (pathStackCuesheets) {
        delete pathStackCuesheets;
    }
    if (pathStackPlaylists) {
        delete pathStackPlaylists;
    }
    if (pathStackApplePlaylists) {
        delete pathStackApplePlaylists;
    }
    if (pathStackNewApplePlaylists) {
        delete pathStackNewApplePlaylists; // new Apple track info for playlists
    }

    delete stopIcon;
    delete playIcon;
    delete pauseIcon;

    if (fileWatcherTimer) {
        fileWatcherTimer->stop();
        delete fileWatcherTimer;
    }
    if (fileWatcherDisabledTimer) {
        fileWatcherDisabledTimer->stop();
        delete fileWatcherDisabledTimer;
    }
    if (playlistSlotWatcherTimer) {
        playlistSlotWatcherTimer->stop();
        delete playlistSlotWatcherTimer;
    }

    if (waveform) { delete waveform;
                    waveform = nullptr;
    }

    delete[] danceProgramActions;
    delete sessionActionGroup;
    delete sdActionGroupDanceProgram;
    delete cBass;

#ifdef USE_JUCE
    // Destroy the LoudMax plugin HERE, explicitly, now that the audio engine and its playback
    //   thread are definitively gone. Left to member destruction it would be freed after this
    //   whole destructor body, which made the safety of it depend on the order members happen
    //   to be declared in -- exactly the kind of implicit ordering that produced the
    //   use-after-free in the first place. (Issue #1266)
    loudMaxPlugin.reset();

    // JUCE -------
    // delete loudMaxWin;
    // delete paramThresh;
#endif
}


// --------------------------------1--------------------------------------

// blame https://stackoverflow.com/questions/4065378/qt-get-children-from-layout
bool isChildWidgetOfAnyLayout(QLayout *layout, QWidget *widget)
{
   if (layout == nullptr || widget == nullptr)
      return false;

   if (layout->indexOf(widget) >= 0)
      return true;

   for (const auto &o : layout->children())
   {
      if (isChildWidgetOfAnyLayout(dynamic_cast<QLayout*>(o),widget))
         return true;
   }

   return false;
}

void setVisibleWidgetsInLayout(QLayout *layout, bool visible)
{
   if (layout == nullptr)
      return;

   QWidget *pw = layout->parentWidget();
   if (pw == nullptr)
      return;

   for (const auto &w : pw->findChildren<QWidget*>())
   {
      if (isChildWidgetOfAnyLayout(layout,w))
          w->setVisible(visible);
   }
}

bool isVisibleWidgetsInLayout(QLayout *layout)
{
   if (layout == nullptr)
      return false;

   QWidget *pw = layout->parentWidget();
   if (pw == nullptr)
      return false;

   for (const auto &w : pw->findChildren<QWidget*>())
   {
      if (isChildWidgetOfAnyLayout(layout,w))
          return w->isVisible();
   }
   return false;
}

// --------------
// Issue #1558: Restore splitter sizes after window is shown and layout is fully calculated
// This ensures that with large fonts, the layout has been properly computed before
// we apply saved splitter sizes, avoiding minimum size constraint conflicts
void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event); // Call base class implementation first

    if (!splittersRestored) {
        splittersRestored = true;

        // Use singleShot to defer restoration until after the event loop processes the show event
        // and the layout is fully calculated (Issue #1558)
        QTimer::singleShot(0, [this]{
            // MUSIC TAB VERTICAL SPLITTER IS PERSISTENT ---------
            QString sizesStr = prefsManager.GetMusicTabVerticalSplitterPosition();
            //sizesStr = "";  // DEBUG ONLY
            // qDebug() << "prefsManager Vertical sizes: " << sizesStr;
            QList<int> sizes;
            if (!sizesStr.isEmpty())
            {
                // override the current sizes with the previously saved sizes
                for (const QString &sizeStr : sizesStr.split(","))
                {
                    sizes.append(sizeStr.toInt());
                }
            } else {
                sizes.append(1000);
                sizes.append(4000);
            }
            // qDebug() << "    Music Tab Vertical splitter using: " << sizes;
            ui->splitterMusicTabVertical->setSizes(sizes);

            // MUSIC TAB HORIZONTAL SPLITTER IS PERSISTENT ---------
            sizesStr = prefsManager.GetMusicTabHorizontalSplitterPosition();
            // sizesStr = "";  // DEBUG ONLY
            // qDebug() << "prefsManager Horizontal sizes: " << sizesStr;
            sizes.clear();
            if (!sizesStr.isEmpty())
            {
                // override the current sizes with the previously saved sizes
                for (const QString &sizeStr : sizesStr.split(","))
                {
                    sizes.append(sizeStr.toInt());
                }
            } else {
                sizes.append(1000);
                sizes.append(3000);
            }
            // qDebug() << "    Music Tab Horizontal splitter using: " << sizes;
            ui->splitterMusicTabHorizontal->setSizes(sizes);
        });
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // Work around bug: https://codereview.qt-project.org/#/c/125589/
    if (closeEventHappened) {
        event->accept();
        return;
    }

    // Flush any slot changes that the playlistSlotWatcherTimer hasn't gotten around to writing yet.
    // NOTE: we do NOT ask the user what to do about an unsaved 'Untitled playlist' anymore.  It gets
    //   autosaved here, and restored into the same slot at next app start, so there is nothing to lose
    //   and nothing to ask about.  If the user wants it gone they can clear the slot, and if they want
    //   it kept under a real name they can Save As... (issue #1688)
    for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
        if (slotModified[i]) {
            saveSlotNow(i);
        }
    }

    if (!maybeSaveCuesheet(3)) {
        //        qDebug() << "closeEvent ignored, because user cancelled.";
        event->ignore();
        return;
    }

    closeEventHappened = true;

    if (/* DISABLES CODE */ (true)) {
        on_actionAutostart_playback_triggered();  // write AUTOPLAY setting back
        event->accept();  // OK to close, if user said "OK" or "SAVE"
        saveCurrentSongSettings();

        // Guard against accessing UI widgets during early startup/shutdown
        if (ui && ui->splitterSDTabVertical && ui->splitterSDTabHorizontal &&
            ui->splitterMusicTabVertical && ui->splitterMusicTabHorizontal) {
            {
                // SAVE SD TAB VERTICAL SPLITTER SIZES ----------
                QList<int> sizes = ui->splitterSDTabVertical->sizes();
            QString sizeStr("");
            for (int s : sizes)
            {
                if (sizeStr.length())
                {
                    sizeStr += ",";
                }
                QString sstr(QString("%1").arg(s));
                sizeStr += sstr;
            }
            prefsManager.SetSDTabVerticalSplitterPosition(sizeStr);
        }        

        {
            // SAVE SD TAB HORIZONTAL SPLITTER SIZES ----------
            QList<int> sizes = ui->splitterSDTabHorizontal->sizes();
            QString sizeStr("");
            for (int s : sizes)
            {
                if (sizeStr.length())
                {
                    sizeStr += ",";
                }
                QString sstr(QString("%1").arg(s));
                sizeStr += sstr;
            }
            prefsManager.SetSDTabHorizontalSplitterPosition(sizeStr);
        }

        {
            // SAVE MUSIC TAB VERTICAL SPLITTER SIZES ----------
            QList<int> sizes = ui->splitterMusicTabVertical->sizes();
            QString sizeStr("");
            for (int s : sizes)
            {
                if (sizeStr.length())
                {
                    sizeStr += ",";
                }
                QString sstr(QString("%1").arg(s));
                sizeStr += sstr;
            }
            prefsManager.SetMusicTabVerticalSplitterPosition(sizeStr);
        }

        {
            // SAVE MUSIC TAB HORIZONTAL SPLITTER SIZES ----------
            QList<int> sizes = ui->splitterMusicTabHorizontal->sizes();
            QString sizeStr("");
            for (int s : sizes)
            {
                if (sizeStr.length())
                {
                    sizeStr += ",";
                }
                QString sstr(QString("%1").arg(s));
                sizeStr += sstr;
            }
            prefsManager.SetMusicTabHorizontalSplitterPosition(sizeStr);
        }
        }

        // as per http://doc.qt.io/qt-5.7/restoring-geometry.html
        prefsManager.MySettings.setValue("lastCuesheetSavePath", lastCuesheetSavePath);
        prefsManager.MySettings.setValue("geometry", saveGeometry());
        prefsManager.MySettings.setValue("windowState", saveState());

        // Tear the web views down HERE, by hand, while the event loop is still running and the
        //   QtWebEngine render/GPU processes are all still alive. (In the WKWebView build there
        //   are no such processes, but deleting the views here is harmless and keeps one path.)
        //
        // If they are left to the widget tree instead, ~QWebEngineView runs from
        //   QObjectPrivate::deleteChildren() inside ~MainWindow, long after the event loop has
        //   stopped and after QtWebEngine has shut its subprocesses down. Destroying a view then
        //   makes the compositor call ReleaseLayerTreeFrameSink(), which does a SYNCHRONOUS
        //   Finish() on the GPU command buffer -- a mojo round trip to a GPU process that no
        //   longer exists. The reply never arrives and the main thread blocks in mach_msg
        //   forever: a hang at quit, not a crash. (Issue #1686)
        //
        // deleteLater() would be wrong here: it would just defer the same destructor back out to
        //   the very shutdown phase we are trying to get away from. These have to go now.
        for (SDWebView *view : std::as_const(webViews)) {
            delete view;  // removes itself from its parent tab/layout on the way out
        }
        webViews.clear();

        QMainWindow::closeEvent(event);
    }
    else {
        event->ignore();  // do not close, if used said "CANCEL"
        closeEventHappened = false;
    }
}

// ------------------------------------------------------------------------------------------
void MainWindow::aboutBox()
{
    QMessageBox msgBox;
#if defined(Q_OS_MAC)
    // as of Qt6.5, links and rich text no longer work in QMessageBoxes
    msgBox.setText("<h2>SquareDesk, V" + QString(VERSIONSTRING) + QString(" (Qt") + QString(QT_VERSION_STR) + QString(")</h2>"));
    msgBox.setText(QString("<p><h2>SquareDesk, V") + QString(VERSIONSTRING) + QString(" (Qt") + QString(QT_VERSION_STR) + QString(")") + QString("</h2>") +
                   QString("<p>Visit our website at <a href=\"http://squaredesk.net\">squaredesk.net</a></p>") +
                   QString("Uses: ") +
                   QString("<a href=\"https://www.tamtwirlers.org/taminations\">Taminations</a>, ") +
                   QString("<a href=\"http://www.lynette.org/sd\">sd</a>, ") +
                   QString("<a href=\"https://github.com/yshurik/qpdfjs\">qpdfjs</a>, ") +
                   QString("<a href=\"https://juce.com\">JUCE</a>, ") +
                   QString("<a href=\"https://github.com/breakfastquay/minibpm\">miniBPM</a>, ") +
                   QString("<a href=\"https://vamp-plugins.org/plugin-doc/qm-vamp-plugins.html\">QM Vamp</a>, ") +
                   QString("<a href=\"https://icons8.com\">Icons8</a>, ") +
                   QString("<a href=\"https://www.kfrlib.com\">kfr</a>, and ") +
                   QString("<a href=\"https://www.surina.net/soundtouch/\">SoundTouch</a>.") +
                   QString("<p>Thanks to: <a href=\"http://all8.com\">all8.com</a>"));
#endif
    msgBox.setStandardButtons(QMessageBox::Ok);
    msgBox.setDefaultButton(QMessageBox::Ok);
    msgBox.exec();
}

void MainWindow::on_tabWidget_currentChanged(int index)
{
    // disable all dynamic menu items
    // ui->actionSave_Playlist_2->setEnabled(false);       // PLAYLIST > SAVE PLAYLIST
    // ui->actionSave_Playlist->setEnabled(false);         // PLAYLIST > SAVE PLAYLIST AS...
    // ui->actionPrint_Playlist->setEnabled(false);        // PLAYLIST > PRINT PLAYLIST...

    ui->actionSave_Cuesheet->setEnabled(false);         // CUESHEET > SAVE CUESHEET
    ui->actionSave_Cuesheet_As->setEnabled(false);      // CUESHEET > SAVE CUESHEET AS...
    ui->actionPrint_Cuesheet->setEnabled(false);        // CUESHEET > PRINT CUESHEET...

    ui->actionSave_Sequence->setEnabled(false);         // SD > SAVE SEQUENCE
    ui->actionSave_Sequence_As->setEnabled(false);      // SD > SAVE SEQUENCE TO FILE...
    ui->actionPrint_Sequence->setEnabled(false);        // SD > PRINT SEQUENCE...

    // clear shortcuts from all dynamic menu items (Print menu items don't get shortcuts, so don't bother with those)
    // ui->actionSave_Playlist_2->setShortcut(QKeySequence());     // PLAYLIST > SAVE PLAYLIST
    // ui->actionSave_Playlist->setShortcut(QKeySequence());       // PLAYLIST > SAVE PLAYLIST AS...

    ui->actionSave_Cuesheet->setShortcut(QKeySequence());       // CUESHEET > SAVE CUESHEET
    ui->actionSave_Cuesheet_As->setShortcut(QKeySequence());    // CUESHEET > SAVE CUESHEET AS...

    ui->actionSave_Sequence->setShortcut(QKeySequence());       // SD > SAVE SEQUENCE
    ui->actionSave_Sequence_As->setShortcut(QKeySequence());    // SD > SAVE SEQUENCE TO FILE...

    QString currentTabName = ui->tabWidget->tabText(index);

//    qDebug() << "on_tabWidget_currentChanged: " << index << currentTabName;

    if (currentTabName == "Music") {
        // MUSIC PLAYER TAB -------------
//        qDebug() << "linesInCurrentPlaylist: " << linesInCurrentPlaylist << playlistHasBeenModified;
        // ui->actionSave_Playlist_2->setEnabled(linesInCurrentPlaylist != 0);  // playlist can be saved if there are >0 lines (this is SAVE PLAYLIST)
        // ui->actionSave_Playlist_2->setShortcut(QKeyCombination(Qt::ControlModifier, Qt::Key_S));  // Cmd-S

        // ui->actionSave_Playlist->setEnabled(playlistHasBeenModified); // this is SAVE PLAYLIST AS
        // ui->actionSave_Playlist->setShortcut(QKeyCombination(Qt::ShiftModifier|Qt::ControlModifier, Qt::Key_S)); // SHIFT-Cmd-S

        // ui->actionPrint_Playlist->setEnabled(true);

        if (cBass->isPaused()) {
            ui->search->setFocus();
        }
    } else if (currentTabName == CUESHEET_TAB_NAME) {
        // CUESHEET TAB -----------
        ui->actionSave_Cuesheet->setEnabled(cuesheetIsUnlockedForEditing); // CUESHEET > SAVE CUESHEET
        ui->actionSave_Cuesheet->setShortcut(QKeyCombination(Qt::ControlModifier, Qt::Key_S));  // Cmd-S

        ui->actionSave_Cuesheet_As->setEnabled(hasLyrics);
        ui->actionSave_Cuesheet_As->setShortcut(QKeyCombination(Qt::ShiftModifier|Qt::ControlModifier, Qt::Key_S)); // SHIFT-Cmd-S

        ui->actionPrint_Cuesheet->setEnabled(hasLyrics);
    } else if (currentTabName == "SD") {
        // SD TAB ---------------
        ui->actionSave_Sequence->setEnabled(editSequenceInProgress);
        ui->actionSave_Sequence->setShortcut(QKeyCombination(Qt::ControlModifier, Qt::Key_S));  // Cmd-S

        ui->actionSave_Sequence_As->setEnabled(true);
        ui->actionSave_Sequence_As->setShortcut(QKeyCombination(Qt::ShiftModifier|Qt::ControlModifier, Qt::Key_S)); // SHIFT-Cmd-S

        ui->actionPrint_Sequence->setEnabled(true);

        ui->lineEditSDInput->setFocus();
    } else {
        // DANCE PROGRAMS, REFERENCE TABS --------
        // nothing, leave everything disabled
    }

    // and update the lower right hand status message
    microphoneStatusUpdate();
}

void MainWindow::airplaneMode(bool turnItOn) {
#if defined(Q_OS_MAC)
    char cmd[100];
    if (turnItOn) {
        snprintf(cmd, sizeof(cmd), "osascript -e 'do shell script \"networksetup -setairportpower en0 off\"'\n");
    } else {
        snprintf(cmd, sizeof(cmd), "osascript -e 'do shell script \"networksetup -setairportpower en0 on\"'\n");
    }
    system(cmd);
#else
    Q_UNUSED(turnItOn)
#endif
}


// --------------------------
QString MainWindow::logFilePath;  // static members must be explicitly instantiated if in class scope

void MainWindow::customMessageOutput(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    QHash<QtMsgType, QString> msgLevelHash({{QtDebugMsg, "Debug"}, {QtInfoMsg, "Info"}, {QtWarningMsg, "Warning"}, {QtCriticalMsg, "Critical"}, {QtFatalMsg, "Fatal"}});
//    QByteArray localMsg = msg.toLocal8Bit();

    // QString dateTime = QDateTime::currentDateTime().toTimeSpec(Qt::OffsetFromUTC).toString(Qt::ISODate);  // use ISO8601 UTC timestamps <-- deprecated soon
    QString dateTime = QDateTime::currentDateTime().toTimeZone(QTimeZone::UTC).toString(Qt::ISODate);  // use ISO8601 UTC timestamps
    QString logLevelName = msgLevelHash[type];
    QString txt = QString("%1 %2: %3 (%4)").arg(dateTime, logLevelName, msg, context.file);

    if (msg.contains("The provided value 'moz-chunked-arraybuffer' is not a valid enum value of type XMLHttpRequestResponseType")) {
//         This is a known warning that is spit out once per loaded PDF file.  It's just noise, so suppressing it from the debug.log file.
        return;
    }

    if (msg.contains("js:") ||
        txt.contains("minified/web/pdf.viewer.js") ||
        txt.contains("Warning: Populating font family aliases") ||
        txt.contains("Warning: Path override") ||
        txt.contains("Warning: #thumb_page_title")
        ) {
//         Suppressing lots of javascript noise from the debug.log file.
        return;
    }


    QFile outFile(logFilePath);
    outFile.open(QIODevice::WriteOnly | QIODevice::Append);
    QTextStream ts(&outFile);
    ts << txt << ENDL;
    outFile.close();

    if (type == QtFatalMsg) {
        abort();
    }
}

void MainWindow::customMessageOutputQt(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    Q_UNUSED(type)
    Q_UNUSED(context)
//    QHash<QtMsgType, QString> msgLevelHash({{QtDebugMsg, "Debug"}, {QtInfoMsg, "Info"}, {QtWarningMsg, "Warning"}, {QtCriticalMsg, "Critical"}, {QtFatalMsg, "Fatal"}});
//    QByteArray localMsg = msg.toLocal8Bit();

//    QString dateTime = QDateTime::currentDateTime().toTimeSpec(Qt::OffsetFromUTC).toString(Qt::ISODate);  // use ISO8601 UTC timestamps
//    QString logLevelName = msgLevelHash[type];
////    QString txt = QString("%1 %2: %3 (%4)").arg(dateTime, logLevelName, msg, context.file);
//    QString txt = QString("%1: %2").arg(logLevelName, msg);

    if (msg.contains("invalid nullptr parameter")) {
        // qDebug() << "FOUND IT.";
    }

    // suppress known warnings from QtCreator Application Output window
    if (msg.contains("The provided value 'moz-chunked-arraybuffer' is not a valid enum value of type XMLHttpRequestResponseType") ||
            msg.contains("js:") ||
//            txt.contains("Warning: #") ||
            msg.startsWith("#") ||
            msg.startsWith("skipping QEventPoint") ||
            msg.contains("Accessing QMediaDevices") ||
            msg.contains("GL Type: core_profile")
        ) {
        return;
    }

//    qDebug() << txt; // inside QtCreator, just log it to the console
    qDebug().noquote() << msg; // inside QtCreator, just log it to the console

}

void MainWindow::on_actionSquareDesk_Help_triggered()
{
    QString linkToQuickReference = "https://github.com/mpogue2/SquareDesk/wiki/SquareDesk-Quick-Reference-Manual";
    QDesktopServices::openUrl(QUrl(linkToQuickReference));
}

void MainWindow::on_actionSD_Help_triggered()
{
    QString musicDirPath = prefsManager.GetmusicPath();
    QString referenceDir = musicDirPath + "/reference";

    // ---------------
    // Find something that looks like the SD doc (we probably copied it there).
    // Each SD update installs a new numbered copy alongside the old ones, e.g.
    // 196.SD_V39.71.pdf and 197.SD_V39.84.pdf, so take the HIGHEST-numbered
    // one -- QDirIterator does not promise any particular order. (#1713)
    bool hasSDpdf = false;
    QString pathToSDdoc;
    int bestSDnum = -1;

    QDirIterator it(referenceDir);
    while(it.hasNext()) {
        it.next();
        QString s1 = it.fileName();
        // if 123.SD.pdf or SD.pdf, then do NOT copy one in as 195.SD.pdf
        static QRegularExpression re10("^([0-9]+)\\.SD_V[0-9]+\\.[0-9]+.pdf$"); // new hotness
        // static QRegularExpression re11("^[0-9]+\\.SD.pdf$"); // old
        // static QRegularExpression re12("^SD.pdf$");  // oldest
        QRegularExpressionMatch m10 = re10.match(s1);
        if (m10.hasMatch()) {
            int thisSDnum = m10.captured(1).toInt();
            if (thisSDnum > bestSDnum) {
                bestSDnum = thisSDnum;
                hasSDpdf = true;
                pathToSDdoc = QString("file://") + referenceDir + "/" + s1;
            }
        }
    }

    if (hasSDpdf) {
        // qDebug() << "FOUND SD DOC:" << pathToSDdoc;
        QDesktopServices::openUrl(QUrl(pathToSDdoc, QUrl::TolerantMode));
    }
}

void MainWindow::on_actionReport_a_Bug_triggered()
{
    QString pathToGithubSquaredeskIssues = "https://github.com/mpogue2/SquareDesk/issues";
    QDesktopServices::openUrl(QUrl(pathToGithubSquaredeskIssues, QUrl::TolerantMode));
}

