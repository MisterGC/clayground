// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The file that is ready to draw (#856): what a CAD file was read into comes
// back whole, and a damaged one, or one that asks for more than there is, ends
// with a message. And what a ray meets first, against every triangle there is.

#include "dxfreader.h"
#include "rayindex.h"
#include "readyfile.h"
#include "vec3.h"

#include <QElapsedTimer>
#include <QFile>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

#include <cmath>

using namespace Clayground::Cad;

namespace {

QString data(const char *name)
{
    return QStringLiteral(CLAY_CAD_TEST_DATA "/") + QLatin1String(name);
}

Drawing read(const char *name)
{
    ReadResult r = readDxfFile(data(name));
    if (!r.ok)
        qWarning() << name << r.error;
    return std::move(r.drawing);
}

// The pieces of a ready file unpacked, one after the other, and packed again:
// so a test can damage what is inside and not only the packing around it
struct Opened
{
    QByteArray head;
    QByteArray inside;
};
Opened open(const QByteArray &file)
{
    Opened out;
    const quint32 from = qFromLittleEndian<quint32>(file.constData() + 12);
    qsizetype at = 16 + qsizetype(from);
    out.head = file.left(at);
    while (true) {
        const quint32 size = qFromLittleEndian<quint32>(file.constData() + at);
        at += 4;
        if (size == 0)
            return out;
        out.inside += qUncompress(file.mid(at, size));
        at += size;
    }
}
QByteArray close(const Opened &opened)
{
    QByteArray out = opened.head;
    const auto number = [&out](quint32 v) {
        v = qToLittleEndian(v);
        out.append(reinterpret_cast<const char *>(&v), sizeof v);
    };
    for (qsizetype at = 0; at < opened.inside.size(); at += 65536) {
        const QByteArray packed = qCompress(opened.inside.mid(at, 65536));
        number(quint32(packed.size()));
        out += packed;
    }
    number(0);
    return out;
}

void sameShape(const Shape &a, const Shape &b)
{
    QCOMPARE(a.entityType, b.entityType);
    QCOMPARE(a.layer, b.layer);
    QCOMPARE(a.color, b.color);
    QCOMPARE(a.colorFromLayer, b.colorFromLayer);
    QCOMPARE(a.colorFromBlock, b.colorFromBlock);
}
bool samePlace(const Affine &a, const Affine &b) { return std::memcmp(&a, &b, sizeof a) == 0; }
void sameInserts(const std::vector<KeptInsert> &a, const std::vector<KeptInsert> &b)
{
    QCOMPARE(a.size(), b.size());
    for (size_t i = 0; i < a.size(); ++i) {
        QCOMPARE(a[i].block, b[i].block);
        QVERIFY(samePlace(a[i].place, b[i].place));
        QCOMPARE(a[i].layer, b[i].layer);
        QCOMPARE(a[i].color, b[i].color);
        QCOMPARE(a[i].colorFromLayer, b[i].colorFromLayer);
        QCOMPARE(a[i].colorFromBlock, b[i].colorFromBlock);
        QCOMPARE(a[i].attributes, b[i].attributes);
    }
}

void sameDrawing(const Drawing &a, const Drawing &b)
{
    QCOMPARE(a.unitCode, b.unitCode);
    QCOMPARE(a.unitName, b.unitName);
    QCOMPARE(a.metersPerUnit, b.metersPerUnit);
    QCOMPARE(a.hasExtents, b.hasExtents);
    QVERIFY(same(a.extentsMin, b.extentsMin) && same(a.extentsMax, b.extentsMax));
    QCOMPARE(a.hasHeaderExtents, b.hasHeaderExtents);
    QVERIFY(same(a.headerExtentsMin, b.headerExtentsMin) && same(a.headerExtentsMax, b.headerExtentsMax));
    QVERIFY(same(a.origin, b.origin));
    QCOMPARE(a.layers.size(), b.layers.size());
    for (size_t i = 0; i < a.layers.size(); ++i) {
        QCOMPARE(a.layers[i].name, b.layers[i].name);
        QCOMPARE(a.layers[i].color, b.layers[i].color);
        QCOMPARE(a.layers[i].on, b.layers[i].on);
        QCOMPARE(a.layers[i].frozen, b.layers[i].frozen);
    }
    QCOMPARE(a.meshes.size(), b.meshes.size());
    for (size_t i = 0; i < a.meshes.size(); ++i) {
        sameShape(a.meshes[i], b.meshes[i]);
        QCOMPARE(a.meshes[i].positions, b.meshes[i].positions);
        QCOMPARE(a.meshes[i].indices, b.meshes[i].indices);
    }
    QCOMPARE(a.polylines.size(), b.polylines.size());
    for (size_t i = 0; i < a.polylines.size(); ++i) {
        sameShape(a.polylines[i], b.polylines[i]);
        QCOMPARE(a.polylines[i].points, b.polylines[i].points);
        QCOMPARE(a.polylines[i].closed, b.polylines[i].closed);
    }
    QCOMPARE(a.parts.size(), b.parts.size());
    for (size_t i = 0; i < a.parts.size(); ++i) {
        const Part &p = a.parts[i], &q = b.parts[i];
        QCOMPARE(p.name, q.name);
        QCOMPARE(p.entityType, q.entityType);
        QCOMPARE(p.handle, q.handle);
        QCOMPARE(p.layer, q.layer);
        QCOMPARE(p.color, q.color);
        QCOMPARE(p.parent, q.parent);
        QCOMPARE(p.attributes, q.attributes);
        QVERIFY(same(p.position, q.position));
        QCOMPARE(p.hasExtents, q.hasExtents);
        QVERIFY(same(p.extentsMin, q.extentsMin) && same(p.extentsMax, q.extentsMax));
        QVERIFY(samePlace(p.place, q.place));
        QCOMPARE(p.missing, q.missing);
    }
    QCOMPARE(a.placed.size(), b.placed.size());
    for (size_t i = 0; i < a.placed.size(); ++i) {
        QCOMPARE(a.placed[i].part, b.placed[i].part);
        QCOMPARE(a.placed[i].mesh, b.placed[i].mesh);
        QCOMPARE(a.placed[i].polyline, b.placed[i].polyline);
        QCOMPARE(a.placed[i].layer, b.placed[i].layer);
        QCOMPARE(a.placed[i].color, b.placed[i].color);
    }
    QCOMPARE(a.blocks.size(), b.blocks.size());
    for (size_t i = 0; i < a.blocks.size(); ++i) {
        QCOMPARE(a.blocks[i].name, b.blocks[i].name);
        QCOMPARE(a.blocks[i].meshes, b.blocks[i].meshes);
        QCOMPARE(a.blocks[i].polylines, b.blocks[i].polylines);
        QVERIFY(same(a.blocks[i].middle, b.blocks[i].middle));
        QCOMPARE(a.blocks[i].mirrored, b.blocks[i].mirrored);
        sameInserts(a.blocks[i].inserts, b.blocks[i].inserts);
    }
    sameInserts(a.inserts, b.inserts);
    QCOMPARE(a.unknownEntities, b.unknownEntities);
    QCOMPARE(a.bodiesWithoutShape, b.bodiesWithoutShape);
    QCOMPARE(a.warnings, b.warnings);
}

// Qt says so for each damaged piece, and there are thousands
struct Quiet
{
    Quiet() : before(qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {})) {}
    ~Quiet() { qInstallMessageHandler(before); }
    QtMessageHandler before;
};

