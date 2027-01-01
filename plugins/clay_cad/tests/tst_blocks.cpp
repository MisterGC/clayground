// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Blocks from tests/data/blocks.dxf, made by make_blocks.py (#855): where
// each stands, what it takes from its place, what its parts are called, and
// what becomes of one that cannot be placed. Then files that are damaged, ask
// for too much or are ended halfway. Qt Core alone - no window, no QML.
//
// The places are those ezdxf 1.4.5 computes for the same file.

#include "body.h"
#include "dxfreader.h"

#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QSet>
#include <QTest>

#include <array>
#include <cmath>

using namespace Clayground::Cad;

namespace {

QString data(const char *name)
{
    return QStringLiteral(CLAY_CAD_TEST_DATA "/") + QLatin1String(name);
}

using Row = std::vector<double>;

// The corners of what stands on a layer, shape after shape, in file
// coordinates
std::vector<Row> shapesOn(const Drawing &d, const char *layer, bool meshes)
{
    std::vector<Row> out;
    const int l = d.layerIndex(QString::fromLatin1(layer));
    for (const Placed &p : d.placed) {
        if (p.layer != l || (p.mesh >= 0) != meshes)
            continue;
        Row row;
        auto put = [&](const std::vector<float> &v, size_t i) {
            const Vec3 at = d.place(p).map({v[i * 3], v[i * 3 + 1], v[i * 3 + 2]});
            row.insert(row.end(), {at.x + d.origin.x, at.y + d.origin.y, at.z + d.origin.z});
        };
        if (meshes) {
            const Mesh &m = d.meshes[size_t(p.mesh)];
            for (quint32 i : m.indices)
                put(m.positions, i);
        } else {
            const Polyline &pl = d.polylines[size_t(p.polyline)];
            for (int i = 0; i < pl.pointCount(); ++i)
                put(pl.points, size_t(i));
        }
        out.push_back(row);
    }
    return out;
}

bool same(const Row &a, const Row &b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::abs(a[i] - b[i]) > 1e-4)
            return false;
    return true;
}

// The same triangle, whichever corner it begins with; not one that runs the
// other way round
bool sameTriangle(const Row &a, const Row &b)
{
    for (size_t turn = 0; turn < 9; turn += 3) {
        Row t;
        for (size_t i = 0; i < 9; ++i)
            t.push_back(a[(i + turn) % 9]);
        if (same(t, b))
            return true;
    }
    return false;
}

QByteArray shown(const std::vector<Row> &rows)
{
    QByteArray out;
    for (const Row &r : rows) {
        for (double v : r)
            out += QByteArray::number(v) + ' ';
        out += '\n';
    }
    return out;
}

std::vector<const Part *> partsOn(const Drawing &d, const char *layer)
{
    std::vector<const Part *> out;
    for (const Part &p : d.parts)
        if (p.layer == d.layerIndex(QString::fromLatin1(layer)) && p.parent < 0)
            out.push_back(&p);
    return out;
}

QByteArray pairs(std::initializer_list<std::pair<int, QByteArray>> list)
{
    QByteArray out;
    for (const auto &[code, value] : list)
        out += QByteArray::number(code) + '\n' + value + '\n';
    return out;
}

} // namespace

class TstBlocks : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void stand_where_they_are_placed_data();
    void stand_where_they_are_placed();
    void lines_come_along();
    void no_placement_mirrors();
    void a_shape_is_kept_once();
    void colours_from_the_place();
    void a_frozen_layer_hides_what_is_placed_on_it();
    void names_and_attributes();
    void parts_know_what_they_lie_in();
    void what_cannot_be_placed_costs_that_part();
    void what_is_not_read_is_counted_once();
    void a_point_is_counted_and_not_missed();
    void a_face_that_is_not_read_says_why();
    void a_broken_body_costs_that_body();
    void a_damaged_shape_marks_its_part();
    void bodies_without_their_shape();
    void far_from_zero_keeps_small_details();
    void limits_end_with_a_message_data();
    void limits_end_with_a_message();
    void what_just_fits_is_read();
    void places_of_a_block_share_what_it_lacks();
    void a_body_of_too_many_values_is_not_read();
    void damaged_files_do_no_harm();
    void damaged_bodies_do_no_harm();
    void reading_can_be_ended();

private:
    Drawing d_;
};

void TstBlocks::initTestCase()
{
    ReadResult r = readDxfFile(data("blocks.dxf"));
    QVERIFY2(r.ok, qPrintable(r.error));
    d_ = std::move(r.drawing);
}

