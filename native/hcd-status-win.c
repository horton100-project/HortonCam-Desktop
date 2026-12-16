/*
 * Horton Cam Desktop – állapotkép rajzolása (GDI → NV12)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "hcd-internal.h"
#include "../vcam/hc_vcam_shm.h"

#include <stdlib.h>
#include <string.h>

static uint8_t clamp8(double x)
{
	return (uint8_t)(x < 0 ? 0 : (x > 255 ? 255 : x + 0.5));
}

static void yuv709(int r, int g, int b, uint8_t *y, uint8_t *u, uint8_t *v)
{
	*y = clamp8(16 + 0.1826 * r + 0.6142 * g + 0.0620 * b);
	*u = clamp8(128 - 0.1006 * r - 0.3386 * g + 0.4392 * b);
	*v = clamp8(128 + 0.4392 * r - 0.3989 * g - 0.0403 * b);
}

static void text(HDC dc, const char *utf8, int height, int weight, COLORREF color, int top, int bottom)
{
	wchar_t w[300];
	if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, (int)(sizeof(w) / sizeof(w[0]))))
		return;
	HFONT f = CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
			      CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
	HGDIOBJ old = SelectObject(dc, f);
	SetTextColor(dc, color);
	RECT rc = {40, top, HC_VCAM_W - 40, bottom};
	DrawTextW(dc, w, -1, &rc, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
	SelectObject(dc, old);
	DeleteObject(f);
}

bool hcd_render_status(uint8_t *out, const char *line1, const char *line2)
{
	const int W = HC_VCAM_W, H = HC_VCAM_H;
	BITMAPINFO bi;
	memset(&bi, 0, sizeof(bi));
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = W;
	bi.bmiHeader.biHeight = -H;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void *bits = NULL;
	HDC dc = CreateCompatibleDC(NULL);
	HBITMAP bmp = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
	if (!bmp || !bits) {
		if (bmp)
			DeleteObject(bmp);
		if (dc)
			DeleteDC(dc);
		return false;
	}
	HGDIOBJ oldBmp = SelectObject(dc, bmp);
	RECT all = {0, 0, W, H};
	HBRUSH bg = CreateSolidBrush(RGB(28, 30, 36));
	FillRect(dc, &all, bg);
	DeleteObject(bg);
	RECT bar = {W / 2 - 160, 500, W / 2 + 160, 508};
	HBRUSH accent = CreateSolidBrush(RGB(255, 140, 0));
	FillRect(dc, &bar, accent);
	DeleteObject(accent);
	SetBkMode(dc, TRANSPARENT);
	text(dc, line1, 84, FW_BOLD, RGB(240, 240, 240), 360, 480);
	text(dc, line2, 48, FW_NORMAL, RGB(215, 215, 215), 540, 620);
	GdiFlush();

	const uint8_t *px = bits;
	uint8_t *Y = out, *UV = out + (size_t)W * H;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const uint8_t *p = px + ((size_t)y * W + x) * 4;
			uint8_t yy, uu, vv;
			yuv709(p[2], p[1], p[0], &yy, &uu, &vv);
			Y[(size_t)y * W + x] = yy;
		}
	for (int y = 0; y < H / 2; y++)
		for (int x = 0; x < W / 2; x++) {
			int r = 0, g = 0, b = 0;
			for (int dy = 0; dy < 2; dy++)
				for (int dx = 0; dx < 2; dx++) {
					const uint8_t *p = px + ((size_t)(2 * y + dy) * W + (2 * x + dx)) * 4;
					r += p[2];
					g += p[1];
					b += p[0];
				}
			uint8_t yy, uu, vv;
			yuv709(r / 4, g / 4, b / 4, &yy, &uu, &vv);
			UV[(size_t)y * W + 2 * x] = uu;
			UV[(size_t)y * W + 2 * x + 1] = vv;
		}
	SelectObject(dc, oldBmp);
	DeleteObject(bmp);
	DeleteDC(dc);
	return true;
}