// A box of 12 triangles around 0, in a drawing of its own
Drawing boxes(const std::vector<Affine> &places)
{
    Drawing d;
    d.layers.resize(2);
    Mesh m;
    m.entityType = QStringLiteral("MESH");
    for (int i = 0; i < 8; ++i)
        for (const int bit : {1, 2, 4})
            m.positions.push_back(i & bit ? 1.f : -1.f);
    m.indices = {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    d.meshes.push_back(m);
    for (const Affine &at : places) {
        Part p;
        p.name = p.entityType = QStringLiteral("INSERT");
        p.place = at;
        d.parts.push_back(p);
        Placed placed;
        placed.part = int(d.parts.size()) - 1;
        placed.mesh = 0;
        d.placed.push_back(placed);
    }
    return d;
}

Affine placedAt(double x, double y, double z, double sx = 1, double sy = 1, double sz = 1)
{
    Affine a;
    a.m[0][0] = sx;
    a.m[1][1] = sy;
    a.m[2][2] = sz;
    a.m[0][3] = x;
    a.m[1][3] = y;
    a.m[2][3] = z;
    return a;
}

} // namespace

class TstReadyFile : public QObject
{
    Q_OBJECT

private slots:
    void everything_comes_back_data();
    void everything_comes_back();
    void lists_are_shared_again();
    void it_says_what_it_was_made_from();
    void another_version_is_told();
    void a_damaged_file_ends_with_a_message();
    void damage_inside_ends_with_a_message();
    void every_number_that_points_is_checked_data();
    void every_number_that_points_is_checked();
    void a_few_bytes_cannot_ask_for_much();
    void a_piece_that_lies_about_its_size();
    void blocks_too_deep_in_each_other();
    void the_limits_hold();
    void a_large_plant_is_small();
    void for_others_the_picture_stays_and_the_rest_goes();

