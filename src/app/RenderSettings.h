#pragma once

#include <app/ImageSettings.h>
#include <app/ImageViewer.h>

#include <renderer/ImageProcessingRenderer.h>


// Sends the settings of an image to the renderer, except the ones which need
// its document or its viewer: masks, focus point and crop.
void applyAdjustments(ImageProcessingRenderer& renderer, const ImageSettings& settings);

// Fits the vignette to the crop.
void applyVignetteFrame(ImageProcessingRenderer& renderer, const ImageViewer::CropGeometry& crop);
