// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QWidget>

class GuestSession;
class QLabel;
class QLineEdit;
class QPushButton;

// What somebody who joins a session sees while there is no scene (#743): the
// field for the code, the question whether to let the scene in, and what goes
// on in between. It covers the widget it is made in.
class SessionPage : public QWidget
{
    Q_OBJECT

public:
    explicit SessionPage(QWidget* over);

    void show(const GuestSession& guest);

signals:
    void entered(const QString& code);
    void agreed();
    void left();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QLabel* m_title;
    QLabel* m_text;
    QLineEdit* m_code;
    QLabel* m_notice;
    QPushButton* m_yes;
    QPushButton* m_no;
    bool m_asks = false;
};

// The line under the scene: whose session it is, and the way out.
class SessionBar : public QWidget
{
    Q_OBJECT

public:
    explicit SessionBar(const QString& leave, QWidget* parent = nullptr);
    void say(const QString& text);
    // The button that switches the pointer, for whoever can point (#746)
    void offerPointer(bool offered);
    void showPointer(bool on);
    // And the one for the notes (#747)
    void offerNotes(bool offered);
    void showNotes(bool on);
    // Nothing is left to end
    void end();

signals:
    void left();
    void pointerAsked(bool on);
    void notesAsked(bool on);

private:
    QPushButton* makeSwitch(const char* name, const QString& text, const char* keys);

    QLabel* m_line;
    QPushButton* m_pointer;
    QPushButton* m_notes;
    QPushButton* m_leave;
};
