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
    POSITION = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
}
