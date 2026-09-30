#include <renderpass/IRenderPass.h>


IRenderPass::IRenderPass(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache)
    : _device(device)
    , _pipelineCache(pipelineCache)
{
}