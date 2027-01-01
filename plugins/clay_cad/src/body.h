// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "drawing.h"

#include <QByteArray>
#include <QMap>
#include <QString>

#include <functional>
#include <vector>

// Turns a stored solid body into triangles (#855).
//
// A solid is stored as the exact shapes it is made of: this plane, that
// cylinder, and the lines and curves where they meet. Flat, round, conical,
// ring-shaped and spherical faces are cut into triangles; a freeform face is
// counted in `missing` and left out.
//
// Every edge is broken into straight pieces once and both faces beside it use
// the same points, so a body whose faces are all read is closed: each edge of
// a triangle has exactly one partner that runs the other way.
namespace Clayground::Cad {

struct BodyOptions
{
    // As ReadOptions::tolerance: the largest distance between a round shape
    // and the flat pieces it is made of; 0 takes 1 % of each radius
    double tolerance = 0.0;
    // A body of more triangles than this is read with a tolerance of 0
    // instead, and not at all when that is not enough
    int maxTriangles = 2000000;
    // Asked again and again meanwhile; false gives up
    std::function<bool()> goOn;
};

struct BodyMesh
{
    // x, y, z triples in the body's coordinates, and three indices per
    // triangle, anticlockwise seen from outside
    std::vector<double> positions;
    std::vector<quint32> indices;
    int faces = 0;                  // read and cut into triangles
    QMap<QString, int> missing;     // what is not, and how often
    bool coarser = false;           // it was too large for the tolerance
};

BodyMesh readBody(const QByteArray &sab, const BodyOptions &options = {});

// Into how many straight pieces a curve of this radius is broken, turning by
// sweep (in radians): at least one per quarter turn, at most 4096 per turn.
int curveSegments(double radius, double sweep, double tolerance);

} // namespace Clayground::Cad
