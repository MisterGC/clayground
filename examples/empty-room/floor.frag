// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A floor that ends nowhere: a line every so often that fades out in the
// distance, and further off the colour of the sky. All of it is worked out from
// the place in the room and how far that is from the eye, so it is the same
// wherever somebody has walked to.
//
//   ground, line, sky      colours
//   spacing, lineWidth     of the lines
//   lineEnd                how far off no line is left
//   groundEnd              how far off the floor has become the sky

VARYING vec3 place;

void MAIN()
{
    vec2 p = place.xz;
    // How much of the floor a pixel covers
    vec2 pixel = max(vec2(length(vec2(dFdx(p.x), dFdy(p.x))),
                          length(vec2(dFdx(p.y), dFdy(p.y)))), vec2(1e-5));
    vec2 away = abs(fract(p / spacing + 0.5) - 0.5) * spacing;
    // Never thinner than a pixel and a half, but paler: in a headset a thinner
    // one crawls with every movement of the head
    vec2 wide = max(vec2(lineWidth), pixel * 1.5);
    vec2 drawn = (1.0 - smoothstep(wide * 0.5 - pixel * 0.75, wide * 0.5 + pixel * 0.75, away))
               * lineWidth / wide;
    // Lines closer than a few pixels are one even tone
    drawn = mix(drawn, vec2(lineWidth / spacing), smoothstep(0.15, 0.45, pixel / spacing));

    float far = distance(place, CAMERA_POSITION);
    float ink = max(drawn.x, drawn.y) * (1.0 - smoothstep(lineEnd * 0.15, lineEnd, far));
    float gone = smoothstep(groundEnd * 0.2, groundEnd, far);
    vec3 seen = mix(ground.rgb, line.rgb, ink * line.a);

    // The sky's share gives its own light, so it is exactly the colour behind it
    // and no edge shows. The rest is lit, and has some light of its own, so that
    // under the two lights of Room.qml it comes to the colour it is given.
    BASE_COLOR = vec4(seen * 0.79 * (1.0 - gone), 1.0);
    EMISSIVE_COLOR = mix(seen * 0.3, sky.rgb, gone);
    METALNESS = 0.0;
    ROUGHNESS = 1.0;
}

void AMBIENT_LIGHT()
{
}

void DIRECTIONAL_LIGHT()
{
    DIFFUSE += BASE_COLOR.rgb * LIGHT_COLOR * SHADOW_CONTRIB * max(0.0, dot(NORMAL, TO_LIGHT_DIR));
}

void POINT_LIGHT()
{
    DIFFUSE += BASE_COLOR.rgb * LIGHT_COLOR * SHADOW_CONTRIB * LIGHT_ATTENUATION
             * max(0.0, dot(NORMAL, TO_LIGHT_DIR));
}

void SPOT_LIGHT()
{
    DIFFUSE += BASE_COLOR.rgb * LIGHT_COLOR * SHADOW_CONTRIB * LIGHT_ATTENUATION * SPOT_FACTOR
             * max(0.0, dot(NORMAL, TO_LIGHT_DIR));
}

void SPECULAR_LIGHT()
{
}
