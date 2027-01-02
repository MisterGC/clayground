// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "cadbuild.h"

#include "cadmeshgeometry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <tuple>

using namespace Clayground::Cad;

namespace {

constexpr float kFar = std::numeric_limits<float>::max();

struct Bounds
{
    float low[3] = {kFar, kFar, kFar};
    float high[3] = {-kFar, -kFar, -kFar};

    void take(const float *p)
    {
        for (int i = 0; i < 3; ++i) {
            low[i] = std::min(low[i], p[i]);
            high[i] = std::max(high[i], p[i]);
        }
    }
    void take(const Bounds &b)
    {
        take(b.low);
        take(b.high);
    }
    float middle(int axis) const { return low[axis] / 2 + high[axis] / 2; }
};

// The meshes of one part on one layer, welded into one with a normal at every
// corner. It is the same wherever they stand.
struct Shape3d
{
    struct Corner
    {
        float p[3];
        float n[3];
        int mesh;               // which of the meshes, for its colour
    };
    std::vector<Corner> corners;
    std::vector<quint32> indices;
};

Shape3d smooth(const Drawing &d, const std::vector<int> &meshes, double creaseAngle)
{
    QByteArray positions, indices;
    std::vector<int> meshOf;    // by corner of the file
    quint32 base = 0;
    for (size_t k = 0; k < meshes.size(); ++k) {
        const Mesh &m = d.meshes[size_t(meshes[k])];
        positions.append(reinterpret_cast<const char *>(m.positions.data()),
                         qsizetype(m.positions.size() * sizeof(float)));
        for (const quint32 i : m.indices) {
            const quint32 at = base + i;
            indices.append(reinterpret_cast<const char *>(&at), sizeof at);
        }
        meshOf.insert(meshOf.end(), size_t(m.vertexCount()), int(k));
        base += quint32(m.vertexCount());
    }
    const CadMeshData flat = buildCadMesh(positions, indices, {}, creaseAngle);

    // Three corners to a triangle came back, in the order they were given. Those
    // of one place with one normal become one again.
    Shape3d out;
    out.indices.reserve(size_t(flat.vertexCount));
    const auto *v = reinterpret_cast<const float *>(flat.vertices.constData());
    const auto *from = reinterpret_cast<const quint32 *>(indices.constData());
    std::vector<int> first(meshOf.size(), -1), next;
    constexpr int kLooks = 16;  // a corner of thousands of flat faces has a normal for each
    for (int i = 0; i < flat.vertexCount; ++i, v += 10) {
        const quint32 corner = from[i];
        int same = -1, looks = 0;
        for (int c = first[corner]; c >= 0 && looks < kLooks; c = next[size_t(c)], ++looks)
            if (std::memcmp(out.corners[size_t(c)].n, v + 3, 3 * sizeof(float)) == 0) {
                same = c;
                break;
            }
        if (same < 0) {
            same = int(out.corners.size());
            Shape3d::Corner added;
            std::memcpy(added.p, v, 3 * sizeof(float));
            std::memcpy(added.n, v + 3, 3 * sizeof(float));
            added.mesh = meshOf[corner];
            out.corners.push_back(added);
            next.push_back(first[corner]);
            first[corner] = same;
        }
        out.indices.push_back(quint32(same));
    }
    return out;
}

// What belongs to one part and is on one layer, at one place
struct Unit
{
    size_t from = 0, to = 0;    // in the sorted list of what is placed
    int layer = 0;
    const Affine *place = nullptr;
    std::shared_ptr<const Shape3d> shape;
};

// What goes into a cell as a whole: a unit, or some triangles of a large one
struct Item
{
    int unit = 0;
    std::vector<quint32> triangles;     // empty for all
    int count = 0;
    Bounds bounds;
};

// Cuts a list into pieces of about `most` triangles, each of what is near to each
// other: halves along the longest side, again and again
template<typename Count, typename Middle, typename Done>
void cut(std::vector<quint32> &list, size_t from, size_t to, qint64 most, const Count &count,
         const Middle &middle, const Done &done)
{
    struct Open { size_t from, to; };
    std::vector<Open> open{{from, to}};
    while (!open.empty()) {
        const Open at = open.back();
        open.pop_back();
        qint64 all = 0;
        float low[3] = {kFar, kFar, kFar}, high[3] = {-kFar, -kFar, -kFar};
        for (size_t i = at.from; i < at.to; ++i) {
            all += count(list[i]);
            for (int axis = 0; axis < 3; ++axis) {
                const float m = middle(list[i], axis);
                low[axis] = std::min(low[axis], m);
                high[axis] = std::max(high[axis], m);
            }
        }
        if (all <= most || at.to - at.from < 2) {
            done(at.from, at.to);
            continue;
        }
        int axis = 0;
        for (int i = 1; i < 3; ++i)
            if (high[i] - low[i] > high[axis] - low[axis])
                axis = i;
        std::sort(list.begin() + qptrdiff(at.from), list.begin() + qptrdiff(at.to),
                  [&](quint32 a, quint32 b) {
                      const float ma = middle(a, axis), mb = middle(b, axis);
                      return ma < mb || (ma == mb && a < b);
                  });
        // Where half of the triangles are on either side, and something on both
        size_t half = at.from;
        for (qint64 sum = 0; half < at.to - 1 && sum * 2 < all; ++half)
            sum += count(list[half]);
        half = std::max(half, at.from + 1);
        open.push_back({half, at.to});
        open.push_back({at.from, half});
    }
}

// How a normal turns with a place: by the transpose of its inverse, up to a
// factor, which making it length 1 again takes out
struct NormalTurn
{
    double m[3][3];
    explicit NormalTurn(const Affine &a)
    {
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) {
                const int r1 = (r + 1) % 3, r2 = (r + 2) % 3, c1 = (c + 1) % 3, c2 = (c + 2) % 3;
                m[r][c] = a.m[r1][c1] * a.m[r2][c2] - a.m[r1][c2] * a.m[r2][c1];
            }
    }
    void turn(const float *from, float *to) const
    {
        double v[3];
        for (int r = 0; r < 3; ++r)
            v[r] = m[r][0] * double(from[0]) + m[r][1] * double(from[1]) + m[r][2] * double(from[2]);
        const double length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        for (int r = 0; r < 3; ++r)
            to[r] = length > 0 ? float(v[r] / length) : from[r];
    }
};

