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

// MainWindow: song tags -- adding, editing and removing tags on songs.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QMenu>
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
#include "songlistmodel.h"

using namespace std;



// END OF PLAYLIST SECTION ================

void MainWindow::changeTagOnPathToMP3(QString pathToMP3, QString tag, bool add) {
    // QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
    SongSetting settings;
    songSettings.loadSettings(pathToMP3, settings);

    QStringList tags;
    QString oldTags;
    if (settings.isSetTags())
    {
        oldTags = settings.getTags();
        tags = oldTags.split(" ");
        songSettings.removeTags(oldTags); // remove all the tags
    }

    if (add && !tags.contains(tag)) {
         // modify: add a tag
        tags.append(tag);
    }

    if (!add) {
        // modify: remove a tag
        int i = tags.indexOf(tag);
        if (i >= 0) {
            tags.removeAt(i);
        }
    }
    settings.setTags(tags.join(" "));
    // qDebug() << "changeTagOnPathToMP3" << settings;
    songSettings.saveSettings(pathToMP3, settings); // and put back the modified tags
}

void MainWindow::changeTagOnCurrentSongSelection(QString tag, bool add)
{
    int row = selectedSongRow();
    if (row >= 0) {
        // exactly 1 row was selected (good)
        QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        QStringList tags;
        QString oldTags;
        if (settings.isSetTags())
        {
            oldTags = settings.getTags();
            tags = oldTags.split(" ");
            songSettings.removeTags(oldTags);
        }

        // if (add && !tags.contains(tag, Qt::CaseInsensitive))
        if (add && !tags.contains(tag))
            tags.append(tag);
        if (!add)
        {
            // int i = tags.indexOf(tag, Qt::CaseInsensitive);
            int i = tags.indexOf(tag);
            if (i >= 0)
                tags.removeAt(i);
        }
        settings.setTags(tags.join(" "));
        songSettings.saveSettings(pathToMP3, settings);

        // extract the text color of the title
        QString title1 = getTitleColText(ui->songTable, row); // e.g. "<span style=\"color: #7963ff;\">'Cuda NEW</span>"
        static QRegularExpression re("^<span style=[\"]color: (.*?);");
        QRegularExpressionMatch match = re.match(title1);

        QString theOriginalColor = "";
        if (match.hasMatch()) {
            theOriginalColor = match.captured(1);
        }

        QString title = getTitleColTitle(ui->songTable, row);
        // we know for sure that this item is selected (because that's how we got here), so let's highlight text color accordingly
        QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));

        dynamic_cast<QLabel*>(ui->songTable->cellWidget(row,kTitleCol))->setText(titlePlusTags);
    }
}

void MainWindow::removeAllTagsFromSongRow(int row) {
    if (row >= 0) {
        // exactly 1 row was selected (good)
        QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        // QStringList tags;
        QString oldTags;
        if (settings.isSetTags())
        {
            oldTags = settings.getTags();
            // tags = oldTags.split(" ");
            songSettings.removeTags(oldTags);
        }

        QString newtags = "";
        songSettings.removeTags(oldTags);
        settings.setTags(newtags);
        songSettings.saveSettings(pathToMP3, settings);
        songSettings.addTags(newtags);

        // we know for sure that this item is selected (because that's how we got here), so let's highlight text color accordingly

        // extract the text color of the title
        QString title1 = getTitleColText(ui->songTable, row); // e.g. "<span style=\"color: #7963ff;\">'Cuda NEW</span>"
        static QRegularExpression re("^<span style=[\"]color: (.*?);");
        QRegularExpressionMatch match = re.match(title1);

        QString theOriginalColor = "";
        if (match.hasMatch()) {
            theOriginalColor = match.captured(1);
        }

        // then, put the title back, with the original color, but without the tags
        QString title = getTitleColTitle(ui->songTable, row);
        QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));
        dynamic_cast<QLabel*>(ui->songTable->cellWidget(row,kTitleCol))->setText(titlePlusTags);
    }
}


void MainWindow::removeAllTagsFromSong()
{
    int row = selectedSongRow();  // from THIS row
    removeAllTagsFromSongRow(row);
}

void MainWindow::editTags()
{
    int row = selectedSongRow();
    if (row >= 0) {
        // exactly 1 row was selected (good)
        QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        QString tags;
        bool ok(false);
        QString title = getTitleColTitle(ui->songTable, row);
        if (settings.isSetTags()) {
            tags = settings.getTags();
        }

        // dialog needs to be bigger, so we have to do all this...
        QString newtags;
        QInputDialog *dialog = new QInputDialog();
        setDynamicPropertyRecursive(dialog, "theme", currentThemeString);

        dialog->setWindowTitle("Edit Tags for '" + title + "'");
        dialog->setInputMode(QInputDialog::TextInput);
        dialog->setLabelText("Note: separate tags by spaces.\n");
        dialog->setTextValue(tags);
        dialog->resize(500,200);
        dialog->exec();

        ok = dialog->result();

        if (ok) {
            newtags = dialog->textValue();
            songSettings.removeTags(tags);
            settings.setTags(newtags);
            songSettings.saveSettings(pathToMP3, settings);
            songSettings.addTags(newtags);

            // extract the text color of the title
            QString title1 = getTitleColText(ui->songTable, row); // e.g. "<span style=\"color: #7963ff;\">'Cuda NEW</span>"
            static QRegularExpression re("^<span style=[\"]color: (.*?);");
            QRegularExpressionMatch match = re.match(title1);

            QString theOriginalColor = "";
            if (match.hasMatch()) {
                theOriginalColor = match.captured(1);
            }

            // we know for sure that this item is selected (because that's how we got here), so let's highlight text color accordingly
            QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));
            dynamic_cast<QLabel*>(ui->songTable->cellWidget(row,kTitleCol))->setText(titlePlusTags);
        }
    }
    else {
        // more than 1 row or no rows at all selected (BAD)
    }
}

