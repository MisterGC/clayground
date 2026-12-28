// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class QScrollArea;

// The line under the scene for a talk with the agent (#761): what goes on, the
// switch for changing files, and the way to stop. Always one line high, so the
// scene keeps its size.
class AgentBar : public QWidget
{
    Q_OBJECT

public:
    enum Look { Plain, Recording, Trouble };

    explicit AgentBar(QWidget* parent = nullptr);
    void say(const QString& text, Look look);
    void showMayChange(bool may);
    // The button that ends the answer, or takes its text away; none for ""
    void offer(const QString& button);

signals:
    void mayChangeAsked(bool may);
    void pressed();

private:
    void put();
    void resizeEvent(QResizeEvent* event) override;

    QLabel* m_line;
    QPushButton* m_may;
    QPushButton* m_button;
    QString m_text;
    int m_look = -1;
};

// What was understood and what is answered, over the lower edge of the scene.
// The scene gets the mouse through it, unless there is more than fits and it
// has to be scrolled.
class AgentCard : public QWidget
{
    Q_OBJECT

public:
    explicit AgentCard(QWidget* over);
    void show(const QString& question, const QString& answer, const QString& notice);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void put();

    QScrollArea* m_scroll;
    QWidget* m_page;
    QLabel* m_question;
    QLabel* m_answer;
    QLabel* m_notice;
};