// What is sorted by where it stands needs numbers that can be compared, and a
// file can hold ones that run over on the way
float fit(double v)
{
    constexpr double kMost = 1e30;
    return v >= -kMost && v <= kMost ? float(v) : v > 0 ? float(kMost) : v < 0 ? float(-kMost) : 0.f;
}

void moveTo(const Affine *place, const float *from, float *to)
{
    Vec3 p{double(from[0]), double(from[1]), double(from[2])};
    if (place)
        p = place->map(p);
    to[0] = fit(p.x);
    to[1] = fit(p.y);
    to[2] = fit(p.z);
}

class Builder
{
public:
    Builder(const Drawing &d, const CadBuildOptions &options) : d_(d), options_(options) {}

    CadBuild build()
    {
        out_.pieceOf.assign(d_.placed.size(), -1);
        collect();
        if (goesOn())
            makeCopies();
        if (goesOn())
            makeCells();
        return goesOn() ? std::move(out_) : CadBuild();
    }

private:
    bool goesOn() const { return !options_.cancelled || !*options_.cancelled; }

    // What belongs together is smoothed together: a shape drawn as single faces
    // is round all the same. Different parts keep the edge between them.
    void collect()
    {
        for (size_t i = 0; i < d_.placed.size(); ++i) {
            const Placed &p = d_.placed[i];
            if (p.mesh >= 0 && d_.meshes[size_t(p.mesh)].triangleCount() > 0)
                order_.push_back(quint32(i));
        }
        std::sort(order_.begin(), order_.end(), [this](quint32 a, quint32 b) {
            const Placed &p = d_.placed[a], &q = d_.placed[b];
            return std::tie(p.part, p.layer, a) < std::tie(q.part, q.layer, b);
        });
        std::map<std::vector<int>, std::shared_ptr<const Shape3d>> known;
        std::vector<int> meshes;
        for (size_t from = 0; from < order_.size() && goesOn();) {
            const Placed &p = d_.placed[order_[from]];
            size_t to = from;
            meshes.clear();
            for (; to < order_.size(); ++to) {
                const Placed &q = d_.placed[order_[to]];
                if (q.part != p.part || q.layer != p.layer)
                    break;
                meshes.push_back(q.mesh);
            }
            auto &shape = known[meshes];
            if (!shape)
                shape = std::make_shared<const Shape3d>(smooth(d_, meshes, options_.creaseAngle));
            units_.push_back({from, to, p.layer, d_.moved(p), shape});
            from = to;
        }
        copied_.assign(units_.size(), false);
    }

    void corner(const Unit &unit, const Shape3d::Corner &c, const float *p, const float *n,
                QByteArray &into) const
    {
        const Rgb rgb = d_.placed[order_[unit.from + size_t(c.mesh)]].color;
        const float *linear = cadLinear();
        const float v[10] = {p[0], p[1], p[2], n[0], n[1], n[2], linear[(rgb >> 16) & 0xff],
                             linear[(rgb >> 8) & 0xff], linear[rgb & 0xff], float(rgb >> 24) / 255.f};
        into.append(reinterpret_cast<const char *>(v), sizeof v);
    }

