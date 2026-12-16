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

// The phone remote control (issue #44): starts and stops RemoteControlServer with the
//   Preferences > Advanced setting, carries out its commands, and feeds it the status the
//   phone shows.  The server itself, and its tests, know nothing about MainWindow.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "mainwindow_internal.h"
#include "remotecontrolserver.h"
#include "remotepairingdialog.h"
#include "ui_mainwindow.h"

#include <QFile>
#include <QJsonObject>
#include <QMessageBox>
#include <QTimer>

// The token, made on first use and kept in the settings.
static QByteArray remoteControlToken(PreferencesManager &prefs)
{
    QByteArray token = prefs.GetremoteControlToken().toLatin1();
    if (token.isEmpty()) {
        token = RemoteControlServer::newToken();
        prefs.SetremoteControlToken(QString::fromLatin1(token));
    }
    return token;
}

void MainWindow::setupRemoteControl()
{
    QAction *pair = new QAction(tr("Pair Remote Control..."), this);
    ui->menuMusic->addSeparator();
    ui->menuMusic->addAction(pair);
    connect(pair, &QAction::triggered, this, &MainWindow::showRemotePairingDialog);

    applyRemoteControlSetting();
}

void MainWindow::applyRemoteControlSetting()
{
    const bool wanted = prefsManager.GetremoteControlEnabled();
    const bool running = remoteControlServer && remoteControlServer->isRunning();
    if (wanted == running) {
        return;
    }

    if (!wanted) {
        remoteStatusTimer->stop();
        delete remoteControlServer;
        remoteControlServer = nullptr;
        return;
    }

    QFile page(":/remote/index.html");
    if (!page.open(QIODevice::ReadOnly)) {
        qWarning() << "Remote control: the page is missing from the resources";
        return;
    }
    remoteControlServer = new RemoteControlServer(remoteControlToken(prefsManager), page.readAll(), this);
    if (!remoteControlServer->start(static_cast<quint16>(prefsManager.GetremoteControlPort()))) {
        delete remoteControlServer;
        remoteControlServer = nullptr;
        QMessageBox::warning(this, tr("Remote Control"),
                             tr("The remote control could not start: no free network port between %1 and %2.")
                                 .arg(RemoteControlServer::MIN_PORT)
                                 .arg(RemoteControlServer::MAX_PORT));
        return;
    }
    prefsManager.SetremoteControlPort(remoteControlServer->port());
    connect(remoteControlServer, &RemoteControlServer::commandReceived, this, &MainWindow::handleRemoteCommand);

    if (!remoteStatusTimer) {
        remoteStatusTimer = new QTimer(this);
        connect(remoteStatusTimer, &QTimer::timeout, this, &MainWindow::updateRemoteStatus);
    }
    updateRemoteStatus();
    remoteStatusTimer->start(500);
}

void MainWindow::handleRemoteCommand(const QString &command)
{
    if (command == "playPause") {
        on_playButton_clicked();
    } else if (command == "fadeOut") {
        actionFadeOutAndPause();
    } else if (command == "volumeUp") {
        on_actionVolume_Up_triggered();
    } else if (command == "volumeDown") {
        on_actionVolume_Down_triggered();
    } else if (command == "tempoUp") {
        actionTempoPlus();
    } else if (command == "tempoDown") {
        actionTempoMinus();
    } else if (command == "pitchUp") {
        on_actionPitch_Up_triggered();
    } else if (command == "pitchDown") {
        on_actionPitch_Down_triggered();
    } else if (command == "nextSong") {
        loadAdjacentSong(1);
    } else if (command == "previousSong") {
        loadAdjacentSong(-1);
    }
    updateRemoteStatus(); // answer the next poll with the new state
}

void MainWindow::updateRemoteStatus()
{
    if (!remoteControlServer) {
        return;
    }
    QJsonObject status;
    const bool loaded = !currentSongTitle.isEmpty();
    status["title"] = currentSongTitle;
    status["type"] = loaded ? currentSongTypeName : QString();
    if (cBass) {
        cBass->StreamGetPosition();
        status["playing"] = loaded && !cBass->isPaused();
        status["position"] = loaded ? cBass->Current_Position : 0.0;
        status["length"] = loaded ? cBass->FileLength : 0.0;
    }
    status["volume"] = static_cast<int>(currentVolume);
    status["tempo"] = ui->tempoLabel->text();
    status["pitch"] = currentPitch;

    svgClock *clock = ui->theSVGClock;
    status["patterSeconds"] = clock->typeTracker.currentPatterLength();
    status["breakSeconds"] = clock->typeTracker.currentBreakLength();
    status["patterAlarmSeconds"] = clock->patterLengthTimerEnabled ? clock->patterLengthAlarmMinutes * 60 : 0;

    remoteControlServer->setStatus(status);
}

void MainWindow::showRemotePairingDialog()
{
    if (!prefsManager.GetremoteControlEnabled()) {
        if (QMessageBox::question(this, tr("Remote Control"),
                                  tr("The phone remote control is off. Turn it on?\n\n"
                                     "(Preferences > Advanced > Phone remote control)")) != QMessageBox::Yes) {
            return;
        }
        prefsManager.SetremoteControlEnabled(true);
        applyRemoteControlSetting();
    }
    if (!remoteControlServer) {
        return; // could not start; applyRemoteControlSetting() said why
    }

    RemotePairingDialog dialog(RemoteControlServer::candidateAddresses(), remoteControlServer->port(),
                               remoteControlServer->token(), this);
    connect(&dialog, &RemotePairingDialog::newTokenRequested, this, [this, &dialog]() {
        const QByteArray token = RemoteControlServer::newToken();
        prefsManager.SetremoteControlToken(QString::fromLatin1(token));
        remoteControlServer->setToken(token);
        dialog.setToken(token);
    });
    dialog.exec();
}
