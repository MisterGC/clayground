// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "readyfile.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QtEndian>

#include <cmath>
#include <cstring>

// The layout: "CLAYCAD\n", the version, what it was made from, and then the
// drawing as one stream of bytes, cut into pieces that are packed each by
// itself. A whole number is a varint, seven bits to a byte, and a signed one
// has its sign in the lowest bit. Coordinates of shapes are 32-bit floats whose
// first bytes stand together, then the second ones and so on, which packs
// better; everything else with a point is a 64-bit one.
namespace Clayground::Cad {

namespace {

constexpr char kMagic[8] = {'C', 'L', 'A', 'Y', 'C', 'A', 'D', '\n'};
constexpr quint32 kVersion = 1;
constexpr int kMostMadeFrom = 200;

// Small on purpose. A piece that lies about its size can unpack to a thousand
// times of what it is, and Qt makes the room for that before it says so.
constexpr int kPiece = 64 * 1024;
constexpr int kMostPacked = kPiece + 1024;

constexpr int kMostLetters = 1 << 20;       // bytes of one text
// Of everything there is a list of and ReadOptions has no limit for, together: a
// few bytes, packed well, can stand for very many empty ones.
constexpr quint64 kMostLists = 8000000;
// What is made of a file may take this much memory: so much for any file, and for each
// byte of it so much more. The plant of a million triangles takes 6 MB of 95, and a
// million equal valves, which pack as well as a model can, half of what they may.
constexpr quint64 kRoomForAny = quint64(64) << 20;
constexpr quint64 kRoomPerByte = 100;
constexpr quint64 kMostRoom = quint64(1) << 30;
constexpr quint64 kTextItself = 32;         // what a text takes beside its letters

enum ShapeFlag { FromLayer = 1, FromBlock = 2, Closed = 4 };
enum LayerFlag { On = 1, Frozen = 2 };

class Out
{
public:
    void number(quint64 v)
    {
        while (v >= 0x80) {
            byte(quint8(v) | 0x80);
            v >>= 7;
        }
        byte(quint8(v));
    }
    void whole(qint64 v) { number((quint64(v) << 1) ^ quint64(v >> 63)); }
    void byte(quint8 v)
    {
        piece_.append(char(v));
        if (piece_.size() >= kPiece)
            pack();
    }
    void raw(const char *from, qsizetype size)
    {
        while (size > 0) {
            const qsizetype n = qMin(size, kPiece - piece_.size());
            piece_.append(from, n);
            from += n;
            size -= n;
            if (piece_.size() >= kPiece)
                pack();
        }
    }
    void real(double v)
    {
        quint64 bits;
        std::memcpy(&bits, &v, sizeof bits);
        bits = qToLittleEndian(bits);
        raw(reinterpret_cast<const char *>(&bits), sizeof bits);
    }
    void point(const Vec3 &p) { real(p.x); real(p.y); real(p.z); }
    void color(Rgb c)
    {
        const quint32 bits = qToLittleEndian(c);
        raw(reinterpret_cast<const char *>(&bits), sizeof bits);
    }
    void place(const Affine &a)
    {
        for (const auto &row : a.m)
            for (const double v : row)
                real(v);
    }
    void text(const QString &s)
    {
        const QByteArray utf8 = s.toUtf8().left(kMostLetters);
        number(quint64(utf8.size()));
        raw(utf8.constData(), utf8.size());
    }
    // The count is that of the points, three numbers each
    void floats(const std::vector<float> &v)
    {
        number(v.size() / 3);
        const qsizetype n = qsizetype(v.size() / 3 * 3);
        QByteArray planes(n * 4, Qt::Uninitialized);
        for (qsizetype i = 0; i < n; ++i) {
            quint32 bits;
            std::memcpy(&bits, &v[size_t(i)], sizeof bits);
            for (int b = 0; b < 4; ++b)
                planes[b * n + i] = char(bits >> (8 * b));
        }
        raw(planes.constData(), planes.size());
    }

