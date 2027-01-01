// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <agentshare.h>

#include <QPointF>
#include <QPointer>
#include <QStringList>
#include <QWidget>
#include <memory>
#include <optional>

class QActionGroup;
class QLabel;
class QMenu;
class QMouseEvent;
class QPushButton;
class QScrollArea;

// The line under the scene for a talk with the agent (#761): what goes on and the
// way to stop, and below it what can be chosen: the language, and what the agent
// may do. Its height is always the same, so the scene keeps its size.
class AgentBar : public QWidget
{
    Q_OBJECT

public:
    enum Look { Plain, Recording, Trouble };

    explicit AgentBar(QWidget* parent = nullptr);
    void say(const QString& text, Look look);
    void showMayChange(bool may);
    // Not there with a service that cannot search (#768)
    void showMaySearch(bool offered, bool may);
    // Nor this with one that asks for no pictures (#798)
    void showMayPicture(bool offered, bool may);
    // These and "as spoken"; `chosen` is the code of one, or empty
    void offerLanguages(const QStringList& languages, const QString& chosen);
    // The button that ends the answer, or takes its text away; none for ""
    void offer(const QString& button);
    // In a session (#762): which of these is the headset of whoever sits here.
    // Nothing for none.
    void offerHeadsets(const QList<AgentShare::Headset>& headsets);
    // The answer is heard in that headset, and here as well when they want it
    void offerSoundHere(bool offered);
    bool soundHere() const;

signals:
    void mayChangeAsked(bool may);
    void maySearchAsked(bool may);
    void mayPictureAsked(bool may);
    // Before the list of them is seen
    void languagesOpened();
    void languagePicked(const QString& language);
    void pressed();
    void headsetPicked(const QString& node);
    void soundHereAsked(bool here);

private:
    void put();
    void resizeEvent(QResizeEvent* event) override;

    QLabel* m_line;
    QPushButton* m_may;
    QPushButton* m_search;
    QPushButton* m_picture;
    QPushButton* m_language;
    QMenu* m_languages;
    QActionGroup* m_oneLanguage;
    QStringList m_offeredLanguages;
    QString m_chosen;
    QPushButton* m_button;
    QPushButton* m_headset;
    QMenu* m_headsets;
    QList<AgentShare::Headset> m_offered;
    QPushButton* m_here;
    QString m_text;
    int m_look = -1;
};

// What was understood and what is answered, over the lower edge of the scene.
// The scene gets the mouse through it, unless there is more than fits and it
// has to be scrolled. Only a click on it is its own and closes it (#811).
class AgentCard : public QWidget
{
    Q_OBJECT

public:
    explicit AgentCard(QWidget* over);
    ~AgentCard() override;
    void show(const QString& question, const QString& answer, const QString& notice);
    // Over the head of the character (#763), a place in the scene's widget;
    // nothing for the lower edge
    void standOver(const std::optional<QPointF>& head);

signals:
    void closed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void put();
    void stand();
    bool takeClick(QWidget* on, QMouseEvent* event);
    bool isUnderMouse(const QWidget* on, const QPointF& place) const;

    // Held back until it is a click or a drag
    std::unique_ptr<QMouseEvent> m_press;
    QPointer<QWidget> m_pressOn;
    bool m_givesBack = false;
    // The rest of a double click is no click on what was behind the text
    enum DoubleClick { Nothing, Closed, SecondPress };
    DoubleClick m_doubleClick = Nothing;

    std::optional<QPointF> m_head;
    QScrollArea* m_scroll;
    QWidget* m_page;
    QLabel* m_question;
    QLabel* m_answer;
    QLabel* m_notice;
};
