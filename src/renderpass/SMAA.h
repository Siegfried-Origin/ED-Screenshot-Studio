#pragma once

#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <pipeline/smaa/PipelineSMAAEdgeDetection.h>
#include <pipeline/smaa/PipelineSMAABlendingWeight.h>
#include <pipeline/smaa/PipelineSMAANeighborhoodBlending.h>

#include <vkutils/Buffer.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <cstdint>
#include <vector>


// ----------------------------------------------------------------------------
// Internal resources for SMAA effect
// -----------------------------------
// Contains the intermediate edges and blending weights images as well as
// the precomputed area and search lookup textures.
// ----------------------------------------------------------------------------

class SMAAResources
{
public:
    SMAAResources(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool
    );

    virtual ~SMAAResources();

    virtual void resize(uint32_t width, uint32_t height);

    // Records the upload of the lookup textures. Only done once, subsequent
    // calls are no-op.
    void cmdUploadLookupTextures(VkCommandBuffer commandBuffer);

    GPU::Image& edgesImage() { return *_edgesImage; }
    GPU::Image& blendImage() { return *_blendImage; }

    const DescriptorSetCombinedImageSampler& edgesSource()  const { return *_edgesDescriptor; }
    const DescriptorSetCombinedImageSampler& blendSource()  const { return *_blendDescriptor; }
    const DescriptorSetCombinedImageSampler& areaSource()   const { return *_areaTexDescriptor; }
    const DescriptorSetCombinedImageSampler& searchSource() const { return *_searchTexDescriptor; }

    static std::vector<std::vector<VkDescriptorSetLayoutBinding>> layoutBindings();

    static constexpr VkShaderStageFlags EDGES_STAGE_FLAGS =
        PipelineSMAABlendingWeight::stageFlagsForParam(PipelineSMAABlendingWeight::INPUT_EDGES);

    static constexpr VkShaderStageFlags AREA_STAGE_FLAGS =
        PipelineSMAABlendingWeight::stageFlagsForParam(PipelineSMAABlendingWeight::INPUT_AREA);

    static constexpr VkShaderStageFlags SEARCH_STAGE_FLAGS =
        PipelineSMAABlendingWeight::stageFlagsForParam(PipelineSMAABlendingWeight::INPUT_SEARCH);

    static constexpr VkShaderStageFlags BLEND_STAGE_FLAGS =
        PipelineSMAANeighborhoodBlending::stageFlagsForParam(PipelineSMAANeighborhoodBlending::INPUT_BLEND);

private:
    void createImages(uint32_t width, uint32_t height);
    void destroyImages();

    void cmdUploadLookupTexture(
        VkCommandBuffer commandBuffer,
        const GPU::Buffer& staging,
        GPU::Image& texture
    );

    const GPU::Device& _device;

    VkSampler _samplerLinear = VK_NULL_HANDLE;
    VkSampler _samplerPoint  = VK_NULL_HANDLE;

    // Intermediate images
    GPU::Image* _edgesImage = nullptr;
    GPU::Image* _blendImage = nullptr;

    // Precomputed lookup textures
    GPU::Image* _areaTex   = nullptr;
    GPU::Image* _searchTex = nullptr;

    GPU::Buffer* _areaTexStaging   = nullptr;
    GPU::Buffer* _searchTexStaging = nullptr;

    bool _lookupTexturesUploaded = false;

    DescriptorSetCombinedImageSampler* _edgesDescriptor     = nullptr;
    DescriptorSetCombinedImageSampler* _blendDescriptor     = nullptr;
    DescriptorSetCombinedImageSampler* _areaTexDescriptor   = nullptr;
    DescriptorSetCombinedImageSampler* _searchTexDescriptor = nullptr;
};


// ----------------------------------------------------------------------------
// SMAA 1x effect
// -------------
// Subpixel Morphological Antialiasing, 3 passes:
//  1. Color edge detection (depth predicated when a depth buffer is present)
//  2. Blending weight calculation
//  3. Neighborhood blending
// See: https://www.iryoku.com/smaa/
// ----------------------------------------------------------------------------

class SMAA: public IRenderPass
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_DEPTH,
        SMAA_PARAMS,
        N_PARAMS
    };

    SMAA(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    virtual ~SMAA();

    virtual void resize(uint32_t width, uint32_t height);

    // The sampler used for the input image must be bilinear.
    // The input image is read by both the first and last passes, it must stay
    // in the input layout during the whole effect.
    // The depth image must be in the input layout as well; it is only read
    // when predication is enabled in the parameters.
    virtual void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& depth,
        const DescriptorSetUniformBuffer& params,
        SMAAResources& internalResources,
        VkImageView target
    ) const;

    static constexpr VkPipelineStageFlags inputStageMask()
    {
        return PipelineSMAAEdgeDetection::inputStageMask() | PipelineSMAANeighborhoodBlending::inputStageMask();
    }

    static constexpr VkAccessFlags inputAccessMask()
    {
        return PipelineSMAAEdgeDetection::inputAccessMask() | PipelineSMAANeighborhoodBlending::inputAccessMask();
    }

    static constexpr VkImageLayout inputLayout()
    {
        static_assert(PipelineSMAAEdgeDetection::inputLayout() == PipelineSMAANeighborhoodBlending::inputLayout());
        return PipelineSMAAEdgeDetection::inputLayout();
    }

    static constexpr VkPipelineStageFlags targetStageMask()
    {
        return PipelineSMAANeighborhoodBlending::targetStageMask();
    }

    static constexpr VkAccessFlags targetAccessMask()
    {
        return PipelineSMAANeighborhoodBlending::targetAccessMask();
    }

    static constexpr VkImageLayout targetLayout()
    {
        return PipelineSMAANeighborhoodBlending::targetLayout();
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:
                return PipelineSMAAEdgeDetection::stageFlagsForParam(PipelineSMAAEdgeDetection::INPUT_IMAGE) |
                       PipelineSMAANeighborhoodBlending::stageFlagsForParam(PipelineSMAANeighborhoodBlending::INPUT_IMAGE);
            case INPUT_DEPTH:
                return PipelineSMAAEdgeDetection::stageFlagsForParam(PipelineSMAAEdgeDetection::INPUT_DEPTH);
            case SMAA_PARAMS:
                return PipelineSMAAEdgeDetection::stageFlagsForParam(PipelineSMAAEdgeDetection::SMAA_PARAMS) |
                       PipelineSMAABlendingWeight::stageFlagsForParam(PipelineSMAABlendingWeight::SMAA_PARAMS);
            default: return 0;
        }
    }

    static constexpr VkImageUsageFlags targetUsage()
    {
        return PipelineSMAANeighborhoodBlending::targetUsage();
    }

private:
    PipelineSMAAEdgeDetection*          _edgeDetectionPipeline          = nullptr;
    PipelineSMAABlendingWeight*         _blendingWeightPipeline         = nullptr;
    PipelineSMAANeighborhoodBlending*   _neighborhoodBlendingPipeline   = nullptr;
};
