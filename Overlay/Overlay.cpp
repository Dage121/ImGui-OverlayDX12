#include "Overlay.h"

#include <iostream>
#include <stdexcept>
#include <mutex>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler( HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam );

Overlay::Overlay( HWND TargetWindow )
{
	CreateD3DWindow();
	if ( !CreateDeviceD3D() )
	{
		std::cout << "CreateDeviceD3D Failed !!! \n";
		ExitProcess( 1 );
	}
	CreateImGui();
	AttachWindow( TargetWindow );
}

Overlay::~Overlay()
{
	CleanupImGui();
	CleanupDeviceD3D();
	DestroyD3DWindow();
}

void Overlay::AttachWindow( HWND hwnd )
{
	if ( hwnd ) { targetHwnd = hwnd; }
}

void Overlay::CreateD3DWindow()
{
	WNDCLASSEX wc = {sizeof( wc ), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandle( nullptr ), nullptr, nullptr, nullptr, nullptr, className, nullptr};
	if ( !RegisterClassExW( &wc ) )
	{
		//throw std::runtime_error(FormatA("class[Overlay] RegisterClassExW Failed  Error code: %d", GetLastError()));
		std::cout << "class[Overlay] RegisterClassExW Failed  Error code: " << GetLastError() << "\n";
		ExitProcess( 1 );
	}

	GetWindowRect( GetDesktopWindow(), &window_rect );
	hwnd = CreateWindowW( wc.lpszClassName, windowName, WS_POPUP | WS_VISIBLE, 0, 0, window_rect.right, window_rect.bottom, nullptr, nullptr, wc.hInstance, (LPVOID)this );
	if ( hwnd == INVALID_HANDLE_VALUE )
	{
		UnregisterClassW( wc.lpszClassName, wc.hInstance );
		//throw std::runtime_error(FormatA("class[Overlay] CreateWindow Failed  Error code: %d", GetLastError()));
		std::cout << "class[Overlay] CreateWindow Failed  Error code: " << GetLastError() << "\n";
		ExitProcess( 1 );
	}

	// WS_EX_LAYERED 鼠标穿透  WS_EX_NOACTIVATE 让窗口不会成为前台窗口
	SetWindowLong( hwnd, GWL_EXSTYLE, WS_EX_LAYERED | WS_EX_NOACTIVATE );
}

