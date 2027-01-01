// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "rayindex.h"
#include "vec3.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace Clayground::Cad {

namespace {

constexpr quint32 kLeaf = 4;
constexpr float kFar = std::numeric_limits<float>::max();

BoxTree::Box nothing() { return {{kFar, kFar, kFar}, {-kFar, -kFar, -kFar}}; }

void grow(BoxTree::Box &box, const BoxTree::Box &by)
{
    for (int i = 0; i < 3; ++i) {
        box.low[i] = std::min(box.low[i], by.low[i]);
        box.high[i] = std::max(box.high[i], by.high[i]);
    }
}

// A little larger than asked for: what is rounded to 32 bits on the way must
// not leave its box
void growTo(BoxTree::Box &box, const Vec3 &p)
{
    const double v[3] = {p.x, p.y, p.z};
    for (int i = 0; i < 3; ++i) {
        const float f = float(qBound(-double(kFar), v[i], double(kFar)));
        box.low[i] = std::min(box.low[i], std::nextafter(f, -kFar));
        box.high[i] = std::max(box.high[i], std::nextafter(f, kFar));
    }
}

Vec3 cornerOf(const Mesh &m, quint32 i)
{
    const float *p = m.positions.data() + size_t(i) * 3;
    return {p[0], p[1], p[2]};
}

// The way without the point that is added
Vec3 turned(const Affine &a, const Vec3 &v)
{
    return {a.m[0][0] * v.x + a.m[0][1] * v.y + a.m[0][2] * v.z,
            a.m[1][0] * v.x + a.m[1][1] * v.y + a.m[1][2] * v.z,
            a.m[2][0] * v.x + a.m[2][1] * v.y + a.m[2][2] * v.z};
}

// False for a place that makes a shape flat
bool invert(const Affine &a, Affine *out)
{
    const double d = a.determinant();
    if (!std::isfinite(1.0 / d))
        return false;
    const auto &m = a.m;
    auto &o = out->m;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) {
            const int r1 = (c + 1) % 3, r2 = (c + 2) % 3, c1 = (r + 1) % 3, c2 = (r + 2) % 3;
            o[r][c] = (m[r1][c1] * m[r2][c2] - m[r1][c2] * m[r2][c1]) / d;
        }
    for (auto &row : o)
        row[3] = -(row[0] * m[0][3] + row[1] * m[1][3] + row[2] * m[2][3]);
    return true;
}

// How far along `way` the ray meets the triangle, from either side, or below 0
double meets(const Vec3 &from, const Vec3 &way, const Vec3 &a, const Vec3 &b, const Vec3 &c)
{
    const Vec3 ab = sub(b, a), ac = sub(c, a), p = cross(way, ac);
    const double det = dot(ab, p);
    if (det == 0 || !std::isfinite(1 / det))
        return -1;
    const Vec3 s = sub(from, a), q = cross(s, ab);
    const double u = dot(s, p) / det, v = dot(way, q) / det;
    // So much over the edge that none is missed between two triangles
    constexpr double kOver = 1e-9;
    if (!(u >= -kOver && v >= -kOver && u + v <= 1 + kOver))
        return -1;
    return dot(ac, q) / det;
}

} // namespace

void BoxTree::build(const std::vector<Box> &boxes)
{
    nodes_.clear();
    order_.resize(boxes.size());
    std::iota(order_.begin(), order_.end(), 0u);
    if (boxes.empty())
        return;
    nodes_.reserve(boxes.size() / kLeaf * 2 + 2);
    struct Open
    {
        quint32 node, from, to;
    };
    std::vector<Open> open{{0, 0, quint32(boxes.size())}};
    nodes_.emplace_back();
    while (!open.empty()) {
        const Open at = open.back();
        open.pop_back();
        Box box = nothing(), middles = nothing();
        const auto middle = [&](quint32 i, int axis) {
            return boxes[i].low[axis] / 2 + boxes[i].high[axis] / 2;
        };
        for (quint32 i = at.from; i < at.to; ++i) {
            grow(box, boxes[order_[i]]);
            for (int axis = 0; axis < 3; ++axis) {
                const float m = middle(order_[i], axis);
                middles.low[axis] = std::min(middles.low[axis], m);
                middles.high[axis] = std::max(middles.high[axis], m);
            }
        }
        nodes_[at.node].box = box;
        if (at.to - at.from <= kLeaf) {
            nodes_[at.node].first = at.from;
            nodes_[at.node].count = at.to - at.from;
            continue;
        }
        int axis = 0;
        for (int i = 1; i < 3; ++i)
            if (middles.high[i] - middles.low[i] > middles.high[axis] - middles.low[axis])
                axis = i;
        // Halves, also where everything has one middle
        const quint32 half = at.from + (at.to - at.from) / 2;
        std::nth_element(order_.begin() + at.from, order_.begin() + half, order_.begin() + at.to,
                         [&](quint32 a, quint32 b) { return middle(a, axis) < middle(b, axis); });
        const quint32 first = quint32(nodes_.size());
        nodes_[at.node].first = first;
        nodes_.emplace_back();
        nodes_.emplace_back();
        open.push_back({first, at.from, half});
        open.push_back({first + 1, half, at.to});
    }
}

