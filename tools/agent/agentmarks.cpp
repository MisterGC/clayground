// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentmarks.h"

#include <QRegularExpression>

namespace {
// No longer than the names that are told, ClayScene::kMostNameLetters
const QString kMark = QStringLiteral("\\[\\[([^\\[\\]\\n]{1,100})\\]\\]");
} // namespace

QString AgentMarks::without(const QString& text)
{
    // With the space that would be one too many without it
    static const QRegularExpression beforeStop(QStringLiteral("[ \\t]*") + kMark + QStringLiteral("(?=[.,;:!?\\x{2026}]|$)"));
    static const QRegularExpression afterSpace(QStringLiteral("(^|\\s)") + kMark + QStringLiteral("[ \\t]*"));
    static const QRegularExpression inside(kMark);
    static const QRegularExpression begun(QStringLiteral("[ \\t]*\\[(\\[[^\\[\\]\\n]{0,100}\\]?)?$"));
    // One after another, as two can stand side by side
    QString out = QString(text).remove(beforeStop);
    for (QString before; before != out;) {
        before = out;
        out.replace(afterSpace, QStringLiteral("\\1"));
    }
    return out.remove(inside).remove(begun);
}

QString AgentMarks::first(const QString& text)
{
    static const QRegularExpression mark(kMark);
    return mark.match(text).captured(1).trimmed();
}
