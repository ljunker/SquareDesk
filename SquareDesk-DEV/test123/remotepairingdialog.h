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

#ifndef REMOTEPAIRINGDIALOG_H
#define REMOTEPAIRINGDIALOG_H

#include <QByteArray>
#include <QDialog>
#include <QHostAddress>
#include <QList>

class QComboBox;
class QLabel;

// Music > Pair Remote Control... (issue #44): the QR code and URL a phone opens to become a
//   remote control.  The dialog only shows; making a new token is up to the caller, through
//   the newTokenRequested() signal and setToken().
class RemotePairingDialog : public QDialog
{
    Q_OBJECT

public:
    RemotePairingDialog(const QList<QHostAddress> &addresses, quint16 port, const QByteArray &token,
                        QWidget *parent = nullptr);

    void setToken(const QByteArray &token);

signals:
    void newTokenRequested();

private:
    void refresh();

    QList<QHostAddress> m_addresses;
    quint16 m_port;
    QByteArray m_token;
    QComboBox *m_addressBox = nullptr;
    QLabel *m_qrLabel = nullptr;
    QLabel *m_urlLabel = nullptr;
};

#endif // REMOTEPAIRINGDIALOG_H