bool Overlay::CreateDeviceD3D()
{
	DXGI_SWAP_CHAIN_DESC1 sd;
	{
		// 获取窗口客户区的准确大小
		RECT rect;
		::GetClientRect( hwnd, &rect );
		UINT width = rect.right - rect.left;
		UINT height = rect.bottom - rect.top;

		ZeroMemory( &sd, sizeof( sd ) );
		sd.BufferCount = APP_NUM_BACK_BUFFERS;
		sd.Width = width;
		sd.Height = height;
		sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
		sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		sd.SampleDesc.Count = 1;
		sd.SampleDesc.Quality = 0;
		sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
		sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
		sd.Scaling = DXGI_SCALING_STRETCH;
		sd.Stereo = FALSE;
	}

	// Create device
	D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
	if ( D3D12CreateDevice( nullptr, featureLevel, IID_PPV_ARGS( &pd3dDevice ) ) != S_OK )
		return false;

	{
		D3D12_DESCRIPTOR_HEAP_DESC desc = {};
		desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
		desc.NumDescriptors = APP_NUM_BACK_BUFFERS;
		desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
		desc.NodeMask = 1;
		if ( pd3dDevice->CreateDescriptorHeap( &desc, IID_PPV_ARGS( &pd3dRtvDescHeap ) ) != S_OK )
			return false;

		SIZE_T rtvDescriptorSize = pd3dDevice->GetDescriptorHandleIncrementSize( D3D12_DESCRIPTOR_HEAP_TYPE_RTV );
		D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = pd3dRtvDescHeap->GetCPUDescriptorHandleForHeapStart();
		for ( UINT i = 0; i < APP_NUM_BACK_BUFFERS; i++ )
		{
			mainRenderTargetDescriptor[i] = rtvHandle;
			rtvHandle.ptr += rtvDescriptorSize;
		}
	}

	{
		D3D12_DESCRIPTOR_HEAP_DESC desc = {};
		desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
		desc.NumDescriptors = APP_SRV_HEAP_SIZE;
		desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
		if ( pd3dDevice->CreateDescriptorHeap( &desc, IID_PPV_ARGS( &pd3dSrvDescHeap ) ) != S_OK )
			return false;
		pd3dSrvDescHeapAlloc.Create( pd3dDevice, pd3dSrvDescHeap );
	}

	{
		D3D12_COMMAND_QUEUE_DESC desc = {};
		desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
		desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
		desc.NodeMask = 1;
		if ( pd3dDevice->CreateCommandQueue( &desc, IID_PPV_ARGS( &pd3dCommandQueue ) ) != S_OK )
			return false;
	}

	for ( UINT i = 0; i < APP_NUM_FRAMES_IN_FLIGHT; i++ )
		if ( pd3dDevice->CreateCommandAllocator( D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS( &frameContext[i].CommandAllocator ) ) != S_OK )
			return false;

	if ( pd3dDevice->CreateCommandList( 0, D3D12_COMMAND_LIST_TYPE_DIRECT, frameContext[0].CommandAllocator, nullptr, IID_PPV_ARGS( &pd3dCommandList ) ) != S_OK ||
		pd3dCommandList->Close() != S_OK )
		return false;

	if ( pd3dDevice->CreateFence( 0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS( &fence ) ) != S_OK )
		return false;

	fenceEvent = CreateEvent( nullptr, FALSE, FALSE, nullptr );
	if ( fenceEvent == nullptr )
		return false;

	{
		IDXGIFactory5* dxgiFactory = nullptr;
		IDXGISwapChain1* swapChain1 = nullptr;
		if ( CreateDXGIFactory1( IID_PPV_ARGS( &dxgiFactory ) ) != S_OK )
			return false;

		BOOL allow_tearing = FALSE;
		dxgiFactory->CheckFeatureSupport( DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow_tearing, sizeof( allow_tearing ) );

		SwapChainTearingSupport = false;

		if ( SwapChainTearingSupport )
			sd.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

		//if (dxgiFactory->CreateSwapChainForHwnd(g_pd3dCommandQueue, hWnd, &sd, nullptr, nullptr, &swapChain1) != S_OK)
		printf( "CreateSwapChainForHwnd failed, trying CreateSwapChainForComposition\n" );
		auto res = dxgiFactory->CreateSwapChainForComposition( pd3dCommandQueue, &sd, nullptr, &swapChain1 );
		if ( res != S_OK )
		{
			printf( "CreateSwapChainForComposition failed Error Code = 0x%X\n", res );
			return false;
		}
		printf( "CreateSwapChainForHwnd failed, trying CreateSwapChainForComposition\n" );

		if ( swapChain1->QueryInterface( IID_PPV_ARGS( &pSwapChain ) ) != S_OK )
			return false;

		if ( DCompositionCreateDevice( nullptr, IID_PPV_ARGS( &dcompDevice ) ) == S_OK )
		{
			dcompDevice->CreateTargetForHwnd( hwnd, true, &dcompTarget );
			dcompDevice->CreateVisual( &dcompVisual );

			dcompVisual->SetContent( pSwapChain );
			dcompTarget->SetRoot( dcompVisual );
			dcompDevice->Commit();
		}

		if ( SwapChainTearingSupport )
			dxgiFactory->MakeWindowAssociation( hwnd, DXGI_MWA_NO_ALT_ENTER );

		swapChain1->Release();
		dxgiFactory->Release();
		pSwapChain->SetMaximumFrameLatency( APP_NUM_BACK_BUFFERS );
		hSwapChainWaitableObject = pSwapChain->GetFrameLatencyWaitableObject();
	}

	CreateRenderTarget();
	return true;
}

void Overlay::CreateRenderTarget()
{
	for ( UINT i = 0; i < APP_NUM_BACK_BUFFERS; i++ )
	{
		ID3D12Resource* pBackBuffer = nullptr;
		pSwapChain->GetBuffer( i, IID_PPV_ARGS( &pBackBuffer ) );
		pd3dDevice->CreateRenderTargetView( pBackBuffer, nullptr, mainRenderTargetDescriptor[i] );
		mainRenderTargetResource[i] = pBackBuffer;
	}
}

void Overlay::CleanupRenderTarget()
{
	WaitForPendingOperations();

	for ( UINT i = 0; i < APP_NUM_BACK_BUFFERS; i++ )
		if ( mainRenderTargetResource[i] ) { mainRenderTargetResource[i]->Release(); mainRenderTargetResource[i] = nullptr; }
}

void Overlay::WaitForPendingOperations()
{
	pd3dCommandQueue->Signal( fence, ++fenceLastSignaledValue );

	fence->SetEventOnCompletion( fenceLastSignaledValue, fenceEvent );
	::WaitForSingleObject( fenceEvent, INFINITE );
}

