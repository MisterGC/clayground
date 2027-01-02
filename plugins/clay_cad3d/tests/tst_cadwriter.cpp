// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// CadWriter (#857): write/Scene.qml has one of everything a scene is built of.
// It is saved, and the file is read back by Clayground's own reader.
// No window and no picture: what is written comes from the objects.
#include <dxfreader.h>
#include <dxfwriter.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <cmath>
#include <memory>

#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/resource.h>
#endif

using namespace Clayground::Cad;

namespace {

QVariantMap asMap(const QVariant &v)
{
    return v.metaType() == QMetaType::fromType<QJSValue>() ? v.value<QJSValue>().toVariant().toMap()
                                                           : v.toMap();
}

bool isNear(const Vec3 &a, double x, double y, double z, double tolerance = 1e-4)
{
    return std::abs(a.x - x) <= tolerance && std::abs(a.y - y) <= tolerance
           && std::abs(a.z - z) <= tolerance;
}

} // namespace

// Stands for the one of the dojo, tools/session/cadstore.h: where a CAD file is
// kept ready to draw
class Store : public QObject
{
    Q_OBJECT
public:
    explicit Store(const QString &file) : file_(file)
    {
        qApp->setProperty("clayCadStore", QVariant::fromValue<QObject *>(this));
    }
    ~Store() override { qApp->setProperty("clayCadStore", QVariant()); }
    Q_INVOKABLE QVariantMap ready(const QString &, double) { return {{QStringLiteral("file"), file_}}; }
    Q_INVOKABLE void settled(const QString &, double, const QString &why) { why_ = why; }
    QString why_;

private:
    QString file_;
};

class TestCadWriter : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void everyObjectIsAPart();
    void itStandsWhereItStood_data();
    void itStandsWhereItStood();
    void layersAreThoseChosen();
    void aHiddenLayerHidesNothingOfTheScene_data();
    void aHiddenLayerHidesNothingOfTheScene();
    void manyOfOneAreWrittenOnce();
    void linesAndAreas();
    void labelsAreWritten();
    void instancesAreParts();
    void aStretchedGroupIsRight();
    void aShownCadFileIsWrittenFromItsParts();
    void afterTheSecondStartItIsSavedAlike();
    void whatIsLeftOutIsNamed();
    void nothingGoesMissingSilently();
    void anEmptySceneIsNoFile();
    void aFailedWriteLeavesTheOldFile();
    void aPartOfTheScene();
    void unitsAndScale();
    void aSceneSaysItsUnit();
    void aFileThatIsThereIsKept();
    void whatCannotBeIsRefused_data();
    void whatCannotBeIsRefused();
    void aHostCanRefuse();

private:
    QVariantMap save(const QString &file, const QVariantMap &options = {});
    Drawing read(const QString &file);
    std::vector<int> named(const Drawing &d, const QString &name) const;
    const Part *part(const Drawing &d, const QString &name) const;

    QTemporaryDir dir_;
    QQmlEngine engine_;
    std::unique_ptr<QObject> scene_;
    QVariantMap saved_;
    Drawing all_;
};

QVariantMap TestCadWriter::save(const QString &file, const QVariantMap &options)
{
    QVariant out;
    QMetaObject::invokeMethod(scene_.get(), "save", Q_RETURN_ARG(QVariant, out),
                              Q_ARG(QVariant, dir_.filePath(file)), Q_ARG(QVariant, options));
    return asMap(out);
}

Drawing TestCadWriter::read(const QString &file)
{
    const ReadResult r = readDxfFile(dir_.filePath(file));
    if (!r.ok)
        qWarning("%s", qPrintable(r.error));
    return r.drawing;
}

std::vector<int> TestCadWriter::named(const Drawing &d, const QString &name) const
{
    std::vector<int> out;
    for (size_t i = 0; i < d.parts.size(); ++i)
        if (d.parts[i].name == name)
            out.push_back(int(i));
    return out;
}

const Part *TestCadWriter::part(const Drawing &d, const QString &name) const
{
    const auto all = named(d, name);
    return all.empty() ? nullptr : &d.parts[size_t(all.front())];
}

