// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "dxfreader.h"

#include "body.h"
#include "vec3.h"

#include <QByteArrayView>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

namespace Clayground::Cad {

int Drawing::layerIndex(const QString &name) const
{
    for (size_t i = 0; i < layers.size(); ++i)
        if (layers[i].name == name)
            return int(i);
    return -1;
}

const Affine &Drawing::place(const Placed &p) const
{
    static const Affine still;
    return p.part < 0 ? still : parts[size_t(p.part)].place;
}

const Affine *Drawing::moved(const Placed &p) const
{
    if (p.part < 0)
        return nullptr;
    const Part &part = parts[size_t(p.part)];
    return part.entityType == QLatin1String("INSERT") ? &part.place : nullptr;
}

int Drawing::triangleCount() const
{
    int n = 0;
    for (const Placed &p : placed)
        if (p.mesh >= 0)
            n += meshes[size_t(p.mesh)].triangleCount();
    return n;
}

int Drawing::segmentCount() const
{
    int n = 0;
    for (const Placed &p : placed)
        if (p.polyline >= 0)
            n += std::max(0, polylines[size_t(p.polyline)].pointCount() - 1);
    return n;
}

int Drawing::meshCount() const
{
    return int(std::count_if(placed.begin(), placed.end(),
                             [](const Placed &p) { return p.mesh >= 0; }));
}

int Drawing::polylineCount() const
{
    return int(std::count_if(placed.begin(), placed.end(),
                             [](const Placed &p) { return p.polyline >= 0; }));
}

Affine operator*(const Affine &a, const Affine &b)
{
    Affine out;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c)
            out.m[r][c] = a.m[r][0] * b.m[0][c] + a.m[r][1] * b.m[1][c] + a.m[r][2] * b.m[2][c]
                          + (c == 3 ? a.m[r][3] : 0.0);
    return out;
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
    // A letter the code page lacks: \U+00C4
    for (qsizetype at = 0; (at = s.indexOf(QLatin1String("\\U+"), at)) >= 0; ++at) {
        bool ok = false;
        const uint code = s.mid(at + 3, 4).toUInt(&ok, 16);
        if (ok && s.size() >= at + 7)
            s.replace(at, 7, QChar(char16_t(code)));
    }
    return s;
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
    QString handle;
    bool isPart = false;        // where it stands by itself
    QMap<QString, int> missing; // of a solid body
};

struct RawPolyline
{
    Shape shape;
    std::vector<double> points;
    bool closed = false;
};

struct Block;

// A block placed somewhere
struct Insert
{
    QString name;
    // Looked up once, however often this stands in a block that is placed:
    // the block, if the file holds it, and the name its parts go by
    Block *block = nullptr;
    QString shown;
    QString handle;
    Shape shape;
    Affine place;               // turns, scales and moves, without the base point
    Vec3 column, row;           // from one of a row to the next
    int columns = 1, rows = 1;
    QList<QPair<QString, QString>> attributes;
};

// What model space or a block holds
struct Content
{
    std::vector<RawMesh> meshes;
    std::vector<RawPolyline> polylines;
    std::vector<Insert> inserts;
    QMap<QString, int> unread;      // entity types that are not read
    QMap<QString, int> missing;     // what its solid bodies lack, and damage
    std::vector<RawMesh> lost;      // parts of model space that are damaged
};

struct Block
{
    size_t begin = 0, end = 0;      // its records
    Vec3 base;
    bool external = false;          // its content is in another file
    bool read = false;
    bool placing = false;           // it is being placed right now
    int kept = -1;                  // in Drawing::blocks
    Content content;
    // What a part of this block lacks: one list for all of its places
    QMap<QString, int> missed;
    // Its shapes are kept relative to their middle, and the first of them
    // in the drawing, as they are and mirrored
    Vec3 middle;
    int meshes = -1, polylines = -1;
    int mirroredMeshes = -1, mirroredPolylines = -1;
};

// What a shape in a block takes from the place of the block
struct Place
{
    Affine world;
    int layer = 0;
    Rgb color = 0;
    int frozen = -1;                // the layer that hides all of it
    int part = -1;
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
    QString handle;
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
    void readBlockRecords(size_t b, size_t e);
    void readBlocks(size_t b, size_t e);
    void readBodyData(size_t b, size_t e);
    void readEntities(size_t b, size_t e);
    void readUsedBlocks();
    void placeAll();
    void placeContent(const Content &content, const Block *block, const Place &at, int depth);
    void placeInsert(const Insert &insert, const Place &at, int depth);
    void keepShapes(Block &block, bool mirrored);
    void keepBlocks();
    void finish();
    bool goOn(double done);
    bool keeps(qint64 triangles, qint64 points);
    bool fits(double triangles, double points, double parts);
    void noteDamage(const QString &type, int before, size_t b, size_t e, const Common &c);
    void fail(const QString &why);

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
    void readInsert(const std::vector<std::pair<size_t, size_t>> &records, size_t first,
                    size_t last, const Shape &s, const Common &c);
    void readSolid(size_t b, size_t e, const Shape &s, const Common &c);

    int segments(double radius, double sweep) const
    {
        return curveSegments(radius, sweep, opt_.tolerance);
    }
    void appendArc(std::vector<double> &out, const Ocs &ocs, double cx, double cy,
                   double z, double r, double a0, double sweep, bool withFirst) const;
    std::vector<double> bulgePolyline(const std::vector<Vertex2d> &v, bool closed,
                                      double elevation, const Ocs &ocs);
    void addFace(RawMesh &mesh, const std::vector<quint32> &corners);

