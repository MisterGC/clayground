// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "dxfwriter.h"

#include "dxfreader.h"
#include "vec3.h"

#include <QCryptographicHash>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

namespace Clayground::Cad {

namespace {

constexpr double kPi = 3.14159265358979323846;

Affine linear(Affine a)
{
    a.m[0][3] = a.m[1][3] = a.m[2][3] = 0;
    return a;
}

Vec3 column(const Affine &a, int c) { return {a.m[0][c], a.m[1][c], a.m[2][c]}; }

Affine moved(const Vec3 &by)
{
    Affine a;
    a.m[0][3] = by.x;
    a.m[1][3] = by.y;
    a.m[2][3] = by.z;
    return a;
}

bool isFinite(const Affine &a)
{
    for (const auto &row : a.m)
        for (const double v : row)
            if (!std::isfinite(v))
                return false;
    return true;
}

// Without a size in some direction there is nothing to see of it, and a CAD
// program refuses a scale of 0
bool isFlat(const Affine &a)
{
    return !(std::abs(a.determinant()) > 0) || !isFinite(a);
}

void mapPoints(std::vector<double> &points, const Affine &at)
{
    for (size_t i = 0; i + 2 < points.size(); i += 3) {
        const Vec3 p = at.map({points[i], points[i + 1], points[i + 2]});
        points[i] = p.x;
        points[i + 1] = p.y;
        points[i + 2] = p.z;
    }
}

} // namespace

OutContent mapped(const OutContent &from, const Affine &at)
{
    OutContent out = from;
    const bool mirrors = at.determinant() < 0;
    for (OutMesh &mesh : out.meshes) {
        mapPoints(mesh.positions, at);
        if (mirrors)
            for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
                std::swap(mesh.indices[i + 1], mesh.indices[i + 2]);
    }
    for (OutLine &line : out.lines)
        mapPoints(line.points, at);
    for (OutText &text : out.texts) {
        text.at = at.map(text.at);
        // Mirrored writing would be no writing: it stays readable
        text.right = linear(at).map(text.right);
        const Vec3 up = linear(at).map(text.up);
        if (text.height > 0)
            text.height *= len(up) / std::max(len(text.up), 1e-300);
        text.up = up;
    }
    for (OutInsert &insert : out.inserts)
        insert.place = at * insert.place;
    return out;
}

namespace {

// --- Content by what is in it -----------------------------------------------

class Print
{
public:
    void put(const void *data, size_t size)
    {
        hash_.addData(QByteArrayView(static_cast<const char *>(data), qsizetype(size)));
    }
    template<typename T>
    void value(T v) { put(&v, sizeof v); }
    template<typename T>
    void list(const std::vector<T> &v)
    {
        value(quint64(v.size()));
        if (!v.empty())
            put(v.data(), v.size() * sizeof(T));
    }
    void text(const QString &s)
    {
        value(quint64(s.size()));
        put(s.constData(), size_t(s.size()) * sizeof(QChar));
    }
    void vec(const Vec3 &v)
    {
        value(v.x);
        value(v.y);
        value(v.z);
    }
    void style(const OutStyle &s)
    {
        value(qint32(s.layer));
        value(qint32(s.from));
        value(s.from == ColorFrom::Own ? s.color : Rgb(0));
    }
    void content(const OutContent &c)
    {
        value(quint64(c.meshes.size()));
        for (const OutMesh &m : c.meshes) {
            style(m.style);
            list(m.positions);
            list(m.indices);
        }
        value(quint64(c.lines.size()));
        for (const OutLine &l : c.lines) {
            style(l.style);
            list(l.points);
            value(quint8(l.closed));
        }
        value(quint64(c.texts.size()));
        for (const OutText &t : c.texts) {
            style(t.style);
            text(t.text);
            vec(t.at);
            vec(t.right);
            vec(t.up);
            value(t.height);
        }
        value(quint64(c.inserts.size()));
        for (const OutInsert &i : c.inserts) {
            style(i.style);
            value(qint32(i.block));
            for (const auto &row : i.place.m)
                for (const double v : row)
                    value(v == 0 ? 0.0 : v);    // -0 is 0
            value(quint64(i.attributes.size()));
            for (const auto &[tag, said] : i.attributes) {
                text(tag);
                text(said);
            }
        }
    }
    QByteArray result() const { return hash_.result(); }

private:
    QCryptographicHash hash_{QCryptographicHash::Sha1};
};

} // namespace

// --- The model --------------------------------------------------------------

QString allowedName(const QString &name)
{
    QString out = name.trimmed();
    for (QChar &c : out)
        if (c.unicode() < 32 || QStringLiteral("<>/\\\":;?*|,=`").contains(c))
            c = QLatin1Char('_');
    out.truncate(200);          // of 255, with room for a number
    return out.isEmpty() ? QStringLiteral("_") : out;
}

// "Walls", and after it "Walls (2)"
int OutModel::layerNamed(const QString &name, int number, bool *made)
{
    const QString called = number == 1 ? name : QStringLiteral("%1 (%2)").arg(name).arg(number);
    const QString key = called.toLower();
    const int known = layerIndex_.value(key, -1);
    *made = known < 0;
    if (known >= 0)
        return known;
    layerIndex_.insert(key, int(layers_.size()));
    layers_.push_back({called});
    colored_.push_back(false);
    return int(layers_.size() - 1);
}

int OutModel::layer(const QString &name)
{
    const QString allowed = allowedName(name);
    for (int n = 1;; ++n) {
        bool made = false;
        const int i = layerNamed(allowed, n, &made);
        if (layers_[size_t(i)].on && !layers_[size_t(i)].frozen)
            return i;
    }
}

int OutModel::layerLike(const Layer &like)
{
    const QString allowed = allowedName(like.name);
    const bool seen = like.on && !like.frozen;
    for (int n = 1;; ++n) {
        bool made = false;
        const int i = layerNamed(allowed, n, &made);
        Layer &there = layers_[size_t(i)];
        // One of the scene has no colour yet, but things on it that are seen
        if (made || (!colored_[size_t(i)] && seen)) {
            const QString called = there.name;
            there = like;
            there.name = called;
            colored_[size_t(i)] = true;
            return i;
        }
        if (colored_[size_t(i)] && there.color == like.color && there.on == like.on
            && there.frozen == like.frozen)
            return i;
    }
}

int OutModel::addBlock(const QString &name, OutContent &&content)
{
    Print print;
    print.text(name);
    print.content(content);
    const QByteArray key = print.result();
    const int known = blockIndex_.value(key, -1);
    if (known >= 0)
        return known;
    blockIndex_.insert(key, int(blocks_.size()));
    blocks_.push_back({name, std::move(content)});
    return int(blocks_.size() - 1);
}

// --- A drawing that was read ------------------------------------------------

namespace {

class DrawingAdder
{
public:
    DrawingAdder(OutModel &model, const Drawing &drawing, double scale,
                 const std::function<bool(const Layer &)> &shown)
        : model_(model), d_(drawing), scale_(scale), blocks_(drawing.blocks.size(), kUnseen)
    {
        for (Layer layer : d_.layers) {
            if (shown) {
                layer.on = shown(layer);
                layer.frozen = layer.frozen && !layer.on;
            }
            layers_.push_back(model_.layerLike(layer));
        }
    }

