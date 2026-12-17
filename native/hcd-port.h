/*
 * Horton Cam Desktop – natív réteg: platformfüggetlen segédek (idő, 64 bites atomikus értékek) és a
 * virtuális kamera kimenete (Windows: osztott memória a kamera-DLL-nek; Linux: v4l2loopback eszköz).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "hc-platform.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* A kamera képe: 1920x1080 NV12 (a Windows-os kamera-DLL-lel azonos). */
#define HCD_W 1920
#define HCD_H 1080
#define HCD_FRAME_BYTES (HCD_W * HCD_H * 3 / 2)

static inline uint64_t hcd_now_ms(void)
{
	return hc_time_ns() / 1000000ULL;
}

/* 64 bites atomikus érték (a hc_atomic long, ami Windowson 32 bites). */
static inline int64_t hcd_a64_load(volatile int64_t *p)
{
#ifdef _WIN32
	return InterlockedCompareExchange64((volatile LONG64 *)p, 0, 0);
#else
	return __atomic_load_n(p, __ATOMIC_SEQ_CST);
#endif
}

static inline void hcd_a64_store(volatile int64_t *p, int64_t v)
{
#ifdef _WIN32
	InterlockedExchange64((volatile LONG64 *)p, v);
#else
	__atomic_store_n(p, v, __ATOMIC_SEQ_CST);
#endif
}

static inline void hcd_a64_inc(volatile int64_t *p)
{
#ifdef _WIN32
	InterlockedIncrement64((volatile LONG64 *)p);
#else
	__atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST);
#endif
}

/* ---- a virtuális kamera kimenete (egy kamera-hely) */

typedef struct hcd_out hcd_out;

/* Megnyitás, ha elérhető (Windows: a kamera-DLL már létrehozta az osztott memóriát; Linux: van eszköz a
 * hcd_vcam_add-ból). NULL: még nem elérhető, később újra próbálható. */
hcd_out *hcd_out_open(int slot);
void hcd_out_close(hcd_out *o);
/* Egy alkalmazás épp használja-e a kamerát. */
bool hcd_out_consumer(hcd_out *o);
/* Egy kép írása: begin → a puffer kitöltése (NV12, HCD_W x HCD_H) → commit. A commit hamisat ad, ha a kimenet
 * elromlott (pl. az eszközt törölték): ilyenkor be kell zárni, és később újra megnyitni. */
uint8_t *hcd_out_begin(hcd_out *o);
bool hcd_out_commit(hcd_out *o);
void hcd_out_abort(hcd_out *o);

/* Állapotkép (NV12) két sorral, UTF-8 szöveggel. */
bool hcd_render_status(uint8_t *nv12, const char *line1, const char *line2);

#ifndef _WIN32
/* Linux: a kamera-hely v4l2loopback-eszközének száma (/dev/videoN), -1 = nincs. */
int hcd_vcam_devnr(int slot);
/* Linux: a hely kimenetének lezárása (az eszköz csak lezárva törölhető). hcd.c adja. */
void hcd_slot_release_output(int slot);
#endif

#ifdef __cplusplus
}
#endif
