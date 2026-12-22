// ReShade add-on entry point: forwards ReShade events to the Addon instance.

#include "Addon.h"

#include <windows.h>

#include <memory>

using namespace reshade::api;


// Add-on information shown by ReShade. The version comes from the version resource (Version.rc.in).
extern "C" __declspec(dllexport) const char* NAME = "ED Screenshot";
extern "C" __declspec(dllexport) const char* DESCRIPTION =
    "HDR screenshots with depth for Elite Dangerous, captured before post-processing.";
extern "C" __declspec(dllexport) const char* AUTHOR = EDSCREENSHOT_AUTHOR;
extern "C" __declspec(dllexport) const char* WEBSITE = EDSCREENSHOT_URL;
extern "C" __declspec(dllexport) const char* ISSUES = EDSCREENSHOT_URL "/issues";


namespace
{
    std::unique_ptr<Addon> addon;


    void onInitDevice(device* device)
    {
        addon->onInitDevice(device);
    }


    void onDestroyDevice(device* device)
    {
        addon->onDestroyDevice(device);
    }


    void onInitCommandQueue(command_queue* queue)
    {
        addon->onInitCommandQueue(queue);
    }


    void onDestroyCommandQueue(command_queue* queue)
    {
        addon->onDestroyCommandQueue(queue);
    }


    void onBindRenderTargets(command_list* cmdList, uint32_t count, const resource_view* rtvs, resource_view dsv)
    {
        addon->onBindRenderTargets(cmdList, count, rtvs, dsv);
    }


    void onMapBuffer(device* device, resource resource, uint64_t offset, uint64_t size, map_access access, void** data)
    {
        addon->onMapBuffer(device, resource, offset, size, access, data);
    }


    void onUnmapBuffer(device* device, resource resource)
    {
        addon->onUnmapBuffer(device, resource);
    }


    bool onUpdateBuffer(device* device, const void* data, resource resource, uint64_t offset, uint64_t size)
    {
        addon->onUpdateBuffer(device, data, resource, offset, size);
        return false;
    }


    bool onDraw(command_list* cmdList, uint32_t, uint32_t, uint32_t, uint32_t)
    {
        addon->onDraw(cmdList);
        return false;
    }


    bool onDrawIndexed(command_list* cmdList, uint32_t, uint32_t, uint32_t, int32_t, uint32_t)
    {
        addon->onDraw(cmdList);
        return false;
    }


    bool onCopyResource(command_list* cmdList, resource source, resource)
    {
        addon->onCopy(cmdList, source);
        return false;
    }


    bool onCopyTextureRegion(command_list* cmdList, resource source, uint32_t, const subresource_box*,
        resource, uint32_t, const subresource_box*, filter_mode)
    {
        addon->onCopy(cmdList, source);
        return false;
    }


    void onPresent(command_queue* queue, swapchain*, const rect*, const rect*, uint32_t, const rect*)
    {
        addon->onPresent(queue);
    }


    void onReshadePresent(effect_runtime* runtime)
    {
        addon->onReshadePresent(runtime);
    }


    void onDrawOverlay(effect_runtime* runtime)
    {
        addon->onDrawOverlay(runtime);
    }


    void registerEvents()
    {
        reshade::register_event<reshade::addon_event::init_device>(onInitDevice);
        reshade::register_event<reshade::addon_event::destroy_device>(onDestroyDevice);
        reshade::register_event<reshade::addon_event::init_command_queue>(onInitCommandQueue);
        reshade::register_event<reshade::addon_event::destroy_command_queue>(onDestroyCommandQueue);
        reshade::register_event<reshade::addon_event::bind_render_targets_and_depth_stencil>(onBindRenderTargets);
        reshade::register_event<reshade::addon_event::map_buffer_region>(onMapBuffer);
        reshade::register_event<reshade::addon_event::unmap_buffer_region>(onUnmapBuffer);
        reshade::register_event<reshade::addon_event::update_buffer_region>(onUpdateBuffer);
        reshade::register_event<reshade::addon_event::draw>(onDraw);
        reshade::register_event<reshade::addon_event::draw_indexed>(onDrawIndexed);
        reshade::register_event<reshade::addon_event::copy_resource>(onCopyResource);
        reshade::register_event<reshade::addon_event::copy_texture_region>(onCopyTextureRegion);
        reshade::register_event<reshade::addon_event::present>(onPresent);
        reshade::register_event<reshade::addon_event::reshade_present>(onReshadePresent);
        reshade::register_overlay("ED Screenshot", onDrawOverlay);
    }


    void unregisterEvents()
    {
        reshade::unregister_overlay("ED Screenshot", onDrawOverlay);
        reshade::unregister_event<reshade::addon_event::reshade_present>(onReshadePresent);
        reshade::unregister_event<reshade::addon_event::present>(onPresent);
        reshade::unregister_event<reshade::addon_event::copy_texture_region>(onCopyTextureRegion);
        reshade::unregister_event<reshade::addon_event::copy_resource>(onCopyResource);
        reshade::unregister_event<reshade::addon_event::draw_indexed>(onDrawIndexed);
        reshade::unregister_event<reshade::addon_event::draw>(onDraw);
        reshade::unregister_event<reshade::addon_event::update_buffer_region>(onUpdateBuffer);
        reshade::unregister_event<reshade::addon_event::unmap_buffer_region>(onUnmapBuffer);
        reshade::unregister_event<reshade::addon_event::map_buffer_region>(onMapBuffer);
        reshade::unregister_event<reshade::addon_event::bind_render_targets_and_depth_stencil>(onBindRenderTargets);
        reshade::unregister_event<reshade::addon_event::destroy_command_queue>(onDestroyCommandQueue);
        reshade::unregister_event<reshade::addon_event::init_command_queue>(onInitCommandQueue);
        reshade::unregister_event<reshade::addon_event::destroy_device>(onDestroyDevice);
        reshade::unregister_event<reshade::addon_event::init_device>(onInitDevice);
    }
}


BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved)
{
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            if (!reshade::register_addon(module)) {
                return FALSE;
            }

            addon = std::make_unique<Addon>();
            registerEvents();
            break;

        case DLL_PROCESS_DETACH:
            unregisterEvents();
            reshade::unregister_addon(module);

            if (reserved != nullptr) {
                // The process is exiting: the other threads are already gone and
                // the system frees everything, do not run the destructors
                (void)addon.release();
            }
            else {
                addon.reset();
            }
            break;
    }

    return TRUE;
}
