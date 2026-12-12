// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick

/*!
    \qmltype Clayground
    \inqmlmodule Clayground.Common
    \brief Global singleton providing utility functions and environment detection.

    The Clayground singleton provides essential utilities for resource loading
    and debugging. It automatically detects whether the application is running
    inside the ClayLiveLoader sandbox environment.

    Example usage:
    \qml
    import Clayground.Common

    Image {
        source: Clayground.resource("assets/player.png")
    }

    Component.onCompleted: {
        if (Clayground.runsInSandbox) {
            console.log("Running in development mode")
        }
    }
    \endqml
*/
pragma Singleton
Item
{
    id: _clayground
    /*!
        \qmlproperty bool Clayground::runsInSandbox
        \readonly
        \brief True when running inside ClayLiveLoader sandbox environment.

        Use this property to detect whether your application is running
        in development mode (via Dojo/LiveLoader) or as a standalone app.
    */
    readonly property bool runsInSandbox: typeof ClayLiveLoader != 'undefined'

    /*!
        \qmlproperty bool Clayground::isWasm
        \readonly
        \brief True when running as WebAssembly in a browser.
    */
    readonly property bool isWasm: Qt.platform.os === "wasm"

    // Internal ClayPlatform instance for browser detection via C++/Emscripten
    ClayPlatform { id: _platform }

    /*!
        \qmlproperty string Clayground::browser
        \readonly
        \brief The detected browser name when running in WebAssembly.

        Returns one of: "chrome", "firefox", "safari", "edge", "opera", "other", or "none" (for native apps).
    */
    readonly property string browser: {
        switch (_platform.browser) {
            case ClayPlatform.Browser_Chrome: return "chrome";
            case ClayPlatform.Browser_Firefox: return "firefox";
            case ClayPlatform.Browser_Safari: return "safari";
            case ClayPlatform.Browser_Edge: return "edge";
            case ClayPlatform.Browser_Opera: return "opera";
            case ClayPlatform.Browser_None: return "none";
            default: return "other";
        }
    }

    /*!
        \qmlproperty var Clayground::capabilities
        \readonly
        \brief Platform capability information with status and user hints.

        Provides structured information about platform-specific feature availability.
        Each capability has a \c status and \c hint property.

        Status values:
        \list
        \li \c "full" - Feature works without restrictions
        \li \c "restricted" - Feature works with limitations (see hint)
        \li \c "unavailable" - Feature is not available
        \li \c "unknown" - Detection not implemented for this platform
        \endlist

        Available capabilities:
        \list
        \li \c clipboard - Clipboard paste functionality
        \li \c sound - Audio playback
        \li \c gpu - GPU compute (e.g., for AI inference)
        \endlist

        Example usage:
        \qml
        Text {
            visible: Clayground.capabilities.clipboard.status !== "full"
            text: Clayground.capabilities.clipboard.hint
        }
        \endqml
    */
    readonly property var capabilities: ({
        clipboard: {
            status: isWasm && browser === "firefox" ? "restricted" : "full",
            hint: isWasm && browser === "firefox"
                  ? qsTr("Paste may not work in Firefox. Please type manually or try a different browser.")
                  : ""
        },
        sound: {
            status: isWasm ? "restricted" : "full",
            hint: isWasm ? qsTr("Tap or click to enable audio.") : ""
        },
        gpu: {
            status: _platform.gpuStatus,
            hint: _platform.gpuHint
        }
    })

    /*!
        \qmlproperty var Clayground::dojoArgs
        \readonly
        \brief User-defined URL hash arguments when running in WebDojo.

        Returns an object containing key-value pairs from the URL hash,
        excluding system keys (those starting with "clay-").

        Only available in WebAssembly/WebDojo environment. Returns empty
        object for native applications.

        Example URL: \c{#clay-demo=...&playerName=Bob&level=5}
        \qml
        Component.onCompleted: {
            let name = Clayground.dojoArgs["playerName"] || "Guest"
            let level = Clayground.dojoArgs["level"] || "1"
        }
        \endqml

        \sa setDojoArg, removeDojoArg
    */
    readonly property var dojoArgs: _platform.dojoArgs

    /*!
        \qmlmethod bool Clayground::setDojoArg(string key, string value)
        \brief Sets a user-defined URL hash argument.

        Changes are reflected in the browser URL for bookmarking/sharing.
        Keys starting with "clay-" are reserved and will be rejected.

        \a key The argument name (must not start with "clay-").
        \a value The argument value.

        \return true on success, false if the key is reserved or operation failed.

        Example:
        \qml
        Clayground.setDojoArg("level", "BossStage")
        Clayground.setDojoArg("score", "1500")
        \endqml

        \sa dojoArgs, removeDojoArg
    */
    function setDojoArg(key, value) {
        return _platform.setDojoArg(key, String(value))
    }

    /*!
        \qmlmethod bool Clayground::removeDojoArg(string key)
        \brief Removes a user-defined URL hash argument.

        \a key The argument name to remove.

        \return true on success, false if the key is reserved or not found.

        \sa dojoArgs, setDojoArg
    */
    function removeDojoArg(key) {
        return _platform.removeDojoArg(key)
    }

    // Internal property for resource path prefix
    readonly property string _resPrefix: !runsInSandbox ? "qrc:/" : ClayLiveLoader.sandboxDir + "/"

    /*!
        \qmlproperty var Clayground::watchView
        \brief Reference to the watch view for property debugging.

        This property is set by the framework when running in sandbox mode.
        It enables the watch() function to display property values in the
        logging overlay.
    */
    property var watchView: null

    /*!
        \qmlmethod string Clayground::resource(string path)
        \brief Returns the correct resource path for the current environment.

        In standalone mode, returns a qrc:/ path. In sandbox mode, returns
        the file system path relative to the sandbox directory.

        \a path The relative path to the resource.

        Example:
        \qml
        Image {
            source: Clayground.resource("images/logo.png")
        }
        \endqml
    */
    function resource(path) {return _resPrefix + path}

    /*!
        \qmlmethod void Clayground::watch(object obj, string prop, bool logPropChange)
        \brief Watches a property for debugging in the logging overlay.

        When running in sandbox mode with the logging overlay enabled (Ctrl+L),
        this function displays the property value in real-time.

        \a obj The object containing the property.
        \a prop The name of the property to watch.
        \a logPropChange If true, also logs property changes to the console.

        Example:
        \qml
        Component.onCompleted: {
            Clayground.watch(player, "x", false)
            Clayground.watch(player, "health", true)
        }
        \endqml
    */
    function watch(obj, prop, logPropChange) {
        if (watchView)
            watchView.watch(obj, prop, logPropChange);
        else
            console.error("N/A")
    }

    /*!
        \qmlmethod string Clayground::typeName(object obj)
        \brief Extracts the type name from a QML object.

        Parses the object's string representation to extract its type name.
        Useful for debugging and logging.

        \a obj The object to get the type name from.

        Returns the type name, or "n/a" if parsing fails.

        Example:
        \qml
        Rectangle {
            id: rect
            Component.onCompleted: {
                console.log(Clayground.typeName(rect)) // "Rectangle"
            }
        }
        \endqml
    */
    function typeName(obj){
        let typeStr = obj.toString();
        let idx = typeStr.indexOf("_");
        if (idx > -1)
            return typeStr.substring(0, idx);
        else {
            idx = typeStr.indexOf("(")
            if (idx > -1)
                return typeStr.substring(0, idx);
            else {
                console.error("Unable to lookup type name of " + obj)
                return "n/a";
            }
        }
    }

    // True when the live loader injected its time control bridge.
    readonly property bool _hasTimeCtrl: typeof ClayTimeCtrl !== 'undefined'

    /*!
        \qmlproperty real Clayground::timeScale
        \brief Global simulation speed factor (1.0 = normal).

        ClayWorld2d scales its physics stepping by this factor automatically.
        Components outside a world can opt in by scaling their own timers and
        animation durations with it. In the sandbox the value is driven by
        the Dojo's time control; standalone apps may set it directly.
    */
    property real timeScale: _hasTimeCtrl ? ClayTimeCtrl.timeScale : 1.0

    /*!
        \qmlproperty bool Clayground::paused
        \brief Global simulation pause flag.

        ClayWorld2d and ClayWorld3d halt their physics world while this is
        true and give it back its own \c running value when it turns false.
        Only ClayWorld2d also follows timeScale and physicsStep: the physics
        world of Qt Quick 3D can neither be slowed down nor stepped. Non-world
        components can opt in via bindings like \c{running: !Clayground.paused}.
    */
    property bool paused: _hasTimeCtrl ? ClayTimeCtrl.paused : false

    /*!
        \qmlsignal Clayground::physicsStep(int frames)
        \brief Request to advance the simulation by exact frames while paused.

        Emitted by the Dojo's time control; ClayWorld2d performs the steps
        and acknowledges them. Custom world-like components may handle this
        signal and call \c Clayground.ackStep(frames) after stepping.
    */
    signal physicsStep(int frames)

    /*!
        \qmlmethod void Clayground::ackStep(int frames)
        \brief Acknowledge that \a frames physics steps were performed.
    */
    function ackStep(frames) {
        if (_hasTimeCtrl) ClayTimeCtrl.ackStep(frames);
    }

    Connections {
        target: _clayground._hasTimeCtrl ? ClayTimeCtrl : null
        function onStepRequested(frames) { _clayground.physicsStep(frames); }
    }

    // ---- scene state (#647) ------------------------------------------------

    // Every SceneState of this engine, in the order they registered. Each
    // reload builds a new engine, so this starts empty with every scene.
    property var _stateParts: []
    // What applyState() handed out and no part has taken yet, by name: a part
    // that registers later takes its state from here (late pickup).
    property var _stateWaiting: ({})

    function _plain(v) {
        return v === undefined ? undefined : JSON.parse(JSON.stringify(v));
    }

    function _loadPart(part, s) {
        try {
            part._load(s);
            return true;
        } catch (e) {
            console.warn("SceneState '" + part.name + "': load failed: " + e);
            return false;
        }
    }

    /*!
        \qmlproperty bool Clayground::restoring
        \readonly
        \brief Preview: true while a reload's state is being put back, until
        the first physics step after it has run.

        A restore puts bodies back where they were, and the contacts they had
        begin again in the next step of their world: a sensor hears
        \c beginContact from every body that was inside it. A contact handler
        that has an effect - damage, a score, a sound - reads this flag and
        skips the effect while it is true. Bookkeeping of what touches what
        (a count of bodies inside a sensor) should go on, since those
        contacts are real in the new scene.

        It is true while applyState() runs and while a part that registers
        late takes its state. A ClayWorld2d that put an entity back keeps it
        true until its physics world has stepped once after that, a
        ClayWorld3d until its physics world has simulated the frame after
        the restore - so as long as the clock is paused, it stays true. A
        world that put nothing back does not hold it. A world that puts back
        an entity the game created only after the restore raises it again
        until its next step.

        \sa applyState(), SceneState
    */
    readonly property bool restoring: _restoreHolds.length > 0

    // Whoever is still restoring: applyState() itself, a part's late load,
    // a world until its next step. Not a counter, so a holder that releases
    // twice, or never held, does nothing.
    property var _restoreHolds: []

    function _holdRestore(holder) {
        if (_restoreHolds.indexOf(holder) < 0)
            _restoreHolds = _restoreHolds.concat([holder]);
    }

    function _releaseRestore(holder) {
        if (_restoreHolds.indexOf(holder) >= 0)
            _restoreHolds = _restoreHolds.filter(h => h !== holder);
    }

    function _registerState(part) {
        if (!part.name) {
            console.warn("SceneState without a name: its state is not kept");
        } else {
            for (const p of _stateParts)
                if (p.name === part.name)
                    console.warn("SceneState '" + part.name
                                 + "' is declared twice: only the first gets its state back");
        }
        _stateParts.push(part);
        if (part.name && Object.prototype.hasOwnProperty.call(_stateWaiting, part.name)) {
            const s = _stateWaiting[part.name];
            delete _stateWaiting[part.name];
            _holdRestore(part);
            _loadPart(part, s);
            _releaseRestore(part);
        }
    }

    function _unregisterState(part) {
        const i = _stateParts.indexOf(part);
        if (i >= 0) _stateParts.splice(i, 1);
    }

    /*!
        \qmlmethod object Clayground::captureState()
        \brief Preview: the state of every \l SceneState of the scene, by name.

        Returns an object with one key per named part, holding what that
        part saves, as plain data. The loader calls it before a reload when
        the sandbox root has no \c viewState(); a root that has one can call
        it to carry the parts as well, as \c {Lab.viewState()} does.

        \sa applyState(), SceneState
    */
    function captureState() {
        const out = {};
        for (const part of _stateParts) {
            if (!part.name || Object.prototype.hasOwnProperty.call(out, part.name))
                continue;
            try {
                const s = _plain(part._save());
                if (s !== undefined) out[part.name] = s;
            } catch (e) {
                console.warn("SceneState '" + part.name + "': save failed: " + e);
            }
        }
        return out;
    }

    /*!
        \qmlmethod bool Clayground::applyState(object state)
        \brief Preview: hands every \l SceneState its part of \a state.

        \a state is what captureState() returned. Each part present gets its
        state, in the order the parts registered. A part not there yet takes
        its state when it registers, so objects that one part's \c load
        creates are restored too. A part's state is handed out once; what no
        part has taken stays waiting until the next applyState(), which
        replaces it. Returns false when a part's \c load threw; the other
        parts still get theirs.

        \sa captureState(), SceneState
    */
    function applyState(state) {
        _stateWaiting = (state && typeof state === "object") ? _plain(state) : {};
        _holdRestore(_clayground);
        let ok = true;
        for (const part of _stateParts.slice()) {
            if (_stateParts.indexOf(part) < 0 || !part.name
                    || !Object.prototype.hasOwnProperty.call(_stateWaiting, part.name))
                continue;
            const s = _stateWaiting[part.name];
            delete _stateWaiting[part.name];
            ok = _loadPart(part, s) && ok;
        }
        _releaseRestore(_clayground);
        return ok;
    }
}
