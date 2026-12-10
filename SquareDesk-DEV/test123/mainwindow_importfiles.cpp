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

// MainWindow: importing files -- drag and drop onto the window, and
//   Import and Organize Files.

#include "globaldefines.h"

#include <QSet>
#include <QWidget>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"

#include <algorithm>
#include <string>

#include <dirent.h>     // directoryFingerprint() reads directories with readdir() directly:
#include <sys/stat.h>   //   see the measurements in its comment (Issue #1703)

// Custom QTableWidgetItem for numeric sorting
class NumericTableWidgetItem : public QTableWidgetItem {
public:
    NumericTableWidgetItem(const QString &text) : QTableWidgetItem(text) {}

    bool operator<(const QTableWidgetItem &other) const override {
        return text().toInt() < other.text().toInt();
    }
};

// ====================================================================================
#include <QMessageBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QDirIterator>
#include <QDebug>
#include <QDialog>
#include <QVBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QCheckBox>
#include <QSet>
#include <QPushButton>
#include <QPainter>
#include <QHBoxLayout>
#include <QFile>
#include <QMessageBox>

enum CopyAction {
    Ask,
    ReplaceAll,
    SkipAll,
    CancelAll
};

static CopyAction currentCopyAction = Ask;

// Custom QTableWidgetItem for numeric sorting

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        // never accept a MOVE proposed by the Finder -- we only ever COPY the files.
        // Accepting a move makes the Finder think we took ownership of the originals,
        // which can leave it waiting on us (beachball) or animating a "put back". (Issue #1664)
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

QString toTitleCase(const QString& input) {
    QStringList words = input.split(' ', Qt::SkipEmptyParts);
    QStringList titleCaseWords;
    for (const QString& word : words) {
        if (!word.isEmpty()) {
            titleCaseWords.append(word.at(0).toUpper() + word.mid(1).toLower());
        }
    }
    return titleCaseWords.join(' ');
}

QString MainWindow::proposeCanonicalName(QString baseName, bool withLabelNumExtra) {
    QString theLabel, theLabelNum, theLabelNumExtra, theTitle, theShortTitle;
    breakFilenameIntoParts(baseName, theLabel, theLabelNum, theLabelNumExtra, theTitle, theShortTitle);

    QString proposedBaseName;

    if (!baseName.contains("-")) {
        return(baseName); // e.g. "containerwidth" or "foo.png"
    }

    if (!withLabelNumExtra) {
        theLabelNumExtra = "";
    }

    // If title contains "vocal" (case-insensitive, optionally in parens), remove it and suffix label num with "v"
    static QRegularExpression vocalRegex("\\s*\\(?\\bvocal\\b\\)?\\s*", QRegularExpression::CaseInsensitiveOption);
    if (theTitle.contains(vocalRegex)) {
        theTitle.remove(vocalRegex);
        theLabelNumExtra = "v";
    }

    theTitle = toTitleCase(theTitle); // "foo bar" --> "Foo Bar"
    theLabel = theLabel.toUpper();    // "riv" --> "RIV"

    switch (songFilenameFormat) {
        case SongFilenameNameDashLabel:
            // e.g. "Foo Bar - RIV 123"
            proposedBaseName = theTitle + "  " + theLabel + " " + theLabelNum + theLabelNumExtra;
        case SongFilenameBestGuess:
        case SongFilenameLabelDashName:
            // e.g. "RIV 123 - Foo Bar"
            proposedBaseName = theLabel + " " + theLabelNum + theLabelNumExtra + " - " + theTitle;
    }

    return(proposedBaseName);
}

void MainWindow::dropEvent(QDropEvent *event)
{
    const QMimeData *mimeData = event->mimeData();
    if (!mimeData->hasUrls()) {
        return;
    }

    QStringList droppedPaths;
    for (const QUrl &url : mimeData->urls()) {
        droppedPaths.append(url.toLocalFile());
    }

    // Accept the drop (as a COPY, never a move -- see dragEnterEvent) and return
    // BEFORE doing any real work: the Finder blocks (beachball, then crash) until
    // the drop target finishes handling the drag, and it animates the dragged file
    // flying back ("put back") if the drop is never accepted. The import dialog,
    // the copies, and the songTable refresh all run from the event loop AFTER
    // the drag session has completed.
    event->setDropAction(Qt::CopyAction);
    event->accept();

    // NOTE: the delay must NOT be 0ms: on macOS, Qt timers also fire in the runloop's
    // drag-tracking mode, so a 0ms timer can open the modal Import dialog while the
    // drop is still being torn down, re-blocking the Finder behind our dialog.
    QTimer::singleShot(500, this, [this, droppedPaths]() { importFilesFromFinder(droppedPaths); });
}