    void a_ray_meets_what_is_nearest();
    void a_ray_goes_through_hidden_layers();
    void a_ray_by_every_triangle_data();
    void a_ray_by_every_triangle();
    void odd_rays_meet_nothing();
};

void TstReadyFile::everything_comes_back_data()
{
    QTest::addColumn<QByteArray>("name");
    for (const char *name : {"meshes.dxf", "linework.dxf", "unitless.dxf", "blocks.dxf", "solids.dxf",
                             "plant-small.dxf", "closed-meshes.dxf"})
        QTest::newRow(name) << QByteArray(name);
}

void TstReadyFile::everything_comes_back()
{
    QFETCH(QByteArray, name);
    const Drawing d = read(name.constData());
    const QByteArray file = writeReady(d, "x");
    const ReadResult r = readReady(file);
    QVERIFY2(r.ok, qPrintable(r.error));
    sameDrawing(r.drawing, d);
    // And the same once more, byte for byte
    QCOMPARE(writeReady(r.drawing, "x"), file);
}

// What each place of a block has in common is one list in memory, and CadFile
// builds on that
void TstReadyFile::lists_are_shared_again()
{
    Drawing d = boxes({placedAt(0, 0, 0), placedAt(3, 0, 0), placedAt(6, 0, 0)});
    const QMap<QString, int> missing{{QStringLiteral("freeform faces"), 2}};
    const QList<QPair<QString, QString>> tags{{QStringLiteral("TAG"), QStringLiteral("P-1")}};
    for (Part &p : d.parts) {
        p.missing = missing;
        p.attributes = tags;
    }
    const ReadResult r = readReady(writeReady(d, {}));
    QVERIFY(r.ok);
    QCOMPARE(r.drawing.parts[1].attributes, tags);
    QCOMPARE(r.drawing.parts[0].attributes.constData(), r.drawing.parts[2].attributes.constData());
    QCOMPARE(&r.drawing.parts[0].missing.cbegin().key(), &r.drawing.parts[2].missing.cbegin().key());
}

void TstReadyFile::it_says_what_it_was_made_from()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("a.claycad"));
    QCOMPARE(readyMadeFrom(path), QByteArray());
    QVERIFY(writeReadyFile(path, boxes({placedAt(0, 0, 0)}), "this source"));
    QCOMPARE(readyMadeFrom(path), QByteArray("this source"));
    QVERIFY(readReadyFile(path).ok);
    QString error;
    QVERIFY(!writeReadyFile(dir.filePath(QStringLiteral("no/folder.claycad")), {}, {}, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(readReadyFile(dir.filePath(QStringLiteral("none"))).error.contains(QLatin1String("cannot open")));
}

void TstReadyFile::another_version_is_told()
{
    QByteArray file = writeReady(boxes({placedAt(0, 0, 0)}), {});
    file[8] = 99;
    const ReadResult r = readReady(file);
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains(QLatin1String("another version")), qPrintable(r.error));
}

