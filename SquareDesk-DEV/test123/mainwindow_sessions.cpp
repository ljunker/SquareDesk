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

// MainWindow: sessions and clubs -- the current session, song ages and recent-ness,
//   and the Clubs menu (suggesting clubs, AI export/import of club rules).

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QAction>        // for the QActions customTreeWidgetMenuRequested() holds on to
#include <QDateTime>
#include <QStandardPaths>
#include <utility>
#include <QInputDialog>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "perftimer.h"
#include "clubinfo.h"
#include "clubsuggester.h"
#include "suggestclubsdialog.h"
#include "clubsai.h"
#include "songlistmodel.h"
#include "mytablewidget.h"
#include "songtitlelabel.h"

using namespace std;



void MainWindow::setCurrentSessionId(int id)
{
    songSettings.setCurrentSession(id);
}

// Age is in local calendar days (issue #1802): something played last night is Age 1 this
//   morning, even though less than 24 hours have elapsed.  The age rolls over at local midnight.
//   ageString (fractional elapsed days) is only the fallback when lastPlayed isn't known.
QString MainWindow::ageToIntString(QString ageString, const QDateTime &lastPlayed) {
    if (ageString == "") {
        return(QString(""));
    }
    int ageAsInt = (lastPlayed.isValid() ?
                        static_cast<int>(qMax(qint64(0), lastPlayed.toLocalTime().date().daysTo(QDate::currentDate()))) :
                        static_cast<int>(ageString.toFloat()));
    QString ageAsIntString(QString("%1").arg(ageAsInt, 3).trimmed());
    return(ageAsIntString);
}

QString MainWindow::ageToRecent(QString ageInDaysFloatString) {
    QDateTime now = QDateTime::currentDateTimeUtc();

    QString recentString = "";
    if (ageInDaysFloatString != "") {
        qint64 ageInSecs = static_cast<qint64>(60.0*60.0*24.0*ageInDaysFloatString.toDouble());
        bool newerThanFence = now.addSecs(-ageInSecs) > recentFenceDateTime;
        if (newerThanFence) {
            //            recentString = "🔺";  // this is a nice compromise between clearly visible and too annoying
            recentString = "*";  // this is a nice compromise between clearly visible and too annoying
        } // else it will be ""
    }
    return(recentString);
}

// SONGTABLEREFACTOR
void MainWindow::reloadSongAges()  // also reloads Recent columns entries
{
    PerfTimer t("reloadSongAges", __LINE__);
    t.start(__LINE__);

    QHash<QString,QString> ages;
    QHash<QString,QDateTime> lastPlayed;   // issue #1783
    songSettings.getSongAges(ages, &lastPlayed);   // for the club in the Clubs menu (issue #1721)

    // for (auto [key, value] : ages.asKeyValueRange()) {
    //     if (key.contains("Ireland")) {
    //     }
    // }

    MyTableWidget *thisTable;

    ui->songTable->setSortingEnabled(false);
    ui->songTable->hide();
    thisTable = ui->songTable;

    for (int i = 0; i < thisTable->rowCount(); i++) {
        QString origPath = thisTable->item(i,kPathCol)->data(Qt::UserRole).toString();
        QString path = songSettings.songKeyFor(origPath);   // songs.filename key (issue #1747)
        QHash<QString,QString>::const_iterator age = ages.constFind(path);

        QString theAgeString    = (age == ages.constEnd() ? "" : ageToIntString(age.value(), lastPlayed.value(path)));
        QString theRecentString = (age == ages.constEnd() ? "" : ageToRecent(age.value()));

        ui->songTable->item(i,kAgeCol)->setText(theAgeString);
        ui->songTable->item(i,kAgeCol)->setTextAlignment(Qt::AlignCenter);

        ui->songTable->item(i,kRecentCol)->setText(theRecentString);
        ui->songTable->item(i,kRecentCol)->setTextAlignment(Qt::AlignCenter);

        setDateLastPlayedCell(i, lastPlayed.value(path), ui->songTable->item(i,kAgeCol)->foreground());

        // ((SongTitleLabel *)(ui->songTable->cellWidget(i, kTitleCol)))->setSongUsed(theRecentString != ""); // rewrite the song's title to be strikethrough and/or green background
        QString thePath = ui->songTable->item(i, kPathCol)->data(Qt::UserRole).toString();
        if (theRecentString != "") {
            pathsOfCalledSongs.insert(thePath);
        } else {
            pathsOfCalledSongs.remove(thePath);
        }
    }

    ui->songTable->show();
    ui->songTable->setSortingEnabled(true);

    // now that we know what's strikethrough and what's not, update the palette slots, too
    for (MyTableWidget *table : {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table}) {
        for (int r = 0; r < table->rowCount(); r++) {
            QTableWidgetItem *pathItem = table->item(r, COLUMN_PATH);
            PaletteSongTitleLabel *title = dynamic_cast<PaletteSongTitleLabel *>(table->cellWidget(r, COLUMN_TITLE));
            if (pathItem != nullptr && title != nullptr) {
                title->setSongUsed(pathsOfCalledSongs.contains(pathItem->text()));
            }
        }
    }
}

