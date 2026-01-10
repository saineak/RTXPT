#include "RtxptAPI.h"
#include "../Sample.h"
#include "../Materials/MaterialsBaker.h"
#include <donut/engine/FramebufferFactory.h>
#include <donut/engine/ShaderFactory.h>
#include <donut/engine/CommonRenderPasses.h>
#include <donut/engine/TextureCache.h>
#include <donut/engine/BindingCache.h>
#include <donut/engine/View.h>
#include <donut/app/DeviceManager.h>
#include <donut/app/DeviceManager_API_DX12.h>
#include <donut/app/Camera.h>
#include <donut/core/log.h>
#include <donut/core/json.h>
#include <donut/core/math/math.h>
#include <donut/shaders/light_cb.h>
#include <donut/shaders/view_cb.h>

#include <donut/engine/SceneTypes.h>

#include "../LocalConfig.h"

using namespace rtxpt;
using namespace donut;
using namespace donut::app;
using namespace donut::engine;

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

static std::shared_ptr<ExtendedSceneTypeFactory> g_ExtendedSceneTypeFactory = std::make_shared<ExtendedSceneTypeFactory>();

namespace rtxpt {
    class RtxApplicationImpl {
	public:
        rtxpt::Renderer renderer;
        rtxpt::Scene scene;
        app::DeviceManager* device_manager = nullptr; 
        Sample* sample = nullptr; 
        SampleUI* gui = nullptr; 
         
        CommandLineOptions cmdline;
        nvrhi::IDevice* device = nullptr; 
    };

    class MeshImpl {
    public:
        std::shared_ptr<MeshInfo> mesh;
    };

    class EntityImpl {
    public:
        std::shared_ptr<SceneGraphNode> node;
        std::shared_ptr<SkinnedMeshJoint> joint;
    };

    class MaterialImpl {
    public:

        std::shared_ptr<TextureData> baseOrDiffuseTexture;
        std::shared_ptr<TextureData> metalRoughOrSpecularTexture; 
        std::shared_ptr<TextureData> normalTexture;
        std::shared_ptr<TextureData> emissiveTexture;
        std::shared_ptr<TextureData> occlusionTexture;
        std::shared_ptr<TextureData> transmissionTexture;
        std::shared_ptr<TextureData> opacityTexture;

        void UpdatePTMaterial() {
            std::shared_ptr<PTMaterial> materialPT = std::dynamic_pointer_cast<MaterialEx>(mat)->PTMaterial;
            if (materialPT) { 
                materialPT->BaseTexture.Loaded = mat->baseOrDiffuseTexture;
               
                if (mat->useSpecularGlossModel) // spec-gloss model is a special case hack where we use metalRoughOrSpecularTexture to store specular color, which is handled as sRGB
                {
                    materialPT->OcclusionRoughnessMetallicTexture.Loaded = mat->metalRoughOrSpecularTexture;
                    materialPT->OcclusionRoughnessMetallicTexture.sRGB = true;
                }
                else {
                    materialPT->OcclusionRoughnessMetallicTexture.Loaded = mat->metalRoughOrSpecularTexture;
                    materialPT->OcclusionRoughnessMetallicTexture.sRGB = false;
                }

                materialPT->NormalTexture.Loaded = mat->normalTexture;
                materialPT->EmissiveTexture.Loaded = mat->emissiveTexture;
                materialPT->TransmissionTexture.Loaded = mat->transmissionTexture;

                // Toggles for the textures. Only effective if the corresponding texture is non-null.
                materialPT->EnableBaseTexture = mat->enableBaseOrDiffuseTexture;
                materialPT->EnableOcclusionRoughnessMetallicTexture = mat->enableMetalRoughOrSpecularTexture;
                materialPT->EnableNormalTexture = mat->enableNormalTexture;
                materialPT->EnableEmissiveTexture = mat->enableEmissiveTexture;
                materialPT->EnableTransmissionTexture = mat->enableTransmissionTexture;

                materialPT->BaseOrDiffuseColor = mat->baseOrDiffuseColor;
                materialPT->SpecularColor = mat->specularColor;
                materialPT->EmissiveColor = mat->emissiveColor;

                materialPT->EmissiveIntensity = mat->emissiveIntensity;
                materialPT->Metalness = mat->metalness;
                materialPT->Roughness = mat->roughness;
                materialPT->Opacity = mat->opacity;
                materialPT->AlphaCutoff = mat->alphaCutoff;
                materialPT->TransmissionFactor = mat->transmissionFactor;
                //materialPT->DiffuseTransmissionFactor = material.diffuseTransmissionFactor;
                materialPT->NormalTextureScale = mat->normalTextureScale;
                //materialPT->IoR = material.ior;
                materialPT->UseSpecularGlossModel = mat->useSpecularGlossModel;
                materialPT->MetalnessInRedChannel = mat->metalnessInRedChannel;
                //materialPT->ThinSurface = material.thinSurface;
                //materialPT->ExcludeFromNEE = material.excludeFromNEE;
                //materialPT->PSDExclude = material.psdExclude;
                //materialPT->PSDDominantDeltaLobe = material.psdDominantDeltaLobe;
                //materialPT->NestedPriority = material.nestedPriority;
                //materialPT->VolumeAttenuationDistance = material.volumeAttenuationDistance;
                //materialPT->VolumeAttenuationColor = material.volumeAttenuationColor;
                //materialPT->ShadowNoLFadeout = material.shadowNoLFadeout;

                materialPT->EnableAlphaTesting =
                    (mat->domain == donut::engine::MaterialDomain::AlphaTested || 
                        mat->domain == donut::engine::MaterialDomain::TransmissiveAlphaTested);

                materialPT->EnableTransmission =
                    (mat->domain == donut::engine::MaterialDomain::Transmissive || 
                        mat->domain == donut::engine::MaterialDomain::TransmissiveAlphaBlended || 
                        mat->domain == donut::engine::MaterialDomain::TransmissiveAlphaTested);
           
                materialPT->GPUDataDirty = true;
            }
        }
 
