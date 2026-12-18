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

// THE CUESHEET NEXT TO THE MUSIC TAB --------------------------------------------------------
//
// The Music tab has a splitter (splitterMusicCuesheet): the player, the palette and the song
//   table on the left, and a panel (musicCuesheetPanel) on the right that shows the cuesheet
//   of the loaded song while it plays.
//
// There is only ONE cuesheet view, ui->textBrowserCueSheet.  It lives in the Cuesheet tab, and
//   while the Music tab is showing it is moved into the panel; switching to the Cuesheet tab
//   moves it back.  So zoom, auto-scroll, the 2-column layout and editing all keep working
//   exactly as before, with no second document to keep in step.
//
// View > Show Cuesheet in Music Tab hides the panel (and leaves the view in the Cuesheet tab).
//   The panel's visibility and the splitter position are kept in the preferences.

#include "globaldefines.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"

#include <QBoxLayout>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollBar>
#include <QGraphicsEffect>
#include <QPainter>
#include <QToolButton>

// THE CUESHEET AT NIGHT -----------------------------------------------------------------------
// Cuesheets are cream pages with red headers and pink lyrics, from cuesheet2.css.  Those colors
//   can't change in the document: the cuesheet editor reads them back (the blue channel encodes
//   the kind of text, see FG_BG_to_type()) and saves by them.  So in the Dark theme the PICTURE is
//   changed instead, as it is drawn: the lightness of every pixel is turned around with its hue
//   kept (cream -> dark, black -> white, pink -> dark rose), reds become the theme's amber, and
//   the page itself becomes the Dark panel color.  Only while the cuesheet is locked: unlocked
//   for editing, it shows its real colors, which the style buttons match.
class CuesheetNightEffect : public QGraphicsEffect
{
public:
    explicit CuesheetNightEffect(QObject *parent = nullptr)
        : QGraphicsEffect(parent)
    {
    }

protected:
    void draw(QPainter *painter) override
    {
        QPoint offset;
        const QPixmap pixmap = sourcePixmap(Qt::DeviceCoordinates, &offset, NoPad);
        if (pixmap.isNull()) {
            return;
        }
        QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < image.height(); y++) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); x++) {
                line[x] = night(line[x]);
            }
        }
        painter->save();
        painter->setWorldTransform(QTransform());
        painter->drawImage(offset, image);
        painter->restore();
    }

private:
    static QRgb night(QRgb c)
    {
        int r = qRed(c), g = qGreen(c), b = qBlue(c);
        if (r == 0xFF && g == 0xFF && b == 0xE0) {
            return qRgba(0x0f, 0x12, 0x16, qAlpha(c)); // the cream page: the Dark panel color
        }
        // lightness inversion that keeps hue and saturation: L' = 1 - L
        const int shift = 255 - qMax(r, qMax(g, b)) - qMin(r, qMin(g, b));
        r = qBound(0, r + shift, 255);
        g = qBound(0, g + shift, 255);
        b = qBound(0, b + shift, 255);
        // reds (headers, and the rose the pink lyrics turned into) take the amber hue
        if (r > 24 && g * 3 < r && b * 3 < r) {
            g = r * 65 / 100;
            b = r * 14 / 100;
        }
        // pure blues (the artist) would vanish on the dark page: a light sky blue instead
        if (b > 24 && r * 3 < b && g * 3 < b) {
            r = b * 47 / 100;
            g = b * 72 / 100;
        }
        return qRgba(r, g, b, qAlpha(c));
    }
};

// the box layout (anywhere under root) that directly holds w, or nullptr
static QBoxLayout *boxLayoutHolding(QLayout *root, QWidget *w)
{
    if (root == nullptr) {
        return nullptr;
    }
    if (root->indexOf(w) >= 0) {
        return qobject_cast<QBoxLayout *>(root);
    }
    for (int i = 0; i < root->count(); i++) {
        if (QBoxLayout *found = boxLayoutHolding(root->itemAt(i)->layout(), w)) {
            return found;
        }
    }
    return nullptr;
}

