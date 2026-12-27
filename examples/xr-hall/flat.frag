// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Light from above and a little from the front, worked out here: it stands
// still, and a headset has little time for a picture.
//
//   tint     the colour
//   encode   1 where the pixels are taken as sRGB, a window and a Quest; 0 where
//            the hardware turns linear colours into that, see XrScene.encodesColors

VARYING vec3 facing;

void MAIN()
{
    vec3 n = normalize(facing);
    vec3 color = tint.rgb * (0.68 + 0.22 * n.y + 0.10 * n.z);
    if (encode > 0.5) color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    FRAGCOLOR = vec4(color, 1.0);
}
