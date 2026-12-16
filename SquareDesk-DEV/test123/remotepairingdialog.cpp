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

#include "remotepairingdialog.h"

#include "remotecontrolserver.h"
#include "remoteqrcode.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

RemotePairingDialog::RemotePairingDialog(const QList<QHostAddress> &addresses, quint16 port,
                                         const QByteArray &token, QWidget *parent)
    : QDialog(parent)
    , m_addresses(addresses)
    , m_port(port)
    , m_token(token)
{
    setWindowTitle(tr("Pair Remote Control"));

    auto *layout = new QVBoxLayout(this);

    auto *intro = new QLabel(tr("Connect the phone to the same network as this Mac (e.g. the Mac on your "
                                "iPhone's Personal Hotspot), then scan this code with the phone's camera. "
                                "In Safari, use Share &gt; Add to Home Screen to keep the remote one tap away."),
                             this);
    intro->setWordWrap(true);
    intro->setTextFormat(Qt::RichText);
    layout->addWidget(intro);

    if (m_addresses.isEmpty()) {
        auto *none = new QLabel(tr("<b>This Mac has no network address a phone could reach.</b> "
                                   "Join a Wi-Fi network or your phone's hotspot, then open this dialog again."),
                                this);
        none->setWordWrap(true);
        layout->addWidget(none);
    } else {
        m_addressBox = new QComboBox(this);
        for (const QHostAddress &a : std::as_const(m_addresses)) {
            m_addressBox->addItem(a.toString());
        }
        m_addressBox->setVisible(m_addresses.size() > 1);
        m_addressBox->setToolTip(tr("This Mac has several network addresses; pick the one on the phone's network."));
        connect(m_addressBox, &QComboBox::currentIndexChanged, this, &RemotePairingDialog::refresh);
        layout->addWidget(m_addressBox);

        m_qrLabel = new QLabel(this);
        m_qrLabel->setAlignment(Qt::AlignCenter);
        layout->addWidget(m_qrLabel);

        m_urlLabel = new QLabel(this);
        m_urlLabel->setAlignment(Qt::AlignCenter);
        m_urlLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(m_urlLabel);
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *newCode = buttons->addButton(tr("New Code..."), QDialogButtonBox::ResetRole);
    newCode->setToolTip(tr("Makes a new code. Phones paired with the old one stop working."));
    connect(newCode, &QPushButton::clicked, this, [this]() {
        if (QMessageBox::question(this, tr("New Code"),
                                  tr("Make a new pairing code? Phones paired with the current code stop "
                                     "working until they scan the new one.")) == QMessageBox::Yes) {
            emit newTokenRequested();
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    refresh();
}

void RemotePairingDialog::setToken(const QByteArray &token)
{
    m_token = token;
    refresh();
}

void RemotePairingDialog::refresh()
{
    if (!m_addressBox) {
        return;
    }
    const QHostAddress address = m_addresses.value(m_addressBox->currentIndex());
    const QString url = RemoteControlServer::pairingUrl(address, m_port, m_token);
    m_urlLabel->setText(url);

    const QImage code = makeQrCode(url);
    if (code.isNull()) {
        m_qrLabel->setText(tr("Open this address on the phone:"));
        return;
    }
    // Scale by a whole number so every module stays sharp, and add a white quiet zone.
    constexpr int target = 260;
    const int scale = qMax(1, target / code.width());
    const int quiet = 4 * scale;
    QImage framed(code.width() * scale + 2 * quiet, code.height() * scale + 2 * quiet, QImage::Format_RGB32);
    framed.fill(Qt::white);
    QPainter painter(&framed);
    painter.drawImage(QRect(quiet, quiet, code.width() * scale, code.height() * scale), code);
    painter.end();
    m_qrLabel->setPixmap(QPixmap::fromImage(framed));
}
