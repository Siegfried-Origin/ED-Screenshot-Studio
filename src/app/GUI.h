#pragma once

#include <app/GUIBase.h>
#include <vkutils/Image.h>

class GUI : public GUIBase
{
public:
    GUI();

    ~GUI();

    virtual void render(
        VkCommandBuffer commandBuffer,
        VkImage targetImage,
        VkImageView targetImageView,
        VkImageLayout targetLayout
    ) override;

    virtual void eventFileDropped(const std::filesystem::path& filepath) override;

private:
    void beginMainWindow();
    void endMainWindow();

    ImFont* _fontMainWindowEurocaps = nullptr;
    ImFont* _fontMainWindowEurostile = nullptr;

    GPU::Image* _image = nullptr;

    VkDescriptorSet _imageDescriptorSet = VK_NULL_HANDLE;
};