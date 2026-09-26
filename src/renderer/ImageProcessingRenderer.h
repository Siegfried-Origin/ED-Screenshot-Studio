#pragma once

#include <vkutils/Device.h>
#include <vkutils/PipelineCache.h>

class ImageProcessingRenderer
{
public:
    ImageProcessingRenderer(
        GPU::Device*        pDevice,
        GPU::PipelineCache* pPipelineCache
    );

private:
    GPU::Device*        _rDevice        = nullptr;
    GPU::PipelineCache* _rPipelineCache = nullptr;
};