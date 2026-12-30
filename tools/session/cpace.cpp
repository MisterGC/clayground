// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "cpace.h"

#include <QCryptographicHash>
#include <QRandomGenerator>
#include <array>

namespace {

// Numbers modulo 2^255 - 19 in 16 limbs of 16 bits, as TweetNaCl (public
// domain) has them: no branch and no index depends on a value.
using Field = std::array<qint64, 16>;

constexpr qint64 kA = 486662;       // of Curve25519, y^2 = x^3 + A x^2 + x

Field number(qint64 n)
{
    Field out{};
    out[0] = n & 0xffff;
    out[1] = n >> 16;
    return out;
}

void carry(Field& a)
{
    for (int i = 0; i < 16; ++i) {
        a[i] += 1 << 16;
        const qint64 over = a[i] >> 16;
        if (i < 15)
            a[i + 1] += over - 1;
        else
            a[0] += 38 * (over - 1);
        a[i] -= over * 65536;
    }
}

Field operator+(const Field& a, const Field& b)
{
    Field out;
    for (int i = 0; i < 16; ++i)
        out[i] = a[i] + b[i];
    return out;
}

Field operator-(const Field& a, const Field& b)
{
    Field out;
    for (int i = 0; i < 16; ++i)
        out[i] = a[i] - b[i];
    return out;
}

Field operator*(const Field& a, const Field& b)
{
    std::array<qint64, 31> sum{};
    for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 16; ++j)
            sum[i + j] += a[i] * b[j];
    Field out;
    for (int i = 0; i < 16; ++i)
        out[i] = sum[i] + (i < 15 ? 38 * sum[i + 16] : 0);
    carry(out);
    carry(out);
    return out;
}

// Swaps them when `yes` is 1
void swapIf(Field& a, Field& b, qint64 yes)
{
    const qint64 mask = -yes;
    for (int i = 0; i < 16; ++i) {
        const qint64 other = mask & (a[i] ^ b[i]);
        a[i] ^= other;
        b[i] ^= other;
    }
}

// To an exponent of `bits` ones in a row, less those of `without`, which
// everybody knows
Field power(const Field& a, int bits, quint32 without)
{
    Field out = number(1);
    for (int i = bits - 1; i >= 0; --i) {
        out = out * out;
        if (i > 31 || !(without >> i & 1))
            out = out * a;
    }
    return out;
}

// 2^255 - 21: all ones but bits 2 and 4
Field inverse(const Field& a) { return power(a, 255, 0b10100); }
// 2^254 - 10: all ones but bits 0 and 3. 1 for a square, -1 for none.
Field squareness(const Field& a) { return power(a, 254, 0b1001); }

Field fromBytes(const QByteArray& bytes)
{
    Field out;
    for (int i = 0; i < 16; ++i)
        out[i] = quint8(bytes[2 * i]) + (qint64(quint8(bytes[2 * i + 1])) << 8);
    out[15] &= 0x7fff;
    return out;
}

QByteArray toBytes(Field a)
{
    for (int i = 0; i < 3; ++i)
        carry(a);
    // The one number below 2^255 - 19
    for (int round = 0; round < 2; ++round) {
        Field less;
        less[0] = a[0] - 0xffed;
        for (int i = 1; i < 16; ++i) {
            less[i] = a[i] - (i < 15 ? 0xffff : 0x7fff) - ((less[i - 1] >> 16) & 1);
            less[i - 1] &= 0xffff;
        }
        const qint64 below = (less[15] >> 16) & 1;
        less[15] &= 0xffff;
        swapIf(a, less, 1 - below);
    }
    QByteArray out(CPace::kBytes, Qt::Uninitialized);
    for (int i = 0; i < 16; ++i) {
        out[2 * i] = char(a[i] & 0xff);
        out[2 * i + 1] = char(a[i] >> 8 & 0xff);
    }
    return out;
}

// With its length before it, seven bits to a byte
QByteArray withLength(const QByteArray& text)
{
    QByteArray out;
    for (quint64 left = quint64(text.size());;) {
        const quint8 seven = left & 0x7f;
        left >>= 7;
        out += char(left ? seven | 0x80 : seven);
        if (!left)
            return out + text;
    }
}

QByteArray sha512(const QByteArray& text) { return QCryptographicHash::hash(text, QCryptographicHash::Sha512); }

const QByteArray kGroup = QByteArrayLiteral("CPace255");
constexpr int kHashBlock = 128;

// Elligator 2: a point of the curve or its twist from any number
QByteArray pointOf(const QByteArray& bytes)
{
    const Field r = fromBytes(bytes);
    const Field a = number(kA);
    const Field one = number(1);
    const Field v = (number(0) - a) * inverse(one + number(2) * (r * r));
    const Field is = squareness(v * (v * v) + a * (v * v) + v);
    return toBytes(is * v - (one - is) * (a * inverse(number(2))));
}

} // namespace

QByteArray CPace::generator(const QByteArray& secret, const QByteArray& channel, const QByteArray& run)
{
    const QByteArray start = withLength(kGroup), what = withLength(secret);
    const QByteArray filled(qMax<qsizetype>(0, kHashBlock - 1 - what.size() - start.size()), '\0');
    return pointOf(sha512(start + what + withLength(filled) + withLength(channel) + withLength(run)).left(kBytes));
}

QByteArray CPace::scalar()
{
    std::array<quint32, kBytes / 4> random;
    QRandomGenerator::system()->fillRange(random.data(), qsizetype(random.size()));
    return QByteArray(reinterpret_cast<const char*>(random.data()), kBytes);
}

QByteArray CPace::multiply(const QByteArray& scalar, const QByteArray& point)
{
    if (scalar.size() != kBytes || point.size() != kBytes)
        return {};
    QByteArray n = scalar;
    n[0] = char(n[0] & 0xf8);
    n[31] = char((n[31] & 0x7f) | 0x40);

    const Field x1 = fromBytes(point);
    const Field a24 = number((kA - 2) / 4);
    Field x2 = number(1), z2 = number(0), x3 = x1, z3 = number(1);
    for (int i = 254; i >= 0; --i) {
        const qint64 bit = quint8(n[i / 8]) >> (i % 8) & 1;
        swapIf(x2, x3, bit);
        swapIf(z2, z3, bit);
        const Field a = x2 + z2, b = x2 - z2;
        const Field da = (x3 - z3) * a, cb = (x3 + z3) * b;
        const Field aa = a * a, bb = b * b, e = aa - bb;
        x3 = (da + cb) * (da + cb);
        z3 = x1 * ((da - cb) * (da - cb));
        x2 = aa * bb;
        z2 = e * (aa + a24 * e);
        swapIf(x2, x3, bit);
        swapIf(z2, z3, bit);
    }
    const QByteArray out = toBytes(x2 * inverse(z2));
    quint8 any = 0;
    for (const char byte : out)
        any |= quint8(byte);
    return any ? out : QByteArray();
}

QByteArray CPace::key(const QByteArray& run, const QByteArray& shared, const QByteArray& first,
                      const QByteArray& firstName, const QByteArray& second, const QByteArray& secondName)
{
    return sha512(withLength(kGroup + "_ISK") + withLength(run) + withLength(shared) + withLength(first)
                  + withLength(firstName) + withLength(second) + withLength(secondName));
}
