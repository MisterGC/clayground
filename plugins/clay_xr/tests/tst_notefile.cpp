// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The files notes are kept in (#735): a write is all or nothing, also when the
// app is killed in the middle of one, and every scene has a file of its own.

#include "notefile.h"

#include <QFile>
#include <QFileInfo>
#include <QCoreApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

namespace {
// Large enough that a write takes a while
QString content(int n) { return QString(2'000'000, QChar('a' + n % 2)) + QStringLiteral("end"); }
}

class TestNoteFile : public QObject
{
    Q_OBJECT

private slots:
    void keepsWhatWasWritten();
    void aKilledAppLeavesAWholeFile();
    void aFailedWriteLeavesTheOldFile();
    void aFileInUseIsWrittenOnceItIsFree();
    void eachSceneHasAFile();
    void setsAFileAsideOnce();
    void theFolderFollowsTheStorage();
};

void TestNoteFile::keepsWhatWasWritten()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("made/for/it/a.json");
    QCOMPARE(NoteFile::read(path).value("exists").toBool(), false);
    const QString text = QStringLiteral("Gr\u00f6\u00dfe \u20ac \"x\"\n");
    QVERIFY(NoteFile::write(path, text));
    const auto found = NoteFile::read(path);
    QVERIFY(found.value("exists").toBool() && found.value("ok").toBool());
    QCOMPARE(found.value("text").toString(), text);
}

void TestNoteFile::aKilledAppLeavesAWholeFile()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("a.json");
    QVERIFY(NoteFile::write(path, content(0)));
    int caught = 0;
    for (int i = 0; i < 20; ++i) {
        QProcess app;
        app.start(QCoreApplication::applicationFilePath(), {"--write-on-and-on", path});
        QVERIFY(app.waitForReadyRead(10000));       // it has begun
        QTest::qSleep(3 + i * 2);
        app.kill();
        QVERIFY(app.waitForFinished());
        // It says "<" before each write and ">" after it
        caught += app.readAllStandardOutput().endsWith('<') ? 1 : 0;
        QCOMPARE(app.exitStatus(), QProcess::CrashExit);
        const QString text = NoteFile::read(path).value("text").toString();
        QVERIFY2(text == content(0) || text == content(1),
                 qPrintable(QStringLiteral("%1 letters after kill %2").arg(text.size()).arg(i)));
    }
    qInfo("%d of 20 kills came in the middle of a write", caught);
    QVERIFY2(caught > 0, "no kill came in the middle of a write, so nothing was shown");
}

void TestNoteFile::aFailedWriteLeavesTheOldFile()
{
#ifdef Q_OS_WIN
    QSKIP("a folder cannot be closed to writing by its permissions there");
#endif
    QTemporaryDir dir;
    const QString path = dir.filePath("notes/a.json");
    QVERIFY(NoteFile::write(path, "old"));
    const QString folder = QFileInfo(path).path();
    QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner));
    if (QFileInfo(folder).isWritable())
        QSKIP("permissions do not hold this user back");
    const bool written = NoteFile::write(path, "new");
    QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QVERIFY(!written);
    QCOMPARE(NoteFile::read(path).value("text").toString(), "old");
}

// As a virus scanner does, or whoever reads the file at that moment
void TestNoteFile::aFileInUseIsWrittenOnceItIsFree()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("a.json");
    QVERIFY(NoteFile::write(path, "old"));
    QFile held(path);
    QVERIFY(held.open(QIODevice::ReadOnly));
#ifdef Q_OS_WIN
    // For good: it is said, and what was there stays
    QVERIFY(!NoteFile::write(path, "new"));
    QCOMPARE(NoteFile::read(path).value("text").toString(), "old");
#endif
    QThread *frees = QThread::create([&held] {
        QThread::msleep(50);
        held.close();
    });
    frees->start();
    const bool written = NoteFile::write(path, "new");
    frees->wait();
    delete frees;
    QVERIFY(written);
    QCOMPARE(NoteFile::read(path).value("text").toString(), "new");
}

void TestNoteFile::eachSceneHasAFile()
{
    QStringList paths;
    for (const QString &scene : { QStringLiteral("hall"), QStringLiteral("hall/a"), QStringLiteral("hall_a"),
                                  QStringLiteral("hall a"), QStringLiteral("hall%20a"), QStringLiteral(".."),
                                  QStringLiteral("../hall"), QStringLiteral("H\u00f6he"),
                                  QString(500, 'x') + '1', QString(500, 'x') + '2' }) {
        const QString path = NoteFile::path("/n", scene);
        QVERIFY2(QFileInfo(path).path() == "/n", qPrintable(path));
        QVERIFY2(QFileInfo(path).fileName().size() < 200, qPrintable(path));
        QVERIFY2(!paths.contains(path), qPrintable(path));
        paths << path;
    }
    QCOMPARE(paths.first(), "/n/hall.json");
    // The literal is in run_quest_run_tests.py, too, which fetches the file
    QCOMPARE(NoteFile::path("/n", QStringLiteral("\u0443\u0440\u043e\u0432\u0435\u043d\u044c-\u043f\u0435\u0440\u0432\u044b\u0439-\u043b\u0430\u0431\u043e\u0440\u0430\u0442\u043e\u0440\u0438\u044f-Sandbox-1a2b3c4d")),
             "/n/%D1%83%D1%80%D0%BE%D0%B2%D0%B5%D0%BD%D1%8C-%D0%BF%D0%B5%D1%8"
             "0%D0%B2%D1%8B%D0%B9-%D0%BB%D0%B0%D0%B1%D-e01349aa.json");
}

void TestNoteFile::setsAFileAsideOnce()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("a.json");
    QVERIFY(NoteFile::setAside(path).isEmpty());
    QVERIFY(NoteFile::write(path, "one"));
    const QString first = NoteFile::setAside(path);
    QVERIFY(!first.isEmpty());
    QCOMPARE(NoteFile::setAside(path), first);
    QVERIFY(NoteFile::write(path, "two"));
    const QString second = NoteFile::setAside(path);
    QVERIFY(!second.isEmpty() && second != first);
    QCOMPARE(NoteFile::read(first).value("text").toString(), "one");
    QCOMPARE(NoteFile::read(second).value("text").toString(), "two");
    // Under another word, for another reason
    const QString other = NoteFile::setAside(path, ".before");
    QCOMPARE(other, path + ".before");
    QVERIFY(NoteFile::write(path, "yet another"));
    QCOMPARE(NoteFile::setAside(path, ".before"), path + ".before2");
    QCOMPARE(NoteFile::read(other).value("text"), NoteFile::read(second).value("text"));
}

void TestNoteFile::theFolderFollowsTheStorage()
{
    qputenv("CLAY_STORAGE_DIR", "/somewhere");
    QCOMPARE(NoteFile::folder(), "/somewhere/notes");
    qunsetenv("CLAY_STORAGE_DIR");
    QVERIFY(NoteFile::folder().endsWith("/notes") && !NoteFile::folder().startsWith("/notes"));
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() == 3 && args.at(1) == "--write-on-and-on") {
        // Both made before: on a machine of any speed it then does nothing but
        // write, and a kill at any time comes in the middle of one
        const QString texts[] = { content(0), content(1) };
        for (int n = 1;; ++n) {
            fputs("<", stdout);
            fflush(stdout);
            NoteFile::write(args.at(2), texts[n % 2]);
            fputs(">", stdout);
            fflush(stdout);
        }
    }
    TestNoteFile tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_notefile.moc"