// The clock shows the club event that is going on now as a ring (issue #39), if the user wants it.
void MainWindow::updateClockClubEvent()
{
    if (!prefsManager.GetshowClubEventOnClock()) {
        ui->theSVGClock->clearClubEvent();
        return;
    }

    QDateTime now = QDateTime::currentDateTime();
    QList<ClubInfo> clubs = songSettings.getClubInfo();
    int club = currentClubIndex(clubs, now);
    if (club < 0) {
        ui->theSVGClock->clearClubEvent();
        return;
    }

    // The occurrence that contains now: one from today, or one from yesterday past midnight.
    int nowMinutes = now.time().hour() * 60 + now.time().minute();
    const QList<ClubOccurrence> occurrences =
        clubOccurrencesBetween(clubs[club].rules, now.date().addDays(-1), now.date());
    for (const ClubOccurrence &o : occurrences) {
        bool pastMidnight = o.end_minutes < o.start_minutes;
        bool contains = (o.date == now.date())
                            ? (nowMinutes >= o.start_minutes && (pastMidnight || nowMinutes <= o.end_minutes))
                            : (pastMidnight && nowMinutes <= o.end_minutes);
        if (contains) {
            ui->theSVGClock->setClubEvent(QTime(o.start_minutes / 60, o.start_minutes % 60),
                                          QTime(o.end_minutes / 60, o.end_minutes % 60),
                                          QColor(clubs[club].color));
            return;
        }
    }
    ui->theSVGClock->clearClubEvent();
}

void MainWindow::setCurrentSessionIdReloadSongAges(int id)
{
    setCurrentSessionId(id);
    lastSessionID = id;
    reloadSongAges();
    on_comboBoxCallListProgram_currentIndexChanged(ui->comboBoxCallListProgram->currentIndex()); // this tab is gone now
    microphoneStatusUpdate();   // the "Session: ..." in the status bar, now rather than at the next unrelated update
}

void MainWindow::setCurrentSessionIdReloadSongAgesCheckMenu(int id)
{
    setCurrentSessionIdReloadSongAges(id);
}

// The Clubs menu (issue #1721): Automatic, or a club to show Age and Recent for, or Other or All.
//   Only the view changes: a play still counts for whichever club's event was on when it happened.
void MainWindow::populateMenuSessionOptions()
{
    QList<QAction *> oldActions(sessionActionGroup->actions());
    for (auto action : oldActions)
    {
        sessionActionGroup->removeAction(action);
        ui->menuSession->removeAction(action);
    }

    QList<QAction *> menuActions(ui->menuSession->actions());
    QAction *topSeparator = menuActions[0];

    auto addChoice = [this, topSeparator](const QString &text, int clubID, bool checked) {
        QAction *action = new QAction(text, this);
        action->setCheckable(true);
        action->setChecked(checked);
        ui->menuSession->insertAction(topSeparator, action);
        connect(action, &QAction::triggered, this, [this, clubID]() { chooseClubForAges(clubID); });
        sessionActionGroup->addAction(action);
    };
    auto addSeparator = [this, topSeparator]() {
        QAction *separator = new QAction(this);
        separator->setSeparator(true);
        ui->menuSession->insertAction(topSeparator, separator);
        sessionActionGroup->addAction(separator);   // so that it's removed with the rest, next time
    };

    QList<ClubInfo> clubs(songSettings.getClubInfo());
    QString now = builtInClubName(kClubOther);
    for (const auto &club : std::as_const(clubs)) {
        if (club.id == clubForAges.automatic) {
            now = club.name;
        }
    }
    addChoice(QString("Automatic (now: %1)").arg(now), kClubNone, clubForAges.chosen == kClubNone);
    addSeparator();
    for (const auto &club : std::as_const(clubs)) {
        addChoice(club.name, club.id, club.id == clubForAges.chosen);
    }
    addSeparator();
    addChoice(builtInClubName(kClubOther), kClubOther, clubForAges.chosen == kClubOther);
    addChoice(builtInClubName(kClubAll), kClubAll, clubForAges.chosen == kClubAll);
}