    QByteArray done()
    {
        if (!piece_.isEmpty())
            pack();
        number32(0);
        return std::move(out_);
    }
    void begin(const QByteArray &madeFrom)
    {
        out_.append(kMagic, sizeof kMagic);
        number32(kVersion);
        const QByteArray from = madeFrom.left(kMostMadeFrom);
        number32(quint32(from.size()));
        out_.append(from);
    }

private:
    void number32(quint32 v)
    {
        v = qToLittleEndian(v);
        out_.append(reinterpret_cast<const char *>(&v), sizeof v);
    }
    // qCompress() puts the size in front that the piece has
    void pack()
    {
        const QByteArray packed = qCompress(piece_, 6);
        number32(quint32(packed.size()));
        out_.append(packed);
        piece_.clear();
    }

    QByteArray out_;
    QByteArray piece_;
};

// Ends at the first thing that is wrong; everything asked after that is 0 or
// empty, so that whoever reads needs to look only now and then.
class In
{
public:
    In(const QByteArray &content, const ReadOptions &options)
        : content_(content), options_(options),
          most_(qMin(kMostRoom, kRoomForAny + kRoomPerByte * quint64(content.size()))), room_(most_)
    {
        time_.start();
    }

    // False when it is no such file, or of another version
    bool begin(QByteArray *madeFrom)
    {
        if (content_.size() < qsizetype(sizeof kMagic) + 8
            || std::memcmp(content_.constData(), kMagic, sizeof kMagic) != 0) {
            fail(QStringLiteral("this is no file that is ready to draw"));
            return false;
        }
        at_ = sizeof kMagic;
        const quint32 version = number32();
        if (version != kVersion) {
            fail(QStringLiteral("the file that is ready to draw is from another version of Clayground"));
            return false;
        }
        const quint32 size = number32();
        if (size > quint32(kMostMadeFrom) || content_.size() - at_ < qsizetype(size)) {
            damaged();
            return false;
        }
        *madeFrom = content_.mid(at_, size);
        if (madeFrom->isNull())
            *madeFrom = QByteArray("");
        at_ += size;
        return true;
    }

    bool ok() const { return error_.isEmpty(); }
    const QString &error() const { return error_; }
    bool interrupted() const { return interrupted_; }
    void fail(const QString &why)
    {
        if (error_.isEmpty())
            error_ = why;
    }
    void damaged() { fail(QStringLiteral("the file that is ready to draw is damaged")); }

