// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QString>

// What the agent points at in its answer (#763): the name of the thing in double
// brackets, "[[pump_2]] That is the second pump." Nobody reads or hears the
// brackets.
namespace AgentMarks {

// For what they point at who asked
constexpr const char* kThis = "this";

// The text without its marks, and without a mark at its end that is still being
// written
QString without(const QString& text);
// What the first one names, empty for none
QString first(const QString& text);

} // namespace AgentMarks
