// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QtGlobal>

#include <vector>

// Cuts the area between closed outlines into triangles (#855).
//
// The outlines lie in the parameters of a surface: the plane's two
// coordinates, or the angle around a pipe and the height along it. An angle
// comes round to where it began, so the plane can be made to close on itself
// in one direction or in both. A pipe is then cut into triangles all the way
// round, with no seam to choose and none to keep clear of its cut-outs.
//
// It is a constrained Delaunay triangulation: every piece of an outline stays
// an edge, and no point is added on one. Two faces that share an edge are cut
// apart from each other and still meet corner to corner.
namespace Clayground::Cad {

class Triangulation
{
public:
    // A point of the grid everything is computed on. Whether a point lies
    // left of a line is then exact, which keeps the triangles from
    // overlapping whatever the outlines look like.
    struct Point
    {
        qint64 x = 0;
        qint64 y = 0;
    };

    // A corner of a triangle: a point, and how many periods it is moved by
    // in the frame of this triangle.
    struct Corner
    {
        int point = -1;
        int sx = 0;
        int sy = 0;
    };

    // The grid spans this much in each direction; coordinates stay within
    // one period of it, so a product of two distances fits in 64 bits.
    static constexpr qint64 kSpan = qint64(1) << 27;

    // periodX, periodY: kSpan when that direction closes on itself, else 0.
    // weightX, weightY: the length of a grid step, for what counts as near.
    Triangulation(qint64 periodX, qint64 periodY, double weightX, double weightY);

    // The first triangles. box(): four points around a part of the plane.
    // band(): closed in x, ring points at yLow and at yHigh, in that order.
    // torus(): closed in both directions, nine points where three lines cross
    // three others, each triple rising and less than a period wide. The
    // points made come first, and the return value is their number.
    int box(qint64 xLow, qint64 yLow, qint64 xHigh, qint64 yHigh);
    int band(qint64 yLow, qint64 yHigh, int ring);
    int torus(const qint64 (&xs)[3], const qint64 (&ys)[3]);

    // Adds a point, or finds the one that is there already. The corner says
    // which point it is and by how many periods p is away from it. inside:
    // only where the area is known to be wanted, and not closer to an
    // outline than `clearance`; the result is -1 otherwise.
    Corner insert(Point p);
    int insertInside(Point p, double clearance);

    // Makes the straight piece from a to b an edge, with the wanted area on
    // its left. False when it crosses an outline that is there already, or
    // when the outlines together take far more steps than any drawn one does.
    bool constrain(const Corner &a, const Corner &b);

    enum class Rule {
        // Counted from the border, which lies outside: every outline crossed
        // changes sides. Right whichever way round the outlines run.
        FromBorder,
        // The wanted area is left of every outline. For a surface that has
        // no outside, such as a sphere.
        LeftOfOutlines
    };
    // Decides which triangles are wanted. False when nothing is.
    bool classify(Rule rule);
    // Whether the outlines run the other way round than their area says,
    // as they do on a surface seen from behind.
    bool outlinesRunBackwards() const { return backwards_; }

    int triangleCount() const { return int(tris_.size()); }
    int pointCount() const { return int(points_.size()); }
    bool wanted(int t) const { return tris_[size_t(t)].wanted; }
    const Corner &corner(int t, int i) const { return tris_[size_t(t)].c[i]; }
    Point point(int i) const { return points_[size_t(i)]; }
    Point at(const Corner &c) const;
    bool isOutline(int t, int i) const { return tris_[size_t(t)].fixed[i]; }

    // Splits the edge opposite corner i of triangle t at its middle; the new
    // point, or -1 when the edge is an outline or too short to split.
    int splitEdge(int t, int i);
    // The triangles changed by the last insert or split.
    const std::vector<int> &touched() const { return touched_; }

private:
    struct Tri
    {
        Corner c[3];
        int twin[3] = {-1, -1, -1};     // the same edge in the neighbour: 3 * t + i
        bool fixed[3] = {false, false, false};
        signed char vote[3] = {0, 0, 0}; // +1 wanted, -1 not, as the outline says
        signed char uses[3] = {0, 0, 0}; // how many outlines run along the edge
        bool wanted = false;
    };
    struct Place
    {
        enum { None, Inside, OnEdge, OnCorner } where = None;
        int tri = -1;
        int i = -1;
        Point p;            // in the frame of the triangle
    };

    Tri &tri(int t) { return tris_[size_t(t)]; }
    const Tri &tri(int t) const { return tris_[size_t(t)]; }
    void link(int he, int other);
    Corner across(int he, const Corner &c) const;
    Corner opposite(int he) const;
    static int orient(const Point &a, const Point &b, const Point &c);
    bool inCircle(const Point &a, const Point &b, const Point &c, const Point &d) const;
    double weighted(const Point &a, const Point &b) const;
    Place locate(Point p);
    int addAt(const Place &place);
    void settle(std::vector<int> &edges);
    bool canFlip(int he) const;
    void flip(int he);
    void noteCorners(int t);
    void copyEdge(Tri &to, int i, const Tri &from, int j);
    bool edgeTowards(const Corner &a, const Corner &b, int *he, Corner *passes, int *crossed) const;
    int nextAround(int corner) const;
    int previousAround(int corner) const;

    qint64 px_, py_;
    double wx_, wy_;
    std::vector<Point> points_;
    std::vector<int> cornerOf_;     // one triangle corner per point: 3 * t + i
    std::vector<Tri> tris_;
    std::vector<int> touched_;
    int last_ = 0;
    qint64 steps_ = 0;              // along pieces of outlines, all together
    bool backwards_ = false;
};

} // namespace Clayground::Cad
