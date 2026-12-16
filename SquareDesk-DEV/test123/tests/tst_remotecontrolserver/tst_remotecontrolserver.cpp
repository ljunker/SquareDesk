// Unit tests for the remote control server (remotecontrolserver.h, issue #44).
//
//   The tests talk raw HTTP to the server, like tst_embeddedserver, so that they control
//   every header.

#include "remotecontrolserver.h"

#include <QJsonDocument>
#include <QNetworkInterface>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

namespace {

struct Reply {
    int status = 0;
    QMap<QByteArray, QByteArray> headers; // lower-case names
    QByteArray body;
};

Reply request(const QHostAddress &address, quint16 port, const QByteArray &method, const QByteArray &path,
              const QList<QPair<QByteArray, QByteArray>> &headers = {}, const QByteArray &body = {})
{
    QTcpSocket socket;
    socket.connectToHost(address, port);
    if (!socket.waitForConnected(2000)) {
        return {};
    }
    QByteArray raw = method + " " + path + " HTTP/1.1\r\nHost: " + address.toString().toLatin1() + ":" +
        QByteArray::number(port) + "\r\n";
    for (const auto &h : headers) {
        raw += h.first + ": " + h.second + "\r\n";
    }
    if (!body.isEmpty()) {
        raw += "Content-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n";
    }
    raw += "Connection: close\r\n\r\n" + body;
    socket.write(raw);

    // The server runs in this thread, so keep the event loop going while waiting.
    QByteArray in;
    QDeadlineTimer deadline(5000);
    while (!deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        in += socket.readAll();
        if (socket.state() == QAbstractSocket::UnconnectedState) {
            break;
        }
        const qsizetype end = in.indexOf("\r\n\r\n");
        if (end >= 0) {
            static const QRegularExpression re("content-length:\\s*(\\d+)",
                                               QRegularExpression::CaseInsensitiveOption);
            const auto m = re.match(QString::fromLatin1(in.left(end)));
            if (m.hasMatch() && in.size() >= end + 4 + m.captured(1).toInt()) {
                break;
            }
        }
    }

    Reply reply;
    const qsizetype end = in.indexOf("\r\n\r\n");
    if (end < 0) {
        return reply;
    }
    const QList<QByteArray> lines = in.left(end).split('\n');
    reply.status = lines.value(0).trimmed().split(' ').value(1).toInt();
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const qsizetype colon = lines[i].indexOf(':');
        if (colon > 0) {
            reply.headers.insert(lines[i].left(colon).trimmed().toLower(), lines[i].mid(colon + 1).trimmed());
        }
    }
    reply.body = in.mid(end + 4);
    return reply;
}

const QByteArray kToken = "0123456789abcdef0123456789abcdef";
const QByteArray kPage = "<html>remote page</html>";

} // namespace

class TestRemoteControlServer : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void pageNeedsToken_data();
    void pageNeedsToken();
    void apiNeedsToken_data();
    void apiNeedsToken();
    void statusReturnsWhatWasSet();
    void knownCommandIsEmitted();
    void unknownCommandIsRefused();
    void sendsNoCorsHeaders();
    void reachableOnNonLoopbackAddress();
    void prefersRequestedPort();
    void newTokensDiffer();
    void sortsHotspotFirst();
    void pairingUrl();

private:
    Reply get(const QByteArray &path, const QList<QPair<QByteArray, QByteArray>> &headers = {})
    {
        return request(QHostAddress::LocalHost, m_server->port(), "GET", path, headers);
    }
    Reply post(const QByteArray &body, const QByteArray &token)
    {
        return request(QHostAddress::LocalHost, m_server->port(), "POST", "/api/command",
                       {{"X-Remote-Token", token}}, body);
    }

    RemoteControlServer *m_server = nullptr;
};

void TestRemoteControlServer::initTestCase()
{
    m_server = new RemoteControlServer(kToken, kPage, this);
    QVERIFY(m_server->start());
    QVERIFY(m_server->isRunning());
    QVERIFY(m_server->port() >= RemoteControlServer::MIN_PORT && m_server->port() <= RemoteControlServer::MAX_PORT);
}

void TestRemoteControlServer::cleanupTestCase()
{
    m_server->stop();
    QVERIFY(!m_server->isRunning());
}

void TestRemoteControlServer::pageNeedsToken_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<bool>("servesPage");
    QTest::newRow("valid token") << QByteArray("/?t=" + kToken) << true;
    QTest::newRow("no token") << QByteArray("/") << false;
    QTest::newRow("wrong token") << QByteArray("/?t=ffffffffffffffffffffffffffffffff") << false;
    QTest::newRow("prefix of token") << QByteArray("/?t=0123") << false;
}

void TestRemoteControlServer::pageNeedsToken()
{
    QFETCH(QByteArray, path);
    QFETCH(bool, servesPage);
    const Reply r = get(path);
    QCOMPARE(r.status, 200);
    QCOMPARE(r.body == kPage, servesPage);
    QCOMPARE(r.headers.value("referrer-policy"), QByteArray("no-referrer"));
}

void TestRemoteControlServer::apiNeedsToken_data()
{
    QTest::addColumn<QByteArray>("token");
    QTest::addColumn<int>("status");
    QTest::newRow("valid") << kToken << 200;
    QTest::newRow("missing") << QByteArray() << 401;
    QTest::newRow("wrong") << QByteArray("ffffffffffffffffffffffffffffffff") << 401;
}