// importFilesFromFinder(): the music and lyrics files that are checked for copying by default.
//   musicExtensions is also used to tell which copied files are audio.
static const QStringList musicExtensions   = { "mp3", "wav", "m4a", "flac" };
static const QStringList lyricsExtensions  = { "htm", "html", "txt" }; // no pdf or doc files copied

// importFilesFromFinder(): gather all file paths, recursing into directories
static QStringList gatherDroppedFilePaths(const QStringList &droppedPaths)
{
    QStringList allFilePaths;
    for (const QString &path : droppedPaths) {
        QFileInfo fileInfo(path);
        if (fileInfo.isDir()) {
            QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                allFilePaths.append(it.next());
            }
        } else {
            allFilePaths.append(path);
        }
    }
    allFilePaths.sort();
    return allFilePaths;
}

// importFilesFromFinder(): the table of files in the Import dialog
static QTableWidget *makeImportTable(QDialog *dialog)
{
    QTableWidget *table = new QTableWidget(dialog);
    table->setColumnCount(5);
    table->setHorizontalHeaderLabels({"Item", "Original Filename", "Proposed Title (double-click to edit)", "Destination", "Copy"});
    // Set column resize modes
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);        // Item - fixed width
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents); // Original Filename - resize to contents
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);      // Proposed Title - stretch to fill
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Fixed);        // Destination - fixed width
    table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Fixed);        // Copy - fixed width
    // Set fixed column widths
    table->setColumnWidth(0, 50);   // Item
    table->setColumnWidth(3, 150);  // Destination
    table->setColumnWidth(4, 50);   // Copy
    // Disable horizontal scrollbar
    table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    table->verticalHeader()->setVisible(false);

    // Enable zebra striping for alternating row colors
    table->setAlternatingRowColors(true);

    // Make header bold using a stylesheet for reliability
    table->horizontalHeader()->setStyleSheet("QHeaderView::section { font-weight: bold; }");

    return table;
}

// importFilesFromFinder(): "'a'", "'a', and 'b'", "'a', 'b', and 'c'", ...
static QString quotedListInWords(QStringList patterSingingTypesSQ)
{
    QString allTypes;

    // put single quotes around the types, to make them easier to read
    for (int i = 0; i < patterSingingTypesSQ.size(); ++i) {
        patterSingingTypesSQ[i] = "'" + patterSingingTypesSQ[i] + "'";
    }

    // now put in a nice A, B, C, and D format...
    if (patterSingingTypesSQ.count() > 1) {
        // Join all elements except the last one
        allTypes = patterSingingTypesSQ.mid(0, patterSingingTypesSQ.count() - 1).join(", ");
        // Add " and " before the last element
        allTypes += ", and " + patterSingingTypesSQ.last();
    } else if (patterSingingTypesSQ.count() == 1) {
        // Handle the case of a single element
        allTypes = patterSingingTypesSQ.first();
    }

    return allTypes;
}

// importFilesFromFinder(): the icons of the Copy buttons
static QIcon importGreenCheckIcon()
{
    QPixmap checkPixmap(16, 16);
    checkPixmap.fill(Qt::white);
    QPainter checkPainter(&checkPixmap);
    checkPainter.setRenderHint(QPainter::Antialiasing);
    QPen checkPen(Qt::darkGreen, 2);
    checkPainter.setPen(checkPen);
    checkPainter.drawLine(3, 8, 7, 12);
    checkPainter.drawLine(7, 12, 13, 4);
    checkPainter.end();
    return QIcon(checkPixmap);
}

static QIcon importRedXIcon()
{
    QPixmap xPixmap(16, 16);
    xPixmap.fill(Qt::white);
    QPainter xPainter(&xPixmap);
    xPainter.setRenderHint(QPainter::Antialiasing);
    QPen xPen(Qt::red, 2);
    xPainter.setPen(xPen);
    xPainter.drawLine(4, 4, 12, 12);
    xPainter.drawLine(4, 12, 12, 4);
    xPainter.end();
    return QIcon(xPixmap);
}

