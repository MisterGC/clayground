// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QQueue>
#include <QTimer>
#include <QVector3D>
#include <optional>

// What the character's mouth does while the agent's answer is played (#763), and
// what it points at meanwhile. It plays nothing: it goes by the length and the
// loudness of what is played, so it moves on a device that is silent as well.
class AgentVoice : public QObject
{
    Q_OBJECT

public:
    // It goes on pointing for a moment after the last word about a thing. A short
    // word is over while the character still looks at who listens (1.5 s), and then
    // it turns there (1 s and more) and holds its arm out (1.5 s). With 2.5 s it did
    // not point at all where pictures came slowly (#859).
    static constexpr int kPointsOnMs = 4500;

    explicit AgentVoice(QObject* parent = nullptr);

    // After all that waits; `pointsTo` from its first word on, until another
    // sentence points elsewhere
    void say(const QByteArray& wav, const std::optional<QVector3D>& pointsTo = {});
    void hush();
    bool speaks() const { return m_speaks; }
    std::optional<QVector3D> pointsTo() const { return m_pointsTo; }
    // How long ago it began to point there
    qint64 pointsSinceMs() const { return m_pointsTo ? m_pointsSince.elapsed() : 0; }
    // In how many ms it points elsewhere, as far as the sentences that are here
    // tell; -1 when none of them does
    int pointsAgainIn() const;

    // 0 to 1, at this moment
    struct Mouth { qreal open = 0, wide = 0, round = 0; };
    Mouth mouth() const;

    // How long a sound plays, from the header of its WAV. By its own length: a
    // service that writes while it speaks does not know that one yet.
    static int lengthMs(const QByteArray& wav);
    // One for each kStepMs of it
    static constexpr int kStepMs = 40;
    static QList<Mouth> mouthsOf(const QByteArray& wav);

signals:
    // It begins or ends to speak, or points elsewhere
    void changed();

private:
    void next();

    struct Sentence { int ms = 0; QList<Mouth> mouths; std::optional<QVector3D> pointsTo; };
    QQueue<Sentence> m_waiting;
    Sentence m_now;
    bool m_speaks = false;
    std::optional<QVector3D> m_pointsTo;
    QElapsedTimer m_since;
    QElapsedTimer m_pointsSince;
    QTimer m_end;
    QTimer m_pointsOn;
};
