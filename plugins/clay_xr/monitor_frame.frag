// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The frame of the still screen, fragment shader (#706).
//
// Uniforms exposed from the CustomMaterial
// - vec4 coverColor     // the colour a teleport fades to
// - float fade          // 0..1, how far it has
VARYING vec3 tint;

void MAIN()
{
    FRAGCOLOR = vec4(mix(tint, coverColor.rgb, fade), 1.0);
}
