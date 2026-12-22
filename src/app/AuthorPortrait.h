#pragma once

#include <imgui.h>


// Portrait of the author, shown in the About window. The image is embedded in
// the executable (src/resources/author.jpg).
//
// ImGui holds the texture until its Vulkan backend is shut down: this object
// must outlive the ImGui context.
class AuthorPortrait
{
public:
    // Adds the portrait to the current window, in a square of the given size
    // (in pixels).
    void draw(float size);

private:
    // Decodes the image and gives it to ImGui, which uploads it.
    void load();

    ImTextureData _texture;
};
