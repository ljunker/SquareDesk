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

// MainWindow: the SD menu actions (view options, colors, numbers, genders, levels)
//   and the SD and Reference tab setup.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QAction>        // for the QActions customTreeWidgetMenuRequested() holds on to
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"

#if defined(USE_QWEBENGINE)
#include "src/communicator.h"
#endif

using namespace std;



// ---------------------------------------------
void MainWindow::initReftab() {
    static QRegularExpression re1("reference/0[0-9][0-9]\\.[a-zA-Z0-9'\\- ]+\\.txt$", QRegularExpression::CaseInsensitiveOption);

    documentsTab = new QTabWidget();

    // Items in the Reference tab are sorted, and are ordered by an optional 3 digits: 1 X X then a dot, then the tabname, then .txt/pdf
    QString referencePath = musicRootPath + "/reference";
    QDir dir(referencePath);
    dir.setFilter(QDir::Files | QDir::Dirs | QDir::NoSymLinks | QDir::NoDotAndDotDot);
    dir.setSorting(QDir::Name);

    QFileInfoList list = dir.entryInfoList();

    // FOR EACH FILE IN /REFERENCE
    for (int i = 0; i < list.size(); ++i) {
        QFileInfo fileInfo = list.at(i);
        QString filename = fileInfo.absoluteFilePath();
//        qDebug() << "filename: " << filename;

        QFileInfo info1(filename);
        QString tabname;
        bool HTMLfolderExists = false;
        QString whichHTM = "";
        if (info1.isDir()) {
            QFileInfo info2(filename + "/index.html");
            if (info2.exists()) {
//                qDebug() << "    FOUND INDEX.HTML";
                tabname = filename.split("/").last();
                static QRegularExpression re1("^1[0-9][0-9]\\.");
                tabname.remove(re1);  // 101.foo/index.html -> "foo"
                HTMLfolderExists = true;
                whichHTM = "/index.html";
            } else {
                QFileInfo info3(filename + "/index.htm");
                if (info3.exists()) {
//                    qDebug() << "    FOUND INDEX.HTM";
                    tabname = filename.split("/").last();
                    static QRegularExpression re2("^1[0-9][0-9]\\.");
                    tabname.remove(re2);  // 101.foo/index.htm -> "foo"
                    HTMLfolderExists = true;
                    whichHTM = "/index.htm";
                }
            }
            if (HTMLfolderExists) {
                SDWebView *newView = new SDWebView();
                webViews.append(newView);

                QString indexFileURL = "file://" + filename + whichHTM;   // UNIX-like OS's only need one slash.

                newView->setUrl(QUrl(indexFileURL));
#if defined(USE_QWEBENGINE)
                newView->page()->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);  // allow index.html to access 3P remote website
#endif
                documentsTab->addTab(newView, tabname);
            }

        } else if ((filename.endsWith(".txt",  Qt::CaseInsensitive) ||
                    filename.endsWith(".htm",  Qt::CaseInsensitive) ||
                    filename.endsWith(".html", Qt::CaseInsensitive)) &&   // ends in .{txt,htm,html}, AND
//                   QRegExp("reference/0[0-9][0-9]\\.[a-zA-Z0-9' ]+\\.txt$", Qt::CaseInsensitive).indexIn(filename) == -1) {  // is not a Dance Program file in /reference
            filename.indexOf(re1) == -1) {
//                qDebug() << "    FOUND TXT/HTM/HTML FILE";
                    static QRegularExpression re2(".(txt|htm|html)$", QRegularExpression::CaseInsensitiveOption);
                tabname = filename.split("/").last().remove(re2);
                static QRegularExpression re3("^1[0-9][0-9]\\.");
                tabname.remove(re3);  // 122.bar.txt -> "bar"

                // qDebug() << "    txt/htm/html tabname:" << tabname;

                SDWebView *newView = new SDWebView();
                webViews.append(newView);

                QString indexFileURL = "file://" + filename;   // UNIX-like OS's only need one slash.
//                qDebug() << "    indexFileURL:" << indexFileURL;

                newView->setUrl(QUrl(indexFileURL));
                documentsTab->addTab(newView, tabname);

        } else if (filename.endsWith(".md", Qt::CaseInsensitive)) {  // is not a Dance Program file in /reference
                static QRegularExpression re4(".[Mm][Dd]$");
                tabname = filename.split("/").last().remove(re4);

                SDWebView *newView = new SDWebView();
                webViews.append(newView);

                QFile f1(filename);
                f1.open(QIODevice::ReadOnly | QIODevice::Text);
                QTextStream in(&f1);
                QString html = markdownToHTMLlyrics(in.readAll(), filename);

                // qDebug() << "the HTML:" << html;

                newView->setHtml(html);
                newView->setZoomFactor(1.5);
                documentsTab->addTab(newView, tabname);

        } else if (filename.endsWith(".pdf")) {
//                qDebug() << "PDF FILE DETECTED:" << filename;

                SDWebView *newView = new SDWebView();
                webViews.append(newView);

#if defined(USE_QWEBENGINE)
                QString app_path = qApp->applicationDirPath();
                auto url = QUrl::fromLocalFile(app_path+"/../Resources/minified/web/viewer.html");  // point at the viewer
//                qDebug() << "    Viewer URL:" << url;

                QDir dir(app_path+"/../Resources/minified/web/");
                QString pdf_path = dir.relativeFilePath(filename);  // point at the file to be viewed (relative!)
//                qDebug() << "    pdf_path: " << pdf_path;

                Communicator *m_communicator = new Communicator(this);
                m_communicator->setUrl(pdf_path);

                QWebChannel * channel = new QWebChannel(this);
                channel->registerObject(QStringLiteral("communicator"), m_communicator);

                newView->page()->setWebChannel(channel);
                newView->load(url);
#else
                // WKWebView displays PDFs natively; no pdf.js viewer needed (#1791)
                newView->load(QUrl::fromLocalFile(filename));
#endif

//                QString indexFileURL = "file://" + filename;
//                qDebug() << "    indexFileURL:" << indexFileURL;

//                QFileInfo fInfo(filename);
                static QRegularExpression re5(".pdf$");
                tabname = filename.split("/").last().remove(re5);      // get basename, remove .pdf
                static QRegularExpression re6("^1[0-9][0-9]\\.");
                tabname.remove(re6);                         // 122.bar.txt -> "bar"  // remove optional 1##. at front

                documentsTab->addTab(newView, tabname);
        }

    } // for loop, iterating through <musicRoot>/reference

    ui->refGridLayout->addWidget(documentsTab, 0,1);
}

