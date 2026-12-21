#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <shader/bindings/common/structs.h>

#include <array>


enum class ToneMapping : int
{
    None        = TONE_MAPPING_NONE,
    AgX         = TONE_MAPPING_AGX,
    AgXPunchy   = TONE_MAPPING_AGX_PUNCHY,
    ACES        = TONE_MAPPING_ACES
};


// Tone mapping and sRGB encoding of the image, for a SDR image (values in
// [0, 1]) or for a HDR display (extended sRGB, values over 1 for the colors
// brighter than the SDR white).
class PipelineToSRGB : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_RENDER = 0,
        TONE_MAPPING_PARAMS,
        FINISHING_PARAMS,
        N_PARAMS
    };

    enum class Range
    {
        SDR,
        HDR
    };

    PipelineToSRGB(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags,
        Range range = Range::SDR
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetUniformBuffer& toneMappingParams,
        const DescriptorSetUniformBuffer& finishingParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_RENDER:          return VK_SHADER_STAGE_FRAGMENT_BIT;
            case TONE_MAPPING_PARAMS:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case FINISHING_PARAMS:      return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                    return 0;
        }
    }
};