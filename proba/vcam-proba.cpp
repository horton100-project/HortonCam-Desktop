// Horton Cam Desktop – virtuális kamera próbaeszköz
// SPDX-License-Identifier: GPL-2.0-or-later
//
//   vcam-proba add <hely 0-7> <név>     tartós kamera felvétele (újraindítás után is megmarad)
//   vcam-proba remove <hely 0-7> <név>  tartós kamera törlése
//   vcam-proba send <hely 0-7>          tesztkép küldése az osztott memórián át (Enter = leállítás)
#define NTDDI_VERSION 0x0A00000B /* NTDDI_WIN10_CO (Windows 11) */
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <mfapi.h>
#include <mfvirtualcamera.h>
#include <wrl/client.h>
#include <conio.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../vcam/hc_vcam_shm.h"

using Microsoft::WRL::ComPtr;

static void fail(const char *what, HRESULT hr)
{
	printf("HIBA: %s (0x%08lX)\n", what, (unsigned long)hr);
}

static bool parse_slot(const wchar_t *s, unsigned *slot)
{
	if (!s || s[0] < L'0' || s[0] >= (wchar_t)(L'0' + HC_VCAM_MAX_SLOTS) || s[1] != 0)
		return false;
	*slot = (unsigned)(s[0] - L'0');
	return true;
}

static int camera(bool add, unsigned slot, const wchar_t *name)
{
	wchar_t clsid[64];
	swprintf_s(clsid, HC_VCAM_CLSID_FMT, slot);
	HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	if (FAILED(hr)) {
		fail("COM indítása", hr);
		return 1;
	}
	hr = MFStartup(MF_VERSION);
	if (FAILED(hr)) {
		fail("Media Foundation indítása", hr);
		return 1;
	}
	/* Ugyanazokkal az adatokkal létrehozva ugyanazt a (tartós) kamerát kapjuk vissza. */
	ComPtr<IMFVirtualCamera> cam;
	hr = MFCreateVirtualCamera(MFVirtualCameraType_SoftwareCameraSource, MFVirtualCameraLifetime_System,
				   MFVirtualCameraAccess_CurrentUser, name, clsid, nullptr, 0, &cam);
	if (FAILED(hr)) {
		fail("MFCreateVirtualCamera", hr);
		return 1;
	}
	if (add) {
		hr = cam->Start(nullptr); /* tartós kamera: a Start felveszi, a folyamat kilépése után is marad */
		if (FAILED(hr)) {
			fail("kamera felvétele (Start)", hr);
			printf("Gyakori ok: a DLL nincs regisztrálva.\n");
			return 1;
		}
		printf("Kamera felveve (hely %u).\n", slot);
	} else {
		hr = cam->Remove();
		if (FAILED(hr)) {
			fail("kamera törlése (Remove)", hr);
			return 1;
		}
		printf("Kamera törölve (hely %u).\n", slot);
	}
	cam.Reset();
	MFShutdown();
	CoUninitialize();
	return 0;
}

/* Tesztkép: színsávok + mozgó fehér négyzet + alul futó csík (BT.709, szűkített tartomány) */
static void pattern(std::vector<BYTE> &f, unsigned long long n)
{
	static const BYTE bars[8][3] = {{235, 128, 128}, {219, 16, 138}, {188, 154, 16}, {173, 42, 26},
					{78, 214, 230},  {63, 102, 240}, {32, 240, 118}, {16, 128, 128}};
	const int W = HC_VCAM_W, H = HC_VCAM_H;
	BYTE *Y = f.data(), *UV = f.data() + (size_t)W * H;
	for (int y = 0; y < H; y++) {
		for (int x = 0; x < W; x++)
			Y[(size_t)y * W + x] = bars[x * 8 / W][0];
	}
	for (int y = 0; y < H / 2; y++) {
		for (int x = 0; x < W / 2; x++) {
			UV[(size_t)y * W + 2 * x] = bars[(2 * x) * 8 / W][1];
			UV[(size_t)y * W + 2 * x + 1] = bars[(2 * x) * 8 / W][2];
		}
	}
	/* mozgó négyzet: 200x200, átlósan pattog */
	int sx = (int)((n * 9) % (2 * (W - 200)));
	int sy = (int)((n * 6) % (2 * (H - 200)));
	if (sx > W - 200)
		sx = 2 * (W - 200) - sx;
	if (sy > H - 200)
		sy = 2 * (H - 200) - sy;
	sx &= ~1;
	sy &= ~1;
	for (int y = sy; y < sy + 200; y++)
		memset(Y + (size_t)y * W + sx, 235, 200);
	for (int y = sy / 2; y < (sy + 200) / 2; y++)
		for (int x = sx; x < sx + 200; x++)
			UV[(size_t)y * W + x] = 128;
	/* alul: fél másodpercenként váltó csík (látszik, hogy friss-e a kép) */
	BYTE v = ((n / 15) & 1) ? 235 : 16;
	for (int y = H - 40; y < H; y++)
		memset(Y + (size_t)y * W, v, W);
	for (int y = (H - 40) / 2; y < H / 2; y++)
		memset(UV + (size_t)y * W, 128, W); /* szürkeárnyalatos (fehér/fekete) csík */
}

