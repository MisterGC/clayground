// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "triangulation.h"

#include <algorithm>
#include <cmath>

namespace Clayground::Cad {

namespace {

constexpr int kNext[3] = {1, 2, 0};
constexpr int kPrevious[3] = {2, 0, 1};

// Steps along the pieces of all outlines; some seconds of them at most
constexpr qint64 kMostSteps = 100000000;

qint64 floorDiv(qint64 a, qint64 b)
{
    const qint64 q = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

bool sameCorner(const Triangulation::Corner &a, const Triangulation::Corner &b)
{
    return a.point == b.point && a.sx == b.sx && a.sy == b.sy;
}

} // namespace

Triangulation::Triangulation(qint64 periodX, qint64 periodY, double weightX, double weightY)
    : px_(periodX), py_(periodY), wx_(weightX), wy_(weightY)
{
}

Triangulation::Point Triangulation::at(const Corner &c) const
{
    const Point &p = points_[size_t(c.point)];
    return {p.x + c.sx * px_, p.y + c.sy * py_};
}

int Triangulation::orient(const Point &a, const Point &b, const Point &c)
{
    const qint64 d = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    return d > 0 ? 1 : d < 0 ? -1 : 0;
}

double Triangulation::weighted(const Point &a, const Point &b) const
{
    return std::hypot(double(a.x - b.x) * wx_, double(a.y - b.y) * wy_);
}

bool Triangulation::inCircle(const Point &a, const Point &b, const Point &c, const Point &d) const
{
    const double ax = double(a.x - d.x) * wx_, ay = double(a.y - d.y) * wy_;
    const double bx = double(b.x - d.x) * wx_, by = double(b.y - d.y) * wy_;
    const double cx = double(c.x - d.x) * wx_, cy = double(c.y - d.y) * wy_;
    const double a2 = ax * ax + ay * ay, b2 = bx * bx + by * by, c2 = cx * cx + cy * cy;
    const double det = a2 * (bx * cy - cx * by) - b2 * (ax * cy - cx * ay)
                       + c2 * (ax * by - bx * ay);
    const double size = a2 * (std::abs(bx * cy) + std::abs(cx * by))
                        + b2 * (std::abs(ax * cy) + std::abs(cx * ay))
                        + c2 * (std::abs(ax * by) + std::abs(bx * ay));
    // Four points on one circle, as in every regular grid, count as not
    // inside: either diagonal is right, and none is swapped for ever
    return det > size * 1e-10;
}

void Triangulation::link(int he, int other)
{
    if (he >= 0)
        tri(he / 3).twin[he % 3] = other;
    if (other >= 0)
        tri(other / 3).twin[other % 3] = he;
}

// A corner of the neighbour across he, in the frame of he's own triangle
Triangulation::Corner Triangulation::across(int he, const Corner &c) const
{
    const int other = tri(he / 3).twin[he % 3];
    const Corner &mine = tri(he / 3).c[kNext[he % 3]];
    const Corner &theirs = tri(other / 3).c[kPrevious[other % 3]];
    return {c.point, c.sx + mine.sx - theirs.sx, c.sy + mine.sy - theirs.sy};
}

Triangulation::Corner Triangulation::opposite(int he) const
{
    const int other = tri(he / 3).twin[he % 3];
    return across(he, tri(other / 3).c[other % 3]);
}

void Triangulation::noteCorners(int t)
{
    for (int i = 0; i < 3; ++i)
        cornerOf_[size_t(tri(t).c[i].point)] = 3 * t + i;
}

int Triangulation::box(qint64 xLow, qint64 yLow, qint64 xHigh, qint64 yHigh)
{
    points_ = {{xLow, yLow}, {xHigh, yLow}, {xHigh, yHigh}, {xLow, yHigh}};
    cornerOf_.assign(4, -1);
    tris_.assign(2, {});
    tri(0).c[0] = {0, 0, 0};
    tri(0).c[1] = {1, 0, 0};
    tri(0).c[2] = {2, 0, 0};
    tri(1).c[0] = {0, 0, 0};
    tri(1).c[1] = {2, 0, 0};
    tri(1).c[2] = {3, 0, 0};
    link(1, 3 + 2);
    noteCorners(0);
    noteCorners(1);
    return 4;
}

int Triangulation::band(qint64 yLow, qint64 yHigh, int ring)
{
    points_.clear();
    for (int k = 0; k < ring; ++k)
        points_.push_back({px_ * k / ring, yLow});
    for (int k = 0; k < ring; ++k)
        points_.push_back({px_ * k / ring, yHigh});
    cornerOf_.assign(points_.size(), -1);
    tris_.assign(size_t(2 * ring), {});
    for (int k = 0; k < ring; ++k) {
        const int n = (k + 1) % ring, s = n == 0 ? 1 : 0;
        // 2k: two points below and one above; 2k + 1: one below, two above
        tri(2 * k).c[0] = {k, 0, 0};
        tri(2 * k).c[1] = {n, s, 0};
        tri(2 * k).c[2] = {ring + k, 0, 0};
        tri(2 * k + 1).c[0] = {n, s, 0};
        tri(2 * k + 1).c[1] = {ring + n, s, 0};
        tri(2 * k + 1).c[2] = {ring + k, 0, 0};
    }
    for (int k = 0; k < ring; ++k) {
        const int n = (k + 1) % ring;
        link(3 * (2 * k) + 0, 3 * (2 * k + 1) + 1);
        link(3 * (2 * k + 1) + 2, 3 * (2 * n) + 1);
    }
    for (int t = 0; t < triangleCount(); ++t)
        noteCorners(t);
    return 2 * ring;
}

int Triangulation::torus(const qint64 (&xs)[3], const qint64 (&ys)[3])
{
    points_.clear();
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            points_.push_back({xs[i], ys[j]});
    cornerOf_.assign(9, -1);
    tris_.assign(18, {});
    auto corner = [](int i, int j) { return Corner{(j % 3) * 3 + i % 3, i / 3, j / 3}; };
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 3; ++i) {
            const int t = 2 * (3 * j + i);
            tri(t).c[0] = corner(i, j);
            tri(t).c[1] = corner(i + 1, j);
            tri(t).c[2] = corner(i + 1, j + 1);
            tri(t + 1).c[0] = corner(i, j);
            tri(t + 1).c[1] = corner(i + 1, j + 1);
            tri(t + 1).c[2] = corner(i, j + 1);
        }
    }
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 3; ++i) {
            const int t = 2 * (3 * j + i);
            link(3 * t + 1, 3 * (t + 1) + 2);
            link(3 * t + 0, 3 * (2 * (3 * j + (i + 1) % 3) + 1) + 1);
            link(3 * (t + 1) + 0, 3 * (2 * (3 * ((j + 1) % 3) + i)) + 2);
        }
    }
    for (int t = 0; t < triangleCount(); ++t)
        noteCorners(t);
    return 9;
}

