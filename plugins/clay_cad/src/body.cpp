// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "body.h"

#include "sab.h"
#include "triangulation.h"
#include "vec3.h"

#include <QHash>
#include <QLoggingCategory>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

// One line for every face that is not read: what kind it is and which check
// failed, with nothing of the file's names or places. Switched on with
//   QT_LOGGING_RULES="clay.cad.faces.debug=true"
Q_LOGGING_CATEGORY(lcFaces, "clay.cad.faces", QtInfoMsg)

namespace Clayground::Cad {

int curveSegments(double radius, double sweep, double tolerance)
{
    // Radius and sweep are computed from the file's numbers and can
    // overflow to infinity or NaN: such a curve is one straight piece, and
    // no count is cast to int before it is known to fit
    if (!(radius > 0) || !std::isfinite(radius) || !std::isfinite(sweep))
        return 1;
    constexpr double pi = 3.14159265358979323846;
    const double tol = tolerance > 0 ? tolerance : 0.01 * radius;
    double step = tol >= radius ? pi / 2 : 2.0 * std::acos(1.0 - tol / radius);
    if (!std::isfinite(step))
        return 1;
    step = std::clamp(step, 2.0 * pi / 4096.0, pi / 2);
    const double n = std::ceil(std::abs(sweep) / step - 1e-9);
    if (!(n >= 1))
        return 1;
    // A sweep is at most a full turn: 4096 pieces of the smallest step
    return int(std::min(n, 4096.0));
}

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTurn = 2.0 * kPi;
constexpr qint64 kSpan = Triangulation::kSpan;

const QString kFreeform = QStringLiteral("freeform faces");
const QString kSurface = QStringLiteral("faces on a surface that could not be read");
const QString kOutline = QStringLiteral("faces with an outline that could not be read");
const QString kUnfit = QStringLiteral("faces that do not fit their outline");
const QString kUncut = QStringLiteral("faces that could not be cut into triangles");
const QString kTooFine = QStringLiteral("solid bodies with too many triangles");

// What a face is missing for; empty when it was read
struct Failure
{
    QString what;
    bool finer = false;     // smaller pieces may help
    QString why;            // the check that failed, for the debug log
};

// ---------------------------------------------------------------- curves

struct Curve
{
    enum Kind { None, Line, Ellipse, Nurbs } kind = None;
    // Ellipse: centre, the vector to its far point, and the one a quarter
    // turn on
    Vec3 centre, major, minor;
    // Nurbs
    int degree = 0;
    bool backwards = false;
    std::vector<double> knots;      // one more at each end than the file has
    std::vector<Vec3> control;
    std::vector<double> weights;    // empty when all are 1

    double low() const { return kind == Nurbs ? knots[size_t(degree)] : 0; }
    double high() const { return kind == Nurbs ? knots[control.size()] : kTurn; }

    Vec3 at(double t) const
    {
        if (kind == Ellipse)
            return add(centre, add(mul(major, std::cos(t)), mul(minor, std::sin(t))));
        // De Boor's algorithm on the span t lies in
        t = std::clamp(t, low(), high());
        const auto first = knots.begin() + degree;
        const auto last = knots.begin() + std::ptrdiff_t(control.size());
        size_t span = size_t(std::upper_bound(first, last, t) - knots.begin()) - 1;
        span = std::clamp(span, size_t(degree), control.size() - 1);
        std::array<std::array<double, 4>, 26> d;
        for (int j = 0; j <= degree; ++j) {
            const size_t i = span - size_t(degree) + size_t(j);
            const double w = weights.empty() ? 1.0 : weights[i];
            d[size_t(j)] = {control[i].x * w, control[i].y * w, control[i].z * w, w};
        }
        for (int r = 1; r <= degree; ++r) {
            for (int j = degree; j >= r; --j) {
                const size_t i = span - size_t(degree) + size_t(j);
                const double a = knots[i], b = knots[i + size_t(degree - r) + 1];
                const double k = b > a ? (t - a) / (b - a) : 0.0;
                for (int c = 0; c < 4; ++c)
                    d[size_t(j)][size_t(c)] = (1 - k) * d[size_t(j - 1)][size_t(c)]
                                              + k * d[size_t(j)][size_t(c)];
            }
        }
        const auto &p = d[size_t(degree)];
        const double w = p[3] != 0 ? p[3] : 1.0;
        return {p[0] / w, p[1] / w, p[2] / w};
    }

    // Half the longest side of the box around it
    double radius() const
    {
        if (kind == Ellipse)
            return std::max(len(major), len(minor));
        if (control.empty())
            return 0;
        Vec3 lo = control[0], hi = lo;
        for (const Vec3 &p : control) {
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
        return std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z}) / 2;
    }
};

// -------------------------------------------------------------- surfaces

// u goes round the axis; v is the height along it on a cylinder or a cone,
// the latitude on a sphere, and the angle around the tube on a ring. On a
// plane they are its two coordinates.
struct Surface
{
    enum Kind { Plane, Cone, Sphere, Ring } kind = Plane;
    Vec3 origin, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    double radius = 0;      // of the cylinder at v = 0, the sphere, the tube
    double ratio = 1;       // a cylinder's second radius to its first
    double widening = 0;    // how much a cone's radius grows per height
    double ringRadius = 0;  // from a ring's axis to the middle of its tube
    bool hollow = false;    // a sphere or ring whose outside is within

    // A ring whose tube is wider than its middle runs through its own axis.
    // What is outside of that is a shape with two poles, like an apple, or
    // with a middle below 0 like a lemon.
    bool poled() const { return kind == Sphere || (kind == Ring && ringRadius < radius); }
    // The angle around the tube, or the latitude, at which the poles lie
    double poleAt() const { return kind == Sphere ? kPi / 2 : std::acos(-ringRadius / radius); }

    void turnTo(const Vec3 &axis)
    {
        z = normed(axis);
        x = normed(cross(std::abs(z.x) < 0.9 ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, z));
        y = cross(z, x);
    }
    double radiusAt(double v) const { return radius + widening * v; }

    Vec3 at(double u, double v) const
    {
        double a = u, b = v, c = 0;
        switch (kind) {
        case Plane: break;
        case Cone: {
            const double r = radiusAt(v);
            a = r * std::cos(u);
            b = r * ratio * std::sin(u);
            c = v;
            break;
        }
        case Sphere:
            a = radius * std::cos(v) * std::cos(u);
            b = radius * std::cos(v) * std::sin(u);
            c = radius * std::sin(v);
            break;
        case Ring: {
            const double r = ringRadius + radius * std::cos(v);
            a = r * std::cos(u);
            b = r * std::sin(u);
            c = radius * std::sin(v);
            break;
        }
        }
        return add(origin, add(mul(x, a), add(mul(y, b), mul(z, c))));
    }

    // The parameters of a point on it. False where u has no meaning: the
    // tip of a cone, the poles of a sphere.
    bool parameters(const Vec3 &p, double *u, double *v) const
    {
        const Vec3 d = sub(p, origin);
        const double a = dot(d, x), b = dot(d, y), c = dot(d, z);
        switch (kind) {
        case Plane:
            *u = a;
            *v = b;
            return true;
        case Cone: {
            *v = c;
            *u = std::atan2(b / ratio, a);
            return std::hypot(a, b / ratio) > 1e-7 * (radius + std::abs(widening * c));
        }
        case Sphere:
            *u = std::atan2(b, a);
            *v = std::atan2(c, std::hypot(a, b));
            return std::hypot(a, b) > 1e-9 * radius;
        case Ring:
            *u = std::atan2(b, a);
            *v = std::atan2(c, std::hypot(a, b) - ringRadius);
            return std::hypot(a, b) > 1e-9 * radius;
        }
        return false;
    }

