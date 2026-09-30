#pragma once

#include <vkutils/Device.h>
#include <vkutils/PipelineCache.h>


class IRenderPass
{
public:
    IRenderPass(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache
    );

protected:
    const GPU::Device& _device;
    const GPU::PipelineCache& _pipelineCache;
};