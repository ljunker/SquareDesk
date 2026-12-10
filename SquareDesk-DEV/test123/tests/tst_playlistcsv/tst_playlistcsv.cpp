// Unit tests for the playlist CSV format (playlistcsv.h, issue #5): saving a playlist and
//   loading it again must give back exactly what was saved.

#include "playlistcsv.h"

#include <QtTest>

class TestPlaylistCsv : public QObject
{
    Q_OBJECT

private slots:
    void parseCsvLine_data();
    void parseCsvLine();

    void lineQuotesPath();
    void roundTrip();
    void roundTripThroughFile();
    void readsOlderFiles();
    void emptyPlaylist();
};

void TestPlaylistCsv::parseCsvLine_data()
{
    QTest::addColumn<QString>("line");
    QTest::addColumn<QStringList>("fields");

    QTest::newRow("plain") << "a,b,c" << QStringList{"a", "b", "c"};
    QTest::newRow("quoted comma") << "\"x, y\",0,125" << QStringList{"x, y", "0", "125"};
    QTest::newRow("doubled quote") << "\"say \"\"hi\"\"\",1,2" << QStringList{"say \"hi\"", "1", "2"};
    QTest::newRow("semicolons") << "\"/a.mp3\";0;100%" << QStringList{"/a.mp3", "0", "100%"};
    QTest::newRow("quoted semicolon") << "\"a;b\",0,0" << QStringList{"a;b", "0", "0"};
    QTest::newRow("empty middle field") << "a,,c" << QStringList{"a", "", "c"};
    QTest::newRow("empty last field is dropped") << "a,b," << QStringList{"a", "b"};
    QTest::newRow("empty") << "" << QStringList{};
}

void TestPlaylistCsv::parseCsvLine()
{
    QFETCH(QString, line);
    QFETCH(QStringList, fields);
    QCOMPARE(::parseCsvLine(line), fields);
}

void TestPlaylistCsv::lineQuotesPath()
{
    QCOMPARE(playlistCsvLine({"/patter/RIV 307 - Going to Ceili.mp3", "0", "125"}),
             QString("\"/patter/RIV 307 - Going to Ceili.mp3\",0,125"));
    QCOMPARE(playlistCsvLine({"/singing/Say \"Hi\", Bye.mp3", "-1", "100%"}),
             QString("\"/singing/Say \"\"Hi\"\", Bye.mp3\",-1,100%"));
}

static QList<PlaylistCsvRow> sampleRows()
{
    return {
        {"/patter/RIV 307 - Going to Ceili.mp3", "0", "125"},
        {"/singing/ESP 1041 - All Of Me.mp3", "-1", "100%"},
        {"/singing/Say \"Hi\", Bye; Again.mp3", "2", "98%"},     // quote, comma, semicolon
        {"/xtras/Ça va – Zürich 🎵.m4a", "0", "0"},              // non-ASCII
        {"/patter/CLOSER - ===============.mp3", "0", "0"},       // a marker row
        {"/Users/someone/Music/absolute path.mp3", "0", "0"},     // absolute, from old playlists
    };
}

void TestPlaylistCsv::roundTrip()
{
    QString text;
    {
        QTextStream out(&text);
        writePlaylistCsv(out, sampleRows());
    }
    QVERIFY(text.startsWith("relpath,pitch,tempo\n"));

    QTextStream in(&text);
    QCOMPARE(readPlaylistCsv(in), sampleRows());
}

void TestPlaylistCsv::roundTripThroughFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("playlist.csv");
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream out(&f);
        writePlaylistCsv(out, sampleRows());
    }
    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
    QTextStream in(&f);
    const QList<PlaylistCsvRow> rows = readPlaylistCsv(in);
    QCOMPARE(rows, sampleRows());

    // ... and saving what was loaded writes the same file again.
    QString again;
    QTextStream out(&again);
    writePlaylistCsv(out, rows);
    out.flush();
    f.seek(0);
    QCOMPARE(again, QString::fromUtf8(f.readAll()));
}

void TestPlaylistCsv::readsOlderFiles()
{
    QString text =
        "abspath,pitch,tempo\n"            // any header is skipped
        "\n"                               // blank lines are skipped
        "\"/a.mp3\",0,125\n"
        "\"/b.mp3\";1;100%\n"              // semicolons
        "\"/broken.mp3\",0\n"              // too few fields: skipped
        "\"/c.mp3\",0,0,extra\n"           // too many fields: skipped
        "\"/d.mp3\",-2,90%";               // no line end at the end
    QTextStream in(&text);
    const QList<PlaylistCsvRow> expected = {
        {"/a.mp3", "0", "125"},
        {"/b.mp3", "1", "100%"},
        {"/d.mp3", "-2", "90%"},
    };
    QCOMPARE(readPlaylistCsv(in), expected);
}

void TestPlaylistCsv::emptyPlaylist()
{
    QString text;
    QTextStream out(&text);
    writePlaylistCsv(out, {});
    out.flush();
    QCOMPARE(text, QString("relpath,pitch,tempo\n"));

    QTextStream in(&text);
    QVERIFY(readPlaylistCsv(in).isEmpty());

    QString nothing;
    QTextStream none(&nothing);
    QVERIFY(readPlaylistCsv(none).isEmpty());
}

QTEST_GUILESS_MAIN(TestPlaylistCsv)
#include "tst_playlistcsv.moc"
