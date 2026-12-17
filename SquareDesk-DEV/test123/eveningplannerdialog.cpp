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

#include "eveningplannerdialog.h"

#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSpinBox>
#include <QSplitter>
#include <QTextStream>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

const qint64 kMinuteMS = 60 * 1000;
const int kPathRole = Qt::UserRole;      // pool items: the song's path
const int kTipRole = Qt::UserRole + 1;   // plan items and findings: the tip ...
const int kSongRole = Qt::UserRole + 2;  // ... and the song in it, or -1

// The markers the planner makes itself; it renumbers them when tips move.  A marker that came
//   with an opened playlist keeps its name.
const QRegularExpression kAutoMarker(QStringLiteral("^/xtras/--- Tip \\d+ ---\\.mp3$"));

QString autoMarkerPath(int number)
{
    return QStringLiteral("/xtras/--- Tip %1 ---.mp3").arg(number);
}

QString minutesAndSeconds(qint64 ms)
{
    const qint64 seconds = (qMax<qint64>(0, ms) + 500) / 1000;
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

QString hoursAndMinutes(qint64 ms)
{
    const qint64 minutes = (qMax<qint64>(0, ms) + kMinuteMS / 2) / kMinuteMS;
    return QStringLiteral("%1:%2 h").arg(minutes / 60).arg(minutes % 60, 2, 10, QLatin1Char('0'));
}

// "7:30 PM", in the user's locale
QString timeText(int minutes)
{
    return QLocale().toString(QTime(0, 0).addSecs((minutes % (24 * 60)) * 60), QLocale::ShortFormat);
}

// What the pool and the plan show about a song next to its title
QString songDetail(const PlannedSong &song)
{
    switch (song.kind) {
    case PlannedSong::Patter:
        return song.bpm > 0.0 ? QStringLiteral("%1 BPM").arg(qRound(song.bpm)) : QStringLiteral("BPM ?");
    case PlannedSong::Singing:
        return song.durationMS > 0 ? minutesAndSeconds(song.durationMS) : QStringLiteral("length ?");
    case PlannedSong::Other:
        break;
    }
    return QString();
}

QString lastPlayedText(const QDateTime &lastPlayed)
{
    if (!lastPlayed.isValid()) {
        return QStringLiteral("never");
    }
    return QLocale().toString(lastPlayed.date(), QLocale::ShortFormat);
}

// A file name can't have these
QString safeFileName(const QString &name)
{
    QString safe = name;
    safe.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|]")), QStringLiteral("-"));
    return safe.trimmed();
}

} // namespace

EveningPlannerDialog::EveningPlannerDialog(const QList<ClubInfo> &clubs, int clubID, const QString &playlistsDir,
                                           const QString &plannerTag, const Hooks &hooks, QWidget *parent)
    : QDialog(parent), m_playlistsDir(playlistsDir), m_plannerTag(plannerTag), m_hooks(hooks)
{
    for (const ClubInfo &club : clubs) {
        if (club.id > 0) {
            m_clubs.append(club);
        }
    }

    setWindowTitle(QStringLiteral("Plan Evening"));
    buildUi();

    // the club asked for, or else the one that dances next
    int start = -1;
    QDate soonest;
    for (int i = 0; i < m_clubs.size(); i++) {
        if (m_clubs[i].id == clubID) {
            start = i;
            break;
        }
        const QDate next = nextEventDate(m_clubs[i]);
        if (!soonest.isValid() || next < soonest) {
            soonest = next;
            start = i;
        }
    }
    start = qMax(0, start);
    {
        const QSignalBlocker blocker(m_club);
        m_club->setCurrentIndex(start);
    }
    clubChanged();
    resize(1100, 700);
}

