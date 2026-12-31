// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The empty room (#789): what its list names stands in it, a part with a mistake
// takes nothing else away, every example of agent.md loads as a part, and what is
// made for a hand can be operated by the mouse and by a trigger. What sounds is
// heard from where it stands (#802), but by nobody here: CLAY_SOUND_MUTE is set.

import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
import QtTest
import Clayground.Canvas3D
import Clayground.Common
import Clayground.Sound
import Clayground.Text
import "../kit"
import ".."

Item {
    id: top
    width: 640; height: 480

    TextReader { id: reader }
    Component { id: roomComponent; Room { folder: Qt.resolvedUrl("parts/") } }
    Component { id: sandboxComponent; Sandbox { anchors.fill: undefined; width: 640; height: 480 } }
    Node { id: scene }

    // The headset's side, as Room and Hands use it
    Component {
        id: headsetComponent
        Node {
            id: headset
            signal triggerPressed(string hand)
            signal triggerReleased(string hand)
            property Node leftHand: Node { parent: headset }
            property Node rightHand: Node { parent: headset }
            property QtObject laser: QtObject {
                property var object: null
                property vector3d position
                signal moved()
            }
            property QtObject locomotion: QtObject {
                property Node origin: Node { parent: headset }
                function headScenePosition() { return Qt.vector3d(5, 160, 250); }
            }
            property bool encodesColors: false
            property bool tracking: true
            property Node head: Node { parent: headset }
            property var answer: null
            function rayPick(from, direction) { return answer; }
        }
    }

    Component { id: slideComponent; Slide { from: 0; to: 10; length: 100 } }
    Component { id: toggleComponent; Toggle {} }
    Component { id: buttonComponent; PushButton { property int clicks: 0; onClicked: ++clicks } }
    Component { id: carryComponent; Carry { Model { objectName: "Load"; source: "#Cube" } } }
    Component { id: handsComponent; Hands {} }
    Component { id: recorderComponent; SpeechRecorder {} }
    Component { id: playerComponent; SfxPlayer { recipe: ({ layers: [{ source: "sine", length: 50 }] }) } }

    TestCase {
        name: "EmptyRoom"
        when: windowShown

        // The first sound opens the output. What a machine without a sound device
        // or a library says to that, it says once, and here nothing fails for it.
        function initTestCase() {
            const player = createTemporaryObject(playerComponent, top);
            player.play();
            verify(player.playing);
            wait(100);
        }

        // But for Qt's own word that this platform draws no 3D
        function init() { failOnWarning(/^(?!.*(QSGRendererInterface|QRhi))/); }

        function room(shown) { return createTemporaryObject(roomComponent, scene, { shown: shown }); }
        function find(node, name) {
            if (node.objectName === name) return node;
            for (const child of node.children) {
                const found = find(child, name);
                if (found) return found;
            }
            return null;
        }
        function firstModel(node) {
            if (node instanceof Model) return node;
            for (const child of node.children) {
                const found = firstModel(child);
                if (found) return found;
            }
            return null;
        }

        // ------------------------------------------------ the room

        function test_it_is_empty_at_first() {
            const s = createTemporaryObject(sandboxComponent, top);
            compare(Object.keys(s.room.parts), []);
            compare(s.room.mistakes.length, 0);
            verify(s.room.floor.pickable, "else nobody stands on it, the agent's character neither");
            verify(s.view.camera, "a tool starts people there");
            compare(s.walker.headScenePosition().z, 300);
        }

        function test_what_the_list_names_is_there() {
            const r = room(["RedBall", "Table"]);
            compare(Object.keys(r.parts), ["RedBall", "Table"]);
            compare(r.parts.RedBall.objectName, "Red ball", "called like its file");
            compare(r.parts.Table.objectName, "Kitchen table", "or as it calls itself");
            verify(find(r, "Skin"));
        }

        function test_the_list_may_be_written_loosely() {
            compare(Object.keys(room(["parts/RedBall.qml", "RedBall"]).parts), ["RedBall"]);
        }

        function test_a_mistake_leaves_the_others_data() {
            return [
                { tag: "cut off", name: "Unfinished", says: /line|token|Expected/i },
                { tag: "a type that is not there", name: "UnknownType", says: /Teapot3D/ },
                { tag: "nothing for a scene", name: "Flat", says: /has to be a Node/ },
                { tag: "no file", name: "Nowhere", says: /Nowhere\.qml/ },
            ];
        }
        function test_a_mistake_leaves_the_others(data) {
            ignoreWarning(new RegExp("empty-room: " + data.name + " is left out"));
            if (data.name === "Flat") ignoreWarning(/graphical object was not placed/i);
            const r = room(["RedBall", data.name, "Table"]);
            compare(Object.keys(r.parts), ["RedBall", "Table"]);
            verify(r.floor && r.physics);
            compare(r.mistakes.length, 1);
            compare(r.mistakes[0].name, data.name);
            verify(data.says.test(r.mistakes[0].reason), r.mistakes[0].reason);
            verify(!/file:/.test(r.mistakes[0].reason), "no folders: " + r.mistakes[0].reason);
            // How an agent hears of it, see canBeTold() in tools/scene/claythings.cpp
            const names = [];
            const look = node => { if (node.objectName) names.push(node.objectName); for (const c of node.children) look(c); };
            look(r);
            const told = names.filter(n => n.startsWith("Mistake in " + data.name + ": "));
            compare(told.length, 1, names.join(", "));
            verify(told[0].length <= 100 && !/[\[\]\n]/.test(told[0]) && told[0] === told[0].trim(), told[0]);
        }

        function test_a_mistake_is_told_without_its_folder_data() {
            return [
                { tag: "a space", said: "file:///Users/ada/my room/parts/Ball.qml:7:5: Expected token", is: "Ball.qml:7:5: Expected token" },
                { tag: "Windows", said: "file:///C:/my room/parts/Ball.qml:7 Expected token", is: "Ball.qml:7 Expected token" },
                { tag: "two files", said: "file:///a b/A.qml:3 Type B unavailable\nfile:///a b/B.qml:9 Expected a/b", is: "A.qml:3 Type B unavailable\nB.qml:9 Expected a/b" },
                { tag: "loaded again", said: "file:///a/Ball.qml?clayreload=2:7 Expected token", is: "Ball.qml:7 Expected token" },
            ];
        }
        function test_a_mistake_is_told_without_its_folder(data) { compare(room([])._readable(data.said), data.is); }

        function test_the_floor_says_where_it_is_pointed_at() {
            const r = room([]);
            r.pointAtFloor(Qt.vector3d(119.6, 0, -40.2), Qt.vector3d(0, 165, 300));
            compare(r.floor.objectName, "Floor at x 120, z -40, asked from x 0, z 300");
            r.pointAtFloor(null);
            compare(r.floor.objectName, "Floor");
        }

        function test_i_walk_and_look_around_in_a_window() {
            const s = createTemporaryObject(sandboxComponent, top);
            // No ray without a picture: the floor, made up
            s.walker.castRay = (from, direction, length) => {
                const far = direction.y < 0 ? -from.y / direction.y : Infinity;
                return far <= length ? { hit: true, distance: far, position: from.plus(direction.times(far)),
                                         normal: Qt.vector3d(0, 1, 0) } : { hit: false };
            };
            keyPress(Qt.Key_W);
            tryVerify(() => s.walker.headScenePosition().z < 200, 5000);
            keyRelease(Qt.Key_W);
            const z = s.walker.headScenePosition().z;
            fuzzyCompare(s.walker.headScenePosition().x, 0, 0.5);
            mousePress(s, 300, 200);
            mouseMove(s, 300 - 600 / 4, 200);
            mouseMove(s, 300 - 600 / 2, 200);
            mouseRelease(s, 0, 200);
            compare(s.yaw, -45);
            keyPress(Qt.Key_W);
            tryVerify(() => s.walker.headScenePosition().x > 50, 5000);
            keyRelease(Qt.Key_W);
            verify(s.walker.headScenePosition().z < z, "I go where I look");
        }

        function test_a_reload_leaves_me_where_i_am() {
            const s = sandboxComponent.createObject(top);
            s.yaw = 40;
            s.pitch = -20;
            s.walker.placeHead(Qt.vector3d(120, 0, -80), 85);
            const turned = s.walker.origin.eulerRotation.y;
            const was = JSON.parse(JSON.stringify(Clayground.captureState()));
            s.destroy();
            wait(0);
            const next = createTemporaryObject(sandboxComponent, top);
            Clayground.applyState(was);
            const at = next.walker.headScenePosition();
            compare([Math.round(at.x), Math.round(at.z)], [120, -80]);
            compare([next.yaw, next.pitch], [40, -20]);
            fuzzyCompare(next.walker.origin.eulerRotation.y, turned, 0.01);
        }

        // ------------------------------------------------ what the agent is told

        function examples() {
            const text = reader.read(Qt.resolvedUrl("../agent.md"));
            compare(reader.error, "");
            const block = /```qml\n([\s\S]*?)```/g, found = [];
            for (let m = block.exec(text); m; m = block.exec(text)) found.push(m[1]);
            return found;
        }
        function test_every_example_loads_data() {
            return examples().map(code => ({ tag: /objectName: "([^"]+)"/.exec(code)[1], code: code }));
        }
        function test_every_example_loads(data) {
            const r = room([]);
            const part = Qt.createQmlObject(data.code, r, Qt.resolvedUrl("../parts/Example.qml"));
            verify(part instanceof Node);
            verify(part.objectName !== "");
            // Whatever it does over time, it does without a warning
            wait(300);
            // "pickable: true on every Model", and somebody will copy it
            const look = node => {
                if (node instanceof Model && (node.source.toString().startsWith("#") || node.geometry instanceof ProceduralMesh || node.joints))
                    verify(node.pickable, data.tag + ": " + node.source + " " + node.objectName);
                if (node instanceof Limb3D)
                    verify(node.triangles > 0, node.objectName);
                if (node instanceof Sound3D) {
                    compare(node.error, "");
                    compare(node.sounding, node.on, "what goes on and on has begun by itself");
                    compare(node.loudness, 0, "nobody is in this room");
                }
                for (const child of node.children) look(child);
            };
            look(part);
            part.destroy();
            wait(0);
        }
        // What the agent can look up works in this room as well (#801): the examples
        // that are for a 3D scene, as they are. The others are whole scenes.
        function test_what_is_looked_up_works_as_a_part_data() {
            return ["shapes", "surfaces", "limbs", "lines", "labels", "voxels", "characters", "instruments"].map(name => ({ tag: name }));
        }
        function test_what_is_looked_up_works_as_a_part(data) {
            const page = reader.read(Qt.resolvedUrl("../../../tools/agent/reference/" + data.tag + ".md"));
            compare(reader.error, "");
            const code = /```qml\n([\s\S]*?)```/.exec(page)[1];
            const part = Qt.createQmlObject(code, room([]), Qt.resolvedUrl("../parts/Example.qml"));
            verify(part instanceof Node);
            verify(part.objectName !== "");
            wait(300);
            part.destroy();
            wait(0);
        }
        // The numbers of a question put into the example, for a floor, slopes and a wall
        function test_what_lies_on_a_surface_faces_as_it_does_data() {
            return [[0, 1, 0], [0, 0.89443, 0.44721], [-0.6, 0.8, 0], [0.57735, 0.57735, -0.57735], [1, 0, 0]].map(n => ({ tag: n.join(" "), n: n }));
        }
        function test_what_lies_on_a_surface_faces_as_it_does(data) {
            const code = examples().find(c => c.includes("Pond")).replace("vector3d(0, 0.89443, 0.44721)", "vector3d(" + data.n.join(", ") + ")");
            const pond = Qt.createQmlObject(code, room([]), Qt.resolvedUrl("../parts/Example.qml")), n = Qt.vector3d(...data.n);
            compare(pond.n, n);
            verify(pond.up.minus(n).length() < 0.001, pond.up);
            verify(pond.position.minus(Qt.vector3d(120, 43, -40)).minus(n.times(1.5)).length() < 0.001);
            // And the front of what hangs on a wall
            pond.rotation = Qt.quaternion(1, 0, 0, 0);
            pond.eulerRotation.y = Math.atan2(n.x, n.z) * 180 / Math.PI;
            if (n.y === 0) verify(pond.forward.plus(n).length() < 0.001, pond.forward);
            pond.destroy();
            wait(0);
        }
        function test_there_is_an_example_for_everything() {
            const all = examples().join("\n");
            for (const what of ["#Cube", "#Sphere", "#Cylinder", "#Cone", "Box3D", "Poly3D", "Line3D", "Sign", "NumberAnimation",
                                "FrameAnimation", "DynamicRigidBody", "PushButton", "Toggle", "Slide", "Carry", "Sound3D", "Gauge", "Plot2D",
                                "Limb3D", "ProceduralMesh"])
                verify(all.includes(what + (what[0] === "#" ? '"' : " ")), what);
        }

        // The example an animal is copied from (#803): its soles are level and on the
        // floor within a centimetre, and it goes as far as its feet push
        function test_the_dog_walks_on_the_floor() {
            const dog = Qt.createQmlObject(examples().find(c => c.includes('"Dog"')), room([]), Qt.resolvedUrl("../parts/Dog.qml"));
            const legs = ["Left front leg", "Right front leg", "Left hind leg", "Right hind leg"].map(name => find(dog, name));
            const sole = leg => leg.mapPositionToScene(leg.joints[3]);
            const head = find(dog, "Head"), nose = find(dog, "Nose");
            for (let phase = 0; phase < 7; phase += 0.1) {
                dog.phase = phase;
                const before = legs.map(sole);
                dog.phase = phase + 0.01;
                const after = legs.map(sole), stands = legs.filter(leg => leg.knee === 0);
                verify(stands.length >= 2, "two on the floor at " + phase);
                legs.forEach((leg, i) => {
                    verify(after[i].y > -1, leg.objectName + " is in the floor at " + phase + ": " + after[i].y);
                    verify(Qt.vector3d(0, 1, 0).minus(leg.turns[3].times(Qt.vector3d(0, 1, 0))).length() < 0.001, "level");
                    if (!stands.includes(leg)) return;
                    verify(after[i].y < 1, leg.objectName + " is over the floor at " + phase + ": " + after[i].y);
                });
                fuzzyCompare(nose.position.z, head.joints[4].z + 5, 0.001);
            }
            // Over a whole step it goes as far as its foot goes back below it
            dog.phase = Math.PI / 2;
            const foot = legs[0].joints[3].z, gone = dog.gone;
            dog.phase = Math.PI * 3 / 2;
            fuzzyCompare(dog.gone - gone, foot - legs[0].joints[3].z, 1);
            verify(dog.gone - gone > 30);
            dog.destroy();
            wait(0);
        }

        // Its front is where the light and the eye expect it, or it is not seen
        function test_a_computed_surface_shows_its_front() {
            const hills = Qt.createQmlObject(examples().find(c => c.includes("Hillside")), room([]), Qt.resolvedUrl("../parts/Hills.qml"));
            const mesh = find(hills, "Hillside").geometry.mesh;
            compare(mesh.positions.length, 41 * 41);
            compare(mesh.indexes.length, 40 * 40 * 6);
            for (let t = 0; t < mesh.indexes.length; t += 3) {
                const [a, b, c] = [0, 1, 2].map(k => mesh.positions[mesh.indexes[t + k]]);
                const front = b.minus(a).crossProduct(c.minus(a));
                verify(front.y > 0 && front.dotProduct(mesh.normals[mesh.indexes[t]]) > 0, "triangle " + t / 3);
            }
            hills.destroy();
            wait(0);
        }

        function test_what_falls_lands_on_the_floor() {
            const r = room([]);
            const tower = Qt.createQmlObject(examples().find(c => c.includes("component Block")), r,
                                             Qt.resolvedUrl("../parts/Tower.qml"));
            const ball = find(tower, "Ball");
            tryVerify(() => ball.position.y < 100, 5000);
            wait(1500);
            // Not in one picture alone: as it bounces it can be in the floor for one
            tryVerify(() => ball.position.y > 10, 1000);
            tower.destroy();
            wait(0);
        }

        // ------------------------------------------------ what sounds

        function frogIn(room) {
            const file = Qt.createComponent(Qt.resolvedUrl("parts/Frog.qml"));
            compare(file.errorString(), "");
            const frog = file.createObject(room);
            verify(frog);
            return frog;
        }

        function test_a_sound_goes_on_or_is_played_once() {
            const r = room(["Frog"]), frog = r.parts.Frog;
            verify(frog.hum.sounding);
            verify(!frog.croak.sounding);
            const hands = handsOn(frog.button);
            hands.take("mouse", eye, towards(0, 0, 0));
            hands.letGo("mouse");
            verify(frog.croak.sounding, "from a button");
            tryVerify(() => !frog.croak.sounding, 5000);
            wait(700);
            verify(frog.hum.sounding, "longer than its recipe lasts");
            frog.hum.play();
            verify(frog.hum.sounding);
            frog.hum.on = false;
            verify(!frog.hum.sounding);
            frog.hum.on = true;
            verify(frog.hum.sounding);
        }

        function test_in_a_window_it_is_heard_from_its_place() {
            const s = createTemporaryObject(sandboxComponent, top);
            const frog = frogIn(s.room);
            const stand = (x, z, turned) => { s.yaw = 0; s.pitch = 0; s.walker.placeHead(Qt.vector3d(x, 0, z), turned); };
            frog.position = Qt.vector3d(0, 165, 0);
            stand(0, 300, 0);
            tryVerify(() => frog.hum.loudness > 0 && Math.abs(frog.hum.pan) < 0.01, 1000);
            let before = frog.hum.loudness;
            for (const z of [200, 120]) {
                stand(0, z, 0);
                tryVerify(() => frog.hum.loudness > before + 0.05, 1000, "nearer is louder, at " + z);
                before = frog.hum.loudness;
            }
            stand(-300, 0, 0);
            tryVerify(() => frog.hum.pan > 0.95, 1000, "I am to the left of it");
            stand(300, 0, 0);
            tryVerify(() => frog.hum.pan < -0.95, 1000);
            s.yaw = 90;
            tryVerify(() => Math.abs(frog.hum.pan) < 0.05, 1000, "I look at it");
            frog.position = Qt.vector3d(300, 165, -300);
            tryVerify(() => frog.hum.pan > 0.95, 1000, "it has gone to my right");
            stand(2000, 0, 0);
            tryCompare(frog.hum, "loudness", 0, 1000);
            frog.destroy();
            wait(0);
        }

        // As XrStage takes a scene over, see below
        function test_in_a_headset_it_is_heard_from_its_place() {
            const r = room([]);
            const headset = createTemporaryObject(headsetComponent, scene);
            const frog = frogIn(r);
            wait(100);
            compare(frog.hum.loudness, 0, "nobody is here yet");
            r.parent = headset;
            // The head is at 5, 160, 250, see headsetComponent
            frog.position = Qt.vector3d(-300, 160, 250);
            tryVerify(() => frog.hum.pan < -0.95 && frog.hum.loudness > 0.3, 1000);
            const off = frog.hum.loudness;
            headset.head.eulerRotation = Qt.vector3d(0, 90, 0);
            tryVerify(() => Math.abs(frog.hum.pan) < 0.05, 1000, "the head turned");
            headset.locomotion.origin.eulerRotation = Qt.vector3d(0, 90, 0);
            tryVerify(() => frog.hum.pan > 0.95, 1000, "and the room with it");
            frog.position = Qt.vector3d(-100, 160, 250);
            tryVerify(() => frog.hum.loudness > off + 0.1, 1000);
            r.parent = scene;
            frog.destroy();
            wait(0);
        }

        function test_it_is_quiet_while_somebody_speaks() {
            const s = createTemporaryObject(sandboxComponent, top);
            const frog = frogIn(s.room);
            tryVerify(() => frog.hum.loudness > 0, 1000);
            const recorder = createTemporaryObject(recorderComponent, top);
            verify(recorder.start());
            compare(frog.hum.loudness, 0);
            verify(frog.hum.sounding);
            recorder.cancel();
            verify(frog.hum.loudness > 0);
            frog.destroy();
            wait(0);
        }

        function test_a_mistake_in_a_sound_is_told() {
            ignoreWarning(/empty-room: a sound is silent - .*lenght/);
            const r = room(["RedBall", "Hoarse"]);
            compare(Object.keys(r.parts), ["RedBall", "Hoarse"], "the thing stands there");
            compare(r.mistakes.length, 0);
            tryVerify(() => r.silent.length === 1);
            compare(r.silent[0].name, "Hoarse");
            const names = [];
            const look = node => { if (node.objectName) names.push(node.objectName); for (const c of node.children) look(c); };
            look(r);
            const told = names.filter(n => n.startsWith("Mistake in Hoarse: sound: "));
            compare(told.length, 1, names.join(", "));
            verify(told[0].includes("lenght") && told[0].length <= 100, told[0]);
            const voice = r.parts.Hoarse.voice;
            verify(!voice.sounding);
            voice.field = "length";
            verify(voice.sounding, "it begins as soon as it can");
            tryVerify(() => r.silent.length === 0);
        }

        function test_a_recipe_that_is_none_is_told_data() {
            return [
                { tag: "without round brackets", name: "Brackets", says: /round brackets/ },
                { tag: "a list", name: "List", says: /round brackets/ },
                { tag: "none at all", name: "Mute", says: /no recipe/ },
            ];
        }
        function test_a_recipe_that_is_none_is_told(data) {
            ignoreWarning(/empty-room: a sound is silent - /);
            const r = room([data.name]);
            tryVerify(() => r.silent.length === 1);
            compare(r.silent[0].name, data.name);
            verify(data.says.test(r.silent[0].reason), r.silent[0].reason);
        }

        // ------------------------------------------------ by hand

        // Hands whose ray meets the first model of a handle
        function handsOn(handle, at) {
            const hit = { objectHit: firstModel(handle), scenePosition: at || handle.scenePosition };
            return createTemporaryObject(handsComponent, top, { cast: () => hit });
        }
        readonly property vector3d eye: Qt.vector3d(0, 9, 100)
        function towards(x, y, z) { return Qt.vector3d(x, y, z).minus(eye).normalized(); }

        function test_a_button_and_a_switch() {
            const button = createTemporaryObject(buttonComponent, scene);
            let hands = handsOn(button);
            verify(hands.take("mouse", eye, towards(0, 0, 0)));
            verify(button.held);
            verify(!handsOn(button).take("left", eye, towards(0, 0, 0)), "one hand at a time");
            hands.letGo("mouse");
            verify(!button.held);
            compare(button.clicks, 1);
            button.usable = false;
            verify(!hands.take("mouse", eye, towards(0, 0, 0)));

            const toggle = createTemporaryObject(toggleComponent, scene);
            hands = handsOn(toggle);
            for (const on of [true, false]) {
                hands.take("mouse", eye, towards(0, 0, 0));
                hands.letGo("mouse");
                compare(toggle.on, on);
            }
        }

        function test_a_slide_follows_the_hand_data() {
            return [ { tag: "as it stands", turn: 0 }, { tag: "turned to the side", turn: 90 } ];
        }
        function test_a_slide_follows_the_hand(data) {
            const holder = Qt.createQmlObject("import QtQuick3D; Node {}", scene);
            holder.eulerRotation = Qt.vector3d(0, data.turn, 0);
            const slide = createTemporaryObject(slideComponent, holder, { value: 5 });
            const hands = handsOn(slide);
            const inScene = p => holder.mapPositionToScene(p);
            const from = inScene(Qt.vector3d(0, 60, 100));
            const to = x => inScene(Qt.vector3d(x, 9, 0)).minus(from).normalized();
            verify(hands.take("mouse", from, to(4)));
            compare(slide.value, 5, "taken beside its middle it does not jump");
            hands.move("mouse", from, to(24));
            fuzzyCompare(slide.value, 7, 0.01);
            hands.move("mouse", from, to(500));
            compare(slide.value, 10);
            slide.step = 2.5;
            hands.move("mouse", from, to(-20));
            compare(slide.value, 2.5);
            hands.letGo("mouse");
            hands.move("mouse", from, to(50));
            compare(slide.value, 2.5, "let go");
            holder.destroy();
        }

        function test_something_is_carried() {
            const thing = createTemporaryObject(carryComponent, scene, { position: Qt.vector3d(0, 50, 0) });
            const hands = handsOn(thing, Qt.vector3d(0, 59, 0));
            const from = Qt.vector3d(0, 59, 200);
            hands.take("mouse", from, Qt.vector3d(0, 0, -1));
            hands.move("mouse", from, Qt.vector3d(1, 0, 0));
            compare([thing.position.x, thing.position.y, thing.position.z].map(Math.round), [200, 50, 200]);
            hands.move("mouse", from, Qt.vector3d(0, -1, 0));
            compare(thing.position.y, 0, "not through the floor");
        }

        function test_a_box_that_falls_is_picked_up_and_dropped() {
            const r = room([]);
            const tower = Qt.createQmlObject(examples().find(c => c.includes("component Block")), r,
                                             Qt.resolvedUrl("../parts/Tower.qml"));
            const block = find(tower, "Upper block"), grip = Array.from(block.children).find(c => c.isHandle);
            wait(200);
            const at = block.scenePosition.plus(Qt.vector3d(0, 0, 0)), hands = handsOn(grip, at);   // a value, not where it is later
            const from = at.plus(Qt.vector3d(0, 0, 200)), ahead = Qt.vector3d(0, 0, -1);
            hands.take("mouse", from, ahead);
            hands.move("mouse", from.plus(Qt.vector3d(150, 60, 0)), ahead);
            tryVerify(() => block.position.y > at.y + 50 && block.position.x > at.x + 140, 5000);
            hands.letGo("mouse");
            // Both at once: where it lands it can be in the floor for a picture
            tryVerify(() => block.position.y > 14 && block.position.y < 17, 5000);
            verify(block.position.x > at.x + 100, String(block.position));
            tower.destroy();
            wait(0);
        }

        // As XrStage takes a scene over: the room moves into the headset's view
        function test_in_a_headset_the_trigger_operates() {
            const r = room([]);
            compare(r.headset, null);
            const headset = createTemporaryObject(headsetComponent, scene);
            r.parent = headset;
            compare(r.headset, headset);
            const slide = createTemporaryObject(slideComponent, r, { value: 5 });
            headset.answer = { objectHit: firstModel(slide), scenePosition: slide.scenePosition };
            headset.rightHand.position = Qt.vector3d(0, 9, 100);
            headset.triggerPressed("right");
            verify(slide.held);
            headset.rightHand.eulerRotation = Qt.vector3d(0, -Math.atan(0.2) * 180 / Math.PI, 0);
            tryVerify(() => Math.abs(slide.value - 7) < 0.05, 2000);
            headset.triggerReleased("right");
            verify(!slide.held);

            headset.laser.object = r.floor;
            headset.laser.position = Qt.vector3d(60, 0, 20);
            headset.laser.moved();
            compare(r.floor.objectName, "Floor at x 60, z 20, asked from x 5, z 250");
            r.parent = scene;
            compare(r.headset, null);
        }
    }
}
