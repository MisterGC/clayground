// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Solid bodies from tests/data/solids.dxf, made by make_solids.py (#855): each
// is closed, turned the right way out, and as large as it is calculated to be.
// Qt Core alone - no window, no QML.

#include "body.h"
#include "dxfreader.h"
#include "triangulation.h"

#include <QHash>
#include <QTest>

#include <cmath>
#include <functional>

using namespace Clayground::Cad;

namespace {

constexpr double kPi = 3.14159265358979323846;

QString data(const char *name)
{
    return QStringLiteral(CLAY_CAD_TEST_DATA "/") + QLatin1String(name);
}

struct Measure
{
    double volume = 0;
    double area = 0;
    // Edges of a triangle without exactly one partner that runs back
    int open = 0;
};

Measure measure(const Mesh &m)
{
    Measure out;
    QHash<quint64, int> edges;
    auto at = [&](quint32 i) { return &m.positions[size_t(i) * 3]; };
    const float *o = at(0);
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const quint32 *c = &m.indices[t];
        for (int k = 0; k < 3; ++k) {
            edges[quint64(c[k]) << 32 | c[(k + 1) % 3]] += 1;
            edges[quint64(c[(k + 1) % 3]) << 32 | c[k]] += 0;
        }
        double p[3][3];
        for (int k = 0; k < 3; ++k)
            for (int a = 0; a < 3; ++a)
                p[k][a] = double(at(c[k])[a]) - double(o[a]);
        double n[3];
        for (int a = 0; a < 3; ++a) {
            const int b = (a + 1) % 3, d = (a + 2) % 3;
            n[a] = (p[1][b] - p[0][b]) * (p[2][d] - p[0][d])
                   - (p[1][d] - p[0][d]) * (p[2][b] - p[0][b]);
        }
        out.area += std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 2;
        out.volume += (p[0][0] * n[0] + p[0][1] * n[1] + p[0][2] * n[2]) / 6;
    }
    for (int uses : std::as_const(edges))
        out.open += uses != 1;
    return out;
}

double integral(const std::function<double(double)> &f, double a, double b)
{
    const int n = 20000;
    double sum = 0;
    for (int i = 0; i < n; ++i)
        sum += f(a + (b - a) * (i + 0.5) / n);
    return sum * (b - a) / n;
}

// A rod of radius R and length L with one of radius r that leaves it at an
// angle and ends `reach` from its middle: the volume, and the round faces
struct Tee
{
    double R, r, L, reach, lean;

    double volume() const
    {
        return kPi * R * R * L + integral([this](double y) {
            return 2 * std::sqrt(std::max(0.0, r * r - y * y))
                   * (reach - std::sqrt(std::max(0.0, R * R - y * y)) / std::cos(lean));
        }, -r, r);
    }
    double sides() const
    {
        const double cutOut = integral([this](double y) {
            return 2 * std::sqrt(r * r - y * y) / std::cos(lean) * R / std::sqrt(R * R - y * y);
        }, -r, r);
        const double branch = integral([this](double t) {
            const double y = r * std::cos(t);
            return r * (reach - std::sqrt(std::max(0.0, R * R - y * y)) / std::cos(lean));
        }, 0, 2 * kPi);
        return 2 * kPi * R * L - cutOut + branch;
    }
};

void addTee(const char *name, double R, double Ri, double r, double ri, double L, double reach,
            double lean = 0, double scale = 1)
{
    const Tee outer{R, r, L, reach, lean};
    double volume = outer.volume(), area = outer.sides() + 2 * kPi * R * R + kPi * r * r;
    if (Ri > 0) {
        const Tee inner{Ri, ri, L, reach, lean};
        volume -= inner.volume();
        area += inner.sides() - 2 * kPi * Ri * Ri - kPi * ri * ri;
    }
    QTest::newRow(name) << volume * scale * scale * scale << area * scale * scale;
}

// A ring whose tube r is wider than its middle R, turned around z, up to the
// height `top` or to its pole
void addSpindle(const char *name, double R, double r, double top)
{
    const double pole = std::sqrt(r * r - R * R);
    const bool cut = top < pole;
    const double end = cut ? top : pole;
    auto radius = [=](double z) { return R + std::sqrt(std::max(0.0, r * r - z * z)); };
    // By the angle around the tube, as the radius of an apple has no slope
    // at its widest
    const double low = -std::acos(-R / r), high = cut ? std::asin(top / r) : -low;
    double volume = 0, area = 0;
    volume = integral([=](double v) {
        const double rho = R + r * std::cos(v);
        return kPi * rho * rho * r * std::cos(v);
    }, low, high);
    area = integral([=](double v) { return 2 * kPi * (R + r * std::cos(v)) * r; }, low, high);
    if (cut)
        area += kPi * radius(end) * radius(end);
    QTest::newRow(name) << volume << area;
}

