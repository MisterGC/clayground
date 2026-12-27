// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The arrow on the still screen, vertex shader. XrScene draws that screen in
// front of the whole scene; this is a little nearer still.
VARYING vec4 paint;

void MAIN()
{
    paint = COLOR;
    vec4 clip = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
    clip.z = clip.w * (NEAR_CLIP_VALUE + 2.5e-7);
    POSITION = clip;
}
