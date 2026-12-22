#pragma once

// ReShade API with Dear ImGui for the overlay. Every file must include
// ReShade through this header: reshade::register_addon() only fetches the
// ImGui function table when imgui.h is included before reshade.hpp.
// ImTextureID must be 64-bit for ReShade.

#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>
