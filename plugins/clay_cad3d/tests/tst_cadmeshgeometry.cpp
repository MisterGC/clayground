// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The mesh CadMeshGeometry uploads (#664): a corner per triangle corner, the
// normals the crease angle decides, the colours of the file, and bad indices
// left out, and the time a corner many faces meet at costs. No scene, no
// window.

#include "cadmeshgeometry.h"
#include "dxfreader.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTest>
#include <QVector4D>
#include <QtMath>

#include <vector>

namespace {

struct Corner
{
    QVector3D position;
    QVector3D normal;
    QVector4D color;
};

template<typename T>
QByteArray bytes(const std::vector<T> &v)
{
    return QByteArray(reinterpret_cast<const char *>(v.data()), qsizetype(v.size() * sizeof(T)));
}

Corner corner(const CadMeshData &m, int i)
{
    const auto *f = reinterpret_cast<const float *>(m.vertices.constData()) + i * 10;
    return {QVector3D(f[0], f[1], f[2]), QVector3D(f[3], f[4], f[5]),
            QVector4D(f[6], f[7], f[8], f[9])};
}

bool near(const QVector3D &a, const QVector3D &b)
{
    return (a - b).length() < 1e-5f;
}

QByteArray colors(int count, quint8 r, quint8 g, quint8 b)
{
    QByteArray out;
    for (int i = 0; i < count; ++i)
        out.append(char(r)).append(char(g)).append(char(b)).append(char(255));
    return out;
}

// Two triangles sharing the edge from (0,0,0) to (1,0,0): one lies flat in
// z = 0, the other is folded up about that edge by foldDeg.
void hinge(double foldDeg, QByteArray *pos, QByteArray *idx)
{
    const float c = float(std::cos(qDegreesToRadians(foldDeg)));
    const float s = float(std::sin(qDegreesToRadians(foldDeg)));
    *pos = bytes(std::vector<float>{0, 0, 0, 1, 0, 0, 0.5f, 1, 0, 0.5f, -c, s});
    *idx = bytes(std::vector<quint32>{0, 1, 2, 1, 0, 3});
}

// A MESH entity of count triangles around (0,0,0), its rim on a low cone
// one unit wide and a tenth high: every face has a normal of its own, and
// all of them lie within 12 degrees of each other.
QByteArray fanFile(int count)
{
    QByteArray out;
    auto g = [&out](int code, const QByteArray &value) {
        out += QByteArray::number(code).rightJustified(3, ' ') + '\n' + value + '\n';
    };
    auto f = [&g](int code, double v) { g(code, QByteArray::number(v, 'g', 12)); };
    g(0, "SECTION"); g(2, "ENTITIES");
    g(0, "MESH"); g(8, "Fan"); g(100, "AcDbSubDMesh");
    g(71, "2"); g(72, "0"); g(91, "0");
    g(92, QByteArray::number(count + 1));
    f(10, 0); f(20, 0); f(30, 0);
    for (int i = 0; i < count; ++i) {
        const double a = 2 * M_PI * i / count;
        f(10, std::cos(a)); f(20, std::sin(a)); f(30, 0.1);
    }
    g(93, QByteArray::number(count * 4));
    for (int i = 0; i < count; ++i) {
        g(90, "3"); g(90, "0");
        g(90, QByteArray::number(1 + i)); g(90, QByteArray::number(1 + (i + 1) % count));
    }
    g(94, "0"); g(95, "0"); g(90, "0");
    g(0, "ENDSEC"); g(0, "EOF");
    return out;
}

// Two half fans around (0,0,0), segments triangles each: one in z = 0, the
// other folded up about the x axis by foldDeg. Every triangle starts at the
// centre. With a wobble, every other rim point stands off its half's plane
// by that much of the distance between rim points, so that each face points
// a way of its own, tilted by about atan(wobble) from the plane.
void book(int segments, double foldDeg, QByteArray *pos, QByteArray *idx, double wobble = 0)
{
    const double c = std::cos(qDegreesToRadians(foldDeg));
    const double s = std::sin(qDegreesToRadians(foldDeg));
    std::vector<float> p{0, 0, 0};
    std::vector<quint32> t;
    for (int half = 0; half < 2; ++half) {
        const auto start = quint32(p.size() / 3);
        for (int i = 0; i <= segments; ++i) {
            const double a = M_PI * i / segments;
            const double off = (i % 2) * wobble * std::sin(M_PI / segments);
            if (half == 0)
                p.insert(p.end(), {float(std::cos(a)), float(std::sin(a)), float(off)});
            else
                p.insert(p.end(), {float(std::cos(a)), float(-std::sin(a) * c + off * s),
                                   float(std::sin(a) * s + off * c)});
        }
        for (int i = 0; i < segments; ++i) {
            const quint32 a = start + quint32(i), b = a + 1;
            t.insert(t.end(), {0, half == 0 ? a : b, half == 0 ? b : a});
        }
    }
    *pos = bytes(p);
    *idx = bytes(t);
}

} // namespace

