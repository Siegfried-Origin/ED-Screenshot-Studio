// Transfer function of sRGB. Not clamped: values over 1 follow the same curve.

vec3 encodeSRGB(vec3 linear)
{
    const vec3 low  = 12.92 * linear;
    const vec3 high = 1.055 * pow(max(linear, 0.0031308), vec3(1.0 / 2.4)) - 0.055;

    return mix(high, low, lessThanEqual(linear, vec3(0.0031308)));
}


vec3 decodeSRGB(vec3 encoded)
{
    const vec3 low  = encoded / 12.92;
    const vec3 high = pow((max(encoded, 0.04045) + 0.055) / 1.055, vec3(2.4));

    return mix(high, low, lessThanEqual(encoded, vec3(0.04045)));
}