void TestCadWriter::initTestCase()
{
    engine_.addImportPath(QStringLiteral(CLAY_QML_IMPORT_DIR));
    QQmlComponent component(&engine_, QUrl::fromLocalFile(
        QStringLiteral(CLAY_CAD3D_TEST_DATA "/../write/Scene.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    // Qt's own cube as a file of the asset importer. It is in Qt Quick 3D, which
    // the scene's imports have loaded: this program itself needs nothing of it,
    // and is then started without it on Windows.
    const QString mesh = dir_.filePath("pump.mesh");
    QVERIFY(QFile::copy(":/res//primitives/Cube.mesh", mesh));
    scene_.reset(component.createWithInitialProperties(
        {{"plantFile", QUrl::fromLocalFile(QStringLiteral(CLAY_CAD3D_TEST_DATA
                                                          "/../../../clay_cad/tests/data/plant-small.dxf"))},
         {"meshFile", QUrl::fromLocalFile(mesh)}}));
    QVERIFY2(scene_, qPrintable(component.errorString()));
    // The voxels and the connectors make their shapes a little later
    QTest::qWait(300);
    saved_ = save("scene.dxf");
    QVERIFY2(saved_.value("ok").toBool(), qPrintable(saved_.value("error").toString()));
    if (const QString keep = qEnvironmentVariable("CLAY_CAD_KEEP"); !keep.isEmpty())
        QFile::copy(dir_.filePath("scene.dxf"), keep + "/scene.dxf");
    all_ = read("scene.dxf");
    QCOMPARE(saved_.value("parts").toInt(), int(all_.parts.size()));
    QCOMPARE(saved_.value("triangles").toInt(), all_.triangleCount());
    QCOMPARE(all_.unitName, "metres");
}

void TestCadWriter::everyObjectIsAPart()
{
    const QMap<QString, int> expected{
        {"House", 1}, {"Wall", 2}, {"Roof", 1}, {"Fence post", 10}, {"Tree", 2}, {"Pond", 1},
        {"Plinth", 1}, {"Arm", 1}, {"Cable", 1}, {"LineBatch3D", 1}, {"Thick line", 1},
        {"Signs", 1}, {"Caption", 1}, {"Drum", 1}, {"Cube", 1}, {"Bolts", 1}, {"Voxels", 1},
        {"Skewed", 1}, {"Shaded", 1}, {"Colourless", 1}, {"Bolts element", 3}, {"Voxels element", 2},
        {"pump", 1}, {"Rock", 1}, {"Road", 1}, {"Road name", 1}, {"Links", 1},
        // Of the trees
        {"Box3D", 2}, {"Sphere", 2},
        // What only holds another thing is that thing
        {"MultiLine3D", 0}, {"Model", 0},
        // And what is not in the scene for whoever looks at it
        {"Goes with the eye", 0}, {"Hidden", 0}, {"Gone", 0}, {"Flat", 0}, {"Nothing in it", 0},
        {"CadView3D", 0}};
    for (auto it = expected.cbegin(); it != expected.cend(); ++it)
        QVERIFY2(int(named(all_, it.key()).size()) == it.value(),
                 qPrintable(QStringLiteral("%1: %2").arg(it.key()).arg(named(all_, it.key()).size())));
}

void TestCadWriter::itStandsWhereItStood_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QVector3D>("position");    // in the file, with Z up
    QTest::addColumn<QVector3D>("low");
    QTest::addColumn<QVector3D>("high");
    QTest::addColumn<QString>("color");
    // The house is turned a quarter to the left: what was along x goes away
    QTest::newRow("a wall in the house") << "Wall" << QVector3D(10, 0, 0)
        << QVector3D(9.9f, -2, 0) << QVector3D(10.1f, 2, 3) << "#ff0000";
    QTest::newRow("its roof") << "Roof" << QVector3D(10, 0, 3)
        << QVector3D(7.5f, -3, 3) << QVector3D(12.5f, 3, 4) << "#123456";
    QTest::newRow("a post") << "Fence post" << QVector3D(0, 5, 0)
        << QVector3D(-0.05f, 4.95f, 0) << QVector3D(0.05f, 5.05f, 1) << "#ffffff";
    QTest::newRow("an area") << "Pond" << QVector3D(0, -5, 0)
        << QVector3D(0, -8, 0) << QVector3D(4, -5, 0) << "#0000ff";
    QTest::newRow("a solid area") << "Plinth" << QVector3D(-5, 0, 0)
        << QVector3D(-5, -2, 0) << QVector3D(-3, 0, 0.5f) << "#ffff00";
    // 0.1 thick, two metres up, and round at both ends
    QTest::newRow("a limb") << "Arm" << QVector3D(-8, 0, 0)
        << QVector3D(-8.1f, -0.1f, -0.1f) << QVector3D(-7.9f, 0.1f, 2.1f) << "#ff00ff";
    QTest::newRow("a line") << "Cable" << QVector3D(0, 0, 0)
        << QVector3D(0, -3, 0) << QVector3D(2, 0, 2) << "#00ffff";
    QTest::newRow("a thick line") << "Thick line" << QVector3D(0, 0, 0)
        << QVector3D(0, -4, 1) << QVector3D(0, 0, 1) << "#ff8000";
    // Qt's cylinder is 100 high and as thick, all but a hair
    QTest::newRow("Qt's cylinder, lying") << "Drum" << QVector3D(20, 0, 1)
        << QVector3D(19.0004f, -0.4998f, 0.5002f) << QVector3D(20.9996f, 0.4998f, 1.4998f) << "#00aa00";
    QTest::newRow("a shader of its own") << "Shaded" << QVector3D(27, 0, 0)
        << QVector3D(26.5f, -0.5f, -0.5f) << QVector3D(27.5f, 0.5f, 0.5f) << "#336699";
    QTest::newRow("Qt's cube") << "Cube" << QVector3D(22, 0, 0)
        << QVector3D(21.5f, -0.5f, -0.5f) << QVector3D(22.5f, 0.5f, 0.5f) << "#aa0000";
}

void TestCadWriter::itStandsWhereItStood()
{
    QFETCH(QString, name);
    QFETCH(QVector3D, position);
    QFETCH(QVector3D, low);
    QFETCH(QVector3D, high);
    QFETCH(QString, color);
    const Part *p = part(all_, name);
    QVERIFY(p);
    auto text = [](const Vec3 &v) {
        return QStringLiteral("(%1, %2, %3)").arg(v.x).arg(v.y).arg(v.z);
    };
    const QString is = QStringLiteral("at %1, from %2 to %3").arg(text(p->position), text(p->extentsMin),
                                                                  text(p->extentsMax));
    QVERIFY2(isNear(p->position, position.x(), position.y(), position.z()), qPrintable(is));
    QVERIFY2(isNear(p->extentsMin, low.x(), low.y(), low.z()), qPrintable(is));
    QVERIFY2(isNear(p->extentsMax, high.x(), high.y(), high.z()), qPrintable(is));
    QCOMPARE(QStringLiteral("#%1").arg(p->color & 0xffffff, 6, 16, QLatin1Char('0')), color);
}

void TestCadWriter::layersAreThoseChosen()
{
    auto layerOf = [&](const QString &name) { return all_.layers[size_t(part(all_, name)->layer)].name; };
    QCOMPARE(layerOf("House"), "Walls");
    // From what it is in
    QCOMPARE(layerOf("Wall"), "Walls");
    QCOMPARE(layerOf("Roof"), "Roof");
    QCOMPARE(layerOf("Fence post"), "0");
    QVERIFY(save("layer.dxf", {{"layer", "Scene: all"}}).value("ok").toBool());
    const Drawing d = read("layer.dxf");
    QCOMPARE(d.layers[size_t(part(d, "Fence post")->layer)].name, "Scene_ all");
    QCOMPARE(d.layers[size_t(part(d, "Roof")->layer)].name, "Roof");
}

// What a shown CAD file has switched off takes nothing of the scene along
void TestCadWriter::aHiddenLayerHidesNothingOfTheScene_data()
{
    QTest::addColumn<QString>("layer");
    QTest::addColumn<bool>("fileFirst");
    for (const char *layer : {"Pumps", "0"})
        for (const bool first : {true, false})
            QTest::addRow("layer %s, the file %s", layer, first ? "first" : "last") << layer << first;
}

void TestCadWriter::aHiddenLayerHidesNothingOfTheScene()
{
    QFETCH(QString, layer);
    QFETCH(bool, fileFirst);
    // A file with a block on each of two layers, and one that is placed on 0 in
    // the other: that goes by the layer of its place
    OutModel drawing;
    OutContent shape;
    shape.meshes.push_back({{0, rgb(255, 0, 0), ColorFrom::Own},
                            {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1},
                            {0, 2, 1, 0, 1, 3, 0, 3, 2, 1, 2, 3}});
    OutInsert insert;
    insert.style.from = ColorFrom::Layer;
    insert.block = drawing.addBlock("Inner", std::move(shape));
    OutContent outer;
    outer.inserts.push_back(insert);
    for (const char *on : {"Pumps", "0"}) {
        insert.block = drawing.addBlock(QStringLiteral("Old on %1").arg(QLatin1String(on)), OutContent(outer));
        insert.style.layer = drawing.layer(QLatin1String(on));
        drawing.content.inserts.push_back(insert);
    }
    QFile file(dir_.filePath("old-pumps.dxf"));
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write(writeDxf(drawing)) > 0);
    file.close();

    const QString view = R"(CadView3D { id: old; file: CadFile { source: oldFile }
        Component.onCompleted: setLayerVisible(hiddenLayer, false) })";
    const QString own = QStringLiteral("Box3D { objectName: \"New\"; %1 }")
        .arg(layer == "0" ? QString() : QStringLiteral("CadPart.layer: \"%1\"").arg(layer));
    QQmlComponent component(&engine_);
    component.setData(QStringLiteral(R"(import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Cad3d
import Clayground.Canvas3D
Item {
    property url oldFile
    property string hiddenLayer
    function save(file) { return CadWriter.save(view, file, { replace: true }) }
    View3D { id: view
        %1
        %2
    }
})").arg(fileFirst ? view : own, fileFirst ? own : view).toUtf8(), QUrl());
    const std::unique_ptr<QObject> scene(component.createWithInitialProperties(
        {{"oldFile", QUrl::fromLocalFile(file.fileName())}, {"hiddenLayer", layer}}));
    QVERIFY2(scene, qPrintable(component.errorString()));
    QVariant out;
    QMetaObject::invokeMethod(scene.get(), "save", Q_RETURN_ARG(QVariant, out),
                              Q_ARG(QVariant, dir_.filePath("hidden.dxf")));
    QVERIFY2(asMap(out).value("ok").toBool(), qPrintable(asMap(out).value("error").toString()));

    const Drawing d = read("hidden.dxf");
    const auto seen = [&](const Part *p) {
        const Layer &l = d.layers[size_t(p->layer)];
        return l.on && !l.frozen;
    };
    QVERIFY(seen(part(d, "New")));
    const QString other = layer == "0" ? "Pumps" : "0";
    QVERIFY(!seen(part(d, "Old on " + layer)));
    QVERIFY(seen(part(d, "Old on " + other)));
    // And what is in each of them goes with it
    for (const int i : named(d, "Inner"))
        QCOMPARE(seen(&d.parts[size_t(i)]), d.parts[size_t(d.parts[size_t(i)].parent)].name.endsWith(other));
}