class TestCadMesh : public QObject
{
    Q_OBJECT

private slots:
    void cornersPerTriangle();
    void flatWithoutCreaseAngle();
    void smoothBelowCreaseAngle();
    void sharpAboveCreaseAngle();
    void cornersWrittenTwiceAreShared();
    void colorsFollowPositions();
    void colorsAreLinear();
    void creaseAngleRebuildsTheGeometry();
    void badIndicesAreLeftOut();
    void manyFacesAtOneCorner();
    void wideCornerAsPairwise_data();
    void wideCornerAsPairwise();
    void wideCornerByMean_data();
    void wideCornerByMean();
    void geometryCountsTriangles();
};

void TestCadMesh::cornersPerTriangle()
{
    QByteArray pos, idx;
    hinge(0, &pos, &idx);
    const CadMeshData m = buildCadMesh(pos, idx, colors(4, 255, 0, 0), 30);
    QCOMPARE(m.vertexCount, 6);
    QCOMPARE(m.vertices.size(), qsizetype(6 * CadMeshData::kStride));
    QVERIFY(near(corner(m, 0).position, QVector3D(0, 0, 0)));
    QVERIFY(near(corner(m, 3).position, QVector3D(1, 0, 0)));
    QVERIFY(near(m.boundsMin, QVector3D(0, -1, 0)));
    QVERIFY(near(m.boundsMax, QVector3D(1, 1, 0)));
}

void TestCadMesh::flatWithoutCreaseAngle()
{
    QByteArray pos, idx;
    hinge(10, &pos, &idx);
    const CadMeshData m = buildCadMesh(pos, idx, {}, 0);
    // The first triangle (0,0,0) (1,0,0) (0.5,1,0) faces +z; every one of its
    // corners has its face normal, shared corners included.
    for (int i = 0; i < 3; ++i)
        QVERIFY2(near(corner(m, i).normal, QVector3D(0, 0, 1)),
                 qPrintable(QStringLiteral("corner %1").arg(i)));
    const QVector3D folded = corner(m, 3).normal;
    QVERIFY(near(folded, corner(m, 4).normal));
    QVERIFY(qAbs(folded.length() - 1) < 1e-5f);
    QVERIFY(!near(folded, QVector3D(0, 0, 1)));
}

void TestCadMesh::smoothBelowCreaseAngle()
{
    QByteArray pos, idx;
    hinge(20, &pos, &idx);
    const CadMeshData m = buildCadMesh(pos, idx, {}, 30);
    // The shared corners (0 and 1 of the file) carry the mean of both faces,
    // which are equal in area: tilted by half the fold. The corners only one
    // triangle has keep its face normal.
    const QVector3D mean = QVector3D(0, float(std::sin(qDegreesToRadians(10.0))),
                                     float(std::cos(qDegreesToRadians(10.0))));
    QVERIFY2(near(corner(m, 0).normal, mean),
             qPrintable(QStringLiteral("shared corner normal %1 %2 %3")
                            .arg(corner(m, 0).normal.x())
                            .arg(corner(m, 0).normal.y())
                            .arg(corner(m, 0).normal.z())));
    QVERIFY(near(corner(m, 1).normal, mean));
    QVERIFY(near(corner(m, 3).normal, mean));
    QVERIFY(near(corner(m, 4).normal, mean));
    QVERIFY(near(corner(m, 2).normal, QVector3D(0, 0, 1)));
}

