/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Lírio Linux / Bromélia
 */
/* DirectX Media Objects (msdmo.dll) media type helpers. */
#define CINTERFACE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>

typedef struct {
	GUID majortype;
	GUID subtype;
	BOOL bFixedSizeSamples;
	BOOL bTemporalCompression;
	ULONG lSampleSize;
	GUID formattype;
	IUnknown *pUnk;
	ULONG cbFormat;
	BYTE *pbFormat;
} DMO_MEDIA_TYPE;

__declspec(dllexport) HRESULT WINAPI MoInitMediaType(DMO_MEDIA_TYPE *pmt, DWORD cbFormat)
{
	if (!pmt)
		return E_POINTER;
	ZeroMemory(pmt, sizeof(*pmt));
	if (cbFormat) {
		pmt->pbFormat = (BYTE *)CoTaskMemAlloc(cbFormat);
		if (!pmt->pbFormat)
			return E_OUTOFMEMORY;
		ZeroMemory(pmt->pbFormat, cbFormat);
		pmt->cbFormat = cbFormat;
	}
	return S_OK;
}

__declspec(dllexport) HRESULT WINAPI MoFreeMediaType(DMO_MEDIA_TYPE *pmt)
{
	if (!pmt)
		return E_POINTER;
	if (pmt->pbFormat) {
		CoTaskMemFree(pmt->pbFormat);
		pmt->pbFormat = NULL;
	}
	pmt->cbFormat = 0;
	if (pmt->pUnk) {
		IUnknown_Release(pmt->pUnk);
		pmt->pUnk = NULL;
	}
	return S_OK;
}

__declspec(dllexport) HRESULT WINAPI MoCopyMediaType(DMO_MEDIA_TYPE *dst, const DMO_MEDIA_TYPE *src)
{
	if (!dst || !src)
		return E_POINTER;
	*dst = *src;
	dst->pbFormat = NULL;
	dst->cbFormat = 0;
	if (dst->pUnk)
		IUnknown_AddRef(dst->pUnk);
	if (src->cbFormat && src->pbFormat) {
		dst->pbFormat = (BYTE *)CoTaskMemAlloc(src->cbFormat);
		if (!dst->pbFormat) {
			if (dst->pUnk) {
				IUnknown_Release(dst->pUnk);
				dst->pUnk = NULL;
			}
			return E_OUTOFMEMORY;
		}
		CopyMemory(dst->pbFormat, src->pbFormat, src->cbFormat);
		dst->cbFormat = src->cbFormat;
	}
	return S_OK;
}

__declspec(dllexport) HRESULT WINAPI MoCreateMediaType(DMO_MEDIA_TYPE **ppmt, DWORD cbFormat)
{
	HRESULT hr;
	if (!ppmt)
		return E_POINTER;
	*ppmt = (DMO_MEDIA_TYPE *)CoTaskMemAlloc(sizeof(DMO_MEDIA_TYPE));
	if (!*ppmt)
		return E_OUTOFMEMORY;
	hr = MoInitMediaType(*ppmt, cbFormat);
	if (FAILED(hr)) {
		CoTaskMemFree(*ppmt);
		*ppmt = NULL;
	}
	return hr;
}

__declspec(dllexport) HRESULT WINAPI MoDeleteMediaType(DMO_MEDIA_TYPE *pmt)
{
	if (!pmt)
		return E_POINTER;
	MoFreeMediaType(pmt);
	CoTaskMemFree(pmt);
	return S_OK;
}

__declspec(dllexport) HRESULT WINAPI MoDuplicateMediaType(DMO_MEDIA_TYPE **dst, const DMO_MEDIA_TYPE *src)
{
	HRESULT hr;
	if (!dst || !src)
		return E_POINTER;
	*dst = (DMO_MEDIA_TYPE *)CoTaskMemAlloc(sizeof(DMO_MEDIA_TYPE));
	if (!*dst)
		return E_OUTOFMEMORY;
	hr = MoCopyMediaType(*dst, src);
	if (FAILED(hr)) {
		CoTaskMemFree(*dst);
		*dst = NULL;
	}
	return hr;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
	(void)instance;
	(void)reason;
	(void)reserved;
	return TRUE;
}
