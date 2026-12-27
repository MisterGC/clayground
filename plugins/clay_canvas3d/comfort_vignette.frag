// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// ComfortVignette3D fragment shader: clear inside the hole, covered outside
// it, with a soft edge between.
//
// Uniforms exposed from the CustomMaterial
// - float holeAngle      // degrees off the view axis where the edge is half covered
// - float feather        // degrees over which the edge goes from clear to covered
// - vec4 coverColor      // the cover
// - float fade           // 0..1, how far the whole view is covered, the hole too
// - float gridLook       // 1 draws the grid on the cover, 0 plain
// - vec4 gridColor       // the grid lines; alpha is how faint they are
// - float gridCells      // grid cells along one face of the grid's cube
// - vec4 gridRotation    // quaternion (x, y, z, w): shell space -> the grid's rest frame
VARYING vec3 dirOut;

vec3 rotateByQuat(vec4 q, vec3 v)
{
    vec3 t = 2.0 * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}

void MAIN()
{
    vec3 d = normalize(dirOut);
    // The camera, and with it the shell, looks down -Z.
    float angle = degrees(acos(clamp(-d.z, -1.0, 1.0)));
    float cover = smoothstep(holeAngle - feather * 0.5, holeAngle + feather * 0.5, angle);

    vec3 color = coverColor.rgb;
    if (gridLook > 0.5) {
        // The grid lies on a cube around the eye that stands still in the
        // rest frame - the room the person stands in - so moving and turning
        // by stick do not move it, and only real head movement does. A cube
        // rather than lines of latitude: no pole where the lines bunch up.
        vec3 r = rotateByQuat(gridRotation, d);
        vec3 a = abs(r);
        vec2 uv;
        if (a.x >= a.y && a.x >= a.z)
            uv = r.yz / a.x;
        else if (a.y >= a.z)
            uv = r.xz / a.y;
        else
            uv = r.xy / a.z;
        vec2 g = (uv * 0.5 + 0.5) * gridCells;
        // Distance to the nearest line in pixels, so the lines keep one
        // weight however near or wide the view.
        vec2 px = abs(fract(g - 0.5) - 0.5) / max(fwidth(g), vec2(1e-6));
        float line = clamp(1.5 - min(px.x, px.y), 0.0, 1.0);
        color = mix(color, gridColor.rgb, line * gridColor.a);
    }
    // The fade is a plain layer over the cover, not a stronger cover: that
    // would draw the grid into the hole while a teleport fades.
    float under = cover * coverColor.a * (1.0 - fade);
    float alpha = under + fade;
    color = (color * under + coverColor.rgb * fade) / max(alpha, 1.0e-6);
    FRAGCOLOR = vec4(color, alpha);
}
