// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QString>

#include <vector>

// Reads the records of a stored solid body (#855).
//
// A CAD program keeps a solid as the exact shapes it is made of, in the
// binary form of ACIS, called SAB. Every value in it is preceded by a byte
// that says what it is, so the file can be cut into records without knowing
// what a record means. What they mean is the business of body.cpp.
namespace Clayground::Cad {

struct SabToken
{
    enum Kind {
        Int,            // i
        Enum,           // i: a choice whose meaning depends on the record
        Ref,            // i: the number of a record, -1 for none
        Real,           // v[0]
        True,           // also "reversed", "double" and "finite"
        False,          // also "forward", "single" and "infinite"
        Text,           // text
        Vector,         // v: a place or a direction
        Vector2,        // v[0], v[1]
        Open,           // the parts of a curve or surface made of others
        Close
    };
    Kind kind = Int;
    qint64 i = 0;
    double v[3] = {0, 0, 0};
    QByteArrayView text;
};

struct SabRecord
{
    QByteArray type;        // "plane-surface"
    QByteArray base;        // what follows the last dash: "surface"
    size_t first = 0;       // into SabFile::tokens
    size_t count = 0;
};

struct SabFile
{
    int version = 0;
    std::vector<SabToken> tokens;
    std::vector<SabRecord> records;

    const SabToken *begin(const SabRecord &r) const { return tokens.data() + r.first; }
    const SabToken *end(const SabRecord &r) const { return begin(r) + r.count; }
};

// False with a reason when data is not such a file or breaks off. Texts in
// the tokens point into data, which has to outlive the file.
bool readSab(const QByteArray &data, SabFile *file, QString *error);

} // namespace Clayground::Cad