    quint8 byte()
    {
        if (from_ >= piece_.size() && !next())
            return 0;
        return quint8(piece_.at(from_++));
    }
    quint64 number()
    {
        quint64 v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            const quint8 b = byte();
            v |= quint64(b & 0x7f) << shift;
            if (!(b & 0x80))
                return ok() ? v : 0;
        }
        damaged();
        return 0;
    }
    qint64 whole()
    {
        const quint64 v = number();
        return qint64(v >> 1) ^ -qint64(v & 1);
    }
    // Asked before anything is made, and the reading ends when it is too much
    bool room(quint64 things, size_t each)
    {
        // No count comes near to where this runs over
        const quint64 bytes = things * each;
        if (bytes <= room_) {
            room_ -= bytes;
            return true;
        }
        fail(QStringLiteral("the file that is ready to draw needs more than %1 MB of memory").arg(most_ >> 20));
        return false;
    }
    // At most `most`, and the reading ends with more
    quint64 count(quint64 most, const char *of)
    {
        const quint64 n = number();
        if (n <= most)
            return n;
        fail(QStringLiteral("the file that is ready to draw names more than %1 %2")
                 .arg(most).arg(QLatin1String(of)));
        return 0;
    }
    // Of something that there are `size` of
    int index(size_t size)
    {
        const quint64 i = number();
        if (i < size)
            return int(i);
        damaged();
        return 0;
    }
    // The same or -1, which is written as 0
    int indexOrNone(size_t size)
    {
        const quint64 i = number();
        if (i <= size)
            return int(i) - 1;
        damaged();
        return -1;
    }
    bool raw(char *to, qsizetype size)
    {
        while (size > 0) {
            if (from_ >= piece_.size() && !next())
                return false;
            const qsizetype n = qMin(size, piece_.size() - from_);
            std::memcpy(to, piece_.constData() + from_, size_t(n));
            from_ += n;
            to += n;
            size -= n;
        }
        return true;
    }
    double real()
    {
        quint64 bits = 0;
        if (!raw(reinterpret_cast<char *>(&bits), sizeof bits))
            return 0;
        bits = qFromLittleEndian(bits);
        double v;
        std::memcpy(&v, &bits, sizeof v);
        if (std::isfinite(v))
            return v;
        damaged();
        return 0;
    }
    Vec3 point()
    {
        Vec3 p;
        p.x = real();
        p.y = real();
        p.z = real();
        return p;
    }
    Rgb color()
    {
        quint32 bits = 0;
        return raw(reinterpret_cast<char *>(&bits), sizeof bits) ? qFromLittleEndian(bits) : 0;
    }
    Affine place()
    {
        Affine a;
        for (auto &row : a.m)
            for (double &v : row)
                v = real();
        return a;
    }
    QString text()
    {
        QByteArray utf8;
        quint64 left = count(kMostLetters, "letters in one text");
        if (left == 0 || !room(left * sizeof(QChar) + kTextItself, 1))
            return {};
        // As it comes, not as it is announced
        while (left > 0 && ok()) {
            char some[1024];
            const qsizetype n = qsizetype(qMin<quint64>(left, sizeof some));
            if (!raw(some, n))
                return {};
            utf8.append(some, n);
            left -= quint64(n);
        }
        return QString::fromUtf8(utf8);
    }
    // `points` were counted against the limit already
    void floats(std::vector<float> &out, quint64 points)
    {
        const size_t n = size_t(points) * 3;
        if (!room(n, sizeof(float)))
            return;
        // Each byte of the four comes for all of them before the next one does.
        // The first n bytes have to be there before there is room for the rest.
        std::vector<quint8> first;
        if (!grow(first, n))
            return;
        std::vector<quint32> bits(n);
        for (size_t i = 0; i < n; ++i)
            bits[i] = first[i];
        first = {};
        quint8 some[4096];
        for (int b = 1; b < 4; ++b)
            for (size_t i = 0; i < n;) {
                const size_t step = qMin(n - i, sizeof some);
                if (!raw(reinterpret_cast<char *>(some), qsizetype(step)))
                    return;
                for (size_t k = 0; k < step; ++k)
                    bits[i + k] |= quint32(some[k]) << (8 * b);
                i += step;
            }
        out.resize(n);
        for (size_t i = 0; i < n; ++i) {
            std::memcpy(&out[i], &bits[i], sizeof(float));
            if (!std::isfinite(out[i])) {
                damaged();
                out.clear();
                return;
            }
        }
    }
    // Nothing is left
    bool atEnd()
    {
        return ok() && from_ >= piece_.size() && number32() == 0 && ok() && at_ == content_.size();
    }

private:
    quint32 number32()
    {
        quint32 v = 0;
        if (content_.size() - at_ < qsizetype(sizeof v)) {
            damaged();
            return 0;
        }
        std::memcpy(&v, content_.constData() + at_, sizeof v);
        at_ += sizeof v;
        return qFromLittleEndian(v);
    }
    bool grow(std::vector<quint8> &to, size_t size)
    {
        for (size_t i = 0; i < size;) {
            const size_t step = qMin(size - i, size_t(kPiece));
            to.resize(i + step);
            if (!raw(reinterpret_cast<char *>(to.data() + i), qsizetype(step)))
                return false;
            i += step;
        }
        return true;
    }
    bool next()
    {
        if (!ok())
            return false;
        if (options_.cancelled && *options_.cancelled) {
            interrupted_ = true;
            fail(QStringLiteral("the reading was ended"));
            return false;
        }
        if (options_.maxSeconds > 0 && time_.elapsed() > options_.maxSeconds * 1000) {
            interrupted_ = true;
            fail(QStringLiteral("reading took longer than %1 seconds").arg(options_.maxSeconds));
            return false;
        }
        const quint32 size = number32();
        // Less than it says it is, and nothing is unpacked that says too much
        if (size < 5 || size > quint32(kMostPacked) || content_.size() - at_ < qsizetype(size)) {
            damaged();
            return false;
        }
        const auto *packed = reinterpret_cast<const uchar *>(content_.constData()) + at_;
        const quint32 unpacked = qFromBigEndian<quint32>(packed);
        if (unpacked == 0 || unpacked > quint32(kPiece)) {
            damaged();
            return false;
        }
        piece_ = qUncompress(packed, qsizetype(size));
        from_ = 0;
        at_ += size;
        if (piece_.size() != qsizetype(unpacked)) {
            piece_.clear();
            damaged();
            return false;
        }
        if (options_.progress)
            options_.progress(double(at_) / double(content_.size()));
        return true;
    }