    void add(OutContent &into, const Affine &place)
    {
        OutContent loose;
        for (const Placed &p : d_.placed) {
            const Part *part = p.part < 0 ? nullptr : &d_.parts[size_t(p.part)];
            if (part && part->entityType == QLatin1String("INSERT"))
                continue;
            if (!part) {
                addShape(loose, p.mesh, p.polyline, {}, false, false);
                continue;
            }
            // A solid body or a mesh that stands by itself: a block of its own
            // keeps it a part, and its name, wherever it goes
            const Vec3 middle = part->position;
            OutContent own;
            addShape(own, p.mesh, p.polyline, sub(d_.origin, middle), false, false);
            OutInsert insert;
            insert.style = own.meshes.empty() ? own.lines.front().style : own.meshes.front().style;
            insert.block = model_.addBlock(part->name, std::move(own));
            insert.place = place * moved(mul(sub(middle, d_.origin), scale_));
            into.inserts.push_back(insert);
        }
        loose = mapped(loose, place);
        std::move(loose.meshes.begin(), loose.meshes.end(), std::back_inserter(into.meshes));
        std::move(loose.lines.begin(), loose.lines.end(), std::back_inserter(into.lines));
        for (const KeptInsert &kept : d_.inserts)
            addInsert(into, kept, place, false);
    }

private:
    static constexpr int kUnseen = -1, kOpen = -2;

    // In a block layer 0 is that of the place. Outside of one it is a layer like
    // the others, which a view can have switched off.
    OutStyle style(int layer, Rgb color, bool fromLayer, bool fromBlock, bool inBlock) const
    {
        const bool ofThePlace = inBlock && d_.layers[size_t(layer)].name == QLatin1String("0");
        return {ofThePlace ? 0 : layers_[size_t(layer)], color,
                fromLayer ? ColorFrom::Layer : fromBlock ? ColorFrom::Block : ColorFrom::Own};
    }

    void addShape(OutContent &into, int mesh, int polyline, const Vec3 &off, bool mirrored,
                  bool inBlock) const
    {
        auto points = [&](const std::vector<float> &from) {
            std::vector<double> out(from.size());
            for (size_t i = 0; i + 2 < from.size(); i += 3) {
                out[i] = ((mirrored ? -double(from[i]) : double(from[i])) + off.x) * scale_;
                out[i + 1] = (double(from[i + 1]) + off.y) * scale_;
                out[i + 2] = (double(from[i + 2]) + off.z) * scale_;
            }
            return out;
        };
        if (mesh >= 0) {
            const Mesh &m = d_.meshes[size_t(mesh)];
            OutMesh out;
            out.style = style(m.layer, m.color, m.colorFromLayer, m.colorFromBlock, inBlock);
            out.positions = points(m.positions);
            out.indices = m.indices;
            if (mirrored)
                for (size_t i = 0; i + 2 < out.indices.size(); i += 3)
                    std::swap(out.indices[i + 1], out.indices[i + 2]);
            into.meshes.push_back(std::move(out));
        }
        if (polyline >= 0) {
            const Polyline &p = d_.polylines[size_t(polyline)];
            into.lines.push_back({style(p.layer, p.color, p.colorFromLayer, p.colorFromBlock, inBlock),
                                  points(p.points), p.closed});
        }
    }

    void addInsert(OutContent &into, const KeptInsert &kept, const Affine &place, bool inBlock)
    {
        const int id = block(kept.block);
        if (id < 0)
            return;
        OutInsert insert;
        insert.style = style(kept.layer, kept.color, kept.colorFromLayer, kept.colorFromBlock,
                             inBlock);
        insert.block = id;
        insert.attributes = kept.attributes;
        insert.place = kept.place;
        // The reader has said so already
        if (isFlat(insert.place))
            return;
        for (auto &row : insert.place.m)
            row[3] *= scale_;
        insert.place = place * insert.place;
        into.inserts.push_back(std::move(insert));
    }

    // -2 inside itself
    int block(int kept)
    {
        int &known = blocks_[size_t(kept)];
        if (known != kUnseen)
            return known;
        known = kOpen;
        const KeptBlock &b = d_.blocks[size_t(kept)];
        OutContent content;
        for (const int mesh : b.meshes)
            addShape(content, mesh, -1, b.middle, b.mirrored, true);
        for (const int polyline : b.polylines)
            addShape(content, -1, polyline, b.middle, b.mirrored, true);
        for (const KeptInsert &insert : b.inserts)
            addInsert(content, insert, {}, true);
        return known = model_.addBlock(b.name, std::move(content));
    }