        std::shared_ptr<donut::engine::Material> mat;
    };

    class JointInstanceImpl {
    public:

        static std::shared_ptr<JointInstance> CreateSkinTree(SceneGraph* graph, std::shared_ptr<SkinnedMeshInstance> skinned_instance, std::shared_ptr<Mesh::Joint> joint, std::shared_ptr<JointInstance> parent = nullptr) {

            std::shared_ptr<JointInstance> inst = std::make_shared<JointInstance>();

            auto node = std::make_shared<SceneGraphNode>();
            inst->impl->node = node;

            node->SetName(joint->name);
            node->SetTranslation({ joint->position.x, joint->position.y,joint->position.z });
            node->SetRotation({ joint->rotation.x, joint->rotation.y,joint->rotation.z,joint->rotation.w });
            node->SetScaling({ joint->scale.x, joint->scale.y,joint->scale.z });

            node->SetLeaf(std::make_shared<SkinnedMeshReference>(skinned_instance));

            auto dm = joint->inverse_bind_matrix.data;

            if (parent) { 
                SkinnedMeshJoint j;
                j.node = node;
                j.inverseBindMatrix =
                    dm::float4x4(
                        dm[0][0], dm[0][1], dm[0][2], dm[0][3],
                        dm[1][0], dm[1][1], dm[1][2], dm[1][3],
                        dm[2][0], dm[2][1], dm[2][2], dm[2][3],
                        dm[3][0], dm[3][1], dm[3][2], dm[3][3]
                    );
                skinned_instance->joints.push_back(j);

                graph->Attach(parent->impl->node, node);
                parent->children.push_back(inst);
            }
 
            for (auto i : joint->children) {
                CreateSkinTree(graph, skinned_instance, i, inst);
            }

            return inst;
        }

        std::shared_ptr<SceneGraphNode> node;
    };
    
}

RtxApplication* RtxApplication::Instance = nullptr;

RtxApplication::RtxApplication() {
    impl = new RtxApplicationImpl();
    Instance = this;
}

