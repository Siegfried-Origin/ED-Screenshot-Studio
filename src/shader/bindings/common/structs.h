#ifndef STRUCTS_BINDING_H
#define STRUCTS_BINDING_H

#ifdef __cplusplus

#include <glm/glm.hpp>

using vec2 = glm::vec2;
using vec3 = glm::vec3;
using vec4 = glm::vec4;

using ivec2 = glm::ivec2;

using mat3 = glm::mat3;
using mat4 = glm::mat4;

using uint = uint32_t;

#else

#endif // __cplusplus

// Operators mapping the linear image, whose highlights go over 1, to the
// range of the display.
#define TONE_MAPPING_NONE       0   // Clips the highlights
#define TONE_MAPPING_AGX        1   // Soft contrast, neutral colors
#define TONE_MAPPING_AGX_PUNCHY 2   // AgX with more contrast and saturation
#define TONE_MAPPING_ACES       3   // Strong contrast

struct ToneMappingParams
{
    // One of the TONE_MAPPING_* values.
    int toneMapping;

    // Brightest value of a HDR display, relative to the SDR white. Not used for
    // the SDR image.
    float displayHeadroom;
};


struct MixParams
{
    float mixFactor;
};


struct DepthOfFieldParams
{
    // Raw ZBuffer depth at the focus point, > 0. The ZBuffer of Elite
    // Dangerous uses a reversed projection with an infinite far plane: the
    // raw depth is near / distance, 0 for the sky.
    float focusDepth;

    // Circle of confusion radius of the far background (full resolution
    // pixels). 0 disables the effect.
    float blurRadius;

    // Part of the scene kept sharp around the focus, in [0, 1): the
    // background starts to blur at distance focus / (1 - focusRange), the
    // foreground at focus / (1 + focusRange).
    float focusRange;

    // Circle of confusion radius limit (full resolution pixels).
    float maxRadius;

    // Ratio between the full and the processing resolutions (power of 2).
    float downscale;

    // Size of the max CoC tiles (processing resolution pixels).
    float tileSize;

    // Shape of the aperture: number of diaphragm blades, < 3 for a circular
    // aperture, rotation of the polygon (radians) and curvature of the blades
    // in [0, 1] (0: straight edges, 1: circular aperture).
    float bladeCount;
    float bladeRotation;
    float bladeCurvature;

    // Area of the aperture relative to the disc of the same radius.
    float apertureAreaRatio;

    // Quality of the bokeh filter: smallest spacing between the rings of
    // samples (processing resolution pixels), largest number of rings and
    // number of CoC layers (odd, at most DOF_MAX_LAYER_COUNT).
    float ringSpacing;
    float maxRings;
    float layerCount;
};


// Adjustments of the Basic panel of Lightroom. Unless noted otherwise, the
// parameters are in [-1, 1] (-100 to +100 in Lightroom), 0 leaves the image
// unchanged.
struct StandardAdjustmentsParams
{
    // White balance, relative to the white of the image: blue to yellow and
    // green to magenta.
    float temperature;
    float tint;

    // Tone, with the exposure in stops
    float exposure;
    float contrast;
    float highlights;
    float shadows;
    float whites;
    float blacks;

    // Presence
    float texture;
    float clarity;
    float vibrance;
    float saturation;

    // Power applied to the luminance, > 0 (1 leaves the image unchanged).
    float gamma;
};


// Effects of the lens and of the film, on the linear image.
struct LensParams
{
    // Lateral chromatic aberration, in [0, 5].
    float chromaticAberration;

    // How the aberration grows from the center to the corners, in [-1, 1]: only
    // near the corners at -1, in proportion to the distance to the center at 1.
    // The corners do not depend on it.
    float chromaticAberrationSpread;

    // Strength of the diffraction spikes and of the halation, 0 to disable
    // them.
    float spikes;
    float halation;

    // Luminance over which a pixel is a light source for these two effects.
    float glareThreshold;

    // Ratio between the full resolution and the one of the light sources.
    int glareDownscale;
};


// Adjusted color ranges, in the order of their hue (as Lightroom).
#define COLOR_MIXER_RED     0
#define COLOR_MIXER_ORANGE  1
#define COLOR_MIXER_YELLOW  2
#define COLOR_MIXER_GREEN   3
#define COLOR_MIXER_AQUA    4
#define COLOR_MIXER_BLUE    5
#define COLOR_MIXER_PURPLE  6
#define COLOR_MIXER_MAGENTA 7
#define COLOR_MIXER_COLORS  8

struct ColorGradingParams
{
    // Hue (x), saturation (y) and luminance (z) of each color range, in
    // [-1, 1].
    vec4 colorMixer[COLOR_MIXER_COLORS];

    // Not 0 when the mixer changes the image.
    int colorMixerEnabled;

    // Vignette: brightness of the corners in [-1, 1] (0 disables it), size of
    // the untouched center and softness of the transition in [0, 1], shape in
    // [-1, 1] (from the shape of the frame to a circle).
    float vignetteAmount;
    float vignetteMidpoint;
    float vignetteFeather;
    float vignetteRoundness;

    // Frame of the vignette: the crop rectangle, axis-aligned once the image
    // is rotated around its center (see ImageViewer::CropGeometry). Cosine
    // and sine of the rotation, center and half size (pixels).
    float frameCos;
    float frameSin;
    float frameCenterX;
    float frameCenterY;
    float frameHalfWidth;
    float frameHalfHeight;
};