    const QByteArray &content_;
    const ReadOptions &options_;
    const quint64 most_;
    quint64 room_;
    QElapsedTimer time_;
    qsizetype at_ = 0;
    QByteArray piece_;
    qsizetype from_ = 0;
    QString error_;
    bool interrupted_ = false;
};

using Attributes = QList<QPair<QString, QString>>;
using Missing = QMap<QString, int>;
struct CountedKind      // as large as one of them is in the map
{
    void *tree[4];
    QString kind;
    int count;
};

// Names and lists that many parts have in common are written once. They share
// their memory too, which is how the writer knows them again at little cost,
// and the reader gives it back that way.
class Writer
{
public:
    explicit Writer(const Drawing &d) : d_(d) {}

    QByteArray write(const QByteArray &madeFrom)
    {
        collect();
        out_.begin(madeFrom);
        out_.whole(d_.unitCode);
        out_.text(d_.unitName);
        out_.real(d_.metersPerUnit);
        box(d_.hasExtents, d_.extentsMin, d_.extentsMax);
        box(d_.hasHeaderExtents, d_.headerExtentsMin, d_.headerExtentsMax);
        out_.point(d_.origin);

        out_.number(d_.layers.size());
        for (const Layer &l : d_.layers) {
            out_.text(l.name);
            out_.color(l.color);
            out_.byte(quint8((l.on ? On : 0) | (l.frozen ? Frozen : 0)));
        }
        out_.number(quint64(names_.size()));
        for (const QString &name : std::as_const(names_))
            out_.text(name);
        out_.number(quint64(attributes_.size()));
        for (const Attributes &list : std::as_const(attributes_)) {
            out_.number(quint64(list.size()));
            for (const auto &[tag, value] : list) {
                out_.text(tag);
                out_.text(value);
            }
        }
        out_.number(quint64(missing_.size()));
        for (const Missing &list : std::as_const(missing_))
            counts(list);

        out_.number(d_.meshes.size());
        for (const Mesh &m : d_.meshes) {
            shape(m, 0);
            out_.floats(m.positions);
            out_.number(m.indices.size() / 3);
            qint64 before = 0;
            for (size_t i = 0; i < m.indices.size() / 3 * 3; ++i) {
                out_.whole(qint64(m.indices[i]) - before);
                before = m.indices[i];
            }
        }
        out_.number(d_.polylines.size());
        for (const Polyline &p : d_.polylines) {
            shape(p, p.closed ? Closed : 0);
            out_.floats(p.points);
        }
        out_.number(d_.parts.size());
        for (const Part &p : d_.parts) {
            out_.number(quint64(nameOf(p.name)));
            out_.number(quint64(nameOf(p.entityType)));
            out_.text(p.handle);
            out_.number(quint64(p.layer));
            out_.color(p.color);
            out_.number(quint64(p.parent + 1));
            out_.number(quint64(attributesOf_.value(p.attributes.constData())));
            out_.point(p.position);
            box(p.hasExtents, p.extentsMin, p.extentsMax);
            out_.place(p.place);
            out_.number(quint64(p.missing.isEmpty() ? 0 : missingOf_.value(&p.missing.cbegin().key())));
        }
        out_.number(d_.placed.size());
        for (const Placed &p : d_.placed) {
            out_.number(quint64(p.part + 1));
            out_.number(quint64(p.mesh + 1));
            out_.number(quint64(p.polyline + 1));
            out_.number(quint64(p.layer));
            out_.color(p.color);
        }
        out_.number(d_.blocks.size());
        for (const KeptBlock &b : d_.blocks) {
            out_.text(b.name);
            list(b.meshes);
            list(b.polylines);
            out_.point(b.middle);
            out_.byte(b.mirrored ? 1 : 0);
            inserts(b.inserts);
        }
        inserts(d_.inserts);

        counts(d_.unknownEntities);
        out_.number(quint64(d_.bodiesWithoutShape));
        out_.number(quint64(d_.warnings.size()));
        for (const QString &warning : d_.warnings)
            out_.text(warning);
        return out_.done();
    }

private:
    void collect()
    {
        for (const Mesh &m : d_.meshes)
            addName(m.entityType);
        for (const Polyline &p : d_.polylines)
            addName(p.entityType);
        // 0 is none, for both kinds of list
        for (const Part &p : d_.parts) {
            addName(p.name);
            addName(p.entityType);
            addAttributes(p.attributes);
            if (!p.missing.isEmpty() && !missingOf_.contains(&p.missing.cbegin().key())) {
                missing_ << p.missing;
                missingOf_.insert(&p.missing.cbegin().key(), int(missing_.size()));
            }
        }
        for (const KeptBlock &b : d_.blocks)
            for (const KeptInsert &i : b.inserts)
                addAttributes(i.attributes);
        for (const KeptInsert &i : d_.inserts)
            addAttributes(i.attributes);
    }
    void addName(const QString &name)
    {
        if (!nameOf_.contains(name)) {
            nameOf_.insert(name, int(names_.size()));
            names_ << name;
        }
    }
    int nameOf(const QString &name) const { return nameOf_.value(name); }
    void addAttributes(const Attributes &list)
    {
        if (list.isEmpty() || attributesOf_.contains(list.constData()))
            return;
        attributes_ << list;
        attributesOf_.insert(list.constData(), int(attributes_.size()));
    }
    void shape(const Shape &s, int flags)
    {
        out_.number(quint64(nameOf(s.entityType)));
        out_.number(quint64(s.layer));
        out_.color(s.color);
        out_.byte(quint8(flags | (s.colorFromLayer ? FromLayer : 0)
                         | (s.colorFromBlock ? FromBlock : 0)));
    }
    void box(bool there, const Vec3 &low, const Vec3 &high)
    {
        out_.byte(there ? 1 : 0);
        if (there) {
            out_.point(low);
            out_.point(high);
        }
    }
    void counts(const Missing &list)
    {
        out_.number(quint64(list.size()));
        for (auto it = list.cbegin(); it != list.cend(); ++it) {
            out_.text(it.key());
            out_.number(quint64(qMax(0, it.value())));
        }
    }
    void list(const std::vector<int> &of)
    {
        out_.number(of.size());
        for (const int i : of)
            out_.number(quint64(i));
    }
    void inserts(const std::vector<KeptInsert> &of)
    {
        out_.number(of.size());
        for (const KeptInsert &i : of) {
            out_.number(quint64(i.block));
            out_.place(i.place);
            out_.number(quint64(i.layer));
            out_.color(i.color);
            out_.byte(quint8((i.colorFromLayer ? FromLayer : 0) | (i.colorFromBlock ? FromBlock : 0)));
            out_.number(quint64(attributesOf_.value(i.attributes.constData())));
        }
    }

