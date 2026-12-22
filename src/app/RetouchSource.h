#pragma once

#include <io/Document.h>

#include <renderer/BrushStroke.h>


// Looks for a part of the image to copy over a stroke: close to it, looking
// like what surrounds it and without details of its own. Returns its offset
// from the stroke, as a fraction of the image size. heal: the colors will be
// matched, only their variations matter.
glm::vec2 findRetouchSource(const Document& document, const BrushStroke& stroke, bool heal);