    ReadOptions opt_;
    std::vector<Pair> pairs_;
    Drawing d_;
    Content model_;
    Content *into_ = &model_;       // what is being read
    bool inBlock_ = false;
    QHash<QString, int> layerIndex_;
    QHash<QString, Block> blocks_;              // by name in small letters
    // The name a block goes by where it is not its own: "*u12" -> the block it
    // is a copy of, and what Clayground wrote as "Wall (2)" -> "Wall"
    QHash<QString, QString> originals_;
    QHash<quint64, std::pair<size_t, size_t>> bodyData_;    // by handle

    QElapsedTimer clock_;
    QString error_;
    bool interrupted_ = false;
    size_t pairsRead_ = 0;
    // Kept while reading, and drawn once everything is placed
    qint64 keptTriangles_ = 0, keptPoints_ = 0;
    qint64 triangles_ = 0, points_ = 0;
    qint64 placedSince_ = 0;        // since goOn() was last asked

    int external_ = 0;
    int recursive_ = 0;
    int textBodies_ = 0;
    int coarserBodies_ = 0;
    int flatInserts_ = 0;
    QMap<QString, int> bodyMissing_;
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
    pairs_.reserve(size_t(std::min<qint64>(content.count('\n') / 2 + 1, opt_.maxValues)));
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
        if ((pairs_.size() & 0xffff) == 0 && !goOn(0.3 * double(pos) / double(n)))
            return false;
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
        if (qint64(pairs_.size()) >= opt_.maxValues) {
            *error = QStringLiteral("the file is too large: more than %1 values")
                         .arg(opt_.maxValues);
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
    if (content.size() > opt_.maxBytes) {
        result.error = QStringLiteral("the file is too large: %1 MB, and at most %2 MB are read")
                           .arg(content.size() >> 20).arg(opt_.maxBytes >> 20);
        return result;
    }
    clock_.start();
    auto ended = [&] {
        result.error = error_;
        result.interrupted = interrupted_;
        return result;
    };
    if (!tokenize(content, &result.error))
        return interrupted_ ? ended() : result;

    d_.layers.push_back({QStringLiteral("0"), aciColor(7), true, false});
    layerIndex_.insert(QStringLiteral("0"), 0);

    // The sections first, then what they hold: the shapes of solid bodies
    // stand at the end of a file and its blocks before the layers' colours
    // would be known in some
    struct Section { QByteArrayView name; size_t begin, end; };
    std::vector<Section> sections;
    size_t i = 0;
    const size_t n = pairs_.size();
    while (i < n) {
        if (pairs_[i].code == 0 && pairs_[i].value == "SECTION") {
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
            sections.push_back({name, b, e});
            i = e + 1;
        } else if (pairs_[i].code == 0 && pairs_[i].value == "EOF") {
            break;
        } else {
            ++i;
        }
    }
    if (sections.empty()) {
        result.error = QStringLiteral("no SECTION found - the file is not a DXF");
        return result;
    }
    const std::pair<const char *, void (Reader::*)(size_t, size_t)> readers[] = {
        {"HEADER", &Reader::readHeader},     {"TABLES", &Reader::readTables},
        {"ACDSDATA", &Reader::readBodyData}, {"BLOCKS", &Reader::readBlocks},
        {"ENTITIES", &Reader::readEntities}};
    for (const auto &[name, read] : readers)
        for (const Section &section : sections)
            if (section.name == name && error_.isEmpty())
                (this->*read)(section.begin, section.end);
    if (error_.isEmpty())
        readUsedBlocks();
    if (error_.isEmpty())
        placeAll();
    if (!error_.isEmpty())
        return ended();
    finish();
    if (!error_.isEmpty())
        return ended();
    if (opt_.progress)
        opt_.progress(1.0);
    result.ok = true;
    result.drawing = std::move(d_);
    return result;
}

void Reader::fail(const QString &why)
{
    if (error_.isEmpty())
        error_ = why;
}

// Says how far reading is and whether to go on: not when it was ended from
// outside or takes too long
bool Reader::goOn(double done)
{
    if (!error_.isEmpty())
        return false;
    if (opt_.cancelled && opt_.cancelled->load()) {
        interrupted_ = true;
        fail(QStringLiteral("reading the file was ended"));
        return false;
    }
    if (opt_.maxSeconds > 0 && double(clock_.elapsed()) > opt_.maxSeconds * 1000) {
        interrupted_ = true;
        fail(QStringLiteral("reading the file took longer than %1 s").arg(opt_.maxSeconds));
        return false;
    }
    if (opt_.progress)
        opt_.progress(std::clamp(done, 0.0, 1.0));
    return true;
}

// Counts what is kept of the file, before much more of it is made
bool Reader::keeps(qint64 triangles, qint64 points)
{
    keptTriangles_ += triangles;
    keptPoints_ += points;
    return fits(double(keptTriangles_), double(keptPoints_), 0);
}

// Whether a drawing of this size is read, with a message when it is not. In
// double, as the numbers of a file multiply past 64 bits.
bool Reader::fits(double triangles, double points, double parts)
{
    if (parts > opt_.maxParts)
        fail(QStringLiteral("the file is too large: more than %1 parts").arg(opt_.maxParts));
    else if (triangles > double(opt_.maxTriangles))
        fail(QStringLiteral("the file is too large: more than %1 triangles")
                 .arg(opt_.maxTriangles));
    else if (points > double(opt_.maxPoints))
        fail(QStringLiteral("the file is too large: more than %1 corners and points of lines")
                 .arg(opt_.maxPoints));
    return error_.isEmpty();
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

// A block whose size was changed where it is placed becomes a copy with a
// name like *U12. Its record says which block it is a copy of. A record of a
// file that Clayground wrote has the name of an object that had to share it
// with others (#857).
void Reader::readBlockRecords(size_t b, size_t e)
{
    QHash<quint64, QString> names;
    std::vector<std::pair<QString, quint64>> copies;
    for (size_t i = b; i < e; ++i) {
        if (pairs_[i].code != 0 || pairs_[i].value != "BLOCK_RECORD")
            continue;
        QString name;
        quint64 handle = 0, original = 0;
        bool tag = false, ours = false;
        QString given;
        size_t j = i + 1;
        for (; j < e && pairs_[j].code != 0; ++j) {
            const Pair &p = pairs_[j];
            if (p.code == 2)
                name = toText(p.value);
            else if (p.code == 5)
                handle = p.value.toULongLong(nullptr, 16);
            else if (p.code == 1001) {
                tag = p.value == "AcDbBlockRepBTag";
                ours = p.value == kNameTag;
            } else if (p.code == 1000 && ours)
                given = toText(p.value);
            else if (p.code == 1005 && tag)
                original = p.value.toULongLong(nullptr, 16);
        }
        names.insert(handle, name);
        if (original && name.startsWith(QLatin1Char('*')))
            copies.push_back({name.toLower(), original});
        else if (!given.isEmpty())
            originals_.insert(name.toLower(), given);
        i = j - 1;
    }
    for (const auto &[copy, original] : copies)
        if (const QString name = names.value(original); !name.isEmpty())
            originals_.insert(copy, name);
}

void Reader::readTables(size_t b, size_t e)
{
    readBlockRecords(b, e);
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
        const int existing = layerIndex_.value(layer.name, -1);
        if (existing >= 0) {
            d_.layers[size_t(existing)] = layer;
        } else if (!layer.name.isEmpty()) {
            layerIndex_.insert(layer.name, int(d_.layers.size()));
            d_.layers.push_back(layer);
        }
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
        case 5: c.handle = toText(p.value); break;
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
    const int i = layerIndex_.value(name, -1);
    if (i >= 0)
        return i;
    // A layer the table does not list: CAD programs show it in colour 7
    layerIndex_.insert(name, int(d_.layers.size()));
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
        if (inBlock_)
            s.colorFromBlock = true;
        else
            ++byBlock_;
        s.color = aciColor(7);
    } else {
        s.color = aciColor(c.aci);
    }
    return s;
}

// The entities that hold a solid body or the skin of one
bool isSolid(const QString &type)
{
    static const QLatin1String types[] = {
        QLatin1String("3DSOLID"),         QLatin1String("BODY"),
        QLatin1String("REGION"),          QLatin1String("SURFACE"),
        QLatin1String("PLANESURFACE"),    QLatin1String("EXTRUDEDSURFACE"),
        QLatin1String("REVOLVEDSURFACE"), QLatin1String("SWEPTSURFACE"),
        QLatin1String("LOFTEDSURFACE"),   QLatin1String("NURBSURFACE")};
    return std::find(std::begin(types), std::end(types), type) != std::end(types);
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

        pairsRead_ += re - rb;
        if ((r & 0xff) == 0
            && !goOn(0.3 + 0.6 * double(pairsRead_) / double(pairs_.size())))
            return;

        // A POLYLINE owns the VERTEX records up to its SEQEND, an INSERT the
        // ATTRIBs
        size_t last = r;
        if (type == QLatin1String("POLYLINE") || type == QLatin1String("INSERT")) {
            const char *owned = type == QLatin1String("INSERT") ? "ATTRIB" : "VERTEX";
            while (last + 1 < records.size()
                   && pairs_[records[last + 1].first].value == owned)
                ++last;
            if (last + 1 < records.size()
                && pairs_[records[last + 1].first].value == "SEQEND")
                ++last;
        }

        const Common c = common(rb, re);
        const int malformed = malformed_;
        const size_t meshes = into_->meshes.size(), polylines = into_->polylines.size();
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
            const size_t before = into_->meshes.size();
            readPolyline(records, r, last, shapeFor(type, c), c);
            if (into_->meshes.size() > before) {
                into_->meshes.back().handle = c.handle;
                into_->meshes.back().isPart = true;
            }
        } else if (type == QLatin1String("3DFACE")) {
            read3dFace(rb, re, shapeFor(type, c));
        } else if (type == QLatin1String("MESH")) {
            const size_t before = into_->meshes.size();
            readMesh(rb, re, shapeFor(type, c));
            if (into_->meshes.size() > before) {
                into_->meshes.back().handle = c.handle;
                into_->meshes.back().isPart = true;
            }
        } else if (type == QLatin1String("INSERT")) {
            readInsert(records, r, last, shapeFor(type, c), c);
        } else if (isSolid(type)) {
            readSolid(rb, re, shapeFor(type, c), c);
        } else if (type == QLatin1String("ATTDEF")) {
            // What a placed block is asked for; its answers are ATTRIBs
        } else if (type == QLatin1String("VERTEX") || type == QLatin1String("SEQEND")) {
            ++malformed_;   // outside a POLYLINE
        } else {
            into_->unread[type] += 1;
        }
        noteDamage(type, malformed, rb, re, c);
        qint64 triangles = 0, points = 0;
        for (size_t i = meshes; i < into_->meshes.size(); ++i) {
            triangles += qint64(into_->meshes[i].indices.size() / 3);
            points += qint64(into_->meshes[i].positions.size() / 3);
        }
        for (size_t i = polylines; i < into_->polylines.size(); ++i)
            points += qint64(into_->polylines[i].points.size() / 3);
        if (!keeps(triangles, points))
            return;
        r = last;
    }
}

