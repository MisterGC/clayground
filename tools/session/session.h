// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentshare.h"
#include "livesource.h"
#include "notetalk.h"
#include "relaysettings.h"
#include "sandboxshare.h"
#include "sessioncarrier.h"
#include "sessioncode.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QQuaternion>
#include <QSet>
#include <QString>
#include <QTimer>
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
// Nothing listens, searches or is announced before open(), and nobody outside
// the Wi-Fi is asked anything unless it is a session over the internet (#796):
// one that was shared as that, or joined with a code that says so.
class Session : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool hosting READ hosting CONSTANT)
    // Set before the room is there
    Q_PROPERTY(bool overInternet READ overInternet CONSTANT)
    // Where a session over the internet is found, and under what. An empty
    // server is the one of Clayground.Network.
    Q_PROPERTY(QString meetingServer READ meetingServer CONSTANT)
    Q_PROPERTY(QString meetingName READ meetingName CONSTANT)
    // Who tells a device how it is seen from outside; as Network.iceServers
    Q_PROPERTY(QVariantList iceServers READ iceServers CONSTANT)
    // How long whoever's connection dropped keeps their place here (#325)
    Q_PROPERTY(int holdMs READ holdMs CONSTANT)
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
    // And of what it meets: the way its surface faces, and what it is called
    Q_PROPERTY(QVector3D normal READ normal)
    Q_PROPERTY(QString thing READ thing)
    // The line from the eye through the mouse
    Q_PROPERTY(QVector3D lineFrom READ lineFrom)
    Q_PROPERTY(QVector3D lineWay READ lineWay)
    // How many times as large as in a headset a note is drawn in this window
    Q_PROPERTY(qreal enlarge READ enlarge NOTIFY enlargeChanged)
    // Notes (#747): whether this person at a window takes some, whether the one
    // who keeps them can be asked, and why not
    Q_PROPERTY(bool noting READ noting NOTIFY notingChanged)
    Q_PROPERTY(bool notesReady READ notesReady NOTIFY changed)
    Q_PROPERTY(QString notesAway READ notesAway NOTIFY changed)
    Q_PROPERTY(int mostNotes READ mostNotes CONSTANT)
    // Of the host alone: what the notes of its sandbox are kept under
    Q_PROPERTY(QString scene READ scene NOTIFY sceneChanged)
    // What this person sees of a talk with the agent (#762), as AgentWords has
    // it; without anything in it for nothing. The room shows it in a headset.
    Q_PROPERTY(QVariantMap agentWords READ agentWords NOTIFY agentWordsChanged)
    // They stand beside the character already (#763)
    Q_PROPERTY(bool wordsAtFigure READ wordsAtFigure NOTIFY wordsAtFigureChanged)

public:
    // What another version of the session's messages is called. Raise it
    // whenever an older build would take them for something else.
    // 2: a person's pose says where they point (#746).
    // 3: the host keeps the notes of everybody (#747).
    // 4: one headset can ask the host's agent, everybody hears it (#762).
    // 5: the agent has a character that everybody sees (#763).
    // 6: it glides, and is not made anew at each place (#771).
    // 7: over the internet the two sides agree on a key first (#796).
    // 8: the host's headset says how a scene is drawn in it (#799).
    // 10: the host's headset can put the character somewhere else (#810).
    // 11: a CAD file stays with the host, and comes ready to draw (#856).
    static constexpr int kProtocol = 11;

    ~Session() override;

    virtual bool hosting() const = 0;
    virtual QString tag() const { return {}; }
    virtual QString door() const { return {}; }
    virtual bool searching() const { return false; }
    virtual bool showsItself() const = 0;
    int port() const { return m_port; }
    static int holdMs();
    // The first six digits, or empty for a session on the Wi-Fi
    QString find() const { return m_find; }
    bool overInternet() const { return !m_find.isEmpty(); }
    QString meetingServer() const;
    QString meetingName() const { return SessionCode::meetingName(m_find); }
    QVariantList iceServers() const;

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
    // The version and the commit it was built from, for a person to compare
    static QString build();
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
    QVector3D normal() const { return m_normal; }
    QString thing() const { return m_thing; }
    QVector3D lineFrom() const { return m_lineFrom; }
    QVector3D lineWay() const { return m_lineWay; }
    qreal enlarge() const { return m_enlarge; }

    // Somebody at a window takes notes. In a headset it is the stage's.
    void setNoting(bool on);
    bool noting() const { return m_noting; }
    // Opens the note at this place of the window, or begins one there. False
    // when there is nothing to leave one on.
    bool noteAt(const QPointF& place);
    // The notes as somebody at a window has them, a SceneNotes; null while the
    // session is closed
    QObject* notes() const;
    virtual bool notesReady() const = 0;
    virtual QString notesAway() const { return {}; }
    virtual QString scene() const { return {}; }
    int mostNotes() const { return NoteTalk::kMostNotes; }
    // From the room: this person wants something done
    Q_INVOKABLE virtual void askNote(int ref, const QVariantMap& request) = 0;

    void setAgentWords(const AgentWords& words);
    QVariantMap agentWords() const { return m_agentWords.isEmpty() ? QVariantMap() : m_agentWords.toMap(); }

    // From the room: this person has read enough (#811)
    Q_INVOKABLE void closeWords() { emit wordsClosed(); }
    // How far a try to connect is, as Network.connectionPhase
    Q_INVOKABLE virtual void reaching(const QString& phase) { Q_UNUSED(phase) }

    void setWordsAtFigure(bool at);
    bool wordsAtFigure() const { return m_wordsAtFigure; }
    // Where the eyes of somebody else are; nothing while they are not shown
    std::optional<AgentLook> lookOf(const QString& node) const;

    // How many of the others are shown, for the tests
    int peopleShown() const;
    QObject* room() const { return m_room.get(); }