Triangulation::Place Triangulation::locate(Point p)
{
    int t = last_;
    // Near the triangle the walk begins at, so it does not go round and round
    const Point start = at(tri(t).c[0]);
    if (px_)
        p.x += floorDiv(start.x - p.x + px_ / 2, px_) * px_;
    if (py_)
        p.y += floorDiv(start.y - p.y + py_ / 2, py_) * py_;
    const qint64 most = 8 * qint64(tris_.size()) + 64;
    for (qint64 step = 0; step < most; ++step) {
        int zero[3], zeros = 0, out = -1;
        // A fixed first edge can lead the walk in a circle around an
        // outline; beginning with another one each time does not
        for (int k = 0; k < 3; ++k) {
            const int i = int((k + step) % 3);
            const int o = orient(at(tri(t).c[kNext[i]]), at(tri(t).c[kPrevious[i]]), p);
            if (o < 0) {
                out = i;
                break;
            }
            if (o == 0)
                zero[zeros++] = i;
        }
        if (out < 0) {
            last_ = t;
            Place place;
            place.tri = t;
            place.p = p;
            if (zeros == 0) {
                place.where = Place::Inside;
            } else if (zeros == 1) {
                place.where = Place::OnEdge;
                place.i = zero[0];
            } else {
                place.where = Place::OnCorner;
                place.i = 3 - zero[0] - zero[1];
            }
            return place;
        }
        const int other = tri(t).twin[out];
        if (other < 0)
            return {};
        const Corner &mine = tri(t).c[kNext[out]];
        const Corner &theirs = tri(other / 3).c[kPrevious[other % 3]];
        p.x += (theirs.sx - mine.sx) * px_;
        p.y += (theirs.sy - mine.sy) * py_;
        t = other / 3;
    }
    return {};
}