// importFilesFromFinder(): strike out and grey the text cells of a row that will NOT be copied
static void markImportRowCopied(QTableWidgetItem *itemNumber, QTableWidgetItem *titleItem,
                                QTableWidgetItem *newTitleItem, bool checked)
{
    // Dark grey background color for unchecked/strikethrough rows
    const QColor darkGreyBackground("#A0A0A0"); // RGB(160, 160, 160)

    QFont font;

    font = itemNumber->font();
    font.setStrikeOut(!checked);
    itemNumber->setFont(font);
    itemNumber->setBackground(!checked ? QBrush(darkGreyBackground) : QBrush());

    font = titleItem->font();
    font.setStrikeOut(!checked);
    titleItem->setFont(font);
    titleItem->setBackground(!checked ? QBrush(darkGreyBackground) : QBrush());

    font = newTitleItem->font();
    font.setStrikeOut(!checked);
    newTitleItem->setFont(font);
    newTitleItem->setBackground(!checked ? QBrush(darkGreyBackground) : QBrush());
}

// importFilesFromFinder(): how many rows have their Copy button checked
static int countCheckedImportRows(QTableWidget *table)
{
    int checkedCount = 0;
    for (int r = 0; r < table->rowCount(); ++r) {
        QWidget* w = table->cellWidget(r, 4);
        QPushButton* b = w->findChild<QPushButton*>();
        if (b && b->isChecked()) {
            checkedCount++;
        }
    }
    return checkedCount;
}

void MainWindow::importFilesFromFinder(const QStringList &droppedPaths)
{
    // 1. Gather all file paths, recursing into directories
    QStringList allFilePaths = gatherDroppedFilePaths(droppedPaths);

    // 2. Create the dialog and its components
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Import and Organize Files"));
    // Calculate minimum width to ensure all columns are visible
    int minWidth = 50 + 250 + 250 + 150 + 50 + 20; // sum of column widths + scrollbar
    dialog.setMinimumSize(minWidth, 600);
    dialog.resize(minWidth + 225, 600);  // Default size 225 pixels wider
    QVBoxLayout *layout = new QVBoxLayout(&dialog);

    QTableWidget *table = makeImportTable(&dialog);
    layout->addWidget(table);

    QStringList patterSingingTypes = songTypeNamesForPatter + songTypeNamesForSinging; // no single quotes
    QString allTypes = quotedListInWords(patterSingingTypes); // with single quotes, for the user dialog

    // qDebug() << "noteLabel:" << songTypeNamesForPatter << songTypeNamesForSinging << allTypes;

    QLabel *noteLabel = new QLabel(QString("Note: the NEW tag will be set on files that are copied to: ") + allTypes + ".");
    QFont font = noteLabel->font();
    font.setPointSize(font.pointSize() * 1.0);
    noteLabel->setFont(font);
    noteLabel->setAlignment(Qt::AlignLeft); // Align to the right
    layout->addWidget(noteLabel);

    // Issue #1530: optionally kick off section calculations on the patter files we're about to copy in.
    //   This is a checkbox rather than automatic, because it's a long-running operation, and it's remembered
    //   across restarts of SquareDesk.
    QCheckBox *calcSectionsCheckbox = new QCheckBox(tr("Calculate section info for patter files after copying (about 30 sec per song, runs in the background)"));
    calcSectionsCheckbox->setChecked(prefsManager.GetcalcSectionsOnImport());
    layout->addWidget(calcSectionsCheckbox);

    QDialogButtonBox *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QPushButton *okButton = buttonBox->button(QDialogButtonBox::Ok);
    connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttonBox);

    // 3. Pre-process to find all HTML files for default logic (case-insensitive)
    QSet<QString> htmlBasenames;

    for (const QString &path : allFilePaths) {
        if (path.endsWith(".htm", Qt::CaseInsensitive) || path.endsWith(".html", Qt::CaseInsensitive)) {
            QString baseNameLower = QFileInfo(path).completeBaseName().toLower();
            htmlBasenames.insert(baseNameLower.simplified());
        }
    }

    // 4. Populate the table
    table->setRowCount(0);
    int currentItem = 1;

    QStringList pathsInTable;

    for (const QString &path : allFilePaths) {
        QFileInfo fileInfo(path);
        QString fileName = fileInfo.fileName();
        QString baseName = fileInfo.completeBaseName().replace("%20", " ").replace("_", " ").simplified();
        QString extension = fileInfo.suffix();

        QStringList badExtensions;
        badExtensions << "jpg" << "jpeg" << "xml" << "png" << "thmx";

        if (badExtensions.contains(extension.toLower())) {
            continue; // then skip processing this item
        }

        pathsInTable << path;  // these are the paths that made it into the table

        table->insertRow( table->rowCount() ); // add a row!

        addImportTableRow(table, okButton, currentItem, fileName, baseName, extension, htmlBasenames);

        currentItem++;
    }
    // Column widths are now handled by resize modes

    table->setSortingEnabled(true);
    table->sortByColumn(0, Qt::AscendingOrder);

    // Initial update of OK button text
    okButton->setText(tr("Copy %1 Files").arg(countCheckedImportRows(table)));

    // qDebug() << "pathsInTable" << pathsInTable;

    // 5. Show the dialog and process the result
    if (dialog.exec() == QDialog::Accepted) {
        bool calcSections = calcSectionsCheckbox->isChecked();
        prefsManager.SetcalcSectionsOnImport(calcSections); // remember it for next time (Issue #1530)

        copyImportSelections(table, pathsInTable, patterSingingTypes, calcSections);
    }
    currentCopyAction = Ask; // In all cases, Reset to ASK for next time
}

