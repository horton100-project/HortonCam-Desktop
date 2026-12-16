// Horton Cam Desktop – virtuális kamera: aktiváló objektum és DLL-belépési pontok
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A Frame Server a regisztrált CLSID-n keresztül egy IMFActivate-et kér, és abból hozza létre a forrást.
// Kamera-helyenként (0–7) külön CLSID; az osztálygyár a CLSID-ből tudja, melyik hely osztott memóriáját nyissa.
#include "vcam.h"

#include <atomic>
#include <string>

using Microsoft::WRL::Make;
using Microsoft::WRL::MakeAndInitialize;

static std::atomic<long> g_objects{0};
static std::atomic<long> g_locks{0};

void hcvcam::ObjectCreated() { g_objects++; }
void hcvcam::ObjectDestroyed() { g_objects--; }

namespace hcvcam {

class Activate : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ChainInterfaces<IMFActivate, IMFAttributes>> {
public:
	explicit Activate(unsigned slot) : m_slot(slot)
	{
		ObjectCreated();
		MFCreateAttributes(&m_attr, 4);
	}
	~Activate() { ObjectDestroyed(); }

	// IMFActivate
	IFACEMETHODIMP ActivateObject(REFIID riid, void **ppv) override
	{
		if (!ppv)
			return E_POINTER;
		*ppv = nullptr;
		std::lock_guard<std::mutex> g(m_lock);
		if (!m_source) {
			HRESULT hr = MakeAndInitialize<Source>(&m_source, m_slot);
			if (FAILED(hr))
				return hr;
		}
		return m_source->QueryInterface(riid, ppv);
	}
	IFACEMETHODIMP ShutdownObject() override
	{
		std::lock_guard<std::mutex> g(m_lock);
		if (m_source) {
			m_source->Shutdown();
			m_source.Reset();
		}
		return S_OK;
	}
	IFACEMETHODIMP DetachObject() override
	{
		std::lock_guard<std::mutex> g(m_lock);
		m_source.Reset();
		return S_OK;
	}

	// IMFAttributes – a belső attribútumtárhoz továbbítva
#define FWD(call)                    \
	if (!m_attr)                 \
		return E_OUTOFMEMORY; \
	return m_attr->call
	IFACEMETHODIMP GetItem(REFGUID k, PROPVARIANT *v) override { FWD(GetItem(k, v)); }
	IFACEMETHODIMP GetItemType(REFGUID k, MF_ATTRIBUTE_TYPE *t) override { FWD(GetItemType(k, t)); }
	IFACEMETHODIMP CompareItem(REFGUID k, REFPROPVARIANT v, BOOL *r) override { FWD(CompareItem(k, v, r)); }
	IFACEMETHODIMP Compare(IMFAttributes *a, MF_ATTRIBUTES_MATCH_TYPE t, BOOL *r) override { FWD(Compare(a, t, r)); }
	IFACEMETHODIMP GetUINT32(REFGUID k, UINT32 *v) override { FWD(GetUINT32(k, v)); }
	IFACEMETHODIMP GetUINT64(REFGUID k, UINT64 *v) override { FWD(GetUINT64(k, v)); }
	IFACEMETHODIMP GetDouble(REFGUID k, double *v) override { FWD(GetDouble(k, v)); }
	IFACEMETHODIMP GetGUID(REFGUID k, GUID *v) override { FWD(GetGUID(k, v)); }
	IFACEMETHODIMP GetStringLength(REFGUID k, UINT32 *l) override { FWD(GetStringLength(k, l)); }
	IFACEMETHODIMP GetString(REFGUID k, LPWSTR s, UINT32 n, UINT32 *l) override { FWD(GetString(k, s, n, l)); }
	IFACEMETHODIMP GetAllocatedString(REFGUID k, LPWSTR *s, UINT32 *l) override { FWD(GetAllocatedString(k, s, l)); }
	IFACEMETHODIMP GetBlobSize(REFGUID k, UINT32 *n) override { FWD(GetBlobSize(k, n)); }
	IFACEMETHODIMP GetBlob(REFGUID k, UINT8 *b, UINT32 n, UINT32 *l) override { FWD(GetBlob(k, b, n, l)); }
	IFACEMETHODIMP GetAllocatedBlob(REFGUID k, UINT8 **b, UINT32 *n) override { FWD(GetAllocatedBlob(k, b, n)); }
	IFACEMETHODIMP GetUnknown(REFGUID k, REFIID r, LPVOID *p) override { FWD(GetUnknown(k, r, p)); }
	IFACEMETHODIMP SetItem(REFGUID k, REFPROPVARIANT v) override { FWD(SetItem(k, v)); }
	IFACEMETHODIMP DeleteItem(REFGUID k) override { FWD(DeleteItem(k)); }
	IFACEMETHODIMP DeleteAllItems() override { FWD(DeleteAllItems()); }
	IFACEMETHODIMP SetUINT32(REFGUID k, UINT32 v) override { FWD(SetUINT32(k, v)); }
	IFACEMETHODIMP SetUINT64(REFGUID k, UINT64 v) override { FWD(SetUINT64(k, v)); }
	IFACEMETHODIMP SetDouble(REFGUID k, double v) override { FWD(SetDouble(k, v)); }
	IFACEMETHODIMP SetGUID(REFGUID k, REFGUID v) override { FWD(SetGUID(k, v)); }
	IFACEMETHODIMP SetString(REFGUID k, LPCWSTR v) override { FWD(SetString(k, v)); }
	IFACEMETHODIMP SetBlob(REFGUID k, const UINT8 *b, UINT32 n) override { FWD(SetBlob(k, b, n)); }
	IFACEMETHODIMP SetUnknown(REFGUID k, IUnknown *u) override { FWD(SetUnknown(k, u)); }
	IFACEMETHODIMP LockStore() override { FWD(LockStore()); }
	IFACEMETHODIMP UnlockStore() override { FWD(UnlockStore()); }
	IFACEMETHODIMP GetCount(UINT32 *n) override { FWD(GetCount(n)); }
	IFACEMETHODIMP GetItemByIndex(UINT32 i, GUID *k, PROPVARIANT *v) override { FWD(GetItemByIndex(i, k, v)); }
	IFACEMETHODIMP CopyAllItems(IMFAttributes *dest) override { FWD(CopyAllItems(dest)); }
#undef FWD

private:
	unsigned m_slot;
	std::mutex m_lock;
	ComPtr<IMFAttributes> m_attr;
	ComPtr<Source> m_source;
};

class Factory : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IClassFactory> {
public:
	explicit Factory(unsigned slot) : m_slot(slot) { ObjectCreated(); }
	~Factory() { ObjectDestroyed(); }
	IFACEMETHODIMP CreateInstance(IUnknown *outer, REFIID riid, void **ppv) override
	{
		if (!ppv)
			return E_POINTER;
		*ppv = nullptr;
		if (outer)
			return CLASS_E_NOAGGREGATION;
		ComPtr<Activate> a = Make<Activate>(m_slot);
		if (!a)
			return E_OUTOFMEMORY;
		return a->QueryInterface(riid, ppv);
	}
	IFACEMETHODIMP LockServer(BOOL lock) override
	{
		if (lock)
			g_locks++;
		else
			g_locks--;
		return S_OK;
	}

private:
	unsigned m_slot;
};

} // namespace hcvcam

