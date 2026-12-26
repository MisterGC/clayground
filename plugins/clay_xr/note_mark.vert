// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The marks of all notes, vertex shader (#735). They are one mesh, so that some
// hundred of them are one draw call. A mark is larger the further away it is, to
// be found across a hall; that is done here, or the mesh would be made anew
// on every step of the person.
//
// Attributes, given a meaning of their own
// - VERTEX              // from the place of its note
// - NORMAL              // that place, in the scene
// - UV0.x               // the note's id, -1 for one that is being written
//
// Uniforms exposed from the CustomMaterial
// - vec3 eye            // where it is looked at from, in the scene
// - float apart         // up to this far away it is as large as it is
// - float pointed       // the id of the note the beam is on
VARYING vec3 shadeOut;
VARYING float brightOut;

void MAIN()
{
    float size = max(1.0, distance(eye, NORMAL) / apart);
    shadeOut = COLOR.rgb;
    brightOut = abs(UV0.x - pointed) < 0.5 || UV0.x < 0.0 ? 1.0 : 0.0;
    POSITION = MODELVIEWPROJECTION_MATRIX * vec4(NORMAL + VERTEX * size, 1.0);
}
