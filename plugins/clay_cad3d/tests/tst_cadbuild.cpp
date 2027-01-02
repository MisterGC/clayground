// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What a drawing is merged into (#856): every triangle of it is in exactly one
// cell or copy, at its place, in its colour, with a normal that stands on it.

#include "cadbuild.h"
#include "dxfreader.h"

#include <QTest>

#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Clayground::Cad;

namespace {

struct Corner
{
    QVector3D p, n;
    float rgba[4];
};
using Triangle = std::array<Corner, 3>;

Corner cornerOf(const CadPieceData &piece, qsizetype i)
{
    quint32 index;
    std::memcpy(&index, piece.indices.constData() + i * 4, 4);
    float v[10];
    std::memcpy(v, piece.vertices.constData() + qsizetype(index) * CadPieceData::kStride, sizeof v);
    return {{v[0], v[1], v[2]}, {v[3], v[4], v[5]}, {v[6], v[7], v[8], v[9]}};
}

// By its middle, to find the same one again
std::array<int, 4> key(const QVector3D &a, const QVector3D &b, const QVector3D &c, float size)
{
    const QVector3D m = (a + b + c) / 3;
    const float area = QVector3D::crossProduct(b - a, c - a).length();
    return {int(std::lround(m.x() / size)), int(std::lround(m.y() / size)),
            int(std::lround(m.z() / size)), int(std::lround(std::sqrt(area) / size))};
}

Drawing plant()
{
    ReadResult r = readDxfFile(QStringLiteral(CLAY_CAD_TEST_DATA "/plant-small.dxf"));
    return std::move(r.drawing);
}

// Ground of n by n quads in one mesh, outside any block
Drawing ground(int n)
{
    Drawing d;
    d.layers.resize(1);
    Mesh m;
    for (int y = 0; y <= n; ++y)
        for (int x = 0; x <= n; ++x)
            for (const float v : {float(x), float(y), 0.f})
                m.positions.push_back(v);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const quint32 a = quint32(y * (n + 1) + x), c = a + quint32(n) + 1;
            for (const quint32 i : {a, a + 1, c, a + 1, c + 1, c})
                m.indices.push_back(i);
        }
    d.meshes.push_back(m);
    Placed p;
    p.mesh = 0;
    d.placed.push_back(p);
    return d;
}

} // namespace

class TstCadBuild : public QObject
{
    Q_OBJECT

private slots:
    void every_triangle_is_there_once_data();
    void every_triangle_is_there_once();
    void cells_are_few_and_near();
    void one_large_mesh_is_cut();
    void layers_come_together();
    void single_faces_of_a_layer_are_smooth();
    void numbers_that_run_over();
    void nothing_to_draw();
    void ended_from_outside();
};

void TstCadBuild::every_triangle_is_there_once_data()
{
    QTest::addColumn<int>("copiesFrom");
    QTest::addColumn<int>("cellTriangles");
    QTest::newRow("one cell") << 0 << 1000000;
    QTest::newRow("cells") << 0 << 1000;
    QTest::newRow("cells and copies") << 3 << 1000;
}

