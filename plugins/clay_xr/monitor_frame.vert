// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The frame of the still screen, vertex shader (#706).
VARYING vec3 tint;

void MAIN()
{
    // Lit from above and a little from ahead, in the monitor's own space: no
    // light of the scene moves over it while everything else stands still.
    float lit = 0.62 + 0.38 * NORMAL.y + 0.25 * max(NORMAL.z, 0.0);
    tint = COLOR.a < 0.5 ? COLOR.rgb : COLOR.rgb * lit;
    vec4 clip = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
    // In front of the picture, which is in front of the cover and of the room
    // (monitor_screen.vert): seen from the side the near bar covers its edge.
    clip.z = clip.w * (NEAR_CLIP_VALUE + 2.5e-7);
    POSITION = clip;
}
