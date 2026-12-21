// Tone mapping operators, from linear sRGB to linear sRGB. They map the middle
// gray (0.18) close to itself: switching the operator keeps the overall
// brightness of the image.

// Largest half float: avoids infinite values in the operators.
const float TONE_MAPPING_MAX_INPUT = 65504.0;


// -----------------------------------------------------------------------------
// AgX, by Troy Sobotka (https://github.com/sobotka/AgX)
//
// Variant of Blender and Filament, in the Rec. 2020 primaries, with the
// polynomial approximation of the contrast curve by Benjamin Wrensch
// (https://iolite-engine.com/blog_posts/minimal_agx_implementation).
// -----------------------------------------------------------------------------

const mat3 M_SRGB_TO_REC2020 = mat3(
    0.6274, 0.0691, 0.0164,
    0.3293, 0.9195, 0.0880,
    0.0433, 0.0113, 0.8956
);

const mat3 M_REC2020_TO_SRGB = mat3(
     1.6605, -0.1246, -0.0182,
    -0.5876,  1.1329, -0.1006,
    -0.0728, -0.0083,  1.1187
);

// Moves the primaries inwards: bright saturated colors go smoothly to white
// instead of shifting in hue.
const mat3 M_AGX_INSET = mat3(
    0.856627153315983,  0.137318972929847, 0.111898212999950,
    0.0951212405381588, 0.761241990602591, 0.0767994186031903,
    0.0482516061458583, 0.101439036467562, 0.811302368396859
);

const mat3 M_AGX_OUTSET = mat3(
     1.1271005818144368,   -0.14132976349843830, -0.14132976349843826,
    -0.11060664309660323,   1.15782370221627200, -0.11060664309660294,
    -0.016493938717834573, -0.01649393871783426,  1.25193640659504050
);

// Exposure range, in log2 of the linear value: from 10 stops below the middle
// gray to 6.5 stops above.
const float AGX_MIN_EV = -12.47393;
const float AGX_MAX_EV =  4.026069;


vec3 agxContrast(vec3 x)
{
    const vec3 x2 = x * x;
    const vec3 x4 = x2 * x2;

    return 15.5     * x4 * x2
         - 40.14    * x4 * x
         + 31.96    * x4
         - 6.868    * x2 * x
         + 0.4298   * x2
         + 0.1191   * x
         - 0.00232;
}


// contrast and saturation are the parameters of the look: a power and a
// factor applied to the encoded values, 1 for the base look.
vec3 toneMapAgX(vec3 color, float contrast, float saturation)
{
    color = M_AGX_INSET * (M_SRGB_TO_REC2020 * color);

    color = (log2(max(color, 1e-10)) - AGX_MIN_EV) / (AGX_MAX_EV - AGX_MIN_EV);
    color = agxContrast(clamp(color, 0.0, 1.0));

    color = pow(max(color, 0.0), vec3(contrast));
    color = mix(vec3(dot(color, vec3(0.2126, 0.7152, 0.0722))), color, saturation);

    color = pow(max(M_AGX_OUTSET * color, 0.0), vec3(2.2));

    return M_REC2020_TO_SRGB * color;
}


// -----------------------------------------------------------------------------
// ACES filmic, fit of the RRT and sRGB ODT by Stephen Hill
// (https://github.com/TheRealMJP/BakingLab/blob/master/BakingLab/ACES.hlsl)
// -----------------------------------------------------------------------------

// sRGB => XYZ => D65_2_D60 => AP1 => RRT_SAT
const mat3 M_ACES_INPUT = mat3(
    0.59719, 0.07600, 0.02840,
    0.35458, 0.90834, 0.13383,
    0.04823, 0.01566, 0.83777
);

// ODT_SAT => XYZ => D60_2_D65 => sRGB
const mat3 M_ACES_OUTPUT = mat3(
     1.60475, -0.10208, -0.00327,
    -0.53108,  1.10813, -0.07276,
    -0.07367, -0.00605,  1.07602
);

// The curve alone darkens the image: this puts the middle gray back in place.
const float ACES_EXPOSURE = 1.0 / 0.6;


vec3 toneMapACES(vec3 color)
{
    const vec3 v = M_ACES_INPUT * (ACES_EXPOSURE * color);

    const vec3 a = v * (v + 0.0245786) - 0.000090537;
    const vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;

    return M_ACES_OUTPUT * (a / b);
}


// The result may be slightly out of [0, 1]: the caller clamps it.
vec3 toneMap(vec3 color, int toneMapping)
{
    if (toneMapping == TONE_MAPPING_NONE) {
        return color;
    }

    color = clamp(color, 0.0, TONE_MAPPING_MAX_INPUT);

    switch (toneMapping) {
        case TONE_MAPPING_AGX:          return toneMapAgX(color, 1.0, 1.0);
        case TONE_MAPPING_AGX_PUNCHY:   return toneMapAgX(color, 1.35, 1.4);
        case TONE_MAPPING_ACES:         return toneMapACES(color);
        default:                        return color;
    }
}
