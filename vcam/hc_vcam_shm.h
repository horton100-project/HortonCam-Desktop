/*
 * Horton Cam Desktop – a virtuális kamera és az app közti osztott memória (C és C++ közös)
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A kamera-DLL (a Windows kamerakezelőjében, LocalService fiókkal) hozza létre a Global\ névteres
 * memóriát, amikor egy alkalmazás használni kezdi a kamerát. Az app ebbe írja a képet (NV12, 1920x1080).
 * Jog: csak a SYSTEM, a LocalService és a helyben bejelentkezett (interaktív) felhasználók.
 *
 * Írás (app), b = 1 - front: frame_seq[b] = 0 (Interlocked) → kép másolása frames[b]-be →
 *   frame_seq[b] = ++seq (Interlocked) → front = b → heartbeat_ms = GetTickCount64().
 * Olvasás (DLL): f = front; s1 = frame_seq[f]; másol; gát; s2 = frame_seq[f];
 *   s1 == s2 != 0 → ép kép; különben (az app közben ugyanebbe kezdett írni) az előző ép képet adja.
 * A memória a DLL-é: ha senki nem használja a kamerát és az app sem tartja nyitva, megszűnik.
 * Az app másodpercenként próbálja megnyitni (OpenFileMappingW), és amíg nyitva tartja, megmarad.
 */
#pragma once

#include <stdint.h>

#define HC_VCAM_MAX_SLOTS 8
#define HC_VCAM_MAGIC 0x4D414348u /* 'HCAM' */
#define HC_VCAM_VERSION 1u
#define HC_VCAM_W 1920
#define HC_VCAM_H 1080
#define HC_VCAM_FRAME_BYTES (HC_VCAM_W * HC_VCAM_H * 3 / 2)
/* Ennyi ideje nem írt az app: „indítsd el az appot” kép. */
#define HC_VCAM_STALE_MS 2500

/* Global\HortonCamVCam0 … Global\HortonCamVCam7 */
#define HC_VCAM_SHM_NAME_FMT L"Global\\HortonCamVCam%u"

/* Kamera-helyenként külön COM-azonosító: {543CDD81-B4C3-4A78-AB3C-AD1B1327C3C0} + hely (0–7). */
#define HC_VCAM_CLSID_FMT L"{543CDD81-B4C3-4A78-AB3C-AD1B1327C3C%u}"

#pragma pack(push, 8)
typedef struct hc_vcam_shm {
	uint32_t magic;
	uint32_t version;
	uint32_t width;
	uint32_t height;
	volatile int64_t seq;           /* az app írja */
	volatile int64_t frame_seq[2];  /* az app írja */
	volatile int32_t front;         /* az app írja: a legutóbbi teljes kép puffere (0/1) */
	volatile int32_t consumer_active; /* a DLL írja: egy alkalmazás épp használja a kamerát */
	volatile int64_t heartbeat_ms;  /* az app írja: GetTickCount64() az utolsó íráskor */
	volatile int64_t consumer_ms;   /* a DLL írja: GetTickCount64() az utolsó képkérésnél */
	uint8_t reserved[192];
	uint8_t frames[2][HC_VCAM_FRAME_BYTES];
} hc_vcam_shm;
#pragma pack(pop)