void TstReadyFile::a_damaged_file_ends_with_a_message()
{
    const QByteArray file = writeReady(read("blocks.dxf"), "made from");
    const Quiet quiet;
    // Cut off anywhere
    for (qsizetype size = 0; size < file.size(); size += qMax<qsizetype>(1, file.size() / 700)) {
        const ReadResult r = readReady(file.left(size));
        QVERIFY(!r.ok);
        QVERIFY(!r.error.isEmpty());
        QVERIFY(r.drawing.placed.empty());
    }
    QVERIFY(!readReady(file + 'x').ok);
    // Any byte of it another one. What is packed has a checksum, so nothing
    // but the text in front goes through.
    QRandomGenerator random(856);
    for (int i = 0; i < 2000; ++i) {
        QByteArray damaged = file;
        const qsizetype at = random.bounded(int(file.size()));
        damaged[at] = char(damaged[at] ^ (1 << random.bounded(8)));
        const ReadResult r = readReady(damaged);
        // The last bits of a packed piece say nothing
        QVERIFY2(!r.ok || (at >= 16 && at < 25) || writeReady(r.drawing, "made from") == file,
                 qPrintable(QString::number(at)));
    }
}

void TstReadyFile::damage_inside_ends_with_a_message()
{
    // A drawing with everything in it, packed again after the damage: now the
    // numbers themselves are wrong
    for (const char *name : {"blocks.dxf", "linework.dxf"}) {
        const Opened opened = open(writeReady(read(name), {}));
        QRandomGenerator random(3);
        int refused = 0;
        const Quiet quiet;
        for (int i = 0; i < 4000; ++i) {
            Opened damaged = opened;
            for (int k = random.bounded(3); k >= 0; --k) {
                const qsizetype at = random.bounded(int(damaged.inside.size()));
                switch (random.bounded(3)) {
                case 0: damaged.inside[at] = char(random.bounded(256)); break;
                case 1: damaged.inside.remove(at, 1 + random.bounded(20)); break;
                case 2: damaged.inside.insert(at, QByteArray(1 + random.bounded(9), char(0xff))); break;
                }
                if (damaged.inside.isEmpty())
                    damaged.inside = "x";
            }
            ReadResult r = readReady(close(damaged));
            if (!r.ok) {
                QVERIFY(!r.error.isEmpty());
                ++refused;
                continue;
            }
            // What is taken can be used: every number leads somewhere
            const auto d = std::make_shared<const Drawing>(std::move(r.drawing));
            d->triangleCount();
            d->segmentCount();
            RayIndex(d).cast({0, 0, 1e4}, {0.01, 0.02, -1}, 1e6);
            writeReady(*d, {});
        }
        QVERIFY(refused > 1000);
    }
}

void TstReadyFile::every_number_that_points_is_checked_data()
{
    QTest::addColumn<std::function<void(Drawing &)>>("damage");
    const auto row = [](const char *name, std::function<void(Drawing &)> damage) {
        QTest::newRow(name) << damage;
    };
    row("a corner", [](Drawing &d) { d.meshes[0].indices[4] = 8; });
    row("the corner after the last", [](Drawing &d) { d.meshes[0].indices.back() = 0xffffffff; });
    row("the layer of a shape", [](Drawing &d) { d.meshes[0].layer = 2; });
    row("the layer of a part", [](Drawing &d) { d.parts[0].layer = 7; });
    row("a part inside itself", [](Drawing &d) { d.parts[1].parent = 1; });
    row("a part inside a later one", [](Drawing &d) { d.parts[0].parent = 1; });
    row("the part of a place", [](Drawing &d) { d.placed[0].part = 2; });
    row("the shape of a place", [](Drawing &d) { d.placed[0].mesh = 1; });
    row("the line of a place", [](Drawing &d) { d.placed[0].mesh = -1; d.placed[0].polyline = 0; });
    row("a place without a shape", [](Drawing &d) { d.placed[0].mesh = -1; });
    row("the layer of a place", [](Drawing &d) { d.placed[1].layer = 2; });
    row("the block of a place", [](Drawing &d) { d.inserts[0].block = 1; });
    row("the shape of a block", [](Drawing &d) { d.blocks[0].meshes[0] = 1; });
    row("no number", [](Drawing &d) { d.parts[0].place.m[1][1] = std::nan(""); });
    row("an endless one", [](Drawing &d) { d.meshes[0].positions[3] = INFINITY; });
}

