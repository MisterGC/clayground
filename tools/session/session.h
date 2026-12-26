// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "livesource.h"
#include "sandboxshare.h"
#include "sessioncarrier.h"

#include <QHash>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QQuaternion>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVector3D>
#include <memory>
#include <optional>

class QQmlEngine;

// One side of a session (#743): the dojo that shares its sandbox, or somebody
// who joined it. SessionRoom.qml is its other half, with the network, the
// search on the Wi-Fi and the shapes of the others; it calls what is
// Q_INVOKABLE here and does what the signals under "To the room" say.
//
// Nothing listens, searches or is announced before open().
class Session : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool hosting READ hosting CONSTANT)
    // Of LanRooms; another one for tests
    Q_PROPERTY(int port READ port CONSTANT)
    Q_PROPERTY(QString tag READ tag CONSTANT)
    Q_PROPERTY(QString door READ door NOTIFY changed)
    Q_PROPERTY(bool searching READ searching NOTIFY changed)
    // Whether this person is shown to the others: to nobody who has not
    // proven the code
    Q_PROPERTY(bool showsItself READ showsItself NOTIFY changed)
    // Where somebody at a window looks from, after look()
    Q_PROPERTY(bool looking READ looking)
    Q_PROPERTY(QVector3D eyes READ eyes)
    Q_PROPERTY(QQuaternion gaze READ gaze)
    // Whether they have switched their pointer on; and, after look(), whether
    // it points anywhere, where its beam ends, and whether it meets something
    Q_PROPERTY(bool pointing READ pointing NOTIFY pointingChanged)
    Q_PROPERTY(bool points READ points)
    Q_PROPERTY(QVector3D end READ end)
    Q_PROPERTY(bool meets READ meets)

public:
    // What another version of the session's messages is called. Raise it
    // whenever an older build would take them for something else.
    // 2: a person's pose says where they point (#746).
    static constexpr int kProtocol = 2;

    ~Session() override;

    virtual bool hosting() const = 0;
    virtual QString tag() const { return {}; }
    virtual QString door() const { return {}; }
    virtual bool searching() const { return false; }
    virtual bool showsItself() const = 0;
    int port() const { return m_port; }

    // Makes the room in this engine, which has to outlive the session. For
    // somebody in a headset it is the engine of the XrStage.
    bool open(QQmlEngine* engine);
    bool isOpen() const { return m_room != nullptr; }
    // `now` for whoever goes away with it: else the room goes with the next
    // events, as the call may come from one of its own functions
    void close(bool now = false);

    // The others are shown in this View3D, and this person is where its
    // camera is. Null for a sandbox without one: nobody is seen, then.
    void enterView(QObject* view);
    // ... or on this XrStage, and this person is where the headset is
    void enterStage(QObject* stage);
    // Before the scene they are shown in is destroyed
    void leaveScene();

    // This person's name, and one of somebody else fit to be shown
    void setName(const QString& name) { m_name = plain(name); }
    QString name() const { return m_name; }
    static QString plain(const QString& name);
    static QString ownName();
    static QString version();
    // Why two programs do not fit together, for a person to read; empty when
    // they do. `whose` is "Anna's session" or "Ben's program".
    static QString misfit(const QString& whose, const QString& theirVersion, int theirProtocol);

    Q_INVOKABLE void look();
    bool looking() const { return m_looking; }
    QVector3D eyes() const { return m_eyes; }
    QQuaternion gaze() const { return m_gaze; }

    // The pointer of somebody at a window. In a headset it is the stage's.
    void setPointing(bool on);
    bool pointing() const { return m_pointing; }
    // Where the mouse is in the window of the view, and that it has left it
    void mouseAt(const QPointF& place) { m_mouse = place; }
    void mouseGone() { m_mouse.reset(); }
    bool points() const { return m_points; }
    QVector3D end() const { return m_end; }
    bool meets() const { return m_meets; }

    // How many of the others are shown, for the tests
    int peopleShown() const;
    QObject* room() const { return m_room.get(); }

public slots:
    // From the room
    virtual void nodeCame(const QString& node, const QString& fingerprints) = 0;
    virtual void nodeWent(const QString& node) = 0;
    virtual void heard(const QString& node, const QVariantMap& message) = 0;
    virtual void roomsFound(const QVariantList&) {}
    virtual void ownNumberIs(int) {}
    virtual void troubled(int) {}
    virtual void failed(const QString& reason, const QString& message) = 0;

signals:
    void changed();
    void pointingChanged();
    // To the room. A host's node takes no part until it is let in.
    void letIn(const QString& node);
    void putOut(const QString& node);
    void say(const QString& node, const QVariantMap& message);
    void knock(const QString& code, const QString& door);
    void askNumber(int number);
    void hangUp();

protected:
    explicit Session(QObject* parent);

