// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): pixel work on purpose - "turns" loop turns per pixel.
VARYING vec2 uv;
void MAIN()
{
    float v = 0.0;
    int n = int(turns);
    for (int i = 0; i < n; ++i)
        v += sin(uv.x * 37.0 + float(i) * 0.13) * cos(uv.y * 23.0 - float(i) * 0.07);
    FRAGCOLOR = vec4(0.35 + 0.05 * sin(v), 0.3, 0.32, 1.0);
}
