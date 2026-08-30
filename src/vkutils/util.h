#pragma once

#include <stdexcept>
#include <string>
#include <filesystem>
#include <vector>

#include <vulkan/vulkan.h>


#define C_ARRAY_SIZE(_x) (sizeof(_x) / sizeof((_x[0])))


#define VK_THROW_IF_FAILED(_expr) \
    do { \
        VkResult _vk_result = (_expr); \
        if (_vk_result != VK_SUCCESS) { \
            throw std::runtime_error( \
                std::string("[VULKAN] Vulkan error: ") + std::to_string(_vk_result) + \
                " at " + __FILE__ + ":" + std::to_string(__LINE__)); \
        } \
    } while (0)


#define GetInstanceProcAddr(instance, name)                                                 \
    do {                                                                                    \
        name = reinterpret_cast<decltype(name)>(vkGetInstanceProcAddr((instance), #name));  \
    } while (0)


#define GetDeviceProcAddr(device, name)                                                     \
    do {                                                                                    \
        name = reinterpret_cast<decltype(name)>(vkGetDeviceProcAddr((device), #name));      \
    } while (0)


struct uvec2 {
    uint32_t x, y;
};

struct vec2 {
    float x, y;
};

void loadFile(const std::filesystem::path& path, std::vector<char>& fileContent);

uint32_t chooseMemoryTypeFromFlags(
    const VkPhysicalDevice physicalDevice,
    const VkMemoryRequirements & memoryRequirements,
    VkMemoryPropertyFlags requiredFlags);

uint16_t floatToHalf(float f);

uint32_t get_el_with_padding(uint32_t n_el, uint32_t el_per_workgroup);
uint32_t get_n_workgroups(uint32_t n_el, uint32_t el_per_workgroup);

uint32_t maxMipsForResolution(uint32_t width, uint32_t height);