// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <session.h>

#include <QObject>
#include <QString>

class LiveScene;
class QQmlEngine;

// Somebody in a headset joins the session of a dojo on the same Wi-Fi (#743):
// what the app does when nobody started it over the cable. The stage's board
// asks for the code and whether the other one's program may run here; the
// scene is loaded and exchanged as one that comes over the cable.
//
// Until a code was entered nothing listens, searches or is announced.
class Joining : public QObject
{
    Q_OBJECT

public:
    // The engine is the one the stage was made in. The files are kept below
    // the folder, which is emptied first.
    Joining(QObject* stage, QQmlEngine* engine, LiveScene* scene, const QString& folder,
            QObject* parent = nullptr);
    ~Joining() override;

    GuestSession& guest() { return m_guest; }

private slots:
    void enter(const QString& code);
    void leave();
    void tell();

private:
    QObject* m_stage = nullptr;
    QQmlEngine* m_engine = nullptr;
    LiveScene* m_scene = nullptr;
    GuestSession m_guest;
    QString m_shown;
};
