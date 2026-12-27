// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "carrier.h"

#include <QElapsedTimer>
#include <QList>
#include <QTimer>
#include <QVariantMap>

// Brings a LiveSource's questions to the host of a session and the answers
// back, in messages. sandboxshare.h says what is in one.
class SessionCarrier : public Carrier
{
    Q_OBJECT

public:
    explicit SessionCarrier(QObject* parent = nullptr);

    void ask(quint64 id, const Question& question) override;
    void drop() override;

    // From the host
    void hear(const QVariantMap& message);

signals:
    // To the host
    void say(const QVariantMap& message);

private:
    struct Open
    {
        Question question;
        bool sent = false;
        Answer answer;
        qsizetype size = -1;
        qsizetype askedUpTo = 0;
        QElapsedTimer quiet;
    };

    void send();
    void finish(quint64 id, const Answer& answer);
    void lookForSilence();

    QMap<quint64, Open> m_open;
    QTimer m_silence;
};
