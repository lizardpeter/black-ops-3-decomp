// The game window's procedure. Its body is in win32/win_wndproc_bodies.h, which the Vulkan version shares.

#include "win32/win_wndproc_bodies.h"

#include "gfx_d3d/com_call.h"

struct Direct3DWindow
{
	static HRESULT Message(UINT message, WPARAM wParam, LPARAM lParam)
	{
		if (message == WM_T7_CREATE_SWAP_CHAIN)
			return ComCall<HRESULT>((void *)wParam, FACTORY_CreateSwapChain, dx_device, lParam, &dx_swapChain);
		if (message == WM_T7_PRESENT)
			return ComCall<HRESULT>(dx_swapChain, SWAPCHAIN_Present, (unsigned int)wParam, 0u);
		return ComCall<HRESULT>(dx_swapChain, SWAPCHAIN_SetFullscreenState, (BOOL)wParam, lParam);
	}
	static void LeaveFullscreen()
	{
		if (dx_swapChain)
			ComCall<HRESULT>(dx_swapChain, SWAPCHAIN_SetFullscreenState, 0, (void *)nullptr);
	}
};

// Part of 1423F3CE0: out of the focus the game only gets the processor when nothing else wants it (B0119).
void Sys_FocusChanged(bool focused)
{
	SetPriorityClass(GetCurrentProcess(), focused ? NORMAL_PRIORITY_CLASS : IDLE_PRIORITY_CLASS);
}

// 1423F3CE0  win32 (file unknown)
// Runs on the window's own thread (1423F49B0). Keys, characters and the mouse's buttons and wheel become events or go to the
// input code; a new size becomes r_mode; losing the focus in exclusive fullscreen turns to a window, and getting it back
// asks for fullscreen again; Alt+Enter changes between the two. The renderer has its swap chain calls made here through three
// messages of its own. A locked computer pauses the game.
long long sub_1423F3CE0(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	return wndproc::WindowProcedure<Direct3DWindow>(window, message, wParam, lParam);
}
