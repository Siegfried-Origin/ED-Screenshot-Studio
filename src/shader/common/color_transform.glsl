const float EPS = 1e-8;


const vec3 LUMINANCE = vec3(
    0.2126729,
    0.7151522,
    0.0721750
);

const float Yg = 0.18;


float calc_e(float Y)
{
    return log2(max(Y, 1e-6) / Yg);
}


float calc_Y(vec3 rgb)
{
    return dot(rgb, LUMINANCE);
}


float cbrt_signed(float x)
{
    return sign(x) * pow(abs(x), 1.0 / 3.0);
}


// -----------------------------------------------------------------------------
// Linear sRGB <-> CIE XYZ D65
// -----------------------------------------------------------------------------

const mat3 M_SRGB_TO_XYZ = mat3(
    0.4124564, 0.2126729, 0.0193339,
    0.3575761, 0.7151522, 0.1191920,
    0.1804375, 0.0721750, 0.9503041
);

const mat3 M_XYZ_TO_SRGB = mat3(
     3.2404542, -0.9692660,  0.0556434,
    -1.5371385,  1.8760108, -0.2040259,
    -0.4985314,  0.0415560,  1.0572252
);


vec3 linearSRGBToXYZ(vec3 rgb)
{
    return M_SRGB_TO_XYZ * rgb;
}


vec3 xyzToLinearSRGB(vec3 xyz)
{
    return M_XYZ_TO_SRGB * xyz;
}

// -----------------------------------------------------------------------------
// CIE XYZ D65 <-> OKLab
// -----------------------------------------------------------------------------

const mat3 M_XYZ_TO_LMS = mat3(
     0.8190224380,  0.0329836539,  0.0481771894,
     0.3619062601,  0.9292868616,  0.2642395318,
    -0.1288737815,  0.0361446664,  0.6335478285
);

const mat3 M_LMS_TO_OKLAB = mat3(
     0.2104542683,  1.9779985324,  0.0259040425,
     0.7936177747, -2.4285922420,  0.7827717125,
    -0.0040720430, 0.4505937096, -0.8086757549
);

const mat3 M_OKLAB_TO_LMS = mat3(
     1.0,          1.0,          1.0,
     0.3963377774, -0.1055613458, -0.0894841775,
     0.2158037573, -0.0638541728, -1.2914855480
);

const mat3 M_LMS_TO_XYZ = mat3(
     1.2268798758, -0.0405757452, -0.0763729367,
    -0.5578149945,  1.1122868033, -0.4214933324,
     0.2813910457, -0.0717110581,  1.5869240198
);


vec3 cbrtSigned(vec3 v)
{
    return sign(v) * pow(abs(v), vec3(1.0 / 3.0));
}


vec3 cubeSigned(vec3 v)
{
    return v * v * v;
}


vec3 xyzToOKLab(vec3 xyz)
{
    vec3 lms = M_XYZ_TO_LMS * xyz;
    lms = cbrtSigned(lms);

    return M_LMS_TO_OKLAB * lms;
}


vec3 oklabToXYZ(vec3 lab)
{
    vec3 lms = M_OKLAB_TO_LMS * lab;
    lms = cubeSigned(lms);

    return M_LMS_TO_XYZ * lms;
}


// -----------------------------------------------------------------------------
// Linear sRGB <-> Lab
// -----------------------------------------------------------------------------


vec3 linearSRGBToOKLab(vec3 rgb)
{
    return xyzToOKLab(
        linearSRGBToXYZ(rgb)
    );
}


vec3 okLabToLinearSRGB(vec3 lab)
{
    return xyzToLinearSRGB(
        oklabToXYZ(lab)
    );
}


// -----------------------------------------------------------------------------
// Luminance and gamut
// -----------------------------------------------------------------------------

vec3 scaleToLuminance(vec3 color, float Y, float Y2)
{
    return color * (Y2 / max(Y, 1e-6));
}


// Keep colors inside the RGB gamut (no negative channels) by desaturating
// toward the achromatic axis at constant luminance, preserving hue.
vec3 gamutCompress(vec3 rgb)
{
    float Y = max(calc_Y(rgb), 0.0);
    float m = min(rgb.r, min(rgb.g, rgb.b));

    if (m < 0.0) {
        float t = Y / max(Y - m, 1e-6);
        rgb = vec3(Y) + (rgb - vec3(Y)) * t;
    }

    return max(rgb, vec3(0.0));
}


// -----------------------------------------------------------------------------
// Chromaticity
// -----------------------------------------------------------------------------

// CIE xy chromaticity of the CIE daylight illuminant of correlated color
// temperature cct, in Kelvin (valid from 4000 K to 25000 K).
vec2 daylightChromaticity(float cct)
{
    const float t = 1e3 / cct;

    const float x = (cct <= 7000.0)
        ? 0.244063 + t * (0.09911 + t * (2.9678 - t * 4.6070))
        : 0.237040 + t * (0.24748 + t * (1.9018 - t * 2.0064));

    const float y = -3.0 * x * x + 2.87 * x - 0.275;

    return vec2(x, y);
}


// CIE xy <-> CIE 1960 uv (in which the correlated color temperature and the
// distance to the Planckian / daylight locus, Duv, are defined)
vec2 xyToUV1960(vec2 xy)
{
    return vec2(4.0 * xy.x, 6.0 * xy.y) / (-2.0 * xy.x + 12.0 * xy.y + 3.0);
}


vec2 uv1960ToXY(vec2 uv)
{
    return vec2(3.0 * uv.x, 2.0 * uv.y) / (2.0 * uv.x - 8.0 * uv.y + 4.0);
}


// XYZ of the white of chromaticity xy, of luminance Y = 1
vec3 xyToWhiteXYZ(vec2 xy)
{
    return vec3(xy.x / xy.y, 1.0, (1.0 - xy.x - xy.y) / xy.y);
}


// -----------------------------------------------------------------------------
// Chromatic adaptation (Bradford)
// -----------------------------------------------------------------------------

const mat3 M_XYZ_TO_BRADFORD = mat3(
     0.8951, -0.7502,  0.0389,
     0.2664,  1.7135, -0.0685,
    -0.1614,  0.0367,  1.0296
);

const mat3 M_BRADFORD_TO_XYZ = mat3(
     0.9869929,  0.4323053, -0.0085287,
    -0.1470543,  0.5183603,  0.0400428,
     0.1599627,  0.0492912,  0.9684867
);


// Converts a color seen under the illuminant srcWhite to the color it has
// under the illuminant dstWhite (von Kries scaling of the cone responses).
vec3 chromaticAdaptation(vec3 xyz, vec3 srcWhite, vec3 dstWhite)
{
    const vec3 gains = (M_XYZ_TO_BRADFORD * dstWhite) / (M_XYZ_TO_BRADFORD * srcWhite);

    return M_BRADFORD_TO_XYZ * (gains * (M_XYZ_TO_BRADFORD * xyz));
}
