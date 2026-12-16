// Horton Cam Desktop – virtuális kamera: videófolyam
// SPDX-License-Identifier: GPL-2.0-or-later
#include "vcam.h"

#include <cstring>
#include <initializer_list>
#include <new>

namespace hcvcam {

// PINNAME_VIDEO_CAPTURE (= PIN_CATEGORY_CAPTURE) {FB6C4281-0353-11d1-905F-0000C0CC16BA}
static const GUID kPinCapture = {0xfb6c4281, 0x0353, 0x11d1, {0x90, 0x5f, 0x00, 0x00, 0xc0, 0xcc, 0x16, 0xba}};

static const LONGLONG kFrameDuration = 10000000LL / HC_VCAM_FPS; // 100 ns-os egységben

Stream::~Stream()
{
	delete[] m_last;
	delete[] m_tmp;
	ObjectDestroyed();
}

HRESULT Stream::RuntimeClassInitialize(Source *parent, DWORD id, SharedFrames *shm)
{
	ObjectCreated();
	m_id = id;
	m_parent = parent;
	m_shm = shm;
	m_last = new (std::nothrow) BYTE[HC_VCAM_FRAME_BYTES];
	m_tmp = new (std::nothrow) BYTE[HC_VCAM_FRAME_BYTES];
	HRESULT hr = MFCreateEventQueue(&m_queue);
	if (FAILED(hr))
		return hr;

	// Képformátum: NV12, 1920x1080, 30 FPS (a Teams/Zoom ezt jól kezeli)
	hr = MFCreateMediaType(&m_type);
	if (SUCCEEDED(hr))
		hr = m_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
	if (SUCCEEDED(hr))
		hr = m_type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
	if (SUCCEEDED(hr))
		hr = MFSetAttributeSize(m_type.Get(), MF_MT_FRAME_SIZE, HC_VCAM_WIDTH, HC_VCAM_HEIGHT);
	if (SUCCEEDED(hr))
		hr = MFSetAttributeRatio(m_type.Get(), MF_MT_FRAME_RATE, HC_VCAM_FPS, 1);
	if (SUCCEEDED(hr))
		hr = MFSetAttributeRatio(m_type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
	if (SUCCEEDED(hr))
		hr = m_type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
	if (SUCCEEDED(hr))
		hr = m_type->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
	if (SUCCEEDED(hr))
		hr = m_type->SetUINT32(MF_MT_FIXED_SIZE_SAMPLES, TRUE);
	if (SUCCEEDED(hr))
		hr = m_type->SetUINT32(MF_MT_SAMPLE_SIZE, HC_VCAM_WIDTH * HC_VCAM_HEIGHT * 3 / 2);
	if (SUCCEEDED(hr))
		hr = m_type->SetUINT32(MF_MT_DEFAULT_STRIDE, HC_VCAM_WIDTH);
	if (SUCCEEDED(hr))
		hr = m_type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
	if (FAILED(hr))
		return hr;

	IMFMediaType *types[] = {m_type.Get()};
	hr = MFCreateStreamDescriptor(m_id, 1, types, &m_sd);
	if (FAILED(hr))
		return hr;
	ComPtr<IMFMediaTypeHandler> handler;
	hr = m_sd->GetMediaTypeHandler(&handler);
	if (SUCCEEDED(hr))
		hr = handler->SetCurrentMediaType(m_type.Get());

	// Kamera-folyam jellemzői (a Frame Server ezekből tudja, hogy ez egy megosztható színes kamerakép)
	if (SUCCEEDED(hr))
		hr = MFCreateAttributes(&m_attr, 8);
	for (IMFAttributes *a : {static_cast<IMFAttributes *>(m_sd.Get()), m_attr.Get()}) {
		if (FAILED(hr))
			break;
		hr = a->SetGUID(MF_DEVICESTREAM_STREAM_CATEGORY, kPinCapture);
		if (SUCCEEDED(hr))
			hr = a->SetUINT32(MF_DEVICESTREAM_STREAM_ID, m_id);
		if (SUCCEEDED(hr))
			hr = a->SetUINT32(MF_DEVICESTREAM_FRAMESERVER_SHARED, 1);
		if (SUCCEEDED(hr))
			hr = a->SetUINT32(MF_DEVICESTREAM_ATTRIBUTE_FRAMESOURCE_TYPES, MFFrameSourceTypes_Color);
	}
	return hr;
}

// ---- IMFMediaEventGenerator

IFACEMETHODIMP Stream::BeginGetEvent(IMFAsyncCallback *cb, IUnknown *state)
{
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_queue->BeginGetEvent(cb, state);
}

IFACEMETHODIMP Stream::EndGetEvent(IMFAsyncResult *res, IMFMediaEvent **ev)
{
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_queue->EndGetEvent(res, ev);
}

IFACEMETHODIMP Stream::GetEvent(DWORD flags, IMFMediaEvent **ev)
{
	ComPtr<IMFMediaEventQueue> q;
	{
		std::lock_guard<std::mutex> g(m_lock);
		if (m_shutdown)
			return MF_E_SHUTDOWN;
		q = m_queue;
	}
	return q->GetEvent(flags, ev); // blokkolhat: zár nélkül
}

IFACEMETHODIMP Stream::QueueEvent(MediaEventType met, REFGUID ext, HRESULT hr, const PROPVARIANT *val)
{
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_queue->QueueEventParamVar(met, ext, hr, val);
}

// ---- IMFMediaStream

IFACEMETHODIMP Stream::GetMediaSource(IMFMediaSource **src)
{
	if (!src)
		return E_POINTER;
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown || !m_parent)
		return MF_E_SHUTDOWN;
	return m_parent.CopyTo(src);
}

IFACEMETHODIMP Stream::GetStreamDescriptor(IMFStreamDescriptor **sd)
{
	if (!sd)
		return E_POINTER;
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_sd.CopyTo(sd);
}

IFACEMETHODIMP Stream::RequestSample(IUnknown *token)
{
	LONGLONG wait = 0;
	{
		std::lock_guard<std::mutex> g(m_lock);
		if (m_shutdown)
			return MF_E_SHUTDOWN;
		if (m_state != MF_STREAM_STATE_RUNNING)
			return MF_E_INVALIDREQUEST;
		// 30 FPS ütemezés: ha túl korán kérik, kicsit várunk
		LONGLONG now = MFGetSystemTime();
		if (m_nextDue > now)
			wait = m_nextDue - now;
	}
	if (wait > 0)
		Sleep((DWORD)(wait / 10000));

	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	if (m_shm && m_shm->Get())
		InterlockedExchange64(&m_shm->Get()->consumer_ms, (LONG64)GetTickCount64());
	ComPtr<IMFSample> sample;
	HRESULT hr = CreateSample(&sample);
	LONGLONG now = MFGetSystemTime();
	if (SUCCEEDED(hr))
		hr = sample->SetSampleTime(now);
	if (SUCCEEDED(hr))
		hr = sample->SetSampleDuration(kFrameDuration);
	if (SUCCEEDED(hr) && token)
		hr = sample->SetUnknown(MFSampleExtension_Token, token);
	if (SUCCEEDED(hr))
		hr = m_queue->QueueEventParamUnk(MEMediaSample, GUID_NULL, S_OK, sample.Get());
	m_nextDue = (m_nextDue > 0 && m_nextDue + kFrameDuration > now) ? m_nextDue + kFrameDuration
									  : now + kFrameDuration;
	m_frame++;
	return hr;
}

// ---- IMFMediaStream2

IFACEMETHODIMP Stream::SetStreamState(MF_STREAM_STATE state)
{
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	if (state != MF_STREAM_STATE_STOPPED && state != MF_STREAM_STATE_PAUSED && state != MF_STREAM_STATE_RUNNING)
		return E_INVALIDARG;
	m_state = state;
	return S_OK;
}

IFACEMETHODIMP Stream::GetStreamState(MF_STREAM_STATE *state)
{
	if (!state)
		return E_POINTER;
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	*state = m_state;
	return S_OK;
}

// ---- IKsControl: egyedi kameratulajdonságaink nincsenek

IFACEMETHODIMP Stream::KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG *)
{
	return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

IFACEMETHODIMP Stream::KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG *)
{
	return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

IFACEMETHODIMP Stream::KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG *)
{
	return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

// ---- a forrás hívja

HRESULT Stream::Start(const PROPVARIANT *start)
{
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	if (m_alloc) {
		HRESULT hr = m_alloc->InitializeSampleAllocator(10, m_type.Get());
		if (FAILED(hr))
			m_alloc.Reset(); /* saját memóriapufferre váltunk */
	}
	m_state = MF_STREAM_STATE_RUNNING;
	m_nextDue = 0;
	SetConsumer(true);
	return m_queue->QueueEventParamVar(MEStreamStarted, GUID_NULL, S_OK, start);
}

HRESULT Stream::Stop()
{
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	m_state = MF_STREAM_STATE_STOPPED;
	SetConsumer(false);
	if (m_alloc)
		m_alloc->UninitializeSampleAllocator();
	return m_queue->QueueEventParamVar(MEStreamStopped, GUID_NULL, S_OK, nullptr);
}

HRESULT Stream::Shutdown()
{
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return S_OK;
	m_shutdown = true;
	m_state = MF_STREAM_STATE_STOPPED;
	SetConsumer(false);
	m_shm = nullptr;
	if (m_alloc) {
		m_alloc->UninitializeSampleAllocator();
		m_alloc.Reset();
	}
	m_queue->Shutdown();
	m_parent.Reset();
	return S_OK;
}

HRESULT Stream::SetAllocator(IUnknown *alloc)
{
	std::lock_guard<std::mutex> g(m_lock);
	if (m_shutdown)
		return MF_E_SHUTDOWN;
	m_alloc.Reset();
	if (!alloc)
		return S_OK;
	return alloc->QueryInterface(IID_PPV_ARGS(&m_alloc));
}

HRESULT Stream::GetAttributes(IMFAttributes **attr)
{
	if (!attr)
		return E_POINTER;
	std::lock_guard<std::mutex> g(m_lock);
	return m_shutdown ? MF_E_SHUTDOWN : m_attr.CopyTo(attr);
}

// ---- képkocka

HRESULT Stream::CreateSample(IMFSample **out)
{
	ComPtr<IMFSample> sample;
	ComPtr<IMFMediaBuffer> buffer;
	HRESULT hr;
	if (m_alloc) {
		hr = m_alloc->AllocateSample(&sample);
		if (SUCCEEDED(hr))
			hr = sample->GetBufferByIndex(0, &buffer);
	} else {
		hr = MFCreateSample(&sample);
		if (SUCCEEDED(hr))
			hr = MFCreateMemoryBuffer(HC_VCAM_WIDTH * HC_VCAM_HEIGHT * 3 / 2, &buffer);
		if (SUCCEEDED(hr))
			hr = sample->AddBuffer(buffer.Get());
	}
	if (FAILED(hr))
		return hr;

	ComPtr<IMF2DBuffer2> b2d;
	if (SUCCEEDED(buffer.As(&b2d))) {
		BYTE *scan0 = nullptr, *start = nullptr;
		LONG pitch = 0;
		DWORD len = 0;
		hr = b2d->Lock2DSize(MF2DBuffer_LockFlags_Write, &scan0, &pitch, &start, &len);
		if (FAILED(hr))
			return hr;
		if (pitch > 0 && len >= (DWORD)pitch * HC_VCAM_HEIGHT * 3 / 2)
			FillFrame(scan0, pitch, scan0 + (size_t)pitch * HC_VCAM_HEIGHT);
		b2d->Unlock2D();
	} else {
		BYTE *data = nullptr;
		DWORD max = 0;
		hr = buffer->Lock(&data, &max, nullptr);
		if (FAILED(hr))
			return hr;
		DWORD need = HC_VCAM_WIDTH * HC_VCAM_HEIGHT * 3 / 2;
		if (max >= need)
			FillFrame(data, HC_VCAM_WIDTH, data + (size_t)HC_VCAM_WIDTH * HC_VCAM_HEIGHT);
		buffer->Unlock();
		buffer->SetCurrentLength(need);
	}
	*out = sample.Detach();
	return S_OK;
}

void Stream::SetConsumer(bool active)
{
	if (m_shm && m_shm->Get()) {
		InterlockedExchange((volatile LONG *)&m_shm->Get()->consumer_active, active ? 1 : 0);
		InterlockedExchange64(&m_shm->Get()->consumer_ms, (LONG64)GetTickCount64());
	}
}

static void copy_nv12(const BYTE *src, BYTE *y, LONG pitch, BYTE *uv)
{
	for (int row = 0; row < HC_VCAM_HEIGHT; row++)
		memcpy(y + (size_t)row * pitch, src + (size_t)row * HC_VCAM_WIDTH, HC_VCAM_WIDTH);
	const BYTE *suv = src + (size_t)HC_VCAM_WIDTH * HC_VCAM_HEIGHT;
	for (int row = 0; row < HC_VCAM_HEIGHT / 2; row++)
		memcpy(uv + (size_t)row * pitch, suv + (size_t)row * HC_VCAM_WIDTH, HC_VCAM_WIDTH);
}

static void fill_black(BYTE *y, LONG pitch, BYTE *uv)
{
	for (int row = 0; row < HC_VCAM_HEIGHT; row++)
		memset(y + (size_t)row * pitch, 16, HC_VCAM_WIDTH);
	for (int row = 0; row < HC_VCAM_HEIGHT / 2; row++)
		memset(uv + (size_t)row * pitch, 128, HC_VCAM_WIDTH);
}

/* Az app képe az osztott memóriából; ha az app nem fut (nincs friss kép): „indítsd el az appot” kép. */
void Stream::FillFrame(BYTE *y, LONG pitch, BYTE *uv)
{
	hc_vcam_shm *m = (m_shm ? m_shm->Get() : nullptr);
	bool fresh = false;
	if (m && m->magic == HC_VCAM_MAGIC && m->version == HC_VCAM_VERSION && m->width == HC_VCAM_WIDTH &&
	    m->height == HC_VCAM_HEIGHT) {
		LONG64 hb = InterlockedCompareExchange64((volatile LONG64 *)&m->heartbeat_ms, 0, 0);
		LONG64 now = (LONG64)GetTickCount64();
		fresh = hb > 0 && now - hb < HC_VCAM_STALE_MS;
	}
	if (fresh && m_last && m_tmp) {
		LONG f = InterlockedCompareExchange((volatile LONG *)&m->front, 0, 0) & 1;
		LONG64 s1 = InterlockedCompareExchange64((volatile LONG64 *)&m->frame_seq[f], 0, 0);
		memcpy(m_tmp, m->frames[f], HC_VCAM_FRAME_BYTES);
		MemoryBarrier();
		LONG64 s2 = InterlockedCompareExchange64((volatile LONG64 *)&m->frame_seq[f], 0, 0);
		if (s1 == s2 && s1 > 0) {
			BYTE *t = m_last; /* ép kép: ez lesz az „utolsó jó” */
			m_last = m_tmp;
			m_tmp = t;
			m_haveLast = true;
		}
		/* szakadt olvasás (az app épp ugyanebbe írt): az előző ép képet adjuk */
		if (m_haveLast)
			copy_nv12(m_last, y, pitch, uv);
		else
			fill_black(y, pitch, uv);
		return;
	}
	m_haveLast = false;
	const BYTE *ph = PlaceholderNV12();
	if (ph)
		copy_nv12(ph, y, pitch, uv);
	else
		fill_black(y, pitch, uv);
}

} // namespace hcvcam