void TstReadyFile::every_number_that_points_is_checked()
{
    Drawing d = boxes({placedAt(0, 0, 0), placedAt(5, 0, 0)});
    d.blocks.push_back({QStringLiteral("Box"), {0}, {}, {}, false, {}});
    KeptInsert insert;
    insert.block = 0;
    d.inserts.push_back(insert);
    QVERIFY(readReady(writeReady(d, {})).ok);
    QFETCH(std::function<void(Drawing &)>, damage);
    damage(d);
    const ReadResult r = readReady(writeReady(d, {}));
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains(QLatin1String("damaged")), qPrintable(r.error));
}

void TstReadyFile::a_few_bytes_cannot_ask_for_much()
{
    // Before the first list: units, extents, origin
    const Opened opened = open(writeReady({}, {}));
    const auto number = [](quint64 v) {
        QByteArray out;
        for (; v >= 0x80; v >>= 7)
            out += char(v | 0x80);
        return out + char(v);
    };
    // A count of layers, of names and of lists, as large as a number can be and
    // as large as is let through, with nothing behind it
    const qsizetype layers = 1 + 1 + 8 + 8 + 1 + 1 + 24;
    QCOMPARE(opened.inside.at(layers), char(0));
    for (int list = 0; list < 7; ++list)
        for (const quint64 count : {~quint64(0), quint64(1) << 40, quint64(900000)}) {
            Opened asks = opened;
            asks.inside = opened.inside.left(layers) + QByteArray(list, 0) + number(count);
            QElapsedTimer time;
            time.start();
            QVERIFY(!readReady(close(asks)).ok);
            QVERIFY2(time.elapsed() < 2000, qPrintable(QString::number(time.elapsed())));
        }
    // Zeros pack a thousandfold: very many empty texts from a small file
    Opened empty = opened;
    empty.inside = opened.inside.left(layers) + number(0) + number(50000000) + QByteArray(50000000, 0);
    const QByteArray file = close(empty);
    QVERIFY(file.size() < 200000);
    const ReadResult r = readReady(file);
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains(QLatin1String("more than")), qPrintable(r.error));

    // And few long ones: 1,000 names of 1 MiB. It ends long before all is unpacked.
    Opened names = opened;
    names.inside = opened.inside.left(layers) + number(0) + number(1000);
    const QByteArray name = number(1 << 20) + QByteArray(1 << 20, 'x');
    for (int i = 0; i < 1000; ++i)
        names.inside += name;
    const QByteArray longOnes = close(names);
    QVERIFY(longOnes.size() < 2000000);
    double unpacked = 0;
    ReadOptions watched;
    watched.progress = [&](double done) { unpacked = done; };
    const ReadResult l = readReady(longOnes, watched);
    QVERIFY(!l.ok);
    QVERIFY2(l.error.contains(QLatin1String("more than")), qPrintable(l.error));
    QVERIFY2(unpacked < 0.2, qPrintable(QString::number(unpacked)));

    // Many that are short, or have nothing in them: what is made of them counts, not
    // what they take in the file
    for (const QByteArray &one : {number(1) + 'x' + number(1) + 'y', number(0) + number(0)}) {
        Opened lists = opened;
        const int many = 7999999;
        lists.inside = opened.inside.left(layers) + number(0) + number(0) + number(1) + number(many)
            + one.repeated(many);
        unpacked = 0;
        const ReadResult s = readReady(close(lists), watched);
        QVERIFY(!s.ok);
        QVERIFY2(s.error.contains(QLatin1String("more than")), qPrintable(s.error));
    }

    // A model that repeats one thing says little as well, and is read
    std::vector<Affine> places;
    for (int i = 0; i < 200000; ++i)
        places.push_back(placedAt(i % 1000, i / 1000, 0));
    const ReadResult v = readReady(writeReady(boxes(places), {}));
    QVERIFY2(v.ok, qPrintable(v.error));
    QCOMPARE(v.drawing.parts.size(), places.size());
}

