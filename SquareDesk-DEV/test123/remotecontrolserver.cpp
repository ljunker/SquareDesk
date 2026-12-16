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

#include "remotecontrolserver.h"

#include <QHttpHeaders>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QUrl>
#include <QUrlQuery>
#include <QtGlobal>

#include <algorithm>
#include <array>

namespace {

// Shown at / without a valid token, e.g. when someone types the address by hand.
const QByteArray kPairingHint =
    "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
    "<title>SquareDesk Remote</title></head>"
    "<body style=\"font-family:-apple-system,sans-serif;background:#111;color:#eee;padding:2em\">"
    "<h1>SquareDesk Remote</h1>"
    "<p>Please scan the QR code in SquareDesk: Music &gt; Pair Remote Control&hellip;</p>"
    "</body></html>";

} // namespace

RemoteControlServer::RemoteControlServer(const QByteArray &token, const QByteArray &page, QObject *parent)
    : QObject(parent)
    , m_token(token)
    , m_page(page)
{
}

RemoteControlServer::~RemoteControlServer()
{
    stop();
}

const QStringList &RemoteControlServer::commands()
{
    static const QStringList list = {
        "playPause",
        "fadeOut",
        "volumeUp",
        "volumeDown",
        "tempoUp",
        "tempoDown",
        "pitchUp",
        "pitchDown",
        "nextSong",
        "previousSong",
    };
    return list;
}

bool RemoteControlServer::isRunning() const
{
    return m_tcpServer && m_tcpServer->isListening();
}

bool RemoteControlServer::start(quint16 preferredPort)
{
    if (m_server) {
        return isRunning();
    }

    m_server = new QHttpServer(this);
    m_server->route("/", QHttpServerRequest::Method::Get,
                    [this](const QHttpServerRequest &request) { return handlePage(request); });
    m_server->route("/api/status", QHttpServerRequest::Method::Get,
                    [this](const QHttpServerRequest &request) { return handleStatus(request); });
    m_server->route("/api/command", QHttpServerRequest::Method::Post,
                    [this](const QHttpServerRequest &request) { return handleCommand(request); });

    QList<quint16> ports;
    if (preferredPort >= MIN_PORT && preferredPort <= MAX_PORT) {
        ports << preferredPort;
    }
    for (quint16 p = MIN_PORT; p <= MAX_PORT; ++p) {
        if (p != preferredPort) {
            ports << p;
        }
    }

    for (quint16 p : ports) {
        m_tcpServer = new QTcpServer(this);
        if (m_tcpServer->listen(QHostAddress::AnyIPv4, p) && m_server->bind(m_tcpServer)) {
            m_port = p;
            return true;
        }
        delete m_tcpServer;
        m_tcpServer = nullptr;
    }

    qWarning() << "Remote control: no free port between" << MIN_PORT << "and" << MAX_PORT;
    delete m_server;
    m_server = nullptr;
    return false;
}

void RemoteControlServer::stop()
{
    // The listening socket first, so the port is free when this returns.
    delete m_tcpServer;
    delete m_server;
    m_server = nullptr;
    m_tcpServer = nullptr;
    m_port = 0;
}

// Compares in constant time, so the response time says nothing about how much of a guess
//   was right.  An empty stored token matches nothing.
bool RemoteControlServer::hasValidToken(const QByteArray &presented) const
{
    if (m_token.isEmpty() || presented.size() != m_token.size()) {
        return false;
    }
    unsigned char diff = 0;
    for (qsizetype i = 0; i < m_token.size(); ++i) {
        diff |= static_cast<unsigned char>(presented[i] ^ m_token[i]);
    }
    return diff == 0;
}

QHttpServerResponse RemoteControlServer::respond(const QByteArray &body, const QByteArray &mimeType,
                                                 QHttpServerResponder::StatusCode status)
{
    QHttpServerResponse response(mimeType, body, status);
    QHttpHeaders headers = response.headers();
    headers.replaceOrAppend(QHttpHeaders::WellKnownHeader::CacheControl, "no-store");
    headers.replaceOrAppend("X-Content-Type-Options", "nosniff");
    headers.replaceOrAppend("Referrer-Policy", "no-referrer"); // keep the token out of Referer
    response.setHeaders(headers);
    return response;
}

