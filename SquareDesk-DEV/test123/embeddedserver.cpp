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

#include "embeddedserver.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkInterface>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QLoggingCategory>
#include <QHostAddress>
#include <QHttpHeaders>
#include <QUrl>
#include <QDebug>

EmbeddedServer::EmbeddedServer(QObject *parent)
    : EmbeddedServer(QCoreApplication::applicationDirPath() + "/../Resources/Taminations/web", parent)
{
}

EmbeddedServer::EmbeddedServer(const QString &webRoot, QObject *parent)
    : QObject(parent)
    , m_server(nullptr)
    , m_tcpServer(nullptr)
    , m_webRoot(webRoot)
    , m_port(0)
{
}

EmbeddedServer::~EmbeddedServer()
{
    stop();
}

bool EmbeddedServer::isRunning() const
{
    return m_tcpServer && m_tcpServer->isListening();
}

bool isPortAvailable(quint16 port) {
    // Test IPv4
    QTcpSocket testSocketV4;
    testSocketV4.connectToHost(QHostAddress::LocalHost, port);  // IPv4
    bool ipv4Available = !testSocketV4.waitForConnected(100);
    testSocketV4.disconnectFromHost();

    // Test IPv6
    QTcpSocket testSocketV6;
    testSocketV6.connectToHost(QHostAddress::LocalHostIPv6, port);  // IPv6
    bool ipv6Available = !testSocketV6.waitForConnected(100);
    testSocketV6.disconnectFromHost();

    // Port is only available if both are free
    return ipv4Available && ipv6Available;
}

bool EmbeddedServer::start()
{
    if (m_server && m_tcpServer) {
        qWarning() << "Server is already running";
        return false;
    }
    
    // Verify web root exists
    QDir webDir(m_webRoot);
    if (!webDir.exists()) {
        qCritical() << "Web root directory does not exist:" << m_webRoot;
        return false;
    }
    
    // Check if index.html exists
    if (!QFile::exists(m_webRoot + "/index.html")) {
        qCritical() << "index.html not found in web root:" << m_webRoot;
        return false;
    }
    
    m_server = new QHttpServer(this);
    m_tcpServer = new QTcpServer(this);
    
    setupRoutes();
    
    // In your server startup code:
    for (quint16 port = MIN_PORT; port <= MAX_PORT; ++port) {
        // First check if port is actually available
        if (!isPortAvailable(port)) {
            // qInfo() << "Port" << port << "is already in use, skipping";
            continue;
        }

        if (m_tcpServer->listen(QHostAddress::LocalHost, port)) {
            if (m_server->bind(m_tcpServer)) {
                m_port = port;
                // qInfo() << "Server started on http://localhost:" << m_port;
                return true;
            } else {
                m_tcpServer->close();
            }
        }
    }

    qCritical() << "Failed to start server on any port between" << MIN_PORT << "and" << MAX_PORT;
    delete m_server;
    delete m_tcpServer;
    m_server = nullptr;
    m_tcpServer = nullptr;
    return false;
}

void EmbeddedServer::stop()
{
    if (m_tcpServer) {
        m_tcpServer->close();
        delete m_tcpServer;
        m_tcpServer = nullptr;
    }
    if (m_server) {
        delete m_server;
        m_server = nullptr;
    }
    m_port = 0;
    qInfo() << "Server stopped";
}

QString EmbeddedServer::getServerUrl() const
{
    if (!m_tcpServer || !m_tcpServer->isListening()) {
        return QString();
    }
    return QString("http://localhost:%1").arg(m_port);
}

