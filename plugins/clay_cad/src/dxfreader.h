// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "drawing.h"

#include <QByteArray>
#include <QString>

namespace Clayground::Cad {

// Reads an ASCII DXF into a Drawing (#663).
//
// Read: the unit and extents of the header, the layer table, and in model
// space the entities MESH, 3DFACE, POLYLINE (2D and 3D polylines, polyface
// and polygon meshes), LWPOLYLINE, LINE, ARC and CIRCLE. Every other entity
// type is counted by name in Drawing::unknownEntities. Blocks are not
// expanded: an INSERT is counted like any other unknown type.
ReadResult readDxf(const QByteArray &content, const ReadOptions &options = {});
ReadResult readDxfFile(const QString &path, const ReadOptions &options = {});

// The colour of an AutoCAD Colour Index (1..255). Index 7 is white, the
// colour AutoCAD draws it in on a dark background.
Rgb aciColor(int index);

// The name and the length in metres of an $INSUNITS code; 0 metres for
// "unitless" and for a code the reader does not know.
QString unitName(int insunits);
double metersPerUnit(int insunits);

} // namespace Clayground::Cad