int Triangulation::addAt(const Place &place)
{
    const int id = pointCount();
    Corner p{id, 0, 0};
    Point own = place.p;
    if (px_) {
        p.sx = int(floorDiv(own.x, px_));
        own.x -= p.sx * px_;
    }
    if (py_) {
        p.sy = int(floorDiv(own.y, py_));
        own.y -= p.sy * py_;
    }
    points_.push_back(own);
    cornerOf_.push_back(-1);
    touched_.clear();

    struct Move { int from, to; };
    std::vector<Move> moves;
    std::vector<int> edges;
    const int t = place.tri;
    const Tri old = tri(t);
    std::vector<Tri> was;
    auto edgeOf = [&](int he) -> const Tri & {
        return he / 3 == t ? old : was[0];
    };
    auto settleMoves = [&] {
        struct Edge { int twin; bool fixed; signed char vote, uses; };
        std::vector<Edge> saved;
        for (const Move &m : moves) {
            const Tri &f = edgeOf(m.from);
            const int i = m.from % 3;
            saved.push_back({f.twin[i], f.fixed[i], f.vote[i], f.uses[i]});
        }
        for (size_t k = 0; k < moves.size(); ++k) {
            int twin = saved[k].twin;
            for (const Move &m : moves)
                if (m.from == twin) {
                    twin = m.to;
                    break;
                }
            Tri &to = tri(moves[k].to / 3);
            const int i = moves[k].to % 3;
            to.fixed[i] = saved[k].fixed;
            to.vote[i] = saved[k].vote;
            to.uses[i] = saved[k].uses;
            link(moves[k].to, twin);
            edges.push_back(moves[k].to);
        }
    };

    if (place.where == Place::Inside) {
        const int t1 = triangleCount(), t2 = t1 + 1;
        tris_.resize(tris_.size() + 2);
        for (int k = 0; k < 3; ++k) {
            Tri fresh;
            fresh.wanted = old.wanted;
            fresh.c[0] = p;
            fresh.c[1] = old.c[kNext[k]];
            fresh.c[2] = old.c[kPrevious[k]];
            const int at = k == 0 ? t : k == 1 ? t1 : t2;
            tri(at) = fresh;
            moves.push_back({3 * t + k, 3 * at});
        }
        settleMoves();
        link(3 * t + 1, 3 * t1 + 2);
        link(3 * t1 + 1, 3 * t2 + 2);
        link(3 * t2 + 1, 3 * t + 2);
        for (int at : {t, t1, t2}) {
            noteCorners(at);
            touched_.push_back(at);
        }
    } else {
        const int i = place.i, he = 3 * t + i;
        const int other = old.twin[i];
        const Corner a = old.c[i], b = old.c[kNext[i]], c = old.c[kPrevious[i]];
        const int t1 = triangleCount();
        int u = -1, u1 = -1, j = -1;
        Corner d, c2, b2, p2;
        if (other >= 0) {
            u = other / 3;
            j = other % 3;
            u1 = t1 + 1;
            was.push_back(tri(u));
            d = was[0].c[j];
            c2 = was[0].c[kNext[j]];
            b2 = was[0].c[kPrevious[j]];
            p2 = {p.point, p.sx + b2.sx - b.sx, p.sy + b2.sy - b.sy};
        }
        tris_.resize(tris_.size() + (other >= 0 ? 2 : 1));
        auto make = [&](int at, const Corner &x, const Corner &y, const Corner &z, bool wanted) {
            Tri fresh;
            fresh.wanted = wanted;
            fresh.c[0] = x;
            fresh.c[1] = y;
            fresh.c[2] = z;
            tri(at) = fresh;
        };
        make(t, a, b, p, old.wanted);
        make(t1, a, p, c, old.wanted);
        moves.push_back({3 * t + kPrevious[i], 3 * t + 2});
        moves.push_back({3 * t + kNext[i], 3 * t1 + 1});
        if (other >= 0) {
            make(u, d, c2, p2, was[0].wanted);
            make(u1, d, p2, b2, was[0].wanted);
            moves.push_back({3 * u + kPrevious[j], 3 * u + 2});
            moves.push_back({3 * u + kNext[j], 3 * u1 + 1});
        }
        settleMoves();
        link(3 * t + 1, 3 * t1 + 2);
        if (other >= 0) {
            link(3 * u + 1, 3 * u1 + 2);
            link(3 * t, 3 * u1);
            link(3 * t1, 3 * u);
        }
        // Both halves of an outline stay one
        for (int half : {3 * t, 3 * t1}) {
            Tri &h = tri(half / 3);
            h.fixed[0] = old.fixed[he % 3];
            h.vote[0] = old.vote[he % 3];
            h.uses[0] = old.uses[he % 3];
            if (h.twin[0] >= 0) {
                Tri &o = tri(h.twin[0] / 3);
                o.fixed[h.twin[0] % 3] = was[0].fixed[j];
                o.vote[h.twin[0] % 3] = was[0].vote[j];
                o.uses[h.twin[0] % 3] = was[0].uses[j];
            }
        }
        for (int at : {t, t1, u, u1}) {
            if (at < 0)
                continue;
            noteCorners(at);
            touched_.push_back(at);
        }
    }
    last_ = t;
    settle(edges);
    return id;
}

