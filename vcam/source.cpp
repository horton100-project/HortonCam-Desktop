// Horton Cam Desktop – virtuális kamera: médiaforrás
// SPDX-License-Identifier: GPL-2.0-or-later
#include "vcam.h"

#include <new>

using Microsoft::WRL::MakeAndInitialize;

namespace hcvcam {

HRESULT Source::RuntimeClassInitialize(unsigned slot)
{
	ObjectCreated();
	if (slot >= HC_VCAM_MAX_SLOTS)
		return E_INVALIDARG;
	/* Az osztott memória hiánya nem hiba: akkor a „indítsd el az appot” kép megy. */
	m_shm = new (std::nothrow) SharedFrames(slot);
	HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
	if (FAILED(hr))
		return hr;
	m_mfStarted = true;
	hr = MFCreateEventQueue(&m_queue);
	if (SUCCEEDED(hr))
		hr = MFCreateAttributes(&m_attr, 4);
	if (SUCCEEDED(hr))
		hr = MakeAndInitialize<Stream>(&m_stream, this, 0, m_shm);
	if (FAILED(hr))
		return hr;
	ComPtr<IMFStreamDescriptor> sd;
	hr = m_stream->GetStreamDescriptor(&sd);
	IMFStreamDescriptor *sds[] = {sd.Get()};
	if (SUCCEEDED(hr))
		hr = MFCreatePresentationDescriptor(1, sds, &m_pd);
	if (SUCCEEDED(hr))
		hr = m_pd->SelectStream(0);
	return hr;
}

Source::~Source()
{
	if (m_stream)
		m_stream->Shutdown(); /* nem hívták a Shutdown-t: a folyam ne mutasson a felszabadított memóriára */
	m_stream.Reset();
	delete m_shm;
	if (m_mfStarted)
		MFShutdown();
	ObjectDestroyed();
}

// ---- IMFMediaEventGenerator

IFACEMETHODIMP Source::BeginGetEvent(IMFAsyncCallback *cb, IUnknown *state)
{
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_queue->BeginGetEvent(cb, state);
}

IFACEMETHODIMP Source::EndGetEvent(IMFAsyncResult *res, IMFMediaEvent **ev)
{
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_queue->EndGetEvent(res, ev);
}

IFACEMETHODIMP Source::GetEvent(DWORD flags, IMFMediaEvent **ev)
{
	ComPtr<IMFMediaEventQueue> q;
	{
		std::lock_guard<std::mutex> g(m_lock);
		if (m_shutdown)
			return MF_E_SHUTDOWN;
		q = m_queue;
	}
	return q->GetEvent(flags, ev);
}

IFACEMETHODIMP Source::QueueEvent(MediaEventType met, REFGUID ext, HRESULT hr, const PROPVARIANT *val)
{
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_queue->QueueEventParamVar(met, ext, hr, val);
}

// ---- IMFMediaSource

IFACEMETHODIMP Source::CreatePresentationDescriptor(IMFPresentationDescriptor **pd)
{
	if (!pd)
		return E_POINTER;
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_pd->Clone(pd);
}

IFACEMETHODIMP Source::GetCharacteristics(DWORD *chars)
{
	if (!chars)
		return E_POINTER;
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	*chars = MFMEDIASOURCE_IS_LIVE;
	return S_OK;
}

IFACEMETHODIMP Source::Pause()
{
	return MF_E_INVALID_STATE_TRANSITION; // élő kamera: nincs szüneteltetés
}

IFACEMETHODIMP Source::Shutdown()
{
	ComPtr<Stream> stream;
	{
		std::lock_guard<std::mutex> g(m_lock);
		if (m_shutdown)
			return S_OK;
		m_shutdown = true;
		stream = m_stream;
		m_stream.Reset();
		m_queue->Shutdown();
	}
	if (stream)
		stream->Shutdown(); /* a folyam elengedi a forrásra mutató hivatkozását */
	return S_OK;
}

IFACEMETHODIMP Source::Start(IMFPresentationDescriptor *pd, const GUID *timeFormat, const PROPVARIANT *start)
{
	if (!pd || !start)
		return E_INVALIDARG;
	if (timeFormat && *timeFormat != GUID_NULL)
		return MF_E_UNSUPPORTED_TIME_FORMAT;
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;

	DWORD count = 0;
	HRESULT hr = pd->GetStreamDescriptorCount(&count);
	if (FAILED(hr))
		return hr;
	bool selected = false;
	for (DWORD i = 0; i < count; i++) {
		BOOL sel = FALSE;
		ComPtr<IMFStreamDescriptor> sd;
		if (SUCCEEDED(pd->GetStreamDescriptorByIndex(i, &sel, &sd)) && sel)
			selected = true;
	}
	if (!selected)
		return MF_E_INVALIDREQUEST;

	// Új (vagy újraindított) folyam jelzése, a forrás elindult, majd a folyam is.
	hr = m_queue->QueueEventParamUnk(m_everStarted ? MEUpdatedStream : MENewStream, GUID_NULL, S_OK,
					 static_cast<IMFMediaStream2 *>(m_stream.Get()));
	if (SUCCEEDED(hr))
		hr = m_queue->QueueEventParamVar(MESourceStarted, GUID_NULL, S_OK, start);
	if (SUCCEEDED(hr))
		hr = m_stream->Start(start);
	if (SUCCEEDED(hr)) {
		m_started = true;
		m_everStarted = true;
	}
	return hr;
}

IFACEMETHODIMP Source::Stop()
{
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	HRESULT hr = m_stream->Stop();
	if (SUCCEEDED(hr))
		hr = m_queue->QueueEventParamVar(MESourceStopped, GUID_NULL, S_OK, nullptr);
	m_started = false;
	return hr;
}

// ---- IMFMediaSourceEx

IFACEMETHODIMP Source::GetSourceAttributes(IMFAttributes **attr)
{
	if (!attr)
		return E_POINTER;
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_attr.CopyTo(attr);
}

IFACEMETHODIMP Source::GetStreamAttributes(DWORD id, IMFAttributes **attr)
{
	if (!attr)
		return E_POINTER;
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	if (id != 0)
		return MF_E_INVALIDSTREAMNUMBER;
	return m_stream->GetAttributes(attr);
}

IFACEMETHODIMP Source::SetD3DManager(IUnknown *)
{
	return S_OK; /* a képet a rendszer memóriájában állítjuk elő */
}

// ---- IMFGetService

IFACEMETHODIMP Source::GetService(REFGUID, REFIID, LPVOID *obj)
{
	if (obj)
		*obj = nullptr;
	return MF_E_UNSUPPORTED_SERVICE;
}

// ---- IKsControl

IFACEMETHODIMP Source::KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG *)
{
	return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

IFACEMETHODIMP Source::KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG *)
{
	return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

IFACEMETHODIMP Source::KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG *)
{
	return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

// ---- IMFSampleAllocatorControl

IFACEMETHODIMP Source::SetDefaultAllocator(DWORD streamId, IUnknown *alloc)
{
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	if (streamId != 0)
		return MF_E_INVALIDSTREAMNUMBER;
	return m_stream->SetAllocator(alloc);
}

IFACEMETHODIMP Source::GetAllocatorUsage(DWORD streamId, DWORD *inputId, MFSampleAllocatorUsage *usage)
{
	if (!inputId || !usage)
		return E_POINTER;
	if (streamId != 0)
		return MF_E_INVALIDSTREAMNUMBER;
	*inputId = streamId;
	*usage = MFSampleAllocatorUsage_UsesProvidedAllocator;
	return S_OK;
}

} // namespace hcvcam
