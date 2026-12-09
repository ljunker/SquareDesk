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

// PreferencesDialog: the Apple Music tab -- filter rules, the value pickers, and the preview.


#include "preferencesdialog.h"
#include "ui_preferencesdialog.h"
#include <QColorDialog>
#include <QMessageBox>
#include "keybindings.h"
#include <QKeySequenceEdit>
#include <QTimeEdit>
#include "clubinfo.h"
#include "clubstab.h"
#include "applemusicfilter.h"
#include <algorithm>
#include <utility>

// Preferences > Apple Music (issue #1740, item 6)
#include <QApplication>
#include <QFileInfo>
#include <QSet>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QRadioButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include "globaldefines.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "utility.h"

// defined in preferencesdialog.cpp
void SetPulldownValuesToItemNumberPlusN(QComboBox *comboBox, int N);

extern flexible_audio *cBass;    // global in MainWindow.cpp <-- use this on M1 Silicon



// ============================================================================================
// Preferences > Apple Music: the square dance filter, and the metadata field that determines
//   Type (issue #1740, item 6).
//
// Three different Apple Music users organize their libraries three different ways (genre,
//   album, album artist), so both "is this square dance music at all" and "is this patter or
//   a singing call" have to be configurable rather than hardwired.
//
// NOTE: this is the UI only.  Nothing here is read by the Resync path yet; the live match
//   count and the preview read the real iTunes library so the rules can be tried out.
// ============================================================================================

// The two running totals are the numbers the user is actually watching while they edit a
//   rule, so they get bold italic.  Rich text, not a font: see the comment about the
//   re-polish in setupAppleMusicTab().
static QString appleMusicBoldItalic(const QString &text)
{
    return "<b><i>" + text.toHtmlEscaped() + "</i></b>";
}

static void appleMusicTidySemicolons(QLineEdit *edit)
{
    const QString before = edit->text();
    const QString after = appleMusicCollapseSemicolons(before);
    if (after == before) {
        return;
    }

    // Collapsing the text to the left of the cursor the same way says where the cursor lands.
    const int newCursorPosition = appleMusicCollapseSemicolons(before.left(edit->cursorPosition())).length();

    edit->setText(after);   // re-enters this function via textChanged(), but then after == before
    edit->setCursorPosition(newCursorPosition);
}