public slots:
    // From the room
    virtual void nodeCame(const QString& node, const QString& fingerprints) = 0;
    virtual void nodeWent(const QString& node) = 0;
    // The connection to this one is gone, and it is back (#325)
    virtual void nodeAway(const QString& node) = 0;
    virtual void nodeBack(const QString& node) = 0;
    virtual void heard(const QString& node, const QVariantMap& message) = 0;
    virtual void roomsFound(const QVariantList&) {}
    virtual void ownNumberIs(int) {}
    virtual void troubled(int) {}
    // Of a host over the internet: whether others can find it now, and that
    // somebody found it and no connection to them came about
    virtual void reachable(bool) {}
    virtual void missed() {}
    // Of one with a relay server: whether that gives it an address
    virtual void relayAnswered(bool) {}
    // Over the internet, the way to this one goes: "direct", "local" or "relay"
    virtual void routed(const QString&, const QString&) {}
    // How the connection to this one goes, and how long there and back takes
    Q_INVOKABLE void measured(const QString& node, const QString& route, int ms) const;
    virtual void failed(const QString& reason, const QString& message) = 0;

signals:
    void changed();
    void pointingChanged();
    void notingChanged();
    void enlargeChanged();
    void sceneChanged();
    void agentWordsChanged();
    // As AgentFigure::wordsClosed()
    void wordsClosed();
    void wordsAtFigureChanged();
    // From the room: a note is opened, closed, or something about it is new
    void draftChanged();
    // To the room. A host's node takes no part until it is let in.
    void letIn(const QString& node);
    void putOut(const QString& node);
    void say(const QString& node, const QVariantMap& message);
    void knock(const QString& code, const QString& door);
    void askNumber(int number);
    void hostAgain();
    void hangUp();
    void notesTaken(const QString& scene, const QVariantList& notes);
    void noteNews(const QVariantMap& news);
    void noteAnswered(int ref, const QString& why);

protected:
    explicit Session(QObject* parent);
    // The room is there
    virtual void opened() {}
    void setFind(const QString& find) { m_find = find; }
    virtual QString nameOf(const QString& node) const = 0;

private:
    void aim();
    void measure(const QObject& camera);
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
    QVector3D m_normal;
    QString m_thing;
    QVector3D m_lineFrom;
    QVector3D m_lineWay;
    qreal m_enlarge = 1;
    bool m_noting = false;
    AgentWords m_agentWords;
    bool m_wordsAtFigure = false;
    int m_port = 0;
    QString m_find;
};

// The one whose sandbox it is.
class HostSession : public Session
{
    Q_OBJECT

public:
    // How long a node may be there without proving the code
    static constexpr int kProveMs = 5000;
    // Over the internet, how long until the meeting server is asked again
    static constexpr int kAgainMs = 5000;
    // And how many codes can be tried at once, before it is one a second
    static constexpr int kTriesAtOnce = 10;

    // The secret is what guests know this host again by; one that comes back
    // for the same guests has the same. Another one for every host otherwise.
    explicit HostSession(const QString& code, const QString& secret = {}, QObject* parent = nullptr);
    ~HostSession() override { close(true); }