void MainWindow::initSDtab() {
    // SD -------------------------------------------
    copyrightShown = false;  // haven't shown it once yet
}

void MainWindow::sdActionTriggered(QAction * action) {
//    qDebug() << "***** sdActionTriggered()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
//    renderArea->setCoupleColoringScheme(action->text());  // removed: causes crash on Win32, and not needed
    setSDCoupleColoringScheme(action->text());
}

// SD VIEW =====================================
void MainWindow::sdViewActionTriggered(QAction * action) {
    action->setChecked(true);  // check the new one
//    qDebug() << "***** sdViewActionTriggered()" << action << action->isChecked();

//    ui->labelWorkshop->setHidden(true); // DEBUG

    if (action->text() == "Sequence Designer") {
        // turn on thumbnails
        ui->actionFormation_Thumbnails->setChecked(true);
        on_actionFormation_Thumbnails_triggered();

        // SD Output intentionally not touched by this, since it's default is OFF now
        // Can't make the Options/?/Additional/Names size zero, because Names is now used by SD Dance Arranger (manual resize works tho)
        // instead, set Options as current tab
        ui->tabWidgetSDMenuOptions->setCurrentIndex(0);
        ui->actionNormal_3->setChecked(true);
        setSDCoupleNumberingScheme("Numbers");

        ui->tableWidgetCurrentSequence->clearSelection();
//        ui->tableWidgetCurrentSequence->setSelectionMode(QAbstractItemView::ContiguousSelection); // can select any set of contiguous items with SHIFT
        ui->tableWidgetCurrentSequence->setSelectionMode(QAbstractItemView::SingleSelection); // can select any set of contiguous items with SHIFT
        ui->tableWidgetCurrentSequence->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);  // auto set height of rows

        ui->tabWidgetSDMenuOptions->setTabVisible(0, true); // Options
        ui->tabWidgetSDMenuOptions->setTabVisible(1, true); // ?
        ui->tabWidgetSDMenuOptions->setTabVisible(2, true); // Additional

        ui->lineEditSDInput->setVisible(true);  // make SD input field visible
        ui->lineEditSDInput->setFocus(); // put the focus in the SD input field

        ui->label_SD_Resolve->setVisible(true); // show resolve field

        ui->actionShow_Frames->setChecked(false); // hide frames
        on_actionShow_Frames_triggered();

//        ui->labelWorkshop->setText("<B>BAD</B>");
        ui->label_CurrentSequence->setText("<B>Current Sequence");
    } else {
        // Dance Arranger
        ui->actionFormation_Thumbnails->setChecked(false); // these are not shown, but they are still there..., so we can reference them onDoubleClick below
        on_actionFormation_Thumbnails_triggered();

        bool inSDEditMode = ui->lineEditSDInput->isVisible(); // if we're in UNLOCK/EDIT mode, can do Add/Delete Comments
        ui->sdCurrentSequenceTitle->setFrame(inSDEditMode);  // edit is enabled, so show the frame

        ui->tableWidgetCurrentSequence->clearSelection();
        ui->tableWidgetCurrentSequence->setFocus();
        ui->tableWidgetCurrentSequence->setSelectionMode(QAbstractItemView::SingleSelection); // can only select ONE item
        if (ui->tableWidgetCurrentSequence->rowCount() != 0) {
            ui->tableWidgetCurrentSequence->item(0,0)->setSelected(true); // select first item (if there is a first item)
            //on_tableWidgetCurrentSequence_itemDoubleClicked(ui->tableWidgetCurrentSequence->item(0,1)); // double click on first item to render it (kColCurrentSequenceFormation)

            ui->tableWidgetCurrentSequence->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);  // auto set height of rows
        }

        // NOTE: These tabs need to be visible all the time, OR ELSE we get weird crash **in Qt code** when going from SDesk to QtCreator
        ui->tabWidgetSDMenuOptions->setTabVisible(0, true); // Options
        ui->tabWidgetSDMenuOptions->setTabVisible(1, true); // ?
        ui->tabWidgetSDMenuOptions->setTabVisible(2, true); // Additional
        ui->tabWidgetSDMenuOptions->setTabVisible(3, true); // Names

        // We're going to hide the SDInput field when in Dance Arranger mode for now, because if something is typed in here,
        //   I don't want to have to figure out what happens to changes to that sequence (do they get written back to the Fn frame automatically?
        //   Do I need to ask the user, when they Fn to another frame?  etc.).
        // It is OK to have it visible, it just means more work to figure out what to do for the above cases.  For now, it's off.
        ui->lineEditSDInput->setVisible(false);  // hide SD input field // TEMPORARY FIX FIX FIX when "true"
        ui->tableWidgetCurrentSequence->setFocus(); // put the focus in the current sequence pane, where the first one will be bright blue (not gray)

        // ui->label_SD_Resolve->setVisible(false); // hide resolve field // let's NOT hide it, because AL and RLG can't appear in the Current Sequence right now

        ui->actionShow_Frames->setChecked(true); // show frames
        on_actionShow_Frames_triggered();

//        ui->labelWorkshop->setText("<html><head/><body><p><span style=\" font-weight:700; color:#ff0000;\">BAD</span></p></body></html>");
    }
}

// SD Colors, Numbers, and Genders ------------
void MainWindow::sdActionTriggeredColors(QAction * action) {
//    qDebug() << "***** sdActionTriggeredColors()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
    setSDCoupleColoringScheme(action->text());
}

void MainWindow::sdActionTriggeredNumbers(QAction * action) {
//    qDebug() << "***** sdActionTriggeredNumbers()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
    setSDCoupleNumberingScheme(action->text());
}

void MainWindow::sdActionTriggeredGenders(QAction * action) {
//    qDebug() << "***** sdActionTriggeredGenders()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
    setSDCoupleGenderingScheme(action->text());
}

void MainWindow::sdAction2Triggered(QAction * action) {
//    qDebug() << "***** sdAction2Triggered()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
    currentSDKeyboardLevel = action->text().toLower();   // convert to all lower case for SD
    microphoneStatusUpdate();  // update status message, based on new keyboard SD level
}
