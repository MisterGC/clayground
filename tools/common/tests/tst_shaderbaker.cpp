// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Where the live tools find qsb, and what they say when it does not run (#783).
// This program lies in a folder of its own, so a qsb put beside it is seen by
// no other test.

#include <clayshaderbaker.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QTemporaryDir>
#include <QTest>

namespace {
#ifdef Q_OS_WIN
const QString QSB = QStringLiteral("qsb.exe");
#else
const QString QSB = QStringLiteral("qsb");
#endif
}

class TestShaderBaker: public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void theVariableComesFirst();
    void besideTheProgramComesBeforeQt();
    void aFolderNamedQsbIsNoTool();
    void withoutOneBesideItQtsIsTaken();
    void aToolThatCannotStart_data();
    void aToolThatCannotStart();
    void aMaterialsShaderIsLeftAlone();

private:
    static QString beside() { return QCoreApplication::applicationDirPath() + "/" + QSB; }
    static bool putTool(const QString& path);
};

void TestShaderBaker::init()
{
    qunsetenv("CLAY_QSB");
    QFile::remove(beside());
}

void TestShaderBaker::cleanup()
{
    qunsetenv("CLAY_QSB");
    QFile::remove(beside());
    QDir().rmdir(beside());
}

// A file that may be executed but is no program
bool TestShaderBaker::putTool(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write("no program") > 0
        && f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                            | QFile::ReadUser | QFile::WriteUser | QFile::ExeUser);
}

void TestShaderBaker::theVariableComesFirst()
{
    QVERIFY(putTool(beside()));
    qputenv("CLAY_QSB", "/somewhere/else/qsb");
    QCOMPARE(ClayShaderBaker::qsbTool(), QStringLiteral("/somewhere/else/qsb"));
}

void TestShaderBaker::besideTheProgramComesBeforeQt()
{
    QVERIFY(putTool(beside()));
    QCOMPARE(ClayShaderBaker::qsbTool(), beside());
}

void TestShaderBaker::aFolderNamedQsbIsNoTool()
{
    QVERIFY(QDir().mkpath(beside()));
    QVERIFY(ClayShaderBaker::qsbTool() != beside());
}

void TestShaderBaker::withoutOneBesideItQtsIsTaken()
{
    auto const tool = ClayShaderBaker::qsbTool();
    if (tool.isEmpty())
        QSKIP("this Qt has no qsb");
    auto const dir = QFileInfo(tool).absolutePath();
    QVERIFY2(dir == QDir(QLibraryInfo::path(QLibraryInfo::BinariesPath)).absolutePath()
             || dir == QDir(QLibraryInfo::path(QLibraryInfo::LibraryExecutablesPath)).absolutePath(),
             qPrintable(tool));
}

void TestShaderBaker::aToolThatCannotStart_data()
{
    QTest::addColumn<bool>("exists");
    QTest::newRow("it is not there") << false;
    QTest::newRow("it is no program") << true;
}

void TestShaderBaker::aToolThatCannotStart()
{
    QFETCH(bool, exists);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    auto const tool = dir.filePath(QSB);
    if (exists)
        QVERIFY(putTool(tool));
    qputenv("CLAY_QSB", tool.toLocal8Bit());
    auto const source = dir.filePath("glow.frag");

    QString error;
    QVERIFY(!ClayShaderBaker::bake(source, &error));
    QVERIFY2(error.contains("cannot start " + tool), qPrintable(error));
    QVERIFY2(error.contains(source), qPrintable(error));
    QVERIFY2(!error.contains("timed out"), qPrintable(error));
}

// The Dojo said "qsb failed" about every CustomMaterial of a sandbox (#789)
void TestShaderBaker::aMaterialsShaderIsLeftAlone()
{
    QTemporaryDir dir;
    const auto put = [&dir](const QString& name, const QByteArray& code) {
        QFile f(dir.filePath(name));
        return f.open(QIODevice::WriteOnly) && f.write(code) == code.size();
    };
    QVERIFY(put("floor.vert", "VARYING vec3 at;\nvoid MAIN()\n{\n    at = VERTEX;\n}\n"));
    QVERIFY(put("floor.frag", "void MAIN() { FRAGCOLOR = vec4(1.0); }\n"));
    QVERIFY(put("glow.frag", "#version 440\nlayout(location = 0) out vec4 c;\nvoid main() { c = vec4(1.0); }\n"));
    QVERIFY(!ClayShaderBaker::isShaderSource(dir.filePath("floor.vert")));
    QVERIFY(!ClayShaderBaker::isShaderSource(dir.filePath("floor.frag")));
    QVERIFY(ClayShaderBaker::isShaderSource(dir.filePath("glow.frag")));
    const auto done = ClayShaderBaker::bakeStale(dir.path());
    QCOMPARE(done.errors, QStringList());
    QCOMPARE(done.baked, 1);
    QVERIFY(QFileInfo::exists(dir.filePath("glow.frag.qsb")));
}

QTEST_GUILESS_MAIN(TestShaderBaker)
#include "tst_shaderbaker.moc"