void EveningPlannerDialog::buildUi()
{
    // TOP: which evening ------------------------------------------------------------------------
    m_club = new QComboBox();
    for (const ClubInfo &club : std::as_const(m_clubs)) {
        m_club->addItem(club.name, club.id);
    }
    m_date = new QDateEdit();
    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat(QStringLiteral("ddd MMM d, yyyy"));
    m_eventLabel = new QLabel();

    m_tipMinutes = new QSpinBox();
    m_tipMinutes->setRange(5, 60);
    m_tipMinutes->setSuffix(QStringLiteral(" min"));
    m_tipMinutes->setToolTip(QStringLiteral("One tip's slot: patter, singing call and the break"));
    m_patterMinutes = new QSpinBox();
    m_patterMinutes->setRange(1, 30);
    m_patterMinutes->setSuffix(QStringLiteral(" min"));
    m_patterMinutes->setToolTip(QStringLiteral("How long the patter of a tip runs (the file is looped, so its length doesn't count)"));

    QHBoxLayout *top = new QHBoxLayout();
    top->addWidget(new QLabel(QStringLiteral("Club")));
    top->addWidget(m_club);
    top->addSpacing(8);
    top->addWidget(new QLabel(QStringLiteral("Date")));
    top->addWidget(m_date);
    top->addSpacing(8);
    top->addWidget(m_eventLabel, 1);
    top->addWidget(new QLabel(QStringLiteral("Tip")));
    top->addWidget(m_tipMinutes);
    top->addWidget(new QLabel(QStringLiteral("Patter")));
    top->addWidget(m_patterMinutes);

    // LEFT: the pool ----------------------------------------------------------------------------
    m_filter = new QLineEdit();
    m_filter->setPlaceholderText(QStringLiteral("Filter"));
    m_filter->setClearButtonEnabled(true);
    m_pool = new QTreeWidget();
    m_pool->setHeaderLabels({QStringLiteral("Pool"), QString(), QStringLiteral("Last here")});
    m_pool->setRootIsDecorated(true);
    m_pool->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_pool->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_pool->header()->setStretchLastSection(false);
    m_poolHint = new QLabel();
    m_poolHint->setWordWrap(true);
    QPushButton *add = new QPushButton(QStringLiteral("Add to Tip"));
    add->setToolTip(QStringLiteral("Adds the selected songs to the selected tip (or double-click a song)"));

    QWidget *left = new QWidget();
    QVBoxLayout *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->addWidget(m_filter);
    leftLayout->addWidget(m_pool, 1);
    leftLayout->addWidget(m_poolHint);
    leftLayout->addWidget(add);

    // MIDDLE: the plan --------------------------------------------------------------------------
    m_plan = new QTreeWidget();
    m_plan->setHeaderLabels({QStringLiteral("Plan"), QString(), QStringLiteral("Played")});
    m_plan->setSelectionMode(QAbstractItemView::SingleSelection);
    m_plan->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_plan->header()->setStretchLastSection(false);
    QPushButton *newTipButton = new QPushButton(QStringLiteral("New Tip"));
    QPushButton *remove = new QPushButton(QStringLiteral("Remove"));
    QPushButton *up = new QPushButton(QStringLiteral("Up"));
    QPushButton *down = new QPushButton(QStringLiteral("Down"));
    QHBoxLayout *planButtons = new QHBoxLayout();
    planButtons->addWidget(newTipButton);
    planButtons->addWidget(remove);
    planButtons->addStretch(1);
    planButtons->addWidget(up);
    planButtons->addWidget(down);
    m_time = new QProgressBar();
    m_time->setTextVisible(false);
    m_timeLabel = new QLabel();
    QHBoxLayout *timeRow = new QHBoxLayout();
    timeRow->addWidget(m_time, 1);
    timeRow->addWidget(m_timeLabel);

    QWidget *middle = new QWidget();
    QVBoxLayout *middleLayout = new QVBoxLayout(middle);
    middleLayout->setContentsMargins(0, 0, 0, 0);
    middleLayout->addWidget(m_plan, 1);
    middleLayout->addLayout(planButtons);
    middleLayout->addLayout(timeRow);

    // RIGHT: what to look at --------------------------------------------------------------------
    m_findings = new QListWidget();
    m_findings->setWordWrap(true);
    QWidget *right = new QWidget();
    QVBoxLayout *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(new QLabel(QStringLiteral("To look at")));
    rightLayout->addWidget(m_findings, 1);

    QSplitter *splitter = new QSplitter();
    splitter->addWidget(left);
    splitter->addWidget(middle);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 4);
    splitter->setStretchFactor(2, 2);

    // BOTTOM ------------------------------------------------------------------------------------
    m_status = new QLabel();
    QDialogButtonBox *buttons = new QDialogButtonBox();
    m_takePlayed = buttons->addButton(QStringLiteral("Take What Was Played"), QDialogButtonBox::ActionRole);
    m_takePlayed->setToolTip(QStringLiteral("Makes the plan what was played that evening, a tip from each patter on"));
    QPushButton *open = buttons->addButton(QStringLiteral("Open Playlist..."), QDialogButtonBox::ActionRole);
    QPushButton *save = buttons->addButton(QStringLiteral("Save as Playlist"), QDialogButtonBox::ActionRole);
    buttons->addButton(QDialogButtonBox::Close);

    QHBoxLayout *bottom = new QHBoxLayout();
    bottom->addWidget(m_status, 1);
    bottom->addWidget(buttons);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(splitter, 1);
    layout->addLayout(bottom);

    // -------------------------------------------------------------------------------------------
    connect(m_club, &QComboBox::currentIndexChanged, this, [this]() { clubChanged(); });
    connect(m_date, &QDateEdit::dateChanged, this, [this]() { dateChanged(); });
    connect(m_tipMinutes, &QSpinBox::valueChanged, this, [this]() { timesChanged(); });
    connect(m_patterMinutes, &QSpinBox::valueChanged, this, [this]() { timesChanged(); });
    connect(m_filter, &QLineEdit::textChanged, this, [this]() { fillPool(); });
    connect(m_pool, &QTreeWidget::itemDoubleClicked, this, [this]() { addPoolSongs(); });
    connect(add, &QPushButton::clicked, this, [this]() { addPoolSongs(); });
    connect(newTipButton, &QPushButton::clicked, this, [this]() { newTip(); });
    connect(remove, &QPushButton::clicked, this, [this]() { removeSelected(); });
    connect(up, &QPushButton::clicked, this, [this]() { moveSelected(-1); });
    connect(down, &QPushButton::clicked, this, [this]() { moveSelected(+1); });
    connect(m_findings, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        selectInPlan(item->data(kTipRole).toInt(), item->data(kSongRole).toInt());
    });
    connect(m_takePlayed, &QPushButton::clicked, this, [this]() { takeWhatWasPlayed(); });
    connect(open, &QPushButton::clicked, this, [this]() { openPlaylist(); });
    connect(save, &QPushButton::clicked, this, [this]() { savePlaylist(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &EveningPlannerDialog::reject);
}

// -------------------------------------------------------------------------------------------------
const ClubInfo *EveningPlannerDialog::currentClub() const
{
    const int i = m_club->currentIndex();
    return (i >= 0 && i < m_clubs.size()) ? &m_clubs[i] : nullptr;
}

QDate EveningPlannerDialog::nextEventDate(const ClubInfo &club) const
{
    const QDate today = QDate::currentDate();
    const QList<ClubOccurrence> events = clubOccurrencesBetween(club.rules, today, today.addDays(366));
    return events.isEmpty() ? today : events.first().date;
}

QString EveningPlannerDialog::songTitle(const QString &path) const
{
    return QFileInfo(path).completeBaseName();
}

void EveningPlannerDialog::clubChanged()
{
    const ClubInfo *club = currentClub();
    const int clubID = club != nullptr ? club->id : kClubOther;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_songs = m_hooks.songsFor ? m_hooks.songsFor(clubID) : PlannerSongIndex();
    QApplication::restoreOverrideCursor();
    m_params = m_hooks.paramsFor ? m_hooks.paramsFor(clubID) : PlannerParams();
    {
        const QSignalBlocker b1(m_tipMinutes);
        const QSignalBlocker b2(m_patterMinutes);
        m_tipMinutes->setValue(m_params.tipMinutes);
        m_patterMinutes->setValue(m_params.patterMinutes);
    }

    // the songs already in the plan, as this club sees them (when they were last played here)
    for (PlannedTip &tip : m_tips) {
        for (PlannedSong &song : tip.songs) {
            song = m_songs.songFor(song.row);
        }
    }

    {
        const QSignalBlocker blocker(m_date);
        m_date->setDate(club != nullptr ? nextEventDate(*club) : QDate::currentDate());
    }
    fillPool();
    dateChanged();
}

void EveningPlannerDialog::dateChanged()
{
    const ClubInfo *club = currentClub();
    const QDate date = m_date->date();
    const QList<ClubOccurrence> events = club != nullptr ? clubOccurrencesBetween(club->rules, date, date)
                                                         : QList<ClubOccurrence>();
    if (events.isEmpty()) {
        m_evening = QDateTime(date, QTime(0, 0));
        m_budgetMS = 0;
        m_eventLabel->setText(QStringLiteral("No event of this club on this day"));
    } else {
        const ClubOccurrence &event = events.first();
        int length = event.end_minutes - event.start_minutes;
        if (length <= 0) {
            length += 24 * 60; // runs past midnight
        }
        m_evening = QDateTime(date, QTime(0, 0).addSecs(event.start_minutes * 60));
        m_budgetMS = length * kMinuteMS;
        m_eventLabel->setText(QStringLiteral("%1 to %2 (%3)")
                                  .arg(timeText(event.start_minutes), timeText(event.end_minutes),
                                       hoursAndMinutes(m_budgetMS)));
    }
    fillPool(); // "recently played" depends on the evening
    loadPlays();
    recheck();
}

void EveningPlannerDialog::loadPlays()
{
    m_lookingBack = m_evening.isValid() && m_evening <= QDateTime::currentDateTime();
    m_plays.clear();
    if (m_lookingBack && m_hooks.playsBetween) {
        QDateTime from, to;
        playWindow(m_evening, m_budgetMS, from, to);
        m_plays = m_hooks.playsBetween(from, to);
    }
    m_takePlayed->setEnabled(!m_plays.isEmpty());
    m_plan->setColumnHidden(2, !m_lookingBack);
}

void EveningPlannerDialog::takeWhatWasPlayed()
{
    if (m_plays.isEmpty()) {
        return;
    }
    if (!m_tips.isEmpty() &&
        QMessageBox::question(this, windowTitle(),
                              QStringLiteral("Replace the plan with the %1 songs played that evening?").arg(m_plays.size())) != QMessageBox::Yes) {
        return;
    }
    m_tips = tipsFromPlays(m_plays, [this](const PlaylistCsvRow &row) { return m_songs.songFor(row); },
                           [](int number) { return autoMarkerPath(number); });
    m_dirty = true;
    m_status->setText(QStringLiteral("The plan is now what was played; save it to keep it."));
    recheck();
}

void EveningPlannerDialog::timesChanged()
{
    m_params.tipMinutes = m_tipMinutes->value();
    m_params.patterMinutes = m_patterMinutes->value();
    if (m_hooks.saveTimes) {
        m_hooks.saveTimes(m_params.tipMinutes, m_params.patterMinutes);
    }
    recheck();
}

// -------------------------------------------------------------------------------------------------
void EveningPlannerDialog::fillPool()
{
    m_pool->clear();
    QTreeWidgetItem *patter = new QTreeWidgetItem(m_pool, {QStringLiteral("Patter")});
    QTreeWidgetItem *singing = new QTreeWidgetItem(m_pool, {QStringLiteral("Singing calls")});
    QTreeWidgetItem *other = new QTreeWidgetItem(m_pool, {QStringLiteral("Other")});
    for (QTreeWidgetItem *group : {patter, singing, other}) {
        group->setFlags(group->flags() & ~Qt::ItemIsSelectable);
    }

    const QString filter = m_filter->text().trimmed();
    for (const QString &path : std::as_const(m_songs.pool)) {
        const QString title = songTitle(path);
        if (!filter.isEmpty() && !title.contains(filter, Qt::CaseInsensitive)) {
            continue;
        }
        const PlannedSong song = m_songs.byPath.value(path);
        QTreeWidgetItem *parent = song.kind == PlannedSong::Patter    ? patter
                                  : song.kind == PlannedSong::Singing ? singing
                                                                      : other;
        QTreeWidgetItem *item = new QTreeWidgetItem(parent, {title, songDetail(song), lastPlayedText(song.lastPlayedHere)});
        item->setData(0, kPathRole, path);
        item->setToolTip(0, path);

        // a singing call that is too recent for this evening
        if (song.kind == PlannedSong::Singing && song.lastPlayedHere.isValid() && m_evening.isValid() &&
            song.lastPlayedHere < m_evening &&
            song.lastPlayedHere.date().daysTo(m_evening.date()) < m_params.recentDays) {
            for (int c = 0; c < 3; c++) {
                item->setForeground(c, QColor(Qt::gray));
            }
            item->setToolTip(2, QStringLiteral("Played here within the last %1 days").arg(m_params.recentDays));
        }
    }
    for (QTreeWidgetItem *group : {patter, singing, other}) {
        group->setText(0, group->text(0) + QStringLiteral(" (%1)").arg(group->childCount()));
    }
    other->setHidden(other->childCount() == 0);
    m_pool->expandAll();
    m_pool->resizeColumnToContents(1);
    m_pool->resizeColumnToContents(2);

    if (m_songs.pool.isEmpty()) {
        m_poolHint->setText(QStringLiteral("No song has the tag \"%1\" yet.  Give it to the songs you want to plan with"
                                           " (right-click them in the song table, Edit Tags...), then open the planner again.")
                                .arg(m_plannerTag));
        m_poolHint->show();
    } else {
        m_poolHint->hide();
    }
}

// -------------------------------------------------------------------------------------------------
void EveningPlannerDialog::selection(int &tip, int &song) const
{
    tip = -1;
    song = -1;
    const QTreeWidgetItem *item = m_plan->currentItem();
    if (item == nullptr || !item->isSelected()) {
        return;
    }
    tip = item->data(0, kTipRole).toInt();
    song = item->data(0, kSongRole).toInt();
}

void EveningPlannerDialog::addPoolSongs()
{
    QStringList paths;
    for (const QTreeWidgetItem *item : m_pool->selectedItems()) {
        const QString path = item->data(0, kPathRole).toString();
        if (!path.isEmpty()) {
            paths.append(path);
        }
    }
    if (paths.isEmpty()) {
        return;
    }

    int tip, song;
    selection(tip, song);
    if (tip < 0) {
        tip = int(m_tips.size()) - 1;
    }
    if (tip < 0) {
        newTip();
        tip = 0;
    }
    for (const QString &path : std::as_const(paths)) {
        PlannedSong planned = m_songs.byPath.value(path);
        m_tips[tip].songs.append(planned);
    }
    m_dirty = true;
    recheck();
    selectInPlan(tip, int(m_tips[tip].songs.size()) - 1);
}

void EveningPlannerDialog::newTip()
{
    int tip, song;
    selection(tip, song);
    const int at = tip >= 0 ? tip + 1 : int(m_tips.size());
    PlannedTip fresh;
    fresh.marker = {autoMarkerPath(at + 1), QStringLiteral("0"), QStringLiteral("0")};
    m_tips.insert(at, fresh);
    renumberMarkers();
    m_dirty = true;
    recheck();
    selectInPlan(at, -1);
}

void EveningPlannerDialog::removeSelected()
{
    int tip, song;
    selection(tip, song);
    if (tip < 0) {
        return;
    }
    if (song >= 0) {
        m_tips[tip].songs.removeAt(song);
    } else {
        if (!m_tips[tip].songs.isEmpty() &&
            QMessageBox::question(this, windowTitle(), QStringLiteral("Remove this tip and its songs?")) != QMessageBox::Yes) {
            return;
        }
        m_tips.removeAt(tip);
        renumberMarkers();
    }
    m_dirty = true;
    recheck();
    if (song >= 0) {
        selectInPlan(tip, qMin(song, int(m_tips[tip].songs.size()) - 1));
    } else if (!m_tips.isEmpty()) {
        selectInPlan(qMin(tip, int(m_tips.size()) - 1), -1);
    }
}

// A tip moves among the tips; a song moves within its tip, and from the first or last place on
//   into the tip before or after it.
void EveningPlannerDialog::moveSelected(int delta)
{
    int tip, song;
    selection(tip, song);
    if (tip < 0) {
        return;
    }
    if (song < 0) {
        const int to = tip + delta;
        if (to < 0 || to >= m_tips.size()) {
            return;
        }
        m_tips.move(tip, to);
        renumberMarkers();
        tip = to;
    } else {
        QList<PlannedSong> &songs = m_tips[tip].songs;
        const int to = song + delta;
        if (to >= 0 && to < songs.size()) {
            songs.move(song, to);
            song = to;
        } else {
            const int toTip = tip + delta;
            if (toTip < 0 || toTip >= m_tips.size()) {
                return;
            }
            const PlannedSong moving = songs.takeAt(song);
            if (delta < 0) {
                m_tips[toTip].songs.append(moving);
                song = int(m_tips[toTip].songs.size()) - 1;
            } else {
                m_tips[toTip].songs.prepend(moving);
                song = 0;
            }
            tip = toTip;
        }
    }
    m_dirty = true;
    recheck();
    selectInPlan(tip, song);
}

void EveningPlannerDialog::renumberMarkers()
{
    for (int t = 0; t < m_tips.size(); t++) {
        if (kAutoMarker.match(m_tips[t].marker.path).hasMatch()) {
            m_tips[t].marker.path = autoMarkerPath(t + 1);
        }
    }
}

// -------------------------------------------------------------------------------------------------
void EveningPlannerDialog::recheck()
{
    m_params.tipMinutes = m_tipMinutes->value();
    m_params.patterMinutes = m_patterMinutes->value();
    m_summary = checkEveningPlan(m_tips, m_budgetMS, m_evening, m_params);
    m_comparison = comparePlanWithPlays(m_tips, m_plays);
    rebuildPlan();

    m_findings->clear();
    if (m_lookingBack) {
        QListWidgetItem *head = new QListWidgetItem(
            m_plays.isEmpty() ? QStringLiteral("Nothing was played that evening (yet).")
                              : QStringLiteral("Played: %1 of %2 planned songs.").arg(m_comparison.playedPlanned).arg(m_comparison.plannedSongs));
        QFont bold = head->font();
        bold.setBold(true);
        head->setFont(bold);
        head->setData(kTipRole, -1);
        head->setData(kSongRole, -1);
        m_findings->addItem(head);
        for (const PlayedSong &play : std::as_const(m_comparison.unplanned)) {
            QListWidgetItem *item = new QListWidgetItem(QStringLiteral("Played, not planned: %1 (%2)")
                                                            .arg(songTitle(play.path),
                                                                 QLocale().toString(play.when.time(), QLocale::ShortFormat)));
            item->setData(kTipRole, -1);
            item->setData(kSongRole, -1);
            item->setToolTip(play.path);
            m_findings->addItem(item);
        }
    }
    for (const PlanFinding &f : std::as_const(m_summary.findings)) {
        QString where;
        if (f.tip >= 0) {
            where = QStringLiteral("Tip %1").arg(f.tip + 1);
            if (f.song >= 0 && f.song < m_tips[f.tip].songs.size()) {
                where += QStringLiteral(", ") + songTitle(m_tips[f.tip].songs[f.song].row.path);
            }
            where += QStringLiteral(": ");
        }
        QListWidgetItem *item = new QListWidgetItem((f.severity == PlanFinding::Warning ? QStringLiteral("⚠︎ ") : QString()) + where + f.text);
        item->setData(kTipRole, f.tip);
        item->setData(kSongRole, f.song);
        m_findings->addItem(item);
    }
    if (m_summary.findings.isEmpty() && !m_tips.isEmpty() && !m_lookingBack) {
        m_findings->addItem(QStringLiteral("Nothing to look at."));
    }

    const qint64 planned = m_summary.plannedMS;
    if (m_budgetMS > 0) {
        m_time->setRange(0, int(qMax(planned, m_budgetMS) / kMinuteMS));
        m_time->setValue(int(planned / kMinuteMS));
        m_timeLabel->setText(QStringLiteral("%1 planned of %2 (%3 tips fit)")
                              .arg(hoursAndMinutes(planned), hoursAndMinutes(m_budgetMS))
                              .arg(m_summary.tipsThatFit));
    } else {
        m_time->setRange(0, qMax(1, int(planned / kMinuteMS)));
        m_time->setValue(int(planned / kMinuteMS));
        m_timeLabel->setText(QStringLiteral("%1 planned").arg(hoursAndMinutes(planned)));
    }
}

void EveningPlannerDialog::rebuildPlan()
{
    int selTip, selSong;
    selection(selTip, selSong);

    // what the findings say, per row
    QHash<QPair<int, int>, QStringList> notes;
    QHash<QPair<int, int>, bool> warned;
    for (const PlanFinding &f : std::as_const(m_summary.findings)) {
        if (f.tip < 0) {
            continue;
        }
        notes[{f.tip, f.song}].append(f.text);
        if (f.severity == PlanFinding::Warning) {
            warned[{f.tip, f.song}] = true;
        }
    }
    const QColor warningColor(0xD0, 0x30, 0x30);
    auto mark = [&](QTreeWidgetItem *item, int tip, int song) {
        const QStringList texts = notes.value({tip, song});
        if (texts.isEmpty()) {
            return;
        }
        item->setToolTip(0, texts.join(QLatin1Char('\n')));
        if (warned.value({tip, song})) {
            item->setForeground(0, warningColor);
            item->setText(0, item->text(0) + QStringLiteral("  ⚠︎"));
        } else {
            item->setText(0, item->text(0) + QStringLiteral("  ⓘ"));
        }
    };

    m_plan->clear();
    for (int t = 0; t < m_tips.size(); t++) {
        const PlannedTip &tip = m_tips[t];
        const QString name = tip.marker.path.isEmpty() ? QStringLiteral("(before the first tip)")
                                                       : songTitle(tip.marker.path);
        const qint64 content = tipContentMS(tip, m_params);
        QTreeWidgetItem *tipItem = new QTreeWidgetItem(m_plan, {name, QStringLiteral("%1 of %2:00")
                                                                         .arg(minutesAndSeconds(content))
                                                                         .arg(m_params.tipMinutes)});
        tipItem->setData(0, kTipRole, t);
        tipItem->setData(0, kSongRole, -1);
        QFont bold = tipItem->font(0);
        bold.setBold(true);
        tipItem->setFont(0, bold);
        mark(tipItem, t, -1);

        for (int s = 0; s < tip.songs.size(); s++) {
            const PlannedSong &song = tip.songs[s];
            const bool played = t < m_comparison.played.size() && s < m_comparison.played[t].size() && m_comparison.played[t][s];
            QTreeWidgetItem *songItem = new QTreeWidgetItem(tipItem, {songTitle(song.row.path), songDetail(song),
                                                                      played ? QStringLiteral("✓") : QStringLiteral("–")});
            songItem->setTextAlignment(2, Qt::AlignCenter);
            songItem->setData(0, kTipRole, t);
            songItem->setData(0, kSongRole, s);
            mark(songItem, t, s);
        }
    }
    m_plan->expandAll();
    m_plan->resizeColumnToContents(1);
    m_plan->resizeColumnToContents(2);
    selectInPlan(selTip, selSong);
}

void EveningPlannerDialog::selectInPlan(int tip, int song)
{
    if (tip < 0 || tip >= m_plan->topLevelItemCount()) {
        return;
    }
    QTreeWidgetItem *item = m_plan->topLevelItem(tip);
    if (song >= 0 && song < item->childCount()) {
        item = item->child(song);
    }
    m_plan->setCurrentItem(item);
    m_plan->scrollToItem(item);
}

// -------------------------------------------------------------------------------------------------
void EveningPlannerDialog::openPlaylist()
{
    if (m_dirty && !m_tips.isEmpty() &&
        QMessageBox::question(this, windowTitle(), QStringLiteral("Replace the plan you haven't saved?")) != QMessageBox::Yes) {
        return;
    }
    const QString start = QDir(m_playlistsDir + QStringLiteral("/Plans")).exists() ? m_playlistsDir + QStringLiteral("/Plans")
                                                                                   : m_playlistsDir;
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open Playlist as Plan"), start,
                                                      QStringLiteral("Playlists (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Couldn't open %1.").arg(path));
        return;
    }
    QTextStream in(&file);
    const QList<PlaylistCsvRow> rows = readPlaylistCsv(in);

    // "<Club> <yyyy-MM-dd>.csv", as savePlaylist() names it: pick that club and day
    static const QRegularExpression named(QStringLiteral("^(.*) (\\d{4}-\\d{2}-\\d{2})$"));
    const QRegularExpressionMatch match = named.match(QFileInfo(path).completeBaseName());
    if (match.hasMatch()) {
        for (int i = 0; i < m_clubs.size(); i++) {
            if (safeFileName(m_clubs[i].name) == match.captured(1) && i != m_club->currentIndex()) {
                m_tips.clear();
                m_club->setCurrentIndex(i); // reloads the songs for that club
                break;
            }
        }
    }
    m_tips = tipsFromPlaylistRows(rows, [this](const PlaylistCsvRow &row) { return m_songs.songFor(row); });
    if (match.hasMatch()) {
        const QDate date = QDate::fromString(match.captured(2), Qt::ISODate);
        if (date.isValid()) {
            const QSignalBlocker blocker(m_date);
            m_date->setDate(date);
        }
    }
    m_dirty = false;
    m_status->setText(QStringLiteral("Opened %1").arg(QFileInfo(path).fileName()));
    dateChanged(); // also loads what was played, for a plan of an evening that is over
}

