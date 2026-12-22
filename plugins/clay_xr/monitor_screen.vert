// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The still screen of XrScene, vertex shader (#706).
VARYING vec2 uvOut;

void MAIN()
{
    uvOut = UV0;
    vec4 clip = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
    // Just in front of ComfortVignette3D's cover, which dims the room and is
    // itself in front of everything (comfort_vignette.vert). The screen is
    // solid and drawn first, so the cover leaves it bright, and a wall nearer
    // than the screen does not cut into it.
    clip.z = clip.w * (NEAR_CLIP_VALUE + 5.0e-7);
    POSITION = clip;
}
