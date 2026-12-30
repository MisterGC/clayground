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
import QtQuick3D.Helpers
View3D {
    id: view
    readonly property Node other: Node { objectName: "nowhere" }
    Node {
        objectName: "hall"
        x: 100
        Node {
            objectName: "tank 1"
            // Its own place is at a corner, as it often is
            Model { source: "#Cube"; x: 50; y: 50; objectName: "lid" }
            Model { source: "#Cube"; x: 150; y: 50; scale: Qt.vector3d(1, 3, 1) }
        }
        Model { source: "#Cube"; objectName: "tank 1"; y: 900 }
        Node { visible: false; Model { source: "#Cube"; objectName: "hidden" } }
    }
    Node { objectName: "door"; y: 7 }
    // Along x for ten metres and then along z for five: its middle is in the air
    Model {
        objectName: "pipe"
        y: 40; scale: Qt.vector3d(10, 10, 10)
        geometry: ProceduralMesh {
            positions: [Qt.vector3d(0, 0, 0), Qt.vector3d(100, 0, 0), Qt.vector3d(100, 0, 1), Qt.vector3d(0, 0, 1),
                        Qt.vector3d(99, 0, 0), Qt.vector3d(100, 0, 0), Qt.vector3d(100, 0, 50), Qt.vector3d(99, 0, 50)]
            indexes: [0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7]
        }
    }
    Node { objectName: "rail"; Node { x: -2000; objectName: "post" } Node { x: -3000; objectName: "post" } }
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
        QVERIFY(!ClayScene::nearestOn(m_scene, &m_engine, "somebody", {}));
        QVERIFY(!ClayScene::nearestOn(m_scene, &m_engine, "hand", {}));
        QVERIFY(ClayScene::nearestOn(m_scene, &other, "somebody", {}));
        somebody->setProperty("parent", QVariant::fromValue<QObject*>(nullptr));
    }

    void theNearestPlaceOnAThing_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QVector3D>("from");
        QTest::addColumn<QVector3D>("at");
        // Of where its models are: nothing is drawn here, and before that none has a
        // size. How large they are counts in loader_agent_pictures.
        QTest::addColumn<QVector3D>("middle");
        // Of a mesh made in the scene the surface: somebody beside its long side,
        // beyond its end, and in the empty corner of the box around it
        QTest::newRow("beside a pipe") << "pipe" << QVector3D(300, 160, -200) << QVector3D(300, 40, 0) << QVector3D(0, 40, 0);
        QTest::newRow("beyond its end") << "pipe" << QVector3D(995, 160, 900) << QVector3D(995, 40, 500) << QVector3D(0, 40, 0);
        QTest::newRow("in the angle of it") << "pipe" << QVector3D(600, 160, 100) << QVector3D(600, 40, 10) << QVector3D(0, 40, 0);
        QTest::newRow("in the angle, nearer to the other part") << "pipe" << QVector3D(950, 160, 300) << QVector3D(990, 40, 300) << QVector3D(0, 40, 0);
        // Several with one name
        QTest::newRow("the first of two") << "post" << QVector3D(-2100, 0, 0) << QVector3D(-2000, 0, 0) << QVector3D(-2000, 0, 0);
        QTest::newRow("the second of two") << "post" << QVector3D(-2900, 0, 0) << QVector3D(-3000, 0, 0) << QVector3D(-3000, 0, 0);
        // A tank with that name is far above the other one, which has two parts
        QTest::newRow("a part of it") << "tank 1" << QVector3D(400, 50, 0) << QVector3D(250, 50, 0) << QVector3D(200, 50, 0);
        QTest::newRow("another one with that name") << "tank 1" << QVector3D(100, 800, 0) << QVector3D(100, 900, 0) << QVector3D(100, 900, 0);
        QTest::newRow("one that draws nothing") << "door" << QVector3D(5, 5, 5) << QVector3D(0, 7, 0) << QVector3D(0, 7, 0);
    }

    void theNearestPlaceOnAThing()
    {
        QFETCH(QString, name);
        QFETCH(QVector3D, from);
        QFETCH(QVector3D, at);
        std::optional<QVector3D> found;
        // The mesh is made with the next events
        QTRY_VERIFY2((found = ClayScene::nearestOn(m_scene, &m_engine, name, from), found && (*found - at).length() < 0.1f),
                     found ? qPrintable(QString("%1 %2 %3").arg(found->x()).arg(found->y()).arg(found->z())) : "nothing");
        QVERIFY(!ClayScene::nearestOn(m_scene, &m_engine, "no such thing", from));
        QVERIFY(!ClayScene::nearestOn(m_scene, &m_engine, "", from));
        QVERIFY(!ClayScene::nearestOn(nullptr, &m_engine, name, from));

        // And its middle, to look at it (#798)
        QFETCH(QVector3D, middle);
        const auto mid = ClayScene::middleOf(m_scene, &m_engine, name, from);
        QVERIFY(mid);
        QVERIFY2((*mid - middle).length() < 0.1f, qPrintable(QString("%1 %2 %3").arg(mid->x()).arg(mid->y()).arg(mid->z())));
        QVERIFY(!ClayScene::middleOf(m_scene, &m_engine, "no such thing", from));
        QVERIFY(!ClayScene::middleOf(nullptr, &m_engine, name, from));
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