bool EveningPlannerDialog::savePlaylist()
{
    const ClubInfo *club = currentClub();
    if (m_tips.isEmpty()) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("The plan is empty."));
        return false;
    }
    const QString dir = m_playlistsDir + QStringLiteral("/Plans");
    if (!QDir().mkpath(dir)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Couldn't make the folder %1.").arg(dir));
        return false;
    }
    const QString name = (club != nullptr ? safeFileName(club->name) : QStringLiteral("Plan")) + QLatin1Char(' ') +
                         m_date->date().toString(Qt::ISODate) + QStringLiteral(".csv");
    const QString path = dir + QLatin1Char('/') + name;
    if (QFileInfo::exists(path) && !m_dirty) {
        // saving the same plan again is fine without asking
    } else if (QFileInfo::exists(path) &&
               QMessageBox::question(this, windowTitle(), QStringLiteral("Plans/%1 is there already. Replace it?").arg(name)) != QMessageBox::Yes) {
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Couldn't write %1.").arg(path));
        return false;
    }
    {
        QTextStream out(&file);
        writePlaylistCsv(out, playlistRowsFromTips(m_tips));
    }
    if (!file.commit()) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Couldn't write %1.").arg(path));
        return false;
    }
    m_dirty = false;
    m_status->setText(QStringLiteral("Saved as playlist Plans/%1").arg(name));
    if (m_hooks.playlistSaved) {
        m_hooks.playlistSaved(path);
    }
    return true;
}

void EveningPlannerDialog::reject()
{
    if (m_dirty && !m_tips.isEmpty()) {
        const QMessageBox::StandardButton answer =
            QMessageBox::question(this, windowTitle(), QStringLiteral("Save the plan as a playlist before closing?"),
                                  QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
        if (answer == QMessageBox::Cancel) {
            return;
        }
        if (answer == QMessageBox::Save && !savePlaylist()) {
            return;
        }
    }
    QDialog::reject();
}
