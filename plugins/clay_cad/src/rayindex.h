// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "drawing.h"

#include <memory>
#include <optional>
#include <vector>

// What a ray meets first in a Drawing (#856). A view merges thousands of parts
// into a few meshes, and the picture then no longer says which part is where:
// this asks the parts themselves.
//
// Boxes within boxes, twice: once around the triangles of each shape, which is
// kept once however often it is placed, and once around the shapes where they
// stand. Nothing in it changes after it was made, so threads can share it.
namespace Clayground::Cad {

// A binary tree over things that have a box. Each node halves what it holds,
// so it is never deeper than a number of them has bits.
class BoxTree
{
public:
    struct Box
    {
        float low[3];
        float high[3];
    };

    void build(const std::vector<Box> &boxes);
    bool empty() const { return nodes_.empty(); }
    const Box &box() const { return nodes_.front().box; }

    // `visit` gets the things whose box the ray enters before `reach`, near
    // ones first as far as the tree knows, and shortens `reach` when it met one
    template<typename Visit>
    void cast(const Vec3 &from, const Vec3 &direction, double &reach, const Visit &visit) const;

private:
    struct Node
    {
        Box box;
        // A leaf has count things from `first` on in order_; any other node has
        // its children at first and first + 1
        quint32 first = 0;
        quint32 count = 0;
    };
    static double enters(const Box &box, const Vec3 &from, const Vec3 &inverse, double reach);

    std::vector<Node> nodes_;
    std::vector<quint32> order_;
};

class RayIndex
{
public:
    explicit RayIndex(std::shared_ptr<const Drawing> drawing);

    struct Hit
    {
        double distance = 0;    // in lengths of `direction`
        int placed = -1;        // index into Drawing::placed
        Vec3 at;
        Vec3 normal;            // of length 1, towards where the ray comes from
    };
    // In the drawing's positions. Triangles count from both sides, lines not at
    // all. A layer that is true in `hidden` is gone through.
    std::optional<Hit> cast(const Vec3 &from, const Vec3 &direction, double length,
                            const std::vector<bool> &hidden = {}) const;

    const Drawing &drawing() const { return *drawing_; }

private:
    std::shared_ptr<const Drawing> drawing_;
    std::vector<BoxTree> shapes_;       // by mesh, empty when it stands nowhere
    BoxTree places_;
    std::vector<quint32> placed_;       // what places_ has, as indices into placed
};

} // namespace Clayground::Cad
