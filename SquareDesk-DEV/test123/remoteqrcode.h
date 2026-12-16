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

#ifndef REMOTEQRCODE_H
#define REMOTEQRCODE_H

#include <QImage>
#include <QString>

// A QR code for text, one pixel per module, black on white, with at most a narrow margin (the
//   caller adds the quiet zone), for the remote control's pairing dialog (issue #44).
//   On macOS it comes from Core Image's
//   CIQRCodeGenerator (remoteqrcode_mac.mm).  Elsewhere it returns a null image, and the
//   dialog shows only the URL (remoteqrcode_other.cpp).
QImage makeQrCode(const QString &text);

#endif // REMOTEQRCODE_H
