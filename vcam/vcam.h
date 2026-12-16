// Horton Cam Desktop – Windows 11 virtuális kamera (Media Foundation egyedi médiaforrás)
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A Windows kamerakezelője (Frame Server) tölti be ezt a DLL-t a saját folyamatában; az alkalmazások
// (Teams, Zoom, Kamera app) így látják a kamerát. A képet (1080p, 30 FPS, NV12) az app adja osztott memórián át; ha nem fut, „indítsd el az appot” kép.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <ks.h>
#include <ksproxy.h>
#include <wrl.h>
#include <cstdio>
#include <mutex>

#include "vcam_clsid.h"
#include "hc_vcam_shm.h"

/* A kamera-helyek COM-azonosítói: {543CDD81-B4C3-4A78-AB3C-AD1B1327C3C0} + hely */
inline GUID hc_vcam_clsid(unsigned slot)
{
	GUID g = {0x543cdd81, 0xb4c3, 0x4a78, {0xab, 0x3c, 0xad, 0x1b, 0x13, 0x27, 0xc3, (unsigned char)(0xc0 + slot)}};
	return g;
}

#define HC_VCAM_WIDTH 1920
#define HC_VCAM_HEIGHT 1080
#define HC_VCAM_FPS 30

namespace hcvcam {

/* élő COM-objektumok száma (DllCanUnloadNow) */
void ObjectCreated();
void ObjectDestroyed();

/* „Indítsd el az appot” kép (NV12, 1920x1080), egyszer rajzolva. NULL, ha nem sikerült. */
const BYTE *PlaceholderNV12();
void FreePlaceholder(); /* DLL kirakodásakor */

/* A kamera-hely osztott memóriája (a DLL hozza létre). */
class SharedFrames {
public:
	explicit SharedFrames(unsigned slot);
	~SharedFrames();
	hc_vcam_shm *Get() const { return m_view; }
	unsigned Slot() const { return m_slot; }

private:
	unsigned m_slot;
	HANDLE m_map = nullptr;
	hc_vcam_shm *m_view = nullptr;
};

using Microsoft::WRL::ChainInterfaces;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;
using Microsoft::WRL::ClassicCom;

class Source;

// ---- egy videófolyam (a kamera képe)
class Stream : public RuntimeClass<RuntimeClassFlags<ClassicCom>,
				   ChainInterfaces<IMFMediaStream2, IMFMediaStream, IMFMediaEventGenerator>, IKsControl> {
public:
	HRESULT RuntimeClassInitialize(Source *parent, DWORD id, SharedFrames *shm);
	~Stream();

	// IMFMediaEventGenerator
	IFACEMETHODIMP BeginGetEvent(IMFAsyncCallback *cb, IUnknown *state) override;
	IFACEMETHODIMP EndGetEvent(IMFAsyncResult *res, IMFMediaEvent **ev) override;
	IFACEMETHODIMP GetEvent(DWORD flags, IMFMediaEvent **ev) override;
	IFACEMETHODIMP QueueEvent(MediaEventType met, REFGUID ext, HRESULT hr, const PROPVARIANT *val) override;
	// IMFMediaStream
	IFACEMETHODIMP GetMediaSource(IMFMediaSource **src) override;
	IFACEMETHODIMP GetStreamDescriptor(IMFStreamDescriptor **sd) override;
	IFACEMETHODIMP RequestSample(IUnknown *token) override;
	// IMFMediaStream2
	IFACEMETHODIMP SetStreamState(MF_STREAM_STATE state) override;
	IFACEMETHODIMP GetStreamState(MF_STREAM_STATE *state) override;
	// IKsControl
	IFACEMETHODIMP KsProperty(PKSPROPERTY p, ULONG pl, LPVOID d, ULONG dl, ULONG *ret) override;
	IFACEMETHODIMP KsMethod(PKSMETHOD m, ULONG ml, LPVOID d, ULONG dl, ULONG *ret) override;
	IFACEMETHODIMP KsEvent(PKSEVENT e, ULONG el, LPVOID d, ULONG dl, ULONG *ret) override;

	// a forrás hívja
	HRESULT Start(const PROPVARIANT *start);
	HRESULT Stop();
	HRESULT Shutdown();
	HRESULT SetAllocator(IUnknown *alloc);
	HRESULT GetAttributes(IMFAttributes **attr);

private:
	HRESULT CreateSample(IMFSample **sample);
	void FillFrame(BYTE *y, LONG pitch, BYTE *uv);
	void SetConsumer(bool active);

	std::mutex m_lock;
	ComPtr<IMFMediaEventQueue> m_queue;
	ComPtr<IMFStreamDescriptor> m_sd;
	ComPtr<IMFAttributes> m_attr;
	ComPtr<IMFMediaType> m_type;
	ComPtr<IMFVideoSampleAllocatorEx> m_alloc;
	ComPtr<IMFMediaSource> m_parent; // a Shutdown elengedi (körkörös hivatkozás ellen)
	MF_STREAM_STATE m_state = MF_STREAM_STATE_STOPPED;
	bool m_shutdown = false;
	DWORD m_id = 0;
	ULONGLONG m_frame = 0;
	LONGLONG m_nextDue = 0; // ütemezés: 30 FPS
	SharedFrames *m_shm = nullptr; // a forrásé, a forrás Shutdown-jáig él
	BYTE *m_last = nullptr;        // az utolsó ép kép (szakadt olvasásnál ezt adjuk)
	BYTE *m_tmp = nullptr;         // olvasási puffer
	bool m_haveLast = false;
};

// ---- a médiaforrás (maga a kamera)
class Source : public RuntimeClass<RuntimeClassFlags<ClassicCom>,
				   ChainInterfaces<IMFMediaSourceEx, IMFMediaSource, IMFMediaEventGenerator>, IMFGetService,
				   IKsControl, IMFSampleAllocatorControl> {
public:
	HRESULT RuntimeClassInitialize(unsigned slot);
	~Source();

	// IMFMediaEventGenerator
	IFACEMETHODIMP BeginGetEvent(IMFAsyncCallback *cb, IUnknown *state) override;
	IFACEMETHODIMP EndGetEvent(IMFAsyncResult *res, IMFMediaEvent **ev) override;
	IFACEMETHODIMP GetEvent(DWORD flags, IMFMediaEvent **ev) override;
	IFACEMETHODIMP QueueEvent(MediaEventType met, REFGUID ext, HRESULT hr, const PROPVARIANT *val) override;
	// IMFMediaSource
	IFACEMETHODIMP CreatePresentationDescriptor(IMFPresentationDescriptor **pd) override;
	IFACEMETHODIMP GetCharacteristics(DWORD *chars) override;
	IFACEMETHODIMP Pause() override;
	IFACEMETHODIMP Shutdown() override;
	IFACEMETHODIMP Start(IMFPresentationDescriptor *pd, const GUID *timeFormat, const PROPVARIANT *start) override;
	IFACEMETHODIMP Stop() override;
	// IMFMediaSourceEx
	IFACEMETHODIMP GetSourceAttributes(IMFAttributes **attr) override;
	IFACEMETHODIMP GetStreamAttributes(DWORD id, IMFAttributes **attr) override;
	IFACEMETHODIMP SetD3DManager(IUnknown *mgr) override;
	// IMFGetService
	IFACEMETHODIMP GetService(REFGUID svc, REFIID riid, LPVOID *obj) override;
	// IKsControl
	IFACEMETHODIMP KsProperty(PKSPROPERTY p, ULONG pl, LPVOID d, ULONG dl, ULONG *ret) override;
	IFACEMETHODIMP KsMethod(PKSMETHOD m, ULONG ml, LPVOID d, ULONG dl, ULONG *ret) override;
	IFACEMETHODIMP KsEvent(PKSEVENT e, ULONG el, LPVOID d, ULONG dl, ULONG *ret) override;
	// IMFSampleAllocatorControl
	IFACEMETHODIMP SetDefaultAllocator(DWORD streamId, IUnknown *alloc) override;
	IFACEMETHODIMP GetAllocatorUsage(DWORD streamId, DWORD *inputId, MFSampleAllocatorUsage *usage) override;

private:
	std::mutex m_lock;
	ComPtr<IMFMediaEventQueue> m_queue;
	ComPtr<IMFAttributes> m_attr;
	ComPtr<IMFPresentationDescriptor> m_pd;
	ComPtr<Stream> m_stream;
	bool m_started = false;
	bool m_everStarted = false;
	bool m_shutdown = false;
	bool m_mfStarted = false;
	SharedFrames *m_shm = nullptr;
};

} // namespace hcvcam
