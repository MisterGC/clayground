// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "viewplace.h"

#include <QElapsedTimer>
#include <QLockFile>
#include <QObject>
#include <QPointer>
#include <QQuickWidget>
#include <QString>
#include <QTemporaryDir>
#include <memory>

class AgentCard;
class AgentListener;
class AgentPresence;
class ClayLiveLoader;
class GuestSession;
class HostSession;
class HotReloadContainer;
class NoteCard;
class QMouseEvent;
class QQmlEngine;
class QWidget;
class Session;
class SessionPage;
class SessionBar;
class TalkKey;
class XrMode;

// --share and --join (#743): the sandbox of this loader is shown to others, or
// this loader shows somebody else's.
//
// A guest's sandbox is a folder this class writes: each version that has come
// over whole is put into it and loaded like a save in an editor, so all that a
// reload keeps and does for one's own sandbox it does for this one.
//
// Made only with one of the two switches. Without them no code of a session
// runs, and nothing listens or is announced.
class SessionMode : public QObject
{
    Q_OBJECT

public:
    enum Side { Host, Guest };

    // The page goes over `container`, the line into the layout of `window`.
    // `xr` is null without --xr.
    SessionMode(Side side, ClayLiveLoader* loader, HotReloadContainer* container, XrMode* xr,
                QWidget* window, QObject* parent = nullptr);
    ~SessionMode() override;

    Session* session() const;
    HostSession* host() const { return m_host.get(); }
    GuestSession* guest() const { return m_guest.get(); }
    // A guest's, who hears the host's agent (#762)
    AgentListener* agent() const { return m_agent.get(); }

    // Where the mouse is over the sandbox. Only looked on: the sandbox gets
    // every event as without a session. But a click that is for a note while
    // this person takes some presses nothing in the sandbox.
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    // The files of the sandbox are another version now: load it again
    void reloadNeeded();

private:
    QQmlEngine* engine();
    void enterScene();
    void leaveScene();
    void onLoaded();
    void onLoadFailed(const QStringList& errors);
    void takeVersion(const QString& folder, const QString& entry);
    void showVersion();
    void tell();
    void unload();
    void watchMouse(bool on);
    bool canPoint() const;
    bool canNote() const;
    bool takeForNote(QMouseEvent* event);
    void giveBack();
    void listenToAgent();

    ClayLiveLoader* m_loader = nullptr;
    HotReloadContainer* m_container = nullptr;
    XrMode* m_xr = nullptr;
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<QLockFile> m_lock;      // says that the folder is in use
    // Before the sessions: what they make in it goes first
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<HostSession> m_host;
    std::unique_ptr<GuestSession> m_guest;
    std::unique_ptr<AgentListener> m_agent;
    std::unique_ptr<TalkKey> m_key;         // only while there is an agent
    QElapsedTimer m_keyHeld;
    AgentCard* m_words = nullptr;
    AgentPresence* m_presence = nullptr;
    SessionPage* m_page = nullptr;
    SessionBar* m_bar = nullptr;
    NoteCard* m_card = nullptr;
    std::unique_ptr<QMouseEvent> m_press;   // held back until it is known whose it is
    bool m_givesBack = false;
    enum { Nothing, Opened, SecondPress } m_doubleClick = Nothing;  // of the click that opened a page
    ViewPlace m_place;
    QPointer<QQuickWidget> m_watched;
    QString m_version;          // the folder last copied from
    QString m_entry;
    bool m_waits = false;       // a version came while one was being loaded
};