// A rod with a hole across it, `off` beside its middle
void addDrilled(const char *name, double R, double r, double L, double off)
{
    const double hole = integral([=](double y) {
        return 2 * std::sqrt(r * r - y * y) * 2 * std::sqrt(R * R - (y + off) * (y + off));
    }, -r, r);
    const double cutOut = integral([=](double y) {
        return 2 * std::sqrt(r * r - y * y) * R / std::sqrt(R * R - (y + off) * (y + off));
    }, -r, r);
    const double bore = integral([=](double t) {
        const double y = r * std::cos(t) + off;
        return r * 2 * std::sqrt(R * R - y * y);
    }, 0, 2 * kPi);
    QTest::newRow(name) << kPi * R * R * L - hole
                        << 2 * kPi * R * R + 2 * kPi * R * L - 2 * cutOut + bore;
}

} // namespace

class TstSolidBodies : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void closed_and_of_the_calculated_size_data();
    void closed_and_of_the_calculated_size();
    void closed_at_the_default_tolerance_data() { closed_and_of_the_calculated_size_data(); }
    void closed_at_the_default_tolerance();
    void every_body_of_the_file_is_tested();
    void a_part_of_its_own();
    void round_faces_follow_the_tolerance();
    void a_body_too_large_for_the_tolerance_is_read_coarser();
    void an_outline_on_a_closed_surface_is_cut_all_the_way_round();

private:
    const Mesh *meshOn(const Drawing &d, const QString &layer) const;
    Drawing fine_, coarse_;
    int rows_ = 0;
};

void TstSolidBodies::initTestCase()
{
    ReadOptions options;
    options.tolerance = 0.001;
    ReadResult fine = readDxfFile(data("solids.dxf"), options);
    QVERIFY2(fine.ok, qPrintable(fine.error));
    fine_ = std::move(fine.drawing);
    ReadResult coarse = readDxfFile(data("solids.dxf"));
    QVERIFY2(coarse.ok, qPrintable(coarse.error));
    coarse_ = std::move(coarse.drawing);
}

const Mesh *TstSolidBodies::meshOn(const Drawing &d, const QString &layer) const
{
    const int i = d.layerIndex(layer);
    for (const Placed &p : d.placed)
        if (p.layer == i && p.mesh >= 0)
            return &d.meshes[size_t(p.mesh)];
    return nullptr;
}