    // How far a point near the surface is away from it
    double off(const Vec3 &p) const
    {
        const Vec3 d = sub(p, origin);
        const double a = dot(d, x), b = dot(d, y), c = dot(d, z);
        switch (kind) {
        case Plane: return std::abs(c);
        case Cone:
            return std::abs(std::hypot(a, b / ratio) - std::abs(radiusAt(c)))
                   * std::max(1.0, ratio) / std::hypot(1.0, widening);
        case Sphere: return std::abs(len(d) - radius);
        case Ring: return std::abs(std::hypot(std::hypot(a, b) - ringRadius, c) - radius);
        }
        return 0;
    }

    // How far pieces of this surface may lie from it
    double tolerance(double wanted, double v) const
    {
        switch (kind) {
        case Plane: return 0;
        case Cone:
            return wanted > 0 ? wanted
                              : 0.01 * std::abs(radiusAt(v)) * std::max(1.0, ratio);
        case Sphere: return 2 * (wanted > 0 ? wanted : 0.01 * radius);
        case Ring:
            return wanted > 0 ? 2 * wanted : 0.01 * (ringRadius + 2 * radius);
        }
        return 0;
    }
};

// ------------------------------------------------------------------ body

class BodyReader
{
public:
    BodyReader(const SabFile &file, const BodyOptions &options, double fineness)
        : f_(file), opt_(options), fineness_(fineness)
    {
    }

    BodyMesh run();
    bool wantsFiner() const { return wantsFiner_; }
    const QStringList &notes() const { return notes_; }

private:
    struct Edge
    {
        bool done = false;
        std::vector<int> points;        // empty when it could not be read
        QString why;
    };
    using Loop = std::vector<int>;

    const SabRecord *target(const SabToken &t) const
    {
        if (t.kind != SabToken::Ref || t.i < 0 || t.i >= qint64(f_.records.size()))
            return nullptr;
        return &f_.records[size_t(t.i)];
    }
    int find(const SabRecord &r, const char *base, int nth = 0) const;
    int ref(const SabRecord &r, const char *base, int nth = 0) const;
    bool flagAfter(const SabRecord &r, int token) const;
    std::vector<double> numbers(const SabRecord &r, std::vector<Vec3> *vectors) const;

    int addPoint(const Vec3 &p);
    Vec3 pointAt(int id) const
    {
        return {out_.positions[size_t(id) * 3], out_.positions[size_t(id) * 3 + 1],
                out_.positions[size_t(id) * 3 + 2]};
    }
    int vertex(int record);
    const std::vector<int> &edge(int record);
    QString readEdge(int record, std::vector<int> *points);
    QString curveKind(int record) const;
    bool readCurve(int record, const Vec3 &from, const Vec3 &to, Curve *curve);
    bool readNurbs(const SabToken *from, const SabToken *to, Curve *curve) const;
    bool curveFits(const Curve &c, const Vec3 &p, double *t) const;
    bool readSurface(int record, Surface *s) const;
    Failure readLoops(const SabRecord &face, std::vector<Loop> *loops);
    Failure readFace(const SabRecord &face);
    Failure cutPlane(const Surface &s, const std::vector<Loop> &loops);
    Failure cutRound(Surface s, std::vector<Loop> loops, bool reversed);
    void chooseAxis(Surface *s, const std::vector<Loop> &loops) const;
    int bodyOf(const SabRecord &face) const;
    QString describe(const SabRecord &face, const Failure &f) const;
    void place(int body, size_t firstPoint, size_t firstIndex);
    void addTriangle(int a, int b, int c, bool turned);

    // Asked at every row and every triangle looked at, answered by the one
    // who waits only now and then
    bool stopped()
    {
        if (!stopped_ && opt_.goOn && (++asked_ & 0x3ff) == 0)
            stopped_ = !opt_.goOn();
        return stopped_;
    }
    // Asked at once, before work that takes long by itself
    bool stoppedNow()
    {
        if (!stopped_ && opt_.goOn)
            stopped_ = !opt_.goOn();
        return stopped_;
    }
    // Edges have points before there is any triangle
    bool tooManyPoints() const
    {
        return out_.positions.size() / 3 > 2 * size_t(opt_.maxTriangles);
    }
    double tolerance() const { return opt_.tolerance > 0 ? opt_.tolerance * fineness_ : 0; }
    // The tolerance for one curve or surface of this radius
    double toleranceFor(double radius) const
    {
        return tolerance() > 0 ? tolerance() : 0.01 * radius * fineness_;
    }
    int segments(double radius, double sweep) const
    {
        return curveSegments(radius, sweep, toleranceFor(radius));
    }

    const SabFile &f_;
    BodyOptions opt_;
    double fineness_;
    bool wantsFiner_ = false;
    bool stopped_ = false;
    quint32 asked_ = 0;
    BodyMesh out_;
    QStringList notes_;
    QHash<int, int> vertices_;
    QHash<int, Edge> edges_;
    std::vector<const SabToken *> partsOpened_;     // "ref" counts these
    std::vector<const SabToken *> partsClosed_;
};

// The place of the nth reference to a record of this kind in r, or -1
int BodyReader::find(const SabRecord &r, const char *base, int nth) const
{
    const SabToken *t = f_.begin(r);
    for (size_t i = 0; i < r.count; ++i) {
        const SabRecord *to = target(t[i]);
        if (to && to->base == base && nth-- == 0)
            return int(i);
    }
    return -1;
}

int BodyReader::ref(const SabRecord &r, const char *base, int nth) const
{
    const int i = find(r, base, nth);
    return i < 0 ? -1 : int(f_.begin(r)[i].i);
}

// The next yes or no after a token: what follows a surface or a curve says
// whether it is used the other way round
bool BodyReader::flagAfter(const SabRecord &r, int token) const
{
    const SabToken *t = f_.begin(r);
    for (size_t i = size_t(token + 1); i < r.count; ++i) {
        if (t[i].kind == SabToken::True)
            return true;
        if (t[i].kind == SabToken::False)
            return false;
    }
    return false;
}

// The vectors and the plain numbers of a record, each in their order
std::vector<double> BodyReader::numbers(const SabRecord &r, std::vector<Vec3> *vectors) const
{
    std::vector<double> out;
    for (const SabToken *t = f_.begin(r); t != f_.end(r); ++t) {
        if (t->kind == SabToken::Vector)
            vectors->push_back({t->v[0], t->v[1], t->v[2]});
        else if (t->kind == SabToken::Real)
            out.push_back(t->v[0]);
    }
    return out;
}

int BodyReader::addPoint(const Vec3 &p)
{
    out_.positions.insert(out_.positions.end(), {p.x, p.y, p.z});
    return int(out_.positions.size() / 3) - 1;
}

int BodyReader::vertex(int record)
{
    const auto known = vertices_.constFind(record);
    if (known != vertices_.cend())
        return *known;
    int id = -1;
    if (record >= 0) {
        const int point = ref(f_.records[size_t(record)], "point");
        if (point >= 0) {
            std::vector<Vec3> v;
            numbers(f_.records[size_t(point)], &v);
            if (!v.empty())
                id = addPoint(v[0]);
        }
    }
    vertices_.insert(record, id);
    return id;
}

const std::vector<int> &BodyReader::edge(int record)
{
    Edge &e = edges_[record];
    if (!e.done) {
        e.done = true;
        e.why = readEdge(record, &e.points);
    }
    return e.points;
}

