// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The skin of a Limb3D (#803): it is closed whatever it does, it is not folded
// where it bends, and it is as thick as it was said to be.

#include "limb3dgeometry.h"

#include <QElapsedTimer>
#include <QMap>
#include <QQuick3DGeometry>
#include <QtMath>
#include <QtTest>

#include <cmath>

namespace {

// A trunk that hangs down, as in the manual
Limb3DShape trunk()
{
    Limb3DShape shape;
    shape.points = {{0, 200, 0}, {0, 160, 15}, {0, 110, 20}, {0, 60, 20}, {0, 20, 25}};
    shape.radii = {28, 22, 16, 12, 9};
    return shape;
}

Limb3DShape leg()
{
    Limb3DShape shape;
    shape.points = {{0, 120, 0}, {0, 60, 5}, {0, 14, 0}, {0, 0, 0}};
    shape.radii = {30, 20, 17, 20};
    shape.flatEnd = true;
    return shape;
}

QVector3D cornerOf(const Limb3DMesh &mesh, qsizetype triangle, int corner)
{
    return mesh.positions[mesh.indices[triangle * 3 + corner]];
}

QVector3D across(const Limb3DMesh &mesh, qsizetype t)
{
    return QVector3D::crossProduct(cornerOf(mesh, t, 1) - cornerOf(mesh, t, 0),
                                   cornerOf(mesh, t, 2) - cornerOf(mesh, t, 0));
}

double volume(const Limb3DMesh &mesh)
{
    double sum = 0;
    for (qsizetype t = 0; t < mesh.indices.size() / 3; ++t)
        sum += QVector3D::dotProduct(cornerOf(mesh, t, 0),
                                     QVector3D::crossProduct(cornerOf(mesh, t, 1), cornerOf(mesh, t, 2))) / 6;
    return sum;
}

// Every edge has a triangle on each side, which run along it in opposite ways:
// no gap, and no triangle the wrong way round
QString gap(const Limb3DMesh &mesh)
{
    QMap<QPair<quint32, quint32>, int> edges;
    for (qsizetype i = 0; i < mesh.indices.size(); i += 3)
        for (int k = 0; k < 3; ++k)
            ++edges[{mesh.indices[i + k], mesh.indices[i + (k + 1) % 3]}];
    for (auto e = edges.begin(); e != edges.end(); ++e) {
        if (e.value() != 1)
            return QStringLiteral("edge %1-%2 is there %3 times").arg(e.key().first).arg(e.key().second).arg(e.value());
        if (edges.value({e.key().second, e.key().first}) != 1)
            return QStringLiteral("nothing beyond the edge %1-%2").arg(e.key().first).arg(e.key().second);
    }
    return QString();
}

// Where the skin is folded, a triangle looks the other way than those beside it
QString fold(const Limb3DMesh &mesh)
{
    for (qsizetype t = 0; t < mesh.indices.size() / 3; ++t) {
        const QVector3D n = across(mesh, t).normalized();
        for (int k = 0; k < 3; ++k)
            if (QVector3D::dotProduct(n, mesh.normals[mesh.indices[t * 3 + k]]) <= 0)
                return QStringLiteral("triangle %1 of %2 at %3 %4 %5").arg(t).arg(mesh.indices.size() / 3)
                    .arg(cornerOf(mesh, t, k).x()).arg(cornerOf(mesh, t, k).y()).arg(cornerOf(mesh, t, k).z());
    }
    return QString();
}

float longestEdge(const Limb3DMesh &mesh)
{
    float longest = 0;
    for (qsizetype t = 0; t < mesh.indices.size() / 3; ++t)
        for (int k = 0; k < 3; ++k)
            longest = qMax(longest, (cornerOf(mesh, t, k) - cornerOf(mesh, t, (k + 1) % 3)).length());
    return longest;
}

} // namespace