    OutModel &model_;
    const Drawing &d_;
    double scale_;
    std::vector<int> layers_;
    std::vector<int> blocks_;
};

} // namespace

void addDrawing(OutModel &model, OutContent &into, const Drawing &drawing, double scale,
                const Affine &place, const std::function<bool(const Layer &)> &shown)
{
    DrawingAdder(model, drawing, scale, shown).add(into, place);
}

// --- The file ---------------------------------------------------------------

namespace {

// How a DXF places a block: scaled, turned about its z axis, and that axis put
// along `normal`, which brings axes of its own with it. False when it would
// have to be skewed.
struct Placing
{
    Vec3 at, scale, normal{0, 0, 1};
    double degrees = 0;
};

bool placingOf(const Affine &a, Placing *out)
{
    const Vec3 c[3] = {column(a, 0), column(a, 1), column(a, 2)};
    const double l[3] = {len(c[0]), len(c[1]), len(c[2])};
    for (int i = 0; i < 3; ++i)
        if (std::abs(dot(c[i], c[(i + 1) % 3])) > 1e-5 * l[i] * l[(i + 1) % 3])
            return false;
    Vec3 x = mul(c[0], 1 / l[0]), z = mul(c[2], 1 / l[2]);
    out->scale = {l[0], l[1], l[2]};
    if (a.determinant() < 0) {
        // Mirrored: by whichever axis leaves z upwards
        if (z.z < 0) {
            z = mul(z, -1);
            out->scale.z = -l[2];
        } else {
            out->scale.y = -l[1];
        }
    }
    // Without the last digits a turn leaves behind, so that a block that
    // stands upright says so
    if (std::abs(z.x) < 1e-7 && std::abs(z.y) < 1e-7)
        z = {0, 0, z.z < 0 ? -1.0 : 1.0};
    const bool up = std::abs(z.x) < 1.0 / 64 && std::abs(z.y) < 1.0 / 64;
    const Vec3 ax = normed(cross(up ? Vec3{0, 1, 0} : Vec3{0, 0, 1}, z));
    const Vec3 ay = normed(cross(z, ax));
    out->normal = z;
    out->degrees = std::atan2(dot(x, ay), dot(x, ax)) * 180 / kPi;
    const Vec3 at = column(a, 3);
    out->at = {dot(at, ax), dot(at, ay), dot(at, z)};
    return true;
}

struct Extent
{
    Vec3 lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};

    bool empty() const { return !(lo.x <= hi.x); }
    void grow(const Vec3 &p)
    {
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    void grow(const std::vector<double> &points)
    {
        for (size_t i = 0; i + 2 < points.size(); i += 3)
            grow(Vec3{points[i], points[i + 1], points[i + 2]});
    }
    void grow(const Extent &e, const Affine &at)
    {
        for (int k = 0; k < 8 && !e.empty(); ++k)
            grow(at.map({k & 1 ? e.hi.x : e.lo.x, k & 2 ? e.hi.y : e.lo.y,
                         k & 4 ? e.hi.z : e.lo.z}));
    }
};

// A mesh as a CAD program wants it: each corner once, so that its faces hang
// together, and two triangles in one plane as the rectangle they were
struct Faces
{
    std::vector<double> corners;
    static constexpr quint32 kNone = ~0u;
    std::vector<std::array<quint32, 4>> faces;  // the last is kNone for a triangle
};

struct Corner
{
    double x, y, z;
    bool operator==(const Corner &o) const { return x == o.x && y == o.y && z == o.z; }
    friend size_t qHash(const Corner &c, size_t seed) { return qHashMulti(seed, c.x, c.y, c.z); }
};

Faces facesOf(const OutMesh &mesh)
{
    Faces out;
    const size_t count = mesh.positions.size() / 3;
    QHash<Corner, quint32> seen;
    seen.reserve(qsizetype(count));
    auto corner = [&](quint32 i) {
        // Plus 0 makes 0 of -0
        const Corner p{mesh.positions[i * 3] + 0.0, mesh.positions[i * 3 + 1] + 0.0,
                       mesh.positions[i * 3 + 2] + 0.0};
        const auto it = seen.constFind(p);
        if (it != seen.cend())
            return it.value();
        const quint32 n = quint32(out.corners.size() / 3);
        out.corners.insert(out.corners.end(), {p.x, p.y, p.z});
        seen.insert(p, n);
        return n;
    };
    std::vector<std::array<quint32, 3>> triangles;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const quint32 a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
        if (a >= count || b >= count || c >= count)
            continue;
        const std::array<quint32, 3> t{corner(a), corner(b), corner(c)};
        if (t[0] != t[1] && t[1] != t[2] && t[2] != t[0])
            triangles.push_back(t);
    }

