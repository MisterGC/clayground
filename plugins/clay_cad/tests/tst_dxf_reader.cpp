// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The DXF reader on files written for it (tests/data, made by
// make_fixtures.py): counts, places and colours of what it reads, the unit
// and extents it reports, and the entity types it does not read. Qt Core
// alone - no window, no QML (#663).

#include "dxfreader.h"

#include <QElapsedTimer>
#include <QTest>

#include <cmath>
#include <limits>

using namespace Clayground::Cad;

namespace {

QString data(const char *name)
{
    return QStringLiteral(CLAY_CAD_TEST_DATA "/") + QLatin1String(name);
}

// Absolute position i of a float array relative to the drawing's origin
Vec3 at(const Drawing &d, const std::vector<float> &v, int i)
{
    return {d.origin.x + v[size_t(i) * 3], d.origin.y + v[size_t(i) * 3 + 1],
            d.origin.z + v[size_t(i) * 3 + 2]};
}

bool near(const Vec3 &a, const Vec3 &b, double eps = 1e-4)
{
    return std::abs(a.x - b.x) < eps && std::abs(a.y - b.y) < eps && std::abs(a.z - b.z) < eps;
}

QByteArray str(const Vec3 &v)
{
    return QByteArray::number(v.x, 'f', 6) + ", " + QByteArray::number(v.y, 'f', 6) + ", "
           + QByteArray::number(v.z, 'f', 6);
}

const Layer &layerOf(const Drawing &d, const Shape &s) { return d.layers[size_t(s.layer)]; }

} // namespace

class TstDxfReader : public QObject
{
    Q_OBJECT

    static constexpr double OX = 4500000.0;
    static constexpr double OY = 5300000.0;

private slots:
    void meshes_counts_and_layers();
    void meshes_colours();
    void meshes_shifted_to_centre();
    void mesh_concave_face_is_cut_into_ears();
    void mesh_subdivision_level_is_reported();
    void linework_counts_unit_and_extents();
    void linework_places();
    void linework_colours();
    void arc_follows_the_tolerance();
    void unknown_entities_are_counted_by_name();
    void unitless_file_without_header();
    void aci_colours();
    void broken_input_is_an_error();
    void counts_and_indices_that_do_not_fit_are_malformed_data();
    void counts_and_indices_that_do_not_fit_are_malformed();
    void a_face_of_many_corners_is_cut_as_a_fan();
    void numbers_at_the_limits_read_without_harm();
    void closed_polygon_meshes_wrap_around();
};

