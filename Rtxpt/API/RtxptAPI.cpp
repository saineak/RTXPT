#include "RtxptAPI.h"
#include "../Sample.h"

#include <donut/engine/FramebufferFactory.h>
#include <donut/engine/ShaderFactory.h>
#include <donut/engine/CommonRenderPasses.h>
#include <donut/engine/TextureCache.h>
#include <donut/engine/BindingCache.h>
#include <donut/engine/View.h>
#include <donut/app/DeviceManager.h>
#include <donut/app/DeviceManager_API_DX12.h>
#include <donut/core/log.h>
#include <donut/core/json.h>
#include <donut/core/math/math.h>
#include <donut/shaders/light_cb.h>
#include <donut/shaders/view_cb.h>

#include "../LocalConfig.h"

using namespace donut;
using namespace rtxpt;

#ifdef _WIN32
// Use discrete GPU by default on laptops.
extern "C"
{
    // http://developer.download.nvidia.com/devzone/devcenter/gamegraphics/files/OptimusRenderingPolicies.pdf
    __declspec(dllexport) DWORD NvOptimusEnablement = 1;

    // https://gpuopen.com/learn/amdpowerxpressrequesthighperformance/
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

#if defined(RTXPT_D3D_AGILITY_SDK_VERSION)
// Required for Agility SDK on Windows 10. Setup 1.c. 2.a.
// https://devblogs.microsoft.com/directx/gettingstarted-dx12agility/
extern "C"
{
    __declspec(dllexport) extern const UINT D3D12SDKVersion = RTXPT_D3D_AGILITY_SDK_VERSION;
    __declspec(dllexport) extern const char* D3D12SDKPath = ".\\D3D12\\";
}
#endif

static donut::log::Callback g_DonutDefaultCallback = nullptr;

static void SampleLogCallback(donut::log::Severity severity, const char* message)
{
    // This lets us demote some of Streamline errors that aren't errors into warnings
    if (severity == donut::log::Severity::Error)
    {
        std::string msg(message);
        if (msg.find("Don't know the size") != std::string::npos)
            severity = donut::log::Severity::Warning;
        if (msg.find("dlss_gEntry.cpp") != std::string::npos)
        {
            if (msg.find("Unable to find DRS context") != std::string::npos
                || msg.find("NGX indicates DLSS-G is not available") != std::string::npos)
                severity = donut::log::Severity::Warning;
        }
        if (msg.find("Missing NGX context") != std::string::npos
            || msg.find("Unable to find NGX ") != std::string::npos
            || msg.find("NvAPI_D3D_Sleep") != std::string::npos)
            severity = donut::log::Severity::Warning;
    }
    // if (std::string(message).find(std::string("PFunPresentBefore failed The application made a call that is invalid")) != std::string::npos)
    // {
    //     int dbg = 0; dbg++;
    // }

    g_DonutDefaultCallback(severity, message);
}

namespace rtxpt {
    struct RtxApplicationImpl {
        app::DeviceManager* device_manager = nullptr; 
        Sample* sample = nullptr; 
        SampleUI* gui = nullptr; 
         
        CommandLineOptions cmdline;
    };
}

#if DONUT_WITH_STREAMLINE
#include "donut/app/StreamlineInterface.h"
#endif

using namespace donut::app;
 

RtxApplication::RtxApplication() {
    impl = new RtxApplicationImpl();
}

RtxApplication::~RtxApplication() {
    if (impl->gui) impl->device_manager->RemoveRenderPass(impl->gui);
    impl->device_manager->RemoveRenderPass(impl->sample);

    impl->device_manager->GetDevice()->waitForIdle();
	//顺序非常重要，要先删除sample和gui才能调用Shutdown！
    delete impl->sample;
    delete impl->gui;
    impl->device_manager->Shutdown();
    delete impl->device_manager;
    delete impl;
}

void RtxApplication::SetExecutablePath(const char* path) {
    app::SetDirectoryWithExecutable(path);
}
  
int RtxApplication::Init(nvrhi::IDevice* device) {
    //initialize();

    //device = NV;

    char currentDir[MAX_PATH];
	GetCurrentDirectory(MAX_PATH, currentDir);

    printf("Current Dir: %s\n", currentDir);

    g_DonutDefaultCallback = donut::log::GetCallback();
    donut::log::SetCallback(SampleLogCallback);

    // app::GetGraphicsAPIFromCommandLine(__argc, __argv);

    if (device) {
        impl->device_manager = new DeviceManager_API_DX12(device);
    }
    else {
        impl->device_manager = app::DeviceManager::Create(nvrhi::GraphicsAPI::D3D12);
    }

    app::DeviceCreationParameters deviceParams;
    deviceParams.backBufferWidth = 0;   // initialized from CmdLine
    deviceParams.backBufferHeight = 0;  // initialized from CmdLine
    deviceParams.swapChainSampleCount = 1;
    deviceParams.swapChainBufferCount = 3;
    deviceParams.startFullscreen = false;
    deviceParams.startBorderless = false;
    deviceParams.vsyncEnabled = true;
    deviceParams.enableRayTracingExtensions = true;
#if DONUT_WITH_DX12
#if defined(RTXPT_D3D_AGILITY_SDK_VERSION)
    deviceParams.featureLevel = D3D_FEATURE_LEVEL_12_2;
    static const UUID D3D12ExperimentalShaderModels = { 0x76f5573e, 0xf13a, 0x40f5, {0xb2, 0x97, 0x81, 0xce, 0x9e, 0x18, 0x93, 0x3f} };
    static const UUID D3D12StateObjectsExperiment = { 0x398a7fd6, 0xa15a, 0x42c1, {0x96, 0x05, 0x4b, 0xd9, 0x99, 0x9a, 0x61, 0xaf} };
    static const UUID D3D12RaytracingExperiment = { 0xb56e238b, 0xe886, 0x46d8, {0x9b, 0xe1, 0x34, 0x10, 0x30, 0x31, 0x45, 0x09} };
    UUID Features[] = { D3D12ExperimentalShaderModels }; //, D3D12StateObjectsExperiment }; //, D3D12RaytracingExperiment };
    HRESULT ok = D3D12EnableExperimentalFeatures(_countof(Features), Features, nullptr, nullptr);
#else
    deviceParams.featureLevel = D3D_FEATURE_LEVEL_12_1;
#endif
#endif
#if defined(_DEBUG)
    deviceParams.enableDebugRuntime = true;
    deviceParams.enableWarningsAsErrors = true;
    deviceParams.enableNvrhiValidationLayer = true;
    deviceParams.enableGPUValidation = false;       // <- this severely impact performance but is good to enable from time to time
#endif
    deviceParams.supportExplicitDisplayScaling = true;

#if DONUT_WITH_STREAMLINE
    deviceParams.checkStreamlineSignature = true;   // <- Set to false if you're using a local build of streamline
    deviceParams.streamlineAppId = 231313132;
#if defined(_DEBUG)
    deviceParams.enableStreamlineLog = true;
#endif
#endif

#if DONUT_WITH_VULKAN
    deviceParams.requiredVulkanDeviceExtensions.push_back("VK_KHR_buffer_device_address");
    deviceParams.requiredVulkanDeviceExtensions.push_back("VK_KHR_format_feature_flags2");

    // Attachment 0 not written by fragment shader; undefined values will be written to attachment (OMM baker)
    deviceParams.ignoredVulkanValidationMessageLocations.push_back(0x0000000023e43bb7);

    // vertex shader writes to output location 0.0 which is not consumed by fragment shader (OMM baker)
    deviceParams.ignoredVulkanValidationMessageLocations.push_back(0x000000000609a13b);

    // vkCmdPipelineBarrier2(): pDependencyInfo.pBufferMemoryBarriers[0].dstAccessMask bit VK_ACCESS_SHADER_READ_BIT
    // is not supported by stage mask (Unhandled VkPipelineStageFlagBits)
    // Vulkan validation layer not supporting OMM?
    deviceParams.ignoredVulkanValidationMessageLocations.push_back(0x00000000591f70f2);

    // vkCmdPipelineBarrier2(): pDependencyInfo->pBufferMemoryBarriers[0].dstAccessMask(VK_ACCESS_SHADER_READ_BIT) is not supported by stage mask(VK_PIPELINE_STAGE_2_MICROMAP_BUILD_BIT_EXT)
    // Vulkan Validaiotn layer not supporting OMM bug
    deviceParams.ignoredVulkanValidationMessageLocations.push_back(0x000000005e6e827d);
#endif

    deviceParams.enablePerMonitorDPI = true;

    std::string preferredScene = "bistro-programmer-art.scene.json"; // "kitchen.scene.json";
    LocalConfig::PreferredSceneOverride(preferredScene);

    CommandLineOptions cmdLine;

#if 1 // use a bit larger window by default if screen large enough
    glfwInit();
    const auto primMonitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = (primMonitor != nullptr) ? glfwGetVideoMode(primMonitor) : (nullptr);
    if (mode->width > 2560 && mode->height > 1440)
    {
        cmdLine.width = 2560;
        cmdLine.height = 1440;
    }
#endif

    //if (!cmdLine.InitFromCommandLine(__argc, __argv))
    //{
    //    return 1;
    //}

    if (!cmdLine.scene.empty())
    {
        preferredScene = cmdLine.scene;
    }

    if (cmdLine.nonInteractive)
    {
        donut::log::EnableOutputToMessageBox(false);
    }

    if (cmdLine.debug)
    {
        deviceParams.enableDebugRuntime = true;
        deviceParams.enableNvrhiValidationLayer = true;
    }

    //if (cmdLine.useVulkan && std::string(g_windowTitle) == "RTX Path Tracing v1.7.0")   // temporary workaround for 1.7.0 until bug fixed - sorry
    //{
    //    deviceParams.enableDebugRuntime = false;
    //}

#if RTXPT_D3D_AGILITY_SDK_VERSION == 717
        // currently broken!
    deviceParams.enableDebugRuntime = deviceParams.enableNvrhiValidationLayer = false;
#endif

    deviceParams.backBufferWidth = cmdLine.width;
    deviceParams.backBufferHeight = cmdLine.height;
    deviceParams.startFullscreen = cmdLine.fullscreen;

    if (cmdLine.noWindow || device)
    {
        if (!impl->device_manager->CreateHeadlessDevice(deviceParams))
        {
            log::fatal("CreateDeviceAndSwapChain failed: Cannot initialize a graphics device with the requested parameters");
            return 3;
        }
    }
    else
    {
        if (!impl->device_manager->CreateWindowDeviceAndSwapChain(deviceParams, ""))
        {
            log::fatal("Cannot initialize a graphics device with the requested parameters");
            return 3;
        }
        HelpersRegisterActiveWindow();
    }

    if (!impl->device_manager->GetDevice()->queryFeatureSupport(nvrhi::Feature::RayTracingPipeline))
    {
        log::fatal("The graphics device does not support Ray Tracing Pipelines");
        return 4;
    }

    if (!impl->device_manager->GetDevice()->queryFeatureSupport(nvrhi::Feature::RayQuery))
    {
        log::fatal("The graphics device does not support Ray Queries");
        return 4;
    }

    bool NVAPI_SERSupported = impl->device_manager->GetDevice()->getGraphicsAPI() == nvrhi::GraphicsAPI::D3D12 && impl->device_manager->GetDevice()->queryFeatureSupport(nvrhi::Feature::ShaderExecutionReordering);
 
    impl->sample = new Sample(impl->device_manager, cmdLine, g_sampleUIData);
    if (!cmdLine.noWindow) impl->gui = new SampleUI(impl->device_manager, *impl->sample, g_sampleUIData, NVAPI_SERSupported);
 
    if (impl->sample->Init(preferredScene))
    {
        if (impl->gui) impl->gui->Init(impl->sample->GetShaderFactory());
        LocalConfig::PostAppInit(*impl->sample, g_sampleUIData);
        impl->device_manager->AddRenderPassToBack(impl->sample);
        if (impl->gui) impl->device_manager->AddRenderPassToBack(impl->gui);
    }
    else {
        return 5;
    }

    return 0;
}

void RtxApplication::UpdateWindowInfo(float dpi, bool visible, bool focus) {
    impl->device_manager->UpdateWindowInfo(dpi, visible, focus);
}

void RtxApplication::KeyboardUpdate(int key, int scancode, int action, int mods) {
    impl->device_manager->KeyboardUpdate(key, scancode, action, mods);
}

void RtxApplication::KeyboardCharInput(unsigned int unicode, int mods) {
    impl->device_manager->KeyboardCharInput(unicode, mods);
}

void RtxApplication::MousePosUpdate(double xpos, double ypos) {
    impl->device_manager->MousePosUpdate(xpos, ypos);
}

void RtxApplication::MouseButtonUpdate(int button, int action, int mods) {
    impl->device_manager->MouseButtonUpdate(button, action, mods);
}

void RtxApplication::MouseScrollUpdate(double xoffset, double yoffset) {
    impl->device_manager->MouseScrollUpdate(xoffset, yoffset);
}

bool RtxApplication::IsShouldExit() {
    return impl->device_manager->IsShouldExit();
}

void rtxpt::RtxApplication::SetFramebuffer(nvrhi::IFramebuffer* framebuffer) {
    impl->device_manager->SetFramebuffer(framebuffer);
}

void rtxpt::RtxApplication::BeginTick() {
    impl->device_manager->BeginTick();
}

void RtxApplication::Tick() {
    impl->device_manager->Tick();
}

void RtxApplication::Render() {
    impl->device_manager->Render();
}

void rtxpt::RtxApplication::EndTick() {
    impl->device_manager->EndTick(); 
}

