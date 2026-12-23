#pragma once

#include <app/ImageSettings.h>
#include <app/ImageViewer.h>

#include <renderer/ImageProcessingRenderer.h>

#include <cstdint>
#include <string>


// Settings of an image of the given size, from the text stored in its file (see
// serializeSettings()): the same as when it is opened in the viewer, which
// checks the crop. An empty text gives the ones of an image without any edit.
ImageSettings documentSettings(const std::string& text, uint32_t width, uint32_t height);

// The same settings for an image reduced to the given size.
ImageSettings reducedSettings(const ImageSettings& settings, uint32_t width, uint32_t height);

// Sends the settings of an image to the renderer, except the ones which need
// its document or its viewer: masks, focus point and crop.
void applyAdjustments(ImageProcessingRenderer& renderer, const ImageSettings& settings);

// Fits the vignette to the crop.
void applyVignetteFrame(ImageProcessingRenderer& renderer, const ImageViewer::CropGeometry& crop);

// Sends all the settings of a document, to render it out of the viewer.
void applyDocumentSettings(ImageProcessingRenderer& renderer, const Document& document, const ImageSettings& settings);