void TestRemoteControlServer::apiNeedsToken()
{
    QFETCH(QByteArray, token);
    QFETCH(int, status);
    QList<QPair<QByteArray, QByteArray>> headers;
    if (!token.isEmpty()) {
        headers << qMakePair(QByteArray("X-Remote-Token"), token);
    }
    QCOMPARE(get("/api/status", headers).status, status);

    QSignalSpy spy(m_server, &RemoteControlServer::commandReceived);
    QCOMPARE(post("{\"command\":\"playPause\"}", token).status, status);
    QCOMPARE(spy.count(), status == 200 ? 1 : 0);
}

void TestRemoteControlServer::statusReturnsWhatWasSet()
{
    QJsonObject status{{"title", "Some Patter"}, {"playing", true}, {"position", 12.5}};
    m_server->setStatus(status);
    const Reply r = get("/api/status", {{"X-Remote-Token", kToken}});
    QCOMPARE(r.status, 200);
    QCOMPARE(QJsonDocument::fromJson(r.body).object(), status);
    QCOMPARE(r.headers.value("cache-control"), QByteArray("no-store"));
}

void TestRemoteControlServer::knownCommandIsEmitted()
{
    QSignalSpy spy(m_server, &RemoteControlServer::commandReceived);
    for (const QString &command : RemoteControlServer::commands()) {
        QCOMPARE(post(QJsonDocument(QJsonObject{{"command", command}}).toJson(), kToken).status, 200);
    }
    QCOMPARE(spy.count(), RemoteControlServer::commands().size());
    for (qsizetype i = 0; i < spy.count(); ++i) {
        QCOMPARE(spy.at(i).at(0).toString(), RemoteControlServer::commands().at(i));
    }
}

void TestRemoteControlServer::unknownCommandIsRefused()
{
    QSignalSpy spy(m_server, &RemoteControlServer::commandReceived);
    QCOMPARE(post("{\"command\":\"deleteEverything\"}", kToken).status, 400);
    QCOMPARE(post("not json", kToken).status, 400);
    QCOMPARE(spy.count(), 0);
}

void TestRemoteControlServer::sendsNoCorsHeaders()
{
    const Reply r = get("/api/status", {{"X-Remote-Token", kToken}, {"Origin", "http://evil.example"}});
    QCOMPARE(r.status, 200);
    QVERIFY(!r.headers.contains("access-control-allow-origin"));
}

void TestRemoteControlServer::reachableOnNonLoopbackAddress()
{
    const QList<QHostAddress> addresses = RemoteControlServer::candidateAddresses();
    if (addresses.isEmpty()) {
        QSKIP("This machine has no non-loopback IPv4 address");
    }
    const Reply r = request(addresses.first(), m_server->port(), "GET", "/api/status", {{"X-Remote-Token", kToken}});
    QCOMPARE(r.status, 200);
}

void TestRemoteControlServer::prefersRequestedPort()
{
    // A port the first server does not use.
    quint16 wanted = RemoteControlServer::MAX_PORT;
    if (wanted == m_server->port()) {
        --wanted;
    }
    RemoteControlServer second(kToken, kPage);
    QVERIFY(second.start(wanted));
    QCOMPARE(second.port(), wanted);

    // A port in use: the next free one is taken instead.
    RemoteControlServer third(kToken, kPage);
    QVERIFY(third.start(wanted));
    QVERIFY(third.port() != wanted);
    QVERIFY(third.port() != m_server->port());

    // stop() frees the port at once.
    second.stop();
    QTcpServer probe;
    QVERIFY(probe.listen(QHostAddress::AnyIPv4, wanted));
}

void TestRemoteControlServer::newTokensDiffer()
{
    const QByteArray a = RemoteControlServer::newToken();
    const QByteArray b = RemoteControlServer::newToken();
    QCOMPARE(a.size(), 32);
    QVERIFY(a != b);
    QVERIFY(QRegularExpression("^[0-9a-f]{32}$").match(QString::fromLatin1(a)).hasMatch());
}

void TestRemoteControlServer::sortsHotspotFirst()
{
    const QList<QHostAddress> in = {
        QHostAddress("127.0.0.1"),
        QHostAddress("8.8.4.4"),
        QHostAddress("192.168.1.20"),
        QHostAddress("169.254.3.4"),
        QHostAddress("172.20.10.2"),
        QHostAddress("::1"),
        QHostAddress("192.168.1.20"),
        QHostAddress("10.0.0.5"),
    };
    const QList<QHostAddress> expected = {
        QHostAddress("172.20.10.2"),
        QHostAddress("192.168.1.20"),
        QHostAddress("10.0.0.5"),
        QHostAddress("8.8.4.4"),
    };
    QCOMPARE(RemoteControlServer::sortCandidates(in), expected);
}

void TestRemoteControlServer::pairingUrl()
{
    QCOMPARE(RemoteControlServer::pairingUrl(QHostAddress("172.20.10.2"), 8980, "abc"),
             QString("http://172.20.10.2:8980/?t=abc"));
}

QTEST_GUILESS_MAIN(TestRemoteControlServer)
#include "tst_remotecontrolserver.moc"