static int send(unsigned slot)
{
	wchar_t name[64];
	swprintf_s(name, HC_VCAM_SHM_NAME_FMT, slot);
	std::vector<BYTE> frame(HC_VCAM_FRAME_BYTES);
	HANDLE map = nullptr;
	hc_vcam_shm *m = nullptr;
	unsigned long long n = 0;
	ULONGLONG lastTry = 0, lastStatus = 0;
	int lastState = -1;
	printf("Tesztkép küldése a(z) %u. helyre. Nyisd meg a kamerát egy appban. Enter = leállítás.\n", slot);
	timeBeginPeriod(1);
	ULONGLONG next = GetTickCount64();
	for (;;) {
		if (_kbhit() && _getch() == '\r')
			break;
		ULONGLONG now = GetTickCount64();
		if (!m && now - lastTry >= 1000) {
			lastTry = now;
			map = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name);
			if (map) {
				m = static_cast<hc_vcam_shm *>(
					MapViewOfFile(map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(hc_vcam_shm)));
				if (!m || m->magic != HC_VCAM_MAGIC || m->version != HC_VCAM_VERSION ||
				    m->width != HC_VCAM_W || m->height != HC_VCAM_H) {
					printf("HIBA: az osztott memória nem megfelelő verziójú.\n");
					if (m)
						UnmapViewOfFile(m);
					CloseHandle(map);
					m = nullptr;
					map = nullptr;
				} else {
					printf("Kapcsolódva a kamerához.\n");
				}
			}
		}
		if (m) {
			pattern(frame, n);
			LONG b = 1 - (InterlockedCompareExchange((volatile LONG *)&m->front, 0, 0) & 1);
			InterlockedExchange64(&m->frame_seq[b], 0);
			memcpy(m->frames[b], frame.data(), HC_VCAM_FRAME_BYTES);
			LONG64 seq = InterlockedIncrement64(&m->seq);
			InterlockedExchange64(&m->frame_seq[b], seq);
			InterlockedExchange((volatile LONG *)&m->front, b);
			InterlockedExchange64(&m->heartbeat_ms, (LONG64)GetTickCount64());
			int state = m->consumer_active ? 1 : 0;
			if (state != lastState || now - lastStatus > 5000) {
				printf(state ? "Egy app épp használja a kamerát.\n" : "Most egy app sem használja a kamerát.\n");
				lastState = state;
				lastStatus = now;
			}
		}
		n++;
		next += 33; /* ~30 FPS */
		now = GetTickCount64();
		if (next > now)
			Sleep((DWORD)(next - now));
		else
			next = now;
	}
	timeEndPeriod(1);
	if (m) {
		InterlockedExchange64(&m->heartbeat_ms, 0); /* azonnal a „indítsd el az appot” kép */
		UnmapViewOfFile(m);
	}
	if (map)
		CloseHandle(map);
	printf("Leállítva.\n");
	return 0;
}

int wmain(int argc, wchar_t **argv)
{
	SetConsoleOutputCP(CP_UTF8);
	unsigned slot = 0;
	if (argc >= 4 && wcscmp(argv[1], L"add") == 0 && parse_slot(argv[2], &slot))
		return camera(true, slot, argv[3]);
	if (argc >= 4 && wcscmp(argv[1], L"remove") == 0 && parse_slot(argv[2], &slot))
		return camera(false, slot, argv[3]);
	if (argc >= 3 && wcscmp(argv[1], L"send") == 0 && parse_slot(argv[2], &slot))
		return send(slot);
	printf("Használat:\n  vcam-proba add <0-7> <név>\n  vcam-proba remove <0-7> <név>\n  vcam-proba send <0-7>\n");
	return 2;
}
