/*
 * Horton Cam Desktop – natív réteg, belső fejléc
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Állapotkép (NV12, 1920x1080) két sorral, UTF-8 szöveggel. */
bool hcd_render_status(uint8_t *nv12, const char *line1, const char *line2);

#ifdef __cplusplus
}
#endif
