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

#ifndef REMOTECONTROLSERVER_H
#define REMOTECONTROLSERVER_H

#include <QByteArray>
#include <QHostAddress>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#ifdef Q_OS_LINUX
#include <QtHttpServer/QHttpServer>
#include <QtHttpServer/QHttpServerRequest>
#include <QtHttpServer/QHttpServerResponse>
#else
#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#endif

class QTcpServer;

// The remote control (issue #44): a small web server on the local network, so that a phone can
//   control playback while the caller walks around the hall.  Typical setup: the Mac is on the
//   iPhone's personal hotspot, and the iPhone opens http://<Mac's address>:<port>/?t=<token>.
//
// Unlike EmbeddedServer (Taminations, localhost only), this one listens on every IPv4 interface.
//   Every API request has to carry the pairing token in the X-Remote-Token header; the token is
//   128 random bits, shown to the user only as a QR code and URL in the pairing dialog.  Because
//   the token travels in a header and not in a cookie, and there are no CORS headers, a web page
//   in some browser on the network cannot send commands either.
//
// The class knows nothing about MainWindow: commands come out as the commandReceived() signal,
//   and the status the page shows goes in through setStatus().
class RemoteControlServer : public QObject
{
    Q_OBJECT

public:
    // 8930-8979 is EmbeddedServer's range; this one sits right after it.
    static constexpr quint16 MIN_PORT = 8980;
    static constexpr quint16 MAX_PORT = 8989;

    // page: the HTML of the remote control page (the app passes :/remote/index.html).
    RemoteControlServer(const QByteArray &token, const QByteArray &page, QObject *parent = nullptr);
    ~RemoteControlServer() override;

    // Listens on preferredPort if it is free and in range (so that a bookmark on the phone stays
    //   valid), else on the first free port in MIN_PORT..MAX_PORT.
    bool start(quint16 preferredPort = 0);
    void stop();
    bool isRunning() const;
    quint16 port() const { return m_port; }

    void setToken(const QByteArray &token) { m_token = token; }
    QByteArray token() const { return m_token; }

    // The JSON that GET /api/status returns.
    void setStatus(const QJsonObject &status) { m_status = status; }

    // The commands the page may send; anything else is refused with 400.
    static const QStringList &commands();

    // A new pairing token: 128 random bits from the system generator, as 32 hex digits.
    static QByteArray newToken();

    // The IPv4 addresses a phone could reach us at, best first: the iPhone hotspot subnet
    //   (172.20.10.0/28), then other private networks, then the rest.  Loopback, link-local and
    //   point-to-point (VPN) addresses are left out.
    static QList<QHostAddress> candidateAddresses();
    static QList<QHostAddress> sortCandidates(const QList<QHostAddress> &addresses);

    // What the QR code encodes.
    static QString pairingUrl(const QHostAddress &address, quint16 port, const QByteArray &token);

signals:
    void commandReceived(const QString &command);

private:
    QHttpServerResponse handlePage(const QHttpServerRequest &request) const;
    QHttpServerResponse handleStatus(const QHttpServerRequest &request) const;
    QHttpServerResponse handleCommand(const QHttpServerRequest &request);
    bool hasValidToken(const QByteArray &presented) const;
    static QHttpServerResponse respond(const QByteArray &body, const QByteArray &mimeType,
                                       QHttpServerResponder::StatusCode status);

    QHttpServer *m_server = nullptr;
    QTcpServer *m_tcpServer = nullptr;
    QByteArray m_token;
    QByteArray m_page;
    QJsonObject m_status;
    quint16 m_port = 0;
};

#endif // REMOTECONTROLSERVER_H
