// LabelBatch3D fragment shader for labels with a pill, after label_text.glsl.
// The pill is a rounded-rect SDF in its base-px local space, the text the SDF
// atlas. Both unlit, straight-alpha blend. Uniforms:
//   pillColor  = fill rgba
//   pillRadius = corner radius in base px
//   atlasTex   = R8 SDF atlas (sampler)
//   haloColor  = halo rgba
//   haloWidth  = halo band in SDF units past the 0.5 edge (0 = no halo)
//   labelOpacity = batch-wide opacity multiplier
//   writesDepth  = 1 when the label writes depth

VARYING vec2 vUV;
VARYING vec4 vCell;
VARYING vec4 vColor;
VARYING float vOpacity;
VARYING vec2 vLocal;
VARYING vec2 vHalf;
VARYING float vText;

void MAIN()
{
    float r = min(pillRadius, min(vHalf.x, vHalf.y));
    vec2 q = abs(vLocal) - (vHalf - vec2(r));
    float dist = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
    float edgePx = max(fwidth(dist), 1.0);
    vec4 pillInk = vec4(pillColor.rgb, pillColor.a * (1.0 - smoothstep(-edgePx, edgePx, dist)));

    vec4 textInk = labelText(atlasTex, vUV, vCell, vColor, haloColor, haloWidth);
    vec4 ink = vText > 0.5 ? textInk : pillInk;
    ink.a *= vOpacity * labelOpacity;

    // Only what is seen may write depth; of a soft edge that is the firm part
    if (writesDepth > 0.5 && ink.a < 0.1)
        discard;

    FRAGCOLOR = ink;
}