// importFilesFromFinder(): fill in row currentItem-1 of the Import dialog's table, for one file
void MainWindow::addImportTableRow(QTableWidget *table, QPushButton *okButton, int currentItem,
                                   const QString &fileName, const QString &baseName, const QString &extension,
                                   const QSet<QString> &htmlBasenames)
{
    // Dark grey background color for unchecked/strikethrough rows
    const QColor darkGreyBackground("#A0A0A0"); // RGB(160, 160, 160)

    // Item Number (read-only, numeric sort)
    QTableWidgetItem *itemNumber = new NumericTableWidgetItem(QString::number(currentItem));
    itemNumber->setFlags(itemNumber->flags() & ~Qt::ItemIsEditable);
    itemNumber->setTextAlignment(Qt::AlignHCenter | Qt::AlignVCenter);

    // Original Title (read-only)
    QTableWidgetItem *titleItem = new QTableWidgetItem(fileName);
    titleItem->setFlags(titleItem->flags() & ~Qt::ItemIsEditable);

    // New Title (editable) - includes extension
    QString proposedBaseName = proposeCanonicalName(baseName);
    QString proposedFullName = proposedBaseName + "." + extension.toLower();
    QTableWidgetItem *newTitleItem = new QTableWidgetItem(proposedFullName);
    newTitleItem->setBackground(QColor(255, 255, 224)); // Light yellow to indicate editable

    // Destination (combo box)
    QComboBox *destCombo = new QComboBox();
    // destCombo->addItems({"patter", "singing", "vocals", "lyrics"});

    QStringList destFolders = songTypeNamesForPatter + songTypeNamesForSinging + songTypeNamesForCalled + songTypeNamesForExtras + QStringList("lyrics");
    destCombo->addItems(destFolders); // e.g. patter, hoedown, singing, xtras, lyrics

    destCombo->setCurrentText(defaultImportDestination(baseName, extension, proposedBaseName, htmlBasenames));

    // Set text colors based on destination type (like playlists.cpp:243)
    QColor textCol = importDestinationColor(destCombo->currentText());

    // Apply the color to filename columns
    titleItem->setForeground(QBrush(textCol));
    newTitleItem->setForeground(QBrush(textCol));

    // Connect destination dropdown to update colors when changed
    connect(destCombo, QOverload<const QString &>::of(&QComboBox::currentTextChanged),
            [=](const QString &newType) {
                QColor textCol = importDestinationColor(newType);

                // Update the color of filename columns
                titleItem->setForeground(QBrush(textCol));
                newTitleItem->setForeground(QBrush(textCol));
            });

    // Copy checkbox
    QPushButton *copyButton = new QPushButton();
    copyButton->setCheckable(true);

    copyButton->setFlat(true);
    copyButton->setMinimumSize(24, 24);

    QIcon greenCheckIcon = importGreenCheckIcon();
    QIcon redXIcon = importRedXIcon();

    // copyButton->setIcon(greenCheckIcon);

    if (musicExtensions.contains(extension.toLower()) ||
        lyricsExtensions.contains(extension.toLower())) {
        copyButton->setChecked(true);
    } else {
        copyButton->setChecked(false);
    }

    bool checked = copyButton->isChecked();

    copyButton->setIcon(checked ? greenCheckIcon : redXIcon);
    markImportRowCopied(itemNumber, titleItem, newTitleItem, checked);

    const int currentRow = currentItem - 1;
    connect(copyButton, &QPushButton::toggled, [=](bool checked) {
        copyButton->setIcon(checked ? greenCheckIcon : redXIcon);
        markImportRowCopied(itemNumber, titleItem, newTitleItem, checked);

        // Update background color of cells containing widgets
        if (table->item(currentRow, 3)) {
            table->item(currentRow, 3)->setBackground(!checked ? QBrush(darkGreyBackground) : QBrush());
        }
        if (table->item(currentRow, 4)) {
            table->item(currentRow, 4)->setBackground(!checked ? QBrush(darkGreyBackground) : QBrush());
        }

        // Update OK button text
        okButton->setText(tr("Copy %1 Files").arg(countCheckedImportRows(table)));
    });

    QWidget* widget = new QWidget();
    widget->setStyleSheet("background-color: transparent; border: none;");
    QHBoxLayout* hLayout = new QHBoxLayout(widget);
    hLayout->addWidget(copyButton);
    hLayout->setAlignment(Qt::AlignCenter);
    hLayout->setContentsMargins(0,0,0,0);

    int row = currentItem - 1;
    table->setItem(row, 0, itemNumber);
    table->setItem(row, 1, titleItem);
    table->setItem(row, 2, newTitleItem);

    // Create items for cells that will contain widgets (for background color control)
    QTableWidgetItem *destItem = new QTableWidgetItem();
    destItem->setFlags(destItem->flags() & ~Qt::ItemIsEditable);
    destItem->setBackground(!checked ? QBrush(darkGreyBackground) : QBrush());
    table->setItem(row, 3, destItem);

    QTableWidgetItem *copyItem = new QTableWidgetItem();
    copyItem->setFlags(copyItem->flags() & ~Qt::ItemIsEditable);
    copyItem->setBackground(!checked ? QBrush(darkGreyBackground) : QBrush());
    table->setItem(row, 4, copyItem);

    table->setCellWidget(row, 3, destCombo);
    table->setCellWidget(row, 4, widget);
}

