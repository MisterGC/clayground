// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// --xr in the loader (#700) with a stand-in for the headset: which scene is
// handed over when, that a save which does not load touches nothing, and what
// happens when the headset goes away. The handover itself is tested with the
// real XrStage in plugins/clay_xr.

#include "hotreloadcontainer.h"
#include "xrmode.h"

#include <QApplication>
#include <QDateTime>
#include <QFile>
#include <QJSValue>
#include <QQuickWidget>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

namespace {
const char *kSandbox = R"(import QtQuick
import QtQuick3D
Item { View3D { objectName: "%1"; anchors.fill: parent } }
)";
}

class TestXrMode : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void eachLoadIsHandedOver();
    void beforeItsWidgetShows();
    void aSaveThatDoesNotLoadTouchesNothing();
    void anotherSandboxStartsAnew();
    void anotherSandboxThatDoesNotLoadEmptiesTheHeadset();
    void aFirstLoadThatFailsIsSaid();
    void aSandboxWithoutAViewStaysInTheWindow();
    void aViewWithAFunctionOfItsOwnIsFound();
    void notesBelongToTheSandbox();
    void theSessionEnds();
    void headsetFiles_data();
    void headsetFiles();

private:
    QUrl write(const QString &name, const QString &qml);
    QUrl sandbox(const QString &name, const QString &view)
    {
        return write(name, QString::fromLatin1(kSandbox).arg(view));
    }
    QStringList calls();
    bool reload();

    QDateTime m_saved = QDateTime::currentDateTime();
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<HotReloadContainer> m_container;
    std::unique_ptr<XrMode> m_xr;
};

void TestXrMode::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    m_container = std::make_unique<HotReloadContainer>();
    m_container->resize(200, 200);
    m_container->show();
    m_xr = std::make_unique<XrMode>(m_container.get());
    m_xr->start();
}

void TestXrMode::cleanup()
{
    m_xr.reset();
    m_container.reset();
}

QUrl TestXrMode::write(const QString &name, const QString &qml)
{
    QFile file(m_dir->filePath(name));
    if (!file.open(QIODevice::WriteOnly))
        qFatal("cannot write %s", qPrintable(file.fileName()));
    file.write(qml.toUtf8());
    file.flush();
    // Qt takes a file whose time has not changed for the one it compiled, and
    // the test writes faster than a person saves
    m_saved = m_saved.addSecs(2);
    file.setFileTime(m_saved, QFileDevice::FileModificationTime);
    return QUrl::fromLocalFile(file.fileName());
}

QStringList TestXrMode::calls()
{
    const QVariant value = m_xr->stage()->property("calls");
    return value.value<QJSValue>().toVariant().toStringList();
}

bool TestXrMode::reload()
{
    QSignalSpy finished(m_container.get(), &HotReloadContainer::loadingFinished);
    m_container->hotReload();
    return finished.wait(5000);
}

void TestXrMode::eachLoadIsHandedOver()
{
    m_container->setSource(sandbox("A.qml", "first"));
    QVERIFY(m_xr->inHeadset());
    QVERIFY2(m_xr->line().contains("A.qml shows in the headset"), qPrintable(m_xr->line()));
    QCOMPARE(calls(), QStringList({"let go", "start first"}));

    sandbox("A.qml", "second");
    QVERIFY(reload());
    // The old scene is out before it is destroyed, and nobody is moved
    QCOMPARE(calls(), QStringList({"let go", "start first", "let go", "stay second"}));
}

void TestXrMode::beforeItsWidgetShows()
{
    // Showing a widget draws it, and what was drawn in the window is missing
    // in the headset
    QList<bool> shown;
    connect(m_container.get(), &HotReloadContainer::rootAboutToShow, this, [&]() {
        for (auto *widget : m_container->findChildren<QQuickWidget *>())
            if (widget->rootObject() == m_container->rootObject())
                shown << widget->isVisible();
    });
    m_container->setSource(sandbox("A.qml", "first"));
    QVERIFY(reload());
    QCOMPARE(shown, QList<bool>({false, false}));
}

void TestXrMode::aSaveThatDoesNotLoadTouchesNothing()
{
    m_container->setSource(sandbox("A.qml", "first"));
    const QStringList before = calls();
    const QString line = m_xr->line();
    write("A.qml", "import QtQuick\nItem { nonsense: 1 }\n");
    QVERIFY(reload());
    QCOMPARE(calls(), before);
    QCOMPARE(m_xr->line(), line);
    QVERIFY(m_xr->inHeadset());

    sandbox("A.qml", "mended");
    QVERIFY(reload());
    QCOMPARE(calls().last(), QStringLiteral("stay mended"));
}

void TestXrMode::anotherSandboxStartsAnew()
{
    // Both first: Qt keeps the list of a folder's files
    const QUrl first = sandbox("A.qml", "first"), other = sandbox("B.qml", "other");
    m_container->setSource(first);
    m_container->setSource(other);
    QCOMPARE(calls(), QStringList({"let go", "start first", "let go", "start other"}));
}