    auto at = [&](quint32 i) {
        return Vec3{out.corners[i * 3], out.corners[i * 3 + 1], out.corners[i * 3 + 2]};
    };
    auto normal = [&](quint32 a, quint32 b, quint32 c) {
        return cross(sub(at(b), at(a)), sub(at(c), at(a)));
    };
    auto alike = [](const Vec3 &u, const Vec3 &v) {
        const double l = len(u) * len(v);
        return l > 0 && dot(u, v) > (1 - 1e-7) * l;
    };
    // Who has the edge from a to b: the neighbour has it the other way round
    QHash<quint64, int> edges;
    edges.reserve(qsizetype(triangles.size() * 3));
    auto key = [](quint32 a, quint32 b) { return (quint64(a) << 32) | b; };
    for (size_t t = 0; t < triangles.size(); ++t)
        for (int k = 0; k < 3; ++k) {
            const quint64 e = key(triangles[t][size_t(k)], triangles[t][size_t((k + 1) % 3)]);
            edges.insert(e, edges.contains(e) ? -1 : int(t));
        }
    std::vector<bool> done(triangles.size(), false);
    out.faces.reserve(triangles.size());
    for (size_t t = 0; t < triangles.size(); ++t) {
        if (done[t])
            continue;
        done[t] = true;
        const auto &own = triangles[t];
        const Vec3 n = normal(own[0], own[1], own[2]);
        // Across its longest side, which is what cut a rectangle
        int longest = 0;
        double most = -1;
        for (int k = 0; k < 3; ++k)
            if (const double d = distance(at(own[size_t(k)]), at(own[size_t((k + 1) % 3)])); d > most) {
                most = d;
                longest = k;
            }
        const quint32 a = own[size_t(longest)], b = own[size_t((longest + 1) % 3)],
                      c = own[size_t((longest + 2) % 3)];
        const int other = edges.value(key(b, a), -1);
        if (other >= 0 && !done[size_t(other)]) {
            const auto &o = triangles[size_t(other)];
            const quint32 d = o[0] != a && o[0] != b ? o[0] : o[1] != a && o[1] != b ? o[1] : o[2];
            // a, d, b, c: in one plane, and turning the same way at each corner
            if (d != c && alike(n, normal(o[0], o[1], o[2])) && dot(n, normal(c, a, d)) > 0
                && dot(n, normal(d, b, c)) > 0) {
                done[size_t(other)] = true;
                out.faces.push_back({a, d, b, c});
                continue;
            }
        }
        out.faces.push_back({own[0], own[1], own[2], Faces::kNone});
    }
    return out;
}

class Writer
{
public:
    explicit Writer(const OutModel &model)
        : m_(model), blocks_(model.blocks()), content_(model.content)
    {
    }

    QByteArray run(Written &written)
    {
        for (const OutBlock &b : blocks_)
            stored_ += trianglesIn(b.content);
        stored_ += trianglesIn(content_);
        // What is skewed adds blocks at the end, whose own content is settled
        // when it is their turn
        settle(content_);
        for (size_t i = 0; i < blocks_.size(); ++i) {
            OutContent c = std::move(blocks_[i].content);
            settle(c);
            blocks_[i].content = std::move(c);
        }
        const ReadOptions most;
        auto refuse = [&](const QString &what) {
            written.error = QStringLiteral("this is too much for one file: %1").arg(what);
            return QByteArray();
        };
        if (stored_ > kMostStored)
            return refuse(QStringLiteral("more than %1 triangles to store").arg(kMostStored));
        // Before it is written, which takes its time with very many
        own_.resize(blocks_.size() + 1);
        const Tally places = everything();
        if (places.depth > most.maxDepth)
            return refuse(QStringLiteral("things lie more than %1 deep in each other").arg(most.maxDepth));
        if (places.parts > most.maxParts)
            return refuse(QStringLiteral("more than %1 parts").arg(most.maxParts));
        measure();
        nameBlocks();
        for (const OutBlock &b : blocks_)
            countTags(b.content);
        countTags(content_);

        model_ = handle();
        paper_ = handle();
        for (size_t i = 0; i < blocks_.size(); ++i)
            records_.push_back(handle());
        layouts_ = handle();
        modelLayout_ = handle();
        paperLayout_ = handle();
        plotStyles_ = handle();
        plotStyle_ = handle();

        // The header last: it says how many handles there are
        classes();
        tables();
        blockSection();
        section("ENTITIES");
        writing_ = &own_.back();
        content(content_, model_);
        g(0, "ENDSEC");
        objects();
        g(0, "EOF");
        const QByteArray body = std::exchange(out_, {});
        header();
        const Tally all = everything();
        if (all.triangles > most.maxTriangles)
            return refuse(QStringLiteral("more than %1 triangles").arg(most.maxTriangles));
        if (all.points > most.maxPoints)
            return refuse(QStringLiteral("more than %1 corners and points of lines").arg(most.maxPoints));
        written = {{}, sub(all_.hi, all_.lo), all.parts, all.triangles};
        return out_ + body;
    }

private:
    static constexpr qint64 kMostStored = 5000000;

    static qint64 trianglesIn(const OutContent &c)
    {
        qint64 n = 0;
        for (const OutMesh &m : c.meshes)
            n += qint64(m.indices.size() / 3);
        return n;
    }

    // --- What is in the file ---

    struct Tally
    {
        qint64 parts = 0, triangles = 0, points = 0;
        int depth = 0;
    };
    // Of model space, with everything that is placed in it and in that
    Tally everything() const
    {
        std::vector<Tally> of(blocks_.size());
        std::vector<bool> known(blocks_.size(), false);
        const std::function<Tally(const OutContent &, const Tally &)> sum =
            [&](const OutContent &c, const Tally &own) {
                Tally t = own;
                for (const OutInsert &i : c.inserts) {
                    const size_t b = size_t(i.block);
                    if (!known[b]) {
                        of[b] = sum(blocks_[b].content, own_[b]);
                        known[b] = true;
                    }
                    t.parts += 1 + of[b].parts;
                    t.triangles += of[b].triangles;
                    t.points += of[b].points;
                    t.depth = std::max(t.depth, of[b].depth + 1);
                }
                return t;
            };
        return sum(content_, own_.back());
    }

    // --- Preparing ---

    void settle(OutContent &c)
    {
        std::vector<OutInsert> kept;
        kept.reserve(c.inserts.size());
        for (OutInsert &insert : c.inserts) {
            if (insert.block < 0 || isFlat(insert.place))
                continue;
            Placing placing;
            if (!placingOf(insert.place, &placing)) {
                insert.block = skewed(insert.block, linear(insert.place));
                insert.place = moved(column(insert.place, 3));
            }
            kept.push_back(std::move(insert));
        }
        c.inserts = std::move(kept);
    }

    int skewed(int block, const Affine &by)
    {
        QByteArray key(reinterpret_cast<const char *>(&by), sizeof by);
        key += QByteArray::number(block);
        const auto it = skewed_.constFind(key);
        if (it != skewed_.cend())
            return it.value();
        // Counted before it is made, and no more made past the limit
        stored_ += trianglesIn(blocks_[size_t(block)].content);
        if (stored_ > kMostStored)
            return block;
        const int id = int(blocks_.size());
        OutBlock own{blocks_[size_t(block)].name, mapped(blocks_[size_t(block)].content, by)};
        blocks_.push_back(std::move(own));
        skewed_.insert(key, id);
        return id;
    }

