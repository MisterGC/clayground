// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentview.h"

#include <languagechoice.h>

#include <QActionGroup>
#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QVBoxLayout>

namespace {
QLabel* plainLabel(const char* name, QWidget* parent)
{
    auto* label = new QLabel(parent);
    label->setObjectName(QLatin1String(name));
    // What a model wrote is no markup
    label->setTextFormat(Qt::PlainText);
    return label;
}
constexpr int kMargin = 12;
constexpr int kWidest = 640;
constexpr int kWidestOver = 420;    // the character's head
constexpr int kBeside = 60;
} // namespace

AgentBar::AgentBar(QWidget* parent)
    : QWidget(parent)
    , m_line(plainLabel("agentLine", this))
    , m_may(new QPushButton(QStringLiteral("May change files"), this))
    , m_search(new QPushButton(QStringLiteral("May search the web"), this))
    , m_picture(new QPushButton(QStringLiteral("May take pictures"), this))
    , m_language(new QPushButton(this))
    , m_languages(new QMenu(m_language))
    , m_oneLanguage(new QActionGroup(this))
    , m_button(new QPushButton(this))
    , m_headset(new QPushButton(this))
    , m_headsets(new QMenu(m_headset))
    , m_here(new QPushButton(QStringLiteral("Sound here"), this))
{
    setObjectName("agentBar");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet("#agentBar { background-color: #16213e; }"
                  "#agentBar[look=\"1\"] { background-color: #b01818; }"
                  "#agentBar[look=\"2\"] { background-color: #5a4210; }"
                  "QLabel { color: #eaeaea; font-size: 13px; background: transparent; }"
                  "QPushButton { color: white; background-color: #2a3f6f; padding: 4px 12px;"
                  " border: 1px solid #53617e; border-radius: 4px; }"
                  "#agentSoundHere:checked { background-color: #3d7bd9; }"
                  "#agentMayChange:checked, #agentMaySearch:checked, #agentMayPicture:checked { background-color: #ffb020; color: #101420; }");
    // A long line does not make the window wider
    m_line->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_may->setObjectName("agentMayChange");
    m_may->setCheckable(true);
    m_search->setObjectName("agentMaySearch");
    m_search->setCheckable(true);
    m_search->setFocusPolicy(Qt::NoFocus);
    m_search->hide();
    m_picture->setObjectName("agentMayPicture");
    m_picture->setCheckable(true);
    m_picture->setFocusPolicy(Qt::NoFocus);
    m_picture->setToolTip(QStringLiteral("Of the scene. They go to the agent's service, and from there to its model"));
    m_picture->hide();
    m_language->setObjectName("agentLanguage");
    m_language->setFocusPolicy(Qt::NoFocus);
    m_language->setMenu(m_languages);
    m_button->setObjectName("agentStop");
    // The keyboard belongs to the sandbox
    m_may->setFocusPolicy(Qt::NoFocus);
    m_button->setFocusPolicy(Qt::NoFocus);
    m_headset->setObjectName("agentHeadset");
    m_headset->setFocusPolicy(Qt::NoFocus);
    m_headset->setMenu(m_headsets);
    m_headset->hide();
    m_here->setObjectName("agentSoundHere");
    m_here->setFocusPolicy(Qt::NoFocus);
    m_here->setCheckable(true);
    m_here->hide();
    auto* rows = new QVBoxLayout(this);
    rows->setContentsMargins(10, 6, 10, 6);
    rows->setSpacing(4);
    auto* row = new QHBoxLayout;
    row->addWidget(m_line, 1);
    row->addWidget(m_button);
    rows->addLayout(row);
    row = new QHBoxLayout;
    row->addWidget(m_language);
    row->addWidget(m_headset);
    row->addWidget(m_here);
    row->addStretch(1);
    row->addWidget(m_picture);
    row->addWidget(m_search);
    row->addWidget(m_may);
    rows->addLayout(row);
    // The place stays when it is not needed: a line that jumps is not read
    auto keep = m_button->sizePolicy();
    keep.setRetainSizeWhenHidden(true);
    m_button->setSizePolicy(keep);
    m_button->setText(QStringLiteral("Hide text"));
    m_button->setFixedWidth(m_button->sizeHint().width());
    m_button->hide();
    connect(m_may, &QPushButton::toggled, this, &AgentBar::mayChangeAsked);
    connect(m_search, &QPushButton::toggled, this, &AgentBar::maySearchAsked);
    connect(m_picture, &QPushButton::toggled, this, &AgentBar::mayPictureAsked);
    connect(m_languages, &QMenu::aboutToShow, this, &AgentBar::languagesOpened);
    connect(m_button, &QPushButton::clicked, this, &AgentBar::pressed);
    connect(m_here, &QPushButton::toggled, this, &AgentBar::soundHereAsked);
}

