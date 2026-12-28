// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The names in a 3D scene and where the things with them are (#763)

#include "claythings.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTest>
#include <memory>

namespace {
const char* kScene = R"(import QtQuick
import QtQuick3D
View3D {
    id: view
    readonly property Node other: Node { objectName: "nowhere" }
    readonly property alias tank: tank
    readonly property alias empty: empty
    Node {
        objectName: "hall"
        x: 100
        Node {
            id: tank
            objectName: "tank 1"
            // Its own place is at a corner, as it often is
            Model { source: "#Cube"; x: 50; y: 50; objectName: "lid" }
            Model { source: "#Cube"; x: 150; y: 50; scale: Qt.vector3d(1, 3, 1) }
        }
        Model { source: "#Cube"; objectName: "tank 1"; y: 900 }
        Node { visible: false; Model { source: "#Cube"; objectName: "hidden" } }
    }
    Node { id: empty; objectName: "door"; y: 7 }
    Node { objectName: "with ] bracket" }
    Node { objectName: "with\nline" }
    Node { objectName: " " }
    Repeater3D { model: 300; Node { required property int index; objectName: "bolt" + index } }
}
)";
} // namespace

class TestThings : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QQmlComponent component(&m_engine);
        component.setData(kScene, QUrl("file:///Scene.qml"));
        m_view.reset(qobject_cast<QQuickItem*>(component.create()));
        QVERIFY2(m_view, qPrintable(component.errorString()));
        m_scene = m_view->property("scene").value<QObject*>();
        QVERIFY(m_scene);
    }

    void namesFromOutsideIn()
    {
        const QStringList names = ClayScene::thingNames(m_scene, &m_engine);
        QCOMPARE(names.first(), "hall");
        QVERIFY(names.contains("door"));
        for (const char* name : {"hidden", "nowhere", " ", "with ] bracket", "with\nline"})
            QVERIFY2(!names.contains(name), name);
        QCOMPARE(names.size(), ClayScene::kMostNames);
        QCOMPARE(QSet<QString>(names.begin(), names.end()).size(), names.size());
        QVERIFY(ClayScene::thingNames(nullptr, &m_engine).isEmpty());
    }

    void whatAnotherEngineMadeIsNoPart()
    {
        QQmlEngine other;
        QQmlComponent component(&other);
        component.setData("import QtQuick3D\nNode { objectName: \"somebody\"; Node { objectName: \"hand\" } }", {});
        std::unique_ptr<QObject> somebody(component.create());
        QVERIFY(somebody);
        somebody->setProperty("parent", QVariant::fromValue(m_scene));
        QVERIFY(!ClayScene::thingNamed(m_scene, &m_engine, "somebody"));
        QVERIFY(!ClayScene::thingNamed(m_scene, &m_engine, "hand"));
        QVERIFY(ClayScene::thingNamed(m_scene, &other, "somebody"));
        somebody->setProperty("parent", QVariant::fromValue<QObject*>(nullptr));
    }

    void theMiddleIsOfWhatIsDrawn()
    {
        auto* tank = m_view->property("tank").value<QObject*>();
        // Between its two parts, in a hall that is moved by 100. Nothing is drawn
        // here, so they are as points.
        const auto middle = ClayScene::middleOf(tank);
        QVERIFY(middle);
        QVERIFY2((*middle - QVector3D(200, 50, 0)).length() < 1,
                 qPrintable(QString("%1 %2 %3").arg(middle->x()).arg(middle->y()).arg(middle->z())));
        // One that draws nothing is where it is
        auto* door = ClayScene::thingNamed(m_scene, &m_engine, "door");
        QCOMPARE(door, m_view->property("empty").value<QObject*>());
        QVERIFY(ClayScene::middleOf(door) == QVector3D(0, 7, 0));
        QVERIFY(!ClayScene::middleOf(m_view.get()));
        QVERIFY(!ClayScene::middleOf(nullptr));
        QVERIFY(!ClayScene::thingNamed(m_scene, &m_engine, "no such thing"));
    }

    void whatAViewIsSeenThrough()
    {
        QVERIFY(!ClayScene::cameraOf(m_view.get()));
        QQmlComponent component(&m_engine);
        component.setData(R"(import QtQuick3D
View3D {
    property bool names: false
    camera: names ? named : null
    Node { PerspectiveCamera { objectName: "first" } }
    PerspectiveCamera { id: named; objectName: "named" }
})", {});
        std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));
        QVERIFY(ClayScene::cameraOf(view.get()));
        view->setProperty("names", true);
        QCOMPARE(ClayScene::cameraOf(view.get())->objectName(), "named");
        QVERIFY(!ClayScene::cameraOf(nullptr));
    }

private:
    QQmlEngine m_engine;
    std::unique_ptr<QQuickItem> m_view;
    QObject* m_scene = nullptr;
};

QTEST_MAIN(TestThings)
#include "tst_things.moc"
