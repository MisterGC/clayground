// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The still screen of XrScene, fragment shader (#706).
//
// Uniforms exposed from the CustomMaterial
// - sampler2D picture   // what the second view drew
// - vec4 coverColor     // the colour a teleport fades to
// - float fade          // 0..1, how far it has
VARYING vec2 uvOut;

void MAIN()
{
    // A view's picture starts with its bottom row on OpenGL, the Quest's
    // default, and with its top row on the others. Qt turns it round for the
    // window, not for a material.
    vec2 at = FRAMEBUFFER_Y_UP > 0.0 ? uvOut : vec2(uvOut.x, 1.0 - uvOut.y);
    vec3 color = texture(picture, at).rgb;
    FRAGCOLOR = vec4(mix(color, coverColor.rgb, fade), 1.0);
}