    void makeCopies()
    {
        if (options_.copiesFrom <= 0)
            return;
        // Of one shape in one set of colours
        std::map<std::pair<const Shape3d *, std::vector<Rgb>>, std::vector<size_t>> same;
        for (size_t u = 0; u < units_.size(); ++u) {
            const Unit &unit = units_[u];
            if (!unit.place || int(unit.shape->indices.size() / 3) < options_.copiedTriangles)
                continue;
            std::vector<Rgb> colors;
            for (size_t i = unit.from; i < unit.to; ++i)
                colors.push_back(d_.placed[order_[i]].color);
            same[{unit.shape.get(), std::move(colors)}].push_back(u);
        }
        std::vector<const std::vector<size_t> *> often;
        for (const auto &[key, units] : same)
            if (units.size() >= size_t(options_.copiesFrom))
                often.push_back(&units);
        // Those that spare most, and the order in memory decides nothing
        const auto spares = [this](const std::vector<size_t> *of) {
            return qint64(of->size()) * qint64(units_[of->front()].shape->indices.size());
        };
        std::sort(often.begin(), often.end(), [&](const auto *a, const auto *b) {
            return std::make_pair(-spares(a), a->front()) < std::make_pair(-spares(b), b->front());
        });
        if (often.size() > size_t(std::max(0, options_.mostCopied)))
            often.resize(size_t(std::max(0, options_.mostCopied)));
        for (const std::vector<size_t> *of : often) {
            const Unit &first = units_[of->front()];
            CadPieceData piece;
            Bounds mesh, all;
            for (const Shape3d::Corner &c : first.shape->corners) {
                corner(first, c, c.p, c.n, piece.vertices);
                mesh.take(c.p);
            }
            piece.indices = QByteArray(reinterpret_cast<const char *>(first.shape->indices.data()),
                                       qsizetype(first.shape->indices.size() * sizeof(quint32)));
            for (const size_t u : *of) {
                const Unit &unit = units_[u];
                piece.copies.push_back({*unit.place, unit.layer});
                all.take(boxOf(mesh, unit.place));
                copied_[u] = true;
                own(unit, int(out_.pieces.size()));
            }
            finish(piece, all, mesh);
        }
    }

    static Bounds boxOf(const Bounds &mesh, const Affine *place)
    {
        Bounds out;
        for (int i = 0; i < 8; ++i) {
            const float p[3] = {i & 1 ? mesh.high[0] : mesh.low[0], i & 2 ? mesh.high[1] : mesh.low[1],
                                i & 4 ? mesh.high[2] : mesh.low[2]};
            float q[3];
            moveTo(place, p, q);
            out.take(q);
        }
        return out;
    }

    void own(const Unit &unit, int piece)
    {
        for (size_t i = unit.from; i < unit.to; ++i)
            out_.pieceOf[order_[i]] = piece;
    }

    void finish(CadPieceData &piece, const Bounds &all, const Bounds &mesh)
    {
        const auto vec = [](const float *p) { return QVector3D(p[0], p[1], p[2]); };
        piece.boundsMin = vec(all.low);
        piece.boundsMax = vec(all.high);
        piece.meshMin = vec(mesh.low);
        piece.meshMax = vec(mesh.high);
        out_.pieces.push_back(std::move(piece));
    }

    void makeCells()
    {
        qint64 all = 0;
        for (size_t u = 0; u < units_.size(); ++u)
            if (!copied_[u])
                all += qint64(units_[u].shape->indices.size() / 3);
        // Halving leaves pieces between half of the size and all of it
        const qint64 most = std::max<qint64>({1, options_.cellTriangles,
                                              all * 2 / std::max(1, options_.mostCells)});
        std::vector<Item> items;
        for (size_t u = 0; u < units_.size() && goesOn(); ++u)
            if (!copied_[u])
                split(int(u), most, items);
        std::vector<quint32> list(items.size());
        for (size_t i = 0; i < list.size(); ++i)
            list[i] = quint32(i);
        if (list.empty())
            return;
        cut(list, 0, list.size(), most, [&](quint32 i) { return items[i].count; },
            [&](quint32 i, int axis) { return items[i].bounds.middle(axis); },
            [&](size_t from, size_t to) {
                if (!goesOn())
                    return;
                std::vector<const Item *> cell;
                for (size_t i = from; i < to; ++i)
                    cell.push_back(&items[list[i]]);
                makeCell(cell);
            });
    }