    const Drawing &d_;
    Out out_;
    QStringList names_;
    QHash<QString, int> nameOf_;
    QList<Attributes> attributes_;
    QHash<const void *, int> attributesOf_;
    QList<Missing> missing_;
    QHash<const void *, int> missingOf_;
};

class Reader
{
public:
    Reader(const QByteArray &content, const ReadOptions &options) : in_(content, options), most_(options) {}

    ReadResult read()
    {
        ReadResult r;
        QByteArray madeFrom;
        if (in_.begin(&madeFrom))
            readAll();
        if (in_.ok() && !in_.atEnd())
            in_.damaged();
        r.error = in_.error();
        r.interrupted = in_.interrupted();
        r.ok = in_.ok();
        if (r.ok)
            r.drawing = std::move(d_);
        return r;
    }

private:
    void readAll()
    {
        d_.unitCode = int(in_.whole());
        d_.unitName = in_.text();
        d_.metersPerUnit = in_.real();
        if (d_.metersPerUnit < 0)
            in_.damaged();
        d_.hasExtents = box(d_.extentsMin, d_.extentsMax);
        d_.hasHeaderExtents = box(d_.headerExtentsMin, d_.headerExtentsMax);
        d_.origin = in_.point();

        for (quint64 n = made<Layer>(in_.count(quint64(most_.maxParts), "layers")); n > 0 && in_.ok(); --n) {
            Layer l;
            l.name = in_.text();
            l.color = in_.color();
            const int flags = in_.byte();
            l.on = flags & On;
            l.frozen = flags & Frozen;
            d_.layers.push_back(std::move(l));
        }
        for (quint64 n = lists<QString>("names"); n > 0 && in_.ok(); --n)
            names_ << in_.text();
        for (quint64 n = lists<Attributes>("lists of attributes"); n > 0 && in_.ok(); --n) {
            Attributes list;
            for (quint64 k = lists<Attributes::value_type>("attributes"); k > 0 && in_.ok(); --k) {
                const QString tag = in_.text();
                list.append({tag, in_.text()});
            }
            attributes_ << list;
        }
        for (quint64 n = lists<Missing>("lists of what is missing"); n > 0 && in_.ok(); --n)
            missing_ << counts();

        for (quint64 n = lists<Mesh>("shapes"); n > 0 && in_.ok(); --n)
            readMesh();
        for (quint64 n = lists<Polyline>("lines"); n > 0 && in_.ok(); --n) {
            Polyline p;
            p.closed = shape(p) & Closed;
            in_.floats(p.points, points());
            d_.polylines.push_back(std::move(p));
        }
        for (quint64 n = made<Part>(in_.count(quint64(most_.maxParts), "parts")); n > 0 && in_.ok(); --n)
            readPart();
        readPlaced();
        const quint64 blocks = lists<KeptBlock>("blocks");
        for (quint64 n = blocks; n > 0 && in_.ok(); --n) {
            KeptBlock b;
            b.name = in_.text();
            list(b.meshes, d_.meshes.size());
            list(b.polylines, d_.polylines.size());
            b.middle = in_.point();
            b.mirrored = in_.byte() != 0;
            inserts(b.inserts, size_t(blocks));
            d_.blocks.push_back(std::move(b));
        }
        inserts(d_.inserts, size_t(blocks));
        if (in_.ok() && blocksTooDeep())
            in_.fail(QStringLiteral("blocks lie more than %1 deep inside each other").arg(most_.maxDepth));

        d_.unknownEntities = counts();
        d_.bodiesWithoutShape = int(in_.count(INT_MAX, "solid bodies"));
        for (quint64 n = lists<QString>("warnings"); n > 0 && in_.ok(); --n)
            d_.warnings << in_.text();
    }