void TestCadWriter::manyOfOneAreWrittenOnce()
{
    int posts = 0, trees = 0, walls = 0;
    for (const KeptBlock &b : all_.blocks) {
        posts += b.name == "Fence post";
        trees += b.name == "Tree";
        walls += b.name == "Wall";
    }
    QCOMPARE(posts, 1);
    QCOMPARE(trees, 1);
    QCOMPARE(walls, 2);     // of two sizes
    const auto all = named(all_, "Fence post");
    for (size_t i = 0; i < all.size(); ++i) {
        QVERIFY(isNear(all_.parts[size_t(all[i])].position, double(i), 5, 0));
        QCOMPARE(all_.parts[size_t(all[i])].color, i % 2 ? rgb(128, 128, 128) : rgb(255, 255, 255));
    }
    // The second tree is twice as large
    const Part &tree = all_.parts[size_t(named(all_, "Tree")[1])];
    QVERIFY(isNear(tree.position, 4, 8, 0));
    const Part &small = all_.parts[size_t(named(all_, "Tree")[0])];
    QVERIFY(small.extentsMax.z > 3.4 && small.extentsMax.z < 3.5);  // Qt's sphere is not quite round
    QVERIFY(std::abs(tree.extentsMax.z - 2 * small.extentsMax.z) < 1e-4);
}

