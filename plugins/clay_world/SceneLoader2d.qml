// (c) Clayground Contributors - MIT License, see "LICENSE" file

/*!
    \qmltype SceneLoader2d
    \inqmlmodule Clayground.World
    \brief Scene loader specialized for 2D worlds.

    SceneLoader2d extends SceneLoaderBase with 2D-specific handling for
    rectangles, polygons, and Z-coordinate management for ClayWorld2d.

    \sa SceneLoaderBase, ClayWorld2d
*/
import QtQuick
import Box2D

SceneLoaderBase {
    /*!
        \qmlproperty real SceneLoader2d::baseZCoord
        \brief Base Z coordinate for loaded entities.
    */
    property real baseZCoord: 0

    /*!
        \qmlproperty real SceneLoader2d::lastZCoord
        \brief Last used Z coordinate, incremented for each entity.
    */
    property real lastZCoord: baseZCoord

    function _onBeginSpecifics(widthWu, heightWu) {
        world.viewPortCenterWuX = 0;
        world.viewPortCenterWuY = 0;
        world.xWuMax = widthWu;
        world.yWuMax = heightWu;
    }

    onEnd: _sourceProcessed = true;

    function box2dWorkaround(obj) {
        if (obj.bodyType !== Body.Static ) {
            // Box2D zeroes a body's velocities when it turns static, so the
            // toggle below would stop a body that already moves: one a
            // handler of mapEntityCreated set going, or one whose state a
            // reload brought back (#648). It gets them back afterwards.
            // A copy: a point read from a property is a reference to it, and
            // would read the zeroed velocity after the toggle.
            let keep = ("linearVelocity" in obj) && ("angularVelocity" in obj);
            let v = keep ? Qt.point(obj.linearVelocity.x, obj.linearVelocity.y) : null;
            let w = keep ? obj.angularVelocity : 0;
            let oldT = obj.bodyType;
            obj.bodyType = Body.Static;
            obj.bodyType = oldT;
            if (keep) {
                obj.linearVelocity = v;
                obj.angularVelocity = w;
            }
        }
    }

    function _mapEntityCreated(obj, groupId, cfg, svgId) {
        customInit(obj, cfg);
        _nameAfterSvgId(obj, svgId);
        entities.push(obj);
        let compStr = cfg[componentPropKey];
        world.mapEntityCreated(obj, groupId, compStr);
        box2dWorkaround(obj);
        // Named and set up only now: the world hands it the state a reload
        // kept under its name (#648).
        if (typeof world._mapEntityReady === "function") world._mapEntityReady(obj);
    }

    onPolygon: (id, points, fillColor, strokeColor, description) => {
        let cfg = _fetchBuilderCfg(fillColor, strokeColor, description);
        if (!cfg) {world.polygonLoaded(id, _currentGroupId(), points, fillColor, strokeColor, description); return;}
        let comp = fetchComp(cfg);
        let inc = comp.incubateObject(world.room, { canvas: world.canvas, vertices: points, z: ++lastZCoord });
        onIncubationInitiated(inc, _currentGroupId(), cfg, id)
    }

    onRectangle: (id, x, y, width, height, fillColor, strokeColor, description) => {
        let cfg = _fetchBuilderCfg(fillColor, strokeColor, description);
        if (!cfg) {world.rectangleLoaded(id, _currentGroupId(), x, y, width, height, fillColor, strokeColor, description); return;}
        let comp = fetchComp(cfg);
        var inc = comp.incubateObject(world.room, {xWu: x, yWu: y, z: ++lastZCoord, widthWu: width, heightWu: height});
        onIncubationInitiated(inc, _currentGroupId(), cfg, id);
    }

    onPolyline: (id, points, fillColor, strokeColor, description) => {
                    world.polylineLoaded(id, _currentGroupId(), points, fillColor, strokeColor, description);
                }

    onCircle: (id, x, y, radius, fillColor, strokeColor, description) => {
                  world.circleLoaded(id, _currentGroupId(), x, y, radius, fillColor, strokeColor, description);
              }
}

