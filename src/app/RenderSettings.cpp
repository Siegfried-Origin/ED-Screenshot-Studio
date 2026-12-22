#include <app/RenderSettings.h>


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
