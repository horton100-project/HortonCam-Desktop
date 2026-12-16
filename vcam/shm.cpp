// Horton Cam Desktop – virtuális kamera: osztott memória és „indítsd el az appot” kép
// SPDX-License-Identifier: GPL-2.0-or-later
#include "vcam.h"

#include <sddl.h>

#include <mutex>
#include <new>

namespace hcvcam {

/*
 * Jogosultság: SYSTEM és LocalService (a kamerakezelő) teljes, a helyben bejelentkezett (interaktív)
 * felhasználók olvasás+írás (FILE_MAP_READ|FILE_MAP_WRITE = 0x6). Más (pl. hálózati, szolgáltatás-)
 * fiók nem fér hozzá. A Global\ névtérben csak SeCreateGlobalPrivilege-dzsel lehet létrehozni, így
 * sima felhasználó nem tudja előre „lefoglalni” a nevet.
 */
static const wchar_t *kSddl = L"D:P(A;;GA;;;SY)(A;;GA;;;LS)(A;;0x0006;;;IU)";

SharedFrames::SharedFrames(unsigned slot) : m_slot(slot)
{
	wchar_t name[64];
	swprintf_s(name, HC_VCAM_SHM_NAME_FMT, slot);

	PSECURITY_DESCRIPTOR sd = nullptr;
	if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kSddl, SDDL_REVISION_1, &sd, nullptr))
		return;
	SECURITY_ATTRIBUTES sa = {sizeof(sa), sd, FALSE};
	m_map = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, (DWORD)sizeof(hc_vcam_shm), name);
	DWORD err = GetLastError();
	LocalFree(sd);
	if (!m_map)
		return;
	m_view = static_cast<hc_vcam_shm *>(MapViewOfFile(m_map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(hc_vcam_shm)));
	if (!m_view) {
		CloseHandle(m_map);
		m_map = nullptr;
		return;
	}
	if (err != ERROR_ALREADY_EXISTS) {
		/* új memória (nullázva): fejléc */
		m_view->width = HC_VCAM_W;
		m_view->height = HC_VCAM_H;
		m_view->version = HC_VCAM_VERSION;
		MemoryBarrier();
		m_view->magic = HC_VCAM_MAGIC;
	}
}

SharedFrames::~SharedFrames()
{
	if (m_view)
		UnmapViewOfFile(m_view);
	if (m_map)
		CloseHandle(m_map);
}

// ------------------------------------------------------------------ „Indítsd el az appot” kép

static void rgb_to_yuv709(int r, int g, int b, BYTE &y, BYTE &u, BYTE &v)
{
	/* BT.709, szűkített tartomány */
	double Y = 16 + (0.1826 * r + 0.6142 * g + 0.0620 * b);
	double U = 128 + (-0.1006 * r - 0.3386 * g + 0.4392 * b);
	double V = 128 + (0.4392 * r - 0.3989 * g - 0.0403 * b);
	auto clamp = [](double x) { return (BYTE)(x < 0 ? 0 : (x > 255 ? 255 : x + 0.5)); };
	y = clamp(Y);
	u = clamp(U);
	v = clamp(V);
}

static void draw_text(HDC dc, const wchar_t *text, int height, int weight, COLORREF color, RECT rc)
{
	HFONT f = CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
			      CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
	HGDIOBJ old = SelectObject(dc, f);
	SetTextColor(dc, color);
	DrawTextW(dc, text, -1, &rc, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
	SelectObject(dc, old);
	DeleteObject(f);
}

static BYTE *render_placeholder()
{
	const int W = HC_VCAM_W, H = HC_VCAM_H;
	BYTE *out = new (std::nothrow) BYTE[HC_VCAM_FRAME_BYTES];
	if (!out)
		return nullptr;

	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = W;
	bi.bmiHeader.biHeight = -H; /* felülről lefelé */
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void *bits = nullptr;
	HDC dc = CreateCompatibleDC(nullptr);
	HBITMAP bmp = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
	if (!bmp || !bits) {
		if (dc)
			DeleteDC(dc);
		delete[] out;
		return nullptr;
	}
	HGDIOBJ oldBmp = SelectObject(dc, bmp);

	RECT all = {0, 0, W, H};
	HBRUSH bg = CreateSolidBrush(RGB(28, 30, 36));
	FillRect(dc, &all, bg);
	DeleteObject(bg);
	RECT bar = {W / 2 - 160, 470, W / 2 + 160, 478};
	HBRUSH accent = CreateSolidBrush(RGB(255, 140, 0));
	FillRect(dc, &bar, accent);
	DeleteObject(accent);

	SetBkMode(dc, TRANSPARENT);
	draw_text(dc, L"Horton Cam", 110, FW_BOLD, RGB(240, 240, 240), RECT{0, 300, W, 450});
	draw_text(dc, L"Indítsd el a Horton Cam Desktop alkalmazást", 52, FW_NORMAL, RGB(220, 220, 220),
		  RECT{0, 520, W, 600});
	draw_text(dc, L"Start the Horton Cam Desktop app", 40, FW_NORMAL, RGB(150, 150, 160), RECT{0, 610, W, 680});
	GdiFlush();

	/* BGRA → NV12 */
	const BYTE *px = static_cast<const BYTE *>(bits);
	BYTE *Y = out, *UV = out + (size_t)W * H;
	for (int y = 0; y < H; y++) {
		for (int x = 0; x < W; x++) {
			const BYTE *p = px + ((size_t)y * W + x) * 4;
			BYTE yy, uu, vv;
			rgb_to_yuv709(p[2], p[1], p[0], yy, uu, vv);
			Y[(size_t)y * W + x] = yy;
		}
	}
	for (int y = 0; y < H / 2; y++) {
		for (int x = 0; x < W / 2; x++) {
			int r = 0, g = 0, b = 0;
			for (int dy = 0; dy < 2; dy++)
				for (int dx = 0; dx < 2; dx++) {
					const BYTE *p = px + ((size_t)(2 * y + dy) * W + (2 * x + dx)) * 4;
					r += p[2];
					g += p[1];
					b += p[0];
				}
			BYTE yy, uu, vv;
			rgb_to_yuv709(r / 4, g / 4, b / 4, yy, uu, vv);
			UV[(size_t)y * W + 2 * x] = uu;
			UV[(size_t)y * W + 2 * x + 1] = vv;
		}
	}

	SelectObject(dc, oldBmp);
	DeleteObject(bmp);
	DeleteDC(dc);
	return out;
}

static std::once_flag g_placeholderOnce;
static BYTE *g_placeholder = nullptr;

const BYTE *PlaceholderNV12()
{
	std::call_once(g_placeholderOnce, [] { g_placeholder = render_placeholder(); });
	return g_placeholder;
}

void FreePlaceholder()
{
	delete[] g_placeholder;
	g_placeholder = nullptr;
}

} // namespace hcvcam
