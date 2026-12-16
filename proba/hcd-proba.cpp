// Horton Cam Desktop – a natív réteg próbája (konzolos)
// SPDX-License-Identifier: GPL-2.0-or-later
//
//   hcd-proba pair <hely>    új telefon párosítása (QR a konzolban), kamera felvétele, majd kép
//   hcd-proba run <hely>     a párosított telefon képe a kamerára (Enter = kilépés)
//   hcd-proba unpair <hely>  kamera törlése, párosítás elfelejtése
#include <windows.h>
#include <shlobj.h>
#include <conio.h>

#include "hcd.h"
#include "qrcodegen.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>

static std::mutex g_print;
static std::atomic<bool> g_paired{false};
static std::mutex g_pairMx;
static std::string g_pairFp, g_pairName;
static std::atomic<bool> g_verbose{false};

static std::string utf8(const std::wstring &w)
{
	int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
	std::string s(n > 0 ? n - 1 : 0, '\0');
	if (n > 1)
		WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
	return s;
}

static std::wstring wide(const std::string &s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
	std::wstring w(n > 0 ? n - 1 : 0, L'\0');
	if (n > 1)
		MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
	return w;
}

static std::wstring config_dir()
{
	PWSTR p = nullptr;
	std::wstring d;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p)))
		d = std::wstring(p) + L"\\Horton Cam Desktop";
	CoTaskMemFree(p);
	return d;
}

static std::wstring pair_file(int slot)
{
	return config_dir() + L"\\proba-telefon-" + std::to_wstring(slot) + L".txt";
}

/* QR-kód a konzolban: világos modul = █ (fehér a fekete konzolon), félblokkokkal (2 sor / karaktersor). */
static void print_qr(const char *url)
{
	using qrcodegen::QrCode;
	QrCode qr = QrCode::encodeText(url, QrCode::Ecc::MEDIUM);
	const int n = qr.getSize(), q = 2;
	auto light = [&](int x, int y) { return x < 0 || y < 0 || x >= n || y >= n || !qr.getModule(x, y); };
	std::string out = "\n";
	for (int y = -q; y < n + q; y += 2) {
		out += "    ";
		for (int x = -q; x < n + q; x++) {
			bool t = light(x, y), b = light(x, y + 1);
			out += t && b ? "\xE2\x96\x88" : t ? "\xE2\x96\x80" : b ? "\xE2\x96\x84" : " ";
		}
		out += "\n";
	}
	std::lock_guard<std::mutex> g(g_print);
	fputs(out.c_str(), stdout);
	puts("Olvasd be a telefonon a Horton Cam appban (Párosítás), majd hagyd jóvá.\n");
}

static void on_event(void *, int slot, int ev, int arg, const char *text, const void *data, int len)
{
	switch (ev) {
	case HCD_EV_LOG:
		if (arg <= 300 || g_verbose) { /* hiba, figyelmeztetés, info */
			std::lock_guard<std::mutex> g(g_print);
			printf("  [napló] %s\n", text ? text : "");
		}
		break;
	case HCD_EV_QR_SHOW:
		if (text)
			print_qr(text);
		break;
	case HCD_EV_QR_HIDE:
		break;
	case HCD_EV_PAIRED:
		if (data && len == 32) {
			char hex[65];
			for (int i = 0; i < 32; i++)
				sprintf_s(hex + 2 * i, 3, "%02x", static_cast<const unsigned char *>(data)[i]);
			std::lock_guard<std::mutex> g(g_pairMx);
			g_pairFp = hex;
			g_pairName = text ? text : "";
			g_paired = true;
		}
		break;
	default:
		break;
	}
	(void)slot;
}

static void base_settings(hcd_cam_settings &st)
{
	memset(&st, 0, sizeof(st));
	st.width = 1920;
	st.height = 1080;
	st.fps = 30;
	st.bitrate_mbps = 10;
	strcpy_s(st.codec, "h265");
}

static std::wstring cam_name(const std::string &phone)
{
	return L"Horton Cam - " + wide(phone);
}

