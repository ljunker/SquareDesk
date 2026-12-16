// Unit tests for the embedded Taminations web server (embeddedserver.h, issue #8).
//
//   The server is started on a temporary web root, and the tests talk raw HTTP to it, so
//   that they control every header (QNetworkAccessManager would set Host itself).

#include "embeddedserver.h"

#include <QScopeGuard>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

namespace {

struct Reply {
    int status = 0;
    QMap<QByteArray, QByteArray> headers; // lower-case names
    QByteArray body;
};

// Sends one GET request with the given Host header (none if empty) and reads the reply.
Reply get(quint16 port, const QByteArray &path, const QByteArray &host,
          const QList<QPair<QByteArray, QByteArray>> &extraHeaders = {})
{
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, port);
    if (!socket.waitForConnected(2000)) {
        return {};
    }
    QByteArray request = "GET " + path + " HTTP/1.1\r\n";
    if (!host.isEmpty()) {
        request += "Host: " + host + "\r\n";
    }
    for (const auto &h : extraHeaders) {
        request += h.first + ": " + h.second + "\r\n";
    }
    request += "Connection: close\r\n\r\n";
    socket.write(request);

    // The server runs in this thread, so keep the event loop going while waiting.
    QByteArray raw;
    QDeadlineTimer deadline(5000);
    while (!deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (socket.bytesAvailable() > 0) {
            raw += socket.readAll();
        }
        if (socket.state() == QAbstractSocket::UnconnectedState) {
            raw += socket.readAll();
            break;
        }
        // Stop once the whole body (Content-Length) has arrived.
        int end = raw.indexOf("\r\n\r\n");
        if (end >= 0) {
            QRegularExpression re("content-length:\\s*(\\d+)", QRegularExpression::CaseInsensitiveOption);
            auto m = re.match(QString::fromLatin1(raw.left(end)));
            if (m.hasMatch() && raw.size() >= end + 4 + m.captured(1).toInt()) {
                break;
            }
        }
    }

    Reply reply;
    int end = raw.indexOf("\r\n\r\n");
    if (end < 0) {
        return reply;
    }
    const QList<QByteArray> lines = raw.left(end).split('\n');
    const QList<QByteArray> statusLine = lines.value(0).trimmed().split(' ');
    reply.status = statusLine.value(1).toInt();
    for (qsizetype i = 1; i < lines.size(); ++i) {
        int colon = lines[i].indexOf(':');
        if (colon > 0) {
            reply.headers.insert(lines[i].left(colon).trimmed().toLower(), lines[i].mid(colon + 1).trimmed());
        }
    }
    reply.body = raw.mid(end + 4);
    return reply;
}

} // namespace

class TestEmbeddedServer : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void servesIndexForLocalHostNames_data();
    void servesIndexForLocalHostNames();
    void servesNestedFiles();
    void rejectsForeignHost_data();
    void rejectsForeignHost();
    void sendsNoCorsHeaders();
    void blocksTraversal_data();
    void blocksTraversal();
    void serverUrlUsesLocalhost();
    void secondServerTakesAnotherPort();
    void skipsPortUsedOnIPv6Loopback();

private:
    QTemporaryDir m_root;
    QTemporaryDir m_sibling; // outside the web root
    EmbeddedServer *m_server = nullptr;
    quint16 m_port = 0;
    QByteArray host() const { return "localhost:" + QByteArray::number(m_port); }
};

void TestEmbeddedServer::initTestCase()
{
    QVERIFY(m_root.isValid());
    QDir dir(m_root.path());
    QVERIFY(dir.mkpath("web/js"));
    auto write = [](const QString &path, const QByteArray &content) {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(content);
    };
    write(dir.filePath("web/index.html"), "<html>taminations</html>");
    write(dir.filePath("web/js/app.js"), "console.log('hi');");
    write(dir.filePath("secret.txt"), "not for the web");

    m_server = new EmbeddedServer(dir.filePath("web"), this);
    QVERIFY(m_server->start());
    QVERIFY(m_server->isRunning());
    m_port = QUrl(m_server->getServerUrl()).port();
    QVERIFY(m_port != 0);
}

void TestEmbeddedServer::cleanupTestCase()
{
    m_server->stop();
    QVERIFY(!m_server->isRunning());
}

void TestEmbeddedServer::servesIndexForLocalHostNames_data()
{
    QTest::addColumn<QByteArray>("hostName");
    QTest::newRow("localhost") << QByteArray("localhost");
    QTest::newRow("LOCALHOST") << QByteArray("LOCALHOST");
    QTest::newRow("127.0.0.1") << QByteArray("127.0.0.1");
    QTest::newRow("[::1]") << QByteArray("[::1]");
}

