#pragma once

#include <vkutils/Device.h>
#include <vkutils/PipelineCache.h>

class ImageProcessingRenderer
{
public:
    ImageProcessingRenderer(
        const GPU::Device&        device,
        const GPU::PipelineCache& pipelineCache
    );

private:
    const GPU::Device&        _device;
    const GPU::PipelineCache& _pipelineCache;
};