bool BodyReader::readNurbs(const SabToken *from, const SabToken *to, Curve *curve) const
{
    // The first one named is the curve in space; those of two coordinates on
    // the surfaces it lies between come after it
    const SabToken *t = from;
    while (t != to && !(t->kind == SabToken::Text && (t->text == "nubs" || t->text == "nurbs"
                                                      || t->text == "nullbs")))
        ++t;
    if (t == to || t->text == "nullbs")
        return false;
    const bool rational = t->text == "nurbs";
    ++t;
    auto integer = [&](qint64 *out) {
        if (t == to || t->kind != SabToken::Int)
            return false;
        *out = t->i;
        ++t;
        return true;
    };
    qint64 degree = 0, count = 0;
    if (!integer(&degree) || degree < 1 || degree > 25)
        return false;
    // Open, closed or periodic: a choice, or its name. A second number
    // here means a surface.
    if (t == to || (t->kind != SabToken::Enum && t->kind != SabToken::Text))
        return false;
    ++t;
    if (!integer(&count) || count < 2 || count > (to - t) / 2)
        return false;
    Curve c;
    c.kind = Curve::Nurbs;
    c.degree = int(degree);
    for (qint64 k = 0; k < count; ++k) {
        if (to - t < 2 || t[0].kind != SabToken::Real || t[1].kind != SabToken::Int
            || t[1].i < 1 || t[1].i > degree + 1)
            return false;
        if (!c.knots.empty() && t[0].v[0] < c.knots.back())
            return false;
        c.knots.insert(c.knots.end(), size_t(t[1].i), t[0].v[0]);
        t += 2;
    }
    // The file leaves out one knot at each end
    const qint64 points = qint64(c.knots.size()) - degree + 1;
    if (points <= degree)
        return false;
    c.knots.insert(c.knots.begin(), c.knots.front());
    c.knots.push_back(c.knots.back());
    for (qint64 k = 0; k < points; ++k) {
        Vec3 p;
        if (t != to && t->kind == SabToken::Vector) {
            p = {t->v[0], t->v[1], t->v[2]};
            ++t;
        } else if (to - t >= 3 && t[0].kind == SabToken::Real && t[1].kind == SabToken::Real
                   && t[2].kind == SabToken::Real) {
            p = {t[0].v[0], t[1].v[0], t[2].v[0]};
            t += 3;
        } else {
            return false;
        }
        if (rational) {
            if (t == to || t->kind != SabToken::Real || !(t->v[0] > 0))
                return false;
            c.weights.push_back(t->v[0]);
            ++t;
        }
        c.control.push_back(p);
    }
    if (!(c.high() > c.low()))
        return false;
    *curve = c;
    return true;
}

// Whether the curve passes through p, and where
bool BodyReader::curveFits(const Curve &c, const Vec3 &p, double *t) const
{
    const double radius = c.radius();
    if (c.kind == Curve::Ellipse) {
        const Vec3 d = sub(p, c.centre);
        const double a = dot(d, c.major) / dot(c.major, c.major);
        const double b = dot(d, c.minor) / dot(c.minor, c.minor);
        *t = std::atan2(b, a);
        return distance(c.at(*t), p) <= 1e-3 * radius;
    }
    // The nearest of many points, then closer and closer around it
    const double low = c.low(), high = c.high();
    const int n = int(std::min<size_t>(20000, 16 * c.control.size()));
    double best = low, bestD = std::numeric_limits<double>::infinity();
    for (int k = 0; k <= n; ++k) {
        const double at = low + (high - low) * k / n;
        const double d = distance(c.at(at), p);
        if (d < bestD) {
            bestD = d;
            best = at;
        }
    }
    for (double w = (high - low) / n; w > (high - low) * 1e-12; w /= 2) {
        for (double at : {best - w, best + w}) {
            at = std::clamp(at, low, high);
            const double d = distance(c.at(at), p);
            if (d < bestD) {
                bestD = d;
                best = at;
            }
        }
    }
    *t = best;
    return bestD <= 1e-3 * radius + 1e-9;
}

bool BodyReader::readCurve(int record, const Vec3 &from, const Vec3 &to, Curve *curve)
{
    const SabRecord &r = f_.records[size_t(record)];
    if (r.type == "straight-curve") {
        curve->kind = Curve::Line;
        return true;
    }
    if (r.type == "ellipse-curve") {
        std::vector<Vec3> v;
        const std::vector<double> n = numbers(r, &v);
        if (v.size() < 3 || n.empty() || !(n[0] > 0) || !(len(v[2]) > 0) || !(len(v[1]) > 0))
            return false;
        curve->kind = Curve::Ellipse;
        curve->centre = v[0];
        curve->major = v[2];
        curve->minor = mul(cross(normed(v[1]), v[2]), n[0]);
        double t = 0;
        return len(curve->minor) > 0 && curveFits(*curve, from, &t) && curveFits(*curve, to, &t);
    }
    if (r.type != "intcurve-curve")
        return false;

    // A curve made of others, such as the one where two pipes meet. It is
    // stored as an approximation beside what it was made from, or as the
    // number of one that came before.
    const SabToken *t = f_.begin(r), *end = f_.end(r);
    bool backwards = false;
    while (t != end && t->kind != SabToken::Open) {
        backwards = t->kind == SabToken::True;
        ++t;
    }
    if (t == end)
        return false;
    std::vector<const SabToken *> places;
    if (end - t > 2 && t[1].kind == SabToken::Text && t[1].text == "ref"
        && t[2].kind == SabToken::Int) {
        // Whether the number counts parts from where they begin or from
        // where they end matters only for parts within parts. Nothing
        // public says which, so the one that passes through both ends of
        // the edge is taken.
        if (partsOpened_.empty()) {
            std::vector<const SabToken *> open;
            const SabToken *all = f_.tokens.data(), *last = all + f_.tokens.size();
            for (const SabToken *p = all; p != last; ++p) {
                if (p->kind == SabToken::Open) {
                    const bool isRef = last - p > 1 && p[1].kind == SabToken::Text
                                       && p[1].text == "ref";
                    open.push_back(isRef ? nullptr : p);
                    if (!isRef)
                        partsOpened_.push_back(p);
                } else if (p->kind == SabToken::Close && !open.empty()) {
                    if (open.back())
                        partsClosed_.push_back(open.back());
                    open.pop_back();
                }
            }
        }
        const qint64 n = t[2].i;
        for (const auto *list : {&partsOpened_, &partsClosed_})
            if (n >= 0 && n < qint64(list->size()))
                places.push_back((*list)[size_t(n)]);
    } else {
        places.push_back(t);
    }
    for (const SabToken *place : places) {
        const SabToken *last = place + 1;
        for (int depth = 1; last != f_.tokens.data() + f_.tokens.size(); ++last) {
            if (last->kind == SabToken::Open)
                ++depth;
            else if (last->kind == SabToken::Close && --depth == 0)
                break;
        }
        Curve c;
        double at = 0;
        if (readNurbs(place + 1, last, &c) && curveFits(c, from, &at) && curveFits(c, to, &at)) {
            c.backwards = backwards;
            *curve = c;
            return true;
        }
    }
    return false;
}

// What a curve is called in the file, and what came of reading it. The names
// are those of the format, never of the drawing.
QString BodyReader::curveKind(int record) const
{
    const SabRecord &r = f_.records[size_t(record)];
    QString out = QString::fromLatin1(r.type);
    const SabToken *t = f_.begin(r), *end = f_.end(r);
    while (t != end && t->kind != SabToken::Open)
        ++t;
    if (t != end && ++t != end && t->kind == SabToken::Text)
        out += QLatin1Char(' ') + QString::fromLatin1(t->text.left(40));
    Curve c;
    if (r.type == "intcurve-curve") {
        bool found = false;
        for (const SabToken *p = t; p != end; ++p)
            found = found || (p->kind == SabToken::Text
                              && (p->text == "nubs" || p->text == "nurbs"));
        out += !found ? QStringLiteral(", without points")
               : readNurbs(t, end, &c) ? QStringLiteral(", beside the ends of the edge")
                                       : QStringLiteral(", points in an unknown order");
    }
    return out;
}

