// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The DXF writer (#857): what it writes is read back by Clayground's own reader
// and compared part by part. second_program.py lets others look at the same
// files, which this program leaves in the folder CLAY_CAD_KEEP names.
#include "dxfreader.h"
#include "dxfwriter.h"
#include "vec3.h"

#include <QDir>
#include <QFile>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QRandomGenerator>
#include <QSet>
#include <QTest>

#include <cmath>

using namespace Clayground::Cad;

namespace {

Drawing readFixture(const char *name)
{
    const ReadResult r = readDxfFile(QStringLiteral(CLAY_CAD_TEST_DATA "/%1").arg(QLatin1String(name)));
    if (!r.ok)
        qFatal("%s: %s", name, qPrintable(r.error));
    return r.drawing;
}

Drawing readBack(const QByteArray &dxf, const char *keepAs = nullptr)
{
    const QString folder = qEnvironmentVariable("CLAY_CAD_KEEP");
    if (keepAs && !folder.isEmpty()) {
        QFile file(QDir(folder).filePath(QLatin1String(keepAs)));
        if (!file.open(QIODevice::WriteOnly) || file.write(dxf) != dxf.size())
            qFatal("cannot keep %s", keepAs);
    }
    const ReadResult r = readDxf(dxf);
    if (!r.ok)
        qFatal("not read back: %s", qPrintable(r.error));
    return r.drawing;
}

OutMesh box(double w, double d, double h)
{
    OutMesh m;
    for (int i = 0; i < 8; ++i)
        m.positions.insert(m.positions.end(), {i & 1 ? w : 0, i & 2 ? d : 0, i & 4 ? h : 0});
    m.indices = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
    return m;
}

int place(OutModel &model, const QString &name, OutContent content, const Affine &at = {})
{
    OutInsert insert;
    insert.style.from = ColorFrom::Layer;
    insert.block = model.addBlock(name, std::move(content));
    insert.place = at;
    model.content.inserts.push_back(insert);
    return insert.block;
}

OutContent with(OutMesh mesh)
{
    OutContent c;
    c.meshes.push_back(std::move(mesh));
    return c;
}

Affine at(double x, double y, double z)
{
    Affine a;
    a.m[0][3] = x;
    a.m[1][3] = y;
    a.m[2][3] = z;
    return a;
}

bool isNear(const Vec3 &a, const Vec3 &b, double tolerance)
{
    return distance(a, b) <= tolerance;
}

QByteArray said(const Vec3 &v)
{
    return QStringLiteral("(%1, %2, %3)").arg(v.x).arg(v.y).arg(v.z).toUtf8();
}

// The parts that anything can be seen of. Of the others only those are written
// whose block was read, which then has a name and attributes alone.
std::vector<int> partsWithShapes(const Drawing &d)
{
    std::vector<int> out;
    for (size_t i = 0; i < d.parts.size(); ++i)
        if (d.parts[i].hasExtents)
            out.push_back(int(i));
    return out;
}

// Corner by corner where they stand, whatever the order of the triangles
double volume(const Drawing &d)
{
    double v = 0;
    for (const Placed &p : d.placed) {
        if (p.mesh < 0)
            continue;
        const Mesh &m = d.meshes[size_t(p.mesh)];
        const bool still = p.part < 0 || d.parts[size_t(p.part)].entityType != QLatin1String("INSERT");
        auto corner = [&](quint32 i) {
            const Vec3 c{m.positions[i * 3], m.positions[i * 3 + 1], m.positions[i * 3 + 2]};
            return still ? c : d.place(p).map(c);
        };
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
            v += dot(corner(m.indices[i]), cross(corner(m.indices[i + 1]), corner(m.indices[i + 2]))) / 6;
    }
    return v;
}

} // namespace