void TstSolidBodies::closed_and_of_the_calculated_size_data()
{
    QTest::addColumn<double>("volume");
    QTest::addColumn<double>("area");
    const double pi = kPi, s10 = std::sqrt(10.0), s3 = std::sqrt(3.0);

    QTest::newRow("box") << 24.0 << 52.0;
    // Twice as large through its placement
    QTest::newRow("profile") << 56.0 * 8 << 142.0 * 4;
    QTest::newRow("plate") << 43.5 << 87 + 32 + 14 + 3 + 2 * std::hypot(1.5, 3.0);

    QTest::newRow("wedge with loose planes") << 3.0 << 6 + 5 + std::sqrt(13.0);
    QTest::newRow("drilled plate") << 59 - 2 * pi << 2 * (59 - 2 * pi) + 32 + 4 * pi + 4;
    QTest::newRow("rod") << 5 * pi << 12 * pi;
    QTest::newRow("rod with a seam") << 5 * pi << 12 * pi;
    const double around = integral([](double t) {
        return std::hypot(2 * std::sin(t), std::cos(t));
    }, 0, 2 * pi);
    QTest::newRow("flat rod") << 6 * pi << 4 * pi + 3 * around;
    QTest::newRow("cut cone") << 7 * pi << 5 * pi + 3 * pi * s10;
    QTest::newRow("cone") << pi << pi + pi * s10;
    QTest::newRow("cone without a tip outline") << pi << pi + pi * s10;
    QTest::newRow("half cone") << pi / 2 << pi / 2 + pi * s10 / 2 + 3;
    QTest::newRow("half cone with a tip edge") << pi / 2 << pi / 2 + pi * s10 / 2 + 3;
    QTest::newRow("slit cone") << 7 * pi << 5 * pi + 3 * pi * s10;
    QTest::newRow("pipe") << 6 * pi * 0.36 << 2 * pi * 1.8 * 6 + 2 * pi * 0.36;
    const double thin = 1 - 0.995 * 0.995;
    QTest::newRow("thin pipe") << 6 * pi * thin << 2 * pi * 1.995 * 6 + 2 * pi * thin;
    QTest::newRow("half pipe") << 2 * pi * 0.51 << pi * 1.7 * 4 + pi * 0.51 + 2.4;
    QTest::newRow("flange") << pi * (25 - 4 - 1.28) + pi * 0.5 * 22.75 - 6 * pi
                            << 10 * pi + 6.4 * pi + 10 * pi + pi * 5.5 * std::hypot(1.5, 0.5)
                                   + pi * (21 - 1.28) + pi * (16 - 1.28) + pi * 2.25;

    QTest::newRow("ball") << 32 * pi / 3 << 16 * pi;
    // The inner face counts as area too
    QTest::newRow("hollow ball") << 4 * pi / 3 * (8 - 3.375) << 4 * pi * 6.25;
    QTest::newRow("tank") << 12 * pi + 16 * pi / 3 << 24 * pi;
    QTest::newRow("bead") << 4 * pi / 3 * 3 * s3 << 8 * pi * s3 + 4 * pi * s3;
    QTest::newRow("ring") << 10 * pi * pi << 20 * pi * pi;
    addSpindle("apple", 1, 2, 2);
    addSpindle("lemon", -1, 2, 2);
    addSpindle("cut apple", 1, 2, 1.2);
    // A quarter disc of the tube, turned around the axis
    QTest::newRow("fillet") << 1.2 * (3 * pi / 4 + 1 / 3.0)
                            << 1.2 * (3 * pi / 2 + 1) + 1.2 * (16 - 9) / 2 + 3.6 + pi / 2;
    QTest::newRow("elbow") << pi * 0.36 * 2.5 * pi << 3.6 * pi * 2.5 * pi + 0.72 * pi;
    QTest::newRow("long bend") << pi * 0.36 * 7.5 * pi << 3.6 * pi * 7.5 * pi + 0.72 * pi;
    QTest::newRow("small bend") << pi * 1.25 * pi * 8 << (2 * pi * 1.25 * pi + 2 * pi) * 4;
    QTest::newRow("knob") << 10 * pi + 1.125 * pi + 2 * pi * (1.5 * pi / 16 + 0.125 / 3)
                          << 4 * pi + 10 * pi + 2.25 * pi + 2 * pi * (0.375 * pi + 0.25);
    QTest::newRow("rounded box") << 6 + 11 + 1.5 * pi + pi / 6 << 22 + 7 * pi;

    addTee("branch", 2, 1.8, 1, 0.8, 10, 5);
    addTee("solid branch", 2, 0, 1, 0, 10, 5);
    addTee("leaning branch", 2, 1.8, 1, 0.8, 12, 6, pi / 4, 2);
    addTee("wide branch", 2, 1.8, 1.9, 1.7, 10, 5);
    addTee("equal branch", 1, 0, 1, 0, 6, 3);
    addDrilled("drilled rod", 2, 1, 6, 0);
    addDrilled("rod drilled beside its middle", 2, 0.5, 6, 1.3);
}

void TstSolidBodies::closed_and_of_the_calculated_size()
{
    QFETCH(double, volume);
    QFETCH(double, area);
    ++rows_;
    const Mesh *m = meshOn(fine_, QString::fromLatin1(QTest::currentDataTag()));
    QVERIFY(m);
    const Measure is = measure(*m);
    QCOMPARE(is.open, 0);
    // A body turned inside out would have a volume below 0. The issue asks
    // for 1 %; this tolerance gives a good deal more.
    QVERIFY2(std::abs(is.volume / volume - 1) < 0.004,
             qPrintable(QStringLiteral("volume %1 for %2").arg(is.volume).arg(volume)));
    QVERIFY2(std::abs(is.area / area - 1) < 0.002,
             qPrintable(QStringLiteral("area %1 for %2").arg(is.area).arg(area)));
}

void TstSolidBodies::closed_at_the_default_tolerance()
{
    QFETCH(double, volume);
    const Mesh *m = meshOn(coarse_, QString::fromLatin1(QTest::currentDataTag()));
    QVERIFY(m);
    const Measure is = measure(*m);
    QCOMPARE(is.open, 0);
    QVERIFY2(std::abs(is.volume / volume - 1) < 0.05,
             qPrintable(QStringLiteral("volume %1 for %2").arg(is.volume).arg(volume)));
}

void TstSolidBodies::every_body_of_the_file_is_tested()
{
    QCOMPARE(int(fine_.parts.size()), rows_);
    QVERIFY(fine_.unknownEntities.isEmpty());
    QVERIFY2(fine_.warnings.isEmpty(), qPrintable(fine_.warnings.join(QLatin1Char('\n'))));
}