void AgentBar::offerHeadsets(const QList<AgentShare::Headset>& headsets)
{
    // It may be open, and an answer comes in many small pieces
    if (headsets == m_offered)
        return;
    m_offered = headsets;
    // Names come from other devices, and "&" would be a key to press
    const auto plain = [](QString name) { return name.replace(u'&', QStringLiteral("&&")); };
    QString mine;
    m_headsets->clear();
    const auto add = [this](const QString& text, const QString& node, bool checked) {
        auto* action = m_headsets->addAction(text);
        action->setCheckable(true);
        action->setChecked(checked);
        // Later: it makes this list anew, and with it this action
        connect(action, &QAction::triggered, this, [this, node] { emit headsetPicked(node); }, Qt::QueuedConnection);
    };
    for (const auto& one : headsets) {
        add(plain(one.name), one.node, one.mine);
        if (one.mine)
            mine = plain(one.name);
    }
    add(QStringLiteral("None of them"), {}, mine.isEmpty());
    m_headset->setText(mine.isEmpty() ? QStringLiteral("Which headset is mine?")
                                      : QStringLiteral("My headset: %1").arg(mine));
    m_headset->setVisible(!headsets.isEmpty());
}

void AgentBar::offerSoundHere(bool offered)
{
    if (!offered)
        m_here->setChecked(false);
    m_here->setVisible(offered);
}

bool AgentBar::soundHere() const
{
    return m_here->isChecked();
}

void AgentBar::say(const QString& text, Look look)
{
    m_text = text;
    put();
    if (look == m_look)
        return;
    m_look = look;
    setProperty("look", int(look));
    style()->unpolish(this);
    style()->polish(this);
}

void AgentBar::put()
{
    const QString shown = m_line->fontMetrics().elidedText(m_text, Qt::ElideRight, m_line->width());
    m_line->setText(shown);
    m_line->setToolTip(shown == m_text ? QString() : m_text);
}

void AgentBar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    // The line has its new width only now
    layout()->activate();
    put();
}

void AgentBar::showMayChange(bool may)
{
    m_may->setChecked(may);
}

void AgentBar::showMaySearch(bool offered, bool may)
{
    m_search->setChecked(may);
    m_search->setVisible(offered);
}

void AgentBar::showMayPicture(bool offered, bool may)
{
    m_picture->setChecked(may);
    m_picture->setVisible(offered);
}

void AgentBar::offerLanguages(const QStringList& languages, const QString& chosen)
{
    if (languages == m_offeredLanguages && chosen == m_chosen && !m_languages->isEmpty())
        return;
    m_offeredLanguages = languages;
    m_chosen = chosen;
    m_languages->clear();
    const auto add = [this](const QString& text, const QString& language) {
        auto* action = m_languages->addAction(text);
        action->setCheckable(true);
        action->setChecked(language == m_chosen);
        m_oneLanguage->addAction(action);
        // Later, as with the headsets above
        connect(action, &QAction::triggered, this, [this, language] { emit languagePicked(language); }, Qt::QueuedConnection);
    };
    for (const QString& one : languages)
        add(LanguageChoice::nameOf(one), one);
    // One that the scene has and nobody has a voice for
    if (!chosen.isEmpty() && !languages.contains(chosen))
        add(LanguageChoice::nameOf(chosen), chosen);
    add(QStringLiteral("As spoken"), {});
    m_language->setText(chosen.isEmpty() ? QStringLiteral("Language: as spoken")
                                         : QStringLiteral("Language: %1").arg(LanguageChoice::nameOf(chosen)));
}

void AgentBar::offer(const QString& button)
{
    if (!button.isEmpty())
        m_button->setText(button);
    m_button->setVisible(!button.isEmpty());
}

AgentCard::AgentCard(QWidget* over)
    : QWidget(over)
    , m_scroll(new QScrollArea(this))
    , m_page(new QWidget)
    , m_question(plainLabel("agentQuestion", m_page))
    , m_answer(plainLabel("agentAnswer", m_page))
    , m_notice(plainLabel("agentNotice", m_page))
{
    setObjectName("agentCard");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet("#agentCard { background-color: rgba(16, 20, 32, 225); border: 1px solid #53617e;"
                  " border-radius: 8px; }"
                  "QScrollArea, #agentPage { background: transparent; border: none; }"
                  "QLabel { color: white; font-size: 15px; background: transparent; }"
                  "#agentQuestion { color: #aebbd3; }"
                  "#agentNotice { color: #ffcc80; font-size: 13px; }");
    auto* column = new QVBoxLayout(m_page);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(6);
    for (auto* label : {m_question, m_answer, m_notice}) {
        label->setWordWrap(true);
        column->addWidget(label);
    }
    m_page->setObjectName("agentPage");
    m_scroll->setWidget(m_page);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* all = new QVBoxLayout(this);
    all->setContentsMargins(kMargin, 10, kMargin, 10);
    all->addWidget(m_scroll);
    over->installEventFilter(this);
    // The mouse is told to whatever is under the text, and that is another one
    // after each load
    qApp->installEventFilter(this);
    hide();
}

AgentCard::~AgentCard() = default;