class TestDxfWriter : public QObject
{
    Q_OBJECT

private slots:
    void aReadFileComesBack_data();
    void aReadFileComesBack();
    void theReaderKeepsTheBlocks();
    void aBoxIsClosedAndHasSixFaces();
    void everyPlaceIsRight();
    void aSkewedPlaceIsRight();
    void whatHasNoSizeIsLeftOut();
    void namesAreKept();
    void aNameIsWrittenSoThatItIsAllowed();
    void whatIsTheSameIsWrittenOnce();
    void whatIsTooMuchIsRefused();
    void layersAndColours();
    void twoFilesWithOneLayerName();
    void linesOfEveryKind();
    void textsAreWritten();
    void theSameModelIsTheSameFile();
};

void TestDxfWriter::aReadFileComesBack_data()
{
    QTest::addColumn<QByteArray>("file");
    QTest::addColumn<double>("scale");
    QTest::newRow("the small plant") << QByteArray("plant-small.dxf") << 1.0;
    QTest::newRow("the small plant in metres") << QByteArray("plant-small.dxf") << 0.001;
    QTest::newRow("blocks") << QByteArray("blocks.dxf") << 1.0;
    QTest::newRow("solid bodies") << QByteArray("solids.dxf") << 1.0;
    QTest::newRow("meshes") << QByteArray("meshes.dxf") << 1.0;
    QTest::newRow("lines") << QByteArray("linework.dxf") << 25.4;
}

void TestDxfWriter::aReadFileComesBack()
{
    QFETCH(QByteArray, file);
    QFETCH(double, scale);
    const Drawing before = readFixture(file);
    OutModel model;
    model.unitCode = scale == 0.001 ? 6 : 4;
    addDrawing(model, model.content, before, scale, {});
    const QByteArray name = (scale == 1 ? "same-" : "scaled-") + file;
    const Drawing after = readBack(writeDxf(model), name.constData());

    QCOMPARE(after.unitCode, model.unitCode);
    QCOMPARE(after.triangleCount(), before.triangleCount());
    QCOMPARE(after.segmentCount(), before.segmentCount());
    QVERIFY2(after.warnings.isEmpty(), qPrintable(after.warnings.join(", ")));
    QVERIFY(after.unknownEntities.isEmpty());
    const double most = 1e-6 * scale
                       * std::max(1.0, distance(before.extentsMin, before.extentsMax));
    QVERIFY(isNear(sub(after.extentsMax, after.extentsMin),
                 mul(sub(before.extentsMax, before.extentsMin), scale), most));
    QVERIFY(std::abs(volume(after) - volume(before) * scale * scale * scale)
            <= 1e-5 * std::abs(volume(before)) * scale * scale * scale + 1e-12);

    const auto was = partsWithShapes(before), is = partsWithShapes(after);
    QCOMPARE(is.size(), was.size());
    // Positions in the written file begin in the middle of what was read
    const auto placed = [&](const Vec3 &p) { return mul(sub(p, before.origin), scale); };
    for (size_t i = 0; i < was.size(); ++i) {
        const Part &a = before.parts[size_t(was[i])], &b = after.parts[size_t(is[i])];
        // One place of blocks.dxf calls "Flag" by "flag", which is the same
        QCOMPARE(b.name.toLower(), a.name.toLower());
        QCOMPARE(b.attributes, a.attributes);
        QCOMPARE(after.layers[size_t(b.layer)].name, before.layers[size_t(a.layer)].name);
        QCOMPARE(b.color, a.color);
        QCOMPARE(b.parent < 0 ? QString() : after.parts[size_t(b.parent)].name.toLower(),
                 a.parent < 0 ? QString() : before.parts[size_t(a.parent)].name.toLower());
        QVERIFY2(isNear(b.position, placed(a.position), most),
                 a.name.toUtf8() + " stands at " + said(b.position) + " and not at " + said(placed(a.position)));
        QVERIFY2(isNear(b.extentsMin, placed(a.extentsMin), most)
                     && isNear(b.extentsMax, placed(a.extentsMax), most),
                 a.name.toUtf8() + " has another size: " + said(b.extentsMin) + " to " + said(b.extentsMax));
    }
    // Each layer that something is on, as it was
    for (const Placed &p : before.placed) {
        const Layer &layer = before.layers[size_t(p.layer)];
        const int there = after.layerIndex(layer.name);
        QVERIFY(there >= 0);
        QCOMPARE(after.layers[size_t(there)].color, layer.color);
        QCOMPARE(after.layers[size_t(there)].on, layer.on);
        QCOMPARE(after.layers[size_t(there)].frozen, layer.frozen);
    }
    // And each shape in the colour it was drawn in
    QMap<Rgb, int> colours, coloursNow;
    for (const Placed &p : before.placed)
        ++colours[p.color];
    for (const Placed &p : after.placed)
        ++coloursNow[p.color];
    QCOMPARE(coloursNow.keys(), colours.keys());
}