void TstCadBuild::every_triangle_is_there_once()
{
    QFETCH(int, copiesFrom);
    QFETCH(int, cellTriangles);
    const Drawing d = plant();
    CadBuildOptions options;
    options.copiesFrom = copiesFrom;
    options.copiedTriangles = 50;
    options.cellTriangles = cellTriangles;
    const CadBuild build = buildCadPieces(d, options);

    std::vector<std::array<int, 4>> wanted, got;
    constexpr float kSize = 4;      // millimetres
    for (size_t i = 0; i < d.placed.size(); ++i) {
        const Placed &p = d.placed[i];
        if (p.mesh < 0) {
            QCOMPARE(build.pieceOf[i], -1);
            continue;
        }
        QVERIFY(build.pieceOf[i] >= 0 && build.pieceOf[i] < int(build.pieces.size()));
        const Mesh &m = d.meshes[size_t(p.mesh)];
        const Affine *at = d.moved(p);
        const auto corner = [&](size_t k) {
            const float *q = &m.positions[size_t(m.indices[k]) * 3];
            const Vec3 v{q[0], q[1], q[2]};
            const Vec3 w = at ? at->map(v) : v;
            return QVector3D(float(w.x), float(w.y), float(w.z));
        };
        for (size_t k = 0; k + 2 < m.indices.size(); k += 3)
            wanted.push_back(key(corner(k), corner(k + 1), corner(k + 2), kSize));
    }
    int copies = 0;
    for (const CadPieceData &piece : build.pieces) {
        QCOMPARE(piece.vertices.size() % CadPieceData::kStride, 0);
        copies += int(piece.copies.size());
        const auto take = [&](const Affine *at) {
            for (qsizetype i = 0; i < piece.triangleCount(); ++i) {
                Triangle t;
                for (int k = 0; k < 3; ++k) {
                    t[size_t(k)] = cornerOf(piece, i * 3 + k);
                    QVector3D &p = t[size_t(k)].p;
                    QVERIFY(qAbs(t[size_t(k)].n.length() - 1) < 1e-3f);
                    if (at) {
                        const Vec3 w = at->map({p.x(), p.y(), p.z()});
                        p = QVector3D(float(w.x), float(w.y), float(w.z));
                    }
                    for (int axis = 0; axis < 3; ++axis)
                        QVERIFY(p[axis] >= piece.boundsMin[axis] - 0.5f && p[axis] <= piece.boundsMax[axis] + 0.5f);
                }
                const QVector3D face = QVector3D::crossProduct(t[1].p - t[0].p, t[2].p - t[0].p);
                // On a face that has a size, and for what is not turned here
                if (!at && face.length() > 1)
                    for (const Corner &c : t)
                        QVERIFY2(QVector3D::dotProduct(face.normalized(), c.n) > 0.8f,
                                 qPrintable(QString::number(QVector3D::dotProduct(face.normalized(), c.n))));
                got.push_back(key(t[0].p, t[1].p, t[2].p, kSize));
            }
        };
        if (piece.copies.empty())
            take(nullptr);
        for (const auto &copy : piece.copies)
            take(&copy.place);
    }
    QCOMPARE(copies > 0, copiesFrom > 0);
    QCOMPARE(got.size(), wanted.size());
    std::sort(wanted.begin(), wanted.end());
    std::sort(got.begin(), got.end());
    // A middle on the edge between two whole numbers can go to either side
    size_t both = 0;
    for (size_t i = 0, k = 0; i < wanted.size() && k < got.size();) {
        if (wanted[i] == got[k]) { ++both; ++i; ++k; }
        else if (wanted[i] < got[k]) ++i;
        else ++k;
    }
    QVERIFY2(both > wanted.size() * 99 / 100, qPrintable(QStringLiteral("%1 of %2").arg(both).arg(wanted.size())));
}

void TstCadBuild::cells_are_few_and_near()
{
    const Drawing d = plant();
    CadBuildOptions options;
    options.cellTriangles = 2000;
    const CadBuild build = buildCadPieces(d, options);
    QVERIFY(build.pieces.size() > 20);
    QVERIFY(build.pieces.size() <= size_t(options.mostCells));
    // Together not much more than the space they fill: what is in a cell is near
    // each other
    const auto volume = [](const CadPieceData &p) {
        const QVector3D s = p.boundsMax - p.boundsMin;
        return double(s.x()) * s.y() * s.z();
    };
    double all = 0;
    for (const CadPieceData &piece : build.pieces)
        all += volume(piece);
    options.cellTriangles = 100000000;
    const CadBuild one = buildCadPieces(d, options);
    QCOMPARE(one.pieces.size(), size_t(1));
    QVERIFY2(all < 1.5 * volume(one.pieces[0]), qPrintable(QString::number(all / volume(one.pieces[0]))));
}

void TstCadBuild::one_large_mesh_is_cut()
{
    CadBuildOptions options;
    options.cellTriangles = 1000;
    const CadBuild build = buildCadPieces(ground(100), options);
    QVERIFY(build.pieces.size() > 10 && build.pieces.size() <= 64);
    int triangles = 0;
    for (const CadPieceData &piece : build.pieces) {
        triangles += piece.triangleCount();
        // Corners are shared, also in a part of it
        QVERIFY(piece.vertices.size() / CadPieceData::kStride < piece.triangleCount());
    }
    QCOMPARE(triangles, 20000);
}

