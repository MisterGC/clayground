// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// ComfortVignette3D vertex shader. The shell is a sphere centred on the eye,
// so a point on it in the shell's own space is also the direction from the
// eye to it - the fragment shader measures the angle off the view axis from
// that, whatever the sphere's tessellation.
VARYING vec3 dirOut;

void MAIN()
{
    dirOut = VERTEX;
    vec4 clip = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
    // The cover is drawn at the near end of the depth range, whatever the
    // shell's radius: a wall nearer to the eye than the shell - one walked
    // along at the body's radius - would otherwise draw over it, at the side
    // of the view where the cover matters most, and with a small clipNear
    // the near plane would cut the shell in the corners of a wide view.
    // Clip-space depth starts at NEAR_CLIP_VALUE * w: -w on OpenGL, 0 on the
    // other backends; a millionth of w past it is in front of everything.
    clip.z = clip.w * (NEAR_CLIP_VALUE + 1.0e-6);
    POSITION = clip;
}