class TstLimb3DGeometry : public QObject
{
    Q_OBJECT

private slots:
    void isARoundClosedBody()
    {
        Limb3DShape shape;
        shape.points = {{0, 0, 0}, {0, 100, 0}};
        shape.radii = {20};
        shape.corners = 48;
        const Limb3DMesh mesh = buildLimb3DMesh(shape);
        QCOMPARE(gap(mesh), QString());
        QCOMPARE(fold(mesh), QString());
        // A tube of 100 with half a ball at each end
        const double real = M_PI * 20 * 20 * 100 + 4.0 / 3 * M_PI * 20 * 20 * 20;
        QVERIFY2(qAbs(volume(mesh) / real - 1) < 0.02, qPrintable(QString::number(volume(mesh) / real)));
        QVERIFY(qAbs(mesh.minBounds.y() + 20) < 0.01f);
        QVERIFY(qAbs(mesh.maxBounds.y() - 120) < 0.01f);
        QVERIFY(qAbs(mesh.maxBounds.x() - 20) < 0.1f);
    }

    void aFlatEndIsWhereItsPointIs()
    {
        const Limb3DMesh mesh = buildLimb3DMesh(leg());
        QCOMPARE(gap(mesh), QString());
        QCOMPARE(fold(mesh), QString());
        QVERIFY2(qAbs(mesh.minBounds.y()) < 0.01f, qPrintable(QString::number(mesh.minBounds.y())));
        // It stands on more than half of its sole
        float widest = 0;
        for (const QVector3D &p : mesh.positions)
            if (qAbs(p.y()) < 0.01f)
                widest = qMax(widest, p.z());
        QVERIFY2(widest > 15, qPrintable(QString::number(widest)));
    }

    void isAsThickAsItWasSaid()
    {
        Limb3DShape shape;
        shape.points = {{0, 0, 0}, {0, 100, 0}, {0, 200, 0}, {0, 300, 0}};
        shape.radii = {30, 10, 10, 40};
        const Limb3DMesh mesh = buildLimb3DMesh(shape);
        const auto thickAt = [&](float y) {
            float r = -1;
            for (const QVector3D &p : mesh.positions)
                if (qAbs(p.y() - y) < 0.01f)
                    r = qMax(r, float(std::hypot(p.x(), p.z())));
            return r;
        };
        QVERIFY(qAbs(thickAt(100) - 10) < 0.01f);
        QVERIFY(qAbs(thickAt(200) - 10) < 0.01f);
        for (const QVector3D &p : mesh.positions) {
            const float r = float(std::hypot(p.x(), p.z()));
            if (p.y() > 1 && p.y() < 299)
                QVERIFY2(r > 9.99f && r < 40.01f, qPrintable(QString::number(r)));
            if (p.y() > 101 && p.y() < 199)
                QVERIFY2(r < 10.01f, "thicker between two points than at both");
        }
    }

    void isStraightBetweenTwoPoints()
    {
        Limb3DShape shape;
        shape.points = {{0, 0, 0}, {0, 100, 0}};
        shape.radii = {30, 10};
        for (const QVector3D &p : buildLimb3DMesh(shape).positions)
            if (p.y() > 0 && p.y() < 100)
                QVERIFY(qAbs(QVector2D(p.x(), p.z()).length() - (30 - p.y() / 5)) < 0.01f);
    }

    // Between the body and its round end there is no edge and no fold: seen from
    // the side its outline is bent to the outside all the way
    void hasNoEdgeAtARoundEnd()
    {
        Limb3DShape shape;
        shape.points = {{0, 0, 0}, {0, 40, 0}, {0, 100, 0}};
        shape.radii = {50, 63, 60};
        const Limb3DMesh mesh = buildLimb3DMesh(shape);
        double sharpest = 1;
        QMap<QPair<quint32, quint32>, QVector3D> sides;
        for (qsizetype t = 0; t < mesh.indices.size() / 3; ++t) {
            const QVector3D n = across(mesh, t).normalized();
            for (int k = 0; k < 3; ++k) {
                const quint32 a = mesh.indices[t * 3 + k], b = mesh.indices[t * 3 + (k + 1) % 3];
                const auto other = sides.constFind({b, a});
                if (other != sides.constEnd())
                    sharpest = qMin(sharpest, double(QVector3D::dotProduct(n, *other)));
                sides.insert({a, b}, n);
            }
        }
        // With 16 corners and 4 rings to a quarter of a ball the skin turns by
        // 22.5 degrees from one triangle to the next anyway
        QVERIFY2(qRadiansToDegrees(std::acos(sharpest)) < 24, qPrintable(QString::number(qRadiansToDegrees(std::acos(sharpest)))));
        QList<QVector2D> outline{{mesh.positions[mesh.positions.size() - 2].y(), 0}};
        for (qsizetype i = 0; i + 2 < mesh.positions.size() && mesh.positions[i].y() < 41; i += shape.corners)
            outline.append({mesh.positions[i].y(), QVector2D(mesh.positions[i].x(), mesh.positions[i].z()).length()});
        for (qsizetype i = 1; i + 1 < outline.size(); ++i) {
            const QVector2D a = (outline[i] - outline[i - 1]).normalized(), b = (outline[i + 1] - outline[i]).normalized();
            QVERIFY2(a.x() * b.y() - a.y() * b.x() < 0.05f, qPrintable(QStringLiteral("a fold at %1").arg(outline[i].x())));
        }
    }

