#pragma once

#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <pipeline/dof/PipelineDepthOfFieldBackground.h>
#include <pipeline/dof/PipelineDepthOfFieldComposite.h>
#include <pipeline/dof/PipelineDepthOfFieldGather.h>
#include <pipeline/dof/PipelineDepthOfFieldMasks.h>
#include <pipeline/dof/PipelineDepthOfFieldPrepare.h>
#include <pipeline/dof/PipelineDepthOfFieldTiles.h>

#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <shader/bindings/masks/local_masks.h>

#include <array>
#include <cstdint>
#include <vector>


// ----------------------------------------------------------------------------
// Internal resources for the depth of field effect
// ------------------------------------------------
// Intermediate images at the processing resolution: prepared image (color +
// CoC) and its depth, background hidden by the blurred objects and its
// depth, max CoC tiles, blurred layers and the local masks blurred with them.
// At full resolution: the ZBuffer of the masks applied after the depth of
// field.
// ----------------------------------------------------------------------------

class DepthOfFieldResources
{
public:
    DepthOfFieldResources(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        VkFormat format,
        VkShaderStageFlags masksZbufferStageFlags
    );

    virtual ~DepthOfFieldResources();

    // Full resolution size of the image to process, and quality (see
    // DepthOfField::downscale()).
    virtual void resize(uint32_t width, uint32_t height, bool highQuality);

    GPU::Image& prepared()      const { return *_prepared; }
    GPU::Image& depth()         const { return *_depth; }
    GPU::Image& background()    const { return *_background; }
    GPU::Image& backgroundDepth() const { return *_backgroundDepth; }
    GPU::Image& tiles()         const { return *_tiles; }
    GPU::Image& blurred()       const { return *_blurred; }
    GPU::Image& masksZbuffer()  const { return *_masksZbuffer; }

    // Channels 4 * i to 4 * i + 3 of the blurred masks.
    GPU::Image& blurredMasks(size_t i) const { return *_blurredMasks[i]; }

    const DescriptorSetCombinedImageSampler& preparedSource()       const { return *_preparedDescriptor; }
    const DescriptorSetCombinedImageSampler& depthSource()          const { return *_depthDescriptor; }
    const DescriptorSetCombinedImageSampler& backgroundSource()     const { return *_backgroundDescriptor; }
    const DescriptorSetCombinedImageSampler& backgroundDepthSource() const { return *_backgroundDepthDescriptor; }
    const DescriptorSetCombinedImageSampler& tilesSource()          const { return *_tilesDescriptor; }
    const DescriptorSetCombinedImageSampler& blurredSource()        const { return *_blurredDescriptor; }

    // The masks ZBuffer, then the blurred masks (see local_masks.h).
    const DescriptorSetCombinedImageSampler& masksZbufferSource()   const { return *_masksZbufferDescriptor; }

    static std::vector<std::vector<VkDescriptorSetLayoutBinding>> layoutBindings(VkShaderStageFlags masksZbufferStageFlags);

    static constexpr VkFormat TILES_FORMAT = VK_FORMAT_R16_SFLOAT;

    // log2 of the depth, see dof_prepare.frag.
    static constexpr VkFormat DEPTH_FORMAT = VK_FORMAT_R16_SFLOAT;

    // log2 of the depth and presence of the background, see
    // dof_background.frag.
    static constexpr VkFormat BACKGROUND_DEPTH_FORMAT = VK_FORMAT_R16G16_SFLOAT;

    // Raw depth and sharp part, see dof_composite.frag.
    static constexpr VkFormat MASKS_ZBUFFER_FORMAT = VK_FORMAT_R32G32_SFLOAT;

    // Weights of the masks, see dof_masks.frag.
    static constexpr VkFormat BLURRED_MASKS_FORMAT = VK_FORMAT_R8G8B8A8_UNORM;

private:
    void createImages(uint32_t width, uint32_t height, bool highQuality);
    void destroyImages();

    const GPU::Device& _device;

    VkFormat _format;

    VkSampler _sampler = VK_NULL_HANDLE;

