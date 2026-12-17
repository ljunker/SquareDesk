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

// Clubs > Plan Evening... (issue #47): plan a dance at one club as a list of tips, from the songs
//   with the planner tag, and see right away what checkEveningPlan() says about it.  Saved as an
//   ordinary playlist in playlists/Plans/, one marker row per tip.
//
// Built in code, like ClubsTab.  It knows nothing of MainWindow: the songs and settings come in
//   through Hooks, so that MainWindow only gathers data (mainwindow_eveningplanner.cpp).

#ifndef EVENINGPLANNERDIALOG_H
#define EVENINGPLANNERDIALOG_H

#include <QDateTime>
#include <QDialog>
#include <QList>
#include <functional>

#include "clubinfo.h"
#include "eveningplanner.h"

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;

class EveningPlannerDialog : public QDialog
{
    Q_OBJECT

public:
    struct Hooks {
        std::function<PlannerSongIndex(int clubID)> songsFor;     // see MainWindow::collectPlannerSongs()
        std::function<PlannerParams(int clubID)> paramsFor;       // see MainWindow::plannerParams()
        std::function<void(int tipMinutes, int patterMinutes)> saveTimes;
        std::function<void(const QString &absolutePath)> playlistSaved;
        std::function<QList<PlayedSong>(const QDateTime &from, const QDateTime &to)> playsBetween; // local times
    };

    // clubs: the user's clubs (only real ones are offered); clubID: the one to start with, if it
    //   is one of them.  playlistsDir: the music folder's playlists folder, absolute.
    EveningPlannerDialog(const QList<ClubInfo> &clubs, int clubID, const QString &playlistsDir,
                         const QString &plannerTag, const Hooks &hooks, QWidget *parent = nullptr);

    void reject() override; // asks before throwing away an unsaved plan

private:
    void buildUi();
    void clubChanged();
    void dateChanged();
    void timesChanged();
    void fillPool();
    void recheck();          // checks the plan and shows the result everywhere
    void rebuildPlan();
    void selectInPlan(int tip, int song);

    void addPoolSongs();
    void newTip();
    void removeSelected();
    void moveSelected(int delta);
    void renumberMarkers();
    void selection(int &tip, int &song) const; // the plan's selected row; -1 for none

    void loadPlays();        // the evening's plays, if it has begun
    void takeWhatWasPlayed();
    void openPlaylist();
    bool savePlaylist();     // false if the user cancelled

    const ClubInfo *currentClub() const;
    QDate nextEventDate(const ClubInfo &club) const;
    QString songTitle(const QString &path) const;

    QList<ClubInfo> m_clubs;
    QString m_playlistsDir;
    QString m_plannerTag;
    Hooks m_hooks;

    PlannerSongIndex m_songs;
    PlannerParams m_params;
    QList<PlannedTip> m_tips;
    PlanSummary m_summary;
    QDateTime m_evening;
    qint64 m_budgetMS = 0;
    bool m_dirty = false;
    bool m_lookingBack = false;      // the evening has begun: show what was played
    QList<PlayedSong> m_plays;
    PlanComparison m_comparison;

    QComboBox *m_club = nullptr;
    QDateEdit *m_date = nullptr;
    QLabel *m_eventLabel = nullptr;
    QSpinBox *m_tipMinutes = nullptr;
    QSpinBox *m_patterMinutes = nullptr;
    QLineEdit *m_filter = nullptr;
    QTreeWidget *m_pool = nullptr;
    QLabel *m_poolHint = nullptr;
    QTreeWidget *m_plan = nullptr;
    QListWidget *m_findings = nullptr;
    QProgressBar *m_time = nullptr;
    QLabel *m_timeLabel = nullptr;     // the bar's text: macOS doesn't draw it on the bar
    QLabel *m_status = nullptr;
    QPushButton *m_takePlayed = nullptr;
};

#endif // EVENINGPLANNERDIALOG_H
