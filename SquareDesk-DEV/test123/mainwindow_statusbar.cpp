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

// MainWindow: the status bar, warning labels and the "now playing" label.

#include "globaldefines.h"
#include "playlist_constants.h"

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

using namespace std;



// ------------------------------------------------------------------------------------------

void MainWindow::on_warningLabelCuesheet_clicked() {
    // this one is clickable, too!
    on_warningLabel_clicked();
}

void MainWindow::on_warningLabel_clicked() {
    // this one is clickable, too!
    // on_warningLabel_clicked();
    // remember to implement this, used to be analogClock->clearPatter()
    ui->theSVGClock->resetPatter();
}

void MainWindow::microphoneStatusUpdate() {

    // CLUB (center): "[chosen] ECR" or "[chosen] All" for a choice from the Clubs menu, "[automatic] Jokers"
    //   during Jokers' event, and nothing for Other, the way Practice showed nothing (issues #1721, #1812)
    const int shownClub = clubForAges.effective();
    QString clubName = builtInClubName(shownClub);
    if (clubName.isEmpty() && songSettings.isDatabaseOpened()) {
        for (const auto &club : songSettings.getClubInfo()) {
            if (club.id == shownClub) {
                clubName = club.name;
            }
        }
    }
    if (clubForAges.chosen != kClubNone) {
        statusClubLabel->setText(statusIcon("club_chosen") + "&nbsp;" + clubName.toHtmlEscaped());
        statusClubLabel->setToolTip("Club chosen from the Clubs menu");
    } else if (shownClub != kClubOther && !clubName.isEmpty()) {
        statusClubLabel->setText(statusIcon("club_automatic") + "&nbsp;" + clubName.toHtmlEscaped());
        statusClubLabel->setToolTip("Club picked automatically from the schedule");
    } else {
        statusClubLabel->setText("");
        statusClubLabel->setToolTip("");
    }

    // SD (right, SD tab only): "[SD] Plus · Dance 3"
    int currentTabNumber = ui->tabWidget->currentIndex();           // what tab are we on?
    QString tabTitle = ui->tabWidget->tabText(currentTabNumber);    // what's its title?
    bool onSDTab = tabTitle.contains("SD");
    if (onSDTab) {
        QString sdStatus = currentSDKeyboardLevel.toHtmlEscaped();
        if (!frameName.isEmpty()) {
            sdStatus += " &middot; " + frameName.toHtmlEscaped();
        }
        statusSDLabel->setText(statusIcon("sd") + "&nbsp;" + sdStatus);
    }
    statusSDLabel->setVisible(onSDTab);
    statusSDDivider->setVisible(onSDTab);

    // AUDIO (right edge): "[speaker] MacBook Air Speakers"
    statusAudioLabel->setText(statusIcon("speaker") + "&nbsp;" + lastAudioDeviceName.toHtmlEscaped());
    // text colors come from Themes.qss ("QStatusBar QLabel"), so they follow the Light/Dark theme
}

// rich-text icon for the status bar (issue #1812), e.g. statusIcon("tempo") -> graphics/status_tempo(_white).svg
QString MainWindow::statusIcon(const QString &name) const {
    int px = ui->statusBar->fontMetrics().height();
    QString suffix = (currentThemeString == "Light" ? "" : "_white");  // light icons to match the Dark theme's #ccc text
    return QString("<img src=\":/graphics/status_%1%2.svg\" width=\"%3\" height=\"%3\" style=\"vertical-align: bottom;\">")  // bottom: keeps the text on the same baseline as plain messages
        .arg(name, suffix, QString::number(px));
}

void MainWindow::showTempoPitchStatus() {
    ui->statusBar->showMessage(statusIcon("tempo") + "&nbsp;" + ui->tempoLabel->text().toHtmlEscaped() +
                               "&nbsp;&nbsp;&nbsp;&nbsp;" +
                               statusIcon("pitch") + "&nbsp;" + ui->pitchLabel->text().toHtmlEscaped());
}

void MainWindow::refreshStatusBar() {
    microphoneStatusUpdate();
    if (ui->statusBar->currentMessage().contains("<img")) {
        showTempoPitchStatus(); // the only temporary message with icons
    }
}

// ----------------------------------------------------------------------
// sets the NowPlaying label, and color (based on whether it's a flashcall or not)
//   this is done many times, so factoring it out to here.
// flashcall defaults to false
void MainWindow::setNowPlayingLabelWithColor(QString s, bool flashcall) {
    if (flashcall != lastFlashcall) {
        // if what user sees is not what we want them to see...
        lastFlashcall = flashcall;
        if (flashcall) {
//            ui->title->setStyleSheet("QLabel { color : #D04040; font-style: italic; }");
#ifndef DEBUG_LIGHT_MODE
            ui->title->setStyleSheet("QLabel { color : red; font-style: italic; }"); // flashcall color
#else
            setProp(ui->title, "flashcall", true);
#endif
        } else {
#ifndef DEBUG_LIGHT_MODE
            ui->title->setStyleSheet("QLabel { color : #D9D9D9; font-style: normal; }"); // normal color
#else
            setProp(ui->title, "flashcall", false);
#endif
        }
    }
    if (ui->title->text() != s) {
//         // update ONLY if there is a change, to save CPU time in relayout
// #ifdef DARKMODE
        ui->title->setText(s);
        // qDebug() << "WTF:" << s;
// #endif
    }
}