void TestDxfWriter::theReaderKeepsTheBlocks()
{
    const Drawing d = readFixture("plant-small.dxf");
    // Both bays, and the flange of many places once
    QCOMPARE(d.inserts.size(), size_t(2));
    QMap<QString, int> named;
    for (const KeptBlock &b : d.blocks)
        ++named[b.name];
    QCOMPARE(named.value("Flange DN100"), 1);
    QVERIFY(named.contains("Pipe DN100 x 340"));
    for (const KeptInsert &i : d.inserts)
        QVERIFY(d.blocks[size_t(i.block)].name.startsWith("Bay"));
}

void TestDxfWriter::aBoxIsClosedAndHasSixFaces()
{
    // As a 3D scene has it: three corners of its own for every triangle
    const OutMesh shared = box(2, 3, 4);
    OutMesh loose;
    for (const quint32 i : shared.indices) {
        loose.indices.push_back(quint32(loose.indices.size()));
        loose.positions.insert(loose.positions.end(), shared.positions.begin() + i * 3,
                               shared.positions.begin() + i * 3 + 3);
    }
    OutModel model;
    place(model, "Box", with(loose));
    const QByteArray dxf = writeDxf(model);
    // 92 corners, 93 numbers for the faces: six times four corners and how many
    QVERIFY(dxf.contains("\n92\n8\n"));
    QVERIFY(dxf.contains("\n93\n30\n"));
    const Drawing d = readBack(dxf);
    QCOMPARE(d.triangleCount(), 12);
    QVERIFY(std::abs(volume(d) - 24) < 1e-9);
}

void TestDxfWriter::everyPlaceIsRight()
{
    // Turned any way, scaled and mirrored: a DXF has axes of its own for each
    QRandomGenerator random(7);
    auto number = [&](double lo, double hi) { return lo + (hi - lo) * random.generateDouble(); };
    OutModel model;
    std::vector<Affine> places;
    for (int i = 0; i < 200; ++i) {
        QMatrix4x4 m;
        m.translate(float(number(-50, 50)), float(number(-50, 50)), float(number(-50, 50)));
        // Some upright, upside down and along an axis, where the axes change over
        static const QVector3D turns[] = {{0, 0, 0}, {180, 0, 0}, {90, 0, 0}, {0, 90, 0},
                                          {0, 180, 0}, {0.5f, 0.2f, 0}, {-90, 0, 90}};
        m.rotate(i < 42 ? QQuaternion::fromEulerAngles(turns[i % 7])
                        : QQuaternion::fromEulerAngles(float(number(-180, 180)), float(number(-180, 180)),
                                                       float(number(-180, 180))));
        m.scale(float(number(0.2, 3)) * (i % 2 ? -1 : 1), float(number(0.2, 3)),
                float(number(0.2, 3)) * (i % 3 ? -1 : 1));
        Affine a;
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c)
                a.m[r][c] = m(r, c);
        places.push_back(a);
        place(model, "Box", with(box(1, 2, 3)), a);
    }
    QCOMPARE(model.blocks().size(), size_t(1));
    const Drawing d = readBack(writeDxf(model), "places.dxf");
    QCOMPARE(d.parts.size(), places.size());
    for (size_t i = 0; i < places.size(); ++i) {
        const Vec3 zero{places[i].m[0][3], places[i].m[1][3], places[i].m[2][3]};
        QVERIFY2(isNear(d.parts[i].position, zero, 1e-4), QByteArray::number(int(i)));
        Vec3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
        for (int k = 0; k < 8; ++k) {
            const Vec3 p = places[i].map({k & 1 ? 1. : 0., k & 2 ? 2. : 0., k & 4 ? 3. : 0.});
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
        QVERIFY2(isNear(d.parts[i].extentsMin, lo, 1e-4) && isNear(d.parts[i].extentsMax, hi, 1e-4),
                 QByteArray::number(int(i)) + said(d.parts[i].extentsMin) + said(lo));
    }
}