void TstBlocks::stand_where_they_are_placed_data()
{
    QTest::addColumn<QList<QList<double>>>("triangles");
    QTest::newRow("Plain") << QList<QList<double>>{{8, 20, 30, 10, 20, 30, 8, 21, 30}};
    QTest::newRow("Turned") << QList<QList<double>>{{0, -4, 0, 0, 0, 0, -3, -4, 0}};
    // Mirrored, the corners run the other way, so it still looks up
    QTest::newRow("Mirrored") << QList<QList<double>>{{2, 0, 0, 2, 1, 0, 0, 0, 0}};
    QTest::newRow("From below") << QList<QList<double>>{{7, 0, 0, 5, 0, 0, 7, 1, 0}};
    QTest::newRow("Rows") << QList<QList<double>>{
        {100, -2, 0, 100, 0, 0, 99, -2, 0},   {100, 8, 0, 100, 10, 0, 99, 8, 0},
        {100, 18, 0, 100, 20, 0, 99, 18, 0},  {80, -2, 0, 80, 0, 0, 79, -2, 0},
        {80, 8, 0, 80, 10, 0, 79, 8, 0},      {80, 18, 0, 80, 20, 0, 79, 18, 0}};
    QTest::newRow("Nested") << QList<QList<double>>{{46, 0, 0, 50, 0, 0, 46, 2, 0}};
    // The second of the pair is placed on a layer of its own, upside down
    QTest::newRow("Red") << QList<QList<double>>{{54, 20, 0, 54, 18, 0, 50, 20, 0}};
}

void TstBlocks::stand_where_they_are_placed()
{
    QFETCH(QList<QList<double>>, triangles);
    const auto are = shapesOn(d_, QTest::currentDataTag(), true);
    QCOMPARE(qsizetype(are.size()), triangles.size());
    for (qsizetype i = 0; i < triangles.size(); ++i)
        QVERIFY2(sameTriangle(are[size_t(i)], Row(triangles[i].begin(), triangles[i].end())),
                 shown(are));
}

void TstBlocks::lines_come_along()
{
    // The pole of every flag, on the layer it is drawn on
    const std::vector<Row> expected = {
        {10, 20, 30, 10, 20, 35}, {0, 0, 0, 0, 0, 20},      {0, 0, 0, 0, 0, 5},
        {5, 0, 0, 5, 0, -5},      {100, 0, 0, 100, 0, 5},   {100, 10, 0, 100, 10, 5},
        {100, 20, 0, 100, 20, 5}, {80, 0, 0, 80, 0, 5},     {80, 10, 0, 80, 10, 5},
        {80, 20, 0, 80, 20, 5},   {50, 0, 0, 50, 0, 10},    {50, 20, 0, 50, 20, -10}};
    const auto are = shapesOn(d_, "Green", false);
    QCOMPARE(are.size(), expected.size());
    for (size_t i = 0; i < are.size(); ++i)
        QVERIFY2(same(are[i], expected[i]), shown(are));
}

void TstBlocks::no_placement_mirrors()
{
    for (const Part &p : d_.parts)
        if (p.complete())
            QVERIFY2(p.place.determinant() > 0, qPrintable(p.name));
}

void TstBlocks::a_shape_is_kept_once()
{
    // The flag shows in twelve places and is kept twice: as it is and
    // mirrored
    int drawn = 0;
    QSet<int> meshes;
    for (const Placed &p : d_.placed) {
        if (p.part < 0 || p.mesh < 0
            || d_.parts[size_t(p.part)].name.compare(QLatin1String("flag"),
                                                     Qt::CaseInsensitive) != 0)
            continue;
        ++drawn;
        meshes.insert(p.mesh);
    }
    QCOMPARE(drawn, 12);
    QCOMPARE(meshes.size(), 2);
}

void TstBlocks::colours_from_the_place()
{
    auto coloursOf = [this](const char *name, const char *outer) {
        QList<Rgb> out;
        for (const Placed &p : d_.placed) {
            if (p.part < 0 || p.mesh < 0)
                continue;
            const Part &part = d_.parts[size_t(p.part)];
            const QString in = part.parent < 0 ? QString() : d_.parts[size_t(part.parent)].name;
            if (part.name == QLatin1String(name) && in == QLatin1String(outer)
                && d_.layers[size_t(part.layer)].name == QLatin1String("By block"))
                out << p.color;
        }
        return out;
    };
    const Rgb yellow = aciColor(2), blue = aciColor(5), own = rgb(0x10, 0x20, 0x30);
    // By block, by layer on layer 0, by a layer of its own, its own
    QCOMPARE(coloursOf("Marks", ""), (QList<Rgb>{aciColor(6), yellow, blue, own}));
    // Through a block in between that takes it by block itself
    QCOMPARE(coloursOf("Marks", "Inner"), (QList<Rgb>{rgb(0xAB, 0xCD, 0xEF), yellow, blue, own}));
}