// What was given up on while reading an entity is missing in what holds it. A
// mesh outside any block is a part, so it is one that lacks everything.
void Reader::noteDamage(const QString &type, int before, size_t b, size_t e, const Common &c)
{
    if (malformed_ == before)
        return;
    const QString what = QStringLiteral("damaged ") + type;
    into_->missing[what] += malformed_ - before;
    bool mesh = type == QLatin1String("MESH");
    if (type == QLatin1String("POLYLINE"))
        for (size_t i = b + 1; i < e; ++i)
            if (pairs_[i].code == 70)
                mesh = toInt(pairs_[i].value) & (16 | 64);
    if (mesh && !inBlock_)
        into_->lost.push_back({shapeFor(type, c), {}, {}, c.handle, true, {{what, 1}}});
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
    into_->polylines.push_back(std::move(pl));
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
    into_->polylines.push_back(std::move(pl));
}

std::vector<double> Reader::bulgePolyline(const std::vector<Vertex2d> &v, bool closed,
                                          double elevation, const Ocs &ocs)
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
            // One polyline can hold any number of arcs: asked here, counted
            // when it is done
            if (!fits(double(keptTriangles_), double(keptPoints_) + double(out.size() / 3) + n, 0))
                return out;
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
    into_->polylines.push_back(std::move(pl));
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
            into_->meshes.push_back(std::move(mesh));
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
        into_->meshes.push_back(std::move(mesh));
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
    into_->polylines.push_back(std::move(pl));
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
    into_->meshes.push_back(std::move(mesh));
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
        into_->meshes.push_back(std::move(mesh));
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