    // All of them together are held to one number: many short lists take as
    // much room as a long one
    template<typename Thing>
    quint64 lists(const char *of)
    {
        const quint64 n = in_.count(kMostLists - lists_, of);
        lists_ += n;
        return made<Thing>(n);
    }
    // That many of them, or none where there is no room for them
    template<typename Thing>
    quint64 made(quint64 n)
    {
        return in_.room(n, sizeof(Thing)) ? n : 0;
    }
    quint64 points()
    {
        const quint64 n = in_.count(quint64(most_.maxPoints - points_), "corners and points of lines");
        points_ += qint64(n);
        return n;
    }
    bool box(Vec3 &low, Vec3 &high)
    {
        if (!in_.byte())
            return false;
        low = in_.point();
        high = in_.point();
        return true;
    }
    Missing counts()
    {
        Missing out;
        for (quint64 n = lists<CountedKind>("kinds"); n > 0 && in_.ok(); --n) {
            const QString kind = in_.text();
            out.insert(kind, int(in_.count(INT_MAX, "of a kind")));
        }
        return out;
    }
    int shape(Shape &s)
    {
        s.entityType = names_.value(in_.index(size_t(names_.size())));
        s.layer = in_.index(d_.layers.size());
        s.color = in_.color();
        const int flags = in_.byte();
        s.colorFromLayer = flags & FromLayer;
        s.colorFromBlock = flags & FromBlock;
        return flags;
    }
    void readMesh()
    {
        Mesh m;
        shape(m);
        in_.floats(m.positions, points());
        const quint64 corners = m.positions.size() / 3;
        const quint64 n = in_.count(quint64(most_.maxTriangles - triangles_), "triangles");
        triangles_ += qint64(n);
        if (!in_.room(n * 3, sizeof(quint32)))
            return;
        qint64 before = 0;
        for (quint64 i = 0; i < n * 3 && in_.ok(); ++i) {
            // Cannot run over: what came before is a number of a corner
            const qint64 step = in_.whole();
            if (step < -before || quint64(before + qMin(step, qint64(corners))) >= corners) {
                in_.damaged();
                return;
            }
            before += step;
            m.indices.push_back(quint32(before));
        }
        m.indices.shrink_to_fit();
        d_.meshes.push_back(std::move(m));
    }
    void readPart()
    {
        Part p;
        p.name = names_.value(in_.index(size_t(names_.size())));
        p.entityType = names_.value(in_.index(size_t(names_.size())));
        p.handle = in_.text();
        p.layer = in_.index(d_.layers.size());
        p.color = in_.color();
        // Only one that came before
        p.parent = in_.indexOrNone(d_.parts.size());
        if (const int i = in_.indexOrNone(size_t(attributes_.size())); i >= 0)
            p.attributes = attributes_.at(i);
        p.position = in_.point();
        p.hasExtents = box(p.extentsMin, p.extentsMax);
        p.place = in_.place();
        if (const int i = in_.indexOrNone(size_t(missing_.size())); i >= 0)
            p.missing = missing_.at(i);
        d_.parts.push_back(std::move(p));
    }
    // As drawn, one shape counts wherever it stands
    void readPlaced()
    {
        qint64 triangles = 0, points = 0;
        // Each has two points at least
        for (quint64 n = made<Placed>(in_.count(quint64(most_.maxPoints / 2), "shapes where they stand")); n > 0 && in_.ok(); --n) {
            Placed p;
            p.part = in_.indexOrNone(d_.parts.size());
            p.mesh = in_.indexOrNone(d_.meshes.size());
            p.polyline = in_.indexOrNone(d_.polylines.size());
            p.layer = in_.index(d_.layers.size());
            p.color = in_.color();
            if (!in_.ok() || (p.mesh < 0) == (p.polyline < 0)) {
                in_.damaged();
                return;
            }
            if (p.mesh >= 0) {
                triangles += d_.meshes[size_t(p.mesh)].triangleCount();
                points += d_.meshes[size_t(p.mesh)].vertexCount();
            } else {
                points += d_.polylines[size_t(p.polyline)].pointCount();
            }
            if (triangles > most_.maxTriangles) {
                in_.fail(QStringLiteral("more than %1 triangles").arg(most_.maxTriangles));
                return;
            }
            if (points > most_.maxPoints) {
                in_.fail(QStringLiteral("more than %1 corners and points of lines").arg(most_.maxPoints));
                return;
            }
            d_.placed.push_back(p);
        }
    }
    void list(std::vector<int> &to, size_t size)
    {
        for (quint64 n = lists<int>("shapes of blocks"); n > 0 && in_.ok(); --n)
            to.push_back(in_.index(size));
    }
    void inserts(std::vector<KeptInsert> &to, size_t blocks)
    {
        for (quint64 n = made<KeptInsert>(in_.count(quint64(most_.maxParts - inserts_), "placed blocks")); n > 0 && in_.ok(); --n) {
            ++inserts_;
            KeptInsert i;
            i.block = in_.index(blocks);
            i.place = in_.place();
            i.layer = in_.index(d_.layers.size());
            i.color = in_.color();
            const int flags = in_.byte();
            i.colorFromLayer = flags & FromLayer;
            i.colorFromBlock = flags & FromBlock;
            if (const int a = in_.indexOrNone(size_t(attributes_.size())); a >= 0)
                i.attributes = attributes_.at(a);
            to.push_back(std::move(i));
        }
    }
    // Whoever writes them goes into each block once, as far down as it leads
    bool blocksTooDeep() const
    {
        struct Step
        {
            const std::vector<KeptInsert> *in;
            size_t next = 0;
        };
        std::vector<bool> seen(d_.blocks.size(), false);
        std::vector<Step> way{{&d_.inserts}};
        while (!way.empty()) {
            if (way.back().next >= way.back().in->size()) {
                way.pop_back();
                continue;
            }
            const size_t block = size_t((*way.back().in)[way.back().next++].block);
            if (seen[block])
                continue;
            seen[block] = true;
            if (way.size() > size_t(most_.maxDepth))
                return true;
            way.push_back({&d_.blocks[block].inserts});
        }
        return false;
    }

