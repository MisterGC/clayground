// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>

// Two who know the same short secret make a long key out of it, over a line
// somebody else may read and change (#796). It is CPace, the way of the IETF's
// draft-irtf-cfrg-cpace-20 for it, as CPACE-X25519-SHA512 with a first and a
// second speaker. Whoever listens learns nothing to try secrets with, and
// whoever steps in between can try one secret in each exchange.
//
// Only the calculation is here, with nothing of its own in it: the tests hold
// it against the numbers printed in the draft. sessioncode.h says what goes in.
namespace CPace {

constexpr int kBytes = 32;

// The point both start from. `channel` and `run` are what both see of the
// line and of this one exchange; a difference there is another key.
QByteArray generator(const QByteArray& secret, const QByteArray& channel, const QByteArray& run);

// A new number of this side's own
QByteArray scalar();

// X25519 of RFC 7748. Empty for a point nobody honest sends, which would make
// a key that anybody knows.
QByteArray multiply(const QByteArray& scalar, const QByteArray& point);

// The key out of the point both have come to, and of what was said: the
// first speaker's point and name, and the second one's
QByteArray key(const QByteArray& run, const QByteArray& shared, const QByteArray& first,
               const QByteArray& firstName, const QByteArray& second, const QByteArray& secondName);

} // namespace CPace