static void status_loop(int slot)
{
	puts("Fut. Enter = kilépés, K = kitöltés be/ki (álló kép).");
	ULONGLONG last = 0;
	bool fill = false;
	for (;;) {
		if (_kbhit()) {
			int ch = _getch();
			if (ch == '\r')
				return;
			if (ch == 'k' || ch == 'K') {
				fill = !fill;
				hcd_cam_set_fill(slot, fill ? 1 : 0);
				std::lock_guard<std::mutex> g(g_print);
				printf("  Kitöltés: %s\n", fill ? "BE (vágás)" : "KI (sávos)");
			}
		}
		if (g_paired.exchange(false)) {
			std::string fp, name;
			{
				std::lock_guard<std::mutex> g(g_pairMx);
				fp = g_pairFp;
				name = g_pairName;
			}
			std::ofstream f(pair_file(slot), std::ios::binary | std::ios::trunc);
			f << fp << "\n" << name << "\n";
			f.close();
			hcd_cam_settings st;
			base_settings(st);
			strncpy_s(st.fp_hex, fp.c_str(), _TRUNCATE);
			strncpy_s(st.name, name.c_str(), _TRUNCATE);
			hcd_cam_start(slot, &st, 0);
			int32_t hr = hcd_vcam_add(slot, cam_name(name).c_str());
			std::lock_guard<std::mutex> g(g_print);
			printf("\nPÁROSÍTVA: %s\n", name.c_str());
			if (hr < 0)
				printf("HIBA: a kamera felvétele nem sikerült (0x%08lX)\n", (unsigned long)hr);
			else
				printf("A kamera neve: %s\n", utf8(cam_name(name)).c_str());
		}
		ULONGLONG now = GetTickCount64();
		if (now - last >= 2000) {
			last = now;
			hcd_status s;
			hcd_cam_status(slot, &s);
			std::lock_guard<std::mutex> g(g_print);
			char kep[48];
			if (s.paired && !s.connected)
				strcpy_s(kep, "nincs kapcsolat a telefonnal");
			else if (!s.streaming && s.idle)
				strcpy_s(kep, "készenlét (a telefon szünetel)");
			else if (!s.streaming)
				strcpy_s(kep, "nincs");
			else if (s.fps < 0.1f)
				strcpy_s(kep, "jön (FPS mérése…)");
			else
				sprintf_s(kep, "jön %.1f FPS", s.fps);
			printf("  állapot: %s | kép: %s | kamera: %s%s%s%s\n", s.paired ? s.name : "nincs párosítva", kep,
			       !s.vcam_connected ? "még nem nyitotta meg app" : s.consumer ? "egy app használja" : "szabad",
			       s.in_use_elsewhere ? " | a telefont más program használja" : "",
			       s.thermal[0] ? " | " : "", s.thermal);
		}
		Sleep(50);
	}
}

int wmain(int argc, wchar_t **argv)
{
	SetConsoleOutputCP(CP_UTF8);
	if (argc < 3 || argv[2][0] < L'0' || argv[2][0] > L'7' || argv[2][1]) {
		puts("Használat: hcd-proba pair|run|unpair <0-7> [-v]");
		return 2;
	}
	int slot = argv[2][0] - L'0';
	if (argc >= 4 && wcscmp(argv[3], L"-v") == 0)
		g_verbose = true;
	std::wstring cmd = argv[1];
	std::string dir = utf8(config_dir());
	if (dir.empty()) {
		puts("HIBA: a beállítások mappája nem található");
		return 1;
	}

	std::string fp, name;
	{
		std::ifstream f(pair_file(slot), std::ios::binary);
		std::getline(f, fp);
		std::getline(f, name);
	}

	if (cmd == L"unpair") {
		if (!name.empty()) {
			int32_t hr = hcd_vcam_remove(slot, cam_name(name).c_str());
			printf(hr < 0 ? "A kamera törlése nem sikerült (0x%08lX)\n" : "Kamera törölve.\n", (unsigned long)hr);
		}
		DeleteFileW(pair_file(slot).c_str());
		puts("A párosítás törölve (a telefonon is töröld a gépet a listából).");
		return 0;
	}
	if (cmd != L"pair" && cmd != L"run") {
		puts("Ismeretlen parancs.");
		return 2;
	}
	if (cmd == L"run" && fp.size() != 64) {
		puts("Ez a hely nincs párosítva: előbb hcd-proba pair <hely>");
		return 1;
	}

	int rc = hcd_init(dir.c_str(), on_event, nullptr);
	if (rc != 0) {
		printf("HIBA: hcd_init = %d\n", rc);
		return 1;
	}
	char mfp[65] = {};
	hcd_machine_fingerprint(mfp);
	printf("A gép ujjlenyomata: %.16s…\n", mfp);

	hcd_cam_settings st;
	base_settings(st);
	if (cmd == L"run") {
		strncpy_s(st.fp_hex, fp.c_str(), _TRUNCATE);
		strncpy_s(st.name, name.c_str(), _TRUNCATE);
		/* biztos, ami biztos: a kamera legyen fent (ha már fent van, nem változik) */
		hcd_vcam_add(slot, cam_name(name).c_str());
	}
	hcd_cam_start(slot, &st, cmd == L"pair");
	status_loop(slot);
	hcd_cam_stop(slot);
	hcd_shutdown();
	puts("Leállítva.");
	return 0;
}