void TestEmbeddedServer::servesIndexForLocalHostNames()
{
    QFETCH(QByteArray, hostName);
    Reply r = get(m_port, "/", hostName + ":" + QByteArray::number(m_port));
    QCOMPARE(r.status, 200);
    QCOMPARE(r.body, QByteArray("<html>taminations</html>"));
    QVERIFY(r.headers.value("content-type").startsWith("text/html"));
}

void TestEmbeddedServer::servesNestedFiles()
{
    Reply r = get(m_port, "/js/app.js", host());
    QCOMPARE(r.status, 200);
    QCOMPARE(r.body, QByteArray("console.log('hi');"));
    QCOMPARE(r.headers.value("x-content-type-options"), QByteArray("nosniff"));
}

void TestEmbeddedServer::rejectsForeignHost_data()
{
    QTest::addColumn<QByteArray>("hostHeader");
    // DNS rebinding: a page on evil.example resolves its own name to 127.0.0.1.
    QTest::newRow("rebound name") << QByteArray("evil.example:%1");
    QTest::newRow("localhost lookalike") << QByteArray("localhost.evil.example:%1");
    QTest::newRow("wrong port") << QByteArray("localhost:1");
    QTest::newRow("no port") << QByteArray("localhost");
    QTest::newRow("no Host header") << QByteArray();
}

void TestEmbeddedServer::rejectsForeignHost()
{
    QFETCH(QByteArray, hostHeader);
    hostHeader.replace("%1", QByteArray::number(m_port));
    Reply r = get(m_port, "/index.html", hostHeader);
    QCOMPARE(r.status, 403);
    QVERIFY(!r.body.contains("taminations"));
}

void TestEmbeddedServer::sendsNoCorsHeaders()
{
    Reply r = get(m_port, "/index.html", host(), {{"Origin", "https://evil.example"}});
    QCOMPARE(r.status, 200);
    for (auto it = r.headers.cbegin(); it != r.headers.cend(); ++it) {
        QVERIFY2(!it.key().startsWith("access-control-"), it.key().constData());
    }
}

void TestEmbeddedServer::blocksTraversal_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::newRow("dot dot") << QByteArray("/../secret.txt");
    QTest::newRow("encoded dot dot") << QByteArray("/%2e%2e/secret.txt");
    QTest::newRow("backslash") << QByteArray("/js\\..\\..\\secret.txt");
}

void TestEmbeddedServer::blocksTraversal()
{
    QFETCH(QByteArray, path);
    Reply r = get(m_port, path, host());
    QVERIFY(!r.body.contains("not for the web"));
    QVERIFY(r.status != 200);
}

void TestEmbeddedServer::serverUrlUsesLocalhost()
{
    QCOMPARE(m_server->getServerUrl(), QString("http://localhost:%1").arg(m_port));
}

void TestEmbeddedServer::secondServerTakesAnotherPort()
{
    EmbeddedServer second(QDir(m_root.path()).filePath("web"));
    QVERIFY(second.start());
    const quint16 port = QUrl(second.getServerUrl()).port();
    QVERIFY(port != m_port);
    QVERIFY(port >= EmbeddedServer::MIN_PORT && port <= EmbeddedServer::MAX_PORT);
    second.stop();
}

// Another program listening at [::1]:<port> would get the web view's requests to
// http://localhost:<port>, so such a port is skipped. Occupy ::1 on every port but one.
void TestEmbeddedServer::skipsPortUsedOnIPv6Loopback()
{
    QList<QTcpServer *> blockers;
    auto cleanup = qScopeGuard([&] { qDeleteAll(blockers); });
    for (quint16 port = EmbeddedServer::MIN_PORT; port <= EmbeddedServer::MAX_PORT; ++port) {
        if (port == m_port) {
            continue;
        }
        auto *blocker = new QTcpServer;
        if (!blocker->listen(QHostAddress::LocalHostIPv6, port)) {
            delete blocker; // in use already, or no IPv6
            continue;
        }
        blockers.append(blocker);
    }
    if (blockers.isEmpty()) {
        QSKIP("IPv6 loopback is not available here");
    }
    // Free one port again: the server has to take exactly that one.
    const quint16 expected = blockers.last()->serverPort();
    delete blockers.takeLast();

    EmbeddedServer third(QDir(m_root.path()).filePath("web"));
    QVERIFY(third.start());
    QCOMPARE(QUrl(third.getServerUrl()).port(), int(expected));
    third.stop();
}

QTEST_GUILESS_MAIN(TestEmbeddedServer)
#include "tst_embeddedserver.moc"