RtxApplication::~RtxApplication() {
    impl->device_manager->GetDevice()->waitForIdle();

    if (impl->gui) impl->device_manager->RemoveRenderPass(impl->gui);
    if (impl->sample) impl->device_manager->RemoveRenderPass(impl->sample);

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

#define StreamlineAppId 231313132
#define CheckStreamlineSignature true

#if defined(_DEBUG)
#define EnableStreamlineLog true
#else
#define EnableStreamlineLog false
#endif

void RtxApplication::Streamline_InitializePreDevice() {
    DeviceManager::Streamline_InitializePreDevice(nvrhi::GraphicsAPI::D3D12, StreamlineAppId, CheckStreamlineSignature, EnableStreamlineLog);

    //Streamline使用了奇怪的hock方式拦截dll，这里是为了保证诱使dxgi.dll被正常hock
    nvrhi::RefCountPtr<IDXGIFactory> factory;
    CreateDXGIFactory(IID_PPV_ARGS(&factory)); 
}

void RtxApplication::Streamline_InitializeDeviceDX(nvrhi::IDevice* device) {
    DeviceManager::Streamline_SetD3DDevice(device->getNativeObject(nvrhi::ObjectTypes::D3D12_Device));
    DeviceManager::Streamline_InitializeDeviceDX(device);
    impl->device = device; 
}

int RtxApplication::Init(std::string scene) {
    char currentDir[MAX_PATH];
	GetCurrentDirectory(MAX_PATH, currentDir);

    printf("Current Dir: %s\n", currentDir);

    g_DonutDefaultCallback = donut::log::GetCallback();
    donut::log::SetCallback(SampleLogCallback);

    if (impl->device) {
        impl->device_manager = new DeviceManager_API_DX12(impl->device);
    }
    else {
        impl->device_manager = app::DeviceManager::Create(nvrhi::GraphicsAPI::D3D12);
    }
    // app::GetGraphicsAPIFromCommandLine(__argc, __argv);
 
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
    deviceParams.checkStreamlineSignature = CheckStreamlineSignature;   // <- Set to false if you're using a local build of streamline
    deviceParams.streamlineAppId = StreamlineAppId;
#if defined(_DEBUG)
    deviceParams.enableStreamlineLog = EnableStreamlineLog;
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

    std::string preferredScene = scene; // "kitchen.scene.json";
    //LocalConfig::PreferredSceneOverride(preferredScene);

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

    if (cmdLine.noWindow || impl->device)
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

void rtxpt::Renderer::SetFramebuffer(nvrhi::IFramebuffer* framebuffer) { 
    RtxApplication::Instance->impl->device_manager->SetFramebuffer(framebuffer);
}

rtxpt::Renderer* rtxpt::RtxApplication::GetRenderer() {
    return &impl->renderer; 
}

rtxpt::Scene* rtxpt::RtxApplication::GetScene() {
    return &impl->scene; 
}

rtxpt::Vector3F rtxpt::Renderer::GetCameraPosition() {
    Sample* sample = RtxApplication::Instance->impl->sample;
    auto p = sample->GetCurrentCamera().GetPosition();
    return rtxpt::Vector3F(p.x, p.y, p.z);
}

void rtxpt::Renderer::SetCameraPosition(Vector3F value) {
    Sample* sample = RtxApplication::Instance->impl->sample;
    const_cast<donut::app::FirstPersonCamera*>(&sample->GetCurrentCamera())->SetPosition({ value.x,value.y,value.z });
}

void rtxpt::Renderer::SetCameraRotation(float roll, float pitch, float yaw) {
    Sample* sample = RtxApplication::Instance->impl->sample;
    const_cast<donut::app::FirstPersonCamera*>(&sample->GetCurrentCamera())->SetRotation(roll, pitch, yaw);
}

void rtxpt::Renderer::SetCameraFixRotation(float roll, float pitch, float yaw) {
    Sample* sample = RtxApplication::Instance->impl->sample;
    const_cast<donut::app::FirstPersonCamera*>(&sample->GetCurrentCamera())->SetFixRotation(roll, pitch, yaw);
}

void rtxpt::Renderer::SetCameraFOV(float value) {
    Sample* sample = RtxApplication::Instance->impl->sample;
    sample->SetCameraFOV(value);
}

void rtxpt::Renderer::SetCustormProjMatrix(const Matrix4x4& value, bool enabled) {
    Sample* sample = RtxApplication::Instance->impl->sample;
    float4x4 cv = float4x4(
        &value.data[0][0],
        &value.data[1][0],
        &value.data[2][0],
        &value.data[3][0]
    ); 
     
    sample->setCustormProjMatrix(cv);
    sample->setUseCustormProjMatrix(enabled);
}

void rtxpt::Renderer::SetCustormViewMatrix(const Matrix4x4& value, bool enabled) {
    Sample* sample = RtxApplication::Instance->impl->sample;
    donut::app::FirstPersonCamera* cam = const_cast<donut::app::FirstPersonCamera*>(&sample->GetCurrentCamera());
    affine3 cv = affine3(
        &value.data[0][0],
        &value.data[1][0],
        &value.data[2][0],
        &value.data[3][0]
    ); 

    cam->SetCustormViewMatrix(cv);
    cam->SetUseCustormViewMatrix(enabled); 
}

void rtxpt::Scene::AddEntity(std::shared_ptr<Entity> entity) {
    Sample* sample = RtxApplication::Instance->impl->sample;
 
    sample->GetScene()->GetSceneGraph()->Attach(
        sample->GetScene()->GetSceneGraph()->GetRootNode(),
		entity->impl->node
    );
 
    //std::shared_ptr<SceneGraphNode> cube;
    //std::shared_ptr<SceneGraphNode> skin;

    //if (std::dynamic_pointer_cast<SkinnedMeshEntity>(entity)) {
    //    auto sssrc = std::dynamic_pointer_cast<SkinnedMeshInstance>(entity->impl->node->GetLeaf());

    //    auto test = sample->GetScene()->TestLoad();
    //     

    //    cube = test->m_Children[0]->m_Children[0];
    //    skin = test->m_Children[0]->m_Children[1];


    //    auto cubesrc = std::dynamic_pointer_cast<SkinnedMeshInstance>(cube->GetLeaf());

    // /*   std::dynamic_pointer_cast<SkinnedMeshInstance>(cube->GetLeaf())->m_Mesh = sssrc->m_Mesh;
    //    std::dynamic_pointer_cast<SkinnedMeshInstance>(cube->GetLeaf())->m_PrototypeMesh = sssrc->m_Mesh;
    //    std::dynamic_pointer_cast<SkinnedMeshInstance>(cube->GetLeaf())->joints = sssrc->joints;

    //    std::dynamic_pointer_cast<SkinnedMeshReference>(skin->GetLeaf())->m_Instance = sssrc;
    //    std::dynamic_pointer_cast<SkinnedMeshReference>(skin->m_Children[0]->GetLeaf())->m_Instance = sssrc;
    //    std::dynamic_pointer_cast<SkinnedMeshReference>(skin->m_Children[0]->m_Children[0]->GetLeaf())->m_Instance = sssrc;
    //    std::dynamic_pointer_cast<SkinnedMeshReference>(skin->m_Children[0]->m_Children[0]->m_Children[0]->GetLeaf())->m_Instance = sssrc;*/


    //    skin->m_Children[0]->m_Children[0]->SetTranslation({ 1,1,1 });

    //    sample->GetScene()->GetSceneGraph()->Attach(
    //        sample->GetScene()->GetSceneGraph()->GetRootNode(),
    //        cube
    //    );

    //    cube->SetTranslation({ 0,10,10 });

    //    sample->GetScene()->GetSceneGraph()->Attach(
    //        sample->GetScene()->GetSceneGraph()->GetRootNode(),
    //        skin
    //    );
    //} 
}

void rtxpt::Scene::RemoveEntity(std::shared_ptr<Entity> entity) {
    Sample* sample = RtxApplication::Instance->impl->sample;

    sample->GetScene()->GetSceneGraph()->Detach(
        entity->impl->node
    );
}

void rtxpt::Scene::Refresh() {
    Sample* sample = RtxApplication::Instance->impl->sample;

    sample->Refresh();
}

void rtxpt::Renderer::_EnvironmentMap::SetTexture(nvrhi::TextureHandle value) {
    Sample* sample = RtxApplication::Instance->impl->sample;
    std::shared_ptr<TextureData> texture = std::make_shared<TextureData>();
    texture->texture = value;
    texture->arraySize = value->getDesc().arraySize;
    texture->format = value->getDesc().format;

    sample->SetEnvMapOverrideTexture(texture);
}

void rtxpt::Renderer::_EnvironmentMap::SetTintColor(ColorF value) {
    g_sampleUIData.EnvironmentMapParams.TintColor.x = value.r;
    g_sampleUIData.EnvironmentMapParams.TintColor.y = value.g;
    g_sampleUIData.EnvironmentMapParams.TintColor.z = value.b; 
}

void rtxpt::Renderer::_EnvironmentMap::SetIntensity(float value) {
    g_sampleUIData.EnvironmentMapParams.Intensity = value;
}

void rtxpt::Renderer::_EnvironmentMap::SetRotation(float roll, float pitch, float yaw) {
    g_sampleUIData.EnvironmentMapParams.RotationXYZ.x = roll;
    g_sampleUIData.EnvironmentMapParams.RotationXYZ.y = pitch;
    g_sampleUIData.EnvironmentMapParams.RotationXYZ.z = yaw;
}

void rtxpt::Renderer::_EnvironmentMap::Enabled(bool enabled) {
    g_sampleUIData.EnvironmentMapParams.Enabled = enabled;
}

nvrhi::IDevice* rtxpt::RtxApplication::GetDevice() {
    return impl->device_manager->GetDevice();
}

void rtxpt::RtxApplication::BeginTick() {
    impl->device_manager->BeginTick();
}

void Renderer::Render() {
    RtxApplication::Instance->impl->device_manager->Render(); 
}

void rtxpt::RtxApplication::EndTick() {
    impl->device_manager->EndTick(); 
}

rtxpt::Material::Material(const Parameters& p) : parameters(p) {
    impl = new MaterialImpl();
    impl->mat = g_ExtendedSceneTypeFactory->CreateMaterial(); 

    impl->baseOrDiffuseTexture = std::make_shared<TextureData>();
    impl->metalRoughOrSpecularTexture = std::make_shared<TextureData>();
    impl->normalTexture = std::make_shared<TextureData>();
    impl->emissiveTexture = std::make_shared<TextureData>();
    impl->occlusionTexture = std::make_shared<TextureData>();
    impl->transmissionTexture = std::make_shared<TextureData>();
    impl->opacityTexture = std::make_shared<TextureData>();

    UpdateParameters();
}

rtxpt::Material::~Material() {
    delete impl;
}

void rtxpt::Material::UpdateParameters() {
    impl->mat->useSpecularGlossModel = parameters.specular_gloss_model;
    impl->mat->domain = static_cast<donut::engine::MaterialDomain>(parameters.domain);

    impl->mat->baseOrDiffuseColor = dm::float3(parameters.base_or_diffuse_color.r, parameters.base_or_diffuse_color.g, parameters.base_or_diffuse_color.b);
    impl->mat->emissiveColor = dm::float3(parameters.emissive_color.r, parameters.emissive_color.g, parameters.emissive_color.b);
    impl->mat->specularColor = dm::float3(parameters.specular_color.r, parameters.specular_color.g, parameters.specular_color.b);

    impl->mat->emissiveIntensity = parameters.emissive_intensity;
    impl->mat->metalness = parameters.metalness;
    impl->mat->roughness = parameters.roughness;
    impl->mat->opacity = parameters.opacity;
    impl->mat->alphaCutoff = parameters.alpha_cutoff;
    impl->mat->transmissionFactor = parameters.transmission_factor;
    impl->mat->normalTextureScale = parameters.normal_texture_scale;
    impl->mat->occlusionStrength = parameters.occlusion_strength;

    impl->mat->enableBaseOrDiffuseTexture = parameters.enable_base_or_diffuse_texture;
    impl->mat->enableMetalRoughOrSpecularTexture = parameters.enable_metal_rough_or_specular_texture;
    impl->mat->enableNormalTexture = parameters.enable_normal_texture;
    impl->mat->enableEmissiveTexture = parameters.enable_emissive_texture;
    impl->mat->enableOcclusionTexture = parameters.enable_occlusion_texture;
    impl->mat->enableTransmissionTexture = parameters.enable_transmission_texture;

    auto DT = RtxApplication::Instance->impl->sample->GetDescriptorTable();

    impl->baseOrDiffuseTexture->texture = parameters.base_or_diffuse_texture;
    if (parameters.base_or_diffuse_texture) {
        impl->baseOrDiffuseTexture->bindlessDescriptor =
            DT->CreateDescriptorHandle(nvrhi::BindingSetItem::Texture_SRV(0, parameters.base_or_diffuse_texture));
    }

    impl->metalRoughOrSpecularTexture->texture = parameters.metal_rough_or_specular_texture; 
    if (parameters.metal_rough_or_specular_texture) {
        impl->metalRoughOrSpecularTexture->bindlessDescriptor =
            DT->CreateDescriptorHandle(nvrhi::BindingSetItem::Texture_SRV(0, parameters.metal_rough_or_specular_texture));
    }

    impl->normalTexture->texture = parameters.normal_texture;
    if (parameters.normal_texture) {
        impl->normalTexture->bindlessDescriptor =
            DT->CreateDescriptorHandle(nvrhi::BindingSetItem::Texture_SRV(0, parameters.normal_texture));
    }

    impl->emissiveTexture->texture = parameters.emissive_texture;
    if (parameters.emissive_texture) {
        impl->emissiveTexture->bindlessDescriptor =
            DT->CreateDescriptorHandle(nvrhi::BindingSetItem::Texture_SRV(0, parameters.emissive_texture));
    }

    impl->occlusionTexture->texture = parameters.occlusion_texture;
    if (parameters.occlusion_texture) {
        impl->occlusionTexture->bindlessDescriptor =
            DT->CreateDescriptorHandle(nvrhi::BindingSetItem::Texture_SRV(0, parameters.occlusion_texture));
    }

    impl->transmissionTexture->texture = parameters.transmission_texture;
    if (parameters.transmission_texture) {
        impl->transmissionTexture->bindlessDescriptor =
            DT->CreateDescriptorHandle(nvrhi::BindingSetItem::Texture_SRV(0, parameters.transmission_texture));
    }

    impl->opacityTexture->texture = parameters.opacity_texture;
    if (parameters.opacity_texture) {
        impl->opacityTexture->bindlessDescriptor =
            DT->CreateDescriptorHandle(nvrhi::BindingSetItem::Texture_SRV(0, parameters.opacity_texture));
    }

    {
        impl->mat->baseOrDiffuseTexture = nullptr;
        impl->mat->metalRoughOrSpecularTexture = nullptr;
        impl->mat->normalTexture = nullptr;
        impl->mat->emissiveTexture = nullptr;
        impl->mat->occlusionTexture = nullptr;
        impl->mat->transmissionTexture = nullptr;
        impl->mat->opacityTexture = nullptr;

        if (parameters.base_or_diffuse_texture)
            impl->mat->baseOrDiffuseTexture = impl->baseOrDiffuseTexture;
        if (parameters.metal_rough_or_specular_texture)
            impl->mat->metalRoughOrSpecularTexture = impl->metalRoughOrSpecularTexture;
        if (parameters.normal_texture)
            impl->mat->normalTexture = impl->normalTexture;
        if (parameters.emissive_texture)
            impl->mat->emissiveTexture = impl->emissiveTexture;
        if (parameters.occlusion_texture)
            impl->mat->occlusionTexture = impl->occlusionTexture;
        if (parameters.transmission_texture)
            impl->mat->transmissionTexture = impl->transmissionTexture;
        if (parameters.opacity_texture)
            impl->mat->opacityTexture = impl->opacityTexture;
    }

    impl->mat->dirty = true;

    std::shared_ptr<PTMaterial> materialPT = std::dynamic_pointer_cast<MaterialEx>(impl->mat)->PTMaterial;
    if (materialPT) {
        const bool wasAlphaTestedEnabled = materialPT->EnableAlphaTesting;
        const bool wasTransmissionEnabled = materialPT->EnableTransmission;
        const bool wasExcludedFromNEE = materialPT->ExcludeFromNEE;
        const float alphaCutoffBefore = materialPT->AlphaCutoff;
        const bool wasSkipRender = materialPT->SkipRender;
        MaterialShadingProperties matPropsBefore = MaterialShadingProperties::Compute(*materialPT);

        impl->UpdatePTMaterial();

        MaterialShadingProperties matPropsAfter = MaterialShadingProperties::Compute(*materialPT);
        const bool excludeFromNEEAfter = materialPT->ExcludeFromNEE;
        const float alphaCutoffAfter = materialPT->AlphaCutoff;

        if (matPropsBefore != matPropsAfter ||
            wasAlphaTestedEnabled != materialPT->EnableAlphaTesting ||
            wasTransmissionEnabled != materialPT->EnableTransmission ||
            wasExcludedFromNEE != materialPT->ExcludeFromNEE ||
            wasSkipRender != materialPT->SkipRender)
        {
            RtxApplication::Instance->impl->sample->GetScene()->GetSceneGraph()->GetRootNode()->InvalidateContent();  
        }

        // The domain change might require a rebuild without the Opaque flag
        if (wasAlphaTestedEnabled != materialPT->EnableAlphaTesting || alphaCutoffBefore != alphaCutoffAfter ||
            matPropsBefore != matPropsAfter || wasSkipRender != materialPT->SkipRender)
            RtxApplication::Instance->impl->gui->GetData().ShaderReloadRequested = 1.0f;
    }
}


rtxpt::Mesh::Mesh() {}

rtxpt::Mesh::Mesh(const Desc& _desc) : desc(_desc) { 
    impl = new MeshImpl();

    impl->mesh = g_ExtendedSceneTypeFactory->CreateMesh();

	impl->mesh->name = "CustomMesh";
    auto buffers = std::make_shared<BufferGroup>();
    impl->mesh->buffers = buffers;

    for (auto i : desc.primitives) {
        impl->mesh->totalIndices += i.indices.size();
        impl->mesh->totalVertices += i.vertices.size(); 
    }
 
    buffers->indexData.resize(impl->mesh->totalIndices);
    buffers->positionData.resize(impl->mesh->totalVertices);
    buffers->normalData.resize(impl->mesh->totalVertices);
    buffers->tangentData.resize(impl->mesh->totalVertices);
    buffers->texcoord1Data.resize(impl->mesh->totalVertices);
    buffers->texcoord2Data.resize(impl->mesh->totalVertices);
    buffers->radiusData.resize(impl->mesh->totalVertices);

    if (_desc.joint_root) {
        buffers->jointData.resize(impl->mesh->totalVertices);
        buffers->weightData.resize(impl->mesh->totalVertices);
    }

    impl->mesh->geometries.resize(desc.primitives.size());

    static std::shared_ptr<donut::engine::Material> null_mat;
    if (!null_mat) null_mat = g_ExtendedSceneTypeFactory->CreateMaterial();

    size_t gid = 0;
    size_t iid = 0; 
    size_t vid = 0;
    for (auto p : desc.primitives) { 

        auto geom = g_ExtendedSceneTypeFactory->CreateMeshGeometry();
        {
            geom->material = p.material ? p.material->impl->mat : null_mat;

            geom->indexOffsetInMesh = iid;
            geom->vertexOffsetInMesh = vid;
            geom->numIndices = p.indices.size();
            geom->numVertices = p.vertices.size();

            switch (p.type)
            {
            case Mesh::Primitive::Type::Triangles:
                geom->type = MeshGeometryPrimitiveType::Triangles;
                break;
            case Mesh::Primitive::Type::Lines:
                geom->type = MeshGeometryPrimitiveType::Lines;
                break;
            case Mesh::Primitive::Type::LineStrip:
                geom->type = MeshGeometryPrimitiveType::LineStrip;
                break;
            default:
                geom->type = MeshGeometryPrimitiveType::Triangles;
                break;
            }

            impl->mesh->geometries[gid] = geom;
            gid++;
        }

        for (auto i : p.indices) {
            buffers->indexData[iid] = i;
            iid++;
        }

        for (auto i : p.vertices) {
            buffers->positionData[vid] =
                dm::float3(i.position.x, i.position.y, i.position.z);

            buffers->normalData[vid] =
                donut::math::vectorToSnorm8(dm::float3(i.normal.x, i.normal.y, i.normal.z));

            buffers->texcoord1Data[vid] =
                dm::float2(i.texcoord1.x, i.texcoord1.y);

            buffers->texcoord2Data[vid] =
                dm::float2(i.texcoord2.x, i.texcoord2.y);

            buffers->tangentData[vid] =
                donut::math::vectorToSnorm8(dm::float4(i.tangent.x, i.tangent.y, i.tangent.z, i.tangent.w));

            if (_desc.joint_root) {
                buffers->jointData[vid] = 
                    dm::vector<uint16_t, 4>(i.joint[0], i.joint[1], i.joint[2], i.joint[3]);

                buffers->weightData[vid] = 
                    dm::float4(i.weight.x, i.weight.y, i.weight.z, i.weight.w);
            }

            vid++;
        }

    }

 

    //for (size_t i = 0; i < desc.vertices.size(); i++) {
    //    buffers->positionData[i] =
    //        dm::float3(desc.vertices[i].position.x, desc.vertices[i].position.y, desc.vertices[i].position.z);

    //    buffers->normalData[i] =
    //        donut::math::vectorToSnorm8(dm::float3(desc.vertices[i].normal.x, desc.vertices[i].normal.y, desc.vertices[i].normal.z));

    //    buffers->texcoord1Data[i] =
    //        dm::float2(desc.vertices[i].texcoord1.x, desc.vertices[i].texcoord1.y);

    //    buffers->texcoord2Data[i] =
    //        dm::float2(desc.vertices[i].texcoord2.x, desc.vertices[i].texcoord2.y);

    //    buffers->tangentData[i] =
    //        donut::math::vectorToSnorm8(dm::float4(desc.vertices[i].tangent.x, desc.vertices[i].tangent.y, desc.vertices[i].tangent.z, desc.vertices[i].tangent.w));

    //}

    

}

rtxpt::Mesh::~Mesh() {
    delete impl;
}

Entity::Entity() {
    impl = new EntityImpl(); 
	impl->node = std::make_shared<SceneGraphNode>();
}

Entity::~Entity() {
    delete impl; 
}

MeshEntity::MeshEntity(std::shared_ptr<Mesh> in) {
    auto instance = g_ExtendedSceneTypeFactory->CreateMeshInstance(in->impl->mesh);
	impl->node->SetLeaf(instance);      
}

MeshEntity::~MeshEntity() {}

JointInstance::JointInstance() {
    impl = new JointInstanceImpl();
}

JointInstance::~JointInstance() {
    delete impl;
}

void JointInstance::SetPosition(const Vector3F& pos) {
    impl->node->SetTranslation(double3(pos.x, pos.y, pos.z));
}

void JointInstance::SetRotation(const Vector4F& rot) {
    impl->node->SetRotation(dm::dquat(dm::quat::fromXYZW(dm::float4(rot.x, rot.y, rot.z, rot.w)))); 
}

void JointInstance::SetScale(const Vector3F& sca) {
    impl->node->SetScaling(double3(sca.x, sca.y, sca.z)); 
}

void JointInstance::SetMatrix(const Matrix4x4& value) {
    affine3 cv = affine3(
        &value.data[0][0],
        &value.data[1][0],
        &value.data[2][0],
        &value.data[3][0]
    );
    impl->node->SetMatrix(dm::daffine3(cv));
}

void JointInstance::SetUseMatrix(bool v) {
    impl->node->SetUseMatrix(v);
}

SkinnedMeshEntity::SkinnedMeshEntity(std::shared_ptr<Mesh> in) { 
    assert(in->GetDesc().joint_root != nullptr);

    in->impl->mesh->isSkinPrototype = in->GetDesc().joint_root != nullptr;
   
    SceneGraph tmp_graph; 

    auto instance = g_ExtendedSceneTypeFactory->CreateSkinnedMeshInstance(g_ExtendedSceneTypeFactory, in->impl->mesh);

    auto mesh_node = std::make_shared<SceneGraphNode>();
    mesh_node->SetLeaf(instance);

    tmp_graph.Attach(impl->node, mesh_node);
     
    joint_root = JointInstanceImpl::CreateSkinTree(&tmp_graph, instance, in->GetDesc().joint_root);

    tmp_graph.Attach(impl->node, joint_root->impl->node);
}

SkinnedMeshEntity::~SkinnedMeshEntity() {}

void Entity::SetPosition(const Vector3F& pos) {
    impl->node->SetTranslation(double3(pos.x, pos.y, pos.z));
}

void Entity::SetRotation(const Vector4F& rot) {
    impl->node->SetRotation(dm::dquat(dm::quat::fromXYZW(dm::float4(rot.x, rot.y, rot.z, rot.w))));
}

void Entity::SetScale(const Vector3F& sca) {
    impl->node->SetScaling(double3(sca.x, sca.y, sca.z));
}

void Entity::SetMatrix(const Matrix4x4& value) {
    affine3 cv = affine3(
        &value.data[0][0],
        &value.data[1][0], 
        &value.data[2][0], 
        &value.data[3][0]
    );
    impl->node->SetMatrix(dm::daffine3(cv));
}

void Entity::SetUseMatrix(bool v) {
    impl->node->SetUseMatrix(v);
}

LightEntity::LightEntity() {}

LightEntity::~LightEntity() {}

PointLightEntity::PointLightEntity() {
    impl->node->SetLeaf(g_ExtendedSceneTypeFactory->CreateLeaf("PointLight"));
}

PointLightEntity::~PointLightEntity() {}

SpotLightEntity::SpotLightEntity() {
    impl->node->SetLeaf(g_ExtendedSceneTypeFactory->CreateLeaf("SpotLight"));
}

SpotLightEntity::~SpotLightEntity() {}

DirectionalLightEntity::DirectionalLightEntity() {
    impl->node->SetLeaf(g_ExtendedSceneTypeFactory->CreateLeaf("DirectionalLight"));
}

DirectionalLightEntity::~DirectionalLightEntity() {}

void LightEntity::SetColor(ColorF color) {
    std::dynamic_pointer_cast<Light>(impl->node->GetLeaf())->color = { color.r,color.g,color.b };
}

void LightEntity::SetDirection(const Vector3F& direction) {
    std::dynamic_pointer_cast<Light>(impl->node->GetLeaf())->SetDirection({ direction.x,direction.y,direction.z });
}

void DirectionalLightEntity::SetIrradiance(float irradiance) {
    std::dynamic_pointer_cast<DirectionalLight>(impl->node->GetLeaf())->irradiance = irradiance;
}

void DirectionalLightEntity::SetAngularSize(float angularSize) {
    std::dynamic_pointer_cast<DirectionalLight>(impl->node->GetLeaf())->angularSize = angularSize;
}

void PointLightEntity::SetIntensity(float intensity) {
    std::dynamic_pointer_cast<PointLight>(impl->node->GetLeaf())->intensity = intensity;
}

void PointLightEntity::SetRadius(float radius) {
    std::dynamic_pointer_cast<PointLight>(impl->node->GetLeaf())->radius = radius;
}

void SpotLightEntity::SetIntensity(float intensity) {
    std::dynamic_pointer_cast<SpotLight>(impl->node->GetLeaf())->intensity = intensity;
}

void SpotLightEntity::SetRadius(float radius) {
    std::dynamic_pointer_cast<SpotLight>(impl->node->GetLeaf())->radius = radius;
}

void SpotLightEntity::SetInnerAngle(float innerAngle) { 
    std::dynamic_pointer_cast<SpotLight>(impl->node->GetLeaf())->innerAngle = innerAngle;
}

void SpotLightEntity::SetOuterAngle(float outerAngle) {
    std::dynamic_pointer_cast<SpotLight>(impl->node->GetLeaf())->outerAngle = outerAngle;
}

rtxpt::Scene::Scene() {

}