// The points of an edge from end to end, or why there are none
QString BodyReader::readEdge(int record, std::vector<int> *points)
{
    const SabRecord &r = f_.records[size_t(record)];
    const int start = vertex(ref(r, "vertex")), end = vertex(ref(r, "vertex", 1));
    if (start < 0 || end < 0)
        return QStringLiteral("an edge without its corners");
    const int curveAt = find(r, "curve");
    if (curveAt < 0) {
        // The tip of a cone is an edge that goes nowhere
        if (start != end)
            return QStringLiteral("an edge without a curve");
        points->push_back(start);
        return {};
    }
    const Vec3 from = pointAt(start), to = pointAt(end);
    Curve c;
    const int curve = int(f_.begin(r)[curveAt].i);
    if (!readCurve(curve, from, to, &c))
        return QStringLiteral("an edge on a curve that is not read: ") + curveKind(curve);
    if (c.kind == Curve::Line) {
        if (start == end)
            return QStringLiteral("a straight edge without a length");
        *points = {start, end};
        return {};
    }

    // From a to b in the curve's own parameter: the way the edge runs on a
    // curve that closes, and the only way there is on one that does not
    const bool backwards = flagAfter(r, curveAt) != c.backwards;
    double a = 0, b = 0;
    curveFits(c, from, &a);
    curveFits(c, to, &b);
    const double whole = c.high() - c.low();
    const bool closed = c.kind == Curve::Ellipse
                        || distance(c.at(c.low()), c.at(c.high())) <= 1e-6 * c.radius();
    double sweep = b - a;
    if (closed) {
        sweep = start == end ? whole : backwards ? a - b : b - a;
        while (sweep <= 1e-9 * whole)
            sweep += whole;
        while (sweep > whole * (1 + 1e-9))
            sweep -= whole;
        if (backwards)
            sweep = -sweep;
    }
    if (std::abs(sweep) <= 1e-12 * whole || (start == end && !closed))
        return QStringLiteral("a curved edge without a length");

    auto place = [&](double k) {
        double t = a + sweep * k;
        if (c.kind == Curve::Nurbs && closed) {
            if (t > c.high())
                t -= whole;
            else if (t < c.low())
                t += whole;
        }
        return c.at(t);
    };

    points->push_back(start);
    if (c.kind == Curve::Ellipse) {
        const int n = segments(c.radius(), sweep);
        for (int k = 1; k < n; ++k)
            points->push_back(addPoint(place(double(k) / n)));
    } else {
        // Halved until every piece is close enough to the curve
        const double tol = toleranceFor(c.radius());
        struct Piece { double k0, k1; Vec3 p0, p1; int depth; };
        std::vector<Piece> todo;
        const int parts = closed && start == end ? 8 : 2;
        for (int k = parts; k-- > 0;) {
            const double k0 = double(k) / parts, k1 = double(k + 1) / parts;
            todo.push_back({k0, k1, k == 0 ? from : place(k0), k + 1 == parts ? to : place(k1), 0});
        }
        while (!todo.empty()) {
            const Piece p = todo.back();
            todo.pop_back();
            double off = 0;
            const Vec3 along = sub(p.p1, p.p0);
            const double l2 = dot(along, along);
            for (double k : {0.25, 0.5, 0.75}) {
                const Vec3 q = sub(place(p.k0 + (p.k1 - p.k0) * k), p.p0);
                const double s = l2 > 0 ? std::clamp(dot(q, along) / l2, 0.0, 1.0) : 0.0;
                off = std::max(off, len(sub(q, mul(along, s))));
            }
            if (off > tol && p.depth < 9) {
                const double mid = (p.k0 + p.k1) / 2;
                const Vec3 m = place(mid);
                todo.push_back({mid, p.k1, m, p.p1, p.depth + 1});
                todo.push_back({p.k0, mid, p.p0, m, p.depth + 1});
            } else if (p.k1 < 1) {
                points->push_back(addPoint(p.p1));
            }
        }
    }
    points->push_back(end);
    return {};
}

bool BodyReader::readSurface(int record, Surface *s) const
{
    const SabRecord &r = f_.records[size_t(record)];
    std::vector<Vec3> v;
    std::vector<double> n = numbers(r, &v);
    if (r.type == "plane-surface") {
        if (v.size() < 2 || !(len(v[1]) > 0))
            return false;
        s->kind = Surface::Plane;
        s->origin = v[0];
        s->turnTo(v[1]);
        return true;
    }
    if (r.type == "cone-surface") {
        // Centre, axis and the vector to the far point of an ellipse, the
        // ratio of its two radii, and the sine and cosine of the angle the
        // side leans by; a cylinder leans by none. Between them stands how
        // far round the ellipse goes, each end a number or none.
        const SabToken *t = f_.begin(r), *end = f_.end(r);
        while (t != end && t->kind != SabToken::Real)
            ++t;
        for (int i = 0; i < 2 && t != end && ++t != end; ++i)
            if (t->kind == SabToken::True && n.size() > 1) {
                n.erase(n.begin() + 1);
                ++t;
            }
        if (v.size() < 3 || n.size() < 3 || !(len(v[1]) > 0) || !(len(v[2]) > 0) || !(n[0] > 0)
            || !(std::abs(n[2]) > 1e-9))
            return false;
        s->kind = Surface::Cone;
        s->origin = v[0];
        s->z = normed(v[1]);
        s->x = normed(v[2]);
        s->y = cross(s->z, s->x);
        s->radius = len(v[2]);
        s->ratio = n[0];
        s->widening = n[1] / n[2];
        return true;
    }
    if (r.type == "sphere-surface") {
        if (v.empty() || n.empty() || n[0] == 0)
            return false;
        s->kind = Surface::Sphere;
        s->origin = v[0];
        s->radius = std::abs(n[0]);
        s->hollow = n[0] < 0;
        if (v.size() >= 3 && len(v[2]) > 0) {
            s->turnTo(v[2]);
        }
        return true;
    }
    if (r.type == "torus-surface") {
        // At the same radius its two poles are one point, which is not read
        if (v.size() < 2 || n.size() < 2 || !(len(v[1]) > 0) || n[1] == 0
            || !(std::abs(std::abs(n[0] / n[1]) - 1) > 1e-6) || n[0] < -std::abs(n[1]))
            return false;
        s->kind = Surface::Ring;
        s->origin = v[0];
        s->turnTo(v[1]);
        s->ringRadius = n[0];
        s->radius = std::abs(n[1]);
        s->hollow = n[1] < 0;
        return true;
    }
    return false;
}

Failure BodyReader::readLoops(const SabRecord &face, std::vector<Loop> *loops)
{
    const qint64 most = qint64(f_.records.size());
    int loop = ref(face, "loop");
    for (qint64 n = 0; loop >= 0; ++n) {
        if (n > most)
            return {kOutline, false, QStringLiteral("the list of outlines does not end")};
        const SabRecord &l = f_.records[size_t(loop)];
        const int first = ref(l, "coedge");
        if (first < 0)
            return {kOutline, false, QStringLiteral("an outline without edges")};
        Loop points;
        int end = -1, begin = -1;
        int coedge = first;
        qint64 m = 0;
        do {
            const SabRecord &c = f_.records[size_t(coedge)];
            const int edgeAt = find(c, "edge");
            // The one after, the one before and the one on the other face
            // stand before the edge
            if (edgeAt < 3 || ++m > most)
                return {kOutline, false, QStringLiteral("an outline without an end")};
            const SabToken *t = f_.begin(c);
            if (stoppedNow())
                return {kUncut};
            if (tooManyPoints())
                return {kTooFine};
            std::vector<int> piece = edge(int(t[edgeAt].i));
            if (piece.empty())
                return {kOutline, false, edges_.value(int(t[edgeAt].i)).why};
            if (flagAfter(c, edgeAt))
                std::reverse(piece.begin(), piece.end());
            if (end >= 0 && piece.front() != end)
                return {kOutline, false, QStringLiteral("two edges in a row do not meet")};
            if (begin < 0)
                begin = piece.front();
            end = piece.back();
            // The last point is the first of the next edge. An edge of one
            // point, at the tip of a cone, adds none to the others.
            points.insert(points.end(), piece.begin(), piece.end() - 1);
            const SabRecord *next = target(t[edgeAt - 3]);
            if (!next || next->base != "coedge")
                return {kOutline, false, QStringLiteral("an outline that breaks off")};
            coedge = int(t[edgeAt - 3].i);
        } while (coedge != first);
        if (begin != end)
            return {kOutline, false, QStringLiteral("an outline that does not close")};
        if (points.empty())
            points.push_back(end);
        loops->push_back(std::move(points));
        loop = ref(l, "loop");
    }
    return {};
}