void TestCadWriter::linesAndAreas()
{
    // A connector without its second end is none
    int links = 0;
    for (const Placed &p : all_.placed)
        links += p.polyline >= 0 && p.part == named(all_, "Links").front();
    QCOMPARE(links, 1);
    QVERIFY(isNear(part(all_, "Links")->extentsMin, 40, 0, 0) && isNear(part(all_, "Links")->extentsMax, 42, 0, 1));
    // Two voxels side by side, each in its colour
    const Part *rock = part(all_, "Rock");
    QVERIFY(isNear(rock->extentsMin, 34, -0.5, 0) && isNear(rock->extentsMax, 36, 0.5, 1));
    QSet<Rgb> rocks;
    for (const Placed &p : all_.placed)
        if (p.part == named(all_, "Rock").front())
            rocks << p.color;
    QCOMPARE(rocks, (QSet<Rgb>{rgb(255, 0, 0), rgb(0, 0, 255)}));
    int lines = 0, closed = 0;
    QSet<Rgb> colors;
    for (const Placed &p : all_.placed)
        if (p.polyline >= 0 && p.part == named(all_, "LineBatch3D").front()) {
            ++lines;
            closed += all_.polylines[size_t(p.polyline)].closed;
            colors << p.color;
        }
    QCOMPARE(lines, 2);
    QCOMPARE(closed, 1);
    QCOMPARE(colors, (QSet<Rgb>{rgb(255, 0, 0), rgb(0, 255, 0)}));
    // The pond has a hole: 4 times 3 less 1
    double area = 0;
    for (const Placed &p : all_.placed) {
        if (p.mesh < 0 || p.part != named(all_, "Pond").front())
            continue;
        const Mesh &m = all_.meshes[size_t(p.mesh)];
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const float *a = &m.positions[m.indices[i] * 3], *b = &m.positions[m.indices[i + 1] * 3],
                        *c = &m.positions[m.indices[i + 2] * 3];
            area += std::abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) / 2;
        }
    }
    QVERIFY2(std::abs(area - 11) < 1e-4, QByteArray::number(area));
}

