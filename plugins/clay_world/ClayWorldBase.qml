// (c) Clayground Contributors - MIT License, see "LICENSE" file

/*!
    \qmltype ClayWorldBase
    \inqmlmodule Clayground.World
    \brief Common base functionality for 2D and 3D game worlds.

    ClayWorldBase provides shared functionality for ClayWorld2d and ClayWorld3d
    including scene loading from SVG, component registration, and entity
    management signals.

    \sa ClayWorld2d, ClayWorld3d
*/
import QtQuick
import Clayground.Common

Item {
    id: _clayWorld

    /*!
        \qmlproperty string ClayWorldBase::scene
        \brief SVG file path for level data (relative to resources).
    */
    property string scene: ""

    readonly property string _fullmappath: (scene.length === 0 ? ""
        : ((!Clayground.runsInSandbox ? ":/" : ClayLiveLoader.sandboxDir) + "/" + scene))
    property SceneLoaderBase _sceneLoader: null

    /*!
        \qmlproperty bool ClayWorldBase::loadMapAsync
        \brief If true, entities are loaded asynchronously without blocking UI.
    */
    property bool loadMapAsync: false

    onWidthChanged: _refreshMap()
    onHeightChanged: _refreshMap()
    on_FullmappathChanged: _refreshMap()
    function _refreshMap() {
        if (width > 0 && height > 0) {
            _sceneLoader.sceneSource = "";
            _sceneLoader.sceneSource = _fullmappath;
        }
    }

    /*!
        \qmlproperty var ClayWorldBase::components
        \brief Map of component name to QML Component for scene loading.
    */
    required property var components
    onComponentsChanged: {
        if (_sceneLoader) {
            _sceneLoader.components = components;
        }
    }

    /*!
        \qmlproperty bool ClayWorldBase::debugRendering
        \brief Show debug visualization (axis helpers, etc.).
    */
    property bool debugRendering: false

    /*!
        \qmlproperty bool ClayWorldBase::debugPhysics
        \brief Show physics debug rendering.
    */
    property bool debugPhysics: false

    Component.onCompleted: _sceneLoader.sceneSource = _fullmappath

    // ---- which entities a world keeps across a reload ----------------------
    // The rule is the same for every world (#648): an entity's state is
    // filed under its key, and a state no entity has taken yet waits for
    // one. The concrete world decides what an entity's state is and how it
    // is put back; this half decides whose state it is.

    /*!
        \qmlproperty string ClayWorldBase::entityKey
        \brief Preview: the entity property whose value a world files the
        entity's state under across a reload.

        By default \c objectName: an entity is kept under its name. A game
        that uses \c objectName as a type tag - all its enemies named
        \c "enemy" - names another property here, one whose value differs
        per entity:

        \qml
        ClayWorld2d {
            entityKey: "stateKey"
            Enemy { objectName: "enemy"; stateKey: "e1" }
            Enemy { objectName: "enemy"; stateKey: "e2" }
        }
        \endqml

        An entity without that property, or with an empty value, is not
        kept. Neither is one whose \c keepState is \c false: an entity
        opts out with it although it has a key.

        \sa ClayWorld2d::stateName, ClayWorld3d::stateName, stateWaitMs
    */
    property string entityKey: "objectName"

    /*!
        \qmlproperty int ClayWorldBase::stateWaitMs
        \brief Preview: how long a saved entity state waits for its entity
        after a reload, in milliseconds.

        After a reload an entity takes the state saved under its key as soon
        as it is there - also one the map loads or the game creates a moment
        later. A state that no entity has taken this long after the state
        came back, or after the map finished loading if that is later, is
        dropped: an entity created afterwards under that key starts where its
        code puts it and does not raise
        \l {Clayground::restoring}{Clayground.restoring}. While states wait,
        the world listens for the entities that enter it; once none waits it
        listens to none.

        The time is real time and runs while the clock is paused. Default
        \c 1000: a game creates its entities again within the first frames
        after a reload, not seconds later.

        \sa entityKey
    */
    property int stateWaitMs: 1000

    // Saved entity states no entity has taken yet, by key.
    property var _entityWaiting: ({})
    // The entities whose creation the world listens to while states wait,
    // each with the signal and the handler connected to it. Emptied when no
    // state waits any more, so it does not grow during play.
    property var _entityWatched: new Map()

    // The key an entity's state is filed under; empty for an entity whose
    // state is not kept - one without the key property, or one that opts out.
    function _entityKeyOf(obj) {
        if (!obj || (("keepState" in obj) && obj.keepState === false)) return "";
        const k = (entityKey in obj) ? obj[entityKey] : undefined;
        return (k === undefined || k === null) ? "" : String(k);
    }

    // The states of a restore wait for their entities, for stateWaitMs; the
    // next restore replaces what was not taken.
    function _waitForEntities(states) {
        _endEntityWait();
        _entityWaiting = Object.assign({}, states || {});
        if (_anyEntityWaiting()) _entityWaitClock.restart();
    }

    // The state waiting for obj, handed out once; undefined if none waits.
    function _takeWaitingState(obj) {
        const key = _entityKeyOf(obj);
        if (!key || !Object.prototype.hasOwnProperty.call(_entityWaiting, key))
            return undefined;
        const s = _entityWaiting[key];
        delete _entityWaiting[key];
        if (!_anyEntityWaiting()) _endEntityWait();
        return s;
    }

    function _anyEntityWaiting() {
        for (const k in _entityWaiting) return true;
        return false;
    }

    // Connects handler to an entity's signal - the one that says the entity
    // can take its state now - while states wait, once per entity.
    function _watchWhileWaiting(obj, sig, handler) {
        if (!obj || _entityWatched.has(obj) || !_anyEntityWaiting())
            return false;
        _entityWatched.set(obj, { sig: sig, handler: handler });
        sig.connect(handler);
        return true;
    }

    // Drops what still waits and stops listening to every watched entity.
    function _endEntityWait() {
        _entityWaitClock.stop();
        _entityWaiting = ({});
        for (const w of _entityWatched.values()) {
            // an entity destroyed while it was watched takes its signal along
            try { w.sig.disconnect(w.handler); } catch (e) {}
        }
        _entityWatched.clear();
    }

    // The wait counts from the state's return, and again from the end of a
    // map load: map entities are made only then, a moment after the scene is
    // up. While a map loads the wait does not end.
    property bool _mapLoading: false
    Connections {
        target: _clayWorld
        function onMapAboutToBeLoaded() { _clayWorld._mapLoading = true; }
        function onMapLoaded() {
            _clayWorld._mapLoading = false;
            if (_clayWorld._anyEntityWaiting()) _entityWaitClock.restart();
        }
    }
    Timer {
        id: _entityWaitClock
        interval: Math.max(0, _clayWorld.stateWaitMs)
        onTriggered: if (!_clayWorld._mapLoading) _clayWorld._endEntityWait()
    }

    // ---- capture and restore of the kept entities --------------------------
    // The loops are the same for every world; a concrete world fills in four
    // functions: the entities it has (_stateEntities), which of them it keeps
    // (_keptEntity), what an entity's state is (_entityStateOf) and how it is
    // put back (_putEntityBack). It declares the SceneState part itself, with
    // _captureEntities and _restoreEntities, and calls _releaseRestoreHold
    // once its physics has stepped after a restore.

    // The name the console warnings start with.
    property string _stateLabel: "ClayWorld"

    function _stateEntities() { return []; }
    function _keptEntity(obj) { return false; }
    function _entityStateOf(obj) { return ({}); }
    function _putEntityBack(obj, s) {}
    // Called for every entity while states wait, so a world can listen for
    // the moment an entity that is not ready yet can take its state.
    function _watchEntity(obj) {}

    // Keys found twice, warned about once.
    property var _entityTwice: new Set()

    function _captureEntities() {
        const out = {};
        for (const obj of _stateEntities()) {
            if (!_keptEntity(obj)) continue;
            const key = _entityKeyOf(obj);
            if (Object.prototype.hasOwnProperty.call(out, key)) {
                if (!_entityTwice.has(key)) {
                    _entityTwice.add(key);
                    console.warn(_stateLabel + ": two entities have the " + entityKey + " '" + key
                                 + "': only the first keeps its state across a reload");
                }
                continue;
            }
            out[key] = _entityStateOf(obj);
        }
        return { entities: out };
    }

    function _restoreEntities(s) {
        _waitForEntities(s && s.entities);
        for (const obj of Array.from(_stateEntities())) {
            _watchEntity(obj);
            _takeEntityState(obj);
        }
    }

    // Puts back the state saved under obj's key, once.
    function _takeEntityState(obj) {
        if (!_keptEntity(obj)) return false;
        const s = _takeWaitingState(obj);
        if (s === undefined) return false;
        _putEntityBack(obj, s);
        _holdRestore();
        return true;
    }

    // Called by the scene loader once a map entity is named and set up.
    function _mapEntityReady(obj) { _takeEntityState(obj); }

    // Clayground.restoring stays true until the world stepped after it put
    // an entity back: the contacts that entity had begin again in that step.
    // Held only then - a world that restored nothing and never steps (a
    // minimap) would otherwise hold it for the whole scene.
    property bool _restoreHeld: false
    function _holdRestore() {
        if (_restoreHeld) return;
        _restoreHeld = true;
        Clayground._holdRestore(_clayWorld);
    }
    function _releaseRestoreHold() {
        if (!_restoreHeld) return;
        _restoreHeld = false;
        Clayground._releaseRestore(_clayWorld);
    }
    Component.onDestruction: if (_restoreHeld) Clayground._releaseRestore(_clayWorld)

    // The scene/loader half of a world's clayInspect() report: pull-only and
    // side-effect free, for tooling. Not a hook itself - the concrete world
    // types merge it into their own clayInspect(), so 2d and 3d can share one
    // answer to "which scene is loaded" without ClayWorld3d inheriting a hook
    // that would report 2d-only fields it does not have.
    function _clayInspectBase() {
        // components is normally a JS Map, and Object.keys() on a Map is
        // silently [] - which reads as "this world registers no components"
        // for a world full of them.
        var names = [];
        if (components) {
            if (typeof components.keys === "function")
                names = Array.from(components.keys());
            else
                names = Object.keys(components);
        }
        return {
            "scene": scene.length > 0 ? scene : null,
            "scenePath": _fullmappath.length > 0 ? _fullmappath : null,
            "loadMapAsync": loadMapAsync,
            "sizePx": [width, height],
            "componentNames": names,
            "debugRendering": debugRendering,
            "debugPhysics": debugPhysics,
            // saved entity states still waiting for their entity after a
            // reload, and the entities the world listens to meanwhile
            "entityStates": {"waiting": Object.keys(_entityWaiting).length,
                             "watched": _entityWatched.size,
                             "entityKey": entityKey,
                             "stateWaitMs": stateWaitMs}
        };
    }

    /*!
        \qmlsignal ClayWorldBase::mapAboutToBeLoaded()
        \brief Emitted before scene loading begins.
    */
    signal mapAboutToBeLoaded()

    /*!
        \qmlsignal ClayWorldBase::mapLoaded()
        \brief Emitted when scene loading is complete.
    */
    signal mapLoaded()

    /*!
        \qmlsignal ClayWorldBase::mapEntityAboutToBeCreated(var groupId, var compName)
        \brief Emitted before an entity is created.
    */
    signal mapEntityAboutToBeCreated(var groupId, var compName)

    /*!
        \qmlsignal ClayWorldBase::mapEntityCreated(var obj, var groupId, var compName)
        \brief Emitted after an entity is created.
    */
    signal mapEntityCreated(var obj, var groupId, var compName)

    /*!
        \qmlsignal ClayWorldBase::polylineLoaded(var id, var groupId, var points, var fillColor, var strokeColor, var description)
        \brief Emitted for unregistered polylines in the scene.
    */
    signal polylineLoaded(var id, var groupId, var points, var fillColor, var strokeColor, var description)

    /*!
        \qmlsignal ClayWorldBase::polygonLoaded(var id, var groupId, var points, var fillColor, var strokeColor, var description)
        \brief Emitted for unregistered polygons in the scene.
    */
    signal polygonLoaded(var id, var groupId, var points, var fillColor, var strokeColor, var description)

    /*!
        \qmlsignal ClayWorldBase::rectangleLoaded(var id, var groupId, var x, var y, var width, var height, var fillColor, var strokeColor, var description)
        \brief Emitted for unregistered rectangles in the scene.
    */
    signal rectangleLoaded(var id, var groupId, var x, var y, var width, var height, var fillColor, var strokeColor, var description)

    /*!
        \qmlsignal ClayWorldBase::circleLoaded(var id, var groupId, var x, var y, var radius, var fillColor, var strokeColor, var description)
        \brief Emitted for unregistered circles in the scene.
    */
    signal circleLoaded(var id, var groupId, var x, var y, var radius, var fillColor, var strokeColor, var description)

    /*!
        \qmlsignal ClayWorldBase::groupAboutToBeLoaded(var id, var description)
        \brief Emitted when entering an SVG group.
    */
    signal groupAboutToBeLoaded(var id, var description)

    /*!
        \qmlsignal ClayWorldBase::groupLoaded(var id)
        \brief Emitted when an SVG group is fully loaded.
    */
    signal groupLoaded(var id)
}
