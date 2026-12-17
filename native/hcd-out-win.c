/*
 * Horton Cam Desktop – a virtuális kamera kimenete Windowson: osztott memória a kamera-DLL-nek
 * (Global\HortonCamVCam0–7, a protokoll: vcam/hc_vcam_shm.h).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "hcd-port.h"
#include "../vcam/hc_vcam_shm.h"

#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

_Static_assert(HCD_FRAME_BYTES == HC_VCAM_FRAME_BYTES, "a kép mérete egyezzen a kamera-DLL-ével");

struct hcd_out {
	int slot;
	HANDLE map;
	hc_vcam_shm *shm;
	LONG back; /* a begin óta írt puffer */
};

/* A memóriát a kamera-DLL hozza létre, amikor egy app használni kezdi a kamerát. */
hcd_out *hcd_out_open(int slot)
{
	wchar_t name[64];
	swprintf(name, 64, HC_VCAM_SHM_NAME_FMT, (unsigned)slot);
	HANDLE map = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name);
	if (!map)
		return NULL;
	hc_vcam_shm *m = MapViewOfFile(map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(hc_vcam_shm));
	if (!m || m->magic != HC_VCAM_MAGIC || m->version != HC_VCAM_VERSION || m->width != HC_VCAM_W ||
	    m->height != HC_VCAM_H) {
		hc_log(HC_LOG_WARNING, "[%d] a virtuális kamera osztott memóriája nem megfelelő verziójú", slot);
		if (m)
			UnmapViewOfFile(m);
		CloseHandle(map);
		return NULL;
	}
	hcd_out *o = calloc(1, sizeof(*o));
	if (!o) {
		UnmapViewOfFile(m);
		CloseHandle(map);
		return NULL;
	}
	o->slot = slot;
	o->map = map;
	o->shm = m;
	return o;
}

void hcd_out_close(hcd_out *o)
{
	if (!o)
		return;
	InterlockedExchange64(&o->shm->heartbeat_ms, 0); /* azonnal az „indítsd el az appot” kép */
	UnmapViewOfFile(o->shm);
	CloseHandle(o->map);
	free(o);
}

bool hcd_out_consumer(hcd_out *o)
{
	return InterlockedCompareExchange((volatile LONG *)&o->shm->consumer_active, 0, 0) != 0;
}

uint8_t *hcd_out_begin(hcd_out *o)
{
	hc_vcam_shm *m = o->shm;
	o->back = 1 - (InterlockedCompareExchange((volatile LONG *)&m->front, 0, 0) & 1);
	InterlockedExchange64(&m->frame_seq[o->back], 0);
	return m->frames[o->back];
}

bool hcd_out_commit(hcd_out *o)
{
	hc_vcam_shm *m = o->shm;
	LONG64 seq = InterlockedIncrement64(&m->seq);
	InterlockedExchange64(&m->frame_seq[o->back], seq);
	InterlockedExchange((volatile LONG *)&m->front, o->back);
	InterlockedExchange64(&m->heartbeat_ms, (LONG64)GetTickCount64());
	return true;
}

void hcd_out_abort(hcd_out *o)
{
	/* a hátsó puffer üres marad (frame_seq = 0): a DLL az előző ép képet adja */
	(void)o;
}
