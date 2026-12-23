#include <app/RenderSettings.h>


ImageSettings documentSettings(const std::string& text, uint32_t width, uint32_t height)
{
    ImageViewer viewer;
    viewer.reset((float)width, (float)height);

    ImageSettings settings;
    settings.focusPoint = ImVec2(0.5f * (float)width, 0.5f * (float)height);
    settings.crop = viewer.cropState();

    parseSettings(text, settings);

    viewer.setCropState(settings.crop);
    settings.crop = viewer.cropState();

    return settings;
}


ImageSettings reducedSettings(const ImageSettings& settings, uint32_t width, uint32_t height)
{
    ImageSettings reduced = settings;
    ImageViewer::CropGeometry& crop = reduced.crop.geometry;

    const float scaleX = (float)width / crop.imageWidth;
    const float scaleY = (float)height / crop.imageHeight;

    reduced.focusPoint = ImVec2(reduced.focusPoint.x * scaleX, reduced.focusPoint.y * scaleY);

    // In a space rotated by the quarter turns
    const float cropScaleX = (crop.quarterTurns & 1) ? scaleY : scaleX;
    const float cropScaleY = (crop.quarterTurns & 1) ? scaleX : scaleY;

    crop.min = ImVec2(crop.min.x * cropScaleX, crop.min.y * cropScaleY);
    crop.max = ImVec2(crop.max.x * cropScaleX, crop.max.y * cropScaleY);
    crop.imageWidth  = (float)width;
    crop.imageHeight = (float)height;

    // The other sizes are relative to the one of the image.
    reduced.grainSize           *= scaleY;
    reduced.cutout.edgeShift    *= scaleY;
    reduced.cutout.edgeFeather  *= scaleY;

    return reduced;
}


void applyAdjustments(ImageProcessingRenderer& renderer, const ImageSettings& settings)
{
    renderer.setRetouches(settings.retouches);
    renderer.setAntialiasing(settings.antialiasing);

    renderer.setTemperature(settings.temperature);
    renderer.setTint(settings.tint);
    renderer.setExposure(settings.exposure);
    renderer.setContrast(settings.contrast);
    renderer.setHighlights(settings.highlights);
    renderer.setShadows(settings.shadows);
    renderer.setWhites(settings.whites);
    renderer.setBlacks(settings.blacks);
    renderer.setTexture(settings.texture);
    renderer.setClarity(settings.clarity);
    renderer.setVibrance(settings.vibrance);
    renderer.setSaturation(settings.saturation);
    renderer.setGamma(settings.gamma);
    renderer.setToneMapping((ToneMapping)settings.toneMapping);

    renderer.setToneCurves(settings.toneCurves);
    renderer.setColorMixer(settings.mixerHue, settings.mixerSaturation, settings.mixerLuminance);

    renderer.setBloomMix(settings.bloomMix);
    renderer.setHalation(settings.halation);
    renderer.setDiffractionSpikes(settings.diffractionSpikes, settings.diffractionLength);
    renderer.setGlareThreshold(settings.glareThreshold);
    renderer.setChromaticAberration(settings.chromaticAberration, settings.chromaticAberrationSpread);
    renderer.setVignette(settings.vignette, settings.vignetteMidpoint, settings.vignetteFeather, settings.vignetteRoundness);
    renderer.setGrain(settings.grain, settings.grainSize, settings.grainRoughness);

    renderer.setDepthOfFieldBlur(settings.depthOfFieldBlur);
    renderer.setDepthOfFieldRange(settings.depthOfFieldRange);
    renderer.setDepthOfFieldHighQuality(settings.depthOfFieldQuality == 1);
    renderer.setApertureBladeCount(settings.apertureBlades ? settings.apertureBladeCount : 0);
    renderer.setApertureRotation(settings.apertureRotation);
    renderer.setApertureBladeCurvature(settings.apertureCurvature);

    renderer.setFogAmount(settings.fogAmount);
    renderer.setFogDistance(settings.fogDistance);
    renderer.setFogSoftness(settings.fogSoftness);
    renderer.setFogColor(settings.fogColor);
    renderer.setFogSky(settings.fogSky);

    renderer.setCutout(settings.cutout);
}


void applyVignetteFrame(ImageProcessingRenderer& renderer, const ImageViewer::CropGeometry& crop)
{
    float cosAngle, sinAngle;
    crop.rotation(cosAngle, sinAngle);

    renderer.setVignetteFrame(
        vec2(0.5f * (crop.min.x + crop.max.x), 0.5f * (crop.min.y + crop.max.y)),
        vec2(0.5f * (crop.max.x - crop.min.x), 0.5f * (crop.max.y - crop.min.y)),
        cosAngle, sinAngle
    );
}


void applyDocumentSettings(ImageProcessingRenderer& renderer, const Document& document, const ImageSettings& settings)
{
    applyAdjustments(renderer, settings);
    applyVignetteFrame(renderer, settings.crop.geometry);
    renderer.setLocalMasks(settings.masks);
    renderer.setFocusDepth(document.focusDepthAt(settings.focusPoint.x, settings.focusPoint.y));
}
