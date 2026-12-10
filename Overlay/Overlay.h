#pragma once
#include <d3d12.h>
#include <dxgi1_5.h>
#include <tchar.h>
#include <assert.h>
#include <dcomp.h>
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

#include "./imgui/imgui.h"
#include "./imgui/imgui_internal.h"
#include "./imgui/imstb_rectpack.h"
#include "./imgui/imstb_textedit.h"
#include "./imgui/imstb_truetype.h"
#include "./imgui/imgui_impl_win32.h"
#include "./imgui/imgui_impl_dx12.h"

struct FrameContext
{
    ID3D12CommandAllocator*     CommandAllocator;
    UINT64                      FenceValue;
};
struct ExampleDescriptorHeapAllocator
{
	ID3D12DescriptorHeap*		Heap = nullptr;
	D3D12_DESCRIPTOR_HEAP_TYPE  HeapType = D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES;
	D3D12_CPU_DESCRIPTOR_HANDLE HeapStartCpu;
	D3D12_GPU_DESCRIPTOR_HANDLE HeapStartGpu;
	UINT                        HeapHandleIncrement;
	ImVector<int>               FreeIndices;

	void Create( ID3D12Device* device, ID3D12DescriptorHeap* heap )
	{
		assert( Heap == nullptr && FreeIndices.empty() );
		Heap = heap;
		D3D12_DESCRIPTOR_HEAP_DESC desc = heap->GetDesc();
		HeapType = desc.Type;
		HeapStartCpu = Heap->GetCPUDescriptorHandleForHeapStart();
		HeapStartGpu = Heap->GetGPUDescriptorHandleForHeapStart();
		HeapHandleIncrement = device->GetDescriptorHandleIncrementSize( HeapType );
		FreeIndices.reserve( (int)desc.NumDescriptors );
		for ( int n = desc.NumDescriptors; n > 0; n-- )
			FreeIndices.push_back( n - 1 );
	}
	void Destroy()
	{
		Heap = nullptr;
		FreeIndices.clear();
	}
	void Alloc( D3D12_CPU_DESCRIPTOR_HANDLE* out_cpu_desc_handle, D3D12_GPU_DESCRIPTOR_HANDLE* out_gpu_desc_handle )
	{
		assert( FreeIndices.Size > 0 );
		int idx = FreeIndices.back();
		FreeIndices.pop_back();
		out_cpu_desc_handle->ptr = HeapStartCpu.ptr + static_cast<UINT64>(idx * HeapHandleIncrement);
		out_gpu_desc_handle->ptr = HeapStartGpu.ptr + static_cast<UINT64>(idx * HeapHandleIncrement);
	}
	void Free( D3D12_CPU_DESCRIPTOR_HANDLE out_cpu_desc_handle, D3D12_GPU_DESCRIPTOR_HANDLE out_gpu_desc_handle )
	{
		int cpu_idx = (int)((out_cpu_desc_handle.ptr - HeapStartCpu.ptr) / HeapHandleIncrement);
		int gpu_idx = (int)((out_gpu_desc_handle.ptr - HeapStartGpu.ptr) / HeapHandleIncrement);
		assert( cpu_idx == gpu_idx );
		FreeIndices.push_back( cpu_idx );
	}
};

class Overlay
{
	const wchar_t* className	= L"OVERLAY_CLASS";
	const wchar_t* windowName	= L"OVERLAY";
	// Config for example app
	static const int APP_NUM_FRAMES_IN_FLIGHT	= 2;
	static const int APP_NUM_BACK_BUFFERS		= 2;
	static const int APP_SRV_HEAP_SIZE			= 64;
public:
	Overlay(HWND TargetWindow = nullptr);
	Overlay(const Overlay&)				= delete;
	Overlay& operator=(const Overlay&)	= delete;
	Overlay(Overlay&&)					= delete; 
	Overlay& operator=(Overlay&&)		= delete;
	~Overlay();
private:
	void AttachWindow( HWND hwnd );
private:
	// Create And Cleanup  Window ImGui D3D11
	void CreateD3DWindow();
	bool CreateDeviceD3D();
	void CreateRenderTarget();
	void CleanupRenderTarget();
	void WaitForPendingOperations();
	FrameContext* WaitForNextFrameContext();
	void CreateImGui();
	void DestroyD3DWindow();
	void CleanupDeviceD3D();
	void CleanupImGui();
	void UpdateOverlayPosition();
public:
	// Render
	void BeginRender();
	void ImguiBegin(const char* imgui_title);
	void ImguiEnd();
	void EndRender();
	// msg handle
	bool UpdateMsg();
	bool UpdateMsgAndRender();
private:	
	// Events
	LRESULT HandleMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
	void ImGuiInputHandler();
private:
	static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
protected:
//public:
	HWND targetHwnd		= nullptr;
	HWND hwnd			= nullptr;
	RECT window_rect	= { };
	RECT client_rect	= { };
	MSG  msg			= { };
	// menu
	bool open_menu = true;
private:
	FrameContext                 frameContext[APP_NUM_FRAMES_IN_FLIGHT] = {};
	UINT                         frameIndex = 0;

	IDCompositionDevice*			dcompDevice = nullptr;
	IDCompositionTarget*			dcompTarget = nullptr;
	IDCompositionVisual*			dcompVisual = nullptr;
	ID3D12Device*					pd3dDevice = nullptr;
	ID3D12DescriptorHeap*			pd3dRtvDescHeap = nullptr;
	ID3D12DescriptorHeap*			pd3dSrvDescHeap = nullptr;
	ExampleDescriptorHeapAllocator	pd3dSrvDescHeapAlloc;
	ID3D12CommandQueue*				pd3dCommandQueue = nullptr;
	ID3D12GraphicsCommandList*		pd3dCommandList = nullptr;
	ID3D12Fence*					fence = nullptr;
	HANDLE							fenceEvent = nullptr;
	UINT64							fenceLastSignaledValue = 0;
	IDXGISwapChain3*				pSwapChain = nullptr;
	bool							SwapChainTearingSupport = false;
	HANDLE							hSwapChainWaitableObject = nullptr;
	ID3D12Resource*					mainRenderTargetResource[APP_NUM_BACK_BUFFERS] = {};
	D3D12_CPU_DESCRIPTOR_HANDLE		mainRenderTargetDescriptor[APP_NUM_BACK_BUFFERS] = {};
};