Failure BodyReader::readFace(const SabRecord &face)
{
    const int surfaceAt = find(face, "surface");
    if (surfaceAt < 0)
        return {kOutline, false, QStringLiteral("no surface")};
    const int record = int(f_.begin(face)[surfaceAt].i);
    Surface s;
    if (f_.records[size_t(record)].type == "spline-surface")
        return {kFreeform};
    if (!readSurface(record, &s))
        return {kSurface};
    std::vector<Loop> loops;
    if (const Failure f = readLoops(face, &loops); !f.what.isEmpty())
        return f;

    // What was read wrongly would show as an outline beside its surface
    double size = 0;
    for (const Loop &l : loops)
        for (int id : l)
            size = std::max(size, distance(pointAt(id), pointAt(loops[0][0])));
    // A cone may be stored by a small circle far from the face
    auto away = [&](double v) {
        return s.kind == Surface::Plane
                   ? 0.05 * size
                   : 0.02 * std::max({s.radius, s.ringRadius,
                                      s.kind == Surface::Cone ? std::abs(s.radiusAt(v)) : 0.0});
    };
    double beside = 0;
    bool fits = true;
    for (const Loop &l : loops)
        for (int id : l) {
            const Vec3 p = pointAt(id);
            double u = 0, v = 0;
            s.parameters(p, &u, &v);
            const double d = distance(s.at(u, v), p);
            fits = fits && d <= away(v) + 1e-9;
            beside = std::max(beside, d / std::max({size, s.radius, 1e-300}));
        }
    // Three corners are flat whatever the plane beside them says, and a
    // plane may be stored loosely: what counts is where the edges are
    if (s.kind == Surface::Plane && beside > 1e-6
        && (fits || (loops.size() == 1 && loops[0].size() == 3))) {
        Vec3 normal;
        const Vec3 first = pointAt(loops[0][0]);
        for (const Loop &l : loops)
            for (size_t k = 0; k < l.size(); ++k)
                normal = add(normal, cross(sub(pointAt(l[k]), first),
                                           sub(pointAt(l[(k + 1) % l.size()]), first)));
        fits = len(normal) > 1e-9 * size * size;
        if (fits) {
            s.origin = first;
            s.turnTo(normal);
        }
    }
    if (!fits)
        return {kUnfit, false, QStringLiteral("%1 of its size beside the surface").arg(beside, 0, 'g', 2)};
    if (s.kind == Surface::Plane)
        return loops.empty() ? Failure{kOutline} : cutPlane(s, loops);
    return cutRound(s, std::move(loops), flagAfter(face, surfaceAt));
}

void BodyReader::addTriangle(int a, int b, int c, bool turned)
{
    // Two corners in one place: beside the tip of a cone or a pole
    if (a == b || b == c || c == a)
        return;
    if (turned)
        std::swap(b, c);
    out_.indices.insert(out_.indices.end(), {quint32(a), quint32(b), quint32(c)});
}

Failure BodyReader::cutPlane(const Surface &s, const std::vector<Loop> &loops)
{
    const double inf = std::numeric_limits<double>::infinity();
    double lowU = inf, lowV = inf, highU = -inf, highV = -inf;
    std::vector<std::vector<std::array<double, 2>>> flat;
    for (const Loop &l : loops) {
        flat.emplace_back();
        for (int id : l) {
            double u = 0, v = 0;
            s.parameters(pointAt(id), &u, &v);
            flat.back().push_back({u, v});
            lowU = std::min(lowU, u);
            lowV = std::min(lowV, v);
            highU = std::max(highU, u);
            highV = std::max(highV, v);
        }
    }
    const double size = std::max(highU - lowU, highV - lowV);
    if (!(size > 0) || !std::isfinite(size))
        return {kUncut, false, QStringLiteral("an outline without a size")};
    const double scale = double(kSpan / 2) / size;
    Triangulation cut(0, 0, 1.0, 1.0);
    std::vector<int> ids(size_t(cut.box(kSpan / 8, kSpan / 8, kSpan / 8 * 7, kSpan / 8 * 7)), -1);
    std::vector<std::vector<Triangulation::Corner>> outlines;
    for (size_t l = 0; l < loops.size(); ++l) {
        outlines.emplace_back();
        for (size_t k = 0; k < loops[l].size(); ++k) {
            const auto &[u, v] = flat[l][k];
            outlines.back().push_back(cut.insert({kSpan / 4 + qRound64((u - lowU) * scale),
                                                  kSpan / 4 + qRound64((v - lowV) * scale)}));
            if (int(ids.size()) < cut.pointCount())
                ids.push_back(loops[l][k]);
        }
    }
    for (const auto &o : outlines)
        for (size_t k = 0; k < o.size(); ++k)
            if (stopped() || !cut.constrain(o[k], o[(k + 1) % o.size()]))
                return {kUncut, true, QStringLiteral("outlines that cross")};
    if (!cut.classify(Triangulation::Rule::FromBorder))
        return {kUncut, false, QStringLiteral("nothing within the outlines")};
    for (int t = 0; t < cut.triangleCount(); ++t)
        if (cut.wanted(t))
            addTriangle(ids[size_t(cut.corner(t, 0).point)], ids[size_t(cut.corner(t, 1).point)],
                        ids[size_t(cut.corner(t, 2).point)], cut.outlinesRunBackwards());
    return {};
}

// Turns a sphere so that its outlines keep clear of the poles, where the
// angle around the axis says nothing. An axis through the middle of an
// outline gives the most regular triangles.
void BodyReader::chooseAxis(Surface *s, const std::vector<Loop> &loops) const
{
    std::vector<Vec3> axes;
    for (const Loop &l : loops) {
        Vec3 area;
        for (size_t k = 0; k < l.size(); ++k)
            area = add(area, cross(sub(pointAt(l[k]), s->origin),
                                   sub(pointAt(l[(k + 1) % l.size()]), s->origin)));
        if (len(area) > 1e-9 * s->radius * s->radius)
            axes.push_back(normed(area));
    }
    axes.push_back(s->z);
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            axes.push_back(normed({double(x), double(y), 1}));
    for (const Vec3 &a : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{1, 1, 0}, Vec3{1, -1, 0}})
        axes.push_back(normed(a));
    double best = -1;
    for (const Vec3 &a : axes) {
        double nearest = 1;     // the sine of the angle to the axis
        for (const Loop &l : loops)
            for (int id : l)
                nearest = std::min(nearest, len(cross(a, normed(sub(pointAt(id), s->origin)))));
        if (nearest > best) {
            best = nearest;
            s->z = a;
        }
        if (best > 0.35)
            break;
    }
    s->turnTo(s->z);
}

