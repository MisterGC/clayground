// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Starts the Dojo with a sandbox and ends it, by asking and by killing it: no
// live loader is left, and a Dojo that was asked ends with exit code 0 and
// without a QML error (#784, #522).

#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <tlhelp32.h>
#else
#include <csignal>
#endif

namespace {

// What "ends too" means, in the issue's words
constexpr int kLoaderEndsMs = 5000;
constexpr int kStartMs = 60000;

constexpr const char* kSandbox = R"(import QtQuick
Rectangle {
    Component.onCompleted: console.log("the scene is here")
}
)";

// Never comes back to the loader's event loop
constexpr const char* kBusySandbox = R"(import QtQuick
Rectangle {
    Timer {
        running: true
        interval: 100
        onTriggered: {
            console.log("the scene is here")
            while (true) {}
        }
    }
}
)";

// How a Dojo is ended. The signals are asked for by their number.
constexpr int kKill = -1;
constexpr int kCloseWindow = -2;

} // namespace

class TestDojoEnd : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void noLoaderStays_data();
    void noLoaderStays();

private:
    // The process ids of the live loaders this test's Dojo has started
    QList<qint64> loaders() const;
    void endDojo(int how);
    bool dojoSays(const QString& text);

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<QProcess> m_dojo;
    qint64 m_dojoPid = 0;
    QString m_output;
};

void TestDojoEnd::init()
{
    m_output.clear();
    m_dir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_dir->isValid());
    m_dojo = std::make_unique<QProcess>();
    m_dojo->setProcessChannelMode(QProcess::MergedChannels);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("CLAY_STORAGE_DIR", m_dir->filePath(".store"));
#ifndef Q_OS_WIN
    // On Windows there has to be a real window, to be closed from outside
    environment.insert("QT_QPA_PLATFORM", "offscreen");
    // A suite run in the background of a script hands ignored signals on
    m_dojo->setChildProcessModifier([] {
        for (int number : {SIGTERM, SIGINT, SIGHUP})
            ::signal(number, SIG_DFL);
    });
#endif
    m_dojo->setProcessEnvironment(environment);
}

void TestDojoEnd::cleanup()
{
    if (m_dojo) {
        m_dojo->kill();
        m_dojo->waitForFinished();
        m_output += QString::fromUtf8(m_dojo->readAll());
    }
    if (QTest::currentTestFailed())
        qWarning().noquote() << "the Dojo said:\n" + m_output.right(4000);
    // A failed test leaves nothing on the computer either
    for (auto const pid : loaders()) {
#ifdef Q_OS_WIN
        QProcess::execute("taskkill", {"/F", "/PID", QString::number(pid)});
#else
        ::kill(static_cast<pid_t>(pid), SIGKILL);
#endif
    }
    m_dojo.reset();
    m_dir.reset();
}

QList<qint64> TestDojoEnd::loaders() const
{
    QList<qint64> found;
#ifdef Q_OS_WIN
    // A process keeps the id of the one that started it, also when that is gone
    HANDLE const all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(all, &entry); more; more = Process32NextW(all, &entry))
        if (entry.th32ParentProcessID == static_cast<DWORD>(m_dojoPid)
            && QString::fromWCharArray(entry.szExeFile).startsWith("clayliveloader"))
            found << entry.th32ProcessID;
    CloseHandle(all);
#else
    // By the sandbox's folder, which no other loader on the computer has
    QProcess search;
    search.start("pgrep", {"-f", "clayliveloader.*" + QFileInfo(m_dir->path()).fileName()});
    if (!search.waitForFinished() || search.exitStatus() != QProcess::NormalExit || search.exitCode() > 1)
        qFatal("pgrep, which looks for the loaders, does not work: %s", qPrintable(search.errorString()));
    for (auto const& line : search.readAllStandardOutput().split('\n'))
        if (!line.isEmpty())
            found << line.toLongLong();
#endif
    return found;
}

void TestDojoEnd::endDojo(int how)
{
    if (how == kKill) {
        m_dojo->kill();
        return;
    }
#ifdef Q_OS_WIN
    // Without /F it asks every window of the program to close
    QCOMPARE(QProcess::execute("taskkill", {"/PID", QString::number(m_dojoPid)}), 0);
#else
    QCOMPARE(::kill(static_cast<pid_t>(m_dojoPid), how), 0);
#endif
}

bool TestDojoEnd::dojoSays(const QString& text)
{
    return QTest::qWaitFor([&] {
        m_output += QString::fromUtf8(m_dojo->readAll());
        return m_output.contains(text);
    }, kStartMs);
}

void TestDojoEnd::noLoaderStays_data()
{
    QTest::addColumn<QString>("sandbox");
    QTest::addColumn<int>("how");

    QTest::newRow("killed") << kSandbox << kKill;
    QTest::newRow("killed, busy scene") << kBusySandbox << kKill;
#ifdef Q_OS_WIN
    QTest::newRow("window closed") << kSandbox << kCloseWindow;
    QTest::newRow("window closed, busy scene") << kBusySandbox << kCloseWindow;
#else
    QTest::newRow("SIGTERM") << kSandbox << SIGTERM;
    QTest::newRow("SIGTERM, busy scene") << kBusySandbox << SIGTERM;
    QTest::newRow("SIGINT") << kSandbox << SIGINT;
    QTest::newRow("SIGHUP") << kSandbox << SIGHUP;
#endif
}

void TestDojoEnd::noLoaderStays()
{
    QFETCH(QString, sandbox);
    QFETCH(int, how);

    auto const path = m_dir->filePath("Sandbox.qml");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(sandbox.toUtf8());
    file.close();

    m_dojo->start(DOJO_BIN, {"--sbx", path});
    QVERIFY2(m_dojo->waitForStarted(), qPrintable(m_dojo->errorString()));
    m_dojoPid = m_dojo->processId();
    QVERIFY2(dojoSays("the scene is here"), "the sandbox did not load");
    // Otherwise finding none at the end would mean nothing
    QCOMPARE(loaders().size(), 1);

    m_output.clear();
    endDojo(how);
    QVERIFY2(m_dojo->waitForFinished(kLoaderEndsMs), "the Dojo is still there");
    QTRY_VERIFY2_WITH_TIMEOUT(loaders().isEmpty(), "a live loader stayed behind", kLoaderEndsMs);

    if (how == kKill)
        return;
    m_output += QString::fromUtf8(m_dojo->readAll());
    QCOMPARE(m_dojo->exitStatus(), QProcess::NormalExit);
    QCOMPARE(m_dojo->exitCode(), 0);
    static const QRegularExpression qmlError("\\.qml:\\d+|TypeError|ReferenceError");
    QVERIFY2(!m_output.contains(qmlError), qPrintable("a QML error at the end:\n" + m_output));
}

QTEST_GUILESS_MAIN(TestDojoEnd)
#include "tst_dojo_end.moc"