void AgentCard::show(const QString& question, const QString& answer, const QString& notice)
{
    const auto fill = [](QLabel* label, const QString& text) {
        label->setText(text);
        label->setVisible(!text.isEmpty());
    };
    fill(m_question, question);
    fill(m_answer, answer.trimmed());
    fill(m_notice, notice);
    if (question.isEmpty() && answer.isEmpty() && notice.isEmpty()) {
        hide();
        return;
    }
    put();
    if (!isVisible()) {
        QWidget::show();
        raise();
    }
    // What is written now is at the end
    m_scroll->verticalScrollBar()->setValue(m_scroll->verticalScrollBar()->maximum());
}

void AgentCard::put()
{
    const QWidget* scene = parentWidget();
    const int width = qMin(m_head ? kWidestOver : kWidest, scene->width() - 2 * kMargin);
    const int inner = width - 2 * kMargin;
    int height = 0;
    for (auto* label : {m_question, m_answer, m_notice}) {
        if (label->isHidden())
            continue;
        // Before it was shown once it has another font than the one it gets
        label->ensurePolished();
        height += label->heightForWidth(inner) + (height ? m_page->layout()->spacing() : 0);
    }
    const int most = scene->height() * 45 / 100;
    const int needed = height + 20 + 2;
    const bool scrolls = needed > most;
    setAttribute(Qt::WA_TransparentForMouseEvents, !scrolls);
    m_scroll->setVerticalScrollBarPolicy(scrolls ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
    const int tall = qMin(needed, most);
    resize(width, tall);
    stand();
    layout()->activate();
    m_page->layout()->activate();
}

void AgentCard::standOver(const std::optional<QPointF>& head)
{
    if (m_head == head)
        return;
    const bool other = m_head.has_value() != head.has_value();
    m_head = head;
    if (!isVisible())
        return;
    if (other)
        put();
    else
        stand();
}

void AgentCard::stand()
{
    const QWidget* scene = parentWidget();
    const int right = scene->width() - width() - kMargin, low = scene->height() - height() - kMargin;
    if (!m_head) {
        move((scene->width() - width()) / 2, low);
        return;
    }
    QPoint at(qRound(m_head->x()) - width() / 2, qRound(m_head->y()) - height());
    if (at.y() < kMargin) {
        // No room above: beside its head, on the side that has more
        at.setX(qRound(m_head->x()) + (m_head->x() < scene->width() / 2.0 ? kBeside : -kBeside - width()));
        at.setY(qRound(m_head->y()));
    }
    move(qBound(kMargin, at.x(), qMax(kMargin, right)), qBound(kMargin, at.y(), qMax(kMargin, low)));
}

bool AgentCard::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == parent() && event->type() == QEvent::Resize && isVisible())
        put();
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease:
        if (auto* on = m_givesBack ? nullptr : qobject_cast<QWidget*>(watched))
            return takeClick(on, static_cast<QMouseEvent*>(event));
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

// Whether the text is what somebody sees there: it lets the mouse through, so
// the scene under it is told, and it can be under something else itself
bool AgentCard::isUnderMouse(const QWidget* on, const QPointF& place) const
{
    if (!isVisible() || !rect().contains(mapFromGlobal(place).toPoint()))
        return false;
    if (on == this || isAncestorOf(on))
        return !qobject_cast<const QScrollBar*>(on);
    const QWidget* beside = on;
    while (beside && beside->parentWidget() != parentWidget())
        beside = beside->parentWidget();
    const auto& all = parentWidget()->children();
    return beside && all.indexOf(beside) < all.indexOf(this);
}

// Let go where it was pressed it is a click, and the scene hears nothing of it.
// Anything else is the scene's, with the press before it.
bool AgentCard::takeClick(QWidget* on, QMouseEvent* event)
{
    const auto type = event->type();
    if (type == QEvent::MouseButtonPress)
        m_doubleClick = Nothing;
    else if (type == QEvent::MouseButtonDblClick && m_doubleClick == Closed)
        m_doubleClick = SecondPress;
    if (m_doubleClick == SecondPress) {
        if (type == QEvent::MouseButtonRelease)
            m_doubleClick = Nothing;
        return true;
    }
    if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick) {
        m_press.reset();
        if (event->button() != Qt::LeftButton || event->buttons() != Qt::LeftButton
            || !isUnderMouse(on, event->globalPosition()))
            return false;
        m_press.reset(event->clone());
        m_pressOn = on;
        return true;
    }
    if (!m_press || on != m_pressOn)
        return false;
    if (type == QEvent::MouseButtonRelease && event->button() == Qt::LeftButton) {
        m_press.reset();
        m_doubleClick = Closed;
        emit closed();
        return true;
    }
    if (type == QEvent::MouseMove && (event->globalPosition() - m_press->globalPosition()).manhattanLength()
                                         < QApplication::startDragDistance())
        return true;
    const auto press = std::move(m_press);
    // On the text itself a drag is nothing
    if (on == this || isAncestorOf(on))
        return true;
    m_givesBack = true;
    QCoreApplication::sendEvent(on, press.get());
    m_givesBack = false;
    return false;
}
