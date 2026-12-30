// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QElapsedTimer>
#include <QString>
#include <QVariantMap>
#include <optional>

// What is said about notes in a session (#747), and what of it is taken. The
// host keeps the notes; "note" names the message:
//
//   guest to host
//     all                                 the whole list, and news from then on
//     add {ref, scene, text, position, normal, object}
//     change {ref, scene, id, text}
//     remove {ref, scene, id}
//     none {ref, scene}                   delete all of them
//   host to guest
//     all {scene, notes, first, last}     a piece of the list
//     set {one}                           a note that is new or another one now
//     gone {id, by}, none {by}
//     done {ref, why}                     to who asked; why is empty for "done"
//
// Everything here comes from somebody else's device. A name is never taken from
// a guest: the host knows whose connection it is.
namespace NoteTalk {

constexpr int kMostLetters = 200;       // as SceneNotes has it
constexpr int kMostNotes = 500;
constexpr int kPiece = 25;              // notes in one message
constexpr int kMostName = 100;          // of the thing a note is about

// Fit to be shown: no control characters, one line, nothing that turns the
// direction of what follows, no half letters
QString words(const QString& text, int most);

// A note as a host sends it, cleaned; none when it has no place or no text
std::optional<QVariantMap> note(const QVariant& from);

// What a person asks for, cleaned; none when it is nothing of the above
std::optional<QVariantMap> request(const QVariantMap& from);

// Some at once and then a few a second: more than anybody does by hand, and
// too few to keep a host busy
class Budget
{
public:
    static constexpr double kAtOnce = 20;
    static constexpr double kPerSecond = 5;

    explicit Budget(double atOnce = kAtOnce, double perSecond = kPerSecond)
        : m_atOnce(atOnce), m_perSecond(perSecond), m_left(atOnce) {}

    bool take(double cost = 1);
    // For tests, which do not wait
    void pass(double seconds) { m_left = qMin(m_atOnce, m_left + seconds * m_perSecond); }

private:
    double m_atOnce;
    double m_perSecond;
    double m_left;
    QElapsedTimer m_since;
};

} // namespace NoteTalk