    GPU::Image* _prepared       = nullptr;
    GPU::Image* _depth          = nullptr;
    GPU::Image* _background     = nullptr;
    GPU::Image* _backgroundDepth = nullptr;
    GPU::Image* _tiles          = nullptr;
    GPU::Image* _blurred        = nullptr;
    GPU::Image* _masksZbuffer   = nullptr;

    std::array<GPU::Image*, DOF_BLURRED_MASKS_IMAGES> _blurredMasks = {};

    DescriptorSetCombinedImageSampler* _preparedDescriptor      = nullptr;
    DescriptorSetCombinedImageSampler* _depthDescriptor         = nullptr;
    DescriptorSetCombinedImageSampler* _backgroundDescriptor    = nullptr;
    DescriptorSetCombinedImageSampler* _backgroundDepthDescriptor = nullptr;
    DescriptorSetCombinedImageSampler* _tilesDescriptor         = nullptr;
    DescriptorSetCombinedImageSampler* _blurredDescriptor       = nullptr;
    DescriptorSetCombinedImageSampler* _masksZbufferDescriptor  = nullptr;
};


// ----------------------------------------------------------------------------
// Depth of field effect
// ---------------------
// Thin lens depth of field from the ZBuffer saved with the screenshot, at a
// reduced resolution with max CoC tiles. The gather splits the samples into
// CoC layers composited from back to front, which handles the occlusions,
// after the layered rendering of Dr. Bokeh. The background hidden by the
// blurred objects is reconstructed by mirroring the visible one, as a second
// layer of the image. The local masks are blurred with the same weights, apart
// from the image.
// See: https://www.iryoku.com/next-generation-post-processing-in-call-of-duty-advanced-warfare/
//      https://openaccess.thecvf.com/content/CVPR2024/html/Sheng_Dr._Bokeh_DiffeRentiable_Occlusion-aware_Bokeh_Rendering_CVPR_2024_paper.html
//
// Two qualities: fast, for editing, and high, for the final image (full
// resolution up to a size, denser samples and more layers).
// ----------------------------------------------------------------------------