void TstDxfReader::meshes_counts_and_layers()
{
    const ReadResult r = readDxfFile(data("meshes.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;

    QCOMPARE(d.unitCode, 4);
    QCOMPARE(d.unitName, QStringLiteral("millimetres"));
    QCOMPARE(d.metersPerUnit, 0.001);

    QCOMPARE(int(d.layers.size()), 4);
    QCOMPARE(d.layers[0].name, QStringLiteral("0"));
    QCOMPARE(d.layers[3].name, QStringLiteral("Hidden"));
    QCOMPARE(d.layers[3].on, false);   // colour -3: switched off, still read
    QCOMPARE(d.layers[1].on, true);

    // MESH cube, MESH pentagon + triangle, MESH at level 2, two 3DFACEs,
    // a polyface and a polygon mesh
    QCOMPARE(int(d.meshes.size()), 7);
    const int triangles[] = {12, 4, 1, 1, 2, 3, 4};
    const char *types[] = {"MESH", "MESH", "MESH", "3DFACE", "3DFACE", "POLYLINE", "POLYLINE"};
    const char *layers[] = {"Body", "Glass", "Body", "Hidden", "0", "Body", "Glass"};
    for (int i = 0; i < 7; ++i) {
        const Mesh &m = d.meshes[size_t(i)];
        QCOMPARE(m.triangleCount(), triangles[i]);
        QCOMPARE(m.entityType, QLatin1String(types[i]));
        QCOMPARE(layerOf(d, m).name, QLatin1String(layers[i]));
        for (quint32 idx : m.indices)
            QVERIFY(int(idx) < m.vertexCount());
    }
    QCOMPARE(d.triangleCount(), 27);
    QCOMPARE(d.meshes[0].vertexCount(), 8);
    QCOMPARE(d.meshes[3].vertexCount(), 3);   // a 3DFACE triangle keeps three corners
    QCOMPARE(d.polylines.size(), size_t(0));
    QVERIFY(d.unknownEntities.isEmpty());
}

void TstDxfReader::meshes_colours()
{
    const ReadResult r = readDxfFile(data("meshes.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;

    QCOMPARE(d.layers[1].color, rgb(255, 0, 0));            // Body: ACI 1
    QCOMPARE(d.layers[2].color, rgb(0x33, 0x66, 0xCC));     // Glass: true colour wins over ACI 5
    QCOMPARE(d.layers[3].color, rgb(0, 255, 0));            // Hidden: ACI -3

    struct Expect { Rgb color; bool fromLayer; };
    const Expect expect[] = {
        {rgb(255, 0, 0), true},           // cube, BYLAYER on Body
        {rgb(0, 255, 0), false},          // pentagon, ACI 3 of its own on Glass
        {rgb(255, 0, 0), true},
        {rgb(0, 255, 0), true},           // 3DFACE on the switched-off layer
        {rgb(0xFF, 0x80, 0x00), false},   // 3DFACE with a true colour
        {rgb(255, 127, 0), false},        // polyface, ACI 30
        {rgb(0x33, 0x66, 0xCC), true},    // polygon mesh, BYLAYER on Glass
    };
    for (int i = 0; i < 7; ++i) {
        QCOMPARE(d.meshes[size_t(i)].color, expect[i].color);
        QCOMPARE(d.meshes[size_t(i)].colorFromLayer, expect[i].fromLayer);
    }
}

void TstDxfReader::meshes_shifted_to_centre()
{
    const ReadResult r = readDxfFile(data("meshes.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;

    QVERIFY(d.hasExtents);
    QVERIFY2(near(d.extentsMin, {OX, OY - 5, 0}, 1e-9), str(d.extentsMin));
    QVERIFY2(near(d.extentsMax, {OX + 84, OY + 10, 10}, 1e-9), str(d.extentsMax));
    QVERIFY2(near(d.origin, {OX + 42, OY + 2.5, 5}, 1e-9), str(d.origin));
    QVERIFY(!d.hasHeaderExtents);

    // Near 4.5e6 a 32-bit float is 0.5 apart: the small triangle's 0.125
    // survives only because positions are relative to the centre
    const Mesh &tri = d.meshes[2];
    QVERIFY2(near(at(d, tri.positions, 1), {OX + 40.125, OY, 0}, 1e-6),
             str(at(d, tri.positions, 1)));
    QVERIFY2(near(at(d, tri.positions, 2), {OX + 40, OY + 0.125, 0}, 1e-6),
             str(at(d, tri.positions, 2)));

    // The cube's corners in the file's order
    const Mesh &cube = d.meshes[0];
    QVERIFY(near(at(d, cube.positions, 0), {OX, OY, 0}));
    QVERIFY(near(at(d, cube.positions, 7), {OX + 10, OY + 10, 10}));

    // Polygon mesh: row after row, three by two
    const Mesh &grid = d.meshes[6];
    QCOMPARE(grid.vertexCount(), 6);
    QVERIFY(near(at(d, grid.positions, 2), {OX + 82, OY, 1}));
}

void TstDxfReader::mesh_concave_face_is_cut_into_ears()
{
    const ReadResult r = readDxfFile(data("meshes.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;
    const Mesh &m = d.meshes[1];

    // The first three triangles are the pentagon with a notch, area 70.
    // A fan from its first corner would turn one triangle over and cover 80.
    double area = 0;
    for (int t = 0; t < 3; ++t) {
        const Vec3 a = at(d, m.positions, int(m.indices[size_t(t) * 3]));
        const Vec3 b = at(d, m.positions, int(m.indices[size_t(t) * 3 + 1]));
        const Vec3 c = at(d, m.positions, int(m.indices[size_t(t) * 3 + 2]));
        const double z = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        QVERIFY2(z > 0, "a triangle of the pentagon is turned over");
        area += z / 2;
    }
    QVERIFY2(std::abs(area - 70.0) < 1e-6, QByteArray::number(area));
}

void TstDxfReader::mesh_subdivision_level_is_reported()
{
    const ReadResult r = readDxfFile(data("meshes.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const QStringList w = r.drawing.warnings;
    QCOMPARE(w, QStringList{QStringLiteral(
                    "MESH entities with a subdivision level above 0, read at level 0: 1")});
}

void TstDxfReader::linework_counts_unit_and_extents()
{
    const ReadResult r = readDxfFile(data("linework.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;

    QCOMPARE(d.unitName, QStringLiteral("metres"));
    QCOMPARE(d.metersPerUnit, 1.0);
    QVERIFY(d.meshes.empty());

    const char *types[] = {"LINE", "LWPOLYLINE", "ARC", "CIRCLE", "CIRCLE",
                           "POLYLINE", "POLYLINE", "LINE"};
    const int points[] = {2, 16, 7, 24, 24, 14, 4, 2};
    const bool closed[] = {false, true, false, true, true, false, true, false};
    QCOMPARE(int(d.polylines.size()), 8);
    for (int i = 0; i < 8; ++i) {
        const Polyline &p = d.polylines[size_t(i)];
        QCOMPARE(p.entityType, QLatin1String(types[i]));
        QCOMPARE(p.pointCount(), points[i]);
        QCOMPARE(p.closed, closed[i]);
        if (p.closed)
            QVERIFY(near(at(d, p.points, 0), at(d, p.points, p.pointCount() - 1), 1e-5));
    }
    QCOMPARE(d.segmentCount(), 1 + 15 + 6 + 23 + 23 + 13 + 3 + 1);

    // Measured from what was read - the paper space line to x = 500 and
    // the texts are not in it - and the header's own extents beside it
    QVERIFY2(near(d.extentsMin, {-6, -1, 0}, 1e-9), str(d.extentsMin));
    QVERIFY2(near(d.extentsMax, {32, 12, 3}, 1e-9), str(d.extentsMax));
    QVERIFY(d.hasHeaderExtents);
    QVERIFY(near(d.headerExtentsMin, {-100, -100, 0}));
    QVERIFY(near(d.headerExtentsMax, {100, 100, 0}));
}

void TstDxfReader::linework_places()
{
    const ReadResult r = readDxfFile(data("linework.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;
    const auto &pl = d.polylines;

    QVERIFY(near(at(d, pl[0].points, 0), {0, 0, 0}));
    QVERIFY(near(at(d, pl[0].points, 1), {10, 0, 0}));

    // LWPOLYLINE: the bulge 1 on its second vertex is a half circle around
    // (4, 2) that reaches x = 6, counter-clockwise
    const Polyline &sq = pl[1];
    QVERIFY(near(at(d, sq.points, 1), {4, 0, 0}));
    bool reaches = false;
    for (int i = 2; i < 13; ++i) {
        const Vec3 p = at(d, sq.points, i);
        QVERIFY2(std::abs(std::hypot(p.x - 4, p.y - 2) - 2) < 1e-5, str(p));
        QVERIFY2(p.x > 4, str(p));
        reaches |= near(p, {6, 2, 0}, 1e-5);
    }
    QVERIFY(reaches);
    QVERIFY(near(at(d, sq.points, 13), {4, 4, 0}));

    // ARC from 0 to 90 degrees around (20, 0)
    const Polyline &arc = pl[2];
    QVERIFY(near(at(d, arc.points, 0), {25, 0, 0}));
    QVERIFY(near(at(d, arc.points, 6), {20, 5, 0}));
    for (int i = 0; i < arc.pointCount(); ++i) {
        const Vec3 p = at(d, arc.points, i);
        QVERIFY(std::abs(std::hypot(p.x - 20, p.y) - 5) < 1e-5);
    }

    // CIRCLE with extrusion (0, 0, -1): centre (5, 5) of its object
    // coordinates lies at (-5, 5) in the world
    const Polyline &mirrored = pl[4];
    for (int i = 0; i < mirrored.pointCount(); ++i) {
        const Vec3 p = at(d, mirrored.points, i);
        QVERIFY2(std::abs(std::hypot(p.x + 5, p.y - 5) - 1) < 1e-5, str(p));
    }
    QVERIFY(near(at(d, mirrored.points, 0), {-6, 5, 0}));

    // 2D POLYLINE at elevation 3: bulge -1 is a clockwise half circle from
    // (0, 10) to (2, 10) over (1, 11)
    const Polyline &p2 = pl[5];
    QVERIFY(near(at(d, p2.points, 0), {0, 10, 3}));
    QVERIFY2(near(at(d, p2.points, 6), {1, 11, 3}, 1e-5), str(at(d, p2.points, 6)));
    QVERIFY(near(at(d, p2.points, 12), {2, 10, 3}));
    QVERIFY(near(at(d, p2.points, 13), {2, 12, 3}));

    // 3D POLYLINE in world coordinates, closed
    const Polyline &p3 = pl[6];
    QVERIFY(near(at(d, p3.points, 2), {1, 1, 2}));
}

void TstDxfReader::linework_colours()
{
    const ReadResult r = readDxfFile(data("linework.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;
    const auto &pl = d.polylines;

    QCOMPARE(pl[0].color, rgb(255, 255, 0));          // BYLAYER on Walls, ACI 2
    QCOMPARE(pl[0].colorFromLayer, true);
    QCOMPARE(pl[1].color, rgb(0x00, 0xA0, 0xFF));     // BYLAYER on Doors, a true colour
    QCOMPARE(pl[1].colorFromLayer, true);
    QCOMPARE(pl[2].color, rgb(255, 0, 0));            // ACI 1 of its own
    QCOMPARE(pl[2].colorFromLayer, false);
    QCOMPARE(pl[3].color, rgb(255, 0, 0));            // BYLAYER on Off, ACI -1
    QCOMPARE(layerOf(d, pl[3]).on, false);
    QCOMPARE(pl[4].color, rgb(0x12, 0x34, 0x56));     // a true colour of its own
    QCOMPARE(pl[7].color, rgb(255, 255, 255));        // BYBLOCK: colour 7
}

void TstDxfReader::arc_follows_the_tolerance()
{
    // No tolerance: 1 % of the radius, so a quarter of r = 5 needs six
    // pieces of 15 degrees, each 0.043 from the curve at most
    const ReadResult loose = readDxfFile(data("linework.dxf"));
    QCOMPARE(loose.drawing.polylines[2].pointCount(), 7);

    // 0.01: pieces of at most 2 acos(1 - 0.01 / 5) = 7.25 degrees, 13 of them
    ReadOptions o;
    o.tolerance = 0.01;
    const ReadResult tight = readDxfFile(data("linework.dxf"), o);
    const Drawing &d = tight.drawing;
    const Polyline &arc = d.polylines[2];
    QCOMPARE(arc.pointCount(), 14);
    for (int i = 0; i + 1 < arc.pointCount(); ++i) {
        const Vec3 a = at(d, arc.points, i), b = at(d, arc.points, i + 1);
        const Vec3 mid{(a.x + b.x) / 2, (a.y + b.y) / 2, 0};
        const double sagitta = 5 - std::hypot(mid.x - 20, mid.y);
        QVERIFY2(sagitta <= 0.01 + 1e-6, QByteArray::number(sagitta));
    }
}

void TstDxfReader::unknown_entities_are_counted_by_name()
{
    const ReadResult r = readDxfFile(data("linework.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;

    QMap<QString, int> expected;
    expected[QStringLiteral("TEXT")] = 2;
    expected[QStringLiteral("INSERT")] = 1;
    QCOMPARE(d.unknownEntities, expected);
    QVERIFY(d.warnings.contains(QStringLiteral("entities in paper space, not read: 1")));
    QVERIFY(d.warnings.contains(
        QStringLiteral("entities coloured BYBLOCK outside a block, given colour 7: 1")));
    QCOMPARE(d.warnings.size(), 2);
}

void TstDxfReader::unitless_file_without_header()
{
    const ReadResult r = readDxfFile(data("unitless.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;

    QCOMPARE(d.unitCode, 0);
    QCOMPARE(d.unitName, QStringLiteral("unitless"));
    QCOMPARE(d.metersPerUnit, 0.0);
    QVERIFY(!d.hasHeaderExtents);

    // A layer the file has no table for is made, in colour 7
    QCOMPARE(int(d.layers.size()), 2);
    QCOMPARE(d.layers[1].name, QStringLiteral("Sketch"));
    QCOMPARE(d.layers[1].color, rgb(255, 255, 255));

    QCOMPARE(int(d.polylines.size()), 1);
    QCOMPARE(d.polylines[0].color, rgb(0, 0, 255));
    QVERIFY(near(d.origin, {2, 3, 0}));
    QVERIFY(near(at(d, d.polylines[0].points, 0), {1, 2, 0}));
    QVERIFY(near(at(d, d.polylines[0].points, 1), {3, 4, 0}));
}

void TstDxfReader::aci_colours()
{
    QCOMPARE(aciColor(1), rgb(255, 0, 0));
    QCOMPARE(aciColor(5), rgb(0, 0, 255));
    QCOMPARE(aciColor(7), rgb(255, 255, 255));
    QCOMPARE(aciColor(8), rgb(128, 128, 128));
    QCOMPARE(aciColor(10), rgb(255, 0, 0));
    QCOMPARE(aciColor(11), rgb(255, 127, 127));
    QCOMPARE(aciColor(30), rgb(255, 127, 0));
    QCOMPARE(aciColor(50), rgb(255, 255, 0));
    QCOMPARE(aciColor(70), rgb(127, 255, 0));
    QCOMPARE(aciColor(130), rgb(0, 255, 255));
    QCOMPARE(aciColor(170), rgb(0, 0, 255));
    QCOMPARE(aciColor(250), rgb(51, 51, 51));
    QCOMPARE(aciColor(255), rgb(255, 255, 255));
}

void TstDxfReader::broken_input_is_an_error()
{
    const ReadResult binary = readDxf(QByteArray("AutoCAD Binary DXF\r\n\x1a\0", 22));
    QVERIFY(!binary.ok);
    QVERIFY2(binary.error.contains(QLatin1String("binary")), qPrintable(binary.error));

    const ReadResult text = readDxf("hello\nworld\n");
    QVERIFY(!text.ok);
    QVERIFY2(text.error.startsWith(QLatin1String("line 1:")), qPrintable(text.error));

    const ReadResult noSection = readDxf("  0\nEOF\n");
    QVERIFY(!noSection.ok);

    QVERIFY(!readDxfFile(data("no-such-file.dxf")).ok);

    // A file cut off anywhere reads without a crash, as far as it goes
    QFile f(data("meshes.dxf"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray whole = f.readAll();
    for (qsizetype cut = 0; cut < whole.size(); cut += 97)
        readDxf(whole.left(cut));
}

namespace {

QByteArray entities(const QByteArray &body)
{
    return "  0\nSECTION\n  2\nENTITIES\n" + body + "  0\nENDSEC\n  0\nEOF\n";
}

QByteArray vertex(double x, double y, int flags)
{
    return "  0\nVERTEX\n  8\n0\n 10\n" + QByteArray::number(x) + "\n 20\n"
           + QByteArray::number(y) + "\n 30\n0\n 70\n" + QByteArray::number(flags) + "\n";
}

} // namespace

void TstDxfReader::counts_and_indices_that_do_not_fit_are_malformed_data()
{
    QTest::addColumn<QByteArray>("content");

    // A polygon mesh of 65536 by 65537 points with 65536 points: the
    // product of the two counts is past the range of int
    QByteArray grid = "  0\nPOLYLINE\n  8\n0\n 66\n1\n 70\n16\n 71\n65536\n 72\n65537\n";
    grid.reserve(65536 * 40);
    for (int i = 0; i < 65536; ++i)
        grid += vertex(i % 256, i / 256, 64);
    grid += "  0\nSEQEND\n";
    QTest::newRow("polygon mesh counts past int") << entities(grid);

    // A polyface whose face names point -2147483648
    QByteArray face = "  0\nPOLYLINE\n  8\n0\n 66\n1\n 70\n64\n"
                      + vertex(0, 0, 192) + vertex(1, 0, 192) + vertex(1, 1, 192)
                      + vertex(0, 1, 192)
                      + "  0\nVERTEX\n  8\n0\n 70\n128\n 71\n-2147483648\n 72\n2\n 73\n3\n"
                      + "  0\nSEQEND\n";
    QTest::newRow("polyface index of the lowest int") << entities(face);

    // A MESH that announces two billion points and a face list as long
    QByteArray mesh = "  0\nMESH\n  8\n0\n100\nAcDbSubDMesh\n 71\n2\n 72\n0\n 91\n0\n"
                      " 92\n2000000000\n 10\n0\n 20\n0\n 30\n0\n"
                      " 93\n2000000000\n 90\n3\n 90\n0\n 90\n0\n 90\n0\n";
    QTest::newRow("MESH counts of two billion") << entities(mesh);

    // An ARC whose two angles are so far apart that their difference
    // overflows: the sweep is NaN
    QTest::newRow("ARC sweep that overflows")
        << entities("  0\nARC\n  8\n0\n 10\n0\n 20\n0\n 30\n0\n 40\n1\n"
                    " 50\n1e308\n 51\n-1e308\n");
}

void TstDxfReader::counts_and_indices_that_do_not_fit_are_malformed()
{
    QFETCH(QByteArray, content);
    const ReadResult r = readDxf(content);
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(r.drawing.meshes.empty());
    QVERIFY(r.drawing.polylines.empty());
    QCOMPARE(r.drawing.warnings,
             QStringList{QStringLiteral("malformed entities or faces, not read: 1")});
}

void TstDxfReader::numbers_at_the_limits_read_without_harm()
{
    // A colour number of the lowest int, on an entity and on a layer: its
    // absolute value does not fit in int. Read as white, the layer off.
    const QByteArray content =
        "  0\nSECTION\n  2\nTABLES\n  0\nTABLE\n  2\nLAYER\n"
        "  0\nLAYER\n  2\nLow\n 70\n0\n 62\n-2147483648\n  0\nENDTAB\n  0\nENDSEC\n"
        "  0\nSECTION\n  2\nENTITIES\n"
        "  0\nLINE\n  8\nLow\n 62\n-2147483648\n 10\n0\n 20\n0\n 30\n0\n"
        " 11\n1\n 21\n0\n 31\n0\n"
        "  0\nLINE\n  8\nLow\n 10\n0\n 20\n1\n 30\n0\n 11\n1\n 21\n1\n 31\n0\n"
        // A bulge between two points at the limit of a double: its centre
        // overflows, so the piece is drawn straight
        "  0\nLWPOLYLINE\n  8\n0\n 90\n2\n 70\n0\n 10\n-1.7e308\n 20\n0\n 42\n1\n"
        " 10\n1.7e308\n 20\n0\n"
        "  0\nENDSEC\n  0\nEOF\n";
    const ReadResult r = readDxf(content);
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;
    QVERIFY(d.warnings.isEmpty());
    QCOMPARE(int(d.polylines.size()), 3);
    const int low = d.layerIndex(QStringLiteral("Low"));
    QVERIFY(low > 0);
    QCOMPARE(d.layers[size_t(low)].on, false);
    QCOMPARE(d.layers[size_t(low)].color, rgb(255, 255, 255));
    QCOMPARE(d.polylines[0].color, rgb(255, 255, 255));
    QCOMPARE(d.polylines[0].colorFromLayer, false);
    QCOMPARE(d.polylines[1].color, rgb(255, 255, 255));
    QCOMPARE(d.polylines[1].colorFromLayer, true);
    QCOMPARE(d.polylines[2].pointCount(), 2);
    QVERIFY(std::isfinite(d.origin.x));
    QCOMPARE(aciColor(std::numeric_limits<int>::min()), rgb(255, 255, 255));
}

void TstDxfReader::a_face_of_many_corners_is_cut_as_a_fan()
{
    // One MESH face with 100000 corners on a circle. Cut into ears it took
    // 5.7 s although it is convex, and a concave face costs up to the cube
    // of its corners; cut as a fan it takes a moment, and the file says so.
    const int n = 100000;
    QByteArray mesh = "  0\nMESH\n  8\n0\n100\nAcDbSubDMesh\n 71\n2\n 72\n0\n 91\n0\n 92\n"
                      + QByteArray::number(n) + "\n";
    mesh.reserve(n * 60);
    for (int i = 0; i < n; ++i) {
        const double a = 2.0 * 3.14159265358979323846 * i / n;
        mesh += " 10\n" + QByteArray::number(100.0 * std::cos(a), 'f', 6) + "\n 20\n"
                + QByteArray::number(100.0 * std::sin(a), 'f', 6) + "\n 30\n0\n";
    }
    mesh += " 93\n" + QByteArray::number(n + 1) + "\n 90\n" + QByteArray::number(n) + "\n";
    for (int i = 0; i < n; ++i)
        mesh += " 90\n" + QByteArray::number(i) + "\n";
    mesh += " 94\n0\n 95\n0\n";

    QElapsedTimer timer;
    timer.start();
    const ReadResult r = readDxf(entities(mesh));
    const qint64 ms = timer.elapsed();
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY2(ms < 1000, QByteArray::number(ms) + " ms");
    QCOMPARE(int(r.drawing.meshes.size()), 1);
    QCOMPARE(r.drawing.meshes[0].triangleCount(), n - 2);
    QCOMPARE(r.drawing.warnings,
             QStringList{QStringLiteral(
                 "faces with more than 64 corners, cut as a fan from their first corner: 1")});
}

void TstDxfReader::closed_polygon_meshes_wrap_around()
{
    const ReadResult r = readDxfFile(data("closed-meshes.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    const Drawing &d = r.drawing;
    QVERIFY(d.warnings.isEmpty());
    QCOMPARE(int(d.meshes.size()), 2);

    auto area = [&](const Mesh &m) {
        double sum = 0;
        for (int t = 0; t < m.triangleCount(); ++t) {
            const Vec3 a = at(d, m.positions, int(m.indices[size_t(t) * 3]));
            const Vec3 b = at(d, m.positions, int(m.indices[size_t(t) * 3 + 1]));
            const Vec3 c = at(d, m.positions, int(m.indices[size_t(t) * 3 + 2]));
            const Vec3 u{b.x - a.x, b.y - a.y, b.z - a.z}, v{c.x - a.x, c.y - a.y, c.z - a.z};
            sum += std::sqrt(std::pow(u.y * v.z - u.z * v.y, 2) + std::pow(u.z * v.x - u.x * v.z, 2)
                             + std::pow(u.x * v.y - u.y * v.x, 2)) / 2;
        }
        return sum;
    };
    auto joins = [](const Mesh &m, quint32 p, quint32 q) {
        for (int t = 0; t < m.triangleCount(); ++t) {
            bool hasP = false, hasQ = false;
            for (int k = 0; k < 3; ++k) {
                hasP |= m.indices[size_t(t) * 3 + k] == p;
                hasQ |= m.indices[size_t(t) * 3 + k] == q;
            }
            if (hasP && hasQ)
                return true;
        }
        return false;
    };

    // The tube, closed in N only: one row of four sides, the fourth from
    // the last column back to the first. Without the wrap it has three
    // sides, 18 square units instead of 24.
    const Mesh &tube = d.meshes[0];
    QCOMPARE(tube.vertexCount(), 8);
    QCOMPARE(tube.triangleCount(), 8);
    QVERIFY2(std::abs(area(tube) - 24.0) < 1e-6, QByteArray::number(area(tube)));
    QVERIFY(joins(tube, 3, 0));
    QVERIFY(joins(tube, 7, 4));
    QVERIFY(!joins(tube, 0, 6));   // not closed in M: no face from row 1 back to row 0's far side

    // The torus, closed in M and N: three by three quads, with faces from
    // the last ring back to the first and from each ring's last point back
    // to its first
    const Mesh &torus = d.meshes[1];
    QCOMPARE(torus.vertexCount(), 9);
    QCOMPARE(torus.triangleCount(), 18);
    for (quint32 idx : torus.indices)
        QVERIFY(int(idx) < torus.vertexCount());
    QVERIFY(joins(torus, 6, 0));   // ring 2 to ring 0
    QVERIFY(joins(torus, 2, 0));   // in ring 0, point 2 to point 0
    // The quad that wraps both ways, points 8, 6, 0 and 2: two triangles
    // lie wholly in it, whichever diagonal cuts it
    int inCorner = 0;
    for (int t = 0; t < torus.triangleCount(); ++t) {
        bool all = true;
        for (int k = 0; k < 3; ++k) {
            const quint32 i = torus.indices[size_t(t) * 3 + k];
            all &= i == 8 || i == 6 || i == 0 || i == 2;
        }
        inCorner += all ? 1 : 0;
    }
    QCOMPARE(inCorner, 2);
}

QTEST_GUILESS_MAIN(TstDxfReader)
#include "tst_dxf_reader.moc"