// addImportTableRow(): which folder a dropped file goes to, unless the user changes it
QString MainWindow::defaultImportDestination(const QString &baseName, const QString &extension,
                                             const QString &proposedBaseName, const QSet<QString> &htmlBasenames)
{
    QString defaultPatterFolderName  = songTypeNamesForPatter[0];  // e.g. "patter"
    QString defaultSingingFolderName = songTypeNamesForSinging[0]; // e.g. "singing"
    QString defaultVocalsFolderName  = songTypeNamesForCalled[0];  // e.g. "vocals"
    QString defaultLyricsFolderName  = "lyrics";

    static QRegularExpression vocalPattern("\\d+[Vv]"); // Matches one or more digits followed by 'V' or 'v'

    static QRegularExpression parenRegex("\\(.*\\)");
    QString noExtraName = proposeCanonicalName(baseName.toLower(), false);
    noExtraName.replace(parenRegex,"");
    noExtraName = noExtraName.simplified();
    // qDebug() << baseName << noExtraName << htmlBasenames;

    QStringList noCopyLyricsExtensions;
    noCopyLyricsExtensions << "pdf" << "doc" << "rtf";

    // --- Apply default destination logic ---
    // defaults are the first items on each of the songNamesFor* lists (set by user in Preferences)
    if (extension.toLower() == "htm" || extension.toLower() == "html") {
        return "lyrics";
    } else if (noCopyLyricsExtensions.contains(extension.toLower())) {
        // destCombo->setCurrentText("singing");
        return defaultLyricsFolderName;
        // these will have destination LYRICS, but will default to NO COPY
    } else if (baseName.toLower().contains(vocalPattern) || proposedBaseName.contains(vocalPattern)) {
        // destCombo->setCurrentText("vocals");
        return defaultVocalsFolderName;
    } else if (htmlBasenames.contains(baseName.toLower())) {
        // destCombo->setCurrentText("singing");
        return defaultSingingFolderName;
    } else if (htmlBasenames.contains(noExtraName.toLower())) {
        // e.g. "RIV 123b - Foo Bar"
        // destCombo->setCurrentText("singing");
        return defaultSingingFolderName;
    } else {
        // destCombo->setCurrentText("patter");
        return defaultPatterFolderName;
    }
}