void Reader::readBlocks(size_t b, size_t e)
{
    for (size_t i = b; i < e; ++i) {
        if (pairs_[i].code != 0 || pairs_[i].value != "BLOCK")
            continue;
        Block block;
        QString name;
        size_t j = i + 1;
        for (; j < e && pairs_[j].code != 0; ++j) {
            const Pair &p = pairs_[j];
            switch (p.code) {
            case 2: name = toText(p.value); break;
            case 70: block.external = toInt(p.value) & (4 | 8); break;
            case 10: block.base.x = toDouble(p.value); break;
            case 20: block.base.y = toDouble(p.value); break;
            case 30: block.base.z = toDouble(p.value); break;
            default: break;
            }
        }
        block.begin = j;
        while (j < e && !(pairs_[j].code == 0 && pairs_[j].value == "ENDBLK"))
            ++j;
        block.end = j;
        if (!name.isEmpty() && !blocks_.contains(name.toLower()))
            blocks_.insert(name.toLower(), std::move(block));
        i = j;
    }
}

// Where the shape of each solid body stands: a CAD program writes them all
// into a section at the end of the file, each with the handle of its entity
void Reader::readBodyData(size_t b, size_t e)
{
    for (size_t i = b; i < e; ++i) {
        if (pairs_[i].code != 0 || pairs_[i].value != "ACDSRECORD")
            continue;
        size_t j = i + 1, begin = 0;
        quint64 handle = 0;
        bool data = false;
        for (; j < e && pairs_[j].code != 0; ++j) {
            const Pair &p = pairs_[j];
            if (p.code == 2)
                data = p.value == "ASM_Data";
            else if (p.code == 320)
                handle = p.value.toULongLong(nullptr, 16);
            else if (p.code == 310 && data && begin == 0)
                begin = j;
        }
        if (handle && begin && !bodyData_.contains(handle))
            bodyData_.insert(handle, {begin, j});
        i = j - 1;
    }
}

void Reader::readSolid(size_t b, size_t e, const Shape &s, const Common &c)
{
    RawMesh mesh{s, {}, {}, c.handle, true, {}};
    const auto data = bodyData_.constFind(c.handle.toULongLong(nullptr, 16));
    if (data == bodyData_.cend()) {
        // Before DXF 2013 the shape stood in the entity itself, as text
        bool text = false;
        for (size_t i = b + 1; i < e; ++i)
            text = text || (pairs_[i].code == 1 && !pairs_[i].value.isEmpty());
        if (text)
            ++textBodies_;
        else
            ++d_.bodiesWithoutShape;
        into_->unread[s.entityType] += 1;
    } else {
        qsizetype size = 0;
        for (size_t i = data->first; i < data->second; ++i)
            if (pairs_[i].code == 310)
                size += pairs_[i].value.size() / 2;
        QByteArray sab;
        sab.reserve(size);
        for (size_t i = data->first; i < data->second; ++i)
            if (pairs_[i].code == 310)
                sab += QByteArray::fromHex(pairs_[i].value.toByteArray());
        pairsRead_ += data->second - data->first;
        BodyOptions options;
        options.tolerance = opt_.tolerance;
        options.maxTriangles = opt_.maxBodyTriangles;
        const double done = 0.3 + 0.6 * double(pairsRead_) / double(pairs_.size());
        options.goOn = [this, done] { return goOn(done); };
        BodyMesh body = readBody(sab, options);
        for (auto it = body.missing.cbegin(); it != body.missing.cend(); ++it) {
            bodyMissing_[it.key()] += it.value();
            into_->missing[it.key()] += it.value();
        }
        coarserBodies_ += body.coarser;
        if (body.faces == 0)
            into_->unread[s.entityType] += 1;
        mesh.positions = std::move(body.positions);
        mesh.indices = std::move(body.indices);
        mesh.missing = std::move(body.missing);
        if (!goOn(done))
            return;
    }
    if (mesh.indices.empty() && mesh.missing.isEmpty())
        mesh.missing[s.entityType] = 1;
    into_->meshes.push_back(std::move(mesh));
}

