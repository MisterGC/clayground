// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "dxfreader.h"

#include <QByteArrayView>
#include <QFile>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace Clayground::Cad {

int Drawing::layerIndex(const QString &name) const
{
    for (size_t i = 0; i < layers.size(); ++i)
        if (layers[i].name == name)
            return int(i);
    return -1;
}

int Drawing::triangleCount() const
{
    int n = 0;
    for (const auto &m : meshes)
        n += m.triangleCount();
    return n;
}

int Drawing::segmentCount() const
{
    int n = 0;
    for (const auto &p : polylines)
        n += std::max(0, p.pointCount() - 1);
    return n;
}

Rgb aciColor(int index)
{
    // In 64 bits: the absolute value of the lowest int does not fit in int,
    // and a colour number comes straight from the file
    const qint64 i = qAbs(qint64(index));
    static const Rgb fixed[10] = {
        rgb(0, 0, 0),       rgb(255, 0, 0),     rgb(255, 255, 0),
        rgb(0, 255, 0),     rgb(0, 255, 255),   rgb(0, 0, 255),
        rgb(255, 0, 255),   rgb(255, 255, 255), rgb(128, 128, 128),
        rgb(192, 192, 192)};
    static const Rgb grays[6] = {
        rgb(51, 51, 51),    rgb(80, 80, 80),    rgb(105, 105, 105),
        rgb(130, 130, 130), rgb(190, 190, 190), rgb(255, 255, 255)};
    if (i < 10)
        return fixed[i];
    if (i >= 250)
        return i <= 255 ? grays[i - 250] : fixed[7];
    index = int(i);

    // 10..249: 24 hues 15 degrees apart, each in five shades, every second
    // one paler. Computed rather than tabled; AutoCAD's own table rounds a
    // few channels of the paler shades one step differently.
    static const int shadeValue[5] = {255, 165, 127, 76, 38};
    const int hue = (index / 10 - 1) * 15;
    const int v = shadeValue[(index % 10) / 2];
    const int m = (index % 2) ? v / 2 : 0;
    const int sector = hue / 60;
    const double f = (hue % 60) / 60.0;
    const int up = m + int(std::floor((v - m) * f));
    const int down = v - int(std::ceil((v - m) * f - 1e-9));
    switch (sector) {
    case 0: return rgb(v, up, m);
    case 1: return rgb(down, v, m);
    case 2: return rgb(m, v, up);
    case 3: return rgb(m, down, v);
    case 4: return rgb(up, m, v);
    default: return rgb(v, m, down);
    }
}

namespace {

struct UnitInfo
{
    const char *name;
    double meters;
};

// $INSUNITS, in the order of the DXF reference.
const UnitInfo kUnits[] = {
    {"unitless", 0.0},
    {"inches", 0.0254},
    {"feet", 0.3048},
    {"miles", 1609.344},
    {"millimetres", 0.001},
    {"centimetres", 0.01},
    {"metres", 1.0},
    {"kilometres", 1000.0},
    {"microinches", 2.54e-8},
    {"mils", 2.54e-5},
    {"yards", 0.9144},
    {"angstroms", 1e-10},
    {"nanometres", 1e-9},
    {"micrometres", 1e-6},
    {"decimetres", 0.1},
    {"decametres", 10.0},
    {"hectometres", 100.0},
    {"gigametres", 1e9},
    {"astronomical units", 1.495978707e11},
    {"light years", 9.4607304725808e15},
    {"parsecs", 3.0856775814913673e16},
    {"US survey feet", 1200.0 / 3937.0},
    {"US survey inches", 100.0 / 3937.0},
    {"US survey yards", 3600.0 / 3937.0},
    {"US survey miles", 6336000.0 / 3937.0},
};

} // namespace

QString unitName(int insunits)
{
    if (insunits < 0 || insunits >= int(std::size(kUnits)))
        return QStringLiteral("unknown unit %1").arg(insunits);
    return QString::fromLatin1(kUnits[insunits].name);
}

double metersPerUnit(int insunits)
{
    if (insunits < 0 || insunits >= int(std::size(kUnits)))
        return 0.0;
    return kUnits[insunits].meters;
}