// addImportTableRow(): the text color of a row in the Import dialog, from its destination folder
QColor MainWindow::importDestinationColor(const QString &destination)
{
    QString cType = destination.toLower();
    QColor textCol;
    if (songTypeNamesForExtras.contains(cType)) {
        textCol = QColor(extrasColorString);
    }
    else if (songTypeNamesForPatter.contains(cType)) {
        textCol = QColor(patterColorString);
    }
    else if (songTypeNamesForSinging.contains(cType)) {
        textCol = QColor(singingColorString);
    }
    else if (songTypeNamesForCalled.contains(cType)) {
        textCol = QColor(calledColorString);
    } else {
        textCol = QColor(extrasColorString); // default fallback
    }
    return textCol;
}

// importFilesFromFinder(): the user said OK, so copy the checked files to their destinations
void MainWindow::copyImportSelections(QTableWidget *table, const QStringList &pathsInTable,
                                      const QStringList &patterSingingTypes, bool calcSections)
{
    // qDebug() << "--- Begin Import Selections ---";

    // Our own copies must NOT trigger the FileWatcher's debounce + full rescan --
    // we update the pathStacks and songTable incrementally ourselves below,
    // which is much faster (Issue #1664). The re-enable timer is started AFTER
    // the copy loop, because the "File Exists" dialog can hold the loop open
    // for longer than the timer's 5s window.
    filewatcherIsTemporarilyDisabled = true;

    QStringList copiedFilePaths;       // everything actually copied (music AND cuesheets)
    QStringList patterFilesToSegment;  // just the patter audio files, for section calculations (Issue #1530)
    for (int i = 0; i < table->rowCount(); ++i) {
        QWidget* w = table->cellWidget(i, 4);
        QPushButton* b = w->findChild<QPushButton*>();

        if (b && b->isChecked()) {
            QString originalPath = pathsInTable.at(i);
            QString newTitleFromTable = table->item(i, 2)->text();
            QComboBox *combo = static_cast<QComboBox*>(table->cellWidget(i, 3));
            QString dest = combo->currentText();

            QString finalPath = musicRootPath + "/" + dest + "/" + newTitleFromTable;

            // qDebug() << "COPYING "
            //          << "From:" << originalPath
            //          << "To:" << finalPath;

            bool cancelAll = false;
            bool didCopy = copyOneImportedFile(originalPath, finalPath, cancelAll);
            if (cancelAll) {
                break; // Exit the loop
            }

            if (didCopy) {
                copiedFilePaths << finalPath;

                // Issue #1530: remember the patter AUDIO files, so we can calculate section info on them below.
                //   NOTE: dest is one of the user's own patter folder names (from Preferences), not necessarily "patter".
                //   NOTE: cuesheets and other non-audio files dropped into a patter folder must NOT be segmented.
                if (calcSections &&
                    songTypeNamesForPatter.contains(dest, Qt::CaseInsensitive) &&
                    musicExtensions.contains(QFileInfo(finalPath).suffix().toLower())) {
                    patterFilesToSegment << finalPath;
                }
            }

            // qDebug() << "FOO:" << didCopy << patterSingingTypes << dest;
            if (didCopy && (patterSingingTypes.contains(dest))) {
                // qDebug() << "didCopy, so set the NEW tag on" << finalPath;
                changeTagOnPathToMP3(finalPath, QString("NEW"), true); // add the NEW tag to the copied file
            }
        }
    }
    // qDebug() << "--- End Import Selections ---";

    fileWatcherDisabledTimer->start(std::chrono::milliseconds(5000)); // re-enable the FileWatcher after the dust settles

    if (!copiedFilePaths.isEmpty()) {
        // add the just-copied files to the pathStacks and refresh the songTable right
        // now, so they are searchable immediately -- no FileWatcher full rescan needed (Issue #1664)
        addFilesToPathStacks(copiedFilePaths);
    }

    // Issue #1530: calculate section info on the patter files we just copied in.  No confirmation
    //   dialog here -- the checkbox in the Import dialog above WAS the confirmation.  This runs in
    //   the background, with progress shown in the status bar by on_UIUpdateTimerTick().
    if (!patterFilesToSegment.isEmpty()) {
        if (vampFuture.isRunning()) {
            // Can't add to a run that's already going, and the status bar is showing that run's progress,
            //   so tell the user plainly that these files were NOT included.
            QMessageBox msgBox;
            msgBox.setText(tr("Section calculations are already in progress, so section info was NOT calculated for the files just imported."));
            msgBox.setIcon(QMessageBox::Information);
            msgBox.setInformativeText(tr("When the current calculations are done, select the new songs, then right-click and choose 'Calculate Section Info for these songs...'."));
            msgBox.exec();
        } else {
            startSectionEstimation(patterFilesToSegment);
        }
    }
}