void TestCadWriter::labelsAreWritten()
{
    // Counted by the reader and not read; that a second program finds them is
    // tests/second_program.py of Clayground.Cad
    QFile file(dir_.filePath("scene.dxf"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray dxf = file.readAll();
    QCOMPARE(all_.unknownEntities.value("MTEXT"), 6);
    QVERIFY(dxf.contains("\nPumpe \\{1\\}\n"));
    QVERIFY(dxf.contains("\nKühlung\\PAus\n"));
    QVERIFY(dxf.contains("\n10\n1\n20\n-3\n30\n2\n40\n0.7\n"));
    QVERIFY(dxf.contains("\nNorth\n"));
    QVERIFY(isNear(part(all_, "Signs")->position, 0, 0, 1));
    QVERIFY(isNear(part(all_, "Caption")->position, -3, 4, 2));
}

void TestCadWriter::instancesAreParts()
{
    const auto all = named(all_, "Bolts element");
    const Rgb colors[] = {rgb(255, 0, 0), rgb(128, 128, 128), rgb(0, 0, 255)};
    for (size_t i = 0; i < 3; ++i) {
        const Part &p = all_.parts[size_t(all[i])];
        QCOMPARE(all_.parts[size_t(p.parent)].name, "Bolts");
        QCOMPARE(p.color, colors[i]);
    }
}

void TestCadWriter::aStretchedGroupIsRight()
{
    const Part *p = part(all_, "Skewed");
    QVERIFY(isNear(p->position, -20, 0, 0));
    const double half = std::sqrt(0.5);
    QVERIFY(isNear(p->extentsMin, -20 - half, -3 * half, 0));
    QVERIFY(isNear(p->extentsMax, -20 + half, 3 * half, 1));
}

void TestCadWriter::aShownCadFileIsWrittenFromItsParts()
{
    const ReadResult r = readDxfFile(QStringLiteral(CLAY_CAD3D_TEST_DATA
                                                    "/../../../clay_cad/tests/data/plant-small.dxf"));
    QVERIFY(r.ok);
    const Drawing &plant = r.drawing;
    // The parts of the plant one after the other, as they are in the file
    size_t at = 0;
    while (at < all_.parts.size() && all_.parts[at].name != plant.parts.front().name)
        ++at;
    QVERIFY(at + plant.parts.size() <= all_.parts.size());
    // It stands at x = 50 on the ground, and the file was in millimetres
    const Vec3 low{plant.origin.x, plant.origin.y, plant.extentsMin.z};
    auto placed = [&](const Vec3 &p) {
        return Vec3{(p.x - low.x) / 1000 + 50, (p.y - low.y) / 1000, (p.z - low.z) / 1000};
    };
    for (size_t i = 0; i < plant.parts.size(); ++i) {
        const Part &was = plant.parts[i], &is = all_.parts[at + i];
        QCOMPARE(is.name, was.name);
        QCOMPARE(is.attributes, was.attributes);
        QCOMPARE(is.color, was.color);
        QCOMPARE(all_.layers[size_t(is.layer)].name, plant.layers[size_t(was.layer)].name);
        QCOMPARE(is.parent < 0 ? -1 : is.parent - int(at), was.parent);
        const Vec3 p = placed(was.position), lo = placed(was.extentsMin), hi = placed(was.extentsMax);
        QVERIFY2(isNear(is.position, p.x, p.y, p.z), qPrintable(was.name));
        QVERIFY2(isNear(is.extentsMin, lo.x, lo.y, lo.z), qPrintable(was.name));
        QVERIFY2(isNear(is.extentsMax, hi.x, hi.y, hi.z), qPrintable(was.name));
    }
}

// The second start reads no CAD file (#856), and what it shows is saved as what
// the first one showed: the same parts with the same names, places and sizes
void TestCadWriter::afterTheSecondStartItIsSavedAlike()
{
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("plant.dxf"));
    QVERIFY(QFile::copy(QStringLiteral(CLAY_CAD3D_TEST_DATA "/../../../clay_cad/tests/data/plant-small.dxf"),
                        source));
    QVERIFY(QFile::setPermissions(source, QFile::ReadOwner | QFile::WriteOwner));
    const ReadResult original = readDxfFile(source);
    QVERIFY(original.ok);
    Store store(dir.filePath(QStringLiteral("plant.claycad")));
    const auto start = [&](const QString &to) {
        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(CLAY_QML_IMPORT_DIR));
        QQmlComponent component(&engine);
        component.setData(R"(import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Cad3d
Item {
    property alias source: plant.source
    readonly property alias ready: plant.status
    function save(file) { return CadWriter.save(view, file) }
    View3D { id: view; CadView3D { file: CadFile { id: plant } } }
}
)", QUrl::fromLocalFile(dir.filePath(QStringLiteral("Scene.qml"))));
        const std::unique_ptr<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        root->setProperty("source", QUrl::fromLocalFile(source));
        QTRY_COMPARE(root->property("ready").toInt(), 1);
        QVariant said;
        QVERIFY(QMetaObject::invokeMethod(root.get(), "save", Q_RETURN_ARG(QVariant, said),
                                          Q_ARG(QVariant, to)));
        QVERIFY2(QFile::exists(to), qPrintable(asMap(said).value(QStringLiteral("error")).toString()));
    };
    const QString first = dir.filePath(QStringLiteral("first.dxf"));
    const QString second = dir.filePath(QStringLiteral("second.dxf"));
    start(first);
    QCOMPARE(store.why_, QString());
    // As long and as old as before, and no CAD file any more: only who reads it
    // sees that
    {
        const QDateTime time = QFileInfo(source).lastModified();
        QFile file(source);
        const qint64 size = file.size();
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(size, 'x'));
        file.close();
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(time, QFileDevice::FileModificationTime));
    }
    start(second);
    const auto content = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    QVERIFY(content(first).size() > 100000);
    QVERIFY(content(second) == content(first));

    const ReadResult back = readDxfFile(second);
    QVERIFY2(back.ok, qPrintable(back.error));
    const Drawing &was = original.drawing, &is = back.drawing;
    QCOMPARE(is.parts.size(), was.parts.size());
    // In metres, and the middle of the file is the zero point of its view
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-3; };
    for (size_t i = 0; i < was.parts.size(); ++i) {
        const Part &a = was.parts[i], &b = is.parts[i];
        QCOMPARE(b.name, a.name);
        QCOMPARE(b.attributes, a.attributes);
        QCOMPARE(b.parent, a.parent);
        QCOMPARE(is.layers[size_t(b.layer)].name, was.layers[size_t(a.layer)].name);
        QVERIFY(near(b.position.x, (a.position.x - was.origin.x) / 1000));
        QVERIFY(near(b.position.y, (a.position.y - was.origin.y) / 1000));
        QVERIFY(near(b.position.z, (a.position.z - was.extentsMin.z) / 1000));
        QVERIFY(near(b.extentsMax.x - b.extentsMin.x, (a.extentsMax.x - a.extentsMin.x) / 1000));
        QVERIFY(near(b.extentsMax.y - b.extentsMin.y, (a.extentsMax.y - a.extentsMin.y) / 1000));
        QVERIFY(near(b.extentsMax.z - b.extentsMin.z, (a.extentsMax.z - a.extentsMin.z) / 1000));
    }
}

