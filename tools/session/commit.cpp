// (c) Clayground Contributors - MIT License, see "LICENSE" file

// A file of its own: it is all that a new commit compiles again (#788)
#include "session.h"

#include <claycommit.h>

QString Session::build()
{
    return QStringLiteral("%1, commit %2").arg(version(), QStringLiteral(CLAY_COMMIT));
}