// copyImportSelections(): copy one file, asking the user what to do if the destination exists.
//   Returns true if the file was copied.  Sets cancelAll if the user cancelled the whole import.
bool MainWindow::copyOneImportedFile(const QString &originalPath, const QString &finalPath, bool &cancelAll)
{
    bool didCopy = false;

    // --- File Copying Logic ---
    if (QFile::exists(finalPath)) {
        if (currentCopyAction == Ask) {
            QMessageBox msgBox;
            msgBox.setWindowTitle(tr("File Exists"));
            msgBox.setText(tr("The file \"%1\" already exists. What do you want to do?").arg(QFileInfo(finalPath).fileName()));
            msgBox.setInformativeText(tr("Source:\n%1\n\nDestination:\n%2").arg(originalPath).arg(finalPath));
            msgBox.setIcon(QMessageBox::Question);

            QPushButton *replaceButton = msgBox.addButton(tr("Replace"), QMessageBox::AcceptRole);
            QPushButton *skipButton = msgBox.addButton(tr("Skip"), QMessageBox::RejectRole);
            QPushButton *cancelButton = msgBox.addButton(tr("Cancel"), QMessageBox::DestructiveRole);
            QPushButton *replaceAllButton = msgBox.addButton(tr("Replace All"), QMessageBox::AcceptRole);
            QPushButton *skipAllButton = msgBox.addButton(tr("Skip All"), QMessageBox::RejectRole);

            msgBox.setDefaultButton(replaceButton);
            msgBox.exec();

            if (msgBox.clickedButton() == replaceButton) {
                currentCopyAction = Ask; // Reset for next time if not "All"
                QFile::remove(finalPath);
                removeSectionInfoForPath(finalPath); // the audio changed, so the cached section info is stale (Issue #1530)
                QFile::copy(originalPath, finalPath);
                didCopy = true;
            } else if (msgBox.clickedButton() == skipButton) {
                currentCopyAction = Ask; // Reset for next time if not "All"
                // Do nothing, effectively skipping
            } else if (msgBox.clickedButton() == cancelButton) {
                currentCopyAction = CancelAll;
                cancelAll = true; // Exit the loop
            } else if (msgBox.clickedButton() == replaceAllButton) {
                currentCopyAction = ReplaceAll;
                QFile::remove(finalPath);
                removeSectionInfoForPath(finalPath); // the audio changed, so the cached section info is stale (Issue #1530)
                QFile::copy(originalPath, finalPath);
                didCopy = true;
            } else if (msgBox.clickedButton() == skipAllButton) {
                currentCopyAction = SkipAll;
                // Do nothing, effectively skipping
            }
        } else if (currentCopyAction == ReplaceAll) {
            QFile::remove(finalPath);
            removeSectionInfoForPath(finalPath); // the audio changed, so the cached section info is stale (Issue #1530)
            QFile::copy(originalPath, finalPath);
            didCopy = true;
        } else if (currentCopyAction == SkipAll) {
            // Do nothing, effectively skipping
        } else if (currentCopyAction == CancelAll) {
            cancelAll = true; // Exit the loop
        }
    } else {
        // File does not exist, just copy
        QFile::copy(originalPath, finalPath);
        didCopy = true;
    }

    return didCopy;
}

void MainWindow::on_actionImport_and_Organize_Files_triggered()
{
    QMessageBox::information(
        this,
        tr("Import and Organize Files"),
        tr("To import files, drag and drop them from the Finder onto the main window.")
    );
}