    const Extent &extentOf(int block)
    {
        Extent &e = extents_[size_t(block)];
        if (!measured_[size_t(block)]) {
            measured_[size_t(block)] = true;
            e = extentOf(blocks_[size_t(block)].content);
        }
        return extents_[size_t(block)];
    }
    Extent extentOf(const OutContent &c)
    {
        Extent e;
        for (const OutMesh &m : c.meshes)
            e.grow(m.positions);
        for (const OutLine &l : c.lines)
            e.grow(l.points);
        for (const OutText &t : c.texts)
            e.grow(t.at);
        for (const OutInsert &i : c.inserts)
            e.grow(extentOf(i.block), i.place);
        return e;
    }
    void measure()
    {
        extents_.resize(blocks_.size());
        measured_.resize(blocks_.size());
        all_ = extentOf(content_);
        if (all_.empty())
            all_.grow(Vec3{});
        textHeight_ = m_.textHeight > 0 ? m_.textHeight : distance(all_.lo, all_.hi) / 100;
        if (!(textHeight_ > 0))
            textHeight_ = 1;
    }

    // Each name once, whatever its capitals
    void nameBlocks()
    {
        QSet<QString> taken;
        QHash<QString, int> counts;
        for (const OutBlock &b : blocks_) {
            const QString allowed = allowedName(b.name);
            int &n = counts[allowed.toLower()];
            QString name;
            do {
                name = ++n == 1 ? allowed : QStringLiteral("%1 (%2)").arg(allowed).arg(n);
            } while (taken.contains(name.toLower()));
            taken.insert(name.toLower());
            names_.push_back(name);
        }
    }

    void countTags(const OutContent &c)
    {
        tags_.resize(blocks_.size());
        for (const OutInsert &i : c.inserts)
            for (const auto &a : i.attributes)
                if (!tags_[size_t(i.block)].contains(a.first))
                    tags_[size_t(i.block)].append(a.first);
    }

    // --- Writing ---

    QByteArray handle() { return QByteArray::number(++last_, 16).toUpper(); }

    void g(int code, const char *value) { g(code, QByteArray(value)); }
    void g(int code, const QByteArray &value)
    {
        out_ += QByteArray::number(code);
        out_ += '\n';
        out_ += value;
        out_ += '\n';
    }
    void g(int code, int value) { g(code, QByteArray::number(value)); }
    void g(int code, double value, int digits = 12)
    {
        QByteArray text = QByteArray::number(std::isfinite(value) ? value : 0.0, 'g', digits);
        if (text == "-0")
            text = "0";
        g(code, text);
    }
    void g(int code, const QString &value)
    {
        QString line = value;
        for (QChar &c : line)
            if (c.unicode() < 32)
                c = QLatin1Char(' ');
        g(code, line.toUtf8());
    }
    void point(int code, const Vec3 &p)
    {
        g(code, p.x);
        g(code + 10, p.y);
        g(code + 20, p.z);
    }
    void section(const char *name)
    {
        g(0, "SECTION");
        g(2, name);
    }

    void header()
    {
        section("HEADER");
        g(9, "$ACADVER"); g(1, "AC1027");
        g(9, "$DWGCODEPAGE"); g(3, "ANSI_1252");
        g(9, "$INSBASE"); point(10, {});
        g(9, "$EXTMIN"); point(10, all_.lo);
        g(9, "$EXTMAX"); point(10, all_.hi);
        g(9, "$LTSCALE"); g(40, 1.0);
        g(9, "$ATTMODE"); g(70, 1);
        g(9, "$TEXTSIZE"); g(40, textHeight_);
        g(9, "$TEXTSTYLE"); g(7, "Standard");
        g(9, "$CLAYER"); g(8, "0");
        g(9, "$CELTYPE"); g(6, "ByLayer");
        g(9, "$CECOLOR"); g(62, 256);
        g(9, "$DIMSTYLE"); g(2, "Standard");
        g(9, "$LUNITS"); g(70, 2);
        g(9, "$LUPREC"); g(70, 4);
        g(9, "$MEASUREMENT"); g(70, 1);
        g(9, "$INSUNITS"); g(70, m_.unitCode);
        g(9, "$HANDSEED"); g(5, QByteArray::number(last_ + 1, 16).toUpper());
        g(0, "ENDSEC");
    }

    void classes()
    {
        section("CLASSES");
        auto known = [this](const char *name, const char *type, int flags, int entity) {
            g(0, "CLASS");
            g(1, name);
            g(2, type);
            g(3, "ObjectDBX Classes");
            g(90, flags);
            g(91, 0);
            g(280, 0);
            g(281, entity);
        };
        known("ACDBDICTIONARYWDFLT", "AcDbDictionaryWithDefault", 0, 0);
        known("LAYOUT", "AcDbLayout", 0, 0);
        known("ACDBPLACEHOLDER", "AcDbPlaceHolder", 0, 0);
        // Without this one LibreDWG drops every mesh
        known("MESH", "AcDbSubDMesh", 4095, 1);
        g(0, "ENDSEC");
    }

    QByteArray table(const char *name, int entries)
    {
        const QByteArray own = handle();
        g(0, "TABLE");
        g(2, name);
        g(5, own);
        g(330, "0");
        g(100, "AcDbSymbolTable");
        g(70, entries);
        return own;
    }
    void record(const char *name, const QByteArray &owner, const char *type,
                const QByteArray &own, int handleCode = 5)
    {
        g(0, name);
        g(handleCode, own);
        g(330, owner);
        g(100, "AcDbSymbolTableRecord");
        g(100, type);
    }

