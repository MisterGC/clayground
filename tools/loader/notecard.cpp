// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "notecard.h"

#include <notetalk.h>
#include <session.h>

#include <QEvent>
#include <QHBoxLayout>
#include <QJSValue>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
constexpr int kWidth = 420;

QLabel* plainLabel(const char* name, QWidget* parent)
{
    auto* label = new QLabel(parent);
    label->setObjectName(QLatin1String(name));
    // Names and texts come from somebody else's computer
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QString call(QObject* notes, const char* function, const QVariant& with)
{
    QVariant out;
    QMetaObject::invokeMethod(notes, function, Q_RETURN_ARG(QVariant, out), Q_ARG(QVariant, with));
    return out.toString();
}
} // namespace

NoteCard::NoteCard(Session* session, QWidget* over)
    : QWidget(over)
    , m_session(session)
    , m_title(plainLabel("noteTitle", this))
    , m_about(plainLabel("noteAbout", this))
    , m_text(new QPlainTextEdit(this))
    , m_phrases(new QWidget(this))
    , m_question(plainLabel("noteQuestion", this))
    , m_keep(button("noteKeep", {}))
    , m_cancel(button("noteCancel", QStringLiteral("Cancel")))
    , m_remove(button("noteRemove", QStringLiteral("Delete this note")))
    , m_askAll(button("noteAskAll", QStringLiteral("Delete all ...")))
    , m_removeAll(button("noteRemoveAll", {}))
    , m_keepAll(button("noteKeepAll", QStringLiteral("Keep them")))
    , m_state(plainLabel("noteState", this))
{
    setObjectName("noteCard");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet("#noteCard { background-color: #1c2333; border: 1px solid #53617e; border-radius: 8px; }"
                  "#notePhrases { background: transparent; }"
                  "QLabel { color: #dfe6f3; font-size: 13px; background: transparent; }"
                  "#noteTitle { font-size: 17px; font-weight: bold; }"
                  "#noteAbout { color: #aebbd3; }"
                  "#noteQuestion { font-size: 15px; font-weight: bold; }"
                  "QPlainTextEdit { font-size: 15px; color: white; background: #0f1420; border: 1px solid #53617e; }"
                  "QPushButton { color: white; background-color: #2a3449; padding: 5px 10px; font-size: 13px;"
                  " border: 1px solid #53617e; border-radius: 4px; }"
                  "QPushButton:disabled { color: #6b7894; }"
                  "QPushButton:focus { border-color: white; }"
                  "#noteKeep { background-color: #3d7bd9; }"
                  "#noteRemoveAll { background-color: #8c2f2f; }");
    m_phrases->setObjectName("notePhrases");
    m_text->setObjectName("noteText");
    m_text->setTabChangesFocus(true);
    m_text->setPlaceholderText(QStringLiteral("Pick a phrase, or type"));
    m_text->setFixedHeight(96);
    m_text->installEventFilter(this);

    auto* phrases = new QHBoxLayout(m_phrases);
    phrases->setContentsMargins(0, 0, 0, 0);
    phrases->setSpacing(6);
    auto* first = new QHBoxLayout;
    first->addWidget(m_keep);
    first->addWidget(m_cancel);
    first->addWidget(m_keepAll);
    first->addWidget(m_removeAll);
    first->addStretch();
    first->addWidget(m_remove);
    auto* last = new QHBoxLayout;
    last->addWidget(m_state, 1);
    last->addWidget(m_askAll, 0, Qt::AlignBottom);
    auto* column = new QVBoxLayout(this);
    column->addWidget(m_title);
    column->addWidget(m_about);
    column->addWidget(m_text);
    column->addWidget(m_phrases);
    column->addWidget(m_question);
    column->addLayout(first);
    column->addLayout(last);
    setFixedWidth(kWidth);

    connect(m_text, &QPlainTextEdit::textChanged, this, &NoteCard::typed);
    connect(m_keep, &QPushButton::clicked, this, &NoteCard::finish);
    connect(m_cancel, &QPushButton::clicked, this, &NoteCard::close);
    connect(m_remove, &QPushButton::clicked, this, [this] {
        if (auto* all = notes())
            call(all, "remove", all->property("_draftId"));
        decided();
    });
    connect(m_askAll, &QPushButton::clicked, this, [this] { ask(true); });
    connect(m_keepAll, &QPushButton::clicked, this, [this] { ask(false); });
    connect(m_removeAll, &QPushButton::clicked, this, [this] {
        if (auto* all = notes())
            QMetaObject::invokeMethod(all, "removeAll");
        decided();
    });
    connect(m_session, &Session::draftChanged, this, &NoteCard::refresh);
    over->installEventFilter(this);
    hide();
}