bool Triangulation::canFlip(int he) const
{
    const Tri &t = tri(he / 3);
    const int i = he % 3, other = t.twin[i];
    if (other < 0 || t.fixed[i] || other / 3 == he / 3)
        return false;
    const Point a = at(t.c[i]), b = at(t.c[kNext[i]]), c = at(t.c[kPrevious[i]]);
    const Point d = at(opposite(he));
    return orient(a, b, d) > 0 && orient(a, d, c) > 0;
}

void Triangulation::flip(int he)
{
    const int t = he / 3, i = he % 3, other = tri(t).twin[i], u = other / 3, j = other % 3;
    const Tri oldT = tri(t), oldU = tri(u);
    const Corner d = opposite(he);
    const Corner a = oldT.c[i], b = oldT.c[kNext[i]], c = oldT.c[kPrevious[i]];
    const int from[4] = {3 * u + kNext[j], 3 * t + kPrevious[i], 3 * u + kPrevious[j],
                         3 * t + kNext[i]};
    const int to[4] = {3 * t, 3 * t + 2, 3 * u, 3 * u + 1};
    Tri newT, newU;
    newT.wanted = oldT.wanted;
    newU.wanted = oldT.wanted;
    newT.c[0] = a;
    newT.c[1] = b;
    newT.c[2] = d;
    newU.c[0] = a;
    newU.c[1] = d;
    newU.c[2] = c;
    tri(t) = newT;
    tri(u) = newU;
    for (int k = 0; k < 4; ++k) {
        const Tri &f = from[k] / 3 == t ? oldT : oldU;
        const int fi = from[k] % 3;
        Tri &n = tri(to[k] / 3);
        const int ni = to[k] % 3;
        n.fixed[ni] = f.fixed[fi];
        n.vote[ni] = f.vote[fi];
        n.uses[ni] = f.uses[fi];
        int twin = f.twin[fi];
        for (int m = 0; m < 4; ++m)
            if (from[m] == twin) {
                twin = to[m];
                break;
            }
        link(to[k], twin);
    }
    link(3 * t + 1, 3 * u + 2);
    noteCorners(t);
    noteCorners(u);
    touched_.push_back(t);
    touched_.push_back(u);
}

