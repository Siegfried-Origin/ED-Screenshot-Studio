#ifndef CUTOUT_LAYERS_GLSL
#define CUTOUT_LAYERS_GLSL


// Layers of a cutout, from top to bottom: the subject, its outline, the rest of
// the image, the background. The first two come from the coverage image.
//
// The subject and the rest are drawn by cutout_composite.frag, before the tone
// mapping. The outline and the background have the exact colors chosen by the
// user: cutout_underlay.frag adds them to the final images.

struct CutoutLayers
{
    // Parts of the pixel showing each layer, once the ones above it are drawn.
    float subject;
    float outline;
    float rest;
    float background;
};


// coverage: opacities of the subject (x) and of the outline (y).
CutoutLayers cutoutLayers(vec2 coverage, CutoutParams params)
{
    CutoutLayers layers;
    float visible = 1.0;

    layers.subject = coverage.x;
    visible *= 1.0 - coverage.x;

    layers.outline = visible * coverage.y;
    visible *= 1.0 - coverage.y;

    layers.rest = visible * params.restOpacity;
    visible *= 1.0 - params.restOpacity;

    layers.background = visible * params.backgroundOpacity;

    return layers;
}


// Opacity of all the layers together.
float cutoutOpacity(CutoutLayers layers)
{
    return min(layers.subject + layers.outline + layers.rest + layers.background, 1.0);
}


#endif // CUTOUT_LAYERS_GLSL