QPushButton* NoteCard::button(const char* name, const QString& text)
{
    auto* made = new QPushButton(text, this);
    made->setObjectName(QLatin1String(name));
    made->setAutoDefault(false);
    return made;
}

QObject* NoteCard::notes() const
{
    return m_session->notes();
}

bool NoteCard::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == parent()) {
        if (event->type() == QEvent::Resize && isVisible())
            put();
        return false;
    }
    // A note is one line, so Return leaves it
    if (watched == m_text && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            finish();
            return true;
        }
        if (key == Qt::Key_Escape) {
            close();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void NoteCard::open()
{
    m_open = true;
    m_asksAll = m_ends = m_tells = false;
    m_before = window()->focusWidget();
    // The phrases are the notes' own, and may be other ones by now
    auto* row = m_phrases->layout();
    while (auto* item = row->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    QVariant phrases = notes()->property("phrases");
    if (phrases.metaType() == QMetaType::fromType<QJSValue>())
        phrases = phrases.value<QJSValue>().toVariant();
    const QStringList texts = phrases.toStringList();
    for (const QString& text : texts) {
        auto* phrase = button("notePhrase", text);
        row->addWidget(phrase);
        connect(phrase, &QPushButton::clicked, this, [this, text, texts] {
            // As the only text it is the whole note, and one click is enough
            const QString now = m_text->toPlainText().trimmed();
            if (now.isEmpty() || texts.contains(now)) {
                m_text->setPlainText(text);
                finish();
                return;
            }
            m_text->insertPlainText(text);
            m_text->setFocus();
        });
    }
}

void NoteCard::put()
{
    adjustSize();
    const QSize room = parentWidget()->size();
    const bool left = m_place.x() > room.width() / 2;
    move(left ? 12 : qMax(12, room.width() - width() - 12), 12);
    raise();
}

void NoteCard::refresh()
{
    auto* all = notes();
    if (!all || !all->property("writing").toBool()) {
        if (!m_open)
            return;
        m_open = false;
        hide();
        // Another scene may have come up, and its window has the keyboard then
        if (m_before)
            m_before->setFocus();
        return;
    }
    const bool opens = !m_open;
    if (opens)
        open();
    if (m_ends && !all->property("_waits").toBool()) {
        decided();
        if (!m_open)
            return;
    }

    const int id = all->property("_draftId").toInt();
    const int count = all->property("count").toInt();
    const bool free = all->property("_ready").toBool() && !all->property("_waits").toBool();
    const bool page = !m_asksAll && !m_tells;
    QVariant note;
    if (id)
        QMetaObject::invokeMethod(all, "note", Q_RETURN_ARG(QVariant, note), Q_ARG(QVariant, id));
    const QString who = id ? call(all, "_who", note) : QString();
    const QString thing = all->property("_draftObject").toString();
    m_title->setText(id ? QStringLiteral("Note") : QStringLiteral("New note"));
    m_about->setText(who + (who.isEmpty() || thing.isEmpty() ? QString() : QStringLiteral(" \u00b7 "))
                     + (thing.isEmpty() ? QString() : QStringLiteral("about ") + thing));
    m_about->setVisible(!m_about->text().isEmpty());

    // Not while it is typed here: an input method would lose its place
    const QString text = all->property("_draftText").toString();
    if (m_text->toPlainText() != text) {
        const QSignalBlocker quiet(m_text);
        m_text->setPlainText(text);
        m_text->moveCursor(QTextCursor::End);
    }
    m_text->setVisible(page);
    m_phrases->setVisible(page);
    m_keep->setVisible(page);
    m_keep->setText(id ? QStringLiteral("Save") : QStringLiteral("Leave it here"));
    m_keep->setEnabled(free && !text.trimmed().isEmpty());
    m_cancel->setVisible(!m_asksAll);
    m_cancel->setText(m_tells ? QStringLiteral("Close") : QStringLiteral("Cancel"));
    m_remove->setVisible(page && id);
    m_remove->setEnabled(free);
    m_askAll->setVisible(page && count > 0 && free);
    m_question->setVisible(m_asksAll);
    m_question->setText((count == 1 ? QStringLiteral("Delete the only note of this scene for everybody?")
                                    : QStringLiteral("Delete all %1 notes of this scene for everybody?").arg(count))
                        + QStringLiteral("\nThey go for all of you, whoever left them."));
    m_removeAll->setVisible(m_asksAll);
    m_removeAll->setEnabled(free);
    m_removeAll->setText(count == 1 ? QStringLiteral("Delete it") : QStringLiteral("Delete all %1").arg(count));
    m_keepAll->setVisible(m_asksAll);

    const QString refused = all->property("_refused").toString();
    const QString error = all->property("error").toString();
    const QString aside = all->property("_ready").toBool() ? all->property("_meanwhile").toString()
                                                           : m_session->notesAway();
    const QString red = refused.isEmpty() ? error : refused;
    m_state->setStyleSheet(!red.isEmpty() ? QStringLiteral("color: #ff9a8a")
                           : !aside.isEmpty() ? QStringLiteral("color: #ffcc80") : QStringLiteral("color: #aebbd3"));
    m_state->setText(!red.isEmpty() ? red : !aside.isEmpty() ? aside
                     : count == 0 ? QStringLiteral("No notes in this scene yet")
                     : count == 1 ? QStringLiteral("1 note in this scene")
                                  : QStringLiteral("%1 notes in this scene").arg(count));
    show();
    put();
    if (opens)
        m_text->setFocus();
}

void NoteCard::typed()
{
    auto* all = notes();
    if (!all || !m_open)
        return;
    QString text = m_text->toPlainText();
    // One line, also when more are pasted, and no longer than a note is
    text.replace(u'\n', u' ');
    if (text.size() > NoteTalk::kMostLetters)
        text = text.left(text[NoteTalk::kMostLetters - 1].isHighSurrogate() ? NoteTalk::kMostLetters - 1
                                                                            : NoteTalk::kMostLetters);
    if (text != m_text->toPlainText()) {
        const int at = m_text->textCursor().position();
        const QSignalBlocker quiet(m_text);
        m_text->setPlainText(text);
        auto cursor = m_text->textCursor();
        cursor.setPosition(qMin(at, int(text.size())));
        m_text->setTextCursor(cursor);
    }
    all->setProperty("_draftText", text);
}

void NoteCard::finish()
{
    auto* all = notes();
    if (!all || !m_open || m_text->toPlainText().trimmed().isEmpty())
        return;
    QMetaObject::invokeMethod(all, "_keep");
    decided();
}

// Something was asked for: done, refused, or on its way
void NoteCard::decided()
{
    auto* all = notes();
    if (!all || !m_open)
        return;
    m_ends = all->property("_waits").toBool();
    if (!m_ends) {
        m_asksAll = false;
        if (all->property("_refused").toString().isEmpty()) {
            if (all->property("error").toString().isEmpty()) {
                close();
                return;
            }
            m_tells = true;
        }
    }
    refresh();
}

void NoteCard::close()
{
    if (auto* all = notes())
        QMetaObject::invokeMethod(all, "_drop");
}

void NoteCard::ask(bool all)
{
    m_asksAll = all;
    refresh();
    // On neither answer that deletes
    if (all)
        m_keepAll->setFocus();
    else
        m_text->setFocus();
}