Failure BodyReader::cutRound(Surface s, std::vector<Loop> loops, bool reversed)
{
    // Points that are no corner of the body: outside the face, a pole, or
    // one that is made where a triangle would lie too far from the surface
    enum { Outside = -1, South = -2, North = -3, OnSurface = -4 };
    const bool cone = s.kind == Surface::Cone, sphere = s.kind == Surface::Sphere;
    const bool ring = s.kind == Surface::Ring && !s.poled();
    const bool poled = s.poled();
    constexpr qint64 kQuarter = kSpan / 4;

    int tip = -1;
    for (size_t l = loops.size(); l-- > 0;) {
        if (loops[l].size() > 2)
            continue;
        // There and back along one line: nothing is cut out
        if (loops[l].size() == 2) {
            loops.erase(loops.begin() + std::ptrdiff_t(l));
            continue;
        }
        // The tip of a cone may be an outline of its own, of one point
        if (!cone || loops[l].size() != 1 || tip >= 0)
            return {kOutline, false, QStringLiteral("an outline of one point")};
        tip = loops[l][0];
        loops.erase(loops.begin() + std::ptrdiff_t(l));
    }
    if (cone && loops.empty())
        return {kOutline, false, QStringLiteral("a round face without an outline")};
    if (sphere)
        chooseAxis(&s, loops);

    // Every outline on the grid: around the axis in x, where a step past
    // the end of the grid begins it again
    struct Path
    {
        std::vector<Triangulation::Point> at;
        std::vector<int> ids;
        std::vector<double> v;
        qint64 turnsX = 0, turnsY = 0;
    };
    auto angle = [](double a) {
        const double f = a / kTurn;
        const qint64 g = qRound64((f - std::floor(f)) * double(kSpan));
        return g >= kSpan ? 0 : g;
    };
    auto nearest = [](qint64 before, qint64 g) {
        const qint64 d = g - before;
        return g - qRound64(double(d) / double(kSpan)) * kSpan;
    };
    std::vector<Path> paths;
    int around = 0;
    for (const Loop &loop : loops) {
        // Begin after the tip where the outline goes through it
        size_t begin = 0;
        int tips = 0;
        std::vector<std::array<double, 2>> uv(loop.size());
        for (size_t k = 0; k < loop.size(); ++k) {
            if (!s.parameters(pointAt(loop[k]), &uv[k][0], &uv[k][1])) {
                begin = k + 1;
                ++tips;
            }
        }
        if (tips > 1 || (tips == 1 && !cone))
            return {kUncut, false, QStringLiteral("more than one way through the tip")};
        Path p;
        const size_t n = loop.size();
        qint64 x = 0, y = 0;
        for (size_t k = 0; k < n - size_t(tips); ++k) {
            const size_t i = (begin + k) % n;
            const qint64 gx = angle(uv[i][0]), gy = ring ? angle(uv[i][1]) : 0;
            x = k == 0 ? gx : nearest(x, gx);
            y = k == 0 ? gy : nearest(y, gy);
            p.at.push_back({x, y});
            p.ids.push_back(loop[i]);
            p.v.push_back(uv[i][1]);
        }
        if (tips == 1) {
            const size_t i = (begin + n - 1) % n;
            const qint64 from = p.at.back().x, to = p.at.front().x;
            const int steps = int(std::abs(to - from) / (kSpan / 16)) + 1;
            for (int k = 0; k <= steps; ++k) {
                p.at.push_back({from + (to - from) * k / steps, 0});
                p.ids.push_back(loop[i]);
                p.v.push_back(uv[i][1]);
            }
        } else {
            p.turnsX = (nearest(x, p.at.front().x) - p.at.front().x) / kSpan;
            p.turnsY = ring ? (nearest(y, p.at.front().y) - p.at.front().y) / kSpan : 0;
        }
        if (std::abs(p.turnsX) + std::abs(p.turnsY) > 1)
            return {kUncut, false, QStringLiteral("an outline more than once around")};
        around += p.turnsX != 0;
        paths.push_back(std::move(p));
    }

    double lowV = poled ? -s.poleAt() : 0, highV = -lowV;
    if (cone) {
        lowV = std::numeric_limits<double>::infinity();
        highV = -lowV;
        for (const Path &p : paths)
            for (double v : p.v) {
                lowV = std::min(lowV, v);
                highV = std::max(highV, v);
            }
        if (around % 2) {
            // One outline around the axis: the face runs up to the tip
            if (s.widening == 0)
                return {kUnfit, false, QStringLiteral("one outline around a cylinder")};
            const double v = -s.radius / s.widening;
            if (v > lowV && v < highV)
                return {kUnfit, false, QStringLiteral("the tip lies between the outlines")};
            lowV = std::min(lowV, v);
            highV = std::max(highV, v);
            if (tip < 0)
                tip = addPoint(s.at(0, v));
            Path p;
            p.turnsX = 1;
            const Path *beside = nullptr;
            for (const Path &q : paths)
                if (q.turnsX)
                    beside = &q;
            const int n = segments(1.0, kTurn);
            for (int k = 0; k < n; ++k) {
                p.at.push_back({beside->at.front().x + kSpan * k / n, 0});
                p.ids.push_back(tip);
                p.v.push_back(v);
            }
            paths.push_back(std::move(p));
        }
        if (!(highV > lowV) || !std::isfinite(highV - lowV))
            return {kUncut, false, QStringLiteral("an outline without a height")};
    }
    if (!ring)
        for (Path &p : paths)
            for (size_t k = 0; k < p.at.size(); ++k)
                p.at[k].y = kQuarter + qRound64((p.v[k] - lowV) / (highV - lowV)
                                                * double(kSpan / 2));
    auto surfaceAt = [&](const Triangulation::Point &g) {
        const double u = double(g.x) / double(kSpan) * kTurn;
        const double v = ring ? double(g.y) / double(kSpan) * kTurn
                              : lowV + double(g.y - kQuarter) / double(kSpan / 2) * (highV - lowV);
        return std::array<double, 2>{u, v};
    };

    // One step each way is as far as a flat piece may reach
    double widest = s.radius;
    if (cone)
        widest = std::max(std::abs(s.radiusAt(lowV)), std::abs(s.radiusAt(highV)))
                 * std::max(1.0, s.ratio);
    else if (s.kind == Surface::Ring)
        widest = s.ringRadius + s.radius;
    const double stepX = double(kSpan) / segments(widest, kTurn);
    // A cylinder is straight along its axis, so its height counts as less
    // than a step: triangles then reach as little as they can around it
    const double stepY = cone ? double(kSpan)
                         : poled ? double(kSpan / 2) / segments(s.radius, highV - lowV)
                                  : double(kSpan) / segments(s.radius, kTurn);

    // Lines of points for a surface that is round both ways. They are spread
    // evenly between outlines that run along them.
    auto lines = [&](bool alongX, double step) {
        std::vector<qint64> fixed, out;
        qint64 first = 0;
        for (const Path &p : paths) {
            auto of = [&](const Triangulation::Point &g) { return alongX ? g.y : g.x; };
            if ((alongX ? p.turnsX : p.turnsY) == 0) {
                if (alongX ? p.turnsY : p.turnsX)
                    first = of(p.at.front());
                continue;
            }
            qint64 low = of(p.at.front()), high = low, sum = 0;
            for (const auto &g : p.at) {
                low = std::min(low, of(g));
                high = std::max(high, of(g));
                sum += of(g) / qint64(p.at.size());
            }
            if (double(high - low) < 0.25 * step)
                fixed.push_back(sum);
        }
        if (ring) {
            for (qint64 &g : fixed)
                g = ((g % kSpan) + kSpan) % kSpan;
            first = ((first % kSpan) + kSpan) % kSpan;
            if (fixed.empty()) {
                const int n = std::max(3, int(std::ceil(double(kSpan) / step - 0.01)));
                for (int k = 0; k < n; ++k)
                    out.push_back((first + kSpan * k / n) % kSpan);
            }
        } else {
            fixed.push_back(kQuarter);
            fixed.push_back(3 * kQuarter);
        }
        std::sort(fixed.begin(), fixed.end());
        for (size_t k = 0; k < fixed.size(); ++k) {
            if (!ring && k + 1 == fixed.size())
                break;
            const qint64 from = fixed[k];
            const qint64 to = k + 1 < fixed.size() ? fixed[k + 1] : fixed[0] + kSpan;
            const int n = int(std::ceil(double(to - from) / step - 0.01));
            for (int i = 1; i < n; ++i)
                out.push_back((from + (to - from) * i / n) % kSpan);
        }
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return out;
    };

    Triangulation cut(kSpan, ring ? kSpan : 0, 1.0 / stepX, (cone ? 0.5 : 1.0) / stepY);
    std::vector<int> ids;
    std::vector<qint64> columns, rows;
    if (cone) {
        ids.assign(size_t(cut.band(kSpan / 8, kSpan / 8 * 7, 3)), Outside);
    } else if (poled) {
        rows = lines(true, stepY);
        const int n = segments(s.radius, kTurn);
        cut.band(kQuarter, 3 * kQuarter, std::max(3, n));
        ids.assign(size_t(std::max(3, n)), South);
        ids.insert(ids.end(), size_t(std::max(3, n)), North);
    } else {
        rows = lines(true, stepY);
        columns = lines(false, stepX);
        auto three = [](const std::vector<qint64> &of, qint64 (&out)[3]) {
            const size_t n = of.size();
            for (size_t k = 0; k < 3; ++k)
                out[k] = n >= 3 ? of[k * n / 3] : kSpan / 7 + kSpan * qint64(k) / 3;
        };
        qint64 xs[3], ys[3];
        three(columns, xs);
        three(rows, ys);
        // None of the first nine points may lie on an outline, where the face
        // beside it would know nothing of it
        auto clear = [&] {
            for (const Path &p : paths)
                for (size_t k = 0; k < p.at.size(); ++k) {
                    Triangulation::Point a = p.at[k], b = p.at[(k + 1) % p.at.size()];
                    if (k + 1 == p.at.size()) {
                        b.x += p.turnsX * kSpan;
                        b.y += p.turnsY * kSpan;
                    }
                    const double ux = double(b.x - a.x) / stepX, uy = double(b.y - a.y) / stepY;
                    for (qint64 x : xs)
                        for (qint64 y : ys) {
                            const double vx = double(nearest((a.x + b.x) / 2, x) - a.x) / stepX;
                            const double vy = double(nearest((a.y + b.y) / 2, y) - a.y) / stepY;
                            const double l2 = ux * ux + uy * uy;
                            const double along = l2 > 0 ? std::clamp((ux * vx + uy * vy) / l2, 0.0, 1.0)
                                                        : 0.0;
                            if (std::hypot(vx - along * ux, vy - along * uy) < 0.1)
                                return false;
                        }
                }
            return true;
        };
        for (int k = 1; k < 40 && !clear(); ++k)
            for (int i = 0; i < 3; ++i) {
                xs[i] = qint64(0.0137 * k * double(kSpan)) + kSpan * i / 3;
                ys[i] = qint64(0.0221 * k * double(kSpan)) + kSpan * i / 3;
            }
        ids.assign(size_t(cut.torus(xs, ys)), OnSurface);
    }

    // On a sphere or a ring only the way round says which side of an outline
    // is the face, so they all have to run as seen from the same side
    const bool inward = (poled || ring) && reversed != s.hollow;
    std::vector<std::vector<Triangulation::Corner>> outlines;
    for (const Path &p : paths) {
        outlines.emplace_back();
        auto &o = outlines.back();
        for (size_t k = 0; k < p.at.size(); ++k) {
            o.push_back(cut.insert(p.at[k]));
            if (int(ids.size()) < cut.pointCount())
                ids.push_back(p.ids[k]);
        }
        if (o.front().point < 0)
            return {kUncut, false, QStringLiteral("an outline outside the surface")};
        Triangulation::Corner last = o.front();
        last.sx += int(p.turnsX);
        last.sy += int(p.turnsY);
        o.push_back(last);
        if (inward)
            std::reverse(o.begin(), o.end());
    }
    for (const auto &o : outlines)
        for (size_t k = 0; k + 1 < o.size(); ++k)
            if (stopped() || !cut.constrain(o[k], o[k + 1]))
                return {kUncut, true, QStringLiteral("outlines that cross")};
    if (!cut.classify(cone ? Triangulation::Rule::FromBorder
                           : Triangulation::Rule::LeftOfOutlines))
        return {kUncut, false, QStringLiteral("nothing within the outlines")};

    const int most = opt_.maxTriangles;
    // Two triangles to a point of the lines laid over the surface
    if (poled && 2.0 * double(rows.size()) * double(kSpan) / stepX > most)
        return {kTooFine};
    if (ring && 2.0 * double(rows.size()) * double(columns.size()) > most)
        return {kTooFine};
    for (qint64 y : rows) {
        if (poled) {
            const double v = surfaceAt({0, y})[1];
            const double around = s.kind == Surface::Sphere
                                      ? std::cos(v) : (s.ringRadius + s.radius * std::cos(v)) / widest;
            const int n = std::max(3, int(std::ceil(double(kSpan) / stepX * around - 0.01)));
            for (int k = 0; k < n; ++k)
                if (cut.insertInside({kSpan * k / n, y}, 0.4) >= 0)
                    ids.push_back(OnSurface);
        } else {
            for (qint64 x : columns)
                if (cut.insertInside({x, y}, 0.4) >= 0)
                    ids.push_back(OnSurface);
        }
        if (stopped())
            return {kUncut};
    }

    // Where a triangle still lies too far from the surface, its longest way
    // off is halved
    std::vector<Vec3> places;
    auto placeOf = [&](int point) {
        while (places.size() <= size_t(point)) {
            const size_t i = places.size();
            const auto [u, v] = surfaceAt(cut.point(int(i)));
            places.push_back(ids[i] >= 0 ? pointAt(ids[i]) : s.at(u, v));
        }
        return places[size_t(point)];
    };
    auto pointed = [&](int point) {
        return ids[size_t(point)] == South || ids[size_t(point)] == North
               || (tip >= 0 && ids[size_t(point)] == tip);
    };
    std::vector<int> todo;
    for (int t = 0; t < cut.triangleCount(); ++t)
        todo.push_back(t);
    while (!todo.empty()) {
        const int t = todo.back();
        todo.pop_back();
        if (!cut.wanted(t))
            continue;
        int worst = -1;
        double worstBy = 1.05;
        for (int i = 0; i < 3; ++i) {
            if (cut.isOutline(t, i))
                continue;
            const auto &a = cut.corner(t, (i + 1) % 3), &b = cut.corner(t, (i + 2) % 3);
            const bool pa = pointed(a.point), pb = pointed(b.point);
            if (pa && pb)
                continue;
            const Triangulation::Point ga = cut.at(a), gb = cut.at(b);
            Triangulation::Point mid{ga.x + (gb.x - ga.x) / 2, ga.y + (gb.y - ga.y) / 2};
            // At the tip every angle is the same place
            if (pa)
                mid.x = gb.x;
            else if (pb)
                mid.x = ga.x;
            const Vec3 flat = mul(add(placeOf(a.point), placeOf(b.point)), 0.5);
            double allowed = s.tolerance(tolerance(), surfaceAt(mid)[1]);
            if (tolerance() == 0)
                allowed *= fineness_;
            const double by = s.off(flat) / allowed;
            if (by > worstBy) {
                worstBy = by;
                worst = i;
            }
        }
        if (worst < 0)
            continue;
        if (cut.splitEdge(t, worst) < 0)
            continue;
        ids.push_back(OnSurface);
        todo.insert(todo.end(), cut.touched().begin(), cut.touched().end());
        if (cut.triangleCount() > most)
            return {kTooFine};
        if (stopped())
            return {kUncut};
    }

    const bool turned = cone ? cut.outlinesRunBackwards() : inward;
    int south = -1, north = -1;
    std::vector<std::array<int, 3>> triangles;
    for (int t = 0; t < cut.triangleCount(); ++t) {
        if (!cut.wanted(t))
            continue;
        std::array<int, 3> corners;
        for (int i = 0; i < 3; ++i) {
            const int point = cut.corner(t, i).point;
            int &id = ids[size_t(point)];
            // An outline runs through a point that belongs to this face
            // alone, which the face beside it knows nothing of
            if (id < 0 && (cut.isOutline(t, (i + 1) % 3) || cut.isOutline(t, (i + 2) % 3)))
                return {kUncut, true, QStringLiteral("an outline through a point of the face")};
            switch (id) {
            case Outside:
                return {kUncut, false, QStringLiteral("a face that reaches outside")};
            case South:
                if (south < 0)
                    south = addPoint(s.at(0, lowV));
                corners[size_t(i)] = south;
                break;
            case North:
                if (north < 0)
                    north = addPoint(s.at(0, highV));
                corners[size_t(i)] = north;
                break;
            case OnSurface:
                id = addPoint(placeOf(point));
                corners[size_t(i)] = id;
                break;
            default:
                corners[size_t(i)] = id;
            }
        }
        triangles.push_back(corners);
    }
    for (const auto &c : triangles)
        addTriangle(c[0], c[1], c[2], turned);
    return {};
}