// ------------------------------------------------------------------ DLL-belépési pontok

static HMODULE g_module;

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID reserved)
{
	if (reason == DLL_PROCESS_ATTACH) {
		g_module = mod;
		DisableThreadLibraryCalls(mod);
	} else if (reason == DLL_PROCESS_DETACH && reserved == nullptr) {
		hcvcam::FreePlaceholder(); /* kirakodás (nem a folyamat vége) */
	}
	return TRUE;
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, LPVOID *ppv)
{
	if (!ppv)
		return E_POINTER;
	*ppv = nullptr;
	for (unsigned slot = 0; slot < HC_VCAM_MAX_SLOTS; slot++) {
		if (IsEqualCLSID(clsid, hc_vcam_clsid(slot))) {
			Microsoft::WRL::ComPtr<hcvcam::Factory> f = Make<hcvcam::Factory>(slot);
			if (!f)
				return E_OUTOFMEMORY;
			return f->QueryInterface(riid, ppv);
		}
	}
	return CLASS_E_CLASSNOTAVAILABLE;
}

STDAPI DllCanUnloadNow()
{
	return (g_objects.load() == 0 && g_locks.load() == 0) ? S_OK : S_FALSE;
}

static std::wstring clsid_key(unsigned slot)
{
	wchar_t buf[64];
	swprintf_s(buf, HC_VCAM_CLSID_FMT, slot);
	return std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + buf;
}

static HRESULT set_value(HKEY key, const wchar_t *name, const std::wstring &value)
{
	LSTATUS s = RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE *>(value.c_str()),
				   (DWORD)((value.size() + 1) * sizeof(wchar_t)));
	return HRESULT_FROM_WIN32(s);
}

// HKLM\SOFTWARE\Classes\CLSID\{...}\InprocServer32 – a Frame Server (LocalService) innen olvassa.
STDAPI DllUnregisterServer();

STDAPI DllRegisterServer()
{
	wchar_t path[MAX_PATH];
	DWORD n = GetModuleFileNameW(g_module, path, MAX_PATH);
	if (n == 0 || n >= MAX_PATH)
		return E_FAIL;
	/* az első próbaverzió bejegyzése már nem kell */
	RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + HC_VCAM_CLSID_STR).c_str());
	HRESULT hr = S_OK;
	for (unsigned slot = 0; slot < HC_VCAM_MAX_SLOTS && SUCCEEDED(hr); slot++) {
		HKEY key = nullptr, inproc = nullptr;
		LSTATUS s = RegCreateKeyExW(HKEY_LOCAL_MACHINE, clsid_key(slot).c_str(), 0, nullptr, 0, KEY_WRITE,
					    nullptr, &key, nullptr);
		if (s != ERROR_SUCCESS)
			return HRESULT_FROM_WIN32(s);
		hr = set_value(key, nullptr, L"Horton Cam virtual camera");
		if (SUCCEEDED(hr)) {
			s = RegCreateKeyExW(key, L"InprocServer32", 0, nullptr, 0, KEY_WRITE, nullptr, &inproc, nullptr);
			hr = HRESULT_FROM_WIN32(s);
		}
		if (SUCCEEDED(hr))
			hr = set_value(inproc, nullptr, path);
		if (SUCCEEDED(hr))
			hr = set_value(inproc, L"ThreadingModel", L"Both");
		if (inproc)
			RegCloseKey(inproc);
		RegCloseKey(key);
	}
	if (FAILED(hr))
		DllUnregisterServer();
	return hr;
}

STDAPI DllUnregisterServer()
{
	HRESULT res = S_OK;
	for (unsigned slot = 0; slot < HC_VCAM_MAX_SLOTS; slot++) {
		LSTATUS s = RegDeleteTreeW(HKEY_LOCAL_MACHINE, clsid_key(slot).c_str());
		if (s != ERROR_SUCCESS && s != ERROR_FILE_NOT_FOUND)
			res = HRESULT_FROM_WIN32(s);
	}
	/* az első próbaverzió bejegyzése is menjen */
	RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + HC_VCAM_CLSID_STR).c_str());
	return res;
}