// Unlike a save of the sandbox that is shown: its old scene is gone here
void TestXrMode::anotherSandboxThatDoesNotLoadEmptiesTheHeadset()
{
    const QUrl first = sandbox("A.qml", "first");
    const QUrl broken = write("B.qml", "import QtQuick\nItem { nonsense: 1 }\n");
    m_container->setSource(first);
    QVERIFY(m_xr->inHeadset());
    m_container->setSource(broken);
    QVERIFY(!m_container->rootObject());
    QVERIFY(!m_xr->inHeadset());
    QVERIFY2(!m_xr->line().contains("A.qml") && m_xr->line().contains("B.qml did not load"),
             qPrintable(m_xr->line()));

    sandbox("B.qml", "mended");
    QVERIFY(reload());
    QVERIFY(m_xr->inHeadset());
    QCOMPARE(calls().last(), QStringLiteral("start mended"));
}

void TestXrMode::aFirstLoadThatFailsIsSaid()
{
    QSignalSpy changed(m_xr.get(), &XrMode::changed);
    m_container->setSource(write("A.qml", "import QtQuick\nItem { nonsense: 1 }\n"));
    QCOMPARE(changed.count(), 1);
    QVERIFY(!m_xr->inHeadset());
    QVERIFY2(m_xr->line().contains("A.qml did not load"), qPrintable(m_xr->line()));
}

void TestXrMode::aSandboxWithoutAViewStaysInTheWindow()
{
    m_container->setSource(write("Flat.qml", "import QtQuick\nItem {}\n"));
    QVERIFY(!m_xr->inHeadset());
    QVERIFY2(m_xr->line().contains("no View3D"), qPrintable(m_xr->line()));
    QCOMPARE(calls(), QStringList({"let go"}));
}

// What tells one scene's notes from another's (#735)
void TestXrMode::notesBelongToTheSandbox()
{
    const auto scene = [this] {
        return m_xr->stage()->property("notes").value<QObject *>()->property("scene").toString();
    };
    const QUrl first = sandbox("A.qml", "first"), other = sandbox("B.qml", "other");
    const QUrl flat = write("Flat.qml", "import QtQuick\nItem {}\n");
    QCOMPARE(scene(), QString());
    m_container->setSource(first);
    const QString name = scene();
    QVERIFY2(name.contains("-A-"), qPrintable(name));
    sandbox("A.qml", "second");
    QVERIFY(reload());
    QCOMPARE(scene(), name);
    write("A.qml", "import QtQuick\nItem { nonsense: 1 }\n");
    QVERIFY(reload());
    QCOMPARE(scene(), name);
    m_container->setSource(other);
    QVERIFY2(scene().contains("-B-"), qPrintable(scene()));
    m_container->setSource(flat);
    QCOMPARE(scene(), QString());
    m_container->setSource(first);
    QCOMPARE(scene(), name);
}

// Such a View3D is of a type QML makes for it; voxelworld and ClayWorld3d have one
void TestXrMode::aViewWithAFunctionOfItsOwnIsFound()
{
    m_container->setSource(write("A.qml", "import QtQuick\nimport QtQuick3D\n"
                                          "Item { View3D { objectName: \"own\"; property int n: 1\n"
                                          "function f() {} } }\n"));
    QCOMPARE(calls().last(), QStringLiteral("start own"));
}

void TestXrMode::theSessionEnds()
{
    m_container->setSource(sandbox("A.qml", "first"));
    QSignalSpy needed(m_xr.get(), &XrMode::reloadNeeded);
    QVERIFY(QMetaObject::invokeMethod(m_xr->stage(), "sessionEnded"));
    QCOMPARE(needed.count(), 1);
    QVERIFY(!m_xr->stage());
    QVERIFY(!m_xr->inHeadset());
    QVERIFY(reload());
    QVERIFY(!m_xr->inHeadset());
    QVERIFY2(m_xr->line().contains("the headset session ended"), qPrintable(m_xr->line()));
}

void TestXrMode::headsetFiles_data()
{
    QTest::addColumn<QString>("qml");
    QTest::addColumn<bool>("headset");
    QTest::newRow("XrScene") << "import Clayground.Xr\nXrScene {\n View3D {} }" << true;
    QTest::newRow("XrView, qualified") << "import QtQuick3D.Xr as X\nX.XrView{}" << true;
    QTest::newRow("a window that uses the types")
        << "import Clayground.Xr\nItem { ComfortPanel {} }" << false;
    QTest::newRow("named in a comment")
        << "// like XrScene { } in Headset.qml\n/* XrView { } */\nItem {}" << false;
}

void TestXrMode::headsetFiles()
{
    QFETCH(QString, qml);
    QFETCH(bool, headset);
    QCOMPARE(XrMode::isHeadsetFile(write("Some.qml", qml).toLocalFile()), headset);
}

QTEST_MAIN(TestXrMode)
#include "tst_xrmode.moc"