void TestCadMesh::sharpAboveCreaseAngle()
{
    QByteArray pos, idx;
    hinge(90, &pos, &idx);
    const CadMeshData m = buildCadMesh(pos, idx, {}, 30);
    QVERIFY(near(corner(m, 0).normal, QVector3D(0, 0, 1)));
    QVERIFY(near(corner(m, 1).normal, QVector3D(0, 0, 1)));
    // The folded triangle (1,0,0) (0,0,0) (0.5,0,1) stands upright facing +y.
    QVERIFY(near(corner(m, 3).normal, QVector3D(0, 1, 0)));
    QVERIFY(near(corner(m, 4).normal, QVector3D(0, 1, 0)));
}

void TestCadMesh::cornersWrittenTwiceAreShared()
{
    // The hinge as a converter writes it: the folded triangle with corners of
    // its own at the same places, nothing shared by index.
    const float c = float(std::cos(qDegreesToRadians(20.0)));
    const float s = float(std::sin(qDegreesToRadians(20.0)));
    const QByteArray pos = bytes(std::vector<float>{0, 0, 0, 1, 0, 0, 0.5f, 1, 0,
                                                    1, 0, 0, -0.0f, 0, 0, 0.5f, -c, s});
    const QByteArray idx = bytes(std::vector<quint32>{0, 1, 2, 3, 4, 5});
    const CadMeshData m = buildCadMesh(pos, idx, {}, 30);
    const QVector3D mean = QVector3D(0, float(std::sin(qDegreesToRadians(10.0))),
                                     float(std::cos(qDegreesToRadians(10.0))));
    // -0 and 0 are the same place too.
    for (int i : {0, 1, 3, 4})
        QVERIFY2(near(corner(m, i).normal, mean), qPrintable(QStringLiteral("corner %1").arg(i)));
    QVERIFY(near(corner(m, 2).normal, QVector3D(0, 0, 1)));

    // A corner a rounding away is another corner: the edge stays sharp there.
    const QByteArray apart = bytes(std::vector<float>{0, 0, 0, 1, 0, 0, 0.5f, 1, 0,
                                                      1.0001f, 0, 0, 0, 0, 0, 0.5f, -c, s});
    const CadMeshData n = buildCadMesh(apart, idx, {}, 30);
    QVERIFY(near(corner(n, 1).normal, QVector3D(0, 0, 1)));
    QVERIFY(near(corner(n, 0).normal, mean));
}

void TestCadMesh::colorsFollowPositions()
{
    QByteArray pos, idx;
    hinge(0, &pos, &idx);
    QByteArray rgba = colors(4, 255, 0, 0);
    rgba[12] = char(0);
    rgba[13] = char(51);
    rgba[14] = char(255);
    const CadMeshData m = buildCadMesh(pos, idx, rgba, 30);
    QCOMPARE(corner(m, 0).color, QVector4D(1, 0, 0, 1));
    // Corner 5 is position 3 of the file, the blue one; 51 of 255 is 0.2 in
    // sRGB and 0.0331 linear.
    const QVector4D blue = corner(m, 5).color;
    QCOMPARE(blue.x(), 0.0f);
    QVERIFY2(qAbs(blue.y() - 0.0331048f) < 1e-5f, qPrintable(QString::number(blue.y())));
    QCOMPARE(blue.z(), 1.0f);
    QCOMPARE(blue.w(), 1.0f);
    // Without colours every corner is white.
    QCOMPARE(corner(buildCadMesh(pos, idx, {}, 30), 5).color, QVector4D(1, 1, 1, 1));
}

