// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

// The language a scene says it has (#768), by a property of its root:
//
//   property string agentLanguage: texts.german ? "de" : "en"
//
// With a function switchAgentLanguage() beside it, it is switched from a headset
// (#771), see tools/xr-live. It counts for a talk with the agent and for nothing else, and a scene
// without it says nothing.
class SceneLanguage : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    // The scene that is shown now; none leaves everything as it is
    void of(QObject* root);

signals:
    // Of each scene once, and whenever it is `switched`; empty when it says nothing
    void said(const QString& language, bool switched);

private slots:
    void changed();

private:
    QPointer<QObject> m_root;
};
