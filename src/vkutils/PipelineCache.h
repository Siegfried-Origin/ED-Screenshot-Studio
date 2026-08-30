#pragma once

#include <vkutils/Device.h>

#include <filesystem>


namespace GPU
{
    class PipelineCache
    {
    public:
        PipelineCache(GPU::Device* device, const std::filesystem::path& pathCache);

        VkPipelineCache pipelineCache() const { return _pipelineCache; }

        virtual ~PipelineCache();

    private:
        Device* _pDevice = nullptr;
        std::filesystem::path _pathCache;

        VkPipelineCache _pipelineCache = VK_NULL_HANDLE;
    };
}