    void tables()
    {
        section("TABLES");
        QByteArray t = table("VPORT", 1);
        record("VPORT", t, "AcDbViewportTableRecord", handle());
        g(2, "*Active"); g(70, 0);
        // All of it, seen from above
        const double width = all_.hi.x - all_.lo.x, height = all_.hi.y - all_.lo.y;
        const double view = std::max(std::max(height, width / 1.34) * 1.1, textHeight_ * 10);
        g(10, 0.0); g(20, 0.0); g(11, 1.0); g(21, 1.0);
        g(12, (all_.lo.x + all_.hi.x) / 2); g(22, (all_.lo.y + all_.hi.y) / 2);
        g(13, 0.0); g(23, 0.0); g(14, 1.0); g(24, 1.0); g(15, 1.0); g(25, 1.0);
        point(16, {0, 0, 1});
        point(17, {});
        g(40, view); g(41, 1.34); g(42, 50.0); g(43, 0.0); g(44, 0.0); g(50, 0.0); g(51, 0.0);
        g(71, 0); g(72, 1000); g(73, 1); g(74, 3); g(75, 0); g(76, 0); g(77, 0); g(78, 0);
        g(0, "ENDTAB");

        t = table("LTYPE", 3);
        for (const char *name : {"ByBlock", "ByLayer", "Continuous"}) {
            record("LTYPE", t, "AcDbLinetypeTableRecord", handle());
            g(2, name); g(70, 0); g(3, ""); g(72, 65); g(73, 0); g(40, 0.0);
        }
        g(0, "ENDTAB");

        t = table("LAYER", int(m_.layers().size()));
        for (const Layer &layer : m_.layers()) {
            record("LAYER", t, "AcDbLayerTableRecord", handle());
            g(2, layer.name);
            g(70, layer.frozen ? 1 : 0);
            const auto [aci, exact] = nearest(layer.color);
            g(62, layer.on ? aci : -aci);
            if (!exact)
                g(420, int(layer.color & 0xffffff));
            g(6, "Continuous");
            g(370, -3);
            g(390, plotStyle_);
        }
        g(0, "ENDTAB");

        t = table("STYLE", 1);
        record("STYLE", t, "AcDbTextStyleTableRecord", handle());
        g(2, "Standard"); g(70, 0); g(40, 0.0); g(41, 1.0); g(50, 0.0); g(71, 0);
        g(42, textHeight_); g(3, "arial.ttf"); g(4, "");
        g(0, "ENDTAB");
        table("VIEW", 0);
        g(0, "ENDTAB");
        table("UCS", 0);
        g(0, "ENDTAB");

        t = table("APPID", 2);
        for (const char *name : {"ACAD", kNameTag}) {
            record("APPID", t, "AcDbRegAppTableRecord", handle());
            g(2, name); g(70, 0);
        }
        g(0, "ENDTAB");

        t = table("DIMSTYLE", 1);
        g(100, "AcDbDimStyleTable");
        record("DIMSTYLE", t, "AcDbDimStyleTableRecord", handle(), 105);
        g(2, "Standard"); g(70, 0);
        g(0, "ENDTAB");

        t = table("BLOCK_RECORD", int(blocks_.size()) + 2);
        auto block = [&](const QByteArray &own, const QString &name, const QByteArray &layout) {
            record("BLOCK_RECORD", t, "AcDbBlockTableRecord", own);
            g(2, name); g(340, layout); g(70, 0); g(280, 1); g(281, 0);
        };
        block(model_, QStringLiteral("*Model_Space"), modelLayout_);
        block(paper_, QStringLiteral("*Paper_Space"), paperLayout_);
        for (size_t i = 0; i < blocks_.size(); ++i) {
            block(records_[i], names_[i], "0");
            if (names_[i] != blocks_[i].name) {
                g(1001, kNameTag);
                g(1000, blocks_[i].name.left(250));
            }
        }
        g(0, "ENDTAB");
        g(0, "ENDSEC");
    }

    void blockSection()
    {
        section("BLOCKS");
        auto block = [this](const QByteArray &record, const QString &name, int flags, auto fill) {
            g(0, "BLOCK"); g(5, handle()); g(330, record); g(100, "AcDbEntity"); g(8, "0");
            g(100, "AcDbBlockBegin"); g(2, name); g(70, flags);
            point(10, {});
            g(3, name); g(1, "");
            fill();
            g(0, "ENDBLK"); g(5, handle()); g(330, record); g(100, "AcDbEntity"); g(8, "0");
            g(100, "AcDbBlockEnd");
        };
        block(model_, QStringLiteral("*Model_Space"), 0, [] {});
        block(paper_, QStringLiteral("*Paper_Space"), 0, [] {});
        for (size_t i = 0; i < blocks_.size(); ++i)
            block(records_[i], names_[i], tags_[i].isEmpty() ? 0 : 2, [&] {
                writing_ = &own_[i];
                content(blocks_[i].content, records_[i]);
                for (const QString &tag : tags_[i]) {
                    entity("ATTDEF", records_[i], {});
                    valueOf(QString(), {});
                    g(100, "AcDbAttributeDefinition");
                    g(3, tag); g(2, allowedTag(tag)); g(70, 1);
                }
            });
        g(0, "ENDSEC");
    }

    // A tag has no blanks in it
    static QString allowedTag(QString tag)
    {
        for (QChar &c : tag)
            if (c.isSpace())
                c = QLatin1Char('_');
        return tag;
    }

    // Of an attribute. It is there to be asked for and not seen: how large it
    // was written is not known.
    void valueOf(const QString &value, const Vec3 &at)
    {
        g(100, "AcDbText");
        point(10, at);
        g(40, textHeight_);
        g(1, value);
    }

