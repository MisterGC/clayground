// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "sab.h"

#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Clayground::Cad {

namespace {

// A value takes many times the room in memory that it has in the file
constexpr qsizetype kMostValues = 5000000;

// Every read is checked against what is left, so a length of the file can
// never lead past its end.
class Bytes
{
public:
    explicit Bytes(const QByteArray &data) : p_(data.constData()), end_(p_ + data.size()) {}

    bool atEnd() const { return p_ == end_; }
    qint64 left() const { return end_ - p_; }

    template<typename T>
    bool number(T *out)
    {
        if (left() < qint64(sizeof(T)))
            return false;
        *out = qFromLittleEndian<T>(p_);
        p_ += sizeof(T);
        return true;
    }
    bool real(double *out)
    {
        quint64 bits = 0;
        if (!number(&bits))
            return false;
        std::memcpy(out, &bits, sizeof(bits));
        // A number that is none reads as 0 and is caught where the shape
        // it makes does not fit its neighbours
        if (!std::isfinite(*out))
            *out = 0.0;
        return true;
    }
    template<typename Length>
    bool text(QByteArrayView *out)
    {
        Length n = 0;
        if (!number(&n) || quint64(n) > quint64(left()))
            return false;
        *out = QByteArrayView(p_, qsizetype(n));
        p_ += n;
        return true;
    }
    bool skip(QByteArrayView what)
    {
        if (left() < what.size() || std::memcmp(p_, what.data(), size_t(what.size())) != 0)
            return false;
        p_ += what.size();
        return true;
    }

private:
    const char *p_;
    const char *end_;
};

} // namespace

bool readSab(const QByteArray &data, SabFile *file, QString *error)
{
    Bytes in(data);
    if (!in.skip("ACIS BinaryFile") && !in.skip("ASM BinaryFile4")) {
        *error = QStringLiteral("a form of solid body that is not known");
        return false;
    }
    qint32 version = 0, records = 0, entities = 0, flags = 0;
    if (!in.number(&version) || !in.number(&records) || !in.number(&entities)
        || !in.number(&flags)) {
        *error = QStringLiteral("a solid body that breaks off");
        return false;
    }
    file->version = version;
    file->tokens.reserve(size_t(std::min<qsizetype>(data.size() / 6, kMostValues)));

    // The head goes on with three texts and three numbers, which read like
    // the values of a record but belong to none
    int head = 6;
    SabRecord record;
    QByteArray type;
    bool typed = false;
    int depth = 0;
    for (;;) {
        quint8 tag = 0;
        if (!in.number(&tag)) {
            *error = QStringLiteral("a solid body that breaks off");
            return false;
        }
        SabToken t;
        bool ok = true;
        bool keep = true;
        switch (tag) {
        case 2: { qint8 v = 0; ok = in.number(&v); t.i = v; break; }
        case 3: { qint16 v = 0; ok = in.number(&v); t.i = v; break; }
        case 4: { qint32 v = 0; ok = in.number(&v); t.i = v; break; }
        case 5: {
            quint32 bits = 0;
            ok = in.number(&bits);
            float f = 0;
            std::memcpy(&f, &bits, sizeof(f));
            t.kind = SabToken::Real;
            t.v[0] = std::isfinite(f) ? double(f) : 0.0;
            break;
        }
        case 6: t.kind = SabToken::Real; ok = in.real(&t.v[0]); break;
        case 7: t.kind = SabToken::Text; ok = in.text<quint8>(&t.text); break;
        case 8: t.kind = SabToken::Text; ok = in.text<quint16>(&t.text); break;
        case 9:
        case 18: t.kind = SabToken::Text; ok = in.text<quint32>(&t.text); break;
        case 10: t.kind = SabToken::True; break;
        case 11: t.kind = SabToken::False; break;
        case 12: { qint32 v = 0; ok = in.number(&v); t.kind = SabToken::Ref; t.i = v; break; }
        case 13:
        case 14:
            // The name of a record comes in pieces, the last with its own
            // tag. Inside a record the same tags carry a name of its parts.
            t.kind = SabToken::Text;
            ok = in.text<quint8>(&t.text);
            if (ok && !typed) {
                keep = false;
                if (!type.isEmpty())
                    type += '-';
                type += t.text;
                if (tag == 13) {
                    typed = true;
                    record.type = type;
                    record.base = type.mid(type.lastIndexOf('-') + 1);
                    record.first = file->tokens.size();
                    // What follows is not the body: nothing, or how it
                    // looked before it was changed
                    if (type.startsWith("End-of-") || type.startsWith("Begin-of-ACIS-History"))
                        return true;
                }
            }
            break;
        case 15: t.kind = SabToken::Open; ++depth; break;
        case 16: t.kind = SabToken::Close; --depth; ok = depth >= 0; break;
        case 17:
            keep = false;
            ok = typed && depth == 0;
            record.count = file->tokens.size() - record.first;
            file->records.push_back(record);
            typed = false;
            type.clear();
            break;
        case 19:
        case 20:
            t.kind = SabToken::Vector;
            ok = in.real(&t.v[0]) && in.real(&t.v[1]) && in.real(&t.v[2]);
            break;
        case 21: { qint32 v = 0; ok = in.number(&v); t.kind = SabToken::Enum; t.i = v; break; }
        case 22: t.kind = SabToken::Vector2; ok = in.real(&t.v[0]) && in.real(&t.v[1]); break;
        case 23: { qint64 v = 0; ok = in.number(&v); t.i = v; break; }
        default:
            *error = QStringLiteral("a solid body with a value of an unknown kind");
            return false;
        }
        if (!ok) {
            *error = QStringLiteral("a solid body that breaks off");
            return false;
        }
        if (head > 0) {
            --head;
            continue;
        }
        if (keep) {
            if (!typed) {
                *error = QStringLiteral("a solid body with a value outside its records");
                return false;
            }
            if (qsizetype(file->tokens.size()) >= kMostValues) {
                *error = QStringLiteral("a solid body with too many values");
                return false;
            }
            file->tokens.push_back(t);
        }
    }
}

} // namespace Clayground::Cad
