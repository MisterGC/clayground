// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The marks of all notes, fragment shader (#735).
//
// Uniforms exposed from the CustomMaterial
// - vec4 tint           // the notes' colour
VARYING vec3 shadeOut;
VARYING float brightOut;

void MAIN()
{
    FRAGCOLOR = vec4(mix(tint.rgb, vec3(1.0), brightOut) * shadeOut, 1.0);
}