    QByteArray entity(const char *type, const QByteArray &owner, const OutStyle &style)
    {
        const QByteArray own = handle();
        g(0, type);
        g(5, own);
        g(330, owner);
        g(100, "AcDbEntity");
        g(8, m_.layers()[size_t(style.layer)].name);
        if (style.from == ColorFrom::Block) {
            g(62, 0);
        } else if (style.from == ColorFrom::Own) {
            const auto [aci, exact] = nearest(style.color);
            g(62, aci);
            if (!exact)
                g(420, int(style.color & 0xffffff));
        }
        return own;
    }

    void content(const OutContent &c, const QByteArray &owner)
    {
        for (const OutMesh &mesh : c.meshes)
            write(mesh, owner);
        for (const OutLine &line : c.lines)
            write(line, owner);
        for (const OutText &text : c.texts)
            write(text, owner);
        for (const OutInsert &insert : c.inserts)
            write(insert, owner);
    }

    // A corner was a 32-bit number, and is written as short as that one can be
    void corner(int code, const Vec3 &p)
    {
        for (const double v : {p.x, p.y, p.z}) {
            const float f = float(v);
            QByteArray text;
            for (int digits = 6; digits <= 9; ++digits) {
                text = QByteArray::number(double(f), 'g', digits);
                if (text.toFloat() == f)
                    break;
            }
            g(code, text == "-0" ? QByteArray("0") : text);
            code += 10;
        }
    }

    void write(const OutMesh &mesh, const QByteArray &owner)
    {
        const Faces f = facesOf(mesh);
        for (const auto &face : f.faces)
            writing_->triangles += face[3] == Faces::kNone ? 1 : 2;
        writing_->points += qint64(f.corners.size() / 3);
        // A single face is no part when it stands by itself, a mesh is one
        if (f.faces.size() <= 2) {
            for (const auto &face : f.faces) {
                entity("3DFACE", owner, mesh.style);
                g(100, "AcDbFace");
                for (size_t k = 0; k < 4; ++k) {
                    const size_t i = (k == 3 && face[3] == Faces::kNone ? face[2] : face[k]) * 3;
                    corner(10 + int(k), {f.corners[i], f.corners[i + 1], f.corners[i + 2]});
                }
            }
            return;
        }
        entity("MESH", owner, mesh.style);
        g(100, "AcDbSubDMesh");
        g(71, 2); g(72, 0); g(91, 0);
        g(92, int(f.corners.size() / 3));
        for (size_t i = 0; i < f.corners.size(); i += 3)
            corner(10, {f.corners[i], f.corners[i + 1], f.corners[i + 2]});
        int size = 0;
        for (const auto &face : f.faces)
            size += face[3] == Faces::kNone ? 4 : 5;
        g(93, size);
        for (const auto &face : f.faces) {
            const int n = face[3] == Faces::kNone ? 3 : 4;
            g(90, n);
            for (int k = 0; k < n; ++k)
                g(90, int(face[size_t(k)]));
        }
        g(94, 0); g(95, 0); g(90, 0);
    }

    void write(const OutLine &line, const QByteArray &owner)
    {
        size_t count = line.points.size() / 3;
        if (line.closed && count > 2)
            --count;
        if (count < 2)
            return;
        writing_->points += qint64(line.points.size() / 3);
        auto at = [&](size_t i) {
            return Vec3{line.points[i * 3], line.points[i * 3 + 1], line.points[i * 3 + 2]};
        };
        bool level = true;
        for (size_t i = 1; i < count && level; ++i)
            level = line.points[i * 3 + 2] == line.points[2];
        const int closed = line.closed && count > 2 ? 1 : 0;
        if (count == 2) {
            entity("LINE", owner, line.style);
            g(100, "AcDbLine");
            point(10, at(0));
            point(11, at(1));
        } else if (level) {
            entity("LWPOLYLINE", owner, line.style);
            g(100, "AcDbPolyline");
            g(90, int(count)); g(70, closed); g(38, line.points[2]);
            for (size_t i = 0; i < count; ++i) {
                g(10, line.points[i * 3]);
                g(20, line.points[i * 3 + 1]);
            }
        } else {
            const QByteArray own = entity("POLYLINE", owner, line.style);
            g(100, "AcDb3dPolyline");
            g(66, 1);
            point(10, {});
            g(70, 8 | closed);
            for (size_t i = 0; i < count; ++i) {
                entity("VERTEX", own, line.style);
                g(100, "AcDbVertex");
                g(100, "AcDb3dPolylineVertex");
                point(10, at(i));
                g(70, 32);
            }
            entity("SEQEND", own, line.style);
        }
    }

    void write(const OutText &text, const QByteArray &owner)
    {
        // What means something in the text of a CAD program means itself here
        QStringList pieces{QString()};
        auto put = [&](const QString &s) {
            if (pieces.last().size() + s.size() > 250)
                pieces.append(QString());
            pieces.last() += s;
        };
        const QString &t = text.text;
        for (qsizetype i = 0; i < t.size(); ++i) {
            const QChar c = t[i];
            if (c == QLatin1Char('\n'))
                put(QStringLiteral("\\P"));
            else if (c == QLatin1Char('\\') || c == QLatin1Char('{') || c == QLatin1Char('}'))
                put(QLatin1Char('\\') + QString(c));
            else if (c == QLatin1Char('^'))
                put(QStringLiteral("^ "));
            else if (c.isHighSurrogate() && i + 1 < t.size())
                put(t.mid(i++, 2));
            else if (c.unicode() >= 32)
                put(c);
        }
        const Vec3 right = normed(text.right);
        Vec3 normal = cross(right, text.up);
        normal = len(normal) > 0 ? normed(normal) : Vec3{0, 0, 1};
        entity("MTEXT", owner, text.style);
        g(100, "AcDbMText");
        point(10, text.at);
        g(40, text.height > 0 ? text.height : textHeight_);
        g(41, 0.0);
        g(71, 5);               // around its middle
        g(72, 1);
        for (qsizetype i = 0; i + 1 < pieces.size(); ++i)
            g(3, pieces[i]);
        g(1, pieces.last());
        g(7, "Standard");
        point(210, normal);
        point(11, right);
        g(73, 1);
        g(44, 1.0);
    }