    void bendsWithoutAGapOrAFold_data()
    {
        QTest::addColumn<int>("which");
        QTest::addColumn<QVector3D>("each");
        QTest::addColumn<int>("only");   // one joint alone, or -1 for all
        for (int which = 0; which < 2; ++which)
            for (float a : {-30.0f, -15.0f, 10.0f, 30.0f})
                QTest::addRow("%s, all by %g", which ? "leg" : "trunk", double(a)) << which << QVector3D(a, 0, 0) << -1;
        for (float a : {-110.0f, -90.0f, -45.0f, 45.0f, 90.0f, 110.0f}) {
            QTest::addRow("trunk, one by %g", double(a)) << 0 << QVector3D(a, 0, 0) << 2;
            QTest::addRow("trunk, sideways by %g", double(a)) << 0 << QVector3D(0, 0, a) << 1;
            QTest::addRow("knee by %g", double(a)) << 1 << QVector3D(a, 0, 0) << 1;
        }
        QTest::addRow("trunk, wound") << 0 << QVector3D(25, 40, 20) << -1;
    }
    void bendsWithoutAGapOrAFold()
    {
        QFETCH(int, which);
        QFETCH(QVector3D, each);
        QFETCH(int, only);
        Limb3DShape shape = which ? leg() : trunk();
        const Limb3DMesh rest = buildLimb3DMesh(shape);
        // On the way there, too: it is seen moving
        for (int step = 1; step <= 20; ++step) {
            shape.bend.clear();
            for (int i = 0; i < shape.points.size() - 1; ++i)
                shape.bend.append(only < 0 || only == i ? each * step / 20 : QVector3D());
            const Limb3DMesh mesh = buildLimb3DMesh(shape);
            const QByteArray at = QByteArray::number(step * 5) + " % of it";
            QCOMPARE(gap(mesh), QString());
            QVERIFY2(fold(mesh).isEmpty(), at + ": " + fold(mesh).toLatin1());
            QVERIFY2(volume(mesh) > 0.75 * volume(rest) && volume(mesh) < 1.25 * volume(rest),
                     at + ": volume " + QByteArray::number(volume(mesh) / volume(rest)));
            QVERIFY2(longestEdge(mesh) < 3 * longestEdge(rest), at + ": torn");
        }
    }

    // No corner jumps while it bends a little: that would flicker
    void movesSmoothly()
    {
        Limb3DShape shape = trunk();
        Limb3DMesh before;
        for (int step = -200; step <= 200; ++step) {
            const float a = step * 0.2f;
            shape.bend = {{a, 0, 0}, {a, 0, 0}, {a, 0, 0}, {a, 0, 0}};
            const Limb3DMesh mesh = buildLimb3DMesh(shape);
            QCOMPARE(mesh.positions.size(), step == -200 ? mesh.positions.size() : before.positions.size());
            for (qsizetype i = 0; i < before.positions.size(); ++i) {
                const float went = (mesh.positions[i] - before.positions[i]).length();
                // The tip is at most 190 from the root and turned by 0.8 degrees in all
                QVERIFY2(went < 4, qPrintable(QStringLiteral("%1 at %2 degrees").arg(went).arg(a)));
            }
            before = mesh;
        }
    }

