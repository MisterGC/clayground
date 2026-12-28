// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QString>

// The key somebody holds to talk to the agent (#761). It never reaches the
// sandbox. Held together with another key or a mouse button it means something
// else, a letter such as @ or a drag without the grid, and that goes to the
// sandbox as ever.
//
// Made only with --agent. Without it nothing looks at the keys.
class TalkKey : public QObject
{
    Q_OBJECT

public:
    // The one place that says which key it is
    static constexpr Qt::Key kKey = Qt::Key_Alt;
    static constexpr Qt::KeyboardModifier kModifier = Qt::AltModifier;
    static QString name();

    explicit TalkKey(QObject* parent = nullptr);

    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void pressed();
    void released();
    // It was not for the agent, or nobody will hear when it is let go
    void broken();

private:
    void breakOff();

    bool m_down = false;        // taken from the sandbox
    bool m_alone = false;
};