// Path-based wrapper for playlist context menu --------
// Helper function to update songTable row if the song is visible there
void MainWindow::updateSongTableRowForPath(QString pathToMP3) {
    // Find and update the row in songTable if this song is visible
    for (int row = 0; row < ui->songTable->rowCount(); row++) {
        QString rowPath = ui->songTable->item(row, kPathCol)->data(Qt::UserRole).toString();
        if (rowPath == pathToMP3) {
            // Found it - update the title column with new tags
            SongSetting settings;
            songSettings.loadSettings(pathToMP3, settings);

            QString title1 = getTitleColText(ui->songTable, row);
            static QRegularExpression re("^<span style=[\"]color: (.*?);");
            QRegularExpressionMatch match = re.match(title1);

            QString theOriginalColor = "";
            if (match.hasMatch()) {
                theOriginalColor = match.captured(1);
            }

            QString title = getTitleColTitle(ui->songTable, row);
            QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));
            dynamic_cast<QLabel*>(ui->songTable->cellWidget(row, kTitleCol))->setText(titlePlusTags);
            break;
        }
    }
}

void MainWindow::editTagsForPath(QString pathToMP3) {
    // Works identically to editTags() but accepts path parameter
    SongSetting settings;
    songSettings.loadSettings(pathToMP3, settings);
    QString tags;
    bool ok(false);

    if (settings.isSetTags()) {
        tags = settings.getTags();
    }

    QString newtags;
    QInputDialog *dialog = new QInputDialog();
    setDynamicPropertyRecursive(dialog, "theme", currentThemeString);

    dialog->setWindowTitle("Edit Tags");
    dialog->setInputMode(QInputDialog::TextInput);
    dialog->setLabelText("Note: separate tags by spaces.\n");
    dialog->setTextValue(tags);
    dialog->resize(500,200);
    dialog->exec();

    ok = dialog->result();

    if (ok) {
        newtags = dialog->textValue();
        songSettings.removeTags(tags);
        settings.setTags(newtags);
        songSettings.saveSettings(pathToMP3, settings);
        songSettings.addTags(newtags);

        // Refresh both playlists and songTable
        refreshAllPlaylists();
        updateSongTableRowForPath(pathToMP3);
    }
}

void MainWindow::changeTagForPath(QString pathToMP3, QString tag, bool add) {
    // Works identically to changeTagOnCurrentSongSelection() but accepts path parameter
    SongSetting settings;
    songSettings.loadSettings(pathToMP3, settings);
    QStringList tags;
    QString oldTags;

    if (settings.isSetTags()) {
        oldTags = settings.getTags();
        tags = oldTags.split(" ");
        songSettings.removeTags(oldTags);
    }

    if (add && !tags.contains(tag))
        tags.append(tag);
    if (!add) {
        int i = tags.indexOf(tag);
        if (i >= 0)
            tags.removeAt(i);
    }

    settings.setTags(tags.join(" "));
    songSettings.saveSettings(pathToMP3, settings);
    songSettings.addTags(tags.join(" "));

    // Refresh both playlists and songTable
    refreshAllPlaylists();
    updateSongTableRowForPath(pathToMP3);
}

void MainWindow::removeAllTagsForPath(QString pathToMP3) {
    // Works identically to removeAllTagsFromSongRow() but accepts path parameter
    SongSetting settings;
    songSettings.loadSettings(pathToMP3, settings);
    QString oldTags;

    if (settings.isSetTags()) {
        oldTags = settings.getTags();
        songSettings.removeTags(oldTags);
    }

    QString newtags = "";
    songSettings.removeTags(oldTags);
    settings.setTags(newtags);
    songSettings.saveSettings(pathToMP3, settings);
    songSettings.addTags(newtags);

    // Refresh both playlists and songTable
    refreshAllPlaylists();
    updateSongTableRowForPath(pathToMP3);
}