void TstBlocks::a_frozen_layer_hides_what_is_placed_on_it()
{
    // All four, the one drawn on Blue as well
    QCOMPARE(shapesOn(d_, "Frozen", true).size(), size_t(4));
    QCOMPARE(shapesOn(d_, "Blue", true).size(), size_t(2));
}

void TstBlocks::names_and_attributes()
{
    const auto valves = partsOn(d_, "Valves");
    QCOMPARE(valves.size(), size_t(2));
    QCOMPARE(valves[0]->name, QStringLiteral("Valve"));
    QCOMPARE(valves[0]->entityType, QStringLiteral("INSERT"));
    using Attributes = QList<QPair<QString, QString>>;
    QCOMPARE(valves[0]->attributes, (Attributes{{"TAG", "V-1"}, {"SIZE", "DN 50"}}));
    // A copy made for one place goes by the name of the original
    QCOMPARE(valves[1]->name, QStringLiteral("Valve"));
    QCOMPARE(valves[1]->attributes, (Attributes{{"TAG", QStringLiteral("V-2 \u00D8 80")}}));
    QCOMPARE(valves[1]->position.y, 5.0);
    QCOMPARE(valves[1]->extentsMax.x, 3.0);
    // What is asked for is no shape that is missing
    QVERIFY(valves[0]->complete());
    QVERIFY(!valves[0]->handle.isEmpty());
}

void TstBlocks::parts_know_what_they_lie_in()
{
    const auto nested = partsOn(d_, "Nested");
    QCOMPARE(nested.size(), size_t(1));
    const int pair = int(nested[0] - d_.parts.data());
    QList<int> inside;
    for (size_t i = 0; i < d_.parts.size(); ++i)
        if (d_.parts[i].parent == pair)
            inside << int(i);
    QCOMPARE(inside.size(), 2);
    QVERIFY(inside[0] > pair);
    // The box of a part holds the parts in it
    QCOMPARE(nested[0]->extentsMin.x, 46.0);
    QCOMPARE(nested[0]->extentsMax.x, 54.0);
    QCOMPARE(nested[0]->extentsMax.y, 20.0);
    QCOMPARE(d_.parts[size_t(inside[1])].position.y, 20.0);
}

void TstBlocks::what_cannot_be_placed_costs_that_part()
{
    const auto broken = partsOn(d_, "Broken");
    QCOMPARE(broken.size(), size_t(4));
    // The chicken shows, and so does the egg in it; the chicken in that does
    // not
    QCOMPARE(shapesOn(d_, "Broken", false).size(), size_t(1));
    QVERIFY(broken[0]->complete());
    int chickens = 0;
    for (const Part &p : d_.parts)
        if (p.name == QLatin1String("Chicken") && !p.complete()) {
            ++chickens;
            QCOMPARE(p.missing.firstKey(), QStringLiteral("blocks that contain themselves"));
            QCOMPARE(d_.parts[size_t(p.parent)].name, QStringLiteral("Egg"));
        }
    QCOMPARE(chickens, 1);
    QCOMPARE(broken[1]->missing.firstKey(), QStringLiteral("content in another file"));
    QCOMPARE(broken[2]->missing.firstKey(), QStringLiteral("blocks the file does not hold"));
    QCOMPARE(broken[3]->missing.firstKey(), QStringLiteral("blocks with a size of 0"));
    QCOMPARE(d_.unknownEntities.value(QStringLiteral("INSERT")), 1);
    const QString all = d_.warnings.join(QLatin1Char('\n'));
    for (const char *what : {"another file, not read: 1", "contain themselves, not read inside "
                             "themselves: 1", "size of 0 in one direction, not read: 1"})
        QVERIFY2(all.contains(QLatin1String(what)), qPrintable(all));
}

void TstBlocks::what_is_not_read_is_counted_once()
{
    // The note is placed twice and written once; the block nobody places is
    // not looked at
    QCOMPARE(d_.unknownEntities.value(QStringLiteral("TEXT")), 1);
    const auto notes = partsOn(d_, "Notes");
    QCOMPARE(notes.size(), size_t(3));
    for (int i : {0, 1})
        QCOMPARE(notes[size_t(i)]->missing, (QMap<QString, int>{{QStringLiteral("TEXT"), 1}}));
}

void TstBlocks::a_point_is_counted_and_not_missed()
{
    QCOMPARE(d_.unknownEntities.value(QStringLiteral("POINT")), 1);
    const Part *spot = partsOn(d_, "Notes").at(2);
    QCOMPARE(spot->name, QStringLiteral("Spot"));
    QVERIFY(spot->complete());
}

