// LabelBatch3D vertex shader for labels with a pill.
// One instance per label: quad 0 of the mesh is the pill, the quads after it are
// its glyphs. They are one draw call on purpose. As two, both writing depth, a
// Quest 3 left out whole triangles of the second one, tile by tile (#748). Here
// nothing writes depth: an instance's triangles are drawn in the order of the
// mesh, and Qt sorts the labels from far to near.
// VERTEX: x 0..1, y -1..+1, z = number of the quad.
// Instance decode (see LabelBatchInstancing):
//   translation (M*(0,0,0,1)) = anchor world position
//   col0 (M*(1,0,0,0))        = (pillCenterX, pillCenterY, size)  base px, y-up
//   col2 (M*(0,0,1,0))        = (unused, pillW, pillH)
//   INSTANCE_DATA             = (first glyph, opacity, number of glyphs, unused)
// glyphBoxes holds two texels a glyph, 1024 in a row:
//   (offX, offY, glyphW, glyphH) in base px and (u0, v0, u1, v1), v0 = top
// Uniforms mirror label_batch.vert (viewportSize, baseSize, sizeMode,
// orientationMode, minViewAngle, depthBias).
//   writesDepth = 1 when the label writes depth, see LabelBatch3D

VARYING vec2 vUV;
VARYING vec4 vCell; // the glyph in the atlas
VARYING vec4 vColor;
VARYING float vOpacity;
VARYING vec2 vLocal; // base-px offset from the pill center
VARYING vec2 vHalf;  // half extents in base px
VARYING float vText; // 0 on the pill, 1 on a glyph

void MAIN()
{
    vec2 corner = vec2(VERTEX.x, VERTEX.y * 0.5 + 0.5); // 0..1

    mat4 M = INSTANCE_MODEL_MATRIX;
    vec3 anchor = (M * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
    vec3 c0 = (M * vec4(1.0, 0.0, 0.0, 0.0)).xyz; // cx, cy, size
    vec3 c2 = (M * vec4(0.0, 0.0, 1.0, 0.0)).xyz; // -, pillW, pillH

    int quad = int(VERTEX.z + 0.5);
    vColor = INSTANCE_COLOR;
    vOpacity = INSTANCE_DATA.y;
    vHalf = 0.5 * c2.yz;
    vLocal = (corner - 0.5) * c2.yz;
    vText = quad > 0 ? 1.0 : 0.0;
    vUV = vec2(0.0);
    vCell = vec4(0.0);

    vec2 l = c0.xy + vLocal;
    if (quad > 0) {
        int texel = 2 * (int(INSTANCE_DATA.x + 0.5) + quad - 1);
        vec4 box = texelFetch(glyphBoxes, ivec2(texel % 1024, texel / 1024), 0);
        vec4 uv = texelFetch(glyphBoxes, ivec2(texel % 1024 + 1, texel / 1024), 0);
        l = box.xy + corner * box.zw;
        vCell = uv;
        vUV = vec2(mix(uv.x, uv.z, corner.x), mix(uv.w, uv.y, corner.y));
    }

    float k = c0.z / max(baseSize, 1.0);

    vec4 clipPos;
    vec3 place = anchor;
    if (sizeMode < 0.5) {
        vec4 clipA = VIEWPROJECTION_MATRIX * vec4(anchor, 1.0);
        clipPos = clipA;
        clipPos.xy += l * k * (2.0 / viewportSize) * clipA.w;
    } else {
        if (orientationMode >= 0.5) {
            place = anchor + vec3(l.x * k, 0.0, -l.y * k);
        } else {
            // Not smaller to the eye than this
            k = max(k, tan(radians(minViewAngle)) * distance(CAMERA_POSITION, anchor) / max(baseSize, 1.0));
            vec3 toCam = normalize(CAMERA_POSITION - anchor);
            vec3 right = cross(vec3(0.0, 1.0, 0.0), toCam);
            float rl = length(right);
            right = rl > 1e-5 ? right / rl : vec3(1.0, 0.0, 0.0);
            vec3 up = cross(toCam, right);
            place = anchor + right * (l.x * k) + up * (l.y * k);
        }
        clipPos = VIEWPROJECTION_MATRIX * vec4(place, 1.0);
    }

    // Text that is tested against the depth of its own pill gets the depth of a
    // place nearer to the camera, by 2 % of the way. A fixed step of the depth
    // range was less than one pixel is worth, near and from the side (#736).
    if (writesDepth > 0.5 && quad > 0) {
        vec4 nearer = VIEWPROJECTION_MATRIX * vec4(mix(place, CAMERA_POSITION, 0.02), 1.0);
        clipPos.z = nearer.z / nearer.w * clipPos.w;
    }
    // Above what the label lies on, as in label_batch.vert
    clipPos.z -= (0.00005 + depthBias) * clipPos.w;

    // A shorter label than the longest has quads to spare
    if (quad > int(INSTANCE_DATA.z + 0.5))
        clipPos = vec4(0.0, 0.0, 0.0, 1.0);
    POSITION = clipPos;
}