void TstCadBuild::layers_come_together()
{
    const CadBuild build = buildCadPieces(plant(), {});
    for (const CadPieceData &piece : build.pieces) {
        int at = 0, last = -1;
        for (const auto &range : piece.ranges) {
            QCOMPARE(range.from, at);
            QVERIFY(range.layer > last);
            last = range.layer;
            at += range.count;
        }
        QCOMPARE(at, int(piece.indices.size() / 4));
    }
}

// A round thing drawn as 3DFACEs, each with corners of its own
void TstCadBuild::single_faces_of_a_layer_are_smooth()
{
    Drawing d;
    d.layers.resize(1);
    const auto at = [](int i, float z) {
        const float a = float(i) * 6.2831853f / 24;
        return std::array<float, 3>{std::cos(a), std::sin(a), z};
    };
    for (int i = 0; i < 24; ++i) {
        Mesh m;
        for (const auto &p : {at(i, 0), at((i + 1) % 24, 0), at((i + 1) % 24, 1), at(i, 1)})
            m.positions.insert(m.positions.end(), p.begin(), p.end());
        m.indices = {0, 1, 2, 0, 2, 3};
        d.meshes.push_back(m);
        Placed p;
        p.mesh = i;
        d.placed.push_back(p);
    }
    const CadBuild build = buildCadPieces(d, {});
    QCOMPARE(build.pieces.size(), size_t(1));
    for (qsizetype i = 0; i < build.pieces[0].triangleCount() * 3; ++i) {
        const Corner c = cornerOf(build.pieces[0], i);
        // Away from the middle, and not as the flat face beside it, which is 7.5 degrees off
        QVERIFY(QVector3D::dotProduct(c.n, QVector3D(c.p.x(), c.p.y(), 0).normalized()) > 0.998f);
    }
}

// From somebody else's file: each is a number, and what is worked out of them is not
void TstCadBuild::numbers_that_run_over()
{
    Drawing d = plant();
    size_t i = 0;
    for (Part &part : d.parts) {
        const double odd[] = {1e308, -1e308, 3e38, -3e38, 1e-308, 0};
        part.place.m[i % 3][i % 4] = odd[i % 6];
        part.place.m[(i + 1) % 3][3] = odd[(i + 1) % 6];
        ++i;
    }
    for (size_t m = 0; m < d.meshes.size(); ++m)
        for (size_t k = m % 7; k < d.meshes[m].positions.size(); k += 31)
            d.meshes[m].positions[k] = k % 2 ? 3e38f : -3e38f;
    for (const int copies : {0, 2}) {
        CadBuildOptions options;
        options.cellTriangles = 500;
        options.copiesFrom = copies;
        const CadBuild build = buildCadPieces(d, options);
        QVERIFY(!build.pieces.empty());
        for (const CadPieceData &piece : build.pieces)
            for (int axis = 0; axis < 3; ++axis)
                QVERIFY(piece.boundsMin[axis] <= piece.boundsMax[axis]);
    }
}

void TstCadBuild::nothing_to_draw()
{
    QCOMPARE(buildCadPieces({}).pieces.size(), size_t(0));
    Drawing d;
    d.layers.resize(1);
    d.meshes.resize(1);
    Placed p;
    p.mesh = 0;
    d.placed = {p};
    const CadBuild build = buildCadPieces(d);
    QCOMPARE(build.pieces.size(), size_t(0));
    QCOMPARE(build.pieceOf, std::vector<int>{-1});
}

void TstCadBuild::ended_from_outside()
{
    const std::atomic<bool> cancelled = true;
    CadBuildOptions options;
    options.cancelled = &cancelled;
    QCOMPARE(buildCadPieces(plant(), options).pieces.size(), size_t(0));
}

QTEST_GUILESS_MAIN(TstCadBuild)
#include "tst_cadbuild.moc"
