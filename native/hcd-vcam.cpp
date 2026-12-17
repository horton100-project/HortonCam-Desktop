// Horton Cam Desktop – a Windows virtuális kamera felvétele / törlése
// SPDX-License-Identifier: GPL-2.0-or-later
#define HCD_BUILD
#include "hcd-port.h"
#include "hcd.h"
#include "../vcam/hc_vcam_shm.h"

#include <mfapi.h>
#include <mfvirtualcamera.h>
#include <wrl/client.h>

#include <cstdio>

using Microsoft::WRL::ComPtr;

namespace {

/* A hívó szálon COM + Media Foundation (és a végén vissza). */
struct MfScope {
	bool com = false, mf = false;
	HRESULT hr = S_OK;
	MfScope()
	{
		hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		if (hr == RPC_E_CHANGED_MODE)
			hr = S_OK; /* a hívó szál már STA (pl. felületi szál): úgy is működik */
		else
			com = SUCCEEDED(hr);
		if (SUCCEEDED(hr)) {
			hr = MFStartup(MF_VERSION);
			mf = SUCCEEDED(hr);
		}
	}
	~MfScope()
	{
		if (mf)
			MFShutdown();
		if (com)
			CoUninitialize();
	}
};

HRESULT camera(int slot, const char *utf8, bool add)
{
	if (slot < 0 || slot >= HC_VCAM_MAX_SLOTS || !utf8 || !*utf8)
		return E_INVALIDARG;
	wchar_t name[128];
	if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, name, 128))
		return E_INVALIDARG;
	MfScope scope;
	if (FAILED(scope.hr))
		return scope.hr;
	wchar_t clsid[64];
	swprintf_s(clsid, HC_VCAM_CLSID_FMT, (unsigned)slot);
	ComPtr<IMFVirtualCamera> cam;
	/* Ugyanazokkal az adatokkal ugyanazt a (tartós) kamerát kapjuk vissza. */
	HRESULT hr = MFCreateVirtualCamera(MFVirtualCameraType_SoftwareCameraSource, MFVirtualCameraLifetime_System,
					   MFVirtualCameraAccess_CurrentUser, name, clsid, nullptr, 0, &cam);
	if (FAILED(hr))
		return hr;
	return add ? cam->Start(nullptr) : cam->Remove();
}

} // namespace

extern "C" int32_t hcd_vcam_add(int slot, const char *name)
{
	return camera(slot, name, true);
}

extern "C" int32_t hcd_vcam_remove(int slot, const char *name)
{
	return camera(slot, name, false);
}
