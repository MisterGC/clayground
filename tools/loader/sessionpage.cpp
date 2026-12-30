// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "sessionpage.h"

#include <session.h>

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>

namespace {
QLabel* plainLabel(const char* name, QWidget* parent)
{
    auto* label = new QLabel(parent);
    label->setObjectName(QLatin1String(name));
    // Names in it come from somebody else's computer
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}
} // namespace

SessionPage::SessionPage(QWidget* over)
    : QWidget(over)
    , m_title(plainLabel("sessionTitle", this))
    , m_text(plainLabel("sessionText", this))
    , m_code(new QLineEdit(this))
    , m_notice(plainLabel("sessionNotice", this))
    , m_yes(new QPushButton(this))
    , m_no(new QPushButton(this))
{
    setObjectName("sessionPage");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet("#sessionPage { background-color: #16213e; }"
                  "QLabel { color: #eaeaea; font-size: 15px; background: transparent; }"
                  "#sessionBox { background: transparent; }"
                  "#sessionTitle { font-size: 22px; font-weight: bold; }"
                  "#sessionNotice { color: #ffcc80; }"
                  "QLineEdit { font-size: 22px; padding: 6px; color: #101420; background: white; }"
                  "QPushButton { font-size: 15px; padding: 8px 22px; color: white;"
                  " background-color: #2a3f6f; border: 1px solid #53617e; border-radius: 6px; }"
                  "QPushButton:focus { border-color: white; }");
    m_code->setObjectName("sessionCode");
    m_code->setMaxLength(40);
    m_code->setPlaceholderText(QStringLiteral("123 456 789 012"));
    m_yes->setObjectName("sessionYes");
    m_no->setObjectName("sessionNo");
    // Return never presses one of them: nobody agrees by typing on
    m_yes->setAutoDefault(false);
    m_no->setAutoDefault(false);

    auto* column = new QVBoxLayout;
    column->addWidget(m_title);
    column->addWidget(m_text);
    column->addWidget(m_code);
    column->addWidget(m_notice);
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(m_yes);
    buttons->addWidget(m_no);
    buttons->addStretch();
    column->addLayout(buttons);
    column->setSpacing(18);
    auto* box = new QWidget(this);
    box->setObjectName("sessionBox");
    box->setLayout(column);
    box->setMaximumWidth(620);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    row->addWidget(box, 8);
    row->addStretch(1);
    auto* all = new QVBoxLayout(this);
    all->addStretch(1);
    all->addLayout(row);
    all->addStretch(1);

    connect(m_code, &QLineEdit::returnPressed, this, [this] { emit entered(m_code->text()); });
    connect(m_yes, &QPushButton::clicked, this, [this] {
        if (m_asks)
            emit agreed();
        else
            emit entered(m_code->text());
    });
    connect(m_no, &QPushButton::clicked, this, &SessionPage::left);

    over->installEventFilter(this);
    setGeometry(over->rect());
}

bool SessionPage::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Resize && watched == parent())
        setGeometry(parentWidget()->rect());
    return QWidget::eventFilter(watched, event);
}

void SessionPage::show(const GuestSession& guest)
{
    const auto phase = guest.phase();
    const bool entering = phase == GuestSession::Entering;
    const bool asked = m_asks;
    m_asks = phase == GuestSession::Asking;
    m_title->setText(entering ? QStringLiteral("Join a session")
                     : m_asks ? QStringLiteral("Join %1?").arg(guest.hostName())
                     : phase == GuestSession::Searching ? QStringLiteral("Looking for the session")
                                                        : QStringLiteral("Fetching the scene"));
    m_text->setText(entering ? QStringLiteral("Whoever has the scene starts the Dojo with --share and reads "
                                              "you the code it shows. With twelve digits both of you have to be on "
                                              "the same Wi-Fi, eighteen go over the internet.")
                    : m_asks ? guest.question()
                             : QStringLiteral("A moment ..."));
    m_code->setVisible(entering);
    m_notice->setText(guest.notice());
    m_notice->setVisible(!guest.notice().isEmpty());
    m_yes->setVisible(entering || m_asks);
    m_yes->setText(m_asks ? QStringLiteral("Join and run it here") : QStringLiteral("Find it"));
    m_no->setVisible(!entering);
    m_no->setText(m_asks ? QStringLiteral("No") : QStringLiteral("Cancel"));
    if (m_asks && !asked)
        setFocus();         // on neither answer
    if (entering && !m_code->hasFocus())
        m_code->setFocus();
    QWidget::show();
    raise();
}

SessionBar::SessionBar(const QString& leave, QWidget* parent)
    : QWidget(parent)
    , m_line(plainLabel("sessionLine", this))
    , m_pointer(makeSwitch("sessionPointer", QStringLiteral("Pointer"), "Ctrl+P"))
    , m_notes(makeSwitch("sessionNotes", QStringLiteral("Notes"), "Ctrl+N"))
    , m_leave(new QPushButton(leave, this))
{
    setObjectName("sessionBar");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet("#sessionBar { background-color: #16213e; }"
                  "QLabel { color: #eaeaea; font-size: 13px; background: transparent; }"
                  "QPushButton { color: white; background-color: #2a3f6f; padding: 4px 12px;"
                  " border: 1px solid #53617e; border-radius: 4px; }"
                  "QPushButton:checked { background-color: #ff3020; border-color: white; }"
                  "#sessionNotes:checked { background-color: #ffb020; color: #101420; }");
    m_line->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_leave->setObjectName("sessionLeave");
    // The keyboard belongs to the sandbox
    m_leave->setFocusPolicy(Qt::NoFocus);
    m_line->setFocusPolicy(Qt::NoFocus);
    connect(m_pointer, &QPushButton::toggled, this, &SessionBar::pointerAsked);
    connect(m_notes, &QPushButton::toggled, this, &SessionBar::notesAsked);
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(10, 6, 10, 6);
    row->addWidget(m_line, 1);
    row->addWidget(m_notes, 0, Qt::AlignTop);
    row->addWidget(m_pointer, 0, Qt::AlignTop);
    row->addWidget(m_leave, 0, Qt::AlignTop);
    connect(m_leave, &QPushButton::clicked, this, &SessionBar::left);
}

QPushButton* SessionBar::makeSwitch(const char* name, const QString& text, const char* keys)
{
    const QKeySequence sequence(QLatin1String{keys});
    auto* made = new QPushButton(QStringLiteral("%1 (%2)").arg(text, sequence.toString(QKeySequence::NativeText)), this);
    made->setObjectName(QLatin1String(name));
    made->setFocusPolicy(Qt::NoFocus);
    made->setCheckable(true);
    made->hide();
    // On the window and not the button, whose own would be taken off with its
    // text
    connect(new QShortcut(sequence, this), &QShortcut::activated, made, [made] {
        if (made->isVisible())
            made->toggle();
    });
    return made;
}

void SessionBar::say(const QString& text)
{
    m_line->setText(text);
}

void SessionBar::offerPointer(bool offered)
{
    m_pointer->setVisible(offered);
}

void SessionBar::showPointer(bool on)
{
    m_pointer->setChecked(on);
}

void SessionBar::offerNotes(bool offered)
{
    m_notes->setVisible(offered);
}

void SessionBar::showNotes(bool on)
{
    m_notes->setChecked(on);
}

void SessionBar::end()
{
    m_pointer->hide();
    m_notes->hide();
    m_leave->hide();
}
