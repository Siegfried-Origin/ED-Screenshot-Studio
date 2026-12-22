#include <app/AuthorPortrait.h>

#include <resources/author.jpg.h>

#include <imgui_internal.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb_image.h>

#include <cstring>


void AuthorPortrait::draw(float size)
{
    if (_texture.Pixels == nullptr) {
        load();
    }

    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 max(min.x + size, min.y + size);

    ImGui::Dummy(ImVec2(size, size));

    if (_texture.Pixels != nullptr) {
        ImGui::GetWindowDrawList()->AddImageRounded(
            _texture.GetTexRef(), min, max, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), IM_COL32_WHITE, 0.1f * size
        );
    }
}


void AuthorPortrait::load()
{
    int width, height;
    stbi_uc* pixels = stbi_load_from_memory(AUTHOR_JPG, (int)sizeof(AUTHOR_JPG), &width, &height, nullptr, 4);

    if (pixels == nullptr) {
        return;
    }

    _texture.Create(ImTextureFormat_RGBA32, width, height);
    _texture.UseColors = true;
    std::memcpy(_texture.GetPixels(), pixels, _texture.GetSizeInBytes());
    stbi_image_free(pixels);

    ImGui::RegisterUserTexture(&_texture);
}