void TstBlocks::a_broken_body_costs_that_body()
{
    const auto bodies = partsOn(d_, "Bodies");
    QCOMPARE(bodies.size(), size_t(3));
    // Bodies by themselves come before the blocks. The first is whole.
    QCOMPARE(bodies[0]->name, QStringLiteral("3DSOLID"));
    QVERIFY(bodies[0]->complete());
    QCOMPARE(bodies[0]->color, rgb(0x44, 0x55, 0x66));
    QVERIFY(!bodies[1]->complete());
    QVERIFY(!bodies[1]->hasExtents);
    QCOMPARE(d_.unknownEntities.value(QStringLiteral("3DSOLID")), 1);
    // The crate shows with its box and the five faces that are flat
    QCOMPARE(bodies[2]->name, QStringLiteral("Crate"));
    QCOMPARE(bodies[2]->missing, (QMap<QString, int>{{QStringLiteral("freeform faces"), 1}}));
    int triangles = 0;
    for (const Placed &p : d_.placed)
        if (p.mesh >= 0 && p.part == int(bodies[2] - d_.parts.data()))
            triangles += d_.meshes[size_t(p.mesh)].triangleCount();
    QCOMPARE(triangles, 12 + 10);
}

void TstBlocks::a_damaged_shape_marks_its_part()
{
    const QByteArray face = pairs({{0, "3DFACE"}, {8, "0"}, {11, "1"}, {22, "1"}, {23, "1"}});
    // Three corners, and a face that names a fourth
    const QByteArray mesh = pairs({{0, "MESH"}, {5, "B7"}, {8, "0"}, {91, "0"}, {92, "3"},
        {10, "0"}, {20, "0"}, {30, "0"}, {10, "1"}, {20, "0"}, {30, "0"}, {10, "0"}, {20, "1"},
        {30, "0"}, {93, "4"}, {90, "3"}, {90, "0"}, {90, "1"}, {90, "3"}});
    const QByteArray polyline = pairs({{0, "LWPOLYLINE"}, {8, "0"}, {10, "1"}, {20, "1"}});
    const QByteArray circle = pairs({{0, "CIRCLE"}, {8, "0"}, {40, "-1"}});
    const QByteArray polyface = pairs({{0, "POLYLINE"}, {5, "B8"}, {8, "0"}, {70, "64"},
        {0, "VERTEX"}, {70, "192"}, {0, "VERTEX"}, {70, "128"}, {71, "1"}, {72, "2"}, {73, "3"},
        {0, "SEQEND"}});
    const std::pair<QString, QByteArray> damaged[] = {
        {QStringLiteral("damaged MESH"), mesh}, {QStringLiteral("damaged LWPOLYLINE"), polyline},
        {QStringLiteral("damaged CIRCLE"), circle}, {QStringLiteral("damaged POLYLINE"), polyface}};
    QByteArray blocks = pairs({{0, "SECTION"}, {2, "BLOCKS"}});
    QByteArray entities = pairs({{0, "SECTION"}, {2, "ENTITIES"}});
    QByteArray all;
    int n = 0;
    auto add = [&](const QByteArray &content) {
        const QByteArray name = "B" + QByteArray::number(n++);
        blocks += pairs({{0, "BLOCK"}, {2, name}}) + face + content + pairs({{0, "ENDBLK"}});
        entities += pairs({{0, "INSERT"}, {2, name}, {8, "0"}});
    };
    for (const auto &[what, content] : damaged) {
        add(content);
        all += content;
    }
    add(all);
    const QByteArray end = pairs({{0, "ENDSEC"}});
    const ReadResult r = readDxf(blocks + end + entities + mesh + polyface + circle + end
                                 + pairs({{0, "EOF"}}));
    QVERIFY(r.ok);
    const Drawing &d = r.drawing;
    // The two meshes by themselves are parts as a solid body is; the circle
    // belongs to none
    QCOMPARE(d.parts.size(), size_t(7));
    QMap<QString, int> lacks;
    QStringList alone;
    int placed = 0;
    for (const Part &p : d.parts) {
        QVERIFY2(!p.complete(), qPrintable(p.name));
        if (p.entityType != QLatin1String("INSERT")) {
            alone << p.name + QLatin1Char(' ') + p.handle + QLatin1Char(' ') + p.missing.firstKey();
            QVERIFY(!p.hasExtents);
            continue;
        }
        QCOMPARE(p.extentsMax.x, 1.0);
        if (placed < 4)
            QCOMPARE(p.missing, (QMap<QString, int>{{damaged[placed].first, 1}}));
        else
            lacks = p.missing;
        ++placed;
    }
    QCOMPARE(alone, (QStringList{QStringLiteral("MESH B7 damaged MESH"),
                                 QStringLiteral("POLYLINE B8 damaged POLYLINE")}));
    QCOMPARE(lacks.size(), 4);
    // The good face of every block shows
    QCOMPARE(d.triangleCount(), 5);
    QVERIFY(d.warnings.join(QLatin1Char(' ')).contains(
        QLatin1String("malformed entities or faces, not read: 11")));
}

