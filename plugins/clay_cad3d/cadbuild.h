// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "drawing.h"

#include <QByteArray>
#include <QVector3D>

#include <atomic>
#include <vector>

// From a Drawing to what is drawn of it (#856). A large model has thousands of
// parts, and a draw call for each is far more than a headset has time for. So
// the parts are merged into cells, each one mesh of what stands near each other:
// few enough to draw, and what is behind you can be left out. A shape that
// stands at very many places can be drawn as copies of one mesh instead.
//
// A free function on plain data, so it runs on any thread and a test needs no
// scene.

struct CadBuildOptions
{
    double creaseAngle = 30.0;  // as CadMeshGeometry has it
    // About how many triangles a cell has, and how many cells there are at most:
    // with more triangles than both allow the cells get larger
    int cellTriangles = 20000;
    int mostCells = 64;
    // A shape is drawn as copies when it has as many triangles and stands at as
    // many places; 0 places for never. Copies are all drawn or none, so the ones
    // behind you cost as much as the others.
    int copiesFrom = 0;
    int copiedTriangles = 200;
    int mostCopied = 24;        // shapes drawn that way
    const std::atomic<bool> *cancelled = nullptr;
};

// One mesh: a cell, or a shape that is drawn as copies
struct CadPieceData
{
    // xyz, normal xyz, rgba: ten floats a corner, as CadMeshData
    static constexpr int kStride = 10 * int(sizeof(float));

    QByteArray vertices;
    QByteArray indices;         // uint32, three to a triangle
    // Of a cell: what is on one layer comes together, so a layer is switched off
    // by leaving its triangles out
    struct Range
    {
        int layer;
        int from;               // the first index
        int count;
    };
    std::vector<Range> ranges;
    // Of a shape drawn as copies: where, and on which layer each stands
    struct Copy
    {
        Clayground::Cad::Affine place;
        int layer;
    };
    std::vector<Copy> copies;
    // Around all of it, in the drawing's positions, and around the mesh itself
    QVector3D boundsMin;
    QVector3D boundsMax;
    QVector3D meshMin;
    QVector3D meshMax;

    int triangleCount() const { return int(indices.size() / qsizetype(3 * sizeof(quint32))); }
};

struct CadBuild
{
    std::vector<CadPieceData> pieces;
    // By Drawing::placed, the piece it is in, or -1
    std::vector<int> pieceOf;
};

CadBuild buildCadPieces(const Clayground::Cad::Drawing &drawing, const CadBuildOptions &options = {});