void MainWindow::initMusicCuesheetPanel()
{
    // remember where the cuesheet view lives in the Cuesheet tab, so it can be put back there
    cuesheetHomeLayout = boxLayoutHolding(ui->CuesheetTab->layout(), ui->textBrowserCueSheet);
    cuesheetHomeIndex = cuesheetHomeLayout ? cuesheetHomeLayout->indexOf(ui->textBrowserCueSheet) : -1;

    // the panel's header: which cuesheet this is, the font size, and a way to the editor
    QWidget *header = new QWidget(ui->musicCuesheetPanel);
    header->setObjectName("musicCuesheetHeader");
    QHBoxLayout *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(10, 6, 6, 6);
    headerLayout->setSpacing(4);

    musicCuesheetTitle = new QLabel(header);
    musicCuesheetTitle->setObjectName("musicCuesheetTitle");
    musicCuesheetTitle->setTextFormat(Qt::PlainText);
    musicCuesheetTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // elide, don't widen the panel
    headerLayout->addWidget(musicCuesheetTitle, 1);

    auto addHeaderButton = [&](const QString &text, const QString &tip) {
        QToolButton *b = new QToolButton(header);
        b->setText(text);
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        headerLayout->addWidget(b);
        return b;
    };
    QToolButton *smaller = addHeaderButton("A−", "Smaller cuesheet text");
    QToolButton *bigger = addHeaderButton("A+", "Bigger cuesheet text");
    QToolButton *edit = addHeaderButton("Edit…", "Open this cuesheet in the Cuesheet tab");
    connect(smaller, &QToolButton::clicked, this, [this] { adjustCuesheetFontOffset(-2); });
    connect(bigger, &QToolButton::clicked, this, [this] { adjustCuesheetFontOffset(+2); });
    connect(edit, &QToolButton::clicked, this, [this] {
        for (int i = 0; i < ui->tabWidget->count(); i++) {
            if (ui->tabWidget->tabText(i) == CUESHEET_TAB_NAME) {
                ui->tabWidget->setCurrentIndex(i);
                break;
            }
        }
    });

    ui->musicCuesheetPanelLayout->addWidget(header);
    updateMusicCuesheetPanelHeader(QString());

    // the splitter: the music side gets the room, and stretches when the window grows
    ui->splitterMusicCuesheet->setStretchFactor(0, 1);
    ui->splitterMusicCuesheet->setStretchFactor(1, 0);
    ui->musicCuesheetPanel->setMinimumWidth(260);

    // View > Show Cuesheet in Music Tab
    actionShowCuesheetInMusicTab = new QAction("Show Cuesheet in Music Tab", this);
    actionShowCuesheetInMusicTab->setCheckable(true);
    actionShowCuesheetInMusicTab->setChecked(prefsManager.GetshowCuesheetInMusicTab());
    ui->menuView->addSeparator();
    ui->menuView->addAction(actionShowCuesheetInMusicTab);
    connect(actionShowCuesheetInMusicTab, &QAction::toggled, this, [this](bool on) {
        prefsManager.SetshowCuesheetInMusicTab(on);
        showMusicCuesheetPanel(on);
        placeCuesheetViewForTab(ui->tabWidget->tabText(ui->tabWidget->currentIndex()));
    });
    showMusicCuesheetPanel(prefsManager.GetshowCuesheetInMusicTab());

    // the cuesheet at night (see CuesheetNightEffect): off while unlocked for editing
    cuesheetNightEffect = new CuesheetNightEffect(this);
    ui->textBrowserCueSheet->viewport()->setGraphicsEffect(cuesheetNightEffect);
    connect(ui->pushButtonEditLyrics, &QPushButton::toggled, this, [this] { updateCuesheetNightLook(); });
    updateCuesheetNightLook();
}

void MainWindow::updateCuesheetNightLook()
{
    if (cuesheetNightEffect != nullptr) {
        cuesheetNightEffect->setEnabled(prefsManager.GetactiveTheme() == "Dark" && !ui->pushButtonEditLyrics->isChecked());
    }
}