QStringList faceNotes;

void TstBlocks::a_face_that_is_not_read_says_why()
{
    faceNotes.clear();
    QLoggingCategory::setFilterRules(QStringLiteral("clay.cad.faces.debug=true"));
    const auto before = qInstallMessageHandler(
        [](QtMsgType, const QMessageLogContext &, const QString &text) { faceNotes << text; });
    const ReadResult r = readDxfFile(data("blocks.dxf"));
    qInstallMessageHandler(before);
    QLoggingCategory::setFilterRules(QString());
    QVERIFY(r.ok);
    QCOMPARE(faceNotes, QStringList{QStringLiteral(
        "freeform faces: spline-surface, 1 outlines, 4 edges - not a kind that is read")});
}

void TstBlocks::bodies_without_their_shape()
{
    const QByteArray head = pairs({{0, "SECTION"}, {2, "ENTITIES"}});
    const QByteArray solid = pairs({{0, "3DSOLID"}, {5, "A1"}, {8, "0"},
                                    {100, "AcDbModelerGeometry"}});
    const QByteArray end = pairs({{0, "ENDSEC"}, {0, "EOF"}});
    // As a converter writes one that loses it
    ReadResult r = readDxf(head + solid + solid + end);
    QVERIFY(r.ok);
    QCOMPARE(r.drawing.bodiesWithoutShape, 2);
    QCOMPARE(r.drawing.unknownEntities.value(QStringLiteral("3DSOLID")), 2);
    QCOMPARE(r.drawing.parts.size(), size_t(2));
    QVERIFY(!r.drawing.parts[0].complete());
    // As a CAD program wrote them before 2013
    r = readDxf(head + solid + pairs({{70, "1"}, {1, "ongoing text"}}) + end);
    QVERIFY(r.ok);
    QCOMPARE(r.drawing.bodiesWithoutShape, 0);
    QVERIFY(r.drawing.warnings.join(QLatin1Char(' ')).contains(QLatin1String("2013")));
}

void TstBlocks::far_from_zero_keeps_small_details()
{
    // Drawn in survey coordinates and placed at zero, as many files are: an
    // eighth of a unit would be lost in a 32-bit number there
    const QByteArray dxf = pairs({
        {0, "SECTION"}, {2, "BLOCKS"}, {0, "BLOCK"}, {2, "Site"}, {10, "0"}, {20, "0"},
        {0, "LINE"}, {8, "0"}, {10, "4500000"}, {20, "5300000"}, {11, "4500000.125"},
        {21, "5300000"}, {0, "ENDBLK"}, {0, "ENDSEC"}, {0, "SECTION"}, {2, "ENTITIES"},
        {0, "INSERT"}, {2, "Site"}, {8, "0"}, {10, "0"}, {20, "0"}, {0, "ENDSEC"}, {0, "EOF"}});
    const ReadResult r = readDxf(dxf);
    QVERIFY(r.ok);
    const Drawing &d = r.drawing;
    const Polyline &pl = d.polylines.at(0);
    const Affine &at = d.place(d.placed.at(0));
    const Vec3 a = at.map({pl.points[0], pl.points[1], pl.points[2]});
    const Vec3 b = at.map({pl.points[3], pl.points[4], pl.points[5]});
    QCOMPARE(b.x - a.x, 0.125);
    QCOMPARE(d.extentsMax.x, 4500000.125);
}

// Blocks that each place the one before them ten times
QByteArray tenfold(int depth)
{
    QByteArray out = pairs({{0, "SECTION"}, {2, "BLOCKS"}, {0, "BLOCK"}, {2, "B0"},
                            {0, "3DFACE"}, {8, "0"}, {11, "1"}, {22, "1"}, {23, "1"},
                            {0, "ENDBLK"}});
    for (int i = 1; i <= depth; ++i)
        out += pairs({{0, "BLOCK"}, {2, "B" + QByteArray::number(i)}, {0, "INSERT"},
                      {2, "B" + QByteArray::number(i - 1)}, {8, "0"}, {70, "10"}, {44, "1"},
                      {0, "ENDBLK"}});
    return out + pairs({{0, "ENDSEC"}, {0, "SECTION"}, {2, "ENTITIES"}, {0, "INSERT"},
                        {2, "B" + QByteArray::number(depth)}, {8, "0"}, {0, "ENDSEC"},
                        {0, "EOF"}});
}