QHttpServerResponse RemoteControlServer::handlePage(const QHttpServerRequest &request) const
{
    const QByteArray token = QUrlQuery(request.url()).queryItemValue("t").toUtf8();
    if (!hasValidToken(token)) {
        return respond(kPairingHint, "text/html; charset=utf-8", QHttpServerResponder::StatusCode::Ok);
    }
    return respond(m_page, "text/html; charset=utf-8", QHttpServerResponder::StatusCode::Ok);
}

QHttpServerResponse RemoteControlServer::handleStatus(const QHttpServerRequest &request) const
{
    if (!hasValidToken(request.value("X-Remote-Token"))) {
        return respond("{\"error\":\"unauthorized\"}", "application/json",
                       QHttpServerResponder::StatusCode::Unauthorized);
    }
    return respond(QJsonDocument(m_status).toJson(QJsonDocument::Compact), "application/json",
                   QHttpServerResponder::StatusCode::Ok);
}

QHttpServerResponse RemoteControlServer::handleCommand(const QHttpServerRequest &request)
{
    if (!hasValidToken(request.value("X-Remote-Token"))) {
        return respond("{\"error\":\"unauthorized\"}", "application/json",
                       QHttpServerResponder::StatusCode::Unauthorized);
    }
    const QString command = QJsonDocument::fromJson(request.body()).object().value("command").toString();
    if (!commands().contains(command)) {
        return respond("{\"error\":\"unknown command\"}", "application/json",
                       QHttpServerResponder::StatusCode::BadRequest);
    }
    emit commandReceived(command);
    return respond("{\"ok\":true}", "application/json", QHttpServerResponder::StatusCode::Ok);
}

QByteArray RemoteControlServer::newToken()
{
    std::array<quint32, 4> words{};
    QRandomGenerator::system()->fillRange(words.data(), words.size());
    return QByteArray(reinterpret_cast<const char *>(words.data()), sizeof(words)).toHex();
}

QList<QHostAddress> RemoteControlServer::sortCandidates(const QList<QHostAddress> &addresses)
{
    auto rank = [](const QHostAddress &a) {
        if (a.isInSubnet(QHostAddress("172.20.10.0"), 28)) {
            return 0; // iPhone personal hotspot
        }
        if (a.isInSubnet(QHostAddress("192.168.0.0"), 16) || a.isInSubnet(QHostAddress("10.0.0.0"), 8) ||
            a.isInSubnet(QHostAddress("172.16.0.0"), 12)) {
            return 1;
        }
        return 2;
    };

    QList<QHostAddress> result;
    for (const QHostAddress &a : addresses) {
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() && !a.isLinkLocal() &&
            !result.contains(a)) {
            result << a;
        }
    }
    std::stable_sort(result.begin(), result.end(),
                     [&](const QHostAddress &x, const QHostAddress &y) { return rank(x) < rank(y); });
    return result;
}

QList<QHostAddress> RemoteControlServer::candidateAddresses()
{
    // Point-to-point interfaces are VPN tunnels and the like; a phone cannot reach us there.
    QList<QHostAddress> addresses;
    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack) || flags.testFlag(QNetworkInterface::IsPointToPoint)) {
            continue;
        }
        const QList<QNetworkAddressEntry> entries = iface.addressEntries();
        for (const QNetworkAddressEntry &entry : entries) {
            addresses << entry.ip();
        }
    }
    return sortCandidates(addresses);
}

QString RemoteControlServer::pairingUrl(const QHostAddress &address, quint16 port, const QByteArray &token)
{
    return QString("http://%1:%2/?t=%3").arg(address.toString()).arg(port).arg(QString::fromLatin1(token));
}
