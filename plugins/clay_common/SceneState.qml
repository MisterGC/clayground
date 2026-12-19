// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick

/*!
    \qmltype SceneState
    \inqmlmodule Clayground.Common
    \brief Preview: one part of a scene's state that survives a reload.

    \note SceneState is a preview. Its shape may still change until the
    providers built on it (the Lab, a 2D world, a game) have settled it.

    When the Dojo reloads a sandbox, the new scene starts from its declared
    values. A SceneState names a part of the state that should come back
    instead: before the reload the loader collects every part of the
    outgoing scene, and once the new scene is up it hands each part back
    under its \l name. A scene declares as many parts as it has things to
    keep, where they live - no code in the sandbox root.

    Two ways to say what the part is. A \l target with a list of
    \l properties is enough for an object whose state is a few of its own
    properties:

    \qml
    import Clayground.Common

    SceneState {
        name: "player"; target: player
        properties: ["health", "coins", "level"]
    }
    \endqml

    A part that has to rebuild something when its state comes back gives
    \l save and \l load instead:

    \qml
    SceneState {
        name: "spawned"
        save: () => game.spawned.map(e => ({ name: e.objectName, kind: e.kind }))
        load: (list) => { for (const e of list) game.spawn(e.kind, e.name) }
    }
    \endqml

    Parts get their state back in the order they registered, which is the
    order they completed. QML does not promise in which order the objects of
    one file complete, so a part must not rely on another part of its file
    having loaded first. A part that registers after the state came back -
    an enemy the \c spawned part above creates in its \l load, or one the
    game creates a moment later - takes its own state when it registers. A
    part's state is handed out once; the next restore replaces what was
    not taken.

    The state must be plain data: numbers, strings, booleans, null, arrays
    and objects of them - what survives being written to a file. A property
    listed in \l properties that is bound loses its binding when the state
    comes back, so list only properties the scene assigns; whatever is bound
    or derived comes from the new code, which is the point of a reload.

    A sandbox root that defines \c viewState() and \c applyViewState()
    decides alone what is carried: the loader then calls those two and not
    the parts. Such a root can include the parts with
    \l {Clayground::captureState()}{Clayground.captureState()} and
    \l {Clayground::applyState()}{Clayground.applyState()};
    \c {Lab.viewState()} does that for a lab. A part such a root leaves out
    starts fresh after a reload, and the loader names it in its log once. A
    reload asked for with \c fresh carries nothing.

    \sa Clayground::captureState(), Clayground::applyState()
*/
QtObject {
    id: _part

    /*!
        \qmlproperty string SceneState::name
        \brief Unique name the part's state is filed under.

        The state comes back to the part of the same name in the new scene,
        so name what the state is of ("player", "enemy-3"), and give an
        object created at run time its name as an initial property, so the
        name is there when the part registers.
    */
    property string name: ""

    /*!
        \qmlproperty QtObject SceneState::target
        \brief The object whose \l properties are the state.
    */
    property var target: null

    /*!
        \qmlproperty list<string> SceneState::properties
        \brief Names of \l target's properties that make up the state.

        List only properties the scene assigns: a bound property loses its
        binding when the state comes back.
    */
    property var properties: []

    /*!
        \qmlproperty var SceneState::save
        \brief Function returning the state as plain data; overrides \l properties.
    */
    property var save: null

    /*!
        \qmlproperty var SceneState::load
        \brief Function taking what \l save returned and putting it back.

        It runs once the new scene is up, or as soon as the part registers
        when that is later, and is handed a copy it may keep.
    */
    property var load: null

    function _save() {
        if (typeof save === "function") return save()
        const out = {}
        if (target) for (const p of properties) out[p] = target[p]
        return out
    }

    function _load(s) {
        if (typeof load === "function") { load(s); return }
        if (!target || !s) return
        for (const p of properties) if (p in s) target[p] = s[p]
    }

    Component.onCompleted: Clayground._registerState(_part)
    Component.onDestruction: Clayground._unregisterState(_part)
}