    void jointsAreThoseOfNestedNodes()
    {
        const Limb3DPose pose = poseLimb3D({{0, 100, 0}, {0, 50, 0}, {0, 0, 0}}, {{-90, 0, 0}, {90, 0, 0}});
        // The first bend swings it to the front, the second lets the rest hang
        const auto near = [](const QVector3D &a, const QVector3D &b) { return (a - b).length() < 0.001f; };
        QVERIFY(near(pose.joints[0], {0, 100, 0}));
        QVERIFY(near(pose.joints[1], {0, 100, 50}));
        QVERIFY(near(pose.joints[2], {0, 50, 50}));
        QVERIFY(near(pose.turns[2].rotatedVector({0, 0, 1}), {0, 0, 1}));
        // Its length stays
        const Limb3DShape shape = trunk();
        const Limb3DPose bent = poseLimb3D(shape.points, {{30, 10, 0}, {40, 0, 5}, {-70, 0, 0}, {20, 0, 0}});
        for (int i = 1; i < 5; ++i)
            QVERIFY(qAbs((bent.joints[i] - bent.joints[i - 1]).length()
                         - (shape.points[i] - shape.points[i - 1]).length()) < 0.001f);
    }

    void whatCannotBeDrawnIsNotDrawn()
    {
        Limb3DShape shape;
        QVERIFY(buildLimb3DMesh(shape).isEmpty());
        shape.points = {{0, 0, 0}};
        shape.radii = {5};
        QVERIFY(buildLimb3DMesh(shape).isEmpty());
        shape.points = {{0, 0, 0}, {0, 0, 0}};
        QVERIFY(buildLimb3DMesh(shape).isEmpty());
        shape.points = {{0, 0, 0}, {0, float(qQNaN()), 0}};
        QVERIFY(buildLimb3DMesh(shape).isEmpty());
        shape.points = {{0, 0, 0}, {0, 10, 0}};
        shape.radii = {0, 0};
        QVERIFY(buildLimb3DMesh(shape).isEmpty());
    }

    void awkwardLinesAreClosedToo_data()
    {
        QTest::addColumn<QList<QVector3D>>("points");
        QTest::addColumn<QList<float>>("radii");
        QTest::newRow("a tip of 0") << QList<QVector3D>{{0, 0, 0}, {0, 50, 0}} << QList<float>{10, 0};
        QTest::newRow("a point twice") << QList<QVector3D>{{0, 0, 0}, {0, 50, 0}, {0, 50, 0}, {0, 90, 0}} << QList<float>{10, 8, 8, 5};
        QTest::newRow("too few radii") << QList<QVector3D>{{0, 0, 0}, {0, 50, 0}, {0, 90, 9}} << QList<float>{10, 8};
        QTest::newRow("short after long") << QList<QVector3D>{{0, 0, 0}, {0, 200, 0}, {5, 204, 0}, {5, 300, 0}} << QList<float>{6, 5, 5, 4};
        QTest::newRow("back the way it came") << QList<QVector3D>{{0, 0, 0}, {0, 50, 0}, {0, 0, 0}} << QList<float>{5};
    }
    void awkwardLinesAreClosedToo()
    {
        QFETCH(QList<QVector3D>, points);
        QFETCH(QList<float>, radii);
        for (bool flat : {false, true}) {
            Limb3DShape shape;
            shape.points = points;
            shape.radii = radii;
            shape.flatStart = shape.flatEnd = flat;
            const Limb3DMesh mesh = buildLimb3DMesh(shape);
            QVERIFY(!mesh.isEmpty());
            QCOMPARE(gap(mesh), QString());
            for (const QVector3D &p : mesh.positions)
                QVERIFY(std::isfinite(p.x()) && std::isfinite(p.y()) && std::isfinite(p.z()));
            for (const QVector3D &n : mesh.normals)
                QVERIFY(std::isfinite(n.x()) && n.length() < 1.01f);
        }
    }

    void countsItsTriangles()
    {
        Limb3dGeometry geometry;
        geometry.setPoints(trunk().points);
        geometry.setRadii(trunk().radii);
        // Four sections of 6 rings, two round ends of 4, 16 corners, and the tips
        QCOMPARE(geometry.triangles(), 2 * 16 * (4 * 6 + 2 * 4 - 1));
        geometry.setCorners(8);
        geometry.setRings(3);
        QCOMPARE(geometry.triangles(), 2 * 8 * (4 * 3 + 2 * 2 - 1));
        geometry.setCorners(1);
        QCOMPARE(geometry.corners(), 3);
    }