// -------------------------------------------------------------------
void PreferencesDialog::setupAppleMusicTab()
{
    // itemData == itemIndex for all four of these, so currentIndex() can be used directly
    SetPulldownValuesToItemNumberPlusN(ui->appleMusicFilterMatchCombo, 0);
    SetPulldownValuesToItemNumberPlusN(ui->appleMusicTypeFieldCombo, 0);
    SetPulldownValuesToItemNumberPlusN(ui->appleMusicTypeDefaultCombo, 0);
    SetPulldownValuesToItemNumberPlusN(ui->appleMusicLabelFieldCombo, 0);

    // Recounting walks the whole library, so coalesce the keystrokes of someone typing a value.
    appleMusicRecountTimer = new QTimer(this);
    appleMusicRecountTimer->setSingleShot(true);
    appleMusicRecountTimer->setInterval(250);
    connect(appleMusicRecountTimer, &QTimer::timeout, this, &PreferencesDialog::updateAppleMusicPreview);

    connect(ui->appleMusicNoFilterRadio,             &QRadioButton::toggled,  this, [this]{ appleMusicSettingsChanged(); });
    connect(ui->appleMusicFilterEnabledRadio,        &QRadioButton::toggled,  this, [this]{ appleMusicSettingsChanged(); });
    connect(ui->appleMusicFilterInPlaylistsCheckbox, &QCheckBox::toggled,     this, [this]{ appleMusicSettingsChanged(); });
    connect(ui->appleMusicFilterMatchCombo,          &QComboBox::currentIndexChanged, this, [this]{ appleMusicSettingsChanged(); });
    connect(ui->appleMusicTypeDefaultCombo,          &QComboBox::currentIndexChanged, this, [this]{ appleMusicSettingsChanged(); });
    connect(ui->appleMusicLabelFieldCombo,           &QComboBox::currentIndexChanged, this, [this]{ appleMusicSettingsChanged(); });

    connect(ui->appleMusicTypeFieldCombo, &QComboBox::currentIndexChanged, this, [this]{
        // the four Type value pickers below now offer values from a different field
        appleMusicSettingsChanged();
    });

    struct { QLineEdit *edit; QToolButton *button; } typeRows[] = {
        { ui->lineEditAppleMusicTypePatter,  ui->appleMusicTypePatterPickerButton  },
        { ui->lineEditAppleMusicTypeSinging, ui->appleMusicTypeSingingPickerButton },
        { ui->lineEditAppleMusicTypeCalled,  ui->appleMusicTypeCalledPickerButton  },
        { ui->lineEditAppleMusicTypeExtras,  ui->appleMusicTypeExtrasPickerButton  },
    };
    for (auto &row : typeRows) {
        QLineEdit *edit = row.edit;
        QToolButton *button = row.button;
        connect(edit, &QLineEdit::textChanged, this, [this, edit]{
            appleMusicTidySemicolons(edit);   // ";;" is always a typo, or a value that was just deleted
            appleMusicSettingsChanged();
        });
        connect(button, &QToolButton::clicked, this, [this, edit, button]{ showAppleMusicValueMenu(edit, button); });
    }

    // Reading the iTunes library takes a moment, so don't do it until this tab is looked at.
    connect(ui->tabWidget, &QTabWidget::currentChanged, this, [this](int tab){
        if (tab == ui->tabWidget->indexOf(ui->tab_appleMusic)) {
            loadAppleMusicLibraryIfNeeded();
            updateAppleMusicPreview();
        }
    });

    // The live preview at the bottom of the tab.  It is rebuilt from scratch on every change,
    //   so it must stay cheap: no word wrap, fixed short rows, and columns clamped below.
    QTableWidget *previewTable = ui->appleMusicPreviewTable;
    previewTable->setRowCount(0);
    previewTable->setColumnCount(0);
    previewTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    previewTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    previewTable->setSelectionMode(QAbstractItemView::SingleSelection);
    previewTable->setAlternatingRowColors(true);
    previewTable->setWordWrap(false);
    previewTable->setTextElideMode(Qt::ElideRight);
    previewTable->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    previewTable->setSortingEnabled(true);   // sorting by Type is the fastest way to audit a mapping
    previewTable->verticalHeader()->setVisible(false);
    previewTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    // Columns are clamped below, so on a wide dialog they can add up to less than the table.
    //   Let the last one take up whatever is left over rather than leaving a dead strip; when
    //   the columns are wider than the table this does nothing and the scrollbar appears.
    previewTable->horizontalHeader()->setStretchLastSection(true);
    previewTable->setMinimumHeight(110);

    // ...and belt-and-braces for the same thing, for the case where the theme stylesheet isn't
    //   loaded: without this the viewport paints QPalette::Base over the tab's background.
    ui->appleMusicScrollArea->viewport()->setAutoFillBackground(false);
    ui->appleMusicScrollContents->setAutoFillBackground(false);

    // The settings scroll on their own above the preview, so the preview is always in view,
    //   and the user can give either half more room.
    ui->appleMusicSplitter->setChildrenCollapsible(false);
    ui->appleMusicSplitter->setStretchFactor(0, 3);
    ui->appleMusicSplitter->setStretchFactor(1, 2);
    ui->appleMusicSplitter->setSizes({ 330, 190 });

    // The two section headings are QLabels holding "<b>...</b>", each with a horizontal rule
    //   under it, rather than QGroupBox titles.
    //
    // A QGroupBox title is drawn by the style, so its font gets re-resolved out from under us:
    //   SquareDesk keeps an application-wide stylesheet loaded (themesFileModified() in
    //   mainwindow_themes.cpp), and MainWindow calls setDynamicPropertyRecursive(prefDialog,
    //   "theme", ...) AFTER this dialog is built, which unpolishes and re-polishes every widget
    //   in it.  Neither setFont() nor a "QGroupBox::title { font: bold ... }" rule survived
    //   that.  Bold that lives in the label's rich text is content rather than font, so nothing
    //   the style does later can take it away.
    //
    // Only the size comes from a stylesheet, which does survive the re-polish.
    QLabel *headings[] = { ui->appleMusicFilterHeaderLabel, ui->appleMusicTypeHeaderLabel };
    for (QLabel *heading : headings) {
        const QFont baseFont = heading->font();
        if (baseFont.pointSizeF() > 0) {
            heading->setStyleSheet(QString("font-size: %1pt;").arg(baseFont.pointSizeF() + 3.0));
        } else if (baseFont.pixelSize() > 0) {
            // macOS system fonts are specified in pixels, so pointSizeF() is -1 there
            heading->setStyleSheet(QString("font-size: %1px;").arg(baseFont.pixelSize() + 4));
        }
    }

    // A little air above each heading, so the sections read as separate blocks.  Back to front,
    //   so inserting doesn't shift the index of the item that hasn't been done yet.
    QVBoxLayout *contents = ui->appleMusicContentsLayout;
    contents->insertSpacing(contents->indexOf(ui->appleMusicTypeSection), 12);
    contents->insertSpacing(contents->indexOf(ui->appleMusicFilterSection), 12);

    appleMusicSetupDone = true;
    updateAppleMusicEnabledStates();
}