    In in_;
    const ReadOptions &most_;
    Drawing d_;
    QStringList names_;
    QList<Attributes> attributes_;
    QList<Missing> missing_;
    quint64 lists_ = 0;
    qint64 points_ = 0;
    qint64 triangles_ = 0;
    int inserts_ = 0;
};

} // namespace

QByteArray madeFrom(const QString &path, double tolerance)
{
    const QFileInfo file(path);
    const QString from = QStringLiteral("%1 %2 %3 %4").arg(file.size())
                             .arg(file.lastModified().toMSecsSinceEpoch())
                             .arg(tolerance, 0, 'g', 17).arg(QStringLiteral(CLAY_CAD_READER));
    return QCryptographicHash::hash(from.toUtf8(), QCryptographicHash::Sha256).toHex();
}

QByteArray writeReady(const Drawing &drawing, const QByteArray &madeFrom)
{
    return Writer(drawing).write(madeFrom);
}

bool writeReadyFile(const QString &path, const Drawing &drawing, const QByteArray &madeFrom,
                    QString *error)
{
    const QByteArray content = writeReady(drawing, madeFrom);
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit())
        return true;
    if (error)
        *error = file.errorString();
    return false;
}

QByteArray readyMadeFrom(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray content = file.read(sizeof kMagic + 8 + kMostMadeFrom);
    const ReadOptions options;
    In in(content, options);
    QByteArray madeFrom;
    return in.begin(&madeFrom) ? madeFrom : QByteArray();
}

