#include "Image.h"

#include "util.h"

using namespace GPU;


Image::Image(
    Device* pDevice,
    VkImageUsageFlags usage,
    VkFormat format,
    uint32_t width, uint32_t height,
    uint32_t mips,
    uint32_t arrayLayers,
    bool isCubeMap,
    VkSampleCountFlagBits samples,
    VkSharingMode sharingMode,
    std::vector<uint32_t> iQueueFamilyIdx)
    : _pDevice(pDevice)
    , _format(format)
    , _extent({width, height, 1})
{
    initImage(
        usage,
        mips,
        arrayLayers,
        isCubeMap,
        samples,
        sharingMode,
        iQueueFamilyIdx
    );
}


Image::Image(
    const char* debugName,
    Device* pDevice,
    VkImageUsageFlags usage,
    VkFormat format,
    uint32_t width, uint32_t height,
    uint32_t mips,
    uint32_t arrayLayers,
    bool isCubeMap,
    VkSampleCountFlagBits samples,
    VkSharingMode sharingMode,
    std::vector<uint32_t> iQueueFamilyIdx)
    : _pDevice(pDevice)
    , _format(format)
    , _extent({ width, height, 1 })
{
    initImage(
        usage,
        mips,
        arrayLayers,
        isCubeMap,
        samples,
        sharingMode,
        iQueueFamilyIdx
    );

    _pDevice->setObjectName(reinterpret_cast<uint64_t>(_image), VK_OBJECT_TYPE_IMAGE, debugName);
}



Image::~Image()
{
    if (_imageView)     vkDestroyImageView(_pDevice->device(), _imageView, nullptr);
    if (_image)         vkDestroyImage(_pDevice->device(), _image, nullptr);
    if (_imageMemory)   vkFreeMemory(_pDevice->device(), _imageMemory, nullptr);
}


void Image::initImage(
    VkImageUsageFlags usage,
    uint32_t mips,
    uint32_t arrayLayers,
    bool isCubeMap,
    VkSampleCountFlagBits samples,
    VkSharingMode sharingMode,
    std::vector<uint32_t> iQueueFamilyIdx)
{
    // Create the image & allocate its memory
    const VkImageCreateInfo imageCreateInfo = {
        VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr,               // sType, pNext
        isCubeMap ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0u,       // flags
        VK_IMAGE_TYPE_2D,                                           // imageType
        _format,                                                    // format
        _extent,                                                    // extent
        mips, arrayLayers,                                          // mipLevels, arrayLayers
        samples,                                                    // samples
        VK_IMAGE_TILING_OPTIMAL,                                    // tiling
        usage,                                                      // usage
        sharingMode,                                                // sharingMode
        (uint32_t)iQueueFamilyIdx.size(), iQueueFamilyIdx.data(),   // queueFamilyIndices
        VK_IMAGE_LAYOUT_UNDEFINED
    };

    VK_THROW_IF_FAILED(vkCreateImage(_pDevice->device(), &imageCreateInfo, nullptr, &_image));

    VkMemoryRequirements memoryRequirements;
    vkGetImageMemoryRequirements(_pDevice->device(), _image, &memoryRequirements);

    _textureSize = memoryRequirements.size;

    const VkMemoryAllocateInfo memoryAllocateInfo = {
        VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0,
        _textureSize,
        chooseMemoryTypeFromFlags(_pDevice->physicalDevice(), memoryRequirements, 0)
    };

    VK_THROW_IF_FAILED(vkAllocateMemory(_pDevice->device(), &memoryAllocateInfo, nullptr, &_imageMemory));

    VK_THROW_IF_FAILED(vkBindImageMemory(_pDevice->device(), _image, _imageMemory, 0));

    VkImageAspectFlags aspectMaskWholeRange = VK_IMAGE_ASPECT_NONE;
    VkImageAspectFlags aspectMaskImageView  = VK_IMAGE_ASPECT_NONE;

    if (usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) {
        switch (_format) {
            case VK_FORMAT_D16_UNORM:
            case VK_FORMAT_D32_SFLOAT:
                aspectMaskWholeRange = VK_IMAGE_ASPECT_DEPTH_BIT;
                break;
            case VK_FORMAT_D16_UNORM_S8_UINT:
            case VK_FORMAT_D24_UNORM_S8_UINT:
            case VK_FORMAT_D32_SFLOAT_S8_UINT:
                aspectMaskWholeRange = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
                break;
            case VK_FORMAT_S8_UINT:
                aspectMaskWholeRange = VK_IMAGE_ASPECT_STENCIL_BIT;
                break;
        }
        aspectMaskImageView = VK_IMAGE_ASPECT_DEPTH_BIT;
    }
    else {
        aspectMaskWholeRange = VK_IMAGE_ASPECT_COLOR_BIT;
        aspectMaskImageView  = VK_IMAGE_ASPECT_COLOR_BIT;
    }

    // Create image view
    _wholeRange = {
        aspectMaskWholeRange,           // aspectMask
        0, mips,                        // baseMipLevel, levelCount
        0, arrayLayers                  // baseArrayLayer, layerCount
    };

    const VkImageViewCreateInfo imageViewCreateInfo = {
        VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0,           // sType, pNext, flags
        _image,                                                         // image
        isCubeMap ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D,    // viewType
        _format,                                                        // format
        // Components
        {
            VK_COMPONENT_SWIZZLE_IDENTITY,
            VK_COMPONENT_SWIZZLE_IDENTITY,
            VK_COMPONENT_SWIZZLE_IDENTITY,
            VK_COMPONENT_SWIZZLE_IDENTITY,
        },
        // subresourceRange
        {
            aspectMaskImageView,            // aspectMask
            0, mips,                        // baseMipLevel, levelCount
            0, arrayLayers                  // baseArrayLayer, layerCount
        }
    };

    VK_THROW_IF_FAILED(vkCreateImageView(_pDevice->device(), &imageViewCreateInfo, nullptr, &_imageView));
}