int PreferencesDialog::appleMusicRuleRowCount() const
{
    return ui->appleMusicRulesLayout->count();
}

QWidget *PreferencesDialog::appleMusicRuleRowAt(int i) const
{
    QLayoutItem *item = ui->appleMusicRulesLayout->itemAt(i);
    return item ? item->widget() : nullptr;
}

void PreferencesDialog::addAppleMusicRuleRow(const QString &fieldKey, const QString &opKey, const QString &value)
{
    QWidget *row = new QWidget(ui->appleMusicRulesContainer);
    QHBoxLayout *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(4);

    QComboBox *fieldCombo = new QComboBox(row);
    fieldCombo->setObjectName("ruleField");
    for (int i = 0; i < numAppleMusicFields; ++i) {
        fieldCombo->addItem(appleMusicFields[i].display, QString(appleMusicFields[i].key));
    }
    int fieldIndex = fieldCombo->findData(fieldKey);
    fieldCombo->setCurrentIndex(fieldIndex >= 0 ? fieldIndex : 0);

    QComboBox *opCombo = new QComboBox(row);
    opCombo->setObjectName("ruleOp");
    for (int i = 0; i < numAppleMusicOperators; ++i) {
        opCombo->addItem(appleMusicOperators[i].display, QString(appleMusicOperators[i].key));
    }
    int opIndex = opCombo->findData(opKey);
    opCombo->setCurrentIndex(opIndex >= 0 ? opIndex : 0);

    // Editable, so the user can type a value that isn't in the library yet, but with a
    //   pulldown of the values that ARE in the library (with counts), so nobody has to
    //   remember exactly how they spelled "square dancing" in iTunes.
    QComboBox *valueCombo = new QComboBox(row);
    valueCombo->setObjectName("ruleValue");
    valueCombo->setEditable(true);
    valueCombo->setInsertPolicy(QComboBox::NoInsert);
    valueCombo->setMinimumWidth(220);
    valueCombo->setEditText(value);

    QToolButton *removeButton = new QToolButton(row);
    removeButton->setText("-");
    removeButton->setToolTip("Remove this rule");

    QToolButton *addButton = new QToolButton(row);
    addButton->setText("+");
    addButton->setToolTip("Add another rule");

    rowLayout->addWidget(fieldCombo);
    rowLayout->addWidget(opCombo);
    rowLayout->addWidget(valueCombo, 1);
    rowLayout->addWidget(removeButton);
    rowLayout->addWidget(addButton);

    connect(fieldCombo, &QComboBox::currentIndexChanged, this, [this, fieldCombo, valueCombo]{
        refreshAppleMusicValuePicker(valueCombo, fieldCombo->currentData().toString());
        appleMusicSettingsChanged();
    });
    connect(opCombo, &QComboBox::currentIndexChanged, this, [this, opCombo, valueCombo]{
        valueCombo->setEnabled(opCombo->currentData().toString() != "notEmpty");
        appleMusicSettingsChanged();
    });
    connect(valueCombo, &QComboBox::editTextChanged, this, [this]{ appleMusicSettingsChanged(); });
    connect(valueCombo, &QComboBox::activated, this, [valueCombo](int index){
        // items are displayed as "square dancing  (412)", but the rule wants just the value
        valueCombo->setEditText(valueCombo->itemData(index).toString());
    });
    connect(removeButton, &QToolButton::clicked, this, [this, row]{
        if (appleMusicRuleRowCount() <= 1) {
            return;  // always leave one row, so there is something to type into
        }
        ui->appleMusicRulesLayout->removeWidget(row);
        row->deleteLater();
        appleMusicSettingsChanged();
    });
    connect(addButton, &QToolButton::clicked, this, [this, row]{
        int index = ui->appleMusicRulesLayout->indexOf(row);
        addAppleMusicRuleRow("genre", "is", "");
        // addAppleMusicRuleRow() appends; move the new row to just below the one that was clicked
        QLayoutItem *newItem = ui->appleMusicRulesLayout->takeAt(ui->appleMusicRulesLayout->count() - 1);
        ui->appleMusicRulesLayout->insertItem(index + 1, newItem);
        appleMusicSettingsChanged();
    });

    valueCombo->setEnabled(opCombo->currentData().toString() != "notEmpty");
    ui->appleMusicRulesLayout->addWidget(row);
    refreshAppleMusicValuePicker(valueCombo, fieldCombo->currentData().toString());

    // Every rule in Themes.qss is keyed on the "theme" dynamic property, and MainWindow stamps
    //   that onto the dialog's widgets once, right after the dialog is constructed.  Rule rows
    //   are built later than that -- from populatePreferencesDialog(), and again whenever the
    //   user clicks "+" -- so they would match no theme rule at all and render with dark text
    //   and dark outlines on the dark tab.  Stamp this row now (issue #1740).
    setDynamicPropertyRecursive(row, "theme", mw->currentThemeString);
}

QList<AppleMusicRule> PreferencesDialog::appleMusicRulesFromWidgets() const
{
    QList<AppleMusicRule> rules;
    for (int i = 0; i < appleMusicRuleRowCount(); ++i) {
        QWidget *row = appleMusicRuleRowAt(i);
        if (!row) {
            continue;
        }
        QComboBox *fieldCombo = row->findChild<QComboBox*>("ruleField");
        QComboBox *opCombo    = row->findChild<QComboBox*>("ruleOp");
        QComboBox *valueCombo = row->findChild<QComboBox*>("ruleValue");
        if (!fieldCombo || !opCombo || !valueCombo) {
            continue;
        }
        rules.append({ fieldCombo->currentData().toString(),
                       opCombo->currentData().toString(),
                       valueCombo->currentText() });
    }
    return rules;
}

// The live preview has to show what the import will actually do, so it runs the same
//   AppleMusicFilter the importer runs -- just filled in from the widgets rather than from the
//   saved preferences, since the user hasn't pressed OK yet.
AppleMusicFilter PreferencesDialog::appleMusicFilterFromWidgets() const
{
    AppleMusicFilter filter;

    filter.filterEnabled          = ui->appleMusicFilterEnabledRadio->isChecked();
    filter.matchAll               = (ui->appleMusicFilterMatchCombo->currentIndex() == 0);
    filter.appliesInsidePlaylists = ui->appleMusicFilterInPlaylistsCheckbox->isChecked();
    filter.rules                  = appleMusicRulesFromWidgets();

    const int typeFieldIndex = ui->appleMusicTypeFieldCombo->currentIndex();
    filter.typeFieldKey = (typeFieldIndex > 0) ? appleMusicFields[typeFieldIndex - 1].key : QString();

    filter.typePatter       = ui->lineEditAppleMusicTypePatter->text();
    filter.typeSinging      = ui->lineEditAppleMusicTypeSinging->text();
    filter.typeCalled       = ui->lineEditAppleMusicTypeCalled->text();
    filter.typeExtras       = ui->lineEditAppleMusicTypeExtras->text();
    filter.typeDefault      = ui->appleMusicTypeDefaultCombo->currentIndex();

    // 0 is "The filename -- parse it as usual"; 1..N index appleMusicFields (issue #1747)
    const int labelFieldIndex = ui->appleMusicLabelFieldCombo->currentIndex();
    filter.labelFieldKey = (labelFieldIndex > 0) ? appleMusicFields[labelFieldIndex - 1].key : QString();

    return filter;
}

QString PreferencesDialog::getAppleMusicFilterRules()
{
    return AppleMusicFilter::rulesToJSON(appleMusicRulesFromWidgets());
}

void PreferencesDialog::setAppleMusicFilterRules(const QString &rulesJSON)
{
    while (QLayoutItem *item = ui->appleMusicRulesLayout->takeAt(0)) {
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }

    const QList<AppleMusicRule> rules = AppleMusicFilter::rulesFromJSON(rulesJSON);
    for (const AppleMusicRule &rule : rules) {
        addAppleMusicRuleRow(rule.fieldKey, rule.opKey, rule.value);
    }

    if (appleMusicRuleRowCount() == 0) {
        addAppleMusicRuleRow("genre", "is", "");  // Eric's setup, as a starting point
    }
}

// -------------------------------------------------------------------
void PreferencesDialog::loadAppleMusicLibraryIfNeeded()
{
    if (appleMusicLibraryLoaded) {
        return;
    }
    appleMusicLibraryLoaded = true;  // one attempt per visit to Preferences, success or not

    if (mw->appleMusicImportCurrent) {
        // MainWindow already read Apple Music, at startup or at the last resync, and kept every
        //   song it could see before the filter, after the same drops that
        //   loadAppleMusicLibraryFromITLibrary() makes.  Use that, rather than reading the whole
        //   library again: on a large library that took several seconds, and it happened BEFORE
        //   the dialog appeared whenever Preferences had last been left on this tab.  It is also
        //   exactly what the next import of the same library will filter, so the preview can't
        //   disagree with it (issue #1784).
        appleMusicTracks = mw->appleMusicAllTracks;
        appleMusicLibraryError = mw->appleMusicImportError;
    } else {
        // Apple Music sync is off, so MainWindow has nothing.  Read it here, so that someone
        //   deciding whether to turn sync on can see what it would bring in.
        loadAppleMusicLibraryFromITLibrary();
    }

    // now that we know what's in the library, the pulldowns can offer real values
    for (int i = 0; i < appleMusicRuleRowCount(); ++i) {
        QWidget *row = appleMusicRuleRowAt(i);
        if (!row) {
            continue;
        }
        QComboBox *fieldCombo = row->findChild<QComboBox*>("ruleField");
        QComboBox *valueCombo = row->findChild<QComboBox*>("ruleValue");
        if (fieldCombo && valueCombo) {
            refreshAppleMusicValuePicker(valueCombo, fieldCombo->currentData().toString());
        }
    }
}