// A face that was not read, for the debug log
QString BodyReader::describe(const SabRecord &face, const Failure &f) const
{
    const int surface = ref(face, "surface");
    int outlines = 0, edges = 0;
    const int most = int(f_.records.size());
    for (int l = ref(face, "loop"); l >= 0 && outlines < most;
         l = ref(f_.records[size_t(l)], "loop")) {
        ++outlines;
        const int first = ref(f_.records[size_t(l)], "coedge");
        int c = first;
        while (c >= 0 && edges < most) {
            ++edges;
            const SabRecord &r = f_.records[size_t(c)];
            const int at = find(r, "edge");
            const SabRecord *next = at < 3 ? nullptr : target(f_.begin(r)[at - 3]);
            c = next && next->base == "coedge" ? int(f_.begin(r)[at - 3].i) : -1;
            if (c == first)
                break;
        }
    }
    return QStringLiteral("%1: %2, %3 outlines, %4 edges - %5")
        .arg(f.what,
             surface < 0 ? QStringLiteral("no surface")
                         : QString::fromLatin1(f_.records[size_t(surface)].type))
        .arg(outlines).arg(edges)
        .arg(f.why.isEmpty() ? QStringLiteral("not a kind that is read") : f.why);
}

int BodyReader::bodyOf(const SabRecord &face) const
{
    const SabRecord *r = &face;
    for (const char *base : {"shell", "lump", "body"}) {
        const int i = ref(*r, base);
        if (i < 0)
            return -1;
        if (qstrcmp(base, "body") == 0)
            return i;
        r = &f_.records[size_t(i)];
    }
    return -1;
}