void TestCadWriter::whatIsLeftOutIsNamed()
{
    QMap<QString, QString> left;
    const auto list = saved_.value("notWritten").toList();
    for (const QVariant &l : list)
        left[l.toMap().value("name").toString()] = l.toMap().value("why").toString();
    QCOMPARE(left.keys(), (QStringList{"Board", "Colourless", "Flat", "Gone"}));
    QVERIFY(left["Colourless"].contains("written white"));
    QVERIFY(left["Gone"].contains("mesh cannot be read"));
    QVERIFY(left["Flat"].contains("no size"));
    QVERIFY(left["Board"].contains("2D"));
}

// What the scene above has not: everything that could go missing without a word
void TestCadWriter::nothingGoesMissingSilently()
{
    QQmlComponent component(&engine_);
    component.setData(R"(import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
import Clayground.Cad
import Clayground.Cad3d
import Clayground.Canvas3D
Item {
    property url plantFile
    function save(file) { return CadWriter.save(view, file) }
    View3D {
        id: view
        CadView3D {
            file: CadFile { source: plantFile }
            Box3D { objectName: "Beside the plant"; x: 3 }
            Rectangle { width: 10; height: 10 }
        }
        LineBatch3D {
            objectName: "Lines"
            lines: [{ points: [Qt.vector3d(0, 0, 0), Qt.vector3d(NaN, 0, 0)], color: "red", width: 1 },
                    { points: [Qt.vector3d(0, 0, 0), Qt.vector3d(1, 0, 0)], color: "red", width: 1 }]
            Box3D { objectName: "On the lines" }
        }
        LabelBatch3D {
            objectName: "Names"
            labels: [{ position: Qt.vector3d(NaN, 0, 0), text: "nowhere", size: 1 }]
        }
        LabelBatch3D {
            id: curved
            objectName: "Curved"
            Component.onCompleted: setCurvedLabels([{ text: "ab", color: "red", size: 1, opacity: 1,
                positions: [Qt.vector3d(0, 0, 0), Qt.vector3d(1, 0, 0)], angles: [0, 0] }])
        }
        Model {
            objectName: "Plates"
            source: "#Cube"
            materials: PrincipledMaterial {}
            instancing: InstanceList { instances: [
                InstanceListEntry { scale: Qt.vector3d(1, 0, 1) },
                InstanceListEntry { scale: Qt.vector3d(1, 1, 1) } ] }
        }
        Model {
            objectName: "Broken"
            materials: PrincipledMaterial {}
            geometry: ProceduralMesh {
                positions: [Qt.vector3d(0, 0, 0), Qt.vector3d(1, 0, 0), Qt.vector3d(0, 1, 0), Qt.vector3d(NaN, 0, 0)]
                indexes: [0, 1, 2, 0, 1, 3]
            }
        }
        Model {
            objectName: "Very many"
            source: "#Cube"
            materials: PrincipledMaterial {}
            instancing: RandomInstancing {
                instanceCount: 1000001
                position: InstanceRange { from: Qt.vector3d(0, 0, 0); to: Qt.vector3d(9, 9, 9) }
            }
        }
        // Each with a sphere of 4,900 triangles, which is there once
        Model {
            objectName: "Balls"
            source: "#Sphere"
            materials: PrincipledMaterial {}
            instancing: RandomInstancing {
                instanceCount: 4000
                position: InstanceRange { from: Qt.vector3d(-900, -900, -900); to: Qt.vector3d(900, 900, 900) }
            }
        }
        Model { objectName: "Clear"; source: "#Cube"; materials: PrincipledMaterial { opacity: 0 } }
        Node { Box3D { objectName: "  " } Box3D { objectName: "Two\nlines" } }
    }
})", QUrl());
    const std::unique_ptr<QObject> scene(component.createWithInitialProperties(
        {{"plantFile", QUrl::fromLocalFile(QStringLiteral(CLAY_CAD3D_TEST_DATA
                                                          "/../../../clay_cad/tests/data/plant-small.dxf"))}}));
    QVERIFY2(scene, qPrintable(component.errorString()));
    QTest::qWait(100);
    QVariant out;
    QMetaObject::invokeMethod(scene.get(), "save", Q_RETURN_ARG(QVariant, out),
                              Q_ARG(QVariant, dir_.filePath("odd.dxf")));
    const QVariantMap saved = asMap(out);
    QVERIFY2(saved.value("ok").toBool(), qPrintable(saved.value("error").toString()));
    QMap<QString, QString> left;
    const auto list = saved.value("notWritten").toList();
    for (const QVariant &l : list)
        left[l.toMap().value("name").toString()] = l.toMap().value("why").toString();
    QCOMPARE(left.keys(), (QStringList{"Broken", "CadView3D", "Curved", "Lines", "Names", "Plates", "Very many"}));
    QVERIFY(left["CadView3D"].contains("2D"));
    QVERIFY(left["Curved"].contains("curve"));
    QVERIFY(left["Lines"].contains("no number") && left["Names"].contains("no number"));
    QVERIFY(left["Broken"].contains("no number"));
    QVERIFY(left["Plates"].contains("without a size"));
    QVERIFY(left["Very many"].contains("1000000"));

    const Drawing d = read("odd.dxf");
    QCOMPARE(saved.value("parts").toInt(), int(d.parts.size()));
    QCOMPARE(saved.value("triangles").toInt(), d.triangleCount());
    // Beside the parts of the plant, which has no name here, and on the lines
    QCOMPARE(part(d, "Beside the plant")->parent, -1);
    QCOMPARE(part(d, "Beside the plant")->position.x, 3.0);
    QCOMPARE(part(d, "Bay 1")->parent, -1);
    QVERIFY(part(d, "On the lines"));
    QCOMPARE(named(d, "Plates element").size(), size_t(1));
    QCOMPARE(named(d, "Balls element").size(), size_t(4000));
    QVERIFY(part(d, "Two lines"));
    QVERIFY(part(d, "Box3D"));
    QVERIFY(!part(d, "Clear"));
    QVERIFY(QFileInfo(dir_.filePath("odd.dxf")).size() < 3000000);
}

