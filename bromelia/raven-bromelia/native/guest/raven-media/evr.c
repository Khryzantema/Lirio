/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Lírio Linux / Bromélia
 */
/* Enhanced Video Renderer (evr.dll) minimal runtime component. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>

__declspec(dllexport) HRESULT WINAPI MFCreateVideoSampleFromSurface(IUnknown *surface, void **sample)
{
	(void)surface;
	if (!sample)
		return E_POINTER;
	*sample = NULL;
	return E_NOTIMPL;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
	(void)instance;
	(void)reason;
	(void)reserved;
	return TRUE;
}
