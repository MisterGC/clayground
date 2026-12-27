// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The corners of an instanced one for flat.frag, and the way each side faces:
// nothing in the hall is turned, so it is the same in the scene as in the shape.

VARYING vec3 facing;

void MAIN()
{
    facing = NORMAL;
    POSITION = INSTANCE_MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
}