void EmbeddedServer::setupRoutes()
{
    // Route for root path
    m_server->route("/", [this](const QHttpServerRequest &request) {
        return handleRequest(request);
    });
    
    // Route for any path with single parameter
    m_server->route("/<arg>", [this](const QString &path, const QHttpServerRequest &request) {
        Q_UNUSED(path);
        return handleRequest(request);
    });
    
    // Route for paths with multiple segments (like /js/app.js, /css/style.css, etc.)
    m_server->route("/<arg>/<arg>", [this](const QString &path1, const QString &path2, const QHttpServerRequest &request) {
        Q_UNUSED(path1);
        Q_UNUSED(path2);
        return handleRequest(request);
    });
    
    // Route for even deeper paths (3 segments)
    m_server->route("/<arg>/<arg>/<arg>", [this](const QString &path1, const QString &path2, const QString &path3, const QHttpServerRequest &request) {
        Q_UNUSED(path1);
        Q_UNUSED(path2);
        Q_UNUSED(path3);
        return handleRequest(request);
    });
    
    // Route for 4 segments (like assets/assets/info/about.md)
    m_server->route("/<arg>/<arg>/<arg>/<arg>", [this](const QString &path1, const QString &path2, const QString &path3, const QString &path4, const QHttpServerRequest &request) {
        Q_UNUSED(path1);
        Q_UNUSED(path2);
        Q_UNUSED(path3);
        Q_UNUSED(path4);
        return handleRequest(request);
    });
    
    // Route for 5 segments (just in case)
    m_server->route("/<arg>/<arg>/<arg>/<arg>/<arg>", [this](const QString &path1, const QString &path2, const QString &path3, const QString &path4, const QString &path5, const QHttpServerRequest &request) {
        Q_UNUSED(path1);
        Q_UNUSED(path2);
        Q_UNUSED(path3);
        Q_UNUSED(path4);
        Q_UNUSED(path5);
        return handleRequest(request);
    });
}

QHttpServerResponse EmbeddedServer::handleRequest(const QHttpServerRequest &request)
{
    // Security check: validate the request
    if (!isValidRequest(request)) {
        qWarning() << "Rejected request from" << request.remoteAddress().toString()
                   << "for Host" << request.value("Host");
        return serveForbidden();
    }
    
    QString path = request.url().path();
    // qDebug() << "Request for path:" << path;  // Debug all requests
    
    // Handle root requests with query parameters
    if (path == "/" || path.isEmpty()) {
        QString queryString = request.url().query();
        if (!queryString.isEmpty()) {
            // Check if this is already a redirected request to avoid infinite loop
            // Look for our redirect marker or check if we're already serving the right content
            if (!queryString.contains("_redirected=1")) {
                // If there are query parameters and we haven't redirected yet,
                // redirect to preserve them in the main URL with a marker to prevent loops
                QString redirectUrl = QString("http://localhost:%1/?%2&_redirected=1#/").arg(m_port).arg(queryString);
                
                QHttpServerResponse response(QHttpServerResponder::StatusCode::Found);
                QHttpHeaders headers;
                headers.append("Location", redirectUrl.toUtf8());
                response.setHeaders(headers);
                
                // qDebug() << "Redirecting to preserve query params:" << redirectUrl;
                // qDebug() << "Original query string was:" << queryString;
                return response;
            }
        }
        path = "/index.html";
    }
    
    // Security: prevent directory traversal - check for dangerous patterns first
    if (path.contains("..") || path.contains("\\")) {
        qWarning() << "Directory traversal attempt blocked (dangerous pattern):" << path;
        return serveNotFound();
    }
    
    QString filePath = m_webRoot + path;

    // Security: normalize and validate the path.  Note the trailing separator on the prefix:
    //   comparing against the bare web root would let a sibling directory such as
    //   ".../Taminations/web_backup" pass, because it starts with ".../Taminations/web".
    QDir webDir(m_webRoot);
    QString canonicalWebRoot = webDir.canonicalPath();
    if (canonicalWebRoot.isEmpty()) {
        qWarning() << "Web root does not exist:" << m_webRoot;
        return serveNotFound();
    }
    QString webRootPrefix = canonicalWebRoot + "/";  // canonicalPath() is always '/'-separated

    // Resolve the request as far as the filesystem allows, so that every request gets a
    //   containment check (not just the ones whose file or parent directory happens to exist):
    //     - the file exists            -> canonical path, which follows any symlinks
    //     - only the parent exists     -> canonical parent + the requested file name
    //     - neither exists             -> lexically cleaned absolute path
    QFileInfo fileInfo(filePath);
    QString resolvedPath = fileInfo.canonicalFilePath();  // empty if it doesn't exist
    if (resolvedPath.isEmpty()) {
        QString canonicalDirPath = QFileInfo(fileInfo.absolutePath()).canonicalFilePath();
        resolvedPath = canonicalDirPath.isEmpty()
                           ? QDir::cleanPath(fileInfo.absoluteFilePath())
                           : canonicalDirPath + "/" + fileInfo.fileName();
    }

    if (resolvedPath != canonicalWebRoot && !resolvedPath.startsWith(webRootPrefix)) {
        qWarning() << "Directory traversal attempt blocked:" << path;
        return serveNotFound();
    }

    return serveFile(filePath);
}

