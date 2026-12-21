// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): a hard-edged, opaque cover outside holeAngle. Opaque and
// writing depth at the near plane, so everything behind it fails the depth
// test; inside the hole it discards.
VARYING vec3 dirOut;
void MAIN()
{
    vec3 d = normalize(dirOut);
    float angle = degrees(acos(clamp(-d.z, -1.0, 1.0)));
    if (angle < holeAngle)
        discard;
    FRAGCOLOR = vec4(0.0, 0.0, 0.0, 1.0);
}