void TstReadyFile::a_piece_that_lies_about_its_size()
{
    Opened opened = open(writeReady({}, {}));
    const auto with = [&](const QByteArray &packed) {
        QByteArray out = opened.head;
        const quint32 size = qToLittleEndian(quint32(packed.size()));
        out.append(reinterpret_cast<const char *>(&size), sizeof size);
        return out + packed + QByteArray(4, 0);
    };
    QByteArray much = qCompress(QByteArray(60 << 20, 0));
    QVERIFY(!readReady(with(much)).ok);
    // Says it has 100 bytes and has 60 MB
    qToBigEndian(quint32(100), much.data());
    QVERIFY(!readReady(with(much)).ok);
    QVERIFY(!readReady(with(QByteArray())).ok);
    QVERIFY(!readReady(with(qCompress(QByteArray()))).ok);
}

void TstReadyFile::blocks_too_deep_in_each_other()
{
    const auto chain = [](int deep) {
        Drawing d = boxes({});
        for (int i = 0; i < deep; ++i) {
            KeptBlock b;
            b.meshes = {0};
            KeptInsert insert;
            // The last one holds the first: that is in files, too
            insert.block = (i + 1) % deep;
            b.inserts = {insert};
            d.blocks.push_back(b);
        }
        KeptInsert first;
        first.block = 0;
        d.inserts.push_back(first);
        return writeReady(d, {});
    };
    QVERIFY(readReady(chain(64)).ok);
    const ReadResult r = readReady(chain(65));
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains(QLatin1String("deep")), qPrintable(r.error));
    QVERIFY(!readReady(chain(300000)).ok);
}

void TstReadyFile::the_limits_hold()
{
    const QByteArray file = writeReady(boxes({placedAt(0, 0, 0), placedAt(5, 0, 0)}), {});
    const auto error = [&](const std::function<void(ReadOptions &)> &set) {
        ReadOptions options;
        set(options);
        const ReadResult r = readReady(file, options);
        return r.ok ? QStringLiteral("taken") : r.error;
    };
    QCOMPARE(error([](ReadOptions &o) { o.maxTriangles = 24; o.maxPoints = 16; o.maxParts = 2; }),
             QStringLiteral("taken"));
    QVERIFY(error([](ReadOptions &o) { o.maxTriangles = 23; }).contains(QLatin1String("triangles")));
    QVERIFY(error([](ReadOptions &o) { o.maxPoints = 15; }).contains(QLatin1String("corners")));
    QVERIFY(error([](ReadOptions &o) { o.maxParts = 1; }).contains(QLatin1String("more than 1 ")));
    const std::atomic<bool> cancelled = true;
    ReadOptions options;
    options.cancelled = &cancelled;
    QVERIFY(readReady(file, options).interrupted);
}

void TstReadyFile::a_large_plant_is_small()
{
    // The small plant, and the same shapes placed thirty times as often
    Drawing d = read("plant-small.dxf");
    const qsizetype small = writeReady(d, {}).size();
    const auto parts = d.parts;
    const auto placed = d.placed;
    for (int i = 1; i < 30; ++i) {
        const int off = int(d.parts.size());
        for (Part p : parts) {
            p.parent = p.parent < 0 ? -1 : p.parent + off;
            p.place.m[0][3] += 9000 * i;
            d.parts.push_back(p);
        }
        for (Placed p : placed) {
            p.part = p.part < 0 ? -1 : p.part + off;
            d.placed.push_back(p);
        }
    }
    const qsizetype large = writeReady(d, {}).size();
    qInfo() << "small" << small << "bytes, thirty times" << large << "bytes," << d.triangleCount() << "triangles";
    QVERIFY(large < 5 << 20);
}

