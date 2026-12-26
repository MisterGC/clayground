// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The laser pointer's beam and dot, fragment shader (#734).
//
// Uniforms exposed from the CustomMaterial
// - vec4 tint           // the pointer's colour
// - float rim           // 1: a white rim, so the dot shows on its own colour
// - vec3 eye            // where it is looked at from, in the scene
// - vec4 coverColor     // the colour a teleport fades to
// - float fade          // 0..1, how far it has
VARYING vec3 normalOut;
VARYING vec3 placeOut;

void MAIN()
{
    float facing = dot(normalize(normalOut), normalize(eye - placeOut));
    vec3 color = mix(tint.rgb, vec3(1.0), rim * step(facing, 0.6));
    FRAGCOLOR = vec4(mix(color, coverColor.rgb, fade), 1.0);
}
