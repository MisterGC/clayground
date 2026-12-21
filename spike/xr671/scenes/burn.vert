// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): hands the texture coordinate to burn.frag.
VARYING vec2 uv;
void MAIN()
{
    uv = UV0;
    POSITION = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
}