void TstReadyFile::for_others_the_picture_stays_and_the_rest_goes()
{
    Drawing d = read("plant-small.dxf");
    Polyline nowhere;
    nowhere.entityType = QStringLiteral("LINE");
    nowhere.points = {1, 2, 3, 4, 5, 6};
    d.polylines.push_back(nowhere);
    d.hasHeaderExtents = true;
    d.headerExtentsMin = {1234.5, 0, 0};
    const QByteArray own = writeReady(d, "from this file");
    QVERIFY(isReady(own) && !isReady("CLAYCA") && !isReady("import QtQuick"));
    QString error;
    const ReadResult r = readReady(readyForOthers(own, &error));
    QVERIFY2(r.ok, qPrintable(r.error + error));
    const Drawing &o = r.drawing;
    // What is seen, and what it is called
    QCOMPARE(o.parts.size(), d.parts.size());
    QCOMPARE(o.layers.size(), d.layers.size());
    QCOMPARE(o.placed.size(), d.placed.size());
    QCOMPARE(o.triangleCount(), d.triangleCount());
    QCOMPARE(o.segmentCount(), d.segmentCount());
    QVERIFY(same(o.origin, d.origin) && same(o.extentsMin, d.extentsMin) && same(o.extentsMax, d.extentsMax));
    bool had = false;
    for (size_t i = 0; i < d.parts.size(); ++i) {
        const Part &p = d.parts[i], &q = o.parts[i];
        QVERIFY(p.name == q.name && p.entityType == q.entityType && p.layer == q.layer && p.color == q.color
                && p.parent == q.parent && p.missing == q.missing && same(p.position, q.position)
                && samePlace(p.place, q.place));
        had = had || !p.attributes.isEmpty();
        QVERIFY(q.attributes.isEmpty() && q.handle.isEmpty());
    }
    QVERIFY(had);
    for (const Placed &p : o.placed)
        if (p.mesh >= 0)
            QCOMPARE(o.meshes[size_t(p.mesh)].positions, d.meshes[size_t(p.mesh)].positions);
    // And nothing else
    QVERIFY(o.blocks.empty() && o.inserts.empty() && !o.hasHeaderExtents);
    QVERIFY(o.polylines.back().points.empty());
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("o.claycad"));
    QVERIFY(writeReadyFile(path, o, {}));
    QCOMPARE(readyMadeFrom(path), QByteArray());
    // Of a damaged one nothing goes, rather than all of it
    QVERIFY(readyForOthers(own.left(own.size() / 2), &error).isNull());
    QVERIFY(!error.isEmpty());
}

void TstReadyFile::a_ray_meets_what_is_nearest()
{
    const auto d = std::make_shared<const Drawing>(
        boxes({placedAt(0, 0, 0), placedAt(10, 0, 0, 2, 3, 0.5), placedAt(0, 0, 50)}));
    const RayIndex index(d);
    auto hit = index.cast({0, 0, 100}, {0, 0, -1}, 1000);
    QVERIFY(hit);
    QCOMPARE(hit->placed, 2);
    QCOMPARE(hit->distance, 49.0);
    QVERIFY(same(hit->normal, {0, 0, 1}));
    // From between them, and a way that is not of length 1
    hit = index.cast({0, 0, 40}, {0, 0, -2}, 1000);
    QVERIFY(hit);
    QCOMPARE(hit->placed, 0);
    QCOMPARE(hit->distance, 19.5);
    QCOMPARE(hit->at.z, 1.0);
    // Scaled another way in each direction
    hit = index.cast({30, 2.9, 0.4}, {-1, 0, 0}, 1000);
    QVERIFY(hit);
    QCOMPARE(hit->placed, 1);
    QCOMPARE(hit->at.x, 12.0);
    QVERIFY(same(hit->normal, {1, 0, 0}));
    QVERIFY(!index.cast({30, 3.1, 0.4}, {-1, 0, 0}, 1000));
    // From inside, the wall is seen from its back
    hit = index.cast({0, 0, 0}, {0, 1, 0}, 1000);
    QVERIFY(hit);
    QVERIFY(same(hit->normal, {0, -1, 0}));
    // Not as far as that
    QVERIFY(!index.cast({0, 0, 100}, {0, 0, -1}, 48));
    QVERIFY(!index.cast({0, 0, 100}, {0, 0, 1}, 1000));
}

void TstReadyFile::a_ray_goes_through_hidden_layers()
{
    Drawing d = boxes({placedAt(0, 0, 0), placedAt(0, 0, 50)});
    d.placed[1].layer = 1;
    const RayIndex index(std::make_shared<const Drawing>(std::move(d)));
    QCOMPARE(index.cast({0, 0, 100}, {0, 0, -1}, 1000)->placed, 1);
    QCOMPARE(index.cast({0, 0, 100}, {0, 0, -1}, 1000, {false, true})->placed, 0);
    QVERIFY(!index.cast({0, 0, 100}, {0, 0, -1}, 1000, {true, true}));
}