// Read Apple Music directly.  Only for when MainWindow has no current import to lend us, i.e.
//   Apple Music sync is off (issue #1784).
void PreferencesDialog::loadAppleMusicLibraryFromITLibrary()
{
    // Read the PLAYLISTS, not the whole library.  SquareDesk only ever imports tracks that are
    //   in an Apple Music playlist, so a song that is merely in the library can't arrive however
    //   the rules are written, and counting it would overstate the match by a wide margin.  This
    //   is the same call getAppleMusicInfo() makes, so the preview sees exactly what the import
    //   will see (issue #1740).
    std::vector<PlaylistTrack> playlistTracks;

#ifdef NEWAPPLEMUSICINTEGRATION
    QApplication::setOverrideCursor(Qt::WaitCursor);
    std::string error;
    playlistTracks = readAllPlaylists(error);
    QApplication::restoreOverrideCursor();
    appleMusicLibraryError = QString::fromStdString(error);
#else
    appleMusicLibraryError = "Apple Music integration is not available in this build.";
#endif

    // Then drop everything else the importer would drop, so the preview and the counts only ever
    //   promise songs that can actually arrive: formats SquareDesk can't play (.m4p is FairPlay
    //   DRM, and Apple Music libraries are full of them), and files that aren't on this Mac --
    //   an iCloud track that was never downloaded, or one moved or deleted out from under Music.
    //   These mirror the two checks at the top of getAppleMusicInfo().
    QSet<QString> alreadySeen;
    appleMusicTracks.clear();
    appleMusicTracks.reserve(playlistTracks.size());

    for (const PlaylistTrack &track : playlistTracks) {
        const QString absolutePath = QString::fromStdString(track.absolutePath);

        // One song can be in several playlists.  The import makes a row per playlist membership,
        //   but "is this square dance music, and what Type is it" is a question about the SONG,
        //   so list it once.
        if (alreadySeen.contains(absolutePath)) {
            continue;
        }
        alreadySeen.insert(absolutePath);

        if (!appleMusicIsPlayableFormat(absolutePath) || !QFileInfo::exists(absolutePath)) {
            continue;
        }
        appleMusicTracks.push_back(appleMusicMetaOf(track));
    }
}

// The distinct values of one field, most common first, as "value" -> count.
static QList<QPair<QString,int>> appleMusicDistinctValues(const std::vector<AppleMusicTrackMeta> &tracks,
                                                          const QString &fieldKey)
{
    QHash<QString,int> counts;
    for (const AppleMusicTrackMeta &track : tracks) {
        QString value = appleMusicFieldValue(track, fieldKey).trimmed();
        if (!value.isEmpty()) {
            counts[value]++;
        }
    }

    QList<QPair<QString,int>> result;
    result.reserve(counts.size());
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        result.append(qMakePair(it.key(), it.value()));
    }
    std::sort(result.begin(), result.end(), [](const QPair<QString,int> &a, const QPair<QString,int> &b){
        if (a.second != b.second) {
            return a.second > b.second;
        }
        return a.first.compare(b.first, Qt::CaseInsensitive) < 0;
    });

    const int maxValues = 300;  // Title and Album have thousands; a pulldown that long is useless
    if (result.size() > maxValues) {
        result = result.mid(0, maxValues);
    }
    return result;
}

void PreferencesDialog::refreshAppleMusicValuePicker(QComboBox *valueCombo, const QString &fieldKey)
{
    QString currentText = valueCombo->currentText();

    valueCombo->blockSignals(true);
    valueCombo->clear();
    const QList<QPair<QString,int>> values = appleMusicDistinctValues(appleMusicTracks, fieldKey);
    for (const auto &value : values) {
        valueCombo->addItem(QString("%1  (%2)").arg(value.first).arg(value.second), value.first);
    }
    valueCombo->setEditText(currentText);
    valueCombo->blockSignals(false);
}