void TestDxfWriter::aSkewedPlaceIsRight()
{
    // A group that is stretched, and turned boxes in it: no block can be
    // placed like that, so its shapes take the skew
    OutModel model;
    OutContent wall = with(box(1, 1, 1));
    OutInsert stone;
    stone.block = model.addBlock("Stone", with(box(1, 1, 1)));
    stone.place = at(2, 0, 0);
    wall.inserts.push_back(stone);
    Affine skew;
    skew.m[0][1] = 0.5;
    skew.m[0][3] = 10;
    skew.m[2][2] = 2;
    place(model, "Wall", wall, skew);
    place(model, "Wall", wall, at(0, 20, 0));
    const Drawing d = readBack(writeDxf(model), "skewed.dxf");
    QCOMPARE(d.parts.size(), size_t(4));
    QCOMPARE(d.parts[0].name, "Wall");
    QCOMPARE(d.parts[1].name, "Stone");
    QCOMPARE(d.parts[1].parent, 0);
    QVERIFY(isNear(d.parts[0].position, {10, 0, 0}, 1e-6));
    QVERIFY(isNear(d.parts[1].position, {12, 0, 0}, 1e-6));
    QVERIFY(isNear(d.parts[1].extentsMax, {13.5, 1, 2}, 1e-6));
    QVERIFY(isNear(d.parts[3].extentsMax, {3, 21, 1}, 1e-6));
    QVERIFY(std::abs(volume(d) - 6) < 1e-6);
}

void TestDxfWriter::whatHasNoSizeIsLeftOut()
{
    OutModel model;
    Affine flat;
    flat.m[2][2] = 0;
    place(model, "Flat", with(box(1, 1, 1)), flat);
    Affine nowhere;
    nowhere.m[0][3] = std::nan("");
    place(model, "Nowhere", with(box(1, 1, 1)), nowhere);
    place(model, "Box", with(box(1, 1, 1)));
    const QByteArray dxf = writeDxf(model);
    QVERIFY(!dxf.contains("nan"));
    const Drawing d = readBack(dxf);
    QCOMPARE(d.parts.size(), size_t(1));
    QCOMPARE(d.parts[0].name, "Box");
}

void TestDxfWriter::namesAreKept()
{
    // Three objects of one name and different shapes, as boxes in a scene
    OutModel model;
    const QStringList names{"Wall", "Wall", "wall", "Wall (2)", "Tür/Fenster", "Tür:Fenster",
                            "*U5", "  ", QString(300, 'x')};
    for (int i = 0; i < names.size(); ++i)
        place(model, names[i], with(box(1 + i, 1, 1)), at(0, 2 * i, 0));
    const QByteArray dxf = writeDxf(model);
    QVERIFY(dxf.contains("\nWall (2)\n"));
    QVERIFY(dxf.contains("\nwall (3)\n"));
    QVERIFY(dxf.contains("\nWall (2) (2)\n"));
    const Drawing d = readBack(dxf, "names.dxf");
    QCOMPARE(d.parts.size(), size_t(names.size()));
    for (int i = 0; i < names.size() - 2; ++i)
        QCOMPARE(d.parts[size_t(i)].name, names[i]);
    QCOMPARE(d.parts.back().name, QString(250, 'x'));
}

void TestDxfWriter::aNameIsWrittenSoThatItIsAllowed()
{
    QCOMPARE(allowedName("Wall 1"), "Wall 1");
    QCOMPARE(allowedName("a<b>c/d\\e\"f:g;h?i*j|k,l=m`n"), "a_b_c_d_e_f_g_h_i_j_k_l_m_n");
    QCOMPARE(allowedName("two\nlines"), "two_lines");
    QCOMPARE(allowedName(""), "_");
    OutModel model;
    QCOMPARE(model.layer("Walls"), model.layer("walls"));
    QCOMPARE(model.layer("0"), 0);
}