void TstReadyFile::a_ray_by_every_triangle_data()
{
    QTest::addColumn<QByteArray>("name");
    for (const char *name : {"blocks.dxf", "solids.dxf", "plant-small.dxf"})
        QTest::newRow(name) << QByteArray(name);
}

// What the boxes lead to is what going through all triangles finds
void TstReadyFile::a_ray_by_every_triangle()
{
    QFETCH(QByteArray, name);
    const auto d = std::make_shared<const Drawing>(read(name.constData()));
    const RayIndex index(d);
    struct Triangle
    {
        Vec3 a, b, c;
        int placed;
    };
    std::vector<Triangle> all;
    for (size_t i = 0; i < d->placed.size(); ++i) {
        const Placed &p = d->placed[i];
        if (p.mesh < 0)
            continue;
        const Mesh &m = d->meshes[size_t(p.mesh)];
        const Affine *at = d->moved(p);
        const auto corner = [&](size_t k) {
            const float *q = &m.positions[size_t(m.indices[k]) * 3];
            const Vec3 v{q[0], q[1], q[2]};
            return at ? at->map(v) : v;
        };
        for (size_t k = 0; k + 2 < m.indices.size(); k += 3)
            all.push_back({corner(k), corner(k + 1), corner(k + 2), int(i)});
    }
    const Vec3 size = sub(d->extentsMax, d->extentsMin);
    const double around = len(size);
    QRandomGenerator random(12);
    const auto some = [&](double span) { return (random.generateDouble() - 0.5) * span; };
    int met = 0;
    for (int i = 0; i < 400; ++i) {
        const Vec3 from{some(2 * size.x), some(2 * size.y), some(2 * size.z)};
        const Vec3 to{some(size.x), some(size.y), some(size.z)};
        const Vec3 way = normed(sub(to, from));
        double best = 2 * around;
        int which = -1;
        for (const Triangle &t : all) {
            const Vec3 ab = sub(t.b, t.a), ac = sub(t.c, t.a), p = cross(way, ac);
            const double det = dot(ab, p);
            if (det == 0)
                continue;
            const Vec3 s = sub(from, t.a), q = cross(s, ab);
            const double u = dot(s, p) / det, v = dot(way, q) / det, far = dot(ac, q) / det;
            if (u >= 0 && v >= 0 && u + v <= 1 && far >= 0 && far < best) {
                best = far;
                which = t.placed;
            }
        }
        const auto hit = index.cast(from, way, 2 * around);
        QCOMPARE(bool(hit), which >= 0);
        if (!hit)
            continue;
        ++met;
        QVERIFY2(qAbs(hit->distance - best) < 1e-5 * around,
                 qPrintable(QStringLiteral("%1 and %2").arg(hit->distance).arg(best)));
        QVERIFY(dot(hit->normal, way) <= 1e-9);
        QVERIFY(qAbs(len(hit->normal) - 1) < 1e-6);
    }
    QVERIFY(met > 0);
}

void TstReadyFile::odd_rays_meet_nothing()
{
    const RayIndex none(std::make_shared<const Drawing>());
    QVERIFY(!none.cast({0, 0, 0}, {1, 0, 0}, 10));
    // Made flat by its place, and by nothing at all
    const RayIndex flat(std::make_shared<const Drawing>(
        boxes({placedAt(0, 0, 0, 1, 1, 0), placedAt(0, 0, -9, 0, 0, 0)})));
    QVERIFY(!flat.cast({0, 0, 10}, {0, 0, -1}, 100));
    const RayIndex one(std::make_shared<const Drawing>(boxes({placedAt(0, 0, 0)})));
    QVERIFY(!one.cast({0, 0, 10}, {0, 0, 0}, 100));
    QVERIFY(!one.cast({0, 0, std::nan("")}, {0, 0, -1}, 100));
    QVERIFY(!one.cast({0, 0, 10}, {0, 0, -INFINITY}, 100));
    QVERIFY(one.cast({0, 0, 10}, {0, 0, -1}, INFINITY));
}

QTEST_GUILESS_MAIN(TstReadyFile)
#include "tst_ready_file.moc"
