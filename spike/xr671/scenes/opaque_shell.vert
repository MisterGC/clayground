// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): comfort_vignette.vert unchanged - the cover at the near
// end of the depth range.
VARYING vec3 dirOut;
void MAIN()
{
    dirOut = VERTEX;
    vec4 clip = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
    clip.z = clip.w * (NEAR_CLIP_VALUE + 1.0e-6);
    POSITION = clip;
}
