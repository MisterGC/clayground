// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <agentshare.h>

#include <QPointF>
#include <QStringList>
#include <QWidget>
#include <optional>

class QActionGroup;
class QLabel;
class QMenu;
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
// has to be scrolled.
class AgentCard : public QWidget
{
    Q_OBJECT

public:
    explicit AgentCard(QWidget* over);
    void show(const QString& question, const QString& answer, const QString& notice);
    // Over the head of the character (#763), a place in the scene's widget;
    // nothing for the lower edge
    void standOver(const std::optional<QPointF>& head);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void put();
    void stand();

    std::optional<QPointF> m_head;
    QScrollArea* m_scroll;
    QWidget* m_page;
    QLabel* m_question;
    QLabel* m_answer;
    QLabel* m_notice;
};