void TestCadMesh::colorsAreLinear()
{
    // A file's grey of 128 is sRGB; Qt Quick 3D takes vertex colours as
    // linear, where that grey is 0.216. Alpha stays as it is.
    QByteArray pos, idx;
    hinge(0, &pos, &idx);
    QByteArray rgba = colors(4, 128, 128, 128);
    rgba[3] = char(128);
    const QVector4D c = corner(buildCadMesh(pos, idx, rgba, 30), 0).color;
    for (float channel : {c.x(), c.y(), c.z()})
        QVERIFY2(qAbs(channel - 0.2158605f) < 1e-5f, qPrintable(QString::number(channel)));
    QVERIFY2(qAbs(c.w() - 128 / 255.0f) < 1e-6f, qPrintable(QString::number(c.w())));
    QCOMPARE(corner(buildCadMesh(pos, idx, colors(4, 128, 128, 128), 30), 0).color.w(), 1.0f);
}

void TestCadMesh::creaseAngleRebuildsTheGeometry()
{
    // The hinge folded by 20 degrees: smooth at the default 30, sharp once
    // the crease angle drops to 10 after the triangles are in.
    QByteArray pos, idx;
    hinge(20, &pos, &idx);
    CadMeshGeometry geometry;
    geometry.setTriangles(pos, idx, {});
    const auto normalAt = [&geometry](int i) {
        const auto *f = reinterpret_cast<const float *>(geometry.vertexData().constData()) + i * 10;
        return QVector3D(f[3], f[4], f[5]);
    };
    const QVector3D mean = QVector3D(0, float(std::sin(qDegreesToRadians(10.0))),
                                     float(std::cos(qDegreesToRadians(10.0))));
    QVERIFY(near(normalAt(0), mean));
    QSignalSpy changed(&geometry, &CadMeshGeometry::creaseAngleChanged);
    geometry.setCreaseAngle(10);
    QCOMPARE(changed.count(), 1);
    QVERIFY2(near(normalAt(0), QVector3D(0, 0, 1)),
             qPrintable(QStringLiteral("%1 %2 %3").arg(normalAt(0).x()).arg(normalAt(0).y())
                            .arg(normalAt(0).z())));
    QCOMPARE(geometry.triangleCount(), 2);
}

void TestCadMesh::badIndicesAreLeftOut()
{
    QByteArray pos, idx;
    hinge(0, &pos, &idx);
    idx.append(bytes(std::vector<quint32>{0, 1, 99}));
    // And a dangling index at the end that makes no triangle.
    idx.append(bytes(std::vector<quint32>{2}));
    const CadMeshData m = buildCadMesh(pos, idx, {}, 30);
    QCOMPARE(m.vertexCount, 6);
    QCOMPARE(buildCadMesh({}, {}, {}, 30).vertexCount, 0);
}

void TestCadMesh::manyFacesAtOneCorner()
{
    // Every face of a fan meets every other at the centre. Compared pair by
    // pair, 100,000 of them took seconds; the file is a few megabytes.
    const int count = 100000;
    const auto read = Clayground::Cad::readDxf(fanFile(count));
    QVERIFY2(read.ok, qPrintable(read.error));
    QCOMPARE(read.drawing.meshes.size(), size_t(1));
    const auto &mesh = read.drawing.meshes.front();
    QCOMPARE(mesh.triangleCount(), count);

    QElapsedTimer timer;
    timer.start();
    const CadMeshData m = buildCadMesh(bytes(mesh.positions), bytes(mesh.indices), {}, 30);
    const qint64 ms = timer.elapsed();
    qInfo("%d triangles around one corner built in %lld ms", count, ms);
    QVERIFY2(ms < 1000, qPrintable(QStringLiteral("took %1 ms").arg(ms)));
    QCOMPARE(m.vertexCount, 3 * count);

    // The faces lie within 12 degrees of each other, so the centre is smooth:
    // the same normal, straight along the cone's axis, for every face.
    const QVector3D axis = corner(m, 0).normal;
    QVERIFY(near(QVector3D(0, 0, std::abs(axis.z())), QVector3D(0, 0, 1)));
    for (int f = 0; f < count; f += 997)
        QVERIFY2(near(corner(m, 3 * f).normal, axis), qPrintable(QStringLiteral("face %1").arg(f)));
}