// How far the ray is when it enters the box, or infinity when it does not
double BoxTree::enters(const Box &box, const Vec3 &from, const Vec3 &inverse, double reach)
{
    const double f[3] = {from.x, from.y, from.z}, inv[3] = {inverse.x, inverse.y, inverse.z};
    double in = 0, out = reach;
    for (int i = 0; i < 3; ++i) {
        double a = (box.low[i] - f[i]) * inv[i], b = (box.high[i] - f[i]) * inv[i];
        // 0 times infinity: along the side of the box, and so within it
        if (std::isnan(a) || std::isnan(b))
            continue;
        if (a > b)
            std::swap(a, b);
        in = std::max(in, a);
        out = std::min(out, b);
    }
    return in <= out ? in : std::numeric_limits<double>::infinity();
}

template<typename Visit>
void BoxTree::cast(const Vec3 &from, const Vec3 &direction, double &reach, const Visit &visit) const
{
    if (nodes_.empty())
        return;
    const Vec3 inverse{1 / direction.x, 1 / direction.y, 1 / direction.z};
    struct Open
    {
        quint32 node;
        double at;
    };
    // One of a pair waits while the other is gone into, and there are no more
    // than 32 levels
    Open open[40];
    int n = 0;
    if (const double at = enters(nodes_[0].box, from, inverse, reach); std::isfinite(at))
        open[n++] = {0, at};
    while (n > 0) {
        const Open next = open[--n];
        if (next.at > reach)
            continue;
        const Node &node = nodes_[next.node];
        if (node.count > 0) {
            for (quint32 i = node.first; i < node.first + node.count; ++i)
                visit(order_[i]);
            continue;
        }
        Open a{node.first, enters(nodes_[node.first].box, from, inverse, reach)};
        Open b{node.first + 1, enters(nodes_[node.first + 1].box, from, inverse, reach)};
        if (a.at < b.at)
            std::swap(a, b);
        if (std::isfinite(a.at))
            open[n++] = a;
        if (std::isfinite(b.at))
            open[n++] = b;
    }
}

RayIndex::RayIndex(std::shared_ptr<const Drawing> drawing)
    : drawing_(std::move(drawing)), shapes_(drawing_->meshes.size())
{
    const Drawing &d = *drawing_;
    std::vector<BoxTree::Box> boxes;
    for (size_t i = 0; i < d.placed.size(); ++i) {
        const Placed &p = d.placed[i];
        if (p.mesh < 0 || d.meshes[size_t(p.mesh)].indices.size() < 3)
            continue;
        const Mesh &m = d.meshes[size_t(p.mesh)];
        BoxTree &shape = shapes_[size_t(p.mesh)];
        if (shape.empty()) {
            std::vector<BoxTree::Box> triangles(m.indices.size() / 3, nothing());
            for (size_t k = 0; k < triangles.size() * 3; ++k)
                growTo(triangles[k / 3], cornerOf(m, m.indices[k]));
            shape.build(triangles);
        }
        const Affine *at = d.moved(p);
        BoxTree::Box box = shape.box();
        if (at) {
            box = nothing();
            for (int corner = 0; corner < 8; ++corner) {
                const BoxTree::Box &own = shape.box();
                growTo(box, at->map({corner & 1 ? own.high[0] : own.low[0],
                                     corner & 2 ? own.high[1] : own.low[1],
                                     corner & 4 ? own.high[2] : own.low[2]}));
            }
        }
        boxes.push_back(box);
        placed_.push_back(quint32(i));
    }
    places_.build(boxes);
}

std::optional<RayIndex::Hit> RayIndex::cast(const Vec3 &from, const Vec3 &direction, double length,
                                            const std::vector<bool> &hidden) const
{
    if (!finite(from) || !finite(direction) || !(len(direction) > 0) || !(length > 0))
        return std::nullopt;
    const Drawing &d = *drawing_;
    std::optional<Hit> best;
    double reach = length;
    places_.cast(from, direction, reach, [&](quint32 entry) {
        const Placed &p = d.placed[placed_[entry]];
        if (size_t(p.layer) < hidden.size() && hidden[size_t(p.layer)])
            return;
        const Mesh &m = d.meshes[size_t(p.mesh)];
        // Into the shape's own positions. The way is not made length 1 there, so
        // distances along it stay the same.
        const Affine *at = d.moved(p);
        Affine back;
        if (at && !invert(*at, &back))
            return;
        const Vec3 start = at ? back.map(from) : from, way = at ? turned(back, direction) : direction;
        shapes_[size_t(p.mesh)].cast(start, way, reach, [&](quint32 t) {
            const Vec3 a = cornerOf(m, m.indices[size_t(t) * 3]);
            const Vec3 b = cornerOf(m, m.indices[size_t(t) * 3 + 1]);
            const Vec3 c = cornerOf(m, m.indices[size_t(t) * 3 + 2]);
            const double far = meets(start, way, a, b, c);
            if (!(far >= 0 && far < reach))
                return;
            reach = far;
            Hit hit;
            hit.distance = far;
            hit.placed = int(placed_[entry]);
            hit.at = add(from, mul(direction, far));
            // What stands straight on a face still does after the transpose of
            // the way back
            Vec3 n = cross(sub(b, a), sub(c, a));
            if (at)
                n = {back.m[0][0] * n.x + back.m[1][0] * n.y + back.m[2][0] * n.z,
                     back.m[0][1] * n.x + back.m[1][1] * n.y + back.m[2][1] * n.z,
                     back.m[0][2] * n.x + back.m[1][2] * n.y + back.m[2][2] * n.z};
            n = normed(n);
            hit.normal = dot(n, direction) > 0 ? mul(n, -1) : n;
            best = hit;
        });
    });
    return best;
}

} // namespace Clayground::Cad
