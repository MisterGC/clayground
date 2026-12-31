// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QString>
#include <QStringList>

// What a scene can use of Clayground (#801), for an agent that may read nothing
// but the scene's own folder: one page for each thing, with a small example.
// The pages are the files of tools/agent/reference and are compiled in, so a
// packaged Dojo has them, too. Every example is loaded by the test
// loader_agent_reference.
namespace AgentReference
{
// Of the pages, as they are asked for
QStringList names();
// One line for each page: its name, and what it is about
QString overview();
// The page as Markdown, or empty when there is none with this name
QString page(const QString& name);
// For the agent to read, when it asked for something that has no page: which
// pages speak of it, or which there are
QString instead(const QString& name);
}
