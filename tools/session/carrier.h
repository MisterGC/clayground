// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkReply;

// How a LiveSource's questions get to whoever has the sandbox, and the answers
// back: over HTTP on the cable (#676), or through a session's network (#743).
// It knows nothing of what is asked, and vouches for nothing: every answer
// comes with the proof its sender made, and LiveSource looks at that.
class Carrier : public QObject
{
    Q_OBJECT

public:
    struct Question
    {
        QByteArray target;      // a path with its query, such as "/state?known="
        QByteArray nonce;
        QByteArray proof;       // empty for the one question that needs none
    };
    struct Answer
    {
        int code = 0;           // as in HTTP; 0 when none came
        QByteArray proof;
        QByteArray body;
        QString error;          // what went wrong on the way, for the log
    };

    using QObject::QObject;

    // Answered later by one answered(id), unless dropped before
    virtual void ask(quint64 id, const Question& question) = 0;
    // Forgets what is still asked: it belongs to a try that is over
    virtual void drop() = 0;
    // The other end is gone: nothing kept open to it is of use
    virtual void forgetConnections() {}

signals:
    void answered(quint64 id, const Carrier::Answer& answer);
};

// To quest-run on the Mac, through the port adb brings to this device.
class HttpCarrier : public Carrier
{
    Q_OBJECT

public:
    explicit HttpCarrier(const QUrl& server, QObject* parent = nullptr);

    // Only this device's own address: what an app loads from there it runs.
    static bool isAllowed(const QUrl& server);

    void ask(quint64 id, const Question& question) override;
    void drop() override;
    void forgetConnections() override;

private:
    QNetworkAccessManager m_net;
    QUrl m_server;
    QHash<quint64, QNetworkReply*> m_open;
};