// After the clubs or their schedules were saved (Preferences > Clubs, or Suggest Clubs).  The
//   sessions for new clubs are added here, since plays and taught-on dates are still recorded by
//   session (issue #1721).
void MainWindow::clubsChanged()
{
    songSettings.ensureSessionsForClubs();
    int clubID;
    int currentSessionID = songSettings.currentSessionIDByClubs(QDateTime::currentDateTime(), &clubID);
    clubForAges.setAutomatic(clubID);
    bool chosenStillExists = (clubForAges.chosen == kClubOther || clubForAges.chosen == kClubAll);   // a choice from the Clubs menu stays, unless that club was removed
    for (const auto &club : songSettings.getClubInfo()) {
        chosenStillExists = chosenStillExists || (club.id == clubForAges.chosen);
    }
    if (!chosenStillExists) {
        clubForAges.choose(kClubNone);
    }
    applyClubForAges();                    // Age and Recent come from this club's events (or Other)
    setCurrentSessionIdReloadSongAgesCheckMenu(currentSessionID);   // also sets lastSessionID
    populateMenuSessionOptions();
}

// Clubs > Suggest Clubs from Play History... (issue #1814): clubs worked out from when songs were
//   played, which the user reviews before anything is saved
void MainWindow::on_actionSuggest_Clubs_from_Play_History_triggered()
{
    const QDate today = QDate::currentDate();
    const QList<ClubInfo> clubs = songSettings.getClubInfo();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QList<ClubSuggestion> suggestions = suggestClubs(songSettings.getPlayTimesUtc(), today);
    matchExistingClubs(suggestions, clubs, today);
    QApplication::restoreOverrideCursor();

    if (suggestions.isEmpty()) {
        QMessageBox::information(this, "Suggest Clubs",
                                 "SquareDesk didn't find any regular events in your play history yet.\n\n"
                                 "It looks for songs played on the same day of the week, at about the same time,"
                                 " for an hour or more.  Try again after your clubs have met a few more times.");
        return;
    }

    reviewClubSuggestions(suggestions, clubs, today, "Suggest Clubs from Play History", QString());
}

