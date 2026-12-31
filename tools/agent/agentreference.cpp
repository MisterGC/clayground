// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentreference.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace {
const auto kFolder = QStringLiteral(":/clayagent/reference");

// As somebody who has read "voxels" in a list may write it
QString asked(const QString& name)
{
    QString out = name.trimmed().toLower();
    if (out.endsWith(QLatin1String(".md")))
        out.chop(3);
    return out;
}
} // namespace

QStringList AgentReference::names()
{
    QStringList out = QDir(kFolder).entryList({QStringLiteral("*.md")}, QDir::Files, QDir::Name);
    for (QString& name : out)
        name.chop(3);
    return out;
}

QString AgentReference::page(const QString& name)
{
    const QString wanted = asked(name);
    // Not whatever a path leads to
    if (!names().contains(wanted))
        return {};
    QFile file(kFolder + u'/' + wanted + QStringLiteral(".md"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    // Git on Windows may have made the lines end otherwise
    return QString::fromUtf8(file.readAll()).remove(u'\r');
}

QString AgentReference::overview()
{
    QString out;
    const auto all = names();
    for (const QString& name : all)
        // Its heading, then what it is about, then an empty line
        out += QStringLiteral("- %1: %2\n").arg(name, page(name).section(QStringLiteral("\n\n"), 1, 1).simplified());
    return out;
}

QString AgentReference::instead(const QString& name)
{
    const auto all = names();
    const QString word = name.trimmed();
    QStringList with;
    if (!word.isEmpty()) {
        const QRegularExpression whole(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(word)),
                                       QRegularExpression::CaseInsensitiveOption);
        for (const QString& one : all)
            if (page(one).contains(whole))
                with << one;
    }
    const QString none = QStringLiteral("There is no page \"%1\". ").arg(word.left(100));
    return none + (with.isEmpty() ? QStringLiteral("There are: %1.").arg(all.join(QStringLiteral(", ")))
                                  : QStringLiteral("It is on: %1.").arg(with.join(QStringLiteral(", "))));
}
