// LabelBatch3D glyph fragment shader, after label_text.glsl.
// Unlit SDF text with an optional halo.
// Material uniforms:
//   atlasTex   = R8 SDF atlas (sampler)
//   haloColor  = halo rgba
//   haloWidth  = halo band in SDF units past the 0.5 edge (0 = no halo)
//   labelOpacity = batch-wide opacity multiplier

VARYING vec2 vUV;
VARYING vec4 vCell;
VARYING vec4 vColor;
VARYING float vOpacity;

void MAIN()
{
    vec4 ink = labelText(atlasTex, vUV, vCell, vColor, haloColor, haloWidth);
    float a = ink.a * vOpacity * labelOpacity;
    if (a < 0.003)
        discard;

    FRAGCOLOR = vec4(ink.rgb, a);
}