// A block with this content, placed in a hundred columns and as many rows
QByteArray inRows(const QByteArray &content, int rows)
{
    return pairs({{0, "SECTION"}, {2, "BLOCKS"}, {0, "BLOCK"}, {2, "B"}}) + content
           + pairs({{0, "ENDBLK"}, {0, "ENDSEC"}, {0, "SECTION"}, {2, "ENTITIES"}, {0, "INSERT"},
                    {2, "B"}, {8, "0"}, {70, "100"}, {71, QByteArray::number(rows)}, {44, "1"},
                    {45, "1"}, {0, "ENDSEC"}, {0, "EOF"}});
}

QByteArray lines(int count)
{
    return pairs({{0, "LINE"}, {8, "0"}, {11, "1"}}).repeated(count);
}

// Many points, of which three are used
QByteArray sparseMesh(int points)
{
    return pairs({{0, "MESH"}, {8, "0"}, {91, "0"}, {92, QByteArray::number(points)}})
           + pairs({{10, "1"}, {20, "2"}, {30, "3"}}).repeated(points)
           + pairs({{93, "4"}, {90, "3"}, {90, "0"}, {90, "1"}, {90, "2"}});
}

void TstBlocks::limits_end_with_a_message_data()
{
    QTest::addColumn<QByteArray>("dxf");
    QTest::addColumn<ReadOptions>("options");
    QTest::addColumn<QString>("says");
    ReadOptions usual;
    QTest::newRow("a thousand million million parts") << tenfold(15) << usual
                                                      << QStringLiteral("more than 1000000 parts");
    QTest::newRow("deeper than anyone draws") << tenfold(70) << usual
                                              << QStringLiteral("more than 64 deep");
    ReadOptions few = usual;
    few.maxTriangles = 500;
    QTest::newRow("too many triangles") << tenfold(3) << few
                                        << QStringLiteral("more than 500 triangles");
    QTest::newRow("rows without end")
        << tenfold(0).replace("INSERT\n", "INSERT\n70\n2000000000\n71\n2000000000\n") << usual
        << QStringLiteral("more than 1000000 parts");
    const QString points = QStringLiteral("more than 20000000 corners and points of lines");
    QTest::newRow("many lines in rows") << inRows(lines(2000), 200) << usual << points;
    QTest::newRow("many lines in rows without end")
        << inRows(lines(2000), 2000000000) << usual << QStringLiteral("more than 1000000 parts");
    QTest::newRow("a mesh of many points in rows")
        << inRows(sparseMesh(5000), 100) << usual << points;
    QTest::newRow("many lines, block in block")
        << tenfold(5).replace("ENDBLK\n0\nBLOCK\n2\nB1\n",
                              lines(2000).mid(2) + "0\nENDBLK\n0\nBLOCK\n2\nB1\n")
        << usual << points;
    // What one entity is broken into, outside any block
    ReadOptions fine = usual;
    fine.tolerance = 1e-6;
    fine.maxPoints = 1000000;
    QTest::newRow("huge circles finely drawn")
        << pairs({{0, "SECTION"}, {2, "ENTITIES"}})
               + pairs({{0, "CIRCLE"}, {8, "0"}, {40, "1000000"}}).repeated(1000)
               + pairs({{0, "ENDSEC"}, {0, "EOF"}})
        << fine << QStringLiteral("more than 1000000 corners");
    QTest::newRow("one polyline of huge arcs finely drawn")
        << pairs({{0, "SECTION"}, {2, "ENTITIES"}, {0, "LWPOLYLINE"}, {8, "0"}})
               + pairs({{10, "0"}, {20, "0"}, {42, "1"}, {10, "1000000"}, {20, "0"}, {42, "1"}})
                     .repeated(1000)
               + pairs({{0, "ENDSEC"}, {0, "EOF"}})
        << fine << QStringLiteral("more than 1000000 corners");
    ReadOptions values = usual;
    values.maxValues = 1000;
    QTest::newRow("too many values") << inRows(lines(1000), 1) << values
                                     << QStringLiteral("more than 1000 values");
    ReadOptions small = usual;
    small.maxBytes = 100;
    QTest::newRow("too many bytes") << tenfold(1) << small << QStringLiteral("too large");
}

void TstBlocks::limits_end_with_a_message()
{
    QFETCH(QByteArray, dxf);
    QFETCH(ReadOptions, options);
    QFETCH(QString, says);
    QElapsedTimer clock;
    clock.start();
    const ReadResult r = readDxf(dxf, options);
    QVERIFY(!r.ok);
    QVERIFY(!r.interrupted);
    QVERIFY2(r.error.contains(says), qPrintable(r.error));
    QVERIFY2(clock.elapsed() < 20000, qPrintable(QString::number(clock.elapsed())));
    // The result of a file that is not read holds nothing of it
    QVERIFY(r.drawing.placed.empty());
}