void PreferencesDialog::showAppleMusicValueMenu(QLineEdit *target, QToolButton *button)
{
    loadAppleMusicLibraryIfNeeded();

    int fieldIndex = ui->appleMusicTypeFieldCombo->currentIndex();
    if (fieldIndex <= 0) {
        return;  // no field chosen, so there are no values to offer
    }
    const QString fieldKey = appleMusicFields[fieldIndex - 1].key;

    // Only offer values from tracks that survive the filter -- the others aren't square
    //   dance music, so their Groupings would just be noise in this list.
    const AppleMusicFilter filter = appleMusicFilterFromWidgets();
    std::vector<AppleMusicTrackMeta> filtered;
    for (const AppleMusicTrackMeta &track : appleMusicTracks) {
        if (filter.passes(track)) {
            filtered.push_back(track);
        }
    }

    QMenu menu(this);
    const QList<QPair<QString,int>> values = appleMusicDistinctValues(filtered, fieldKey);
    if (values.isEmpty()) {
        menu.addAction("(no values found)")->setEnabled(false);
    }
    for (const auto &value : values) {
        QString valueText = value.first;
        QAction *action = menu.addAction(QString("%1  (%2)").arg(valueText).arg(value.second));
        connect(action, &QAction::triggered, this, [target, valueText]{
            QString existing = target->text().trimmed();
            if (appleMusicValueInList(valueText, existing)) {
                return;  // already in this list
            }
            target->setText(existing.isEmpty() ? valueText : existing + ";" + valueText);
        });
    }
    menu.exec(button->mapToGlobal(QPoint(0, button->height())));
}

// -------------------------------------------------------------------
// -------------------------------------------------------------------
void PreferencesDialog::appleMusicSettingsChanged()
{
    if (!appleMusicSetupDone) {
        return;
    }
    songTableReloadNeeded = true;
    updateAppleMusicEnabledStates();
    appleMusicRecountTimer->start();  // restarts the timer, so typing coalesces into one recount
}

void PreferencesDialog::updateAppleMusicEnabledStates()
{
    const bool syncOn = ui->enableAppleMusicCheckbox->isChecked();
    ui->appleMusicFilterSection->setEnabled(syncOn);
    ui->appleMusicTypeSection->setEnabled(syncOn);
    ui->appleMusicLabelSection->setEnabled(syncOn);

    const bool filterOn = ui->appleMusicFilterEnabledRadio->isChecked();
    ui->appleMusicFilterMatchCombo->setEnabled(filterOn);
    ui->appleMusicFilterMatchLabel->setEnabled(filterOn);
    ui->appleMusicRulesContainer->setEnabled(filterOn);
    ui->appleMusicFilterInPlaylistsCheckbox->setEnabled(filterOn);

    const bool typeFromMetadata = (ui->appleMusicTypeFieldCombo->currentIndex() > 0);
    QWidget *typeWidgets[] = {
        ui->appleMusicTypePatterLabel,  ui->lineEditAppleMusicTypePatter,  ui->appleMusicTypePatterPickerButton,
        ui->appleMusicTypeSingingLabel, ui->lineEditAppleMusicTypeSinging, ui->appleMusicTypeSingingPickerButton,
        ui->appleMusicTypeCalledLabel,  ui->lineEditAppleMusicTypeCalled,  ui->appleMusicTypeCalledPickerButton,
        ui->appleMusicTypeExtrasLabel,  ui->lineEditAppleMusicTypeExtras,  ui->appleMusicTypeExtrasPickerButton,
        ui->appleMusicCopyTypesButton,
        ui->appleMusicTypeDefaultLabel, ui->appleMusicTypeDefaultCombo,
    };
    for (QWidget *widget : typeWidgets) {
        widget->setEnabled(typeFromMetadata);
    }
}

// Rebuilding the preview walks the whole library and makes a QTableWidgetItem per cell, so
//   only the first few hundred matches are listed.  That's plenty to eyeball a rule, and it
//   keeps the rebuild fast enough to run on every keystroke (behind the 250ms coalescing timer).
static const int kApplePreviewMaxRows = 400;

// Title, Album and Comments can be enormous.  Sizing to contents and then clamping keeps the
//   short columns narrow without letting one long title push everything else off the right.
static const int kApplePreviewMaxColumnWidth = 220;