void stripForOthers(Drawing &d)
{
    d.hasHeaderExtents = false;
    d.headerExtentsMin = d.headerExtentsMax = {};
    d.blocks.clear();
    d.inserts.clear();
    for (Part &p : d.parts) {
        p.attributes.clear();
        p.handle.clear();
    }
    std::vector<bool> meshes(d.meshes.size(), false), polylines(d.polylines.size(), false);
    for (const Placed &p : d.placed) {
        if (p.mesh >= 0)
            meshes[size_t(p.mesh)] = true;
        if (p.polyline >= 0)
            polylines[size_t(p.polyline)] = true;
    }
    for (size_t i = 0; i < meshes.size(); ++i)
        if (!meshes[i])
            d.meshes[i] = {};
    for (size_t i = 0; i < polylines.size(); ++i)
        if (!polylines[i])
            d.polylines[i] = {};
}

QByteArray readyForOthers(const QByteArray &content, QString *error)
{
    ReadResult r = readReady(content);
    if (!r.ok) {
        if (error)
            *error = r.error;
        return {};
    }
    stripForOthers(r.drawing);
    return writeReady(r.drawing, {});
}

bool isReady(const QByteArray &content)
{
    return content.size() >= qsizetype(sizeof kMagic)
           && std::memcmp(content.constData(), kMagic, sizeof kMagic) == 0;
}

ReadResult readReady(const QByteArray &content, const ReadOptions &options)
{
    return Reader(content, options).read();
}

ReadResult readReadyFile(const QString &path, const ReadOptions &options)
{
    ReadResult r;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        r.error = QStringLiteral("cannot open %1: %2").arg(path, file.errorString());
        return r;
    }
    if (file.size() > options.maxBytes) {
        r.error = QStringLiteral("the file is too large: %1 MB, and at most %2 MB are read")
                      .arg(file.size() >> 20).arg(options.maxBytes >> 20);
        return r;
    }
    return readReady(file.readAll(), options);
}

} // namespace Clayground::Cad
