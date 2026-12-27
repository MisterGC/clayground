// LabelBatch3D fragment shader for labels with a pill.
// The pill is a rounded-rect SDF in its base-px local space, the text the SDF
// atlas as in label_batch.frag. Both unlit, straight-alpha blend. Uniforms:
//   pillColor  = fill rgba
//   pillRadius = corner radius in base px
//   atlasTex   = R8 SDF atlas (sampler)
//   haloColor  = halo rgba
//   haloWidth  = halo band in SDF units past the 0.5 edge (0 = no halo)
//   labelOpacity = batch-wide opacity multiplier
//   writesDepth  = 1 when the label writes depth

VARYING vec2 vUV;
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

    float d = texture(atlasTex, vUV).r;
    float aa = max(fwidth(d), 0.001);
    float textCov = smoothstep(0.5 - aa, 0.5 + aa, d);
    float haloCov = 0.0;
    if (haloWidth > 0.0) {
        float edge = 0.5 - haloWidth;
        haloCov = smoothstep(edge - aa, edge + aa, d);
    }
    vec4 textInk = vec4(mix(haloColor.rgb, vColor.rgb, textCov),
                        max(textCov * vColor.a, haloCov * haloColor.a));

    vec4 ink = vText > 0.5 ? textInk : pillInk;
    ink.a *= vOpacity * labelOpacity;

    // Only what is seen may write depth; of a soft edge that is the firm part
    if (writesDepth > 0.5 && ink.a < 0.1)
        discard;

    FRAGCOLOR = ink;
}