FrameContext* Overlay::WaitForNextFrameContext()
{
	FrameContext* frame_context = &frameContext[frameIndex % APP_NUM_FRAMES_IN_FLIGHT];
	if ( fence->GetCompletedValue() < frame_context->FenceValue )
	{
		fence->SetEventOnCompletion( frame_context->FenceValue, fenceEvent );
		HANDLE waitableObjects[] = {hSwapChainWaitableObject, fenceEvent};
		::WaitForMultipleObjects( 2, waitableObjects, TRUE, INFINITE );
	}
	else
		::WaitForSingleObject( hSwapChainWaitableObject, INFINITE );

	return frame_context;
}

void Overlay::CreateImGui()
{
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO(); (void)io;
	io.Fonts->AddFontFromFileTTF( "C:\\Windows\\Fonts\\msyh.ttc", 22.0f, nullptr, io.Fonts->GetGlyphRangesChineseFull() );
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
	ImGuiStyle& style = ImGui::GetStyle();

	ImGui::StyleColorsDark();
	style.WindowRounding = 15.0f;
	style.WindowPadding = ImVec2( 10, 10 );
	style.Colors[ImGuiCol_WindowBg]			= ImVec4( 0.0f, 0.0f, 0.0f, 0.7f );
	style.Colors[ImGuiCol_TitleBg]			= ImVec4( 0.0f, 0.8f, 0.8f, 0.9f );
	style.Colors[ImGuiCol_TitleBgActive]	= ImVec4( 0.0f, 0.7f, 0.7f, 0.8f );
	style.Colors[ImGuiCol_FrameBg]			= ImVec4( 0.0f, 0.0f, 0.0f, 0.3f );
	style.Colors[ImGuiCol_Button]			= ImVec4( 0.0f, 0.7f, 0.9f, 0.7f );
	style.Colors[ImGuiCol_Text]				= ImVec4( 0.0f, 1.0f, 1.0f, 1.0f );

	// Setup Platform/Renderer backends
	ImGui_ImplWin32_Init( hwnd );
	
	ImGui_ImplDX12_InitInfo init_info = {};
	init_info.UserData = this;
	init_info.Device = pd3dDevice;
	init_info.CommandQueue = pd3dCommandQueue;
	init_info.NumFramesInFlight = APP_NUM_FRAMES_IN_FLIGHT;
	init_info.RTVFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
	init_info.DSVFormat = DXGI_FORMAT_UNKNOWN;
	// Allocating SRV descriptors (for textures) is up to the application, so we provide callbacks.
	// (current version of the backend will only allocate one descriptor, future versions will need to allocate more)
	init_info.SrvDescriptorHeap = pd3dSrvDescHeap;
	init_info.SrvDescriptorAllocFn = []( ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE* out_cpu_handle, D3D12_GPU_DESCRIPTOR_HANDLE* out_gpu_handle ) {
		return static_cast<Overlay*>(info->UserData)->pd3dSrvDescHeapAlloc.Alloc( out_cpu_handle, out_gpu_handle );
	};
	init_info.SrvDescriptorFreeFn = []( ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE cpu_handle, D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle ) {
		return static_cast<Overlay*>(info->UserData)->pd3dSrvDescHeapAlloc.Free( cpu_handle, gpu_handle );
	};
	ImGui_ImplDX12_Init( &init_info );

	ShowWindow( hwnd, SW_SHOW );
	UpdateWindow( hwnd );
}

void Overlay::DestroyD3DWindow()
{
	DestroyWindow( hwnd );
	UnregisterClassW( className, GetModuleHandle( nullptr ) );
}

void Overlay::CleanupDeviceD3D()
{    
	CleanupRenderTarget();
    if (pSwapChain) { pSwapChain->SetFullscreenState(false, nullptr); pSwapChain->Release(); pSwapChain = nullptr; }
    if (hSwapChainWaitableObject != nullptr) { CloseHandle(hSwapChainWaitableObject); }
    for (UINT i = 0; i < APP_NUM_FRAMES_IN_FLIGHT; i++)
        if (frameContext[i].CommandAllocator) { frameContext[i].CommandAllocator->Release(); frameContext[i].CommandAllocator = nullptr; }
    if (pd3dCommandQueue) { pd3dCommandQueue->Release(); pd3dCommandQueue = nullptr; }
    if (pd3dCommandList)	{ pd3dCommandList->Release(); pd3dCommandList = nullptr; }
    if (pd3dRtvDescHeap)	{ pd3dRtvDescHeap->Release(); pd3dRtvDescHeap = nullptr; }
    if (pd3dSrvDescHeap)	{ pd3dSrvDescHeap->Release(); pd3dSrvDescHeap = nullptr; }
    if (fence)		{ fence->Release(); fence = nullptr; }
    if (fenceEvent)	{ CloseHandle(fenceEvent); fenceEvent = nullptr; }
    if (pd3dDevice)	{ pd3dDevice->Release(); pd3dDevice = nullptr; }
}