// The top row of the Music tab is what limits how narrow its left side can get: the player
//   (blobFrame, 480 in the .ui), tempo/pitch, VU, EQ and the clock add up to 960 pixels.  With
//   the cuesheet beside it, the player may get narrower, so the cuesheet gets its quarter of
//   the window even on a laptop screen.  Nothing is hidden: all the controls stay.
void MainWindow::showMusicCuesheetPanel(bool on)
{
    static const int playerMinWidthAlone = ui->blobFrame->minimumWidth();
    ui->blobFrame->setMinimumWidth(on ? 380 : playerMinWidthAlone);
    ui->musicCuesheetPanel->setVisible(on);
}

// called on every tab change: the cuesheet view goes to the panel on the Music tab, and home
//   to the Cuesheet tab there.  Other tabs don't show it, so it just stays where it is.
void MainWindow::placeCuesheetViewForTab(const QString &tabName)
{
    if (cuesheetHomeLayout == nullptr) {
        return; // not set up (yet)
    }
    QWidget *view = ui->textBrowserCueSheet;
    bool wantPanel = (tabName == "Music") && actionShowCuesheetInMusicTab && actionShowCuesheetInMusicTab->isChecked();
    bool wantHome = (tabName == CUESHEET_TAB_NAME) || (tabName == "Music" && !wantPanel);

    // moving the view must not move what the user is reading
    int scroll = ui->textBrowserCueSheet->verticalScrollBar()->value();

    if (wantPanel && view->parentWidget() != ui->musicCuesheetPanel) {
        ui->musicCuesheetPanelLayout->addWidget(view, 1);
    } else if (wantHome && view->parentWidget() == ui->musicCuesheetPanel) {
        cuesheetHomeLayout->insertWidget(cuesheetHomeIndex, view, 1);
    } else {
        return;
    }
    view->show();
    ui->textBrowserCueSheet->verticalScrollBar()->setValue(scroll);
}

// the header names the cuesheet that is showing (or says there is none)
void MainWindow::updateMusicCuesheetPanelHeader(const QString &cuesheetFilename)
{
    if (musicCuesheetTitle == nullptr) {
        return;
    }
    if (cuesheetFilename.isEmpty()) {
        musicCuesheetTitle->setText("No cuesheet");
        musicCuesheetTitle->setToolTip(QString());
    } else {
        musicCuesheetTitle->setText(QFileInfo(cuesheetFilename).completeBaseName());
        musicCuesheetTitle->setToolTip(cuesheetFilename);
    }
}

// the splitter position is kept as "left,right" in the preferences, like the other splitters
void MainWindow::restoreMusicCuesheetSplitter()
{
    QList<int> sizes;
    const QString saved = prefsManager.GetMusicTabCuesheetSplitterPosition();
    for (const QString &part : saved.split(",", Qt::SkipEmptyParts)) {
        sizes.append(part.toInt());
    }
    // QSplitter doesn't scale sizes that don't add up to its width proportionally (it squeezes
    //   the first widget to its minimum), so turn whatever was saved into a fraction of the
    //   width it has now
    int total = 0;
    for (int s : ui->splitterMusicCuesheet->sizes()) {
        total += s;
    }
    double cuesheetFraction = 0.27; // about a quarter of the width for the cuesheet
    if (sizes.size() == 2 && sizes[0] > 0 && sizes[1] > 0) {
        cuesheetFraction = static_cast<double>(sizes[1]) / (sizes[0] + sizes[1]);
    }
    int cuesheetWidth = static_cast<int>(total * cuesheetFraction);
    ui->splitterMusicCuesheet->setSizes({total - cuesheetWidth, cuesheetWidth});
}

void MainWindow::saveMusicCuesheetSplitter()
{
    if (!ui->musicCuesheetPanel->isVisible()) {
        return; // hidden: its size is 0, keep the last real one
    }
    QStringList parts;
    for (int s : ui->splitterMusicCuesheet->sizes()) {
        parts << QString::number(s);
    }
    prefsManager.SetMusicTabCuesheetSplitterPosition(parts.join(","));
}
