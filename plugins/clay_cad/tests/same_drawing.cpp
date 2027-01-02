// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// same_drawing <one.dxf> <other.dxf>: whether the reader finds the same in both
// (#856). For files that a script writes again: the sine of an angle can differ
// in its last digit from one computer to the next, and with it the bytes. Exit 0
// when they are the same, 1 with the first difference.

#include "dxfreader.h"

#include <QFile>

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace Clayground::Cad;

namespace {

bool near(double a, double b) { return std::abs(a - b) <= 1e-6 * std::max({1.0, std::abs(a), std::abs(b)}); }
bool near(const Vec3 &a, const Vec3 &b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z); }

QString difference(const Drawing &a, const Drawing &b)
{
    if (a.unitCode != b.unitCode || a.layers.size() != b.layers.size())
        return QStringLiteral("the unit or the number of layers");
    for (size_t i = 0; i < a.layers.size(); ++i)
        if (a.layers[i].name != b.layers[i].name || a.layers[i].color != b.layers[i].color)
            return QStringLiteral("layer %1").arg(i);
    if (a.parts.size() != b.parts.size() || a.placed.size() != b.placed.size())
        return QStringLiteral("%1 and %2 parts, %3 and %4 shapes").arg(a.parts.size()).arg(b.parts.size())
            .arg(a.placed.size()).arg(b.placed.size());
    for (size_t i = 0; i < a.parts.size(); ++i) {
        const Part &p = a.parts[i], &q = b.parts[i];
        if (p.name != q.name || p.layer != q.layer || p.color != q.color || p.parent != q.parent
            || p.attributes != q.attributes || p.missing != q.missing || !near(p.position, q.position)
            || !near(p.extentsMin, q.extentsMin) || !near(p.extentsMax, q.extentsMax))
            return QStringLiteral("part %1, %2 and %3").arg(i).arg(p.name, q.name);
    }
    for (size_t i = 0; i < a.placed.size(); ++i) {
        const Placed &p = a.placed[i], &q = b.placed[i];
        if (p.part != q.part || p.layer != q.layer || p.color != q.color || (p.mesh < 0) != (q.mesh < 0))
            return QStringLiteral("shape %1").arg(i);
    }
    // Where corners are as far from each other as can be, either way to cut a face
    // is right, so the number of triangles is not held to the last one
    if (std::abs(a.triangleCount() - b.triangleCount()) > a.triangleCount() / 1000
        || a.segmentCount() != b.segmentCount())
        return QStringLiteral("%1 and %2 triangles, %3 and %4 pieces of lines").arg(a.triangleCount())
            .arg(b.triangleCount()).arg(a.segmentCount()).arg(b.segmentCount());
    if (a.unknownEntities != b.unknownEntities || a.warnings != b.warnings)
        return QStringLiteral("what is not read");
    return {};
}

} // namespace

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;
    const ReadResult one = readDxfFile(QFile::decodeName(argv[1]));
    const ReadResult other = readDxfFile(QFile::decodeName(argv[2]));
    const QString found = !one.ok ? one.error : !other.ok ? other.error : difference(one.drawing, other.drawing);
    if (!found.isEmpty())
        std::fprintf(stderr, "not the same: %s\n", qPrintable(found));
    return found.isEmpty() ? 0 : 1;
}