    // Before open(): found by these six digits at a meeting server, and no more
    // on the Wi-Fi
    void shareOverInternet(const QString& find) { setFind(find); }
    // Then also before open(): what whoever cannot be reached directly goes
    // through. No property here or of the room has the login: the shapes of the
    // others stand in the sandbox's scene, and lead to the network.
    void goThrough(const RelaySettings& relay) { m_relay = relay; }

    bool hosting() const override { return true; }
    QString tag() const override { return m_tag; }
    QString door() const override;
    bool showsItself() const override;

    // The sandbox as it is on the disk now; called once it has loaded here
    void share(const QString& entry);
    void shareNothing();
    // What the scene's CAD files are for the others
    void setReady(const SandboxShare::Ready& ready) { m_share.setReady(ready); }
    // More of them are ready to draw now
    void shareReady();
    const SandboxShare& files() const { return m_share; }

    QString code() const { return m_code; }
    // What the person at the desk reads: the code, who is there, what goes
    QString line() const;

    // Everybody hears the host's agent, once there is one
    AgentShare& agent() { return m_agent; }

    // The host keeps the notes, those of this scene from before included
    QString scene() const override { return m_scene; }
    bool notesReady() const override { return !m_scene.isEmpty(); }
    QString notesAway() const override;
    void askNote(int ref, const QVariantMap& request) override;
    // From the room: what was done, for everybody; and what there is now
    Q_INVOKABLE void tellNote(const QVariantMap& news);
    Q_INVOKABLE void keepsNotes(int count, const QString& file);

    void nodeCame(const QString& node, const QString& fingerprints) override;
    void nodeWent(const QString& node) override;
    void nodeAway(const QString& node) override;
    void nodeBack(const QString& node) override;
    void heard(const QString& node, const QVariantMap& message) override;
    void ownNumberIs(int number) override;
    void troubled(int trouble) override;
    void reachable(bool now) override;
    void missed() override;
    void relayAnswered(bool answers) override;
    void routed(const QString& node, const QString& route) override;
    void failed(const QString& reason, const QString& message) override;

protected:
    void opened() override;
    void tellAbout(const QString& entry);
    QString nameOf(const QString& node) const override { return m_guests.value(node).name; }

private:
    struct Guest
    {
        QString name;
        bool in = false;        // agreed, and sees the scene
        QByteArray word;
        QString ends;           // of the connection
        bool tried = false;     // over the internet: has had its one try
        QString route;          // over the internet, once it is known
        bool away = false;      // the connection is gone, the place is not
        QString id;             // what its token was made for
        bool reads = false;     // has asked for the notes, and hears the news
        NoteTalk::Budget notes;
    };
    void setScene(const QString& scene, bool shared);
    void hearNote(const QString& node, Guest& guest, const QVariantMap& message);
    QString doNote(const QVariantMap& request, const QString& by);
    void sendNotes(const QStringList& nodes);
    QJsonObject aboutFor(const QString& node, const QUrlQuery& query);
    void introduce(const QString& node, const QUrlQuery& query);
    void agreeOnKey(const QString& node, Guest& guest, const QByteArray& theirs);
    QString codeLine() const;
    void tellLeft(const QStringList& before) const;

    QString m_code;
    QString m_tag;
    QString m_secret;
    QByteArray m_key;
    SandboxShare m_share;
    AgentShare m_agent;
    QString m_entry;
    QString m_whyNot;
    QString m_news;
    QHash<QString, Guest> m_guests;
    QString m_scene;
    bool m_sceneShared = false;     // its notes go with its files, or not at all
    int m_notes = 0;
    QString m_notesFile;
    int m_number = 0;
    int m_trouble = 0;
    bool m_reachable = false;       // over the internet, at the meeting server
    QString m_away;                 // why not
    QTimer m_again;
    RelaySettings m_relay;
    bool m_relayAway = false;       // was asked, and gave no address
    // Of codes, by whoever finds the session: at one a second nobody lives to
    // see a noticeable part of all there are
    NoteTalk::Budget m_tries{kTriesAtOnce, 1};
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
    bool searching() const override { return m_phase == Searching && !overInternet(); }
    bool showsItself() const override { return m_phase == Inside; }

    Phase phase() const { return m_phase; }
    // False when that is no code
    bool enter(QQmlEngine* engine, const QString& typed);
    // The answer to question()
    Q_SLOT void agree();
    // Back to Entering, with nothing of the network left
    void leave();

