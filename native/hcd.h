/*
 * Horton Cam Desktop – natív réteg (C API, a C# felület P/Invoke-kal hívja)
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Telefononként egy kamera-hely (0–7): a mag (hc_client) kapcsolódik a telefonhoz, dekódol, a kép
 * 1920x1080 NV12-re méretezve/forgatva a virtuális kamera osztott memóriájába kerül. Ha nincs kép
 * a telefontól, állapotkép megy („Várakozás a telefonra…”).
 *
 * Szálak: az esemény-visszahívás a mag szálairól érkezik (a felület dolga a saját szálára tenni).
 * A visszahívásból NEM szabad közvetlenül hcd_* függvényt hívni (holtpont): csak továbbítani.
 * Minden szöveg UTF-8.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(HCD_BUILD)
#define HCD_API __declspec(dllexport)
#elif defined(_WIN32)
#define HCD_API __declspec(dllimport)
#else
#define HCD_API __attribute__((visibility("default")))
#endif

#define HCD_MAX_SLOTS 8
#define HCD_MAX_CAMS 12
#define HCD_PREVIEW_W 640
#define HCD_PREVIEW_H 360

enum hcd_event {
	HCD_EV_LOG = 1,     /* slot = -1, arg = szint (hc_log), text = üzenet */
	HCD_EV_QR_SHOW = 2, /* text = párosító URL – TITKOT tartalmaz: ne tárold, ne naplózd */
	HCD_EV_QR_HIDE = 3, /* arg = épp látszott-e */
	HCD_EV_PAIRED = 4,  /* text = telefon neve, data = 32 bájtos ujjlenyomat */
	HCD_EV_VIEW = 5,    /* data = struct hcd_view (a telefon által jelentett beállítás) */
};

typedef void (*hcd_event_fn)(void *ctx, int slot, int ev, int arg, const char *text, const void *data, int data_len);

struct hcd_cam_settings {
	char fp_hex[65];      /* a párosított telefon ujjlenyomata (64 hex), "" = nincs párosítva */
	char name[64];        /* a telefon neve */
	char manual_addr[64]; /* "" = automatikus felderítés; különben "ip" vagy "ip:port" */
	int32_t width, height, fps, bitrate_mbps;
	char codec[8]; /* "h265" vagy "h264" */
};

struct hcd_view {
	int32_t mode; /* -1 = automatikus, 0/90/180/270 */
	int32_t flip_h;
	int32_t flip_v;
	char camera[16]; /* "" = a telefon döntse el */
	int32_t light;
	int32_t light_level; /* 0 = legerősebb, 1–100 */
};

/* Képbeállítások (telefon-app 0.6+): a telefon tárolja, a gép csak változtatást kér. ev10: EV tizedekben. */
struct hcd_image {
	int32_t ev10;
	int32_t ae_lock;
	int32_t awb_lock;
	int32_t focus_lock;
	int32_t stabilization;
};

/* A telefon épp kiválasztott kamerájának képességei. known = 0: régi telefon-app vagy még nincs adat. */
struct hcd_image_caps {
	int32_t known;
	int32_t ev_min10;
	int32_t ev_max10;
	int32_t ev_step100; /* egy lépés EV századokban (0 = az expozíció nem állítható) */
	int32_t ae_lock;
	int32_t awb_lock;
	int32_t focus_lock;
	int32_t stabilization;
};

struct hcd_cam_info {
	char id[16];
	char label[96];
};

struct hcd_status {
	int32_t running;
	int32_t paired;
	int32_t connected;        /* él a titkosított kapcsolat a telefonnal */
	int32_t streaming;        /* az utolsó 1,5 mp-ben jött kép */
	int32_t consumer;         /* egy app (Teams, Zoom…) épp használja a virtuális kamerát */
	int32_t vcam_connected;   /* az osztott memória nyitva (a kamera-DLL már létrehozta) */
	int32_t in_use_elsewhere; /* a telefont egy másik program/kamera-hely használja */
	int32_t idle;             /* készenlét: egy app sem használja a kamerát, a telefon szünetel */
	float fps;
	char name[64];
	char thermal[128];
	char light_kind[16];
	int32_t light_max;
	int32_t cam_count;
	struct hcd_cam_info cams[HCD_MAX_CAMS];
};

/* Indítás: géphez tartozó azonosító (kulcs + tanúsítvány) a config_dir-ben. 0 = siker. */
HCD_API int hcd_init(const char *config_dir, hcd_event_fn cb, void *ctx);
HCD_API void hcd_shutdown(void);
/* A Desktop gép ujjlenyomata (64 hex + 0). */
HCD_API int hcd_machine_fingerprint(char out[65]);

/* Kamera-hely indítása vagy beállításainak frissítése. pair_request: azonnal párosító QR (új telefon). */
HCD_API int hcd_cam_start(int slot, const struct hcd_cam_settings *st, int pair_request);
HCD_API void hcd_cam_stop(int slot);
HCD_API void hcd_cam_request_pairing(int slot);
HCD_API void hcd_cam_set_view(int slot, const struct hcd_view *v);
/* Előnézet a felületnek (amíg be van kapcsolva, a telefon nem megy készenlétbe). */
HCD_API void hcd_cam_set_preview(int slot, int on);
/* Az előnézet legutóbbi képe (BGRA, HCD_PREVIEW_W x HCD_PREVIEW_H) a bgra-ba, ha újabb, mint last_seq.
 * Visszaad: a kép sorszáma (ugyanaz = nem változott, a puffer érintetlen), 0 = még nincs kép. */
HCD_API int64_t hcd_cam_preview(int slot, uint8_t *bgra, int32_t stride, int64_t last_seq);
/* Álló (vagy nem 16:9) kép: 0 = teljes kép fekete sávokkal (alap), 1 = kitöltés (a széleket levágja). */
HCD_API void hcd_cam_set_fill(int slot, int fill);
HCD_API int hcd_cam_status(int slot, struct hcd_status *out);
/* A telefon által jelentett képbeállítás és képességek. 0 = siker (a kamera-hely fut). */
HCD_API int hcd_cam_image(int slot, struct hcd_image *img, struct hcd_image_caps *caps);
/* Képbeállítás kérése a telefontól (a felhasználó a gépen állította). */
HCD_API void hcd_cam_set_image(int slot, const struct hcd_image *img);

/* A virtuális kamera felvétele / törlése (UTF-8 név). Windows: tartós kamera a felhasználónak (HRESULT);
 * Linux: v4l2loopback-eszköz a gép újraindításáig (0 vagy -errno). Hibánál negatív. */
HCD_API int32_t hcd_vcam_add(int slot, const char *name);
HCD_API int32_t hcd_vcam_remove(int slot, const char *name);
/* A kamera-képeken megjelenő szövegek nyelve: "hu" vagy "en". */
HCD_API void hcd_set_lang(const char *lang);

#ifdef __cplusplus
}
#endif