QHttpServerResponse EmbeddedServer::serveFile(const QString &filePath)
{
    // qDebug() << "Attempting to serve file:" << filePath;
    
    QFile file(filePath);
    
    if (!file.exists()) {
        qWarning() << "File not found:" << filePath;
        
        // Debug: List what files ARE in the directory
        QFileInfo fileInfo(filePath);
        QString dirPath = fileInfo.absolutePath();
        QDir dir(dirPath);
        if (dir.exists()) {
            // qDebug() << "Directory" << dirPath << "contents:";
            QStringList files = dir.entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString &fileName : files) {
                qDebug() << "  " << fileName;
            }
        } else {
            qDebug() << "Directory does not exist:" << dirPath;
        }
        
        return serveNotFound();
    }
    
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot open file:" << filePath;
        return QHttpServerResponse(QHttpServerResponder::StatusCode::InternalServerError);
    }
    
    QByteArray content = file.readAll();
    QString mimeType = getMimeType(filePath);
    
    QHttpServerResponse response(content, QHttpServerResponder::StatusCode::Ok);
    
    // Set headers using the proper Qt 6.8 API
    QHttpHeaders headers;
    headers.append(QHttpHeaders::WellKnownHeader::ContentType, mimeType.toUtf8());
    headers.append(QHttpHeaders::WellKnownHeader::CacheControl, "no-cache, no-store, must-revalidate");
    headers.append("Pragma", "no-cache");
    headers.append("Expires", "0");
    // No Access-Control-Allow-* headers: the Taminations page and everything it loads come from
    //   this server, so it needs no CORS.  Sending "Access-Control-Allow-Origin: *" would let any
    //   web page open in the user's browser read our responses.
    headers.append("X-Content-Type-Options", "nosniff");
    
    response.setHeaders(headers);
    
    return response;
}

QHttpServerResponse EmbeddedServer::serveNotFound()
{
    QString html = "<html><body><h1>404 - Not Found</h1></body></html>";
    return QHttpServerResponse(html.toUtf8(), QHttpServerResponder::StatusCode::NotFound);
}

QHttpServerResponse EmbeddedServer::serveForbidden()
{
    QString html = "<html><body><h1>403 - Forbidden</h1></body></html>";
    return QHttpServerResponse(html.toUtf8(), QHttpServerResponder::StatusCode::Forbidden);
}

QString EmbeddedServer::getMimeType(const QString &fileName)
{
    QMimeType mimeType = m_mimeDb.mimeTypeForFile(fileName);
    return mimeType.name();
}

// A request is served only if
//   - it comes from this machine (we listen on LocalHost only, but check anyway), and
//   - its Host header names this server: localhost, 127.0.0.1 or [::1], with our port.
//
// The Host check stops DNS rebinding: a web page on evil.example can point its own name at
//   127.0.0.1 and then make same-origin requests to us from the user's browser.  Those
//   requests carry "Host: evil.example:<port>", so they are refused here.
//
// There is no secret token in the URL.  With the Host check and no CORS headers, a web page in
//   the browser cannot read anything from us; a token would only keep out other programs on
//   this machine, and those can read the same static files straight from the disk.  Add a
//   token if the server ever gets endpoints that do more than serve files.
bool EmbeddedServer::isValidRequest(const QHttpServerRequest &request) const
{
    QHostAddress remoteAddr = request.remoteAddress();
    if (!remoteAddr.isLoopback()) {
        return false;
    }
    return isAllowedHost(request.value("Host"));
}

bool EmbeddedServer::isAllowedHost(const QByteArray &host) const
{
    if (m_port == 0) {
        return false;
    }
    const QByteArray port = QByteArray::number(m_port);
    const QByteArray h = host.trimmed().toLower();
    return h == "localhost:" + port
        || h == "127.0.0.1:" + port
        || h == "[::1]:" + port;
}
