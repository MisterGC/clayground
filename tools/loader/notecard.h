// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QPointer>
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class Session;

// The page of a note for somebody at a window in a session (#747), as
// Clayground.Xr's NotePanel.qml is for somebody in a headset: over the scene,
// with a real text field instead of a keyboard to point at. What is written and
// what became of it is said by the notes of the session's room, a SceneNotes.
class NoteCard : public QWidget
{
    Q_OBJECT

public:
    NoteCard(Session* session, QWidget* over);

    // Beside the place the note is at, which stays to be seen
    void keepClearOf(const QPoint& place) { m_place = place; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QPushButton* button(const char* name, const QString& text);
    void refresh();
    void open();
    void put();
    void typed();
    void finish();
    void decided();
    void close();
    void ask(bool all);
    QObject* notes() const;

    Session* m_session;
    QLabel* m_title;
    QLabel* m_about;
    QPlainTextEdit* m_text;
    QWidget* m_phrases;
    QLabel* m_question;
    QPushButton* m_keep;
    QPushButton* m_cancel;
    QPushButton* m_remove;
    QPushButton* m_askAll;
    QPushButton* m_removeAll;
    QPushButton* m_keepAll;
    QLabel* m_state;
    QPointer<QWidget> m_before;     // had the keyboard
    QPoint m_place;
    bool m_open = false;
    bool m_asksAll = false;
    bool m_ends = false;            // decided, and waits for the answer
    bool m_tells = false;           // done and not stored: nothing but to close
};