// The review dialog, for Suggest Clubs and Import Club Rules from AI; OK saves what the user made of them
void MainWindow::reviewClubSuggestions(const QList<ClubSuggestion> &suggestions, const QList<ClubInfo> &clubs,
                                       const QDate &today, const QString &title, const QString &intro)
{
    SuggestClubsDialog dialog(suggestions, clubs, today, currentThemeString, this);
    dialog.setWindowTitle(title);
    if (!intro.isEmpty()) {
        dialog.setIntroText(intro);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    songSettings.setClubInfo(dialog.clubs());
    clubsChanged();
}

// Clubs > Set Up Clubs with AI > Export Play History for AI... (issue #1814): the text for the user to
//   give any AI, which asks it to work out club schedules from the events in it, and to answer in
//   the JSON that Import Club Rules from AI reads.  Copied to the clipboard (to paste straight into
//   an AI's chat), or saved to a file (to attach).
void MainWindow::on_actionExport_Play_History_for_AI_triggered()
{
    QMessageBox box(this);
    box.setWindowTitle("Export Play History for AI");
    box.setText("Get help from an AI with setting up your clubs.");
    box.setInformativeText("SquareDesk will give you your play history, with instructions for the AI. Paste it into"
                           " an AI assistant's chat (or attach the file), and answer its questions. When it gives"
                           " you its club schedules, copy its whole answer, and choose"
                           " Clubs > Set Up Clubs with AI > Import Club Rules from AI...\n\n"
                           "It has when you played songs, but not which songs.");
    QPushButton *copy = box.addButton("Copy to Clipboard", QMessageBox::AcceptRole);
    QPushButton *save = box.addButton("Save to File...", QMessageBox::ActionRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(copy);
    box.exec();
    if (box.clickedButton() != copy && box.clickedButton() != save) {
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QString text = clubsAIExportText(songSettings.getPlayTimesUtc(), songSettings.getClubInfo(), QDate::currentDate());
    QApplication::restoreOverrideCursor();

    if (box.clickedButton() == copy) {
        QGuiApplication::clipboard()->setText(text);
        return;
    }

    const QString suggested = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                                  .filePath("SquareDesk Play History for AI.md");
    const QString path = QFileDialog::getSaveFileName(this, "Export Play History for AI", suggested,
                                                      "Text (*.md *.txt)");
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QMessageBox::warning(this, "Export Play History for AI", QString("SquareDesk couldn't write %1.").arg(path));
        return;
    }
    file.write(text.toUtf8());
    file.close();
}

// Clubs > Set Up Clubs with AI > Import Club Rules from AI... (issue #1814): an AI's answer to the exported file, read and then
//   reviewed in the same dialog as Suggest Clubs, before anything is saved
void MainWindow::on_actionImport_Club_Rules_triggered()
{
    // an answer already on the clipboard is filled in (but not the exported file, still there from
    //   its Copy to Clipboard)
    const QString clipboard = QGuiApplication::clipboard()->text();
    const bool answerOnClipboard = clipboard.contains("\"clubs\"") && !isAIExportText(clipboard);
    bool ok = false;
    const QString text = QInputDialog::getMultiLineText(this, "Import Club Rules from AI",
                                                        "Paste your AI's whole answer here:",
                                                        answerOnClipboard ? clipboard : QString(), &ok);
    if (!ok || text.trimmed().isEmpty()) {
        return;
    }
    if (isAIExportText(text)) {
        QMessageBox::warning(this, "Import Club Rules from AI",
                             "That's the file from Export Play History for AI, not the AI's answer.\n\n"
                             "Give that file to your AI, and paste in what it answers.");
        return;
    }

    QStringList problems;
    const QList<ClubInfo> imported = clubsFromAIAnswer(text, &problems);
    auto problemText = [&problems]() {
        QStringList shown = problems.mid(0, 12);
        if (problems.size() > shown.size()) {
            shown << QString("...and %1 more").arg(problems.size() - shown.size());
        }
        return shown.join("\n");
    };
    if (imported.isEmpty()) {
        QMessageBox::warning(this, "Import Club Rules from AI",
                             "SquareDesk couldn't find any club schedules in that answer.\n\n" + problemText());
        return;
    }
    if (!problems.isEmpty()) {
        QMessageBox::information(this, "Import Club Rules from AI",
                                 "Some of the answer couldn't be read, and is left out:\n\n" + problemText());
    }

    const QDate today = QDate::currentDate();
    const QList<ClubInfo> clubs = songSettings.getClubInfo();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList upToDate;   // the user's clubs that the AI repeated exactly
    const QList<ClubSuggestion> suggestions = suggestionsForImportedClubs(imported, songSettings.getPlayTimesUtc(), clubs,
                                                                          today, &upToDate);
    QApplication::restoreOverrideCursor();
    if (suggestions.isEmpty()) {
        QMessageBox::information(this, "Import Club Rules from AI",
                                 "There's nothing new in that answer: your clubs already have all of its rules.\n\n"
                                 "Already up to date: " + upToDate.join(", ") + ".");
        return;
    }
    reviewClubSuggestions(suggestions, clubs, today, "Import Club Rules from AI", importedClubsIntroText(upToDate));
}

void MainWindow::applyClubForAges()
{
    songSettings.setClubForAges(clubForAges.effective());
}

// Clubs > <club>, Other or All (issue #1721): show Age and Recent for that, or for the schedule's
//   club again (kClubNone, Automatic)
void MainWindow::chooseClubForAges(int clubID)
{
    clubForAges.choose(clubID);
    applyClubForAges();
    reloadSongAges();
    populateMenuSessionOptions();
    microphoneStatusUpdate();
}

void MainWindow::on_actionClear_Recent_triggered()
{
    // QString nowISO8601 = QDateTime::currentDateTime().toTimeSpec(Qt::OffsetFromUTC).toString(Qt::ISODate);  // add days is for later <-- deprecated soon
    QString nowISO8601 = QDateTime::currentDateTime().toTimeZone(QTimeZone::UTC).toString(Qt::ISODate); // add days is for later

    prefsManager.SetrecentFenceDateTime(nowISO8601);  // e.g. "2018-01-01T01:23:45Z"
    recentFenceDateTime = QDateTime::fromString(prefsManager.GetrecentFenceDateTime(),
                                                          "yyyy-MM-dd'T'hh:mm:ss'Z'");
    // recentFenceDateTime.setTimeSpec(Qt::UTC);  // set timezone (all times are UTC) <-- deprecated soon
    recentFenceDateTime.setTimeZone(QTimeZone::UTC);  // set timezone (all times are UTC)

    firstTimeSongIsPlayed = true;   // this forces writing another record to the songplays DB when the song is next played
                                    //   so that the song will be marked Recent if it is played again after a Clear Recents,
                                    //   even though it was already loaded and played once before the Clear Recents.

    // update the song table
    pathsOfCalledSongs.clear(); // no songs have been played at this point
    reloadSongAges();
}