private:
    void aim();
    void standIn(const QVariant& scene);

    std::unique_ptr<QObject> m_room;
    QPointer<QObject> m_view;
    bool m_looking = false;
    QString m_name;
    QVector3D m_eyes;
    QQuaternion m_gaze;
    bool m_pointing = false;
    std::optional<QPointF> m_mouse;
    bool m_points = false;
    bool m_meets = false;
    QVector3D m_end;
    int m_port = 0;
};

// The one whose sandbox it is.
class HostSession : public Session
{
    Q_OBJECT

public:
    // How long a node may be there without proving the code
    static constexpr int kProveMs = 5000;

    // The secret is what guests know this host again by; one that comes back
    // for the same guests has the same. Another one for every host otherwise.
    explicit HostSession(const QString& code, const QString& secret = {}, QObject* parent = nullptr);
    ~HostSession() override { close(true); }

    bool hosting() const override { return true; }
    QString tag() const override { return m_tag; }
    QString door() const override;
    bool showsItself() const override;

    // The sandbox as it is on the disk now; called once it has loaded here
    void share(const QString& entry);
    void shareNothing();
    const SandboxShare& files() const { return m_share; }

    QString code() const { return m_code; }
    // What the person at the desk reads: the code, who is there, what goes
    QString line() const;

    void nodeCame(const QString& node, const QString& fingerprints) override;
    void nodeWent(const QString& node) override;
    void heard(const QString& node, const QVariantMap& message) override;
    void ownNumberIs(int number) override;
    void troubled(int trouble) override;
    void failed(const QString& reason, const QString& message) override;

private:
    struct Guest
    {
        QString name;
        bool in = false;        // agreed, and sees the scene
        QByteArray word;
        QString id;             // what its token was made for
    };
    QJsonObject aboutFor(const QString& node, const QUrlQuery& query);
    void introduce(const QString& node, const QUrlQuery& query);

    QString m_code;
    QString m_tag;
    QString m_secret;
    QByteArray m_key;
    SandboxShare m_share;
    QString m_entry;
    QString m_whyNot;
    QString m_news;
    QHash<QString, Guest> m_guests;
    int m_number = 0;
    int m_trouble = 0;
};

// Somebody who joins it.
class GuestSession : public Session
{
    Q_OBJECT

public:
    enum Phase {
        Entering,       // no code yet, and no network
        Searching,      // for the session the code opens
        Asking,         // it is found and proven; the person has to agree
        Arriving,       // the first files are on their way
        Inside
    };
    Q_ENUM(Phase)

    // The files are kept below this folder, which is emptied first
    explicit GuestSession(const QString& folder, QObject* parent = nullptr);
    ~GuestSession() override { close(true); }

    bool hosting() const override { return false; }
    QString door() const override { return m_door; }
    bool searching() const override { return m_phase == Searching; }
    bool showsItself() const override { return m_phase == Inside; }

    Phase phase() const { return m_phase; }
    // False when that is no code
    bool enter(QQmlEngine* engine, const QString& typed);
    // The answer to question()
    Q_SLOT void agree();
    // Back to Entering, with nothing of the network left
    void leave();

    // Whose session it is and what it brings, to be asked before any of it is
    // fetched
    QString question() const;
    QString hostName() const { return m_host; }
    QString what() const { return m_what; }
    // Why something did not work, or what goes on; empty when all is well
    QString notice() const { return m_notice; }
    void setNotice(const QString& notice);

    LiveSource& source() { return m_source; }
    // The scene of this version is shown: the older ones can go
    void shown(const QString& versionFolder);

    void nodeCame(const QString& node, const QString& fingerprints) override;
    void nodeWent(const QString& node) override;
    void heard(const QString& node, const QVariantMap& message) override;
    void roomsFound(const QVariantList& rooms) override;
    void failed(const QString& reason, const QString& message) override;

private:
    void go(Phase phase);
    void tryNext();
    void onConnected();
    void onTold();
    void giveUpRoom(const QString& notice);
    void introduce();

    SessionCarrier m_carrier;
    LiveSource m_source;
    QTimer m_patience;
    Phase m_phase = Entering;
    QString m_code;
    int m_number = 0;
    QVariantList m_rooms;
    QSet<QString> m_tried;          // rooms this code does not open
    QString m_knocking;             // the room it is tried at now
    QString m_door;
    QByteArray m_key;
    QString m_hostNode;
    QString m_host;
    QString m_what;
    QString m_notice;
    QByteArray m_word;
    QString m_id;                   // under which the host knows this guest,
    QString m_token;                // and what only that host can make for it
    bool m_other = false;           // another host than the one agreed to
    bool m_agreed = false;
    bool m_known = false;           // the host has proven the code
    int m_try = 0;                  // a key made for an older try is not used
};
