#pragma once

#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <pipeline/dof/PipelineDepthOfFieldComposite.h>
#include <pipeline/dof/PipelineDepthOfFieldGather.h>
#include <pipeline/dof/PipelineDepthOfFieldPrepare.h>
#include <pipeline/dof/PipelineDepthOfFieldScatter.h>
#include <pipeline/dof/PipelineDepthOfFieldTiles.h>

#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <cstdint>
#include <vector>


// ----------------------------------------------------------------------------
// Internal resources for the depth of field effect
// ------------------------------------------------
// Intermediate images at the processing resolution: prepared image (color +
// CoC), highlights (color + CoC), max CoC tiles, blurred background and
// foreground layers and scattered highlights.
// ----------------------------------------------------------------------------

class DepthOfFieldResources
{
public:
    DepthOfFieldResources(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        VkFormat format
    );

    virtual ~DepthOfFieldResources();

    // Full resolution size of the image to process.
    virtual void resize(uint32_t width, uint32_t height);

    GPU::Image& prepared()      const { return *_prepared; }
    GPU::Image& highlights()    const { return *_highlights; }
    GPU::Image& tiles()         const { return *_tiles; }
    GPU::Image& background()    const { return *_background; }
    GPU::Image& foreground()    const { return *_foreground; }
    GPU::Image& scatter()       const { return *_scatter; }

    const DescriptorSetCombinedImageSampler& preparedSource()   const { return *_preparedDescriptor; }
    const DescriptorSetCombinedImageSampler& highlightsSource() const { return *_highlightsDescriptor; }
    const DescriptorSetCombinedImageSampler& tilesSource()      const { return *_tilesDescriptor; }
    const DescriptorSetCombinedImageSampler& backgroundSource() const { return *_backgroundDescriptor; }
    const DescriptorSetCombinedImageSampler& foregroundSource() const { return *_foregroundDescriptor; }
    const DescriptorSetCombinedImageSampler& scatterSource()    const { return *_scatterDescriptor; }

    static std::vector<std::vector<VkDescriptorSetLayoutBinding>> layoutBindings();

    static constexpr VkFormat TILES_FORMAT = VK_FORMAT_R16_SFLOAT;

private:
    void createImages(uint32_t width, uint32_t height);
    void destroyImages();

    const GPU::Device& _device;

    VkFormat _format;

    VkSampler _sampler = VK_NULL_HANDLE;

    GPU::Image* _prepared   = nullptr;
    GPU::Image* _highlights = nullptr;
    GPU::Image* _tiles      = nullptr;
    GPU::Image* _background = nullptr;
    GPU::Image* _foreground = nullptr;
    GPU::Image* _scatter    = nullptr;

    DescriptorSetCombinedImageSampler* _preparedDescriptor   = nullptr;
    DescriptorSetCombinedImageSampler* _highlightsDescriptor = nullptr;
    DescriptorSetCombinedImageSampler* _tilesDescriptor      = nullptr;
    DescriptorSetCombinedImageSampler* _backgroundDescriptor = nullptr;
    DescriptorSetCombinedImageSampler* _foregroundDescriptor = nullptr;
    DescriptorSetCombinedImageSampler* _scatterDescriptor    = nullptr;
};


// ----------------------------------------------------------------------------
// Depth of field effect
// ---------------------
// Thin lens depth of field from the ZBuffer saved with the screenshot, at a
// reduced resolution with max CoC tiles, in one of two modes:
// - hybrid (default): scatter-as-gather with separate background /
//   foreground layers, the highlights are scattered as aperture shaped
//   sprites, as the Unreal Engine diaphragm depth of field;
// - layered: the gather splits the samples into CoC layers composited from
//   back to front, which handles the occlusions better, after the layered
//   rendering of Dr. Bokeh (without the inpainting of the hidden layers).
// See: https://www.iryoku.com/next-generation-post-processing-in-call-of-duty-advanced-warfare/
//      https://dev.epicgames.com/documentation/en-us/unreal-engine/cinematic-depth-of-field-in-unreal-engine
//      https://openaccess.thecvf.com/content/CVPR2024/html/Sheng_Dr._Bokeh_DiffeRentiable_Occlusion-aware_Bokeh_Rendering_CVPR_2024_paper.html
// ----------------------------------------------------------------------------