void TstSolidBodies::a_part_of_its_own()
{
    for (const Part &p : fine_.parts) {
        QCOMPARE(p.name, QStringLiteral("3DSOLID"));
        QCOMPARE(p.parent, -1);
        QVERIFY(!p.handle.isEmpty());
        QVERIFY(p.complete());
        QVERIFY(p.hasExtents);
    }
    const Part &box = fine_.parts[0];
    QCOMPARE(fine_.layers[size_t(box.layer)].name, QStringLiteral("box"));
    QCOMPARE(box.extentsMin.x, 0.0);
    QCOMPARE(box.extentsMax.z, 4.0);
    QCOMPARE(box.position.y, 1.5);
}

void TstSolidBodies::round_faces_follow_the_tolerance()
{
    // 23 sides to a circle by default: 23 for each end less two, and two
    // for each side
    QCOMPARE(meshOn(coarse_, QStringLiteral("rod"))->triangleCount(), 2 * 21 + 2 * 23);
    const int sides = curveSegments(1.0, 2 * kPi, 0.001);
    QCOMPARE(meshOn(fine_, QStringLiteral("rod"))->triangleCount(), 2 * (sides - 2) + 2 * sides);
}

void TstSolidBodies::a_body_too_large_for_the_tolerance_is_read_coarser()
{
    ReadOptions options;
    options.tolerance = 1e-5;
    options.maxBodyTriangles = 100000;
    const ReadResult r = readDxfFile(data("solids.dxf"), options);
    QVERIFY(r.ok);
    const Mesh *ring = meshOn(r.drawing, QStringLiteral("ring"));
    QVERIFY(ring);
    QCOMPARE(ring->triangleCount(), meshOn(coarse_, QStringLiteral("ring"))->triangleCount());
    QCOMPARE(measure(*ring).open, 0);
    // A box is as fine as can be; a rod still fits
    QCOMPARE(meshOn(r.drawing, QStringLiteral("box"))->triangleCount(), 12);
    QVERIFY(meshOn(r.drawing, QStringLiteral("rod"))->triangleCount() > 1000);
    QVERIFY(r.drawing.unknownEntities.isEmpty());
    QVERIFY(r.drawing.warnings.join(QLatin1Char(' ')).contains(
        QLatin1String("too large for the tolerance")));
}

void TstSolidBodies::an_outline_on_a_closed_surface_is_cut_all_the_way_round()
{
    // A band with a hole that reaches past where the angle begins again
    constexpr qint64 span = Triangulation::kSpan;
    Triangulation cut(span, 0, 1.0, 1.0);
    cut.band(span / 8, span * 7 / 8, 3);
    auto outline = [&](std::vector<Triangulation::Point> points, int turns) {
        std::vector<Triangulation::Corner> corners;
        for (const auto &p : points)
            corners.push_back(cut.insert(p));
        corners.push_back(corners.front());
        corners.back().sx += turns;
        for (size_t k = 0; k + 1 < corners.size(); ++k)
            if (!cut.constrain(corners[k], corners[k + 1]))
                return false;
        return true;
    };
    std::vector<Triangulation::Point> low, high;
    for (int k = 0; k < 12; ++k) {
        low.push_back({span * k / 12, span / 4});
        high.push_back({span * (11 - k) / 12, span * 3 / 4});
    }
    QVERIFY(outline(low, 1));
    QVERIFY(outline(high, -1));
    const qint64 r = span / 16;
    QVERIFY(outline({{-r, span / 2}, {0, span / 2 + r}, {r, span / 2}, {0, span / 2 - r}}, 0));
    QVERIFY(cut.classify(Triangulation::Rule::FromBorder));

    // The area wanted, whichever frame a triangle is in
    double area = 0;
    for (int t = 0; t < cut.triangleCount(); ++t) {
        if (!cut.wanted(t))
            continue;
        const auto a = cut.at(cut.corner(t, 0)), b = cut.at(cut.corner(t, 1)),
                   c = cut.at(cut.corner(t, 2));
        const double twice = double(b.x - a.x) * double(c.y - a.y)
                             - double(b.y - a.y) * double(c.x - a.x);
        QVERIFY(twice > 0);
        area += twice / 2;
    }
    const double band = double(span) * double(span) / 2, hole = 2.0 * double(r) * double(r);
    QVERIFY(std::abs(area / (band - hole) - 1) < 1e-6);

    // An outline that crosses another is refused, not drawn somehow
    QVERIFY(!outline({{r / 2, span / 2}, {span / 3, span / 2 + 7}, {span / 3, span / 3}}, 0));
}

QTEST_APPLESS_MAIN(TstSolidBodies)
#include "tst_solid_bodies.moc"