void Reader::readInsert(const std::vector<std::pair<size_t, size_t>> &records, size_t first,
                        size_t last, const Shape &s, const Common &c)
{
    Insert insert;
    insert.shape = s;
    insert.handle = c.handle;
    Vec3 at, scale{1, 1, 1};
    double angle = 0, columnStep = 0, rowStep = 0;
    const auto [b, e] = records[first];
    for (size_t i = b + 1; i < e; ++i) {
        const Pair &p = pairs_[i];
        switch (p.code) {
        case 2: insert.name = toText(p.value); break;
        case 10: at.x = toDouble(p.value); break;
        case 20: at.y = toDouble(p.value); break;
        case 30: at.z = toDouble(p.value); break;
        case 41: scale.x = toDouble(p.value); break;
        case 42: scale.y = toDouble(p.value); break;
        case 43: scale.z = toDouble(p.value); break;
        case 44: columnStep = toDouble(p.value); break;
        case 45: rowStep = toDouble(p.value); break;
        case 50: angle = toDouble(p.value) * kPi / 180.0; break;
        case 70: insert.columns = std::max(1, toInt(p.value)); break;
        case 71: insert.rows = std::max(1, toInt(p.value)); break;
        default: break;
        }
    }
    for (size_t r = first + 1; r <= last; ++r) {
        const auto [ab, ae] = records[r];
        if (pairs_[ab].value != "ATTRIB")
            continue;
        QString tag, value;
        bool hasValue = false;
        for (size_t i = ab + 1; i < ae; ++i) {
            if (pairs_[i].code == 2) {
                tag = toText(pairs_[i].value);
            } else if (pairs_[i].code == 1 && !hasValue) {
                value = toText(pairs_[i].value);
                hasValue = true;
            }
        }
        insert.attributes.append({tag, value});
    }
    // Turned in the plane it was drawn in; the rows run along the turned
    // axes and are not scaled
    const Ocs ocs = Ocs::from(c.extrusion);
    const double co = std::cos(angle), si = std::sin(angle);
    const Vec3 x = ocs.toWcs(co, si, 0), y = ocs.toWcs(-si, co, 0), z = ocs.az;
    const Vec3 place = ocs.toWcs(at.x, at.y, at.z);
    const Vec3 columns[4] = {mul(x, scale.x), mul(y, scale.y), mul(z, scale.z), place};
    for (int k = 0; k < 4; ++k) {
        insert.place.m[0][k] = columns[k].x;
        insert.place.m[1][k] = columns[k].y;
        insert.place.m[2][k] = columns[k].z;
    }
    insert.column = mul(x, columnStep);
    insert.row = mul(y, rowStep);
    into_->inserts.push_back(std::move(insert));
}

// The blocks that are placed, however deep, each once. The others - arrow
// heads, the pictures of dimensions - are never looked at.
// What a part lacks of it. A point has no shape: it is counted among the
// unknown entities, and nobody misses it in a part.
QMap<QString, int> missedOf(const Content &content)
{
    QMap<QString, int> out = content.unread;
    out.remove(QStringLiteral("POINT"));
    for (auto it = content.missing.cbegin(); it != content.missing.cend(); ++it)
        out[it.key()] += it.value();
    return out;
}

void Reader::readUsedBlocks()
{
    std::vector<Block *> todo;
    auto use = [&](Content &content) {
        for (Insert &insert : content.inserts) {
            const QString key = insert.name.toLower();
            insert.shown = originals_.value(key, insert.name);
            const auto found = blocks_.find(key);
            Block *block = found == blocks_.end() ? nullptr : &found.value();
            insert.block = block;
            if (block && !block->read && !block->external) {
                block->read = true;
                todo.push_back(block);
            }
        }
    };
    use(model_);
    inBlock_ = true;
    while (!todo.empty() && error_.isEmpty()) {
        Block *block = todo.back();
        todo.pop_back();
        into_ = &block->content;
        readEntities(block->begin, block->end);
        block->missed = missedOf(block->content);
        use(block->content);
    }
    into_ = &model_;
    inBlock_ = false;
}

// The box around points, in double: file coordinates can lie far from zero
struct Box
{
    Vec3 lo{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(),
            std::numeric_limits<double>::infinity()};
    Vec3 hi{-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
            -std::numeric_limits<double>::infinity()};