    // Nothing is drawn here, and it is made when a picture is
    void isMadeWithoutAPictureOnRequest()
    {
        Limb3dGeometry geometry;
        geometry.setPoints(trunk().points);
        geometry.setRadii(trunk().radii);
        QVERIFY(geometry.indexData().isEmpty());
        QVERIFY(QMetaObject::invokeMethod(&geometry, "buildNow"));
        QCOMPARE(geometry.indexData().size(), qsizetype(geometry.triangles()) * 3 * 4);
        geometry.setCorners(8);
        geometry.buildNow();
        QCOMPARE(geometry.indexData().size(), qsizetype(geometry.triangles()) * 3 * 4);
    }

    void saysWhatDoesNotFit()
    {
        Limb3dGeometry geometry;
        geometry.setRadii({5, 5, 5});
        geometry.setPoints({{0, 0, 0}, {0, 10, 0}});
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Limb3D: 3 radii for 2 points"));
        QCoreApplication::processEvents();
        QTest::failOnWarning(QRegularExpression("Limb3D"));
        // The one after the other, as QML sets them: no mistake
        geometry.setPoints({{0, 0, 0}, {0, 10, 0}, {0, 20, 0}, {0, 30, 0}});
        geometry.setRadii({5, 5, 5, 5});
        QCoreApplication::processEvents();
    }

    void saysWhyNothingIsDrawn_data()
    {
        QTest::addColumn<QList<QVector3D>>("points");
        QTest::addColumn<QList<float>>("radii");
        QTest::addColumn<QList<QVector3D>>("bend");
        QTest::addColumn<QString>("says");
        const QList<QVector3D> line{{0, 0, 0}, {0, 50, 0}, {0, 90, 0}};
        const float none = float(qQNaN()), endless = float(qInf());
        QTest::newRow("a bend that is none") << line << QList<float>{5} << QList<QVector3D>{{0, 0, 0}, {none, 0, 0}} << "bend\\[1\\] is not a number";
        QTest::newRow("an endless point") << QList<QVector3D>{{0, 0, 0}, {0, endless, 0}} << QList<float>{5} << QList<QVector3D>{} << "points\\[1\\] is not a number";
        QTest::newRow("a radius that is none") << line << QList<float>{none, 5, 5} << QList<QVector3D>{} << "radii\\[0\\] is not a number";
        QTest::newRow("no thickness") << line << QList<float>{0, 0, 0} << QList<QVector3D>{} << "no radius is above 0";
        QTest::newRow("no length") << QList<QVector3D>{{1, 2, 3}, {1, 2, 3}} << QList<float>{5} << QList<QVector3D>{} << "all points are in one place";
        QTest::newRow("one point") << QList<QVector3D>{{1, 2, 3}} << QList<float>{5} << QList<QVector3D>{} << "one point is no line";
        QTest::newRow("no radii") << line << QList<float>{} << QList<QVector3D>{} << "'radii' is missing";
    }
    void saysWhyNothingIsDrawn()
    {
        QFETCH(QList<QVector3D>, points);
        QFETCH(QList<float>, radii);
        QFETCH(QList<QVector3D>, bend);
        QFETCH(QString, says);
        QVERIFY(buildLimb3DMesh({points, radii, bend}).isEmpty());
        Limb3dGeometry geometry;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Limb3D: " + says + ".* - nothing drawn"));
        geometry.setPoints(points);
        geometry.setRadii(radii);
        geometry.setBend(bend);
        QCoreApplication::processEvents();
        // Once, also when it is right in between, as in every step of a walk
        QTest::failOnWarning(QRegularExpression("Limb3D"));
        geometry.setPoints({{0, 0, 0}, {0, 50, 0}, {0, 90, 0}});
        geometry.setRadii({5});
        geometry.setBend({});
        QCoreApplication::processEvents();
        geometry.setPoints(points);
        geometry.setRadii(radii);
        geometry.setBend(bend);
        QCoreApplication::processEvents();
    }

    void isMadeInAFractionOfAPicture()
    {
        Limb3DShape shape = trunk();
        shape.bend = {{20, 0, 0}, {20, 0, 0}, {20, 0, 0}, {20, 0, 0}};
        QBENCHMARK { buildLimb3DMesh(shape); }
    }
};

QTEST_MAIN(TstLimb3DGeometry)
#include "tst_limb3dgeometry.moc"