void TestCadWriter::anEmptySceneIsNoFile()
{
    QQmlComponent component(&engine_);
    component.setData(R"(import QtQuick
import QtQuick3D
import Clayground.Cad3d
Item {
    function save(file) { return CadWriter.save(view, file) }
    function saveNothing(file) { return CadWriter.save(null, file) }
    function saveItem(file) { return CadWriter.save(this, file) }
    View3D { id: view; PerspectiveCamera {} DirectionalLight {} Node { objectName: "Empty" } }
})", QUrl());
    const std::unique_ptr<QObject> scene(component.create());
    QVERIFY2(scene, qPrintable(component.errorString()));
    const QList<QPair<const char *, QString>> calls{{"save", "nothing in it"}, {"saveNothing", "View3D or a Node"},
                                                    {"saveItem", "View3D or a Node"}};
    for (const auto &[call, why] : calls) {
        QVariant out;
        QMetaObject::invokeMethod(scene.get(), call, Q_RETURN_ARG(QVariant, out),
                                  Q_ARG(QVariant, dir_.filePath("empty.dxf")));
        QVERIFY2(asMap(out).value("error").toString().contains(why), qPrintable(asMap(out).value("error").toString()));
        QVERIFY(!QFile::exists(dir_.filePath("empty.dxf")));
    }
}

// The disk is full, or the like: what was there is there still
void TestCadWriter::aFailedWriteLeavesTheOldFile()
{
#ifdef Q_OS_UNIX
    QFile file(dir_.filePath("old.dxf"));
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write("old") == 3);
    file.close();
    const auto names = [&] { return QDir(dir_.path()).entryList(QDir::Files | QDir::Hidden); };
    const QStringList before = names();
    rlimit was;
    QCOMPARE(getrlimit(RLIMIT_FSIZE, &was), 0);
    const auto handler = std::signal(SIGXFSZ, SIG_IGN);
    rlimit little = was;
    little.rlim_cur = 20000;            // of some 600 KB
    QCOMPARE(setrlimit(RLIMIT_FSIZE, &little), 0);
    const auto r = save("old.dxf", {{"replace", true}});
    setrlimit(RLIMIT_FSIZE, &was);
    std::signal(SIGXFSZ, handler);
    QVERIFY(!r.value("ok").toBool());
    QVERIFY2(r.value("error").toString().contains("cannot write"), qPrintable(r.value("error").toString()));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), "old");
    QCOMPARE(names(), before);          // and nothing half done beside it
#else
    QSKIP("limits the size of files as Unix does");
#endif
}

void TestCadWriter::aPartOfTheScene()
{
    QVariant out;
    QMetaObject::invokeMethod(scene_.get(), "savePart", Q_RETURN_ARG(QVariant, out),
                              Q_ARG(QVariant, scene_->property("house")),
                              Q_ARG(QVariant, QUrl::fromLocalFile(dir_.filePath("house.dxf"))),
                              Q_ARG(QVariant, QVariantMap()));
    QVERIFY2(asMap(out).value("ok").toBool(), qPrintable(asMap(out).value("error").toString()));
    const Drawing d = read("house.dxf");
    QCOMPARE(d.parts.size(), size_t(4));
    // Where it stands in the scene
    QVERIFY(isNear(part(d, "House")->position, 10, 0, 0));
    QVERIFY(isNear(part(d, "Roof")->extentsMin, 7.5, -3, 3));
}

void TestCadWriter::unitsAndScale()
{
    QVERIFY(save("mm.dxf", {{"unit", "millimetres"}}).value("ok").toBool());
    Drawing d = read("mm.dxf");
    QCOMPARE(d.unitName, "millimetres");
    QVERIFY(isNear(part(d, "Roof")->extentsMax, 12500, 3000, 4000, 0.1));
    // A scene whose unit is a centimetre
    QVERIFY(save("cm.dxf", {{"metersPerWorldUnit", 0.01}}).value("ok").toBool());
    d = read("cm.dxf");
    QVERIFY(isNear(part(d, "Roof")->extentsMax, 0.125, 0.03, 0.04, 1e-6));
}