    // A unit as it is, or cut up when it is larger than a cell should be: the
    // ground of a site is often one single mesh
    void split(int u, qint64 most, std::vector<Item> &items) const
    {
        const Unit &unit = units_[size_t(u)];
        const Shape3d &shape = *unit.shape;
        const size_t triangles = shape.indices.size() / 3;
        std::vector<std::array<float, 3>> placed(shape.corners.size());
        for (size_t i = 0; i < placed.size(); ++i)
            moveTo(unit.place, shape.corners[i].p, placed[i].data());
        const auto add = [&](std::vector<quint32> which) {
            Item item;
            item.unit = u;
            item.count = int(which.empty() ? triangles : which.size());
            if (which.empty())
                for (const auto &p : placed)
                    item.bounds.take(p.data());
            for (const quint32 t : which)
                for (int k = 0; k < 3; ++k)
                    item.bounds.take(placed[shape.indices[size_t(t) * 3 + size_t(k)]].data());
            item.triangles = std::move(which);
            items.push_back(std::move(item));
        };
        if (qint64(triangles) <= most) {
            add({});
            return;
        }
        std::vector<quint32> list(triangles);
        for (size_t i = 0; i < triangles; ++i)
            list[i] = quint32(i);
        cut(list, 0, list.size(), most, [](quint32) { return 1; },
            [&](quint32 t, int axis) {
                float sum = 0;
                for (int k = 0; k < 3; ++k)
                    sum += placed[shape.indices[size_t(t) * 3 + size_t(k)]][size_t(axis)] / 3;
                return sum;
            },
            [&](size_t from, size_t to) {
                add(std::vector<quint32>(list.begin() + qptrdiff(from), list.begin() + qptrdiff(to)));
            });
    }

    void makeCell(std::vector<const Item *> &cell)
    {
        std::stable_sort(cell.begin(), cell.end(), [this](const Item *a, const Item *b) {
            return units_[size_t(a->unit)].layer < units_[size_t(b->unit)].layer;
        });
        size_t corners = 0, triangles = 0;
        for (const Item *item : cell) {
            triangles += size_t(item->count);
            corners += item->triangles.empty() ? units_[size_t(item->unit)].shape->corners.size()
                                               : std::min(units_[size_t(item->unit)].shape->corners.size(),
                                                          item->triangles.size() * 3);
        }
        CadPieceData piece;
        piece.vertices.reserve(qsizetype(corners) * CadPieceData::kStride);
        piece.indices.reserve(qsizetype(triangles * 3 * sizeof(quint32)));
        Bounds all;
        std::vector<int> taken;
        for (const Item *item : cell) {
            const Unit &unit = units_[size_t(item->unit)];
            const Shape3d &shape = *unit.shape;
            const int first = int(piece.indices.size() / qsizetype(sizeof(quint32)));
            quint32 next = quint32(piece.vertices.size() / CadPieceData::kStride);
            const NormalTurn turn(unit.place ? *unit.place : Affine());
            const auto add = [&](const Shape3d::Corner &c) {
                float p[3], n[3];
                moveTo(unit.place, c.p, p);
                if (unit.place)
                    turn.turn(c.n, n);
                else
                    std::memcpy(n, c.n, sizeof n);
                corner(unit, c, p, n, piece.vertices);
                all.take(p);
                return next++;
            };
            const auto index = [&](quint32 i) {
                piece.indices.append(reinterpret_cast<const char *>(&i), sizeof i);
            };
            if (item->triangles.empty()) {
                const quint32 base = next;
                for (const Shape3d::Corner &c : shape.corners)
                    add(c);
                for (const quint32 i : shape.indices)
                    index(base + i);
            } else {
                taken.assign(shape.corners.size(), -1);
                for (const quint32 t : item->triangles)
                    for (int k = 0; k < 3; ++k) {
                        const quint32 c = shape.indices[size_t(t) * 3 + size_t(k)];
                        if (taken[c] < 0)
                            taken[c] = int(add(shape.corners[c]));
                        index(quint32(taken[c]));
                    }
            }
            const int count = int(piece.indices.size() / qsizetype(sizeof(quint32))) - first;
            if (!piece.ranges.empty() && piece.ranges.back().layer == unit.layer)
                piece.ranges.back().count += count;
            else
                piece.ranges.push_back({unit.layer, first, count});
            own(unit, int(out_.pieces.size()));
        }
        finish(piece, all, all);
    }

    const Drawing &d_;
    const CadBuildOptions &options_;
    CadBuild out_;
    std::vector<quint32> order_;
    std::vector<Unit> units_;
    std::vector<bool> copied_;
};

} // namespace

CadBuild buildCadPieces(const Drawing &drawing, const CadBuildOptions &options)
{
    return Builder(drawing, options).build();
}