void TestCadMesh::wideCornerAsPairwise_data()
{
    QTest::addColumn<int>("segments");
    QTest::addColumn<double>("fold");
    // 2 x 20 faces at the centre are compared pair by pair, 2 x 40 as the
    // two directions they point in. 45 degrees is past the crease angle and
    // within twice it, where comparing with the mean would join the halves.
    for (int segments : {20, 40}) {
        for (double fold : {20.0, 45.0, 90.0}) {
            QTest::addRow("%d faces, fold %g", 2 * segments, fold) << segments << fold;
        }
    }
}

void TestCadMesh::wideCornerAsPairwise()
{
    QFETCH(int, segments);
    QFETCH(double, fold);
    QByteArray pos, idx;
    book(segments, fold, &pos, &idx);
    const CadMeshData flat = buildCadMesh(pos, idx, {}, 0);
    const CadMeshData m = buildCadMesh(pos, idx, {}, 30);
    QCOMPARE(m.vertexCount, 6 * segments);

    // Below the crease angle both halves share their mean at the centre;
    // above twice it each keeps its own plane's normal.
    const QVector3D a = corner(flat, 0).normal, b = corner(flat, 3 * segments).normal;
    const QVector3D mean = (a + b).normalized();
    for (int f = 0; f < 2 * segments; ++f) {
        const QVector3D want = fold < 30 ? mean : (f < segments ? a : b);
        QVERIFY2(near(corner(m, 3 * f).normal, want), qPrintable(QStringLiteral("face %1").arg(f)));
    }
}

void TestCadMesh::wideCornerByMean_data()
{
    QTest::addColumn<int>("segments");
    QTest::addColumn<bool>("joined");
    // Folded by 45 degrees, and every face pointing a way of its own. 2 x 20
    // faces are compared pair by pair: the edge stays sharp. 2 x 40 point
    // more than 64 ways, so each is compared with their mean, 22.5 degrees
    // from either half and within the crease angle: the edge comes out
    // smooth, as the creaseAngle docs say.
    QTest::addRow("40 faces") << 20 << false;
    QTest::addRow("80 faces") << 40 << true;
}

void TestCadMesh::wideCornerByMean()
{
    QFETCH(int, segments);
    QFETCH(bool, joined);
    QByteArray pos, idx;
    // Each face tilted by about 1.7 degrees, the next one the other way.
    book(segments, 45, &pos, &idx, 0.03);
    const CadMeshData m = buildCadMesh(pos, idx, {}, 30);
    QCOMPARE(m.vertexCount, 6 * segments);

    const QVector3D a = corner(m, 0).normal;
    if (joined) {
        for (int f = 0; f < 2 * segments; ++f)
            QVERIFY2(near(corner(m, 3 * f).normal, a), qPrintable(QStringLiteral("face %1").arg(f)));
    } else {
        // Each half shares one normal, near its plane's; the two stay 45
        // degrees apart, give or take the wobble.
        const QVector3D b = corner(m, 3 * segments).normal;
        for (int f = 0; f < 2 * segments; ++f)
            QVERIFY2(near(corner(m, 3 * f).normal, f < segments ? a : b),
                     qPrintable(QStringLiteral("face %1").arg(f)));
        const double apart = qRadiansToDegrees(std::acos(double(QVector3D::dotProduct(a, b))));
        QVERIFY2(apart > 40 && apart < 50, qPrintable(QStringLiteral("%1 degrees").arg(apart)));
    }
}

void TestCadMesh::geometryCountsTriangles()
{
    QByteArray pos, idx;
    hinge(45, &pos, &idx);
    CadMeshGeometry geometry;
    QCOMPARE(geometry.triangleCount(), 0);
    geometry.setTriangles(pos, idx, {});
    QCOMPARE(geometry.triangleCount(), 2);
    QCOMPARE(geometry.stride(), CadMeshData::kStride);
    QCOMPARE(geometry.vertexData().size(), qsizetype(6 * CadMeshData::kStride));
    QCOMPARE(geometry.attributeCount(), 3);
    geometry.clear();
    QCOMPARE(geometry.triangleCount(), 0);
}

QTEST_MAIN(TestCadMesh)
#include "tst_cadmeshgeometry.moc"
