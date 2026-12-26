// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The laser pointer's beam and dot, vertex shader (#734).
//
// Uniforms exposed from the CustomMaterial
// - float spread        // how much wider the beam is at its far end
// - float depth         // 0: where it is; else drawn there, near the eye
VARYING vec3 normalOut;
VARYING vec3 placeOut;

void MAIN()
{
    // Qt's cylinder is 100 long, its upper end the far one here. The dot has
    // a spread of 1.
    vec3 p = VERTEX;
    p.xz *= mix(1.0, spread, clamp(p.y / 100.0 + 0.5, 0.0, 1.0));
    normalOut = mat3(MODEL_MATRIX) * NORMAL;
    placeOut = (MODEL_MATRIX * vec4(p, 1.0)).xyz;
    vec4 clip = MODELVIEWPROJECTION_MATRIX * vec4(p, 1.0);
    // While the still screen shows, the room is behind the cover that dims it
    // (comfort_vignette.vert) and the screen in front of that one
    // (monitor_screen.vert).
    if (depth > 0.0)
        clip.z = clip.w * (NEAR_CLIP_VALUE + depth);
    POSITION = clip;
}