class DepthOfField : public IRenderPass
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_ZBUFFER,
        DOF_PARAMS,
        MASKS_PARAMS,
        INPUT_BRUSH_MASKS,
        N_PARAMS
    };

    // Sampling of the bokeh filter, see DepthOfFieldParams.
    struct Sampling
    {
        float ringSpacing;
        float maxRings;
        float layerCount;
    };

    DepthOfField(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    virtual ~DepthOfField();

    virtual void resize(uint32_t width, uint32_t height, bool highQuality);

    // The input image and the ZBuffer are read at full resolution. The
    // internal resources must have been resized to the same size and
    // quality. The masks ZBuffer of the internal resources is written too.
    virtual void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& zbuffer,
        const DescriptorSetUniformBuffer& dofParams,
        DepthOfFieldResources& internalResources,
        VkImageView target
    ) const;

    // Blurs the first channelCount channels of the masks (see
    // DepthOfFieldMasksParams) into the blurred masks of the internal
    // resources, with the blur of the last cmdRender(). A preview has fewer
    // samples, to follow a setting being dragged.
    virtual void cmdRenderMasks(
        VkCommandBuffer commandBuffer,
        const DescriptorSetUniformBuffer& dofParams,
        const DescriptorSetUniformBuffer& masksParams,
        const DescriptorSetCombinedImageSampler& brushMasks,
        int channelCount,
        bool preview,
        DepthOfFieldResources& internalResources
    ) const;

    // Processing resolution and limits for a full resolution image size.
    // The processing resolution is reduced so the cost of the effect does
    // not grow with the image size.

    // Ratio between the full and the processing resolutions (power of 2).
    static uint32_t downscale(uint32_t width, uint32_t height, bool highQuality);

    // Largest circle of confusion radius (full resolution pixels).
    static float maxRadius(uint32_t width, uint32_t height);

    // Size of the max CoC tiles (processing resolution pixels): at least the
    // largest CoC radius so the 3x3 neighboring tiles cover any CoC.
    static uint32_t tileSize(uint32_t width, uint32_t height, bool highQuality);

    static Sampling sampling(bool highQuality);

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
                    | PipelineDepthOfFieldBackground::stageFlagsForParam(PipelineDepthOfFieldBackground::DOF_PARAMS)
                    | PipelineDepthOfFieldGather::stageFlagsForParam(PipelineDepthOfFieldGather::DOF_PARAMS)
                    | PipelineDepthOfFieldMasks::stageFlagsForParam(PipelineDepthOfFieldMasks::DOF_PARAMS);
            case MASKS_PARAMS:
                return PipelineDepthOfFieldMasks::stageFlagsForParam(PipelineDepthOfFieldMasks::MASKS_PARAMS);
            case INPUT_BRUSH_MASKS:
                return PipelineDepthOfFieldMasks::stageFlagsForParam(PipelineDepthOfFieldMasks::INPUT_BRUSH_MASKS);
            default:
                return 0;
        }
    }

    // Stage flags of the internal images descriptors, but the masks ZBuffer
    // (the stages of the masks, see DepthOfFieldResources).
    static constexpr VkShaderStageFlags internalStageFlags()
    {
        return PipelineDepthOfFieldTiles::stageFlagsForParam(PipelineDepthOfFieldTiles::INPUT_IMAGE)
            | PipelineDepthOfFieldGather::stageFlagsForParam(PipelineDepthOfFieldGather::INPUT_IMAGE)
            | PipelineDepthOfFieldGather::stageFlagsForParam(PipelineDepthOfFieldGather::INPUT_DEPTH)
            | PipelineDepthOfFieldGather::stageFlagsForParam(PipelineDepthOfFieldGather::INPUT_TILES)
            | PipelineDepthOfFieldGather::stageFlagsForParam(PipelineDepthOfFieldGather::INPUT_BACKGROUND)
            | PipelineDepthOfFieldGather::stageFlagsForParam(PipelineDepthOfFieldGather::INPUT_BACKGROUND_DEPTH)
            | PipelineDepthOfFieldMasks::stageFlagsForParam(PipelineDepthOfFieldMasks::INPUT_IMAGE)
            | PipelineDepthOfFieldMasks::stageFlagsForParam(PipelineDepthOfFieldMasks::INPUT_DEPTH)
            | PipelineDepthOfFieldMasks::stageFlagsForParam(PipelineDepthOfFieldMasks::INPUT_TILES)
            | PipelineDepthOfFieldMasks::stageFlagsForParam(PipelineDepthOfFieldMasks::INPUT_BACKGROUND)
            | PipelineDepthOfFieldMasks::stageFlagsForParam(PipelineDepthOfFieldMasks::INPUT_BACKGROUND_DEPTH)
            | PipelineDepthOfFieldBackground::stageFlagsForParam(PipelineDepthOfFieldBackground::INPUT_IMAGE)
            | PipelineDepthOfFieldBackground::stageFlagsForParam(PipelineDepthOfFieldBackground::INPUT_DEPTH)
            | PipelineDepthOfFieldComposite::stageFlagsForParam(PipelineDepthOfFieldComposite::INPUT_BLURRED);
    }

    static VkImageUsageFlags internalUsage()
    {
        return PipelineDepthOfFieldPrepare::targetUsage()
            | PipelineDepthOfFieldBackground::targetUsage()
            | PipelineDepthOfFieldTiles::targetUsage()
            | PipelineDepthOfFieldGather::targetUsage()
            | PipelineDepthOfFieldMasks::targetUsage()
            | PipelineDepthOfFieldComposite::targetUsage()
            | DescriptorSetCombinedImageSampler::imageUsage();
    }

private:
    PipelineDepthOfFieldPrepare*    _pipelinePrepare    = nullptr;
    PipelineDepthOfFieldBackground* _pipelineBackground = nullptr;
    PipelineDepthOfFieldTiles*      _pipelineTiles      = nullptr;
    PipelineDepthOfFieldGather*     _pipelineGather     = nullptr;
    PipelineDepthOfFieldMasks*      _pipelineMasks      = nullptr;
    PipelineDepthOfFieldComposite*  _pipelineComposite  = nullptr;
};