void PreferencesDialog::updateAppleMusicPreview()
{
    QTableWidget *table = ui->appleMusicPreviewTable;

    if (!appleMusicLibraryLoaded) {
        ui->appleMusicMatchCountLabel->setText("");
        ui->appleMusicPreviewSummaryLabel->setText("");
        table->clearContents();
        table->setRowCount(0);
        return;
    }

    if (!appleMusicLibraryError.isEmpty()) {
        ui->appleMusicMatchCountLabel->setText(appleMusicLibraryError.split("\n").first());
        ui->appleMusicMatchCountLabel->setToolTip(appleMusicLibraryError);
        ui->appleMusicPreviewSummaryLabel->setText("");
        table->clearContents();
        table->setRowCount(0);
        return;
    }

    // The same AppleMusicFilter the importer will run, filled in from the widgets as they
    //   stand right now -- built once here rather than per track.
    const AppleMusicFilter filter = appleMusicFilterFromWidgets();

    // When a Type field has been chosen, show its raw value next to the Type it produced, so
    //   it's obvious WHY a track came out patter, and which values are still unclassified.
    const QString typeFieldKey = filter.typeFieldKey;
    const bool showTypeField = filter.typeComesFromMetadata();

    // Same idea for the Label: when a Label field has been chosen, show the Label it produces,
    //   so it's obvious which tracks got one and which fell back to their filename (issue #1747).
    const QString labelFieldKey = filter.labelFieldKey;
    const bool showLabelField = filter.labelComesFromMetadata();

    // Column 0 is the Type, then the Label (when a Label field is chosen), then the fields that
    //   produced them, and then the fields worth seeing anyway -- each field only once, so the
    //   same values never appear in two columns.
    static const char *previewColumnKeys[] = { "title", "artist", "album", "genre", "grouping" };

    QStringList fieldKeys;    // one per column AFTER the Type and Label columns
    if (showTypeField) {
        fieldKeys << typeFieldKey;
    }
    if (showLabelField && !fieldKeys.contains(labelFieldKey)) {
        fieldKeys << labelFieldKey;
    }
    for (const char *key : previewColumnKeys) {
        if (!fieldKeys.contains(QString(key))) {
            fieldKeys << key;
        }
    }

    QStringList headers;
    headers << "Type";
    if (showLabelField) {
        headers << "Label";
    }
    for (const QString &fieldKey : std::as_const(fieldKeys)) {
        headers << appleMusicFieldDisplay(fieldKey);
    }

    // A rebuild shouldn't throw away a column the user widened, or scroll them back to the top.
    const bool columnsChanged = (headers != appleMusicPreviewHeaders);
    const int savedScroll = table->verticalScrollBar()->value();

    table->setUpdatesEnabled(false);
    table->setSortingEnabled(false);   // rows can't be inserted into a sorted table
    table->clearContents();
    table->setRowCount(0);
    if (columnsChanged) {
        table->setColumnCount(headers.count());
        table->setHorizontalHeaderLabels(headers);
        appleMusicPreviewHeaders = headers;
    }

    // The same four colors the song table uses, read from the Music tab's swatches as they stand
    //   RIGHT NOW rather than from the saved preferences, so changing a color over there
    //   re-colors this preview immediately instead of after an OK and a reopen.
    const QColor patterColor(GetpatterColorString());
    const QColor singingColor(GetsingingColorString());
    const QColor calledColor(GetcalledColorString());
    const QColor extrasColor(GetextrasColorString());
    const QColor notImportedColor("#A0A0A0");

    int matched = 0;
    int shown = 0;
    int labelFromFilename = 0;   // tracks whose chosen Label field is empty (issue #1747)
    QHash<QString,int> byType;

    for (const AppleMusicTrackMeta &track : appleMusicTracks) {
        if (!filter.passes(track)) {
            continue;
        }
        matched++;

        // ...and matching the importer, the Type mapping only speaks up when a field is chosen
        const QString type = showTypeField ? filter.typeOf(track) : QString();
        if (showTypeField) {
            byType[type]++;
        }

        // Counted for every matching track, not just the listed ones, so the tally below is a
        //   tally of the library rather than of the first few hundred rows.
        const AppleMusicLabel trackLabel = showLabelField ? filter.labelOf(track) : AppleMusicLabel();
        if (showLabelField && trackLabel.isEmpty()) {
            labelFromFilename++;
        }

        if (shown >= kApplePreviewMaxRows) {
            continue;
        }

        QStringList cells;
        cells << (!showTypeField     ? QString("\u2014")            // no Type field chosen: unchanged
                  : type.isEmpty()   ? QString("(not imported)")
                                     : type);
        if (showLabelField) {
            // Spelled the way the song table's Label column spells it: label + " " + number.
            cells << (trackLabel.isEmpty()
                          ? QString("(from filename)")
                          : (trackLabel.label + " " + trackLabel.labelnum + trackLabel.labelnum_extra).simplified());
        }
        for (const QString &fieldKey : std::as_const(fieldKeys)) {
            // An empty cell is already legible as "this track has no value for that field", and
            //   spelling it out would read like a value someone actually typed, as well as
            //   sorting among the real ones instead of where blanks belong.
            cells << appleMusicFieldValue(track, fieldKey);
        }

        // Color the row by its Type, exactly as songTable does, so a track that came out the
        //   wrong Type is something you SEE rather than something you have to read for.
        QColor rowColor;                       // stays invalid when there is nothing to say
        if (!showTypeField) {
            // no Type field chosen: these keep whatever they have today, so don't imply a Type
        } else if (type == "patter") {
            rowColor = patterColor;
        } else if (type == "singing") {
            rowColor = singingColor;
        } else if (type == "called") {
            rowColor = calledColor;
        } else if (type == "extras") {
            rowColor = extrasColor;
        } else {
            rowColor = notImportedColor;       // maps to "Don't import"
        }

        table->insertRow(shown);
        for (int col = 0; col < cells.count(); ++col) {
            QTableWidgetItem *item = new QTableWidgetItem(cells[col]);
            item->setToolTip(cells[col]);   // the cell is clamped, the tooltip isn't
            if (rowColor.isValid()) {
                item->setForeground(QBrush(rowColor));
            }
            table->setItem(shown, col, item);
        }
        shown++;
    }

    if (columnsChanged) {
        table->resizeColumnsToContents();
        for (int col = 0; col < table->columnCount(); ++col) {
            table->setColumnWidth(col, qMin(table->columnWidth(col), kApplePreviewMaxColumnWidth));
        }
    }
    table->setSortingEnabled(true);    // re-sorts by whatever column the user last clicked
    table->setUpdatesEnabled(true);
    table->verticalScrollBar()->setValue(savedScroll);

    QLocale locale;
    ui->appleMusicMatchCountLabel->setText(appleMusicBoldItalic(
                                              QString("%1 of the %2 songs in your Apple Music playlists match.")
                                               .arg(locale.toString(matched))
                                               .arg(locale.toString((int)appleMusicTracks.size()))));
    ui->appleMusicMatchCountLabel->setToolTip("");

    QStringList typeParts;
    const char *types[] = { "patter", "singing", "called", "extras" };
    for (const char *type : types) {
        if (byType.value(type) > 0) {
            typeParts << QString("%1 %2").arg(locale.toString(byType.value(type))).arg(type);
        }
    }
    if (byType.value("") > 0) {
        typeParts << QString("%1 not imported").arg(locale.toString(byType.value("")));
    }

    QString summary;
    if (matched == 0) {
        summary = appleMusicBoldItalic("No tracks match.");
    } else {
        // the tally is bold italic; the asides after it are not
        summary = appleMusicBoldItalic(typeParts.isEmpty()
                                           ? QString("%1 matching tracks.").arg(locale.toString(matched))
                                           : typeParts.join(", ") + ".");
        // runs of spaces collapse in rich text, so space the asides out with non-breaking ones
        if (!showTypeField) {
            summary += "&nbsp;&nbsp; No Type field chosen, so these keep the Type column and color they have now.";
        }
        if (showLabelField && labelFromFilename > 0) {
            summary += QString("&nbsp;&nbsp; %1 have no %2, so their Label comes from the filename.")
                           .arg(locale.toString(labelFromFilename))
                           .arg(appleMusicFieldDisplay(labelFieldKey));
        }
        if (matched > shown) {
            summary += QString("&nbsp;&nbsp; Showing the first %1.").arg(locale.toString(shown));
        }
    }
    ui->appleMusicPreviewSummaryLabel->setText(summary);
}

// -------------------------------------------------------------------
void PreferencesDialog::on_enableAppleMusicCheckbox_toggled(bool /* checked */)
{
    if (!appleMusicSetupDone) {
        return;
    }
    loadAppleMusicLibraryIfNeeded();
    appleMusicSettingsChanged();
}

void PreferencesDialog::on_appleMusicCopyTypesButton_clicked()
{
    // Most people's iTunes vocabulary won't match their folder names, but when it does this
    //   saves retyping.  These are deliberately separate preferences: the Music Types tab's
    //   lists double as folder names in the Music Directory (see loadMusicList()).
    ui->lineEditAppleMusicTypePatter->setText(ui->lineEditMusicTypePatter->text());
    ui->lineEditAppleMusicTypeSinging->setText(ui->lineEditMusicTypeSinging->text());
    ui->lineEditAppleMusicTypeCalled->setText(ui->lineEditMusicTypeCalled->text());
    ui->lineEditAppleMusicTypeExtras->setText(ui->lineEditMusicTypeExtras->text());
}