void TstBlocks::what_just_fits_is_read()
{
    // The same kinds a step below the limits
    ReadResult r = readDxf(inRows(lines(200), 20));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.drawing.polylineCount(), 400000);
    QCOMPARE(r.drawing.parts.size(), size_t(2000));
    ReadOptions exact;
    exact.maxPoints = 800000;
    QVERIFY(readDxf(inRows(lines(200), 20), exact).ok);
    exact.maxPoints -= 1;
    QVERIFY(!readDxf(inRows(lines(200), 20), exact).ok);
    // An arc is counted once: a half circle of 1 % is 12 pieces, 13 points
    const QByteArray arcs = pairs({{0, "SECTION"}, {2, "ENTITIES"}, {0, "LWPOLYLINE"}, {8, "0"},
                                   {10, "0"}, {20, "0"}, {42, "1"}, {10, "2"}, {20, "0"},
                                   {0, "ENDSEC"}, {0, "EOF"}});
    QCOMPARE(readDxf(arcs).drawing.segmentCount(), 12);
    exact.maxPoints = 13;
    QVERIFY(readDxf(arcs, exact).ok);
}

void TstBlocks::places_of_a_block_share_what_it_lacks()
{
    // A block of 2,000 kinds nobody reads, inside a block in many rows, and
    // beside it one that cannot be placed
    QByteArray dxf = pairs({{0, "SECTION"}, {2, "BLOCKS"}, {0, "BLOCK"}, {2, "Inner"}});
    for (int i = 0; i < 2000; ++i)
        dxf += pairs({{0, "KIND" + QByteArray::number(i)}});
    dxf += pairs({{0, "ENDBLK"}, {0, "BLOCK"}, {2, "Outer"}, {0, "INSERT"}, {2, "Inner"},
                  {8, "0"}, {0, "INSERT"}, {2, "Nobody"}, {8, "0"}, {0, "ENDBLK"}, {0, "ENDSEC"},
                  {0, "SECTION"}, {2, "ENTITIES"}, {0, "INSERT"}, {2, "Outer"}, {8, "0"},
                  {70, "100"}, {71, "400"}, {44, "1"}, {45, "1"}, {0, "ENDSEC"}, {0, "EOF"}});
    const ReadResult r = readDxf(dxf);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.drawing.parts.size(), size_t(120000));
    QCOMPARE(r.drawing.unknownEntities.size(), 2001);
    QHash<QString, const Part *> first;
    for (const Part &p : r.drawing.parts) {
        const Part *&one = first[p.name];
        if (!one)
            one = &p;
        if (p.name == QLatin1String("Outer"))
            QVERIFY(p.complete());
        else
            QVERIFY2(p.missing.isSharedWith(one->missing), qPrintable(p.name));
        // Nor is a name made anew for each place, however long it is
        QVERIFY2(p.name.isSharedWith(one->name), qPrintable(p.name));
    }
    QCOMPARE(first.value(QStringLiteral("Inner"))->missing.size(), 2000);
    QCOMPARE(first.value(QStringLiteral("Nobody"))->missing.size(), 1);
}