void TestDxfWriter::whatIsTheSameIsWrittenOnce()
{
    OutModel model;
    for (int i = 0; i < 100; ++i)
        place(model, "Post", with(box(1, 1, 5)), at(2 * i, 0, 0));
    QCOMPARE(model.blocks().size(), size_t(1));
    Written written;
    QCOMPARE(writeDxf(model, &written).count("\nMESH\n5\n"), 1);
    QCOMPARE(written.error, QString());
    QCOMPARE(written.parts, 100);
    QCOMPARE(written.triangles, 1200);
    QVERIFY(isNear(written.size, {199, 1, 5}, 1e-9));
}

void TestDxfWriter::whatIsTooMuchIsRefused()
{
    auto refused = [](const OutModel &model, const char *why) {
        Written written;
        const QByteArray dxf = writeDxf(model, &written);
        return dxf.isEmpty() && written.error.contains(QLatin1String(why));
    };
    // Blocks within blocks: each ten times in the next is a few lines
    auto nested = [](int depth, int times) {
        OutModel model;
        int block = model.addBlock("0", with(box(1, 1, 1)));
        for (int d = 1; d < depth; ++d) {
            OutContent c;
            for (int k = 0; k < times; ++k) {
                OutInsert i;
                i.block = block;
                i.place = at(k, 0, 0);
                c.inserts.push_back(i);
            }
            block = model.addBlock(QString::number(d), std::move(c));
        }
        OutInsert i;
        i.block = block;
        model.content.inserts.push_back(i);
        return model;
    };
    QVERIFY(refused(nested(8, 10), "1000000 parts"));
    QVERIFY(refused(nested(65, 1), "64 deep"));
    Written written;
    const QByteArray deepest = writeDxf(nested(64, 1), &written);
    QCOMPARE(written.parts, 64);
    QCOMPARE(readBack(deepest).parts.size(), size_t(64));

    // Turned and then stretched each thing is needed anew: 2,000 of 5,000
    // triangles each would be ten million to store
    OutMesh much;
    for (int i = 0; i < 5000; ++i) {
        much.positions.insert(much.positions.end(), {0, 1.0 + i, 0, 1, 0, double(i), 0, 2.0 + i, 1});
        for (int k = 0; k < 3; ++k)
            much.indices.push_back(quint32(i * 3 + k));
    }
    OutModel model;
    const int one = model.addBlock("Much", with(much));
    Affine stretched;
    stretched.m[0][0] = 3;
    for (int i = 0; i < 2000; ++i) {
        OutInsert insert;
        insert.block = one;
        const double a = (i + 1) / 2000.0;
        Affine turned;
        turned.m[0][0] = turned.m[1][1] = std::cos(a);
        turned.m[1][0] = std::sin(a);
        turned.m[0][1] = -std::sin(a);
        insert.place = stretched * turned;
        model.content.inserts.push_back(insert);
    }
    QVERIFY(refused(model, "to store"));
}

void TestDxfWriter::layersAndColours()
{
    OutModel model;
    // Drawn "by block" on layer 0: the place says both
    OutMesh mesh = box(1, 1, 1);
    mesh.style.from = ColorFrom::Block;
    const int block = model.addBlock("Box", with(mesh));
    auto put = [&](const QString &layer, Rgb color, double x) {
        OutInsert i;
        i.block = block;
        i.style = {model.layer(layer), color, ColorFrom::Own};
        i.place = at(x, 0, 0);
        model.content.inserts.push_back(i);
    };
    put("Walls", rgb(255, 0, 0), 0);
    put("Roof", rgb(12, 34, 56), 2);
    put("Roof", rgb(255, 255, 255), 4);
    const Drawing d = readBack(writeDxf(model), "colours.dxf");
    QCOMPARE(d.parts.size(), size_t(3));
    const QStringList layers{"Walls", "Roof", "Roof"};
    const Rgb colours[] = {rgb(255, 0, 0), rgb(12, 34, 56), rgb(255, 255, 255)};
    for (size_t i = 0; i < 3; ++i) {
        QCOMPARE(d.layers[size_t(d.parts[i].layer)].name, layers[qsizetype(i)]);
        QCOMPARE(d.parts[i].color, colours[i]);
        QCOMPARE(d.layers[size_t(d.placed[i].layer)].name, layers[qsizetype(i)]);
        QCOMPARE(d.placed[i].color, colours[i]);
    }
}