class DepthOfField : public IRenderPass
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_ZBUFFER,
        DOF_PARAMS,
        N_PARAMS
    };

    DepthOfField(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    virtual ~DepthOfField();

    virtual void resize(uint32_t width, uint32_t height);

    // The input image and the ZBuffer are read at full resolution. The
    // internal resources must have been resized to the same size.
    virtual void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& zbuffer,
        const DescriptorSetUniformBuffer& dofParams,
        DepthOfFieldResources& internalResources,
        VkImageView target
    ) const;

    // Processing resolution and limits for a full resolution image size.
    // The processing resolution is reduced so the cost of the effect does
    // not grow with the image size.

    // Ratio between the full and the processing resolutions (power of 2).
    static uint32_t downscale(uint32_t width, uint32_t height);

    // Largest circle of confusion radius (full resolution pixels).
    static float maxRadius(uint32_t width, uint32_t height);

    // Size of the max CoC tiles (processing resolution pixels): at least the
    // largest CoC radius so the 3x3 neighboring tiles cover any CoC.
    static uint32_t tileSize(uint32_t width, uint32_t height);

    static constexpr VkPipelineStageFlags inputStageMask()
    {
        return PipelineDepthOfFieldPrepare::inputStageMask();
    }

    static constexpr VkAccessFlags inputAccessMask()
    {
        return PipelineDepthOfFieldPrepare::inputAccessMask();
    }

    static constexpr VkImageLayout inputLayout()
    {
        return PipelineDepthOfFieldPrepare::inputLayout();
    }

    static constexpr VkPipelineStageFlags targetStageMask()
    {
        return PipelineDepthOfFieldComposite::targetStageMask();
    }

    static constexpr VkAccessFlags targetAccessMask()
    {
        return PipelineDepthOfFieldComposite::targetAccessMask();
    }

    static constexpr VkImageLayout targetLayout()
    {
        return PipelineDepthOfFieldComposite::targetLayout();
    }

    static constexpr VkImageUsageFlags targetUsage()
    {
        return PipelineDepthOfFieldComposite::targetUsage();
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:
                return PipelineDepthOfFieldPrepare::stageFlagsForParam(PipelineDepthOfFieldPrepare::INPUT_IMAGE)
                    | PipelineDepthOfFieldComposite::stageFlagsForParam(PipelineDepthOfFieldComposite::INPUT_IMAGE);
            case INPUT_ZBUFFER:
                return PipelineDepthOfFieldPrepare::stageFlagsForParam(PipelineDepthOfFieldPrepare::INPUT_ZBUFFER)
                    | PipelineDepthOfFieldComposite::stageFlagsForParam(PipelineDepthOfFieldComposite::INPUT_ZBUFFER);
            case DOF_PARAMS:
                return PipelineDepthOfFieldPrepare::stageFlagsForParam(PipelineDepthOfFieldPrepare::DOF_PARAMS)
                    | PipelineDepthOfFieldTiles::stageFlagsForParam(PipelineDepthOfFieldTiles::DOF_PARAMS)
                    | PipelineDepthOfFieldGather::stageFlagsForParam(PipelineDepthOfFieldGather::DOF_PARAMS)
                    | PipelineDepthOfFieldScatter::stageFlagsForParam(PipelineDepthOfFieldScatter::DOF_PARAMS)
                    | PipelineDepthOfFieldComposite::stageFlagsForParam(PipelineDepthOfFieldComposite::DOF_PARAMS);
            default:
                return 0;
        }
    }

    // Stage flags of the internal images descriptors.
    static constexpr VkShaderStageFlags internalStageFlags()
    {
        return PipelineDepthOfFieldTiles::stageFlagsForParam(PipelineDepthOfFieldTiles::INPUT_IMAGE)
            | PipelineDepthOfFieldGather::stageFlagsForParam(PipelineDepthOfFieldGather::INPUT_IMAGE)
            | PipelineDepthOfFieldGather::stageFlagsForParam(PipelineDepthOfFieldGather::INPUT_TILES)
            | PipelineDepthOfFieldScatter::stageFlagsForParam(PipelineDepthOfFieldScatter::INPUT_HIGHLIGHTS)
            | PipelineDepthOfFieldScatter::stageFlagsForParam(PipelineDepthOfFieldScatter::INPUT_IMAGE)
            | PipelineDepthOfFieldScatter::stageFlagsForParam(PipelineDepthOfFieldScatter::INPUT_FOREGROUND)
            | PipelineDepthOfFieldComposite::stageFlagsForParam(PipelineDepthOfFieldComposite::INPUT_BACKGROUND)
            | PipelineDepthOfFieldComposite::stageFlagsForParam(PipelineDepthOfFieldComposite::INPUT_FOREGROUND)
            | PipelineDepthOfFieldComposite::stageFlagsForParam(PipelineDepthOfFieldComposite::INPUT_SCATTER);
    }

    static VkImageUsageFlags internalUsage()
    {
        return PipelineDepthOfFieldPrepare::targetUsage()
            | PipelineDepthOfFieldTiles::targetUsage()
            | PipelineDepthOfFieldGather::targetUsage()
            | PipelineDepthOfFieldScatter::targetUsage()
            | DescriptorSetCombinedImageSampler::imageUsage();
    }

private:
    PipelineDepthOfFieldPrepare*    _pipelinePrepare    = nullptr;
    PipelineDepthOfFieldTiles*      _pipelineTiles      = nullptr;
    PipelineDepthOfFieldGather*     _pipelineGather     = nullptr;
    PipelineDepthOfFieldScatter*    _pipelineScatter    = nullptr;
    PipelineDepthOfFieldComposite*  _pipelineComposite  = nullptr;
};