void Triangulation::settle(std::vector<int> &edges)
{
    // The rounding in inCircle could swap two diagonals for ever
    int left = 20000;
    while (!edges.empty() && left-- > 0) {
        const int he = edges.back();
        edges.pop_back();
        if (!canFlip(he))
            continue;
        const Tri &t = tri(he / 3);
        if (!inCircle(at(t.c[0]), at(t.c[1]), at(t.c[2]), at(opposite(he))))
            continue;
        const int u = t.twin[he % 3] / 3;
        flip(he);
        edges.insert(edges.end(), {he / 3 * 3, he / 3 * 3 + 2, u * 3, u * 3 + 1});
    }
}

Triangulation::Corner Triangulation::insert(Point p)
{
    const Place place = locate(p);
    if (place.where == Place::None)
        return {};
    const int kx = px_ ? int((place.p.x - p.x) / px_) : 0;
    const int ky = py_ ? int((place.p.y - p.y) / py_) : 0;
    if (place.where == Place::OnCorner) {
        const Corner &c = tri(place.tri).c[place.i];
        return {c.point, c.sx - kx, c.sy - ky};
    }
    const int id = addAt(place);
    const Point &own = points_[size_t(id)];
    return {id, px_ ? int((p.x - own.x) / px_) : 0, py_ ? int((p.y - own.y) / py_) : 0};
}

int Triangulation::insertInside(Point p, double clearance)
{
    const Place place = locate(p);
    if (place.where != Place::Inside && place.where != Place::OnEdge)
        return -1;
    const Tri &t = tri(place.tri);
    if (!t.wanted || (place.where == Place::OnEdge && t.fixed[place.i]))
        return -1;
    for (int i = 0; i < 3; ++i) {
        const Point a = at(t.c[kNext[i]]), b = at(t.c[kPrevious[i]]);
        if (weighted(a, place.p) < clearance)
            return -1;
        if (!t.fixed[i])
            continue;
        const double ux = double(b.x - a.x) * wx_, uy = double(b.y - a.y) * wy_;
        const double vx = double(place.p.x - a.x) * wx_, vy = double(place.p.y - a.y) * wy_;
        const double l2 = ux * ux + uy * uy;
        const double k = l2 > 0 ? std::clamp((ux * vx + uy * vy) / l2, 0.0, 1.0) : 0.0;
        if (std::hypot(vx - k * ux, vy - k * uy) < clearance)
            return -1;
    }
    return addAt(place);
}

int Triangulation::splitEdge(int t, int i)
{
    const Tri &old = tri(t);
    if (old.fixed[i])
        return -1;
    const Point a = at(old.c[i]), b = at(old.c[kNext[i]]), c = at(old.c[kPrevious[i]]);
    Place place;
    place.where = Place::OnEdge;
    place.tri = t;
    place.i = i;
    place.p = {b.x + (c.x - b.x) / 2, b.y + (c.y - b.y) / 2};
    if (orient(a, b, place.p) <= 0 || orient(a, place.p, c) <= 0)
        return -1;
    if (old.twin[i] >= 0) {
        if (old.twin[i] / 3 == t)
            return -1;
        const Point d = at(opposite(3 * t + i));
        if (orient(d, c, place.p) <= 0 || orient(d, place.p, b) <= 0)
            return -1;
    }
    return addAt(place);
}

// The corner of the same point in the next triangle around it, anticlockwise
int Triangulation::nextAround(int corner) const
{
    const int he = tri(corner / 3).twin[kNext[corner % 3]];
    return he < 0 ? -1 : he / 3 * 3 + kNext[he % 3];
}

int Triangulation::previousAround(int corner) const
{
    const int he = tri(corner / 3).twin[kPrevious[corner % 3]];
    return he < 0 ? -1 : he / 3 * 3 + kPrevious[he % 3];
}

bool Triangulation::constrain(const Corner &a, const Corner &b)
{
    if (a.point < 0 || b.point < 0)
        return false;
    struct Crossing { int he; Point from, to; };
    std::vector<Crossing> crossings;
    Corner cur = a;
    quint32 dice = 1;
    int tries = 0;
    while (!sameCorner(cur, b)) {
        // Around the point, for the triangle the piece leaves through
        int begin = cornerOf_[size_t(cur.point)];
        for (int c = previousAround(begin), n = 0; c >= 0 && c != cornerOf_[size_t(cur.point)]
                                                   && n < triangleCount() * 3; ++n) {
            // Begin at the border where there is one, so one turn sees all
            begin = c;
            c = previousAround(c);
            if (c == cornerOf_[size_t(cur.point)])
                begin = c;
        }
        int found = -1;         // the edge cur -> next, as a half-edge either way round
        bool against = false;
        Corner next;
        crossings.clear();
        int c = begin, n = 0;
        do {
            if (++steps_ > kMostSteps)
                return false;
            const int t = c / 3, i = c % 3;
            const Corner &here = tri(t).c[i];
            const int dx = here.sx - cur.sx, dy = here.sy - cur.sy;
            const Point from = at(here);
            const Point to = at({b.point, b.sx + dx, b.sy + dy});
            const Corner &c1 = tri(t).c[kNext[i]], &c2 = tri(t).c[kPrevious[i]];
            const Point p1 = at(c1), p2 = at(c2);
            const int o1 = orient(from, to, p1), o2 = orient(from, to, p2);
            auto ahead = [&](const Point &p) {
                const double along = double(p.x - from.x) * double(to.x - from.x)
                                     + double(p.y - from.y) * double(to.y - from.y);
                return along > 0;
            };
            if (o1 == 0 && ahead(p1)) {
                found = 3 * t + kPrevious[i];
                next = {c1.point, c1.sx - dx, c1.sy - dy};
                break;
            }
            if (o2 == 0 && ahead(p2)) {
                found = 3 * t + kNext[i];
                against = true;
                next = {c2.point, c2.sx - dx, c2.sy - dy};
                break;
            }
            if (o1 < 0 && o2 > 0) {
                crossings.push_back({c, from, to});
                break;
            }
            c = nextAround(c);
        } while (c >= 0 && c != begin && ++n < triangleCount() * 3);

        if (found >= 0) {
            const int twin = tri(found / 3).twin[found % 3];
            auto mark = [&](int he, int vote) {
                if (he < 0)
                    return;
                Tri &t = tri(he / 3);
                t.fixed[he % 3] = true;
                t.vote[he % 3] = (signed char)std::clamp(t.vote[he % 3] + vote, -100, 100);
                t.uses[he % 3] = (signed char)std::min(t.uses[he % 3] + 1, 100);
            };
            mark(found, against ? -1 : 1);
            mark(twin, against ? 1 : -1);
            cur = next;
            continue;
        }
        if (crossings.empty())
            return false;

        // Every edge the piece crosses, up to its end or to a point on it
        int sideBefore = 0;
        int flipAt = -1;
        std::vector<int> others;
        for (size_t k = 0; k < crossings.size(); ++k) {
            if (++steps_ > kMostSteps)
                return false;
            const Crossing cr = crossings[k];
            const int t = cr.he / 3, i = cr.he % 3, other = tri(t).twin[i];
            if (tri(t).fixed[i] || other < 0)
                return false;
            const Corner d = opposite(cr.he);
            const Point pd = at(d);
            const int side = orient(cr.from, cr.to, pd);
            if (canFlip(cr.he)) {
                // Best a swap after which one edge less is in the way
                if (side == 0 || sideBefore == 0 || side == sideBefore) {
                    flipAt = cr.he;
                    break;
                }
                others.push_back(cr.he);
            }
            if (side == 0)
                break;
            const Corner &mine = tri(t).c[kNext[i]];
            const Corner &theirs = tri(other / 3).c[kPrevious[other % 3]];
            const qint64 mx = (theirs.sx - mine.sx) * px_, my = (theirs.sy - mine.sy) * py_;
            const int through = side > 0 ? kNext[other % 3] : kPrevious[other % 3];
            crossings.push_back({other / 3 * 3 + through,
                                 {cr.from.x + mx, cr.from.y + my},
                                 {cr.to.x + mx, cr.to.y + my}});
            // The corner opposite the next edge lies on d's side of the piece
            sideBefore = side;
            if (crossings.size() > tris_.size())
                return false;
        }
        if (flipAt < 0) {
            if (others.empty())
                return false;
            dice = dice * 1664525u + 1013904223u;
            flipAt = others[(dice >> 8) % others.size()];
        }
        flip(flipAt);
        if (++tries > 100 + 20 * triangleCount())
            return false;
    }
    return true;
}

