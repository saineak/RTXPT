#include "RtxptAPI.h"

using namespace rtxpt;



#include <Windows.h>
#include <d3d12.h> 
#include <dxgi1_5.h> 
#include <d3dcompiler.h>   
#include "nvrhi/d3d12.h"

nvrhi::DeviceHandle NV;
ID3D12Device* DX = nullptr;

bool initialize() {

    HMODULE m_dxgi_instance = LoadLibrary("Dxgi.dll");
    HMODULE m_d3d12_instance = LoadLibrary("d3d12.dll");
    HMODULE m_d3d12_compile_instance = LoadLibrary("D3DCompiler_47.dll");

    if (!m_d3d12_compile_instance) {
        printf("D3DCompiler_47.dll load failed!");
        return false;
    }

    typedef HRESULT(WINAPI* PFN_CREATE_DXGI_FACTORY2)(UINT Flags, REFIID riid, _COM_Outptr_ void** ppFactory);

    auto DX_Function_CreateDXGIFactory2 = (PFN_CREATE_DXGI_FACTORY2)GetProcAddress(m_dxgi_instance, "CreateDXGIFactory2");
    if (DX_Function_CreateDXGIFactory2 == nullptr) {
        printf("DX_Function_CreateDXGIFactory2 load failed!");
        return false;
    }

    auto DX_Function_D3D12CreateDevice = (PFN_D3D12_CREATE_DEVICE)GetProcAddress(m_d3d12_instance, "D3D12CreateDevice");
    if (DX_Function_D3D12CreateDevice == nullptr) {
        printf("DX_Function_D3D12CreateDevice load failed!");
        return false;
    }

    auto DX_Function_D3DCompile = (pD3DCompile)GetProcAddress(m_d3d12_compile_instance, "D3DCompile");
    if (DX_Function_D3DCompile == nullptr) {
        printf("DX_Function_D3DCompile load failed!");
        return false;
    }
     
    { 

        auto hr = (DX_Function_D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_12_1, IID_PPV_ARGS(&DX)));


        ID3D12CommandQueue* m_d3d12_graphics_queue;

        D3D12_COMMAND_QUEUE_DESC dx_queue_desc;
        ZeroMemory(&dx_queue_desc, sizeof(dx_queue_desc));
        dx_queue_desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        dx_queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        dx_queue_desc.NodeMask = 1;
        hr = DX->CreateCommandQueue(&dx_queue_desc, IID_PPV_ARGS(&m_d3d12_graphics_queue));

        m_d3d12_graphics_queue->SetName(L"Graphics Queue");

        nvrhi::d3d12::DeviceDesc device_desc;
        //device_desc.errorCB = &DefaultMessageCallback::GetInstance();
        device_desc.pDevice = DX;
        device_desc.pGraphicsCommandQueue = m_d3d12_graphics_queue;
        device_desc.pComputeCommandQueue = 0;
        device_desc.pCopyCommandQueue = 0;
        device_desc.aftermathEnabled = false;
        device_desc.logBufferLifetime = false;
        device_desc.enableHeapDirectlyIndexed = false;

        NV = nvrhi::d3d12::createDevice(device_desc);

        nvrhi::CommandListParameters cmd_desc;
        cmd_desc.queueType = nvrhi::CommandQueue::Graphics;
        nvrhi::CommandListHandle CMD = NV->createCommandList(cmd_desc);

        cmd_desc.queueType = nvrhi::CommandQueue::Graphics;
        nvrhi::CommandListHandle RES_CMD = NV->createCommandList(cmd_desc);


    }

    return true;
}


int main() {

	RtxApplication ins;

	ins.Init(  );
 
	while (!ins.IsShouldExit())
	{
      //  ins.UpdateWindowInfo(1.5, true, true);
        ins.BeginTick();
		ins.Tick();
        ins.Render();
        ins.EndTick();
	}


	return 0;
}