namespace {

constexpr double kPi = 3.14159265358979323846;

// The most corners a face is cut into ears for; see Reader::addFace
constexpr size_t kMaxClippedCorners = 64;

struct Pair
{
    int code;
    QByteArrayView value;
};

double toDouble(QByteArrayView v)
{
    bool ok = false;
    const double d = v.toDouble(&ok);
    return ok && std::isfinite(d) ? d : 0.0;
}

int toInt(QByteArrayView v)
{
    bool ok = false;
    const int i = v.toInt(&ok);
    if (ok)
        return i;
    // A few writers put a fraction on an integer group. A value outside
    // the range of int reads as 0, never as whatever a cast would make of it.
    const double d = toDouble(v);
    if (!(d >= double(std::numeric_limits<int>::min())
          && d <= double(std::numeric_limits<int>::max())))
        return 0;
    return int(d);
}

QString toText(QByteArrayView v)
{
    // DXF of AutoCAD 2007 and later is UTF-8; older files are in the
    // drawing's code page, read here as Latin-1 when they are not UTF-8.
    QString s = QString::fromUtf8(v);
    if (s.contains(QChar::ReplacementCharacter))
        s = QString::fromLatin1(v);
    return s;
}

Vec3 sub(const Vec3 &a, const Vec3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 cross(const Vec3 &a, const Vec3 &b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double len(const Vec3 &a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
Vec3 normed(const Vec3 &a)
{
    const double l = len(a);
    return l > 0 ? Vec3{a.x / l, a.y / l, a.z / l} : Vec3{0, 0, 1};
}
bool same(const Vec3 &a, const Vec3 &b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

// The object coordinate system of a planar entity (ARC, CIRCLE, LWPOLYLINE,
// a 2D POLYLINE), from its extrusion direction by the arbitrary axis
// algorithm of the DXF reference.
struct Ocs
{
    Vec3 ax{1, 0, 0}, ay{0, 1, 0}, az{0, 0, 1};

    static Ocs from(const Vec3 &extrusion)
    {
        Ocs o;
        o.az = normed(extrusion);
        if (o.az.x == 0 && o.az.y == 0 && o.az.z == 1)
            return o;
        const double limit = 1.0 / 64.0;
        if (std::abs(o.az.x) < limit && std::abs(o.az.y) < limit)
            o.ax = normed(cross({0, 1, 0}, o.az));
        else
            o.ax = normed(cross({0, 0, 1}, o.az));
        o.ay = normed(cross(o.az, o.ax));
        return o;
    }

    Vec3 toWcs(double x, double y, double z) const
    {
        return {x * ax.x + y * ay.x + z * az.x,
                x * ax.y + y * ay.y + z * az.y,
                x * ax.z + y * ay.z + z * az.z};
    }
};

struct RawMesh
{
    Shape shape;
    std::vector<double> positions;
    std::vector<quint32> indices;
};

struct RawPolyline
{
    Shape shape;
    std::vector<double> points;
    bool closed = false;
};

// The fields every entity has, read from the whole record.
struct Common
{
    QString layer = QStringLiteral("0");
    int aci = 256;              // BYLAYER unless the entity says otherwise
    bool hasTrueColor = false;
    Rgb trueColor = 0;
    bool paperSpace = false;
    bool invisible = false;
    Vec3 extrusion{0, 0, 1};
};

struct Vertex2d
{
    double x = 0, y = 0, bulge = 0;
};

class Reader
{
public:
    explicit Reader(const ReadOptions &options) : opt_(options) {}

    ReadResult run(const QByteArray &content);

private:
    bool tokenize(const QByteArray &content, QString *error);
    void readHeader(size_t b, size_t e);
    void readTables(size_t b, size_t e);
    void readEntities(size_t b, size_t e);
    void finish();

    Common common(size_t b, size_t e) const;
    int layerFor(const QString &name);
    Shape shapeFor(const QString &type, const Common &c);

    void readLine(size_t b, size_t e, const Shape &s);
    void readCircle(size_t b, size_t e, const Shape &s, const Common &c, bool arc);
    void readLwPolyline(size_t b, size_t e, const Shape &s, const Common &c);
    void readPolyline(const std::vector<std::pair<size_t, size_t>> &records,
                      size_t first, size_t last, const Shape &s, const Common &c);
    void read3dFace(size_t b, size_t e, const Shape &s);
    void readMesh(size_t b, size_t e, const Shape &s);

    int segments(double radius, double sweep) const;
    void appendArc(std::vector<double> &out, const Ocs &ocs, double cx, double cy,
                   double z, double r, double a0, double sweep, bool withFirst) const;
    std::vector<double> bulgePolyline(const std::vector<Vertex2d> &v, bool closed,
                                      double elevation, const Ocs &ocs) const;
    void addFace(RawMesh &mesh, const std::vector<quint32> &corners);

    ReadOptions opt_;
    std::vector<Pair> pairs_;
    Drawing d_;
    std::vector<RawMesh> meshes_;
    std::vector<RawPolyline> polylines_;

    int paperSpace_ = 0;
    int invisible_ = 0;
    int byBlock_ = 0;
    int subdivided_ = 0;
    int creased_ = 0;
    int malformed_ = 0;
    int degenerateFaces_ = 0;
    int fannedFaces_ = 0;
};

bool Reader::tokenize(const QByteArray &content, QString *error)
{
    pairs_.clear();
    pairs_.reserve(size_t(content.count('\n') / 2 + 1));
    const char *data = content.constData();
    const qsizetype n = content.size();
    qsizetype pos = 0;
    int lineNo = 0;
    auto nextLine = [&](QByteArrayView *line) {
        if (pos >= n)
            return false;
        qsizetype end = content.indexOf('\n', pos);
        if (end < 0)
            end = n;
        *line = QByteArrayView(data + pos, end - pos).trimmed();
        pos = end + 1;
        ++lineNo;
        return true;
    };

    QByteArrayView codeLine, valueLine;
    while (nextLine(&codeLine)) {
        if (codeLine.isEmpty() && pos >= n)
            break;
        bool ok = false;
        const int code = codeLine.toInt(&ok);
        if (!ok) {
            *error = QStringLiteral("line %1: a group code was expected, the line reads '%2'")
                         .arg(lineNo).arg(toText(codeLine.left(40)));
            return false;
        }
        if (!nextLine(&valueLine)) {
            *error = QStringLiteral("line %1: group code %2 has no value").arg(lineNo).arg(code);
            return false;
        }
        pairs_.push_back({code, valueLine});
        if (code == 0 && valueLine == "EOF")
            break;
    }
    return true;
}

ReadResult Reader::run(const QByteArray &content)
{
    ReadResult result;
    if (content.startsWith("AutoCAD Binary DXF")) {
        result.error = QStringLiteral("a binary DXF is not read; save the file as ASCII DXF");
        return result;
    }
    if (!tokenize(content, &result.error))
        return result;

    d_.layers.push_back({QStringLiteral("0"), aciColor(7), true, false});

    bool sawSection = false;
    size_t i = 0;
    const size_t n = pairs_.size();
    while (i < n) {
        if (pairs_[i].code == 0 && pairs_[i].value == "SECTION") {
            sawSection = true;
            QByteArrayView name;
            size_t b = i + 1;
            if (b < n && pairs_[b].code == 2) {
                name = pairs_[b].value;
                ++b;
            }
            size_t e = b;
            while (e < n && !(pairs_[e].code == 0
                              && (pairs_[e].value == "ENDSEC" || pairs_[e].value == "EOF")))
                ++e;
            if (name == "HEADER")
                readHeader(b, e);
            else if (name == "TABLES")
                readTables(b, e);
            else if (name == "ENTITIES")
                readEntities(b, e);
            i = e + 1;
        } else if (pairs_[i].code == 0 && pairs_[i].value == "EOF") {
            break;
        } else {
            ++i;
        }
    }
    if (!sawSection) {
        result.error = QStringLiteral("no SECTION found - the file is not a DXF");
        return result;
    }

    finish();
    result.ok = true;
    result.drawing = std::move(d_);
    return result;
}

void Reader::readHeader(size_t b, size_t e)
{
    for (size_t i = b; i < e; ++i) {
        if (pairs_[i].code != 9)
            continue;
        const QByteArrayView var = pairs_[i].value;
        size_t j = i + 1;
        Vec3 v;
        int intValue = -1;
        for (; j < e && pairs_[j].code != 9; ++j) {
            switch (pairs_[j].code) {
            case 10: v.x = toDouble(pairs_[j].value); break;
            case 20: v.y = toDouble(pairs_[j].value); break;
            case 30: v.z = toDouble(pairs_[j].value); break;
            case 70: intValue = toInt(pairs_[j].value); break;
            default: break;
            }
        }
        if (var == "$INSUNITS" && intValue >= 0) {
            d_.unitCode = intValue;
            d_.unitName = unitName(intValue);
            d_.metersPerUnit = metersPerUnit(intValue);
        } else if (var == "$EXTMIN") {
            d_.headerExtentsMin = v;
        } else if (var == "$EXTMAX") {
            d_.headerExtentsMax = v;
            d_.hasHeaderExtents = true;
        }
        i = j - 1;
    }
    // An empty drawing writes 1e20 and -1e20 as its extents
    const Vec3 &lo = d_.headerExtentsMin, &hi = d_.headerExtentsMax;
    if (d_.hasHeaderExtents
        && !(lo.x <= hi.x && lo.y <= hi.y && lo.z <= hi.z && std::abs(lo.x) < 1e19
             && std::abs(hi.x) < 1e19))
        d_.hasHeaderExtents = false;
}

void Reader::readTables(size_t b, size_t e)
{
    for (size_t i = b; i < e; ++i) {
        if (pairs_[i].code != 0 || pairs_[i].value != "LAYER")
            continue;
        size_t j = i + 1;
        Layer layer;
        int aci = 7;
        bool hasTrue = false;
        Rgb tc = 0;
        for (; j < e && pairs_[j].code != 0; ++j) {
            switch (pairs_[j].code) {
            case 2: layer.name = toText(pairs_[j].value); break;
            case 62: aci = toInt(pairs_[j].value); break;
            case 420: hasTrue = true; tc = Rgb(toInt(pairs_[j].value)) & 0xffffff; break;
            case 70: layer.frozen = toInt(pairs_[j].value) & 1; break;
            default: break;
            }
        }
        layer.on = aci >= 0;
        layer.color = hasTrue ? (tc | 0xff000000) : aciColor(aci == 0 ? 7 : aci);
        const int existing = d_.layerIndex(layer.name);
        if (existing >= 0)
            d_.layers[size_t(existing)] = layer;
        else if (!layer.name.isEmpty())
            d_.layers.push_back(layer);
        i = j - 1;
    }
}

Common Reader::common(size_t b, size_t e) const
{
    Common c;
    for (size_t i = b + 1; i < e; ++i) {
        const Pair &p = pairs_[i];
        switch (p.code) {
        case 8: c.layer = toText(p.value); break;
        case 62: c.aci = toInt(p.value); break;
        case 420: c.hasTrueColor = true; c.trueColor = Rgb(toInt(p.value)) & 0xffffff; break;
        case 67: c.paperSpace = toInt(p.value) == 1; break;
        case 60: c.invisible = toInt(p.value) == 1; break;
        case 210: c.extrusion.x = toDouble(p.value); break;
        case 220: c.extrusion.y = toDouble(p.value); break;
        case 230: c.extrusion.z = toDouble(p.value); break;
        default: break;
        }
    }
    return c;
}

int Reader::layerFor(const QString &name)
{
    const int i = d_.layerIndex(name);
    if (i >= 0)
        return i;
    // A layer the table does not list: CAD programs show it in colour 7
    d_.layers.push_back({name, aciColor(7), true, false});
    return int(d_.layers.size() - 1);
}

Shape Reader::shapeFor(const QString &type, const Common &c)
{
    Shape s;
    s.entityType = type;
    s.layer = layerFor(c.layer);
    if (c.hasTrueColor) {
        s.color = c.trueColor | 0xff000000;
    } else if (c.aci == 256) {
        s.color = d_.layers[size_t(s.layer)].color;
        s.colorFromLayer = true;
    } else if (c.aci == 0) {
        // BYBLOCK outside a block: CAD programs draw it in colour 7
        ++byBlock_;
        s.color = aciColor(7);
    } else {
        s.color = aciColor(c.aci);
    }
    return s;
}

void Reader::readEntities(size_t b, size_t e)
{
    // One record per entity: from its code 0 to the next one
    std::vector<std::pair<size_t, size_t>> records;
    for (size_t i = b; i < e; ++i) {
        if (pairs_[i].code != 0)
            continue;
        if (!records.empty())
            records.back().second = i;
        records.push_back({i, e});
    }

    for (size_t r = 0; r < records.size(); ++r) {
        const auto [rb, re] = records[r];
        const QString type = toText(pairs_[rb].value);

        // A POLYLINE owns the VERTEX records up to its SEQEND
        size_t last = r;
        if (type == QLatin1String("POLYLINE")) {
            while (last + 1 < records.size()
                   && pairs_[records[last + 1].first].value == "VERTEX")
                ++last;
            if (last + 1 < records.size()
                && pairs_[records[last + 1].first].value == "SEQEND")
                ++last;
        }

        const Common c = common(rb, re);
        if (c.paperSpace) {
            ++paperSpace_;
        } else if (c.invisible) {
            ++invisible_;
        } else if (type == QLatin1String("LINE")) {
            readLine(rb, re, shapeFor(type, c));
        } else if (type == QLatin1String("CIRCLE") || type == QLatin1String("ARC")) {
            readCircle(rb, re, shapeFor(type, c), c, type == QLatin1String("ARC"));
        } else if (type == QLatin1String("LWPOLYLINE")) {
            readLwPolyline(rb, re, shapeFor(type, c), c);
        } else if (type == QLatin1String("POLYLINE")) {
            readPolyline(records, r, last, shapeFor(type, c), c);
        } else if (type == QLatin1String("3DFACE")) {
            read3dFace(rb, re, shapeFor(type, c));
        } else if (type == QLatin1String("MESH")) {
            readMesh(rb, re, shapeFor(type, c));
        } else if (type == QLatin1String("VERTEX") || type == QLatin1String("SEQEND")) {
            ++malformed_;   // outside a POLYLINE
        } else {
            d_.unknownEntities[type] += 1;
        }
        r = last;
    }
}

int Reader::segments(double radius, double sweep) const
{
    // Radius and sweep are computed from the file's numbers and can
    // overflow to infinity or NaN: such a curve is one straight piece, and
    // no count is cast to int before it is known to fit
    if (!(radius > 0) || !std::isfinite(radius) || !std::isfinite(sweep))
        return 1;
    const double tol = opt_.tolerance > 0 ? opt_.tolerance : 0.01 * radius;
    double step = tol >= radius ? kPi / 2 : 2.0 * std::acos(1.0 - tol / radius);
    if (!std::isfinite(step))
        return 1;
    step = std::clamp(step, 2.0 * kPi / 4096.0, kPi / 2);
    const double n = std::ceil(std::abs(sweep) / step - 1e-9);
    if (!(n >= 1))
        return 1;
    // A sweep is at most a full turn: 4096 pieces of the smallest step
    return int(std::min(n, 4096.0));
}

void Reader::appendArc(std::vector<double> &out, const Ocs &ocs, double cx, double cy,
                       double z, double r, double a0, double sweep, bool withFirst) const
{
    const int n = segments(r, sweep);
    for (int k = withFirst ? 0 : 1; k <= n; ++k) {
        const double a = a0 + sweep * k / n;
        const Vec3 p = ocs.toWcs(cx + r * std::cos(a), cy + r * std::sin(a), z);
        out.insert(out.end(), {p.x, p.y, p.z});
    }
}

void Reader::readLine(size_t b, size_t e, const Shape &s)
{
    Vec3 p0, p1;
    for (size_t i = b + 1; i < e; ++i) {
        const double v = toDouble(pairs_[i].value);
        switch (pairs_[i].code) {
        case 10: p0.x = v; break;
        case 20: p0.y = v; break;
        case 30: p0.z = v; break;
        case 11: p1.x = v; break;
        case 21: p1.y = v; break;
        case 31: p1.z = v; break;
        default: break;
        }
    }
    RawPolyline pl{s, {p0.x, p0.y, p0.z, p1.x, p1.y, p1.z}, false};
    polylines_.push_back(std::move(pl));
}

void Reader::readCircle(size_t b, size_t e, const Shape &s, const Common &c, bool arc)
{
    Vec3 centre;
    double r = 0, start = 0, end = 360;
    for (size_t i = b + 1; i < e; ++i) {
        const double v = toDouble(pairs_[i].value);
        switch (pairs_[i].code) {
        case 10: centre.x = v; break;
        case 20: centre.y = v; break;
        case 30: centre.z = v; break;
        case 40: r = v; break;
        case 50: start = v; break;
        case 51: end = v; break;
        default: break;
        }
    }
    if (r <= 0) {
        ++malformed_;
        return;
    }
    double sweep = 360.0;
    if (arc) {
        sweep = std::fmod(end - start, 360.0);
        if (sweep <= 0)
            sweep += 360.0;
        // Two angles of the file far enough apart overflow their
        // difference, and the sweep is NaN: no curve can be drawn from it
        if (!std::isfinite(sweep)) {
            ++malformed_;
            return;
        }
    } else {
        start = 0;
    }
    RawPolyline pl{s, {}, !arc};
    appendArc(pl.points, Ocs::from(c.extrusion), centre.x, centre.y, centre.z, r,
              start * kPi / 180.0, sweep * kPi / 180.0, true);
    polylines_.push_back(std::move(pl));
}

std::vector<double> Reader::bulgePolyline(const std::vector<Vertex2d> &v, bool closed,
                                          double elevation, const Ocs &ocs) const
{
    std::vector<double> out;
    if (v.empty())
        return out;
    auto put = [&](double x, double y) {
        const Vec3 p = ocs.toWcs(x, y, elevation);
        out.insert(out.end(), {p.x, p.y, p.z});
    };
    put(v[0].x, v[0].y);
    const size_t count = closed ? v.size() : v.size() - 1;
    for (size_t i = 0; i < count; ++i) {
        const Vertex2d &a = v[i];
        const Vertex2d &b = v[(i + 1) % v.size()];
        const double dx = b.x - a.x, dy = b.y - a.y;
        const double chord = std::hypot(dx, dy);
        if (a.bulge != 0 && chord > 0) {
            // bulge = tan(included angle / 4), positive counter-clockwise;
            // the centre lies left of the chord at chord/2 * cot(angle/2)
            const double angle = 4.0 * std::atan(a.bulge);
            const double r = chord / (2.0 * std::sin(std::abs(angle) / 2.0));
            const double off = chord / 2.0 * (1.0 - a.bulge * a.bulge) / (2.0 * a.bulge);
            const double cx = (a.x + b.x) / 2.0 - dy / chord * off;
            const double cy = (a.y + b.y) / 2.0 + dx / chord * off;
            const double a0 = std::atan2(a.y - cy, a.x - cx);
            // Coordinates near the limit of a double overflow the centre:
            // the segment is then drawn straight
            const int n = std::isfinite(cx) && std::isfinite(cy) && std::isfinite(a0)
                              ? segments(r, angle) : 1;
            for (int k = 1; k < n; ++k) {
                const double t = a0 + angle * k / n;
                put(cx + r * std::cos(t), cy + r * std::sin(t));
            }
        }
        put(b.x, b.y);
    }
    return out;
}

void Reader::readLwPolyline(size_t b, size_t e, const Shape &s, const Common &c)
{
    std::vector<Vertex2d> v;
    bool closed = false;
    double elevation = 0;
    for (size_t i = b + 1; i < e; ++i) {
        const Pair &p = pairs_[i];
        switch (p.code) {
        case 70: closed = toInt(p.value) & 1; break;
        case 38: elevation = toDouble(p.value); break;
        case 10: v.push_back({toDouble(p.value), 0, 0}); break;
        case 20: if (!v.empty()) v.back().y = toDouble(p.value); break;
        case 42: if (!v.empty()) v.back().bulge = toDouble(p.value); break;
        default: break;
        }
    }
    if (v.size() < 2) {
        ++malformed_;
        return;
    }
    RawPolyline pl{s, bulgePolyline(v, closed, elevation, Ocs::from(c.extrusion)), closed};
    polylines_.push_back(std::move(pl));
}

void Reader::readPolyline(const std::vector<std::pair<size_t, size_t>> &records,
                          size_t first, size_t last, const Shape &s, const Common &c)
{
    const auto [hb, he] = records[first];
    int flags = 0, m = 0, n = 0;
    double elevation = 0;
    for (size_t i = hb + 1; i < he; ++i) {
        switch (pairs_[i].code) {
        case 70: flags = toInt(pairs_[i].value); break;
        case 30: elevation = toDouble(pairs_[i].value); break;
        case 71: m = toInt(pairs_[i].value); break;
        case 72: n = toInt(pairs_[i].value); break;
        default: break;
        }
    }

    struct V { Vec3 p; double bulge = 0; int flags = 0; int idx[4] = {0, 0, 0, 0}; };
    std::vector<V> verts;
    for (size_t r = first + 1; r <= last; ++r) {
        const auto [vb, ve] = records[r];
        if (pairs_[vb].value != "VERTEX")
            continue;
        V v;
        for (size_t i = vb + 1; i < ve; ++i) {
            const Pair &p = pairs_[i];
            switch (p.code) {
            case 10: v.p.x = toDouble(p.value); break;
            case 20: v.p.y = toDouble(p.value); break;
            case 30: v.p.z = toDouble(p.value); break;
            case 42: v.bulge = toDouble(p.value); break;
            case 70: v.flags = toInt(p.value); break;
            case 71: case 72: case 73: case 74: v.idx[p.code - 71] = toInt(p.value); break;
            default: break;
            }
        }
        verts.push_back(v);
    }

    if (flags & 64) {
        // Polyface mesh: the points first (flag 64 + 128), then face
        // records (flag 128 alone) naming up to four of them, 1-based; a
        // negative index only hides that edge
        RawMesh mesh{s, {}, {}};
        std::vector<quint32> map;
        for (const V &v : verts) {
            if ((v.flags & 128) && (v.flags & 64)) {
                map.push_back(quint32(mesh.positions.size() / 3));
                mesh.positions.insert(mesh.positions.end(), {v.p.x, v.p.y, v.p.z});
            }
        }
        // Every index is checked against the points read before it is
        // used, in 64 bits, so no value of the file can be negative or past
        // the end; one bad index makes the whole entity malformed
        for (const V &v : verts) {
            if (!(v.flags & 128) || (v.flags & 64))
                continue;
            std::vector<quint32> corners;
            for (int k = 0; k < 4; ++k) {
                const qint64 i = qAbs(qint64(v.idx[k]));
                if (i == 0)
                    continue;
                if (i > qint64(map.size())) {
                    ++malformed_;
                    return;
                }
                corners.push_back(map[size_t(i - 1)]);
            }
            addFace(mesh, corners);
        }
        if (!mesh.indices.empty())
            meshes_.push_back(std::move(mesh));
        return;
    }

    if (flags & 16) {
        // Polygon mesh: m by n points, row after row; closed in m (flag 1)
        // and in n (flag 32)
        // The product in 64 bits: two counts of the file must not wrap
        // around to the number of points that happen to be there
        if (m < 2 || n < 2 || qint64(m) * qint64(n) != qint64(verts.size())) {
            ++malformed_;
            return;
        }
        RawMesh mesh{s, {}, {}};
        for (const V &v : verts)
            mesh.positions.insert(mesh.positions.end(), {v.p.x, v.p.y, v.p.z});
        const bool closedM = flags & 1, closedN = flags & 32;
        const int rows = closedM ? m : m - 1, cols = closedN ? n : n - 1;
        for (int i = 0; i < rows; ++i) {
            for (int j = 0; j < cols; ++j) {
                const auto at = [&](int a, int b) { return quint32((a % m) * n + (b % n)); };
                addFace(mesh, {at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i + 1, j)});
            }
        }
        meshes_.push_back(std::move(mesh));
        return;
    }

    // Spline frame control points (vertex flag 16) are not on the curve
    RawPolyline pl{s, {}, bool(flags & 1)};
    if (flags & 8) {
        // 3D polyline: world coordinates, no bulges
        for (const V &v : verts)
            if (!(v.flags & 16))
                pl.points.insert(pl.points.end(), {v.p.x, v.p.y, v.p.z});
        if (pl.closed && pl.points.size() >= 6)
            pl.points.insert(pl.points.end(), {pl.points[0], pl.points[1], pl.points[2]});
    } else {
        std::vector<Vertex2d> v2;
        for (const V &v : verts)
            if (!(v.flags & 16))
                v2.push_back({v.p.x, v.p.y, v.bulge});
        pl.points = bulgePolyline(v2, pl.closed, elevation, Ocs::from(c.extrusion));
    }
    if (pl.points.size() < 6) {
        ++malformed_;
        return;
    }
    polylines_.push_back(std::move(pl));
}

void Reader::read3dFace(size_t b, size_t e, const Shape &s)
{
    std::array<Vec3, 4> c{};
    for (size_t i = b + 1; i < e; ++i) {
        const int code = pairs_[i].code;
        if (code < 10 || code > 33 || code % 10 > 3)
            continue;
        const double v = toDouble(pairs_[i].value);
        Vec3 &p = c[size_t(code % 10)];
        if (code < 20) p.x = v;
        else if (code < 30) p.y = v;
        else p.z = v;
    }
    RawMesh mesh{s, {}, {}};
    for (const Vec3 &p : c)
        mesh.positions.insert(mesh.positions.end(), {p.x, p.y, p.z});
    // A triangle repeats its third corner as the fourth
    if (same(c[2], c[3]))
        addFace(mesh, {0, 1, 2});
    else
        addFace(mesh, {0, 1, 2, 3});
    if (mesh.indices.empty())
        return;
    if (same(c[2], c[3]))
        mesh.positions.resize(9);
    meshes_.push_back(std::move(mesh));
}

void Reader::readMesh(size_t b, size_t e, const Shape &s)
{
    // AcDbSubDMesh: 91 subdivision level, 92 point count and the points,
    // 93 face list size and the list (a corner count, then that many point
    // indices, per face), 94 edges, 95 creases; overrides follow and are
    // not read.
    //
    // Every count of the file is checked against the pairs the record still
    // holds before anything is sized by it, and every index against the
    // points read. An entity with one count or index that does not fit is
    // malformed as a whole: it is counted, and no mesh is built from it.
    RawMesh mesh{s, {}, {}};
    int level = -1;
    bool pointsRead = false;
    std::vector<int> faceList;
    bool facesRead = false;
    bool creased = false;
    auto left = [&](size_t at) { return qint64(e - at); };
    size_t i = b + 1;
    while (i < e) {
        const Pair &p = pairs_[i];
        if (p.code == 91 && level < 0) {
            level = toInt(p.value);
            ++i;
        } else if (p.code == 92 && !pointsRead) {
            const qint64 count = toInt(p.value);
            ++i;
            if (count < 0 || count * 3 > left(i)) {
                ++malformed_;
                return;
            }
            mesh.positions.reserve(size_t(count) * 3);
            Vec3 v;
            qint64 read = 0;
            while (i < e && read < count) {
                const Pair &q = pairs_[i];
                if (q.code == 10) v.x = toDouble(q.value);
                else if (q.code == 20) v.y = toDouble(q.value);
                else if (q.code == 30) {
                    v.z = toDouble(q.value);
                    mesh.positions.insert(mesh.positions.end(), {v.x, v.y, v.z});
                    ++read;
                } else break;
                ++i;
            }
            if (read != count) {
                ++malformed_;
                return;
            }
            pointsRead = true;
        } else if (p.code == 93 && !facesRead) {
            const qint64 size = toInt(p.value);
            ++i;
            if (size < 0 || size > left(i)) {
                ++malformed_;
                return;
            }
            faceList.reserve(size_t(size));
            for (qint64 k = 0; k < size; ++k, ++i) {
                if (pairs_[i].code != 90) {
                    ++malformed_;
                    return;
                }
                faceList.push_back(toInt(pairs_[i].value));
            }
            facesRead = true;
        } else if (p.code == 94) {
            const qint64 edges = toInt(p.value);
            ++i;
            for (qint64 k = 0; k < 2 * edges && i < e && pairs_[i].code == 90; ++k)
                ++i;
        } else if (p.code == 95) {
            const qint64 creases = toInt(p.value);
            ++i;
            for (qint64 k = 0; k < creases && i < e && pairs_[i].code == 140; ++k, ++i)
                if (toDouble(pairs_[i].value) != 0)
                    creased = true;
            break;
        } else {
            ++i;
        }
    }

    const qint64 points = qint64(mesh.positions.size() / 3);
    size_t k = 0;
    while (k < faceList.size()) {
        const qint64 corners = faceList[k++];
        if (corners <= 0 || corners > qint64(faceList.size() - k)) {
            ++malformed_;
            return;
        }
        std::vector<quint32> face;
        for (qint64 c = 0; c < corners; ++c) {
            const qint64 idx = faceList[k + size_t(c)];
            if (idx < 0 || idx >= points) {
                ++malformed_;
                return;
            }
            face.push_back(quint32(idx));
        }
        k += size_t(corners);
        addFace(mesh, face);
    }

    if (level > 0)
        ++subdivided_;
    if (creased)
        ++creased_;
    if (!mesh.indices.empty())
        meshes_.push_back(std::move(mesh));
}

// Breaks one face into triangles that keep its winding. A face with more
// than three corners need not be convex: up to kMaxClippedCorners it is cut
// by ear clipping in the plane it lies in, beyond that as a fan.
void Reader::addFace(RawMesh &mesh, const std::vector<quint32> &corners)
{
    const size_t n = corners.size();
    if (n < 3) {
        if (n > 0)
            ++degenerateFaces_;
        return;
    }
    auto at = [&](quint32 i) {
        return Vec3{mesh.positions[i * 3], mesh.positions[i * 3 + 1], mesh.positions[i * 3 + 2]};
    };
    auto addTriangle = [&](quint32 a, quint32 b, quint32 c) {
        mesh.indices.insert(mesh.indices.end(), {a, b, c});
    };
    if (n == 3) {
        addTriangle(corners[0], corners[1], corners[2]);
        return;
    }
    // Ear clipping costs up to the cube of the corner count, and a MESH
    // face's corner count comes from the file: beyond this many corners a
    // face is cut as a fan, which is right for a convex face, and counted.
    if (n > kMaxClippedCorners) {
        ++fannedFaces_;
        for (size_t i = 1; i + 1 < n; ++i)
            addTriangle(corners[0], corners[i], corners[i + 1]);
        return;
    }

    // Newell's normal, then project onto the plane of its largest component
    Vec3 normal;
    for (size_t i = 0; i < n; ++i) {
        const Vec3 a = at(corners[i]), b = at(corners[(i + 1) % n]);
        normal.x += (a.y - b.y) * (a.z + b.z);
        normal.y += (a.z - b.z) * (a.x + b.x);
        normal.z += (a.x - b.x) * (a.y + b.y);
    }
    const double ax = std::abs(normal.x), ay = std::abs(normal.y), az = std::abs(normal.z);
    struct P2 { double u, v; };
    std::vector<P2> q(n);
    double sign = 1;
    for (size_t i = 0; i < n; ++i) {
        const Vec3 p = at(corners[i]);
        if (az >= ax && az >= ay) { q[i] = {p.x, p.y}; sign = normal.z < 0 ? -1 : 1; }
        else if (ax >= ay)        { q[i] = {p.y, p.z}; sign = normal.x < 0 ? -1 : 1; }
        else                      { q[i] = {p.z, p.x}; sign = normal.y < 0 ? -1 : 1; }
    }
    auto crossAt = [&](size_t a, size_t b, size_t c) {
        return sign * ((q[b].u - q[a].u) * (q[c].v - q[b].v) - (q[b].v - q[a].v) * (q[c].u - q[b].u));
    };
    auto inside = [&](size_t p, size_t a, size_t b, size_t c) {
        return crossAt(a, b, p) >= 0 && crossAt(b, c, p) >= 0 && crossAt(c, a, p) >= 0;
    };

    std::vector<size_t> ring(n);
    for (size_t i = 0; i < n; ++i)
        ring[i] = i;
    while (ring.size() > 3) {
        bool clipped = false;
        const size_t m = ring.size();
        for (size_t i = 0; i < m && !clipped; ++i) {
            const size_t a = ring[(i + m - 1) % m], b = ring[i], c = ring[(i + 1) % m];
            if (crossAt(a, b, c) <= 0)
                continue;
            bool ear = true;
            for (size_t j : ring) {
                if (j != a && j != b && j != c && inside(j, a, b, c)) {
                    ear = false;
                    break;
                }
            }
            if (!ear)
                continue;
            addTriangle(corners[a], corners[b], corners[c]);
            ring.erase(ring.begin() + std::ptrdiff_t(i));
            clipped = true;
        }
        if (!clipped) {
            // Degenerate or self-intersecting: a fan keeps every corner
            for (size_t i = 1; i + 1 < ring.size(); ++i)
                addTriangle(corners[ring[0]], corners[ring[i]], corners[ring[i + 1]]);
            return;
        }
    }
    addTriangle(corners[ring[0]], corners[ring[1]], corners[ring[2]]);
}

void Reader::finish()
{
    // Extents of everything read, and the origin every position is made
    // relative to before it becomes a 32-bit float
    const double inf = std::numeric_limits<double>::infinity();
    Vec3 lo{inf, inf, inf}, hi{-inf, -inf, -inf};
    auto grow = [&](const std::vector<double> &v) {
        for (size_t i = 0; i + 2 < v.size(); i += 3) {
            lo.x = std::min(lo.x, v[i]);     hi.x = std::max(hi.x, v[i]);
            lo.y = std::min(lo.y, v[i + 1]); hi.y = std::max(hi.y, v[i + 1]);
            lo.z = std::min(lo.z, v[i + 2]); hi.z = std::max(hi.z, v[i + 2]);
        }
    };
    for (const auto &m : meshes_) grow(m.positions);
    for (const auto &p : polylines_) grow(p.points);
    d_.hasExtents = lo.x <= hi.x;
    if (d_.hasExtents) {
        d_.extentsMin = lo;
        d_.extentsMax = hi;
        // Halved first: the sum of two coordinates near the limit of a
        // double overflows
        d_.origin = {lo.x / 2 + hi.x / 2, lo.y / 2 + hi.y / 2, lo.z / 2 + hi.z / 2};
    }
    const Vec3 o = d_.origin;
    auto relative = [&](const std::vector<double> &v) {
        std::vector<float> out(v.size());
        for (size_t i = 0; i + 2 < v.size(); i += 3) {
            out[i] = float(v[i] - o.x);
            out[i + 1] = float(v[i + 1] - o.y);
            out[i + 2] = float(v[i + 2] - o.z);
        }
        return out;
    };
    d_.meshes.reserve(meshes_.size());
    for (auto &m : meshes_) {
        Mesh mesh;
        static_cast<Shape &>(mesh) = m.shape;
        mesh.positions = relative(m.positions);
        mesh.indices = std::move(m.indices);
        d_.meshes.push_back(std::move(mesh));
    }
    d_.polylines.reserve(polylines_.size());
    for (auto &p : polylines_) {
        Polyline pl;
        static_cast<Shape &>(pl) = p.shape;
        pl.points = relative(p.points);
        pl.closed = p.closed;
        d_.polylines.push_back(std::move(pl));
    }

    auto note = [&](int count, const char *what) {
        if (count > 0)
            d_.warnings << QStringLiteral("%1: %2").arg(QLatin1String(what)).arg(count);
    };
    note(subdivided_, "MESH entities with a subdivision level above 0, read at level 0");
    note(creased_, "MESH entities with creases, read without them");
    note(paperSpace_, "entities in paper space, not read");
    note(invisible_, "invisible entities, not read");
    note(byBlock_, "entities coloured BYBLOCK outside a block, given colour 7");
    note(malformed_, "malformed entities or faces, not read");
    note(degenerateFaces_, "faces with fewer than three corners, not read");
    note(fannedFaces_, "faces with more than 64 corners, cut as a fan from their first corner");
}

} // namespace

ReadResult readDxf(const QByteArray &content, const ReadOptions &options)
{
    return Reader(options).run(content);
}

ReadResult readDxfFile(const QString &path, const ReadOptions &options)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        ReadResult r;
        r.error = QStringLiteral("cannot open %1: %2").arg(path, f.errorString());
        return r;
    }
    return readDxf(f.readAll(), options);
}

} // namespace Clayground::Cad