bool Triangulation::classify(Rule rule)
{
    // Areas: triangles that reach each other without crossing an outline
    std::vector<int> area(tris_.size(), -1);
    std::vector<int> stack;
    struct Area { int votes = 0; bool border = false; int state = -1; };
    std::vector<Area> areas;
    for (int t = 0; t < triangleCount(); ++t) {
        if (area[size_t(t)] >= 0)
            continue;
        const int id = int(areas.size());
        areas.push_back({});
        stack.push_back(t);
        area[size_t(t)] = id;
        while (!stack.empty()) {
            const Tri &x = tri(stack.back());
            stack.pop_back();
            for (int i = 0; i < 3; ++i) {
                if (x.twin[i] < 0) {
                    areas.back().border = true;
                } else if (x.fixed[i]) {
                    areas.back().votes += x.vote[i];
                } else if (area[size_t(x.twin[i] / 3)] < 0) {
                    area[size_t(x.twin[i] / 3)] = id;
                    stack.push_back(x.twin[i] / 3);
                }
            }
        }
    }
    bool known = false;
    for (Area &a : areas) {
        if (rule == Rule::FromBorder ? a.border : a.votes != 0) {
            a.state = rule == Rule::FromBorder ? 0 : a.votes > 0;
            known = true;
        }
    }
    if (!known)
        areas[0].state = rule == Rule::LeftOfOutlines;
    // The rest follows from the neighbours: an outline that runs along an
    // edge once has the wanted area on one side, one that runs there and
    // back has it on both
    for (bool more = true; more;) {
        more = false;
        for (int t = 0; t < triangleCount(); ++t) {
            const int from = areas[size_t(area[size_t(t)])].state;
            if (from < 0)
                continue;
            for (int i = 0; i < 3; ++i) {
                if (!tri(t).fixed[i] || tri(t).twin[i] < 0)
                    continue;
                Area &to = areas[size_t(area[size_t(tri(t).twin[i] / 3)])];
                if (to.state < 0) {
                    to.state = (tri(t).uses[i] % 2) ? 1 - from : from;
                    more = true;
                }
            }
        }
    }
    int votes = 0;
    bool any = false;
    for (int t = 0; t < triangleCount(); ++t) {
        tri(t).wanted = areas[size_t(area[size_t(t)])].state == 1;
        any = any || tri(t).wanted;
    }
    for (const Area &a : areas)
        if (a.state == 1)
            votes += a.votes;
    backwards_ = votes < 0;
    return any;
}

} // namespace Clayground::Cad