    bool empty() const { return !(lo.x <= hi.x); }
    void grow(const Vec3 &p)
    {
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    void grow(const std::vector<double> &v)
    {
        for (size_t i = 0; i + 2 < v.size(); i += 3)
            grow(Vec3{v[i], v[i + 1], v[i + 2]});
    }
    void grow(const std::vector<float> &v, const Affine &at)
    {
        for (size_t i = 0; i + 2 < v.size(); i += 3)
            grow(at.map({v[i], v[i + 1], v[i + 2]}));
    }
    // Halved first: the sum of two coordinates near the limit of a double
    // overflows
    Vec3 middle() const
    {
        return empty() ? Vec3{}
                       : Vec3{lo.x / 2 + hi.x / 2, lo.y / 2 + hi.y / 2, lo.z / 2 + hi.z / 2};
    }
};

std::vector<float> relativeTo(const Vec3 &o, const std::vector<double> &v, bool mirrored)
{
    std::vector<float> out(v.size());
    for (size_t i = 0; i + 2 < v.size(); i += 3) {
        out[i] = mirrored ? -float(v[i] - o.x) : float(v[i] - o.x);
        out[i + 1] = float(v[i + 1] - o.y);
        out[i + 2] = float(v[i + 2] - o.z);
    }
    return out;
}

Mesh keptMesh(const RawMesh &raw, const Vec3 &middle, bool mirrored)
{
    Mesh mesh;
    static_cast<Shape &>(mesh) = raw.shape;
    mesh.positions = relativeTo(middle, raw.positions, mirrored);
    mesh.indices = raw.indices;
    if (mirrored)
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
            std::swap(mesh.indices[i + 1], mesh.indices[i + 2]);
    return mesh;
}

Polyline keptPolyline(const RawPolyline &raw, const Vec3 &middle, bool mirrored)
{
    Polyline pl;
    static_cast<Shape &>(pl) = raw.shape;
    pl.points = relativeTo(middle, raw.points, mirrored);
    pl.closed = raw.closed;
    return pl;
}

// The shapes of a block into the drawing, when it is first placed this way
// round
void Reader::keepShapes(Block &block, bool mirrored)
{
    int &meshes = mirrored ? block.mirroredMeshes : block.meshes;
    int &polylines = mirrored ? block.mirroredPolylines : block.polylines;
    if (meshes >= 0)
        return;
    if (block.meshes < 0 && block.mirroredMeshes < 0) {
        Box box;
        for (const RawMesh &m : block.content.meshes)
            box.grow(m.positions);
        for (const RawPolyline &p : block.content.polylines)
            box.grow(p.points);
        block.middle = box.middle();
        for (auto it = block.content.unread.cbegin(); it != block.content.unread.cend(); ++it)
            d_.unknownEntities[it.key()] += it.value();
    }
    meshes = int(d_.meshes.size());
    polylines = int(d_.polylines.size());
    for (const RawMesh &m : block.content.meshes)
        d_.meshes.push_back(keptMesh(m, block.middle, mirrored));
    for (const RawPolyline &p : block.content.polylines)
        d_.polylines.push_back(keptPolyline(p, block.middle, mirrored));
}

void Reader::placeContent(const Content &content, const Block *block, const Place &at, int depth)
{
    const bool mirrored = block && at.world.determinant() < 0;
    const int firstMesh = !block ? 0 : mirrored ? block->mirroredMeshes : block->meshes;
    const int firstPolyline = !block ? 0 : mirrored ? block->mirroredPolylines : block->polylines;
    auto placed = [&](const Shape &s) {
        Placed p;
        p.part = at.part;
        p.layer = block && s.layer == 0 ? at.layer : s.layer;
        p.color = s.colorFromLayer ? d_.layers[size_t(p.layer)].color
                  : s.colorFromBlock ? at.color : s.color;
        if (at.frozen >= 0)
            p.layer = at.frozen;
        return p;
    };
    for (size_t i = 0; i < content.meshes.size(); ++i) {
        const RawMesh &m = content.meshes[i];
        Placed p = placed(m.shape);
        if (!block && m.isPart) {
            Part part;
            part.name = part.entityType = m.shape.entityType;
            part.handle = m.handle;
            part.layer = p.layer;
            part.color = p.color;
            part.missing = m.missing;
            p.part = int(d_.parts.size());
            d_.parts.push_back(std::move(part));
        }
        if (m.indices.empty())
            continue;
        p.mesh = firstMesh + int(i);
        d_.placed.push_back(p);
    }
    for (const RawMesh &m : content.lost) {
        Part part;
        part.name = part.entityType = m.shape.entityType;
        part.handle = m.handle;
        part.layer = m.shape.layer;
        part.color = m.shape.color;
        part.missing = m.missing;
        d_.parts.push_back(std::move(part));
    }
    for (size_t i = 0; i < content.polylines.size(); ++i) {
        Placed p = placed(content.polylines[i].shape);
        p.polyline = firstPolyline + int(i);
        d_.placed.push_back(p);
    }
    placedSince_ += qint64(content.meshes.size() + content.polylines.size());
    if (placedSince_ > 0xffff) {
        placedSince_ = 0;
        goOn(0.9);
    }
    for (const Insert &insert : content.inserts) {
        if (!error_.isEmpty())
            return;
        placeInsert(insert, at, depth + 1);
    }
}

void Reader::placeInsert(const Insert &insert, const Place &at, int depth)
{
    Block *block = insert.block;
    Part part;
    part.entityType = insert.shape.entityType;
    part.name = insert.shown;
    part.handle = insert.handle;
    part.parent = at.part;
    part.attributes = insert.attributes;
    Place inside;
    inside.layer = depth > 1 && insert.shape.layer == 0 ? at.layer : insert.shape.layer;
    const Layer &layer = d_.layers[size_t(inside.layer)];
    inside.color = insert.shape.colorFromLayer ? layer.color
                   : insert.shape.colorFromBlock ? at.color : insert.shape.color;
    inside.frozen = at.frozen >= 0 ? at.frozen : layer.frozen ? inside.layer : -1;
    part.layer = inside.layer;
    part.color = inside.color;

    const bool external = block && block->external;
    const bool recursive = block && block->placing;
    const double size = (at.world * insert.place).determinant();
    const bool flat = !(std::abs(size) > 0) || !std::isfinite(size);
    if (!block) {
        // Counted like a type that is not read: nothing of it can be
        d_.unknownEntities[insert.shape.entityType] += 1;
        static const QMap<QString, int> lacks{{QStringLiteral("blocks the file does not hold"), 1}};
        part.missing = lacks;
    } else if (external) {
        ++external_;
        static const QMap<QString, int> lacks{{QStringLiteral("content in another file"), 1}};
        part.missing = lacks;
    } else if (recursive) {
        ++recursive_;
        static const QMap<QString, int> lacks{{QStringLiteral("blocks that contain themselves"), 1}};
        part.missing = lacks;
    } else if (flat) {
        ++flatInserts_;
        static const QMap<QString, int> lacks{{QStringLiteral("blocks with a size of 0"), 1}};
        part.missing = lacks;
    } else {
        if (depth > opt_.maxDepth) {
            fail(QStringLiteral("blocks lie more than %1 deep in each other").arg(opt_.maxDepth));
            return;
        }
        part.missing = block->missed;
    }
    const bool empty = !block || external || recursive || flat;
    // All of its rows at once, before the first of them is placed
    const double copies = double(insert.rows) * double(insert.columns);
    double triangles = 0, points = 0;
    if (!empty) {
        for (const RawMesh &m : block->content.meshes) {
            triangles += double(m.indices.size() / 3);
            points += m.indices.empty() ? 0.0 : double(m.positions.size() / 3);
        }
        for (const RawPolyline &p : block->content.polylines)
            points += double(p.points.size() / 3);
    }
    if (!fits(double(triangles_) + triangles * copies, double(points_) + points * copies,
              double(d_.parts.size()) + copies))
        return;
    triangles_ += qint64(triangles * copies);
    points_ += qint64(points * copies);
    const bool mirrored = size < 0;
    if (!empty) {
        keepShapes(*block, mirrored);
        block->placing = true;
    }
    for (int row = 0; row < insert.rows && error_.isEmpty(); ++row) {
        for (int column = 0; column < insert.columns && error_.isEmpty(); ++column) {
            if ((d_.parts.size() & 0xfff) == 0 && !goOn(0.9))
                break;
            Affine own = insert.place;
            const Vec3 off = add(mul(insert.column, column), mul(insert.row, row));
            own.m[0][3] += off.x;
            own.m[1][3] += off.y;
            own.m[2][3] += off.z;
            own = at.world * own;
            part.position = own.map({});
            inside.part = int(d_.parts.size());
            if (empty) {
                d_.parts.push_back(part);
                continue;
            }
            Affine base;
            base.m[0][3] = -block->base.x;
            base.m[1][3] = -block->base.y;
            base.m[2][3] = -block->base.z;
            inside.world = own * base;
            Affine middle;
            middle.m[0][3] = block->middle.x;
            middle.m[1][3] = block->middle.y;
            middle.m[2][3] = block->middle.z;
            if (mirrored)
                middle.m[0][0] = -1;
            part.place = inside.world * middle;
            d_.parts.push_back(part);
            placeContent(block->content, block, inside, depth);
        }
    }
    if (!empty)
        block->placing = false;
}

// What was placed, as the blocks it is made of
void Reader::keepBlocks()
{
    std::vector<Block *> used;
    for (Block &block : blocks_) {
        if (block.meshes < 0 && block.mirroredMeshes < 0)
            continue;
        used.push_back(&block);
    }
    // In the order of the file, not in that of the hash
    std::sort(used.begin(), used.end(),
              [](const Block *a, const Block *b) { return a->begin < b->begin; });
    for (size_t i = 0; i < used.size(); ++i)
        used[i]->kept = int(i);
    d_.blocks.resize(used.size());
    auto keep = [this](const Content &content, const Vec3 &zero, std::vector<KeptInsert> &into) {
        for (const Insert &insert : content.inserts) {
            if (!insert.block || insert.block->kept < 0)
                continue;
            KeptInsert k;
            k.block = insert.block->kept;
            d_.blocks[size_t(k.block)].name = insert.shown;
            k.layer = insert.shape.layer;
            k.color = insert.shape.color;
            k.colorFromLayer = insert.shape.colorFromLayer;
            k.colorFromBlock = insert.shape.colorFromBlock;
            k.attributes = insert.attributes;
            for (int row = 0; row < insert.rows; ++row)
                for (int column = 0; column < insert.columns; ++column) {
                    const Vec3 off = sub(add(mul(insert.column, column), mul(insert.row, row)), zero);
                    k.place = insert.place;
                    k.place.m[0][3] += off.x;
                    k.place.m[1][3] += off.y;
                    k.place.m[2][3] += off.z;
                    into.push_back(k);
                }
        }
    };
    for (size_t i = 0; i < used.size(); ++i) {
        const Block &block = *used[i];
        KeptBlock &kept = d_.blocks[i];
        kept.mirrored = block.meshes < 0;
        kept.middle = sub(block.middle, block.base);
        const int mesh = kept.mirrored ? block.mirroredMeshes : block.meshes;
        const int polyline = kept.mirrored ? block.mirroredPolylines : block.polylines;
        for (size_t k = 0; k < block.content.meshes.size(); ++k)
            if (!block.content.meshes[k].indices.empty())
                kept.meshes.push_back(mesh + int(k));
        for (size_t k = 0; k < block.content.polylines.size(); ++k)
            kept.polylines.push_back(polyline + int(k));
        keep(block.content, block.base, kept.inserts);
    }
    keep(model_, d_.origin, d_.inserts);
}

void Reader::placeAll()
{
    // Model space first, so the shapes of a file without blocks are those
    // of its entities, one after the other. They get their place in finish():
    // what they are relative to is the middle of everything.
    d_.meshes.resize(model_.meshes.size());
    d_.polylines.resize(model_.polylines.size());
    for (auto it = model_.unread.cbegin(); it != model_.unread.cend(); ++it)
        d_.unknownEntities[it.key()] += it.value();
    triangles_ = keptTriangles_ = 0;
    points_ = keptPoints_ = 0;
    for (const RawMesh &m : model_.meshes) {
        triangles_ += qint64(m.indices.size() / 3);
        points_ += qint64(m.positions.size() / 3);
    }
    for (const RawPolyline &p : model_.polylines)
        points_ += qint64(p.points.size() / 3);
    Place world;
    world.color = aciColor(7);
    placeContent(model_, nullptr, world, 0);
}

void Reader::finish()
{
    // Extents of everything placed, and the origin every position is made
    // relative to before it becomes a 32-bit float
    std::vector<Box> boxes(d_.parts.size());
    Box all;
    for (const Placed &p : d_.placed) {
        Box loose;
        Box &box = p.part < 0 ? loose : boxes[size_t(p.part)];
        const bool raw = p.part < 0
                         || d_.parts[size_t(p.part)].entityType != QLatin1String("INSERT");
        if (raw) {
            box.grow(p.mesh >= 0 ? model_.meshes[size_t(p.mesh)].positions
                                 : model_.polylines[size_t(p.polyline)].points);
        } else {
            const Affine &at = d_.parts[size_t(p.part)].place;
            box.grow(p.mesh >= 0 ? d_.meshes[size_t(p.mesh)].positions
                                 : d_.polylines[size_t(p.polyline)].points, at);
        }
        if (!loose.empty()) {
            all.grow(loose.lo);
            all.grow(loose.hi);
        }
    }
    // A part comes after the one it lies in
    for (size_t i = boxes.size(); i-- > 0;) {
        if (boxes[i].empty())
            continue;
        Part &part = d_.parts[i];
        part.hasExtents = true;
        part.extentsMin = boxes[i].lo;
        part.extentsMax = boxes[i].hi;
        Box &outer = part.parent < 0 ? all : boxes[size_t(part.parent)];
        outer.grow(boxes[i].lo);
        outer.grow(boxes[i].hi);
        if (part.entityType != QLatin1String("INSERT"))
            part.position = boxes[i].middle();
    }
    d_.hasExtents = !all.empty();
    if (d_.hasExtents) {
        d_.extentsMin = all.lo;
        d_.extentsMax = all.hi;
        d_.origin = all.middle();
    }
    for (size_t i = 0; i < model_.meshes.size(); ++i)
        d_.meshes[i] = keptMesh(model_.meshes[i], d_.origin, false);
    for (size_t i = 0; i < model_.polylines.size(); ++i)
        d_.polylines[i] = keptPolyline(model_.polylines[i], d_.origin, false);
    for (Part &part : d_.parts) {
        if (part.entityType != QLatin1String("INSERT"))
            continue;
        part.place.m[0][3] -= d_.origin.x;
        part.place.m[1][3] -= d_.origin.y;
        part.place.m[2][3] -= d_.origin.z;
    }
    keepBlocks();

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
    note(external_, "blocks placed whose content is in another file, not read");
    note(recursive_, "blocks that contain themselves, not read inside themselves");
    note(flatInserts_, "blocks placed with a size of 0 in one direction, not read");
    note(d_.bodiesWithoutShape, "solid bodies the file holds without their shape");
    note(textBodies_, "solid bodies stored as text, not read; save as DXF 2013 or later");
    note(coarserBodies_, "solid bodies too large for the tolerance, read with 1 % of each radius");
    for (auto it = bodyMissing_.cbegin(); it != bodyMissing_.cend(); ++it)
        d_.warnings << QStringLiteral("%1, not read: %2").arg(it.key()).arg(it.value());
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
    ReadResult r;
    if (!f.open(QIODevice::ReadOnly)) {
        r.error = QStringLiteral("cannot open %1: %2").arg(path, f.errorString());
        return r;
    }
    if (f.size() > options.maxBytes) {
        r.error = QStringLiteral("the file is too large: %1 MB, and at most %2 MB are read")
                      .arg(f.size() >> 20).arg(options.maxBytes >> 20);
        return r;
    }
    return readDxf(f.readAll(), options);
}

bool isCadFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QByteArray head = f.read(64 * 1024);
    if (head.startsWith("AutoCAD Binary DXF"))
        return true;
    // AC1009 to AC1032, and whatever comes after that
    if (head.size() >= 6 && head.startsWith("AC1") && head.at(3) >= '0' && head.at(3) <= '9'
        && head.at(4) >= '0' && head.at(4) <= '9' && head.at(5) >= '0' && head.at(5) <= '9')
        return true;
    if (head.startsWith("\xef\xbb\xbf"))
        head.remove(0, 3);
    // Pairs of a number and a value, and the first that is no comment opens a
    // section
    qsizetype at = 0;
    const auto line = [&]() -> std::optional<QByteArray> {
        const qsizetype end = head.indexOf('\n', at);
        if (end < 0)
            return std::nullopt;
        const QByteArray out = head.mid(at, end - at).trimmed();
        at = end + 1;
        return out;
    };
    bool comments = false;
    while (const auto code = line()) {
        const auto value = line();
        if (*code == "0")
            return value && *value == "SECTION";
        if (*code != "999")
            return false;
        comments = true;
    }
    // Nothing but comments so far
    return comments;
}

} // namespace Clayground::Cad