void TstBlocks::a_body_of_too_many_values_is_not_read()
{
    QFile f(data("solids.dxf"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QByteArray sab;
    bool inBody = false;
    while (!f.atEnd()) {
        const QByteArray line = f.readLine().trimmed();
        if (inBody && line.size() > 30)
            sab += QByteArray::fromHex(line);
        else if (line == "ACDSRECORD" && !sab.isEmpty())
            break;
        inBody = inBody || line == "ASM_Data";
    }
    QCOMPARE(readBody(sab).faces, 6);
    // One more record in front of its end, of nothing but yes
    const QByteArray end = sab.right(20);
    QVERIFY(end.startsWith("\x0e\x03" "End"));
    sab.chop(20);
    sab += QByteArray("\x0d\x04more", 6) + QByteArray(5500000, '\x0a') + '\x11' + end;
    const BodyMesh m = readBody(sab);
    QCOMPARE(m.faces, 0);
    QCOMPARE(m.missing.firstKey(), QStringLiteral("a solid body with too many values"));
}

// The same numbers every time, so a file that fails can be looked at
class Dice
{
public:
    explicit Dice(quint32 seed) : x_(seed * 2654435761u + 1) {}
    quint32 below(quint32 n)
    {
        x_ ^= x_ << 13;
        x_ ^= x_ >> 17;
        x_ ^= x_ << 5;
        return x_ % n;
    }

private:
    quint32 x_;
};

void TstBlocks::damaged_files_do_no_harm()
{
    QFile f(data("blocks.dxf"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray whole = f.readAll();
    ReadOptions options;
    options.maxParts = 20000;
    options.maxTriangles = 200000;
    int read = 0;
    const QList<QByteArray> lines = whole.split('\n');
    for (quint32 seed = 1; seed <= 300; ++seed) {
        Dice dice(seed);
        QList<QByteArray> damaged = lines;
        for (int n = 0; n < 6; ++n) {
            QByteArray &line = damaged[qsizetype(dice.below(quint32(damaged.size())))];
            switch (dice.below(5)) {
            case 0: line = "-2147483648"; break;
            case 1: line = "1e308"; break;
            case 2: line = QByteArray::number(dice.below(400)); break;
            case 3: line = damaged[qsizetype(dice.below(quint32(damaged.size())))]; break;
            default: line.truncate(line.size() / 2);
            }
        }
        QByteArray dxf = damaged.join('\n');
        if (dice.below(4) == 0)
            dxf.truncate(qsizetype(dice.below(quint32(dxf.size()))));
        const ReadResult r = readDxf(dxf, options);
        QVERIFY(r.ok || !r.error.isEmpty());
        read += r.ok;
        for (const Placed &p : r.drawing.placed) {
            QVERIFY(p.layer >= 0 && p.layer < int(r.drawing.layers.size()));
            QVERIFY(p.part < int(r.drawing.parts.size()));
            QVERIFY(p.mesh < int(r.drawing.meshes.size()));
            QVERIFY(p.polyline < int(r.drawing.polylines.size()));
        }
    }
    // A line that should say what follows and does not ends the file, which
    // is half of them; any other costs the thing it belongs to
    QVERIFY2(read > 30, qPrintable(QString::number(read)));
}

void TstBlocks::damaged_bodies_do_no_harm()
{
    // The bodies of solids.dxf, each damaged in many ways
    QFile f(data("solids.dxf"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QList<QByteArray> bodies;
    bool inBody = false;
    for (const QByteArray &line : f.readAll().split('\n')) {
        if (line == "ASM_Data") {
            bodies << QByteArray();
            inBody = true;
        } else if (line == "ACDSRECORD") {
            inBody = false;
        } else if (inBody && line.size() > 30) {
            bodies.last() += QByteArray::fromHex(line);
        }
    }
    bodies.removeAll(QByteArray());
    QVERIFY(bodies.size() > 30);
    BodyOptions options;
    options.maxTriangles = 20000;
    int whole = 0, partly = 0;
    QElapsedTimer slowest;
    qint64 most = 0;
    for (int b = 0; b < bodies.size(); ++b) {
        for (quint32 seed = 1; seed <= 40; ++seed) {
            Dice dice(seed + quint32(b) * 1000);
            QByteArray sab = bodies[b];
            for (quint32 n = 0; n <= dice.below(4); ++n) {
                const auto at = qsizetype(dice.below(quint32(sab.size())));
                switch (dice.below(4)) {
                case 0: sab[at] = char(dice.below(256)); break;
                case 1: sab[at] = char(0xff); break;
                case 2: sab.remove(at, qsizetype(dice.below(20))); break;
                default: sab.truncate(at);
                }
                if (sab.isEmpty())
                    sab = "A";
            }
            slowest.start();
            const BodyMesh m = readBody(sab, options);
            most = std::max(most, slowest.elapsed());
            whole += m.missing.isEmpty();
            partly += !m.missing.isEmpty() && m.faces > 0;
            QVERIFY(m.faces > 0 || !m.missing.isEmpty());
            for (quint32 i : m.indices)
                QVERIFY(size_t(i) * 3 + 2 < m.positions.size());
        }
    }
    QVERIFY(partly > 0);
    QVERIFY(whole > 0);
    QVERIFY2(most < 10000, qPrintable(QString::number(most)));
}

void TstBlocks::reading_can_be_ended()
{
    std::atomic<bool> cancelled = false;
    ReadOptions options;
    QList<double> steps;
    options.cancelled = &cancelled;
    options.progress = [&](double p) { steps << p; };
    QVERIFY(readDxfFile(data("solids.dxf"), options).ok);
    QVERIFY(steps.size() > 10);
    QVERIFY(std::is_sorted(steps.begin(), steps.end()));
    QCOMPARE(steps.last(), 1.0);

    options.progress = [&](double p) { cancelled = p > 0.5; };
    ReadResult r = readDxfFile(data("solids.dxf"), options);
    QVERIFY(!r.ok);
    QVERIFY(r.interrupted);

    ReadOptions hurried;
    hurried.maxSeconds = 0.05;
    hurried.maxParts = 1 << 30;
    r = readDxf(tenfold(7), hurried);
    QVERIFY(!r.ok);
    QVERIFY(r.interrupted);
    QVERIFY2(r.error.contains(QLatin1String("longer than")), qPrintable(r.error));
}

QTEST_APPLESS_MAIN(TstBlocks)
#include "tst_blocks.moc"