    // For a page of somebody who has no scene yet (#870): what goes on, and for
    // how many seconds. Said anew with waited().
    QString doing() const;
    QString progress() const;
    int seconds() const;
    // As long as no connection comes about, it is tried for this long. Then it
    // is Entering again, and notice() says why. Somebody who was in the scene
    // stays in it, and it is tried on.
    static constexpr int kTryMs = 30000;
    // Another time for tests; before enter()
    void setTryMs(int ms) { m_limit.setInterval(ms); }

    // The connection to the host is gone, and may come back
    bool isAway() const { return m_away; }

    // Whose session it is and what it brings, to be asked before any of it is
    // fetched
    QString question() const;
    QString hostName() const { return m_host; }
    QString what() const { return m_what; }
    // Why something did not work, or what goes on; empty when all is well
    QString notice() const { return m_notice; }
    void setNotice(const QString& notice);
    // Over the internet, whether the way goes through a relay server; empty
    // while there is none
    QString route() const { return m_route; }

    LiveSource& source() { return m_source; }
    // The scene of this version is shown: the older ones can go
    void shown(const QString& versionFolder);

    // This one has a button to ask the host's agent with. Before enter().
    void setCanAsk(bool can) { m_canAsk = can; }
    void sayAgent(const QVariantMap& message);

    bool notesReady() const override { return m_notesReady; }
    QString notesAway() const override;
    void askNote(int ref, const QVariantMap& request) override;

    void nodeCame(const QString& node, const QString& fingerprints) override;
    void nodeWent(const QString& node) override;
    void nodeAway(const QString& node) override;
    void nodeBack(const QString& node) override;
    void heard(const QString& node, const QVariantMap& message) override;
    void roomsFound(const QVariantList& rooms) override;
    void routed(const QString& node, const QString& route) override;
    void failed(const QString& reason, const QString& message) override;
    void reaching(const QString& phase) override;

signals:
    // Another second has gone by for somebody who waits
    void waited();
    // agentshare.h says what
    void agentSaid(const QVariantMap& message);

protected:
    QString nameOf(const QString&) const override { return m_host; }

private:
    void go(Phase phase);
    void tryNext();
    // Over the internet there is one place to knock at
    void knockOutside();
    void knockAgain(int ms);
    // From now on it is tried, unless it is already
    void beginTry();
    void endTry();
    // Why it did not work this time. It is tried again.
    void triedInVain(const QString& why, bool again = true);
    void takeKey(const QVariantMap& message);
    void begin(const QByteArray& word);
    void failedOutside(const QString& reason, const QString& message);
    // Back to the page for the code, which says why
    void backWith(const QString& notice);
    void onConnected();
    void onTold();
    void giveUpRoom(const QString& notice, bool again = false);
    void introduce();
    void hearNote(const QVariantMap& message);

    SessionCarrier m_carrier;
    LiveSource m_source;
    QTimer m_patience;
    QTimer m_again;
    QTimer m_limit;                 // runs while no connection comes about
    QTimer m_ticks;
    QElapsedTimer m_since;          // what goes on now has begun
    int m_ticked = 0;
    QString m_why;                  // the last try did not work
    bool m_found = false;           // the meeting server has answered this try
    bool m_wasInside = false;       // a scene was shown since the code was entered
    int m_entry = 0;                // what was put off in an older one is not done
    int m_wait = 0;                 // before the last try
    std::optional<SessionCode::Agreement> m_agreement;  // while it is on its way
    QString m_ends;
    Phase m_phase = Entering;
    QString m_code;
    int m_number = 0;
    QVariantList m_rooms;
    QSet<QString> m_tried;          // rooms this code does not open
    QString m_knocking;             // the room it is tried at now
    QString m_door;
    QByteArray m_key;
    QString m_hostNode;
    QString m_route;
    QString m_host;
    QString m_what;
    QString m_notice;
    QByteArray m_word;
    QString m_id;                   // under which the host knows this guest,
    QString m_token;                // and what only that host can make for it
    bool m_other = false;           // another host than the one agreed to
    bool m_agreed = false;
    bool m_canAsk = false;
    bool m_known = false;           // the host has proven the code
    bool m_away = false;
    bool m_notesReady = false;      // all of them have come
    QVariantList m_coming;          // those of a list that is on its way
    int m_try = 0;                  // a key made for an older try is not used
};
