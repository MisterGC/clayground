# surfaces

A curved surface worked out by a formula, that stands still: hills, a crater, a shell, a vase, a sail.

It is Qt's `ProceduralMesh`. Write one function that says where the point at `u` and `v` is, both from 0 to 1, and keep
the rest as it is here. `u` runs to the right and `v` upwards for somebody who looks at the front. From behind it is
not seen: exchange `u` and `v` when it shows its wrong side, or give the material `cullMode: Material.NoCulling`.

40 by 40 is smooth, and more than 100 by 100 takes long. It is worked out once, so do not let `point` depend on
something that moves.

```qml
import QtQuick
import QtQuick3D
import QtQuick3D.Helpers

Node {
    objectName: "Vase"

    Model {
        objectName: "Vase wall"
        pickable: true
        materials: PrincipledMaterial { baseColor: "#3a8f8a"; roughness: 0.3; cullMode: Material.NoCulling }
        geometry: ProceduralMesh {
            // Around at u, and from the foot to the rim at v
            function point(u, v) {
                const radius = 25 + 12 * Math.sin(v * 5), turn = u * 2 * Math.PI;
                return Qt.vector3d(Math.sin(turn) * radius, v * 100, Math.cos(turn) * radius);
            }
            readonly property var mesh: {
                const across = 40, up = 40, positions = [], normals = [], indexes = [];
                for (let j = 0; j <= up; ++j) {
                    for (let i = 0; i <= across; ++i) {
                        const u = i / across, v = j / up, d = 0.001;
                        positions.push(point(u, v));
                        normals.push(point(u + d, v).minus(point(u - d, v))
                                     .crossProduct(point(u, v + d).minus(point(u, v - d))).normalized());
                        if (i < across && j < up) {
                            const a = j * (across + 1) + i, b = a + across + 1;
                            indexes.push(a, a + 1, b + 1, a, b + 1, b);
                        }
                    }
                }
                return { positions: positions, normals: normals, indexes: indexes };
            }
            positions: mesh.positions
            normals: mesh.normals
            indexes: mesh.indexes
        }
    }
}
```
