// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Hands floor.frag the place in the room.

VARYING vec3 place;

void MAIN()
{
    place = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}
