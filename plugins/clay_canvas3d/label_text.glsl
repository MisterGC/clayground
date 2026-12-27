// What a pixel of a label's text is, from the SDF atlas: straight-alpha rgba.
// Shared by label_batch.frag and label_pill.frag (clay_compose_shader).
//
// The atlas is one distance per texel, half of it at the edge of a letter and
// 1/12 less with each texel further out (LabelGlyphAtlas, padding 6). As long as
// a pixel is smaller than a texel, one look at it is enough. A far letter is some
// seven pixels high, and a pixel then five texels wide and more: one look finds
// a stroke in one picture and misses it in the next, and the text shimmers when
// the head moves (#748). So the smaller the text, the more places of a pixel are
// looked at, and how much of it is covered is their average.

// How much of the letter and of its halo there is at a place. soft is half the
// width of the edge, in the atlas' distances.
vec2 labelCover(float d, float soft, float haloWidth)
{
    float text = smoothstep(0.5 - soft, 0.5 + soft, d);
    float edge = 0.5 - haloWidth;
    return vec2(text, haloWidth > 0.0 ? smoothstep(edge - soft, edge + soft, d) : 0.0);
}

// cell: the letter's box in the atlas (u0, v0, u1, v1). Beyond it are others.
vec4 labelText(sampler2D atlas, vec2 uv, vec4 cell, vec4 color, vec4 haloColor, float haloWidth)
{
    vec2 right = dFdx(uv), down = dFdy(uv);
    float d = texture(atlas, uv).r;
    vec2 cover = labelCover(d, max(fwidth(d), 0.001), haloWidth);

    vec2 size = vec2(textureSize(atlas, 0));
    float wide = max(length(right * size), length(down * size)); // of a pixel, in texels
    if (wide > 1.0) {
        int n = int(clamp(ceil(wide * 0.75), 2.0, 5.0));
        float soft = max(wide / float(n), 1.0) / 12.0;
        vec2 low = min(cell.xy, cell.zw), high = max(cell.xy, cell.zw);
        vec2 sum = vec2(0.0);
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                vec2 at = uv + right * ((float(x) + 0.5) / float(n) - 0.5)
                             + down * ((float(y) + 0.5) / float(n) - 0.5);
                if (all(greaterThanEqual(at, low)) && all(lessThanEqual(at, high)))
                    sum += labelCover(textureLod(atlas, at, 0.0).r, soft, haloWidth);
            }
        }
        cover = mix(cover, sum / float(n * n), clamp(wide - 1.0, 0.0, 1.0));
    }

    // The letter over its halo
    float text = cover.x * color.a;
    float halo = cover.y * haloColor.a * (1.0 - text);
    float all = text + halo;
    return vec4((color.rgb * text + haloColor.rgb * halo) / max(all, 0.0001), all);
}