    void write(const OutInsert &insert, const QByteArray &owner)
    {
        Placing p;
        placingOf(insert.place, &p);
        const QByteArray own = entity("INSERT", owner, insert.style);
        g(100, "AcDbBlockReference");
        if (!insert.attributes.isEmpty())
            g(66, 1);
        g(2, names_[size_t(insert.block)]);
        point(10, p.at);
        // Nine digits: a turn read from 32-bit numbers leaves 0.99999998
        const double scales[3] = {p.scale.x, p.scale.y, p.scale.z};
        for (int k = 0; k < 3; ++k)
            if (std::abs(scales[k] - 1) > 2e-7)
                g(41 + k, scales[k], 8);
        if (std::abs(p.degrees) > 1e-9)
            g(50, p.degrees, 9);
        if (!(p.normal.x == 0 && p.normal.y == 0 && p.normal.z == 1))
            point(210, p.normal);
        for (const auto &[tag, value] : insert.attributes) {
            entity("ATTRIB", own, insert.style);
            valueOf(value, column(insert.place, 3));
            g(100, "AcDbAttribute");
            g(2, allowedTag(tag)); g(70, 1);
        }
        if (!insert.attributes.isEmpty())
            entity("SEQEND", own, insert.style);
    }

    void objects()
    {
        section("OBJECTS");
        const QByteArray root = handle(), groups = handle();
        auto dictionary = [this](const char *type, const QByteArray &own, const QByteArray &owner,
                                 std::initializer_list<std::pair<const char *, QByteArray>> what) {
            g(0, type);
            g(5, own);
            g(330, owner);
            g(100, "AcDbDictionary");
            g(281, 1);
            for (const auto &[name, entry] : what) {
                g(3, name);
                g(350, entry);
            }
        };
        dictionary("DICTIONARY", root, "0", {{"ACAD_GROUP", groups}, {"ACAD_LAYOUT", layouts_},
                                             {"ACAD_PLOTSTYLENAME", plotStyles_}});
        dictionary("DICTIONARY", groups, root, {});
        dictionary("DICTIONARY", layouts_, root, {{"Model", modelLayout_}, {"Layout1", paperLayout_}});
        dictionary("ACDBDICTIONARYWDFLT", plotStyles_, root, {{"Normal", plotStyle_}});
        g(100, "AcDbDictionaryWithDefault");
        g(340, plotStyle_);
        g(0, "ACDBPLACEHOLDER"); g(5, plotStyle_); g(330, plotStyles_);
        layout(modelLayout_, "Model", 1024, 0, model_);
        layout(paperLayout_, "Layout1", 0, 1, paper_);
        g(0, "ENDSEC");
    }

    void layout(const QByteArray &own, const char *name, int flags, int order,
                const QByteArray &record)
    {
        g(0, "LAYOUT"); g(5, own); g(330, layouts_);
        g(100, "AcDbPlotSettings");
        g(1, ""); g(4, "A3"); g(6, "");
        g(40, 7.5); g(41, 20.0); g(42, 7.5); g(43, 20.0); g(44, 420.0); g(45, 297.0);
        for (const int code : {46, 47, 48, 49, 140, 141})
            g(code, 0.0);
        g(142, 1.0); g(143, 1.0);
        g(70, flags); g(72, 1); g(73, 0); g(74, 5); g(7, ""); g(75, 16); g(76, 0); g(77, 2);
        g(78, 300); g(147, 1.0); g(148, 0.0); g(149, 0.0);
        g(100, "AcDbLayout");
        g(1, name); g(70, 1); g(71, order);
        g(10, 0.0); g(20, 0.0); g(11, 420.0); g(21, 297.0);
        point(12, {});
        point(14, order == 0 ? all_.lo : Vec3{});
        point(15, order == 0 ? all_.hi : Vec3{420, 297, 0});
        g(146, 0.0);
        point(13, {});
        point(16, {1, 0, 0});
        point(17, {0, 1, 0});
        g(76, 1);
        g(330, record);
    }

    // The number of the closest colour a CAD program has one for
    std::pair<int, bool> nearest(Rgb color)
    {
        color |= 0xff000000;
        if (const auto it = nearest_.constFind(color); it != nearest_.cend())
            return it.value();
        std::pair<int, bool> best{7, false};
        int least = std::numeric_limits<int>::max();
        // 7 first: white is that one and not 255
        for (int k = 0; k < 256; ++k) {
            const int i = k == 0 ? 7 : k;
            const Rgb c = aciColor(i);
            int d = 0;
            for (const int shift : {0, 8, 16}) {
                const int away = int((c >> shift) & 0xff) - int((color >> shift) & 0xff);
                d += away * away;
            }
            if (d < least) {
                least = d;
                best = {i, d == 0};
            }
        }
        nearest_.insert(color, best);
        return best;
    }

    const OutModel &m_;
    qint64 stored_ = 0;
    // What each block has of its own, and last model space: counted as it is
    // written, into the one that is
    std::vector<Tally> own_;
    Tally *writing_ = nullptr;
    std::vector<OutBlock> blocks_;
    OutContent content_;
    QHash<QByteArray, int> skewed_;
    std::vector<Extent> extents_;
    std::vector<bool> measured_;
    Extent all_;
    double textHeight_ = 1;
    std::vector<QString> names_;
    std::vector<QStringList> tags_;

    QByteArray out_;
    // Model space is the first to get one: 1F, where LibreDWG looks for it
    quint64 last_ = 0x1e;
    QByteArray model_, paper_, layouts_, modelLayout_, paperLayout_, plotStyles_, plotStyle_;
    std::vector<QByteArray> records_;
    QHash<Rgb, std::pair<int, bool>> nearest_;
};

} // namespace

QByteArray writeDxf(const OutModel &model, Written *written)
{
    Written unasked;
    return Writer(model).run(written ? *written : unasked);
}

} // namespace Clayground::Cad