void Overlay::CleanupImGui()
{
	WaitForPendingOperations();

	ImGui_ImplDX12_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
}

void Overlay::UpdateOverlayPosition()
{
	if ( !targetHwnd || !IsWindow( targetHwnd ) )
	{
		targetHwnd = GetDesktopWindow();
	}

	HWND ForegroundWindow = GetForegroundWindow();
	if ( ForegroundWindow == targetHwnd )
	{
		HWND TempProcessHwnd = GetWindow( ForegroundWindow, GW_HWNDPREV );
		SetWindowPos( hwnd, TempProcessHwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
	}

	RECT windowRect = {};
	RECT clientRect = {};
	static RECT lastWindowRect = {};

	GetWindowRect( targetHwnd, &windowRect );
	GetClientRect( targetHwnd, &clientRect );

	if ( EqualRect( &windowRect, &lastWindowRect ) == FALSE )
	{
		int clientWidth = clientRect.right - clientRect.left;
		int clientHeight = clientRect.bottom - clientRect.top;
		int borderWidth = ((windowRect.right - windowRect.left) - clientWidth) / 2;
		int titleHeight = ((windowRect.bottom - windowRect.top) - clientHeight) - borderWidth;

		int x = windowRect.left + borderWidth;
		int y = windowRect.top + titleHeight;

		SetWindowPos( hwnd, HWND_TOPMOST, x, y, clientWidth, clientHeight, SWP_NOREDRAW | SWP_NOACTIVATE );
		GetWindowRect( targetHwnd, &lastWindowRect );
		GetWindowRect( hwnd, &window_rect );
		GetClientRect( hwnd, &client_rect );
		SetWindowPos( hwnd, GetWindow( targetHwnd, GW_HWNDPREV ), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
	}
}

void Overlay::BeginRender()
{
	UpdateOverlayPosition();
	ImGui_ImplDX12_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();
	ImGuiInputHandler();
}

void Overlay::ImguiBegin( const char* imgui_title )
{
	ImGuiIO& io = ImGui::GetIO(); (void)io;
	ImGui::Begin( imgui_title, &open_menu );

	ImGui::Text( "Application average %.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate );
}

void Overlay::ImguiEnd()
{
	ImGui::End();
}

void Overlay::EndRender()
{
	// Rendering
	ImGui::Render();
	FrameContext* frameCtx = WaitForNextFrameContext();
	UINT backBufferIdx = pSwapChain->GetCurrentBackBufferIndex();
	frameCtx->CommandAllocator->Reset();

	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
	barrier.Transition.pResource = mainRenderTargetResource[backBufferIdx];
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
	pd3dCommandList->Reset( frameCtx->CommandAllocator, nullptr );
	pd3dCommandList->ResourceBarrier( 1, &barrier );

	// Render Dear ImGui graphics
	const float clear_color_with_alpha[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	pd3dCommandList->ClearRenderTargetView( mainRenderTargetDescriptor[backBufferIdx], clear_color_with_alpha, 0, nullptr );
	pd3dCommandList->OMSetRenderTargets( 1, &mainRenderTargetDescriptor[backBufferIdx], FALSE, nullptr );
	pd3dCommandList->SetDescriptorHeaps( 1, &pd3dSrvDescHeap );
	ImGui_ImplDX12_RenderDrawData( ImGui::GetDrawData(), pd3dCommandList );
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
	pd3dCommandList->ResourceBarrier( 1, &barrier );
	pd3dCommandList->Close();

	pd3dCommandQueue->ExecuteCommandLists( 1, (ID3D12CommandList* const*)&pd3dCommandList );
	pd3dCommandQueue->Signal( fence, ++fenceLastSignaledValue );
	frameCtx->FenceValue = fenceLastSignaledValue;

	// Present
	HRESULT hr = pSwapChain->Present( 1, 0 );   // Present with vsync
	frameIndex++;
}

void Overlay::ImGuiInputHandler()
{
	RECT TempRect = {};
	POINT TempPoint = {};

	GetClientRect( targetHwnd, &TempRect );
	ClientToScreen( targetHwnd, &TempPoint );

	TempRect.left = TempPoint.x;
	TempRect.top  = TempPoint.y;
	ImGuiIO& io = ImGui::GetIO();
	
	ImGui::GetMainViewport()->PlatformHandleRaw = hwnd;

	POINT TempPoint2;
	GetCursorPos( &TempPoint2 );
	io.MousePos.x = static_cast<float>(TempPoint2.x - TempPoint.x);
	io.MousePos.y = static_cast<float>(TempPoint2.y - TempPoint.y);

	LONG exStyle = GetWindowLong( hwnd, GWL_EXSTYLE );
	if ( io.WantCaptureMouse )
	{
		if ( exStyle & WS_EX_TRANSPARENT )
			SetWindowLong( hwnd, GWL_EXSTYLE, exStyle & ~WS_EX_TRANSPARENT );
	}
	else
	{
		if ( !(exStyle & WS_EX_TRANSPARENT) )
			SetWindowLong( hwnd, GWL_EXSTYLE, exStyle | WS_EX_TRANSPARENT );
	}

	if ( GetForegroundWindow() != hwnd ) return;

	for ( int i = 0; i < 5; i++ ) ImGui::GetIO().MouseDown[i] = false;
	int button = -1;
	if ( GetAsyncKeyState( VK_LBUTTON ) ) button = 0;
	if ( button != -1 ) ImGui::GetIO().MouseDown[button] = true;
}

bool Overlay::UpdateMsg()
{
	while ( PeekMessageW( &msg, nullptr, 0, 0, PM_REMOVE ) )
	{
		if ( msg.message == WM_QUIT ) return false;

		TranslateMessage( &msg );
		DispatchMessageW( &msg );
	}
	return true;
}

bool Overlay::UpdateMsgAndRender()
{
	while ( PeekMessageW( &msg, nullptr, 0, 0, PM_REMOVE ) )
	{
		if ( msg.message == WM_QUIT ) return false;

		TranslateMessage( &msg );
		DispatchMessageW( &msg );
	}

	static bool call_once = [this]() -> bool {
		this->BeginRender();
		return true;
	}();

	EndRender();
	BeginRender();

	return true;
}



LRESULT Overlay::HandleMessage( HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam )
{
	if ( GetAsyncKeyState( VK_INSERT ) & 0x1 ) open_menu = !open_menu;

	switch ( msg )
	{
	case WM_SIZE:
	{
		if ( pd3dDevice != nullptr && wParam != SIZE_MINIMIZED )
		{
			CleanupRenderTarget();
			DXGI_SWAP_CHAIN_DESC1 desc = {};
			pSwapChain->GetDesc1( &desc );
			HRESULT result = pSwapChain->ResizeBuffers( 0, (UINT)LOWORD( lParam ), (UINT)HIWORD( lParam ), desc.Format, desc.Flags );
			IM_ASSERT( SUCCEEDED( result ) && "Failed to resize swapchain." );
			CreateRenderTarget();
		}
		return 0;
	}
	case WM_SYSCOMMAND:
	{
		if ( (wParam & 0xfff0) == SC_KEYMENU ) // Disable ALT application menu
			return 0;
		break;
	}
	case WM_NCHITTEST:
	{
		// 如果 ImGui 需要捕获鼠标（鼠标停留在控件上），则让窗口接收消息
		if ( ImGui::GetIO().WantCaptureMouse )
			return HTCLIENT;
		else
			return HTTRANSPARENT;   // 否则鼠标穿透，点击交给下层窗口
	}
	case WM_DESTROY:
	{
		::PostQuitMessage( 0 );
		return 0;
	}
	}
	return ::DefWindowProcW( hWnd, msg, wParam, lParam );
}

LRESULT __stdcall Overlay::WndProc( HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam )
{
	if ( ImGui_ImplWin32_WndProcHandler( hWnd, msg, wParam, lParam ) )
		return true;

	static Overlay* this_ptr = nullptr;

	if ( msg == WM_NCCREATE )
	{
		CREATESTRUCT* pCS = reinterpret_cast<CREATESTRUCT*>(lParam);
		this_ptr = reinterpret_cast<Overlay*>(pCS->lpCreateParams);
		SetWindowLongPtr( hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this_ptr) );
	}
	else  this_ptr = reinterpret_cast<Overlay*>(GetWindowLongPtr( hWnd, GWLP_USERDATA ));

	if ( !this_ptr )  return DefWindowProcW( hWnd, msg, wParam, lParam );

	return this_ptr->HandleMessage( hWnd, msg, wParam, lParam );
}