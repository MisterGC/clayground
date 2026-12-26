// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QString>

// Who may be in a session (#743): whoever has the twelve digits its host reads
// out. They never go over the network. Both sides make a key from them and
// from the session's tag, a random number anybody may know, slowly enough that
// trying all codes against something overheard takes longer than a session
// lasts.
//
// Two things are made from the key. The door is what the host's network asks
// of a joiner, and opens nothing else. The word is what every question and
// answer about the sandbox is proven with, by both sides. It is another one
// for each connection, as it covers the fingerprints of the connection's two
// ends: a proof counts on the connection it was made for and nowhere else.
namespace SessionCode {

constexpr int kDigits = 12;

QString make();
// The code in what a person typed, and what follows it: the last number of the
// host's address, for a Wi-Fi in which the search finds nothing. An empty code
// when there are not enough digits.
struct Typed
{
    QString code;
    int number = 0;
};
Typed read(const QString& text);
// In groups of three, to be read out
QString spoken(const QString& code);

QString makeTag();
bool isTag(const QString& text);

// Takes a fifth of a second on a Mac
QByteArray key(const QString& code, const QString& tag);
QString door(const QByteArray& key);
// Null without fingerprints: a connection nobody vouches for has no word
QByteArray word(const QByteArray& key, const QString& fingerprints);

// How a guest knows its host again after a lost connection. Everybody in a
// session has its code, so that alone says nothing about whose it is. The host
// gives each guest a token of its own, made from a secret that lives as long as
// the host's dojo and is told to nobody, and never gives out the same one twice.
// Later it shows that it can make that token, on the new connection's word.
QString token(const QString& secret, const QString& guest);
QString tokenProof(const QString& token, const QByteArray& word);

} // namespace SessionCode