// A scene one walks through counts in centimetres, and says so
void TestCadWriter::aSceneSaysItsUnit()
{
    QQmlComponent component(&engine_);
    component.setData(R"(import QtQuick
import QtQuick3D
import Clayground.Cad3d
import Clayground.Canvas3D
Item {
    function save(file, options) { return CadWriter.save(view, file, options) }
    function saveBox(file, options) { return CadWriter.save(box, file, options) }
    View3D {
        id: view
        PerspectiveCamera {}
        Box3D { id: box; objectName: "Box"; width: 100; height: 200; depth: 50 }
        Locomotion3D {}
    }
})", QUrl());
    const std::unique_ptr<QObject> scene(component.create());
    QVERIFY2(scene, qPrintable(component.errorString()));
    auto sizeOf = [&](const char *call, const QVariantMap &options) {
        QVariant out;
        QMetaObject::invokeMethod(scene.get(), call, Q_RETURN_ARG(QVariant, out),
                                  Q_ARG(QVariant, dir_.filePath("unit.dxf")), Q_ARG(QVariant, options));
        const auto sides = asMap(out).value("size").toList();
        return sides.size() == 3 ? Vec3{sides[0].toDouble(), sides[1].toDouble(), sides[2].toDouble()} : Vec3{};
    };
    QVERIFY(isNear(sizeOf("save", {}), 1, 0.5, 2));
    QVERIFY(isNear(read("unit.dxf").extentsMax, 0.5, 0.25, 2));
    // In metres, whatever the file counts in, and a part of it is no different
    QVERIFY(isNear(sizeOf("saveBox", {{"replace", true}, {"unit", "millimetres"}}), 1, 0.5, 2));
    QVERIFY(isNear(read("unit.dxf").extentsMax, 500, 250, 2000));
    // What the call says counts more
    QVERIFY(isNear(sizeOf("save", {{"replace", true}, {"metersPerWorldUnit", 1}}), 100, 50, 200));
}

void TestCadWriter::aFileThatIsThereIsKept()
{
    QFile file(dir_.filePath("mine.dxf"));
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write("mine") == 4);
    file.close();
    for (const QVariantMap &options : {QVariantMap(), QVariantMap{{"replace", false}}}) {
        const auto r = save("mine.dxf", options);
        QVERIFY(!r.value("ok").toBool());
        QVERIFY(r.value("error").toString().contains("there already"));
    }
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), "mine");
    file.close();
    QVERIFY(save("mine.dxf", {{"replace", true}}).value("ok").toBool());
    QVERIFY(file.size() > 1000);
}

void TestCadWriter::whatCannotBeIsRefused_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QVariantMap>("options");
    QTest::addColumn<QString>("why");
    QTest::newRow("no file") << "" << QVariantMap() << "no file";
    QTest::newRow("no whole path") << "scene.dxf" << QVariantMap() << "whole path";
    QTest::newRow("somewhere else") << "https://example.com/a.dxf" << QVariantMap() << "whole path";
    QTest::newRow("no DXF") << "/tmp/Sandbox.qml" << QVariantMap() << ".dxf";
    QTest::newRow("a DWG") << "/tmp/a.dwg" << QVariantMap() << "Dojo";
    QTest::newRow("no folder") << dir_.filePath("no/folder/a.dxf") << QVariantMap() << "cannot write";
    QTest::newRow("a typo") << dir_.filePath("a.dxf") << QVariantMap{{"layr", "a"}} << "no option \"layr\"";
    QTest::newRow("no unit") << dir_.filePath("a.dxf") << QVariantMap{{"unit", "cubits"}} << "no unit";
    QTest::newRow("no scale") << dir_.filePath("a.dxf") << QVariantMap{{"metersPerWorldUnit", 0}} << "above 0";
    QTest::newRow("a text for replace") << dir_.filePath("a.dxf") << QVariantMap{{"replace", "false"}}
                                        << "true or false";
}

void TestCadWriter::whatCannotBeIsRefused()
{
    QFETCH(QString, file);
    QFETCH(QVariantMap, options);
    QFETCH(QString, why);
    QVariant out;
    QMetaObject::invokeMethod(scene_.get(), "save", Q_RETURN_ARG(QVariant, out), Q_ARG(QVariant, file),
                              Q_ARG(QVariant, options));
    QVERIFY(!asMap(out).value("ok").toBool());
    QVERIFY2(asMap(out).value("error").toString().contains(why), qPrintable(asMap(out).value("error").toString()));
    QVERIFY(!QFile::exists(dir_.filePath("a.dxf")));
}

void TestCadWriter::aHostCanRefuse()
{
    qApp->setProperty("clayCadWriteRefused", "this is somebody else's scene");
    const auto r = save("theirs.dxf");
    qApp->setProperty("clayCadWriteRefused", QVariant());
    QVERIFY(!r.value("ok").toBool());
    QCOMPARE(r.value("error").toString(), "this is somebody else's scene");
    QVERIFY(!QFile::exists(dir_.filePath("theirs.dxf")));
}

QTEST_MAIN(TestCadWriter)
#include "tst_cadwriter.moc"