// Number of values of the tone curves, uniformly spread over [0, 1].
#define TONE_CURVE_SIZE 257

// Last adjustments, on the image as displayed.
struct FinishingParams
{
    // Tone curves, on sRGB encoded values: red, green and blue channels (rgb)
    // and curve applied to all the channels beforehand (a).
    vec4 toneCurves[TONE_CURVE_SIZE];

    // Not 0 when the curves change the image.
    int toneCurvesEnabled;

    // Film grain: strength and irregularity in [0, 1], size in pixels.
    float grainAmount;
    float grainSize;
    float grainRoughness;
};


// Fog added from the ZBuffer (see DepthOfFieldParams for its raw depth).
struct DepthFogParams
{
    // Linear color of the fog.
    vec3 color;

    // Opacity of the thickest fog, in [0, 1].
    float amount;

    // Raw depth where the fog has absorbed 63% of the light, as log2.
    float log2Depth;

    // Power applied to the distance, > 0: 1 is a uniform fog, lower values
    // spread it from the foreground to the far background.
    float falloff;

    // Fog in front of the sky, which has no distance, in [0, 1].
    float sky;
};


// Kinds of local masks.
#define LOCAL_MASK_SPACE    0   // The sky: everything without geometry
#define LOCAL_MASK_DEPTH    1   // Range of depths of the ZBuffer
#define LOCAL_MASK_LINEAR   2   // Linear gradient
#define LOCAL_MASK_RADIAL   3   // Ellipse
#define LOCAL_MASK_BRUSH    4   // Painted by the user

#define LOCAL_MASKS_MAX     16

// Use of a local mask by the cutout: how it changes the part of the image
// kept by the previous masks.
#define CUTOUT_UNUSED       0
#define CUTOUT_ADD          1
#define CUTOUT_SUBTRACT     2
#define CUTOUT_INTERSECT    3

// The painted masks share an RGBA image, one channel each.
#define BRUSH_MASKS_MAX     4

struct LocalMaskParams
{
    // Linear gradient: start (full effect) and end (no effect) points.
    // Radial: center and radii. In pixels.
    vec4 geometry;

    // Depth: log2 of the raw depths of the far and near ends of the range,
    // and width of the transition out of the range, in stops, > 0.
    // Radial: cosine and sine of the rotation, and part of the radius used by
    // the transition, in ]0, 1].
    vec4 shape;

    // One of the LOCAL_MASK_* values.
    int type;

    // Channel of a painted mask, < 0 for none.
    int channel;

    // 1 to apply the adjustments outside of the mask, 0 otherwise.
    float invert;

    // Strength of the mask, in [0, 1].
    float amount;

    // Added to the adjustments of the whole image, with the same units (see
    // StandardAdjustmentsParams).
    vec4 tone;      // exposure, contrast, highlights, shadows
    vec4 detail;    // whites, blacks, texture, clarity
    vec4 color;     // temperature, tint, vibrance, saturation

    // One of the CUTOUT_* values, only read by cutout_mask.frag.
    int cutout;

    // Channel of the mask blurred with the image by the depth of field, so it
    // follows the blurred objects (see dof_masks.frag), < 0 for none.
    int blurredChannel;

    // The size must be a multiple of the one of a vec4.
    int padding0;
    int padding1;
};

struct LocalMasksParams
{
    LocalMaskParams masks[LOCAL_MASKS_MAX];

    // Mask shown over the image, only read by mask_overlay.frag.
    LocalMaskParams overlay;

    // Number of masks in use.
    int count;

    // 1 when the masks are read after the depth of field: the masks ZBuffer
    // and the blurred masks are the ones of DepthOfFieldResources, 0
    // otherwise.
    int depthOfField;
};


// Masks blurred with the image by the depth of field, one per channel.
#define DOF_BLURRED_MASKS_MAX       LOCAL_MASKS_MAX

// They are stored four per image.
#define DOF_BLURRED_MASKS_IMAGES    (DOF_BLURRED_MASKS_MAX / 4)

struct DepthOfFieldMasksParams
{
    // Mask of each channel. Only the description of its shape is read: the
    // weights are blurred before the inversion and the amount, which apply
    // the same way to the blurred weights.
    LocalMaskParams masks[DOF_BLURRED_MASKS_MAX];

    // Number of channels used.
    int count;
};


// Part of the image isolated from the rest, for a sticker or a thumbnail.
struct CutoutParams
{
    // sRGB encoded colors.
    vec4 outlineColor;
    vec4 backgroundColor;

    // Displacement of the edges, positive outward, and width of their
    // transition, in pixels.
    float edgeShift;
    float edgeFeather;

    // Width of the outline, in pixels.
    float outlineWidth;

    // Opacity of the rest of the image, in [0, 1].
    float restOpacity;

    // Opacity of the uniform background, in [0, 1].
    float backgroundOpacity;
};


// Part of a brush stroke between two positions of the mouse.
struct BrushSegment
{
    // In pixels
    vec2 from;
    vec2 to;
    float radius;

    // Part of the radius used by the soft edge, in [0, 1].
    float feather;

    // Opacity of the stroke, in [0, 1].
    float flow;

    // Channel of the mask.
    int channel;
};

#endif // STRUCTS_BINDING_H
