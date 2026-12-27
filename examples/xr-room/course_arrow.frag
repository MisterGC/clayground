// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The arrow on the still screen, fragment shader.
//
// Uniforms exposed from the CustomMaterial
// - vec4 tint      // the mark's colour, where the mesh has an alpha of 0
// - float fade     // 0..1, how far a teleport has faded to black
VARYING vec4 paint;

void MAIN()
{
    vec3 color = paint.a < 0.5 ? tint.rgb : paint.rgb;
    FRAGCOLOR = vec4(color * (1.0 - fade), 1.0);
}
