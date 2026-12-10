#include "./Overlay/Overlay.h"
#include <memory>
#include <timeapi.h>

#pragma comment(lib, "winmm.lib")

int main()
{
	timeBeginPeriod( 1 );

	HWND hwnd = FindWindowA( NULL, "无标题 - 记事本" );
	//HWND hwnd = FindWindowA( NULL, "Left 4 Dead 2 - Direct3D 9" );
	//HWND hwnd = FindWindowA( NULL, "Inject" );
	//HWND hwnd = FindWindowA( NULL, "Inject" );
	auto overlay = std::make_unique<Overlay>( hwnd );
	//auto overlay = std::make_unique<Overlay>( nullptr );


	while ( overlay->UpdateMsgAndRender() )
	{

		overlay->ImguiBegin("dage");

		ImGui::GetBackgroundDrawList()->AddRectFilled( ImVec2( 0, 0 ), ImVec2( 1000, 1000 ), IM_COL32( 0, 255, 0, 100 ) );

		overlay->ImguiEnd();

		Sleep( 4 );
	}
	
	timeEndPeriod( 1 );
	return 0;
}