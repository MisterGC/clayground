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
//
// Over the internet (#796) six digits come before the twelve. They say where
// the session is found at a meeting server, which therefore knows them, and
// nothing hangs on them. The key is not made from a tag there: whoever could
// step in between has all the time there is to try codes. The two sides agree
// on one instead, see Agreement, and get their word from that.
namespace SessionCode {

constexpr int kDigits = 12;
constexpr int kFindDigits = 6;

QString make();
QString makeFind();
// The code in what a person typed, and what follows it: the last number of the
// host's address, for a Wi-Fi in which the search finds nothing. An empty code
// when there are not enough digits. With eighteen the first six are `find`, and
// only then the session is one over the internet: no code of a Wi-Fi is that
// long, with a number or a digit too many.
struct Typed
{
    QString code;
    int number = 0;
    QString find;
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

// What a session is called at a meeting server
QString meetingName(const QString& find);

// How two who know the code get the same key over a connection that somebody
// may have stepped into (#796), see cpace.h. Each sends own() and makes the key
// from what the other sent. With another code, or another connection than the
// other one sees, it is another key, and nobody can tell from own() or from a
// proof which code would have been right: one exchange is one try. So a side
// answers once on each connection.
class Agreement
{
public:
    enum Side { Guest, Host };
    Agreement(Side side, const QString& code, const QString& fingerprints);

    QByteArray own() const { return m_own.toHex(); }
    // Empty when that is nothing to make a key of
    QByteArray key(const QByteArray& others) const;

private:
    Side m_side;
    QByteArray m_run;
    QByteArray m_scalar;
    QByteArray m_own;
};
// The host's, before the guest says anything of itself
QByteArray hostProof(const QByteArray& word);

// How a guest knows its host again after a lost connection. Everybody in a
// session has its code, so that alone says nothing about whose it is. The host
// gives each guest a token of its own, made from a secret that lives as long as
// the host's dojo and is told to nobody, and never gives out the same one twice.
// Later it shows that it can make that token, on the new connection's word.
QString token(const QString& secret, const QString& guest);
QString tokenProof(const QString& token, const QByteArray& word);

} // namespace SessionCode
