// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick

/*!
    \internal
    An empty item in the window Qt draws the eyes with. It tells how large that
    window is, and what becomes of the colours written there.
*/
Item {
    // Whether the hardware makes sRGB of what a shader writes. A headset's
    // picture is an sRGB texture. For Metal Qt draws into it as such, so the
    // hardware encodes. For the others it does not: OpenGL is told a plain
    // format, and Qt switches the conversion off; Vulkan and Direct3D get a
    // plain view of it. Read in Qt 6.11.1, and measured by tst_encoding.cpp
    // (#736).
    readonly property bool encodes: GraphicsInfo.api === GraphicsInfo.Metal
}
