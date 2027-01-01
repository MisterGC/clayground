// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "drawing.h"

#include <QByteArray>
#include <QString>

namespace Clayground::Cad {

// Reads an ASCII DXF into a Drawing (#663).
//
// Read: the unit and extents of the header, the layer table, and in model
// space and in every block placed there the entities MESH, 3DFACE, POLYLINE
// (2D and 3D polylines, polyface and polygon meshes), LWPOLYLINE, LINE, ARC,
// CIRCLE, INSERT with its ATTRIBs, and solid bodies (3DSOLID, BODY, REGION and
// the SURFACE family) as a DXF of version 2013 or later holds them (#855).
// Every other entity type is counted by name in Drawing::unknownEntities.
ReadResult readDxf(const QByteArray &content, const ReadOptions &options = {});
ReadResult readDxfFile(const QString &path, const ReadOptions &options = {});

// Whether a file is a drawing of a CAD program, a DXF of either kind or a DWG,
// whatever it is called: by how it begins. CadFile goes by the content, too.
bool isCadFile(const QString &path);

// What dxfwriter.h marks the record of a block with that could not have the name
// of its object, as another one has it: the application of its extended data,
// where the name follows as text. The reader calls the block by that name.
constexpr const char *kNameTag = "CLAYGROUND_NAME";

// The colour of an AutoCAD Colour Index (1..255). Index 7 is white, the
// colour AutoCAD draws it in on a dark background.
Rgb aciColor(int index);

// The name and the length in metres of an $INSUNITS code; 0 metres for
// "unitless" and for a code the reader does not know.
QString unitName(int insunits);
double metersPerUnit(int insunits);

} // namespace Clayground::Cad
