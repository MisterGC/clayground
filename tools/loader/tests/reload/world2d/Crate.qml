// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A dynamic box of the world reload sandboxes (#648): no gravity, friction or
// loss, so it keeps bouncing. Nothing in it is about reloads - the world
// keeps its state because it has a name.

import QtQuick
import Box2D
import Clayground.Physics

RectBoxBody {
    bodyType: Body.Dynamic
    density: 1
    friction: 0
    restitution: 1
    linearDamping: 0
    angularDamping: 0
    color: "#c58b3c"
}