// Moves what was read since to where the body stands
void BodyReader::place(int body, size_t firstPoint, size_t firstIndex)
{
    const int transform = body < 0 ? -1 : ref(f_.records[size_t(body)], "transform");
    if (transform < 0)
        return;
    std::vector<double> m;
    const SabRecord &r = f_.records[size_t(transform)];
    for (const SabToken *t = f_.begin(r); t != f_.end(r); ++t) {
        if (t->kind == SabToken::Text) {
            for (const QByteArray &part : t->text.toByteArray().simplified().split(' ')) {
                bool ok = false;
                const double d = part.toDouble(&ok);
                if (!ok)
                    break;
                m.push_back(std::isfinite(d) ? d : 0.0);
            }
        } else if (t->kind == SabToken::Real) {
            m.push_back(t->v[0]);
        } else if (t->kind == SabToken::Vector) {
            m.insert(m.end(), {t->v[0], t->v[1], t->v[2]});
        }
    }
    if (m.size() < 12)
        return;
    const Vec3 x{m[0], m[1], m[2]}, y{m[3], m[4], m[5]}, z{m[6], m[7], m[8]};
    const Vec3 move{m[9], m[10], m[11]};
    const double volume = dot(x, cross(y, z));
    // The scale stands beside the three axes, which are of length 1 then
    double scale = m.size() > 12 && m[12] > 0 ? m[12] : 1.0;
    if (std::abs(std::abs(volume) - 1) > 1e-6)
        scale = 1.0;
    for (size_t i = firstPoint * 3; i + 2 < out_.positions.size(); i += 3) {
        double *p = &out_.positions[i];
        const Vec3 q = add(mul(add(mul(x, p[0]), add(mul(y, p[1]), mul(z, p[2]))), scale), move);
        p[0] = q.x;
        p[1] = q.y;
        p[2] = q.z;
    }
    if (volume < 0)
        for (size_t i = firstIndex; i + 2 < out_.indices.size(); i += 3)
            std::swap(out_.indices[i + 1], out_.indices[i + 2]);
}

BodyMesh BodyReader::run()
{
    QMap<int, std::vector<int>> faces;
    for (size_t i = 0; i < f_.records.size(); ++i) {
        const SabRecord &r = f_.records[i];
        if (r.type == "face")
            faces[bodyOf(r)].push_back(int(i));
        else if (r.type == "wire")
            out_.missing[QStringLiteral("loose edges of solid bodies")] += 1;
    }
    for (auto body = faces.cbegin(); body != faces.cend(); ++body) {
        const size_t firstPoint = out_.positions.size() / 3, firstIndex = out_.indices.size();
        vertices_.clear();
        edges_.clear();
        for (int face : body.value()) {
            if (stopped())
                return out_;
            const Failure f = readFace(f_.records[size_t(face)]);
            if (f.what.isEmpty()) {
                ++out_.faces;
            } else {
                out_.missing[f.what] += 1;
                if (lcFaces().isDebugEnabled())
                    notes_ << describe(f_.records[size_t(face)], f);
            }
            wantsFiner_ = wantsFiner_ || f.finer;
            if (f.what == kTooFine || out_.indices.size() / 3 > size_t(opt_.maxTriangles)) {
                BodyMesh none;
                none.missing[kTooFine] = 1;
                return none;
            }
        }
        place(body.key(), firstPoint, firstIndex);
    }
    return out_;
}

int missingFaces(const BodyMesh &m)
{
    int n = 0;
    for (int count : m.missing)
        n += count;
    return n;
}

} // namespace

BodyMesh readBody(const QByteArray &sab, const BodyOptions &asked)
{
    BodyOptions options = asked;
    SabFile file;
    QString error;
    if (!readSab(sab, &file, &error)) {
        BodyMesh none;
        none.missing[error] = 1;
        return none;
    }
    BodyReader reader(file, options, 1.0);
    BodyMesh best = reader.run();
    QStringList notes = reader.notes();
    bool finer = reader.wantsFiner();
    if (best.missing.contains(kTooFine) && options.tolerance > 0) {
        // What is fine for a pipe is millions of triangles for a large tank
        options.tolerance = 0;
        BodyReader coarser(file, options, 1.0);
        best = coarser.run();
        best.coarser = true;
        finer = coarser.wantsFiner();
        notes = coarser.notes();
    }
    // Coarse pieces of two outlines close to each other can cross, as at the
    // end of a thin pipe. Finer ones of the whole body do not, and its faces
    // still meet.
    for (double fineness = 0.25; finer && fineness > 0.01; fineness /= 4) {
        BodyReader again(file, options, fineness);
        BodyMesh m = again.run();
        finer = again.wantsFiner();
        if (missingFaces(m) < missingFaces(best)) {
            best = std::move(m);
            notes = again.notes();
        }
    }
    for (const QString &note : std::as_const(notes))
        qCDebug(lcFaces).noquote() << note;
    if (best.faces == 0 && best.missing.isEmpty())
        best.missing[QStringLiteral("solid bodies without a face")] = 1;
    return best;
}

} // namespace Clayground::Cad
