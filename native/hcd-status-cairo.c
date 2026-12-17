/*
 * Horton Cam Desktop – állapotkép rajzolása Linuxon (cairo → NV12), a Windows-os (GDI) változat megfelelője.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "hcd-port.h"

#include <cairo.h>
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

/* Középre igazított, szükség esetén kicsinyített sor. */
static void line(cairo_t *cr, const char *text, double size, bool bold, double gray, double center_y)
{
	cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
	cairo_set_font_size(cr, size);
	cairo_text_extents_t ext;
	cairo_text_extents(cr, text, &ext);
	if (ext.width > HCD_W - 80) {
		cairo_set_font_size(cr, size * (HCD_W - 80) / ext.width);
		cairo_text_extents(cr, text, &ext);
	}
	cairo_set_source_rgb(cr, gray, gray, gray);
	cairo_move_to(cr, (HCD_W - ext.width) / 2 - ext.x_bearing, center_y - ext.height / 2 - ext.y_bearing);
	cairo_show_text(cr, text);
}

bool hcd_render_status(uint8_t *out, const char *line1, const char *line2)
{
	cairo_surface_t *sf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, HCD_W, HCD_H);
	if (cairo_surface_status(sf) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(sf);
		return false;
	}
	cairo_t *cr = cairo_create(sf);
	cairo_set_source_rgb(cr, 28 / 255.0, 30 / 255.0, 36 / 255.0);
	cairo_paint(cr);
	cairo_set_source_rgb(cr, 1.0, 140 / 255.0, 0);
	cairo_rectangle(cr, HCD_W / 2 - 160, 500, 320, 8);
	cairo_fill(cr);
	line(cr, line1, 84, true, 240 / 255.0, 420);
	line(cr, line2, 48, false, 215 / 255.0, 580);
	cairo_destroy(cr);
	cairo_surface_flush(sf);

	const uint8_t *px = cairo_image_surface_get_data(sf);
	int stride = cairo_image_surface_get_stride(sf);
	uint8_t *Y = out, *UV = out + (size_t)HCD_W * HCD_H;
	/* CAIRO_FORMAT_RGB24: 32 bites, a gép bájtsorrendjében 0xXXRRGGBB (kis-endian: B, G, R, X) */
	for (int y = 0; y < HCD_H; y++)
		for (int x = 0; x < HCD_W; x++) {
			const uint8_t *p = px + (size_t)y * stride + (size_t)x * 4;
			uint8_t yy, uu, vv;
			yuv709(p[2], p[1], p[0], &yy, &uu, &vv);
			Y[(size_t)y * HCD_W + x] = yy;
		}
	for (int y = 0; y < HCD_H / 2; y++)
		for (int x = 0; x < HCD_W / 2; x++) {
			int r = 0, g = 0, b = 0;
			for (int dy = 0; dy < 2; dy++)
				for (int dx = 0; dx < 2; dx++) {
					const uint8_t *p = px + (size_t)(2 * y + dy) * stride + (size_t)(2 * x + dx) * 4;
					r += p[2];
					g += p[1];
					b += p[0];
				}
			uint8_t yy, uu, vv;
			yuv709(r / 4, g / 4, b / 4, &yy, &uu, &vv);
			UV[(size_t)y * HCD_W + 2 * x] = uu;
			UV[(size_t)y * HCD_W + 2 * x + 1] = vv;
		}
	cairo_surface_destroy(sf);
	return true;
}