// #1782: add one tag to, remove one tag from, or remove all tags from many songs at once.
//   Unlike calling changeTagForPath() in a loop, this saves everything in one transaction and
//   refreshes the palette slots and the songTable only once, so it stays fast on big selections.
void MainWindow::changeTagsForPaths(const QStringList &paths, BulkTagOp op, const QString &tag) {
    QSet<QString> changedPaths;

    songSettings.beginBulkUpdate();
    for (const auto &pathToMP3 : paths) {
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);

        QString oldTags;
        if (settings.isSetTags()) {
            oldTags = settings.getTags();
        }
        QStringList tags = oldTags.split(" ", Qt::SkipEmptyParts);

        switch (op) {
        case BulkTagOp::AddTag:
            if (tags.contains(tag)) continue;  // already has it, leave the song alone
            tags.append(tag);
            break;
        case BulkTagOp::RemoveTag:
            if (!tags.contains(tag)) continue;
            tags.removeAll(tag);
            break;
        case BulkTagOp::RemoveAllTags:
            if (tags.isEmpty()) continue;
            tags.clear();
            break;
        }

        QString newTags = tags.join(" ");
        songSettings.removeTags(oldTags);  // keep the tag counts (which feed the Tags menus) in step
        settings.setTags(newTags);
        songSettings.saveSettings(pathToMP3, settings);
        if (!newTags.isEmpty()) {
            songSettings.addTags(newTags);
        }
        changedPaths.insert(pathToMP3);
    }
    songSettings.endBulkUpdate();

    if (changedPaths.isEmpty()) {
        return;
    }

    refreshAllPlaylists();

    // update the title (with its tags) of every changed song that is visible in the songTable
    static QRegularExpression re("^<span style=[\"]color: (.*?);");
    for (int row = 0; row < ui->songTable->rowCount(); row++) {
        QString rowPath = ui->songTable->item(row, kPathCol)->data(Qt::UserRole).toString();
        if (!changedPaths.contains(rowPath)) {
            continue;
        }
        SongSetting settings;
        songSettings.loadSettings(rowPath, settings);

        QRegularExpressionMatch match = re.match(getTitleColText(ui->songTable, row));
        QString theOriginalColor = match.hasMatch() ? match.captured(1) : "";

        QString title = getTitleColTitle(ui->songTable, row);
        QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));
        dynamic_cast<QLabel*>(ui->songTable->cellWidget(row, kTitleCol))->setText(titlePlusTags);
    }
}

// #1782: the tag items for a context menu with 2+ songs selected (songTable or a palette slot)
void MainWindow::addMultiSongTagActions(QMenu *menu, const QStringList &paths) {
    QString these = "these " + QString::number(paths.count()) + " songs";

    // which tags are on at least one of the selected songs?
    QSet<QString> tagsInSelection;
    for (const auto &pathToMP3 : paths) {
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        if (settings.isSetTags()) {
            const QStringList songTags = settings.getTags().split(" ", Qt::SkipEmptyParts);
            for (const auto &t : songTags) {
                tagsInSelection.insert(t);
            }
        }
    }

    menu->addSeparator();

    // ADD TAG ----------
    QMenu *addMenu = menu->addMenu("Add Tag to " + these);
    addMenu->setProperty("theme", currentThemeString);

    QStringList allTags(songSettings.getTagColors().keys());
    allTags.sort(Qt::CaseInsensitive);
    for (const auto &tagUntrimmed : allTags) {
        QString tag(tagUntrimmed.trimmed());
        if (tag.isEmpty()) continue;
        addMenu->addAction(tag, this, [this, paths, tag]() {
            changeTagsForPaths(paths, BulkTagOp::AddTag, tag);
        });
    }
    addMenu->addSeparator();
    addMenu->addAction("New Tag...", this, [this, paths, these]() {
        QInputDialog dialog;
        setDynamicPropertyRecursive(&dialog, "theme", currentThemeString);
        dialog.setWindowTitle("Add New Tag to " + these);
        dialog.setInputMode(QInputDialog::TextInput);
        dialog.setLabelText("Tag name (no spaces):\n");
        dialog.resize(500, 200);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        QString tag = dialog.textValue().trimmed();
        if (tag.isEmpty()) {
            return;
        }
        if (tag.contains(QRegularExpression("\\s"))) {
            // tags are stored space-separated, so "Christmas Songs" would silently become two tags
            QMessageBox::warning(this, "Add New Tag",
                                 "Tag names cannot contain spaces.\n\nTry e.g. \"" +
                                 tag.simplified().replace(" ", "_") + "\" instead.");
            return;
        }
        changeTagsForPaths(paths, BulkTagOp::AddTag, tag);
    });

    // REMOVE TAG / REMOVE ALL TAGS ----------
    if (!tagsInSelection.isEmpty()) {
        QMenu *removeMenu = menu->addMenu("Remove Tag from " + these);
        removeMenu->setProperty("theme", currentThemeString);

        QStringList selectionTags(tagsInSelection.values());
        selectionTags.sort(Qt::CaseInsensitive);
        for (const auto &tag : selectionTags) {
            removeMenu->addAction(tag, this, [this, paths, tag]() {
                changeTagsForPaths(paths, BulkTagOp::RemoveTag, tag);
            });
        }

        menu->addAction("Remove all Tags from " + these, this, [this, paths]() {
            changeTagsForPaths(paths, BulkTagOp::RemoveAllTags);
        });
    }
}