void TestDxfWriter::twoFilesWithOneLayerName()
{
    OutModel model;
    QCOMPARE(model.layer("Walls"), 1);
    // The first file says what the layer of the scene looks like, and the
    // second, which has it otherwise, gets one of its own
    QCOMPARE(model.layerLike({"Walls", rgb(255, 0, 0)}), 1);
    QCOMPARE(model.layerLike({"Walls", rgb(255, 0, 0)}), 1);
    const int other = model.layerLike({"Walls", rgb(0, 255, 0), false});
    QCOMPARE(model.layerLike({"Walls", rgb(0, 255, 0), false}), other);
    QCOMPARE(model.layers()[size_t(other)].name, "Walls (2)");
    const Drawing d = readBack(writeDxf(model));
    QCOMPARE(d.layers.size(), size_t(3));
    QVERIFY(d.layers[1].on && !d.layers[2].on);
    QCOMPARE(d.layers[2].color, rgb(0, 255, 0));
}

void TestDxfWriter::linesOfEveryKind()
{
    OutModel model;
    OutContent c;
    c.lines.push_back({{}, {0, 0, 0, 1, 2, 3}, false});
    c.lines.push_back({{}, {0, 0, 1, 2, 0, 1, 2, 2, 1, 0, 0, 1}, true});
    c.lines.push_back({{}, {0, 0, 0, 1, 0, 1, 2, 0, 0, 3, 0, 5}, false});
    c.lines.push_back({{}, {5, 5, 5}, false});
    place(model, "Lines", c);
    const Drawing d = readBack(writeDxf(model), "lines.dxf");
    QCOMPARE(d.polylineCount(), 3);
    QCOMPARE(d.segmentCount(), 1 + 3 + 3);
    QCOMPARE(d.polylines[0].points.size(), size_t(6));
    QVERIFY(d.polylines[1].closed);
    QVERIFY(!d.polylines[2].closed);
}

void TestDxfWriter::textsAreWritten()
{
    // The reader counts texts and does not read them, so what is written is
    // looked at here, and by a second program in second_program.py
    OutModel model;
    model.textHeight = 0.25;
    OutText t;
    t.text = "Pumpe {1} \\ x^2\nKühlung";
    t.at = {1, 2, 3};
    t.style.color = rgb(255, 0, 0);
    model.content.texts.push_back(t);
    t.text = QString(600, 'a');
    t.at = {4, 5, 6};
    t.right = {0, 1, 0};
    t.up = {0, 0, 1};
    t.height = 2;
    OutContent c;
    c.texts.push_back(t);
    place(model, "Sign", c, at(10, 0, 0));
    const QByteArray dxf = writeDxf(model);
    QVERIFY(dxf.contains(QByteArray("\n10\n1\n20\n2\n30\n3\n40\n0.25\n")));
    QVERIFY(dxf.contains(QByteArray("\n1\nPumpe \\{1\\} \\\\ x^ 2\\PKühlung\n")));
    QCOMPARE(dxf.count("\n3\n" + QByteArray(250, 'a') + "\n"), 2);
    QVERIFY(dxf.contains(QByteArray("\n40\n2\n")));
    const Drawing d = readBack(dxf, "texts.dxf");
    QCOMPARE(d.unknownEntities.value("MTEXT"), 2);
}

void TestDxfWriter::theSameModelIsTheSameFile()
{
    auto write = [] {
        OutModel model;
        addDrawing(model, model.content, readFixture("plant-small.dxf"), 1, {});
        return writeDxf(model);
    };
    QVERIFY(write() == write());
}

QTEST_APPLESS_MAIN(TestDxfWriter)
#include "tst_dxf_writer.moc"
