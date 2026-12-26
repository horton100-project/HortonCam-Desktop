/*
 * Horton Cam Desktop – natív réteg: telefon → méretezés/forgatás → virtuális kamera
 * (Windows: osztott memória a kamera-DLL-nek, Linux: v4l2loopback – lásd hcd-out-*.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#define HCD_BUILD
#include "hcd.h"
#include "hcd-port.h"

#include "hc-client.h"
#include "hc-identity.h"
#include "hc-mdns.h"
#include "hc-net.h"
#include "hc-platform.h"
#include "hc-threading.h"
#include "hc-util.h"

#include <psa/crypto.h>
#include <libswscale/swscale.h>
#include <libavutil/pixfmt.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HCD_APP_NAME "horton-cam-desktop " HCD_VERSION
#define VIDEO_FRESH_MS 1500 /* ennyi ideig kép nélkül: állapotkép */
#define MIN_WRITE_MS 30     /* a kamera 30 FPS-sel olvas: ennél sűrűbben fölösleges írni */
#define PREVIEW_MS 66       /* előnézet ~15 FPS */
#define IDLE_DELAY_MS 10000 /* ennyi ideje nem használja app a kamerát: a telefon szüneteljen */

/* A C# felület ugyanezt a szerkezetet látja (app/Native.cs): méretváltozás = mindkét oldalt igazítani. */
_Static_assert(sizeof(struct hcd_cam_settings) == 220, "hcd_cam_settings ABI");
_Static_assert(sizeof(struct hcd_view) == 36, "hcd_view ABI");
_Static_assert(sizeof(struct hcd_status) == 1596, "hcd_status ABI");

struct slot {
	int index;
	bool running;
	hc_client *client;
	char name[64];

	/* kimenet + képátalakítás: a lock védi */
	hc_mutex lock;
	hcd_out *out;
	uint64_t last_open_try;
	uint64_t last_write_ms;
	struct SwsContext *sws;
	int sws_key[7];
	uint8_t *scaled;
	size_t scaled_cap;
	char status_key[448]; /* az utoljára kirajzolt állapotkép szövege */
	uint8_t *status_frame;

	volatile long fill;    /* 0 = teljes kép sávokkal, 1 = kitöltés (vágás) */
	volatile long preview; /* a felület előnézetet kér (a telefon ilyenkor sem szünetel) */
	uint8_t *canvas;       /* kép összeállítása, ha a kamerát épp senki nem használja (csak előnézet) */
	struct SwsContext *prev_sws;
	uint8_t *prev_buf; /* BGRA, HCD_PREVIEW_W x HCD_PREVIEW_H */
	int64_t prev_seq;
	uint64_t last_prev_ms;
	bool idle;          /* készenlétet kértünk a telefontól */
	uint64_t consumer_off_since;
	uint64_t resume_ms;

	volatile int64_t last_video_ms;
	volatile int64_t frames_in;
	int64_t fps_frames;
	uint64_t fps_t;
	volatile long fps_x100;
};

static struct {
	bool inited;
	hcd_event_fn cb;
	void *ctx;
	struct hc_identity id;
	hc_mutex table; /* a kamera-helyek indítása/leállítása */
	struct slot slots[HCD_MAX_SLOTS];
	hc_thread pump;
	volatile long pump_stop;
	volatile long lang_en; /* a kamera-képek szövegei angolul */
} g = {.table = HC_MUTEX_INIT};

static void emit(int slot, int ev, int arg, const char *text, const void *data, int len)
{
	hcd_event_fn cb = g.cb;
	if (cb)
		cb(g.ctx, slot, ev, arg, text, data, len);
}

static void core_log(int level, const char *msg)
{
	emit(-1, HCD_EV_LOG, level, msg, NULL, 0);
}

/* ------------------------------------------------------------------ kimenet (virtuális kamera) */

static void out_close_locked(struct slot *s)
{
	hcd_out_close(s->out);
	s->out = NULL;
}

/* Windowson a memóriát a kamera-DLL hozza létre, amikor egy app használni kezdi a kamerát; Linuxon az eszköz a
 * hcd_vcam_add után van meg. Addig másodpercenként próbálkozunk. */
static void out_try_open_locked(struct slot *s)
{
	if (s->out)
		return;
	uint64_t now = hcd_now_ms();
	if (now - s->last_open_try < 1000)
		return;
	s->last_open_try = now;
	s->out = hcd_out_open(s->index);
}

static bool consumer_active(struct slot *s)
{
	return s->out && hcd_out_consumer(s->out);
}

/* Kép a kamerára; ha a kimenet elromlott (pl. az eszközt törölték), lezárjuk, később újranyitjuk. */
static void out_commit_locked(struct slot *s, uint64_t now)
{
	if (hcd_out_commit(s->out))
		s->last_write_ms = now;
	else
		out_close_locked(s);
}

/* ------------------------------------------------------------------ képátalakítás */

#define W HCD_W
#define H HCD_H

/* Fekete keret a dw×dh-s kép körül (ox, oy páros). */
static void fill_borders(uint8_t *f, int ox, int oy, int dw, int dh)
{
	uint8_t *Y = f, *UV = f + (size_t)W * H;
	for (int y = 0; y < H; y++) {
		uint8_t *row = Y + (size_t)y * W;
		if (y < oy || y >= oy + dh) {
			memset(row, 16, W);
		} else {
			memset(row, 16, (size_t)ox);
			memset(row + ox + dw, 16, (size_t)(W - ox - dw));
		}
	}
	for (int y = 0; y < H / 2; y++) {
		uint8_t *row = UV + (size_t)y * W;
		if (y < oy / 2 || y >= (oy + dh) / 2) {
			memset(row, 128, W);
		} else {
			memset(row, 128, (size_t)ox);
			memset(row + ox + dw, 128, (size_t)(W - ox - dw));
		}
	}
}

/*
 * Forgatás (óramutató szerint) majd tükrözés – ugyanaz, mint az OBS-pluginban.
 * bpp = 1 (Y) vagy 2 (UV-pár). A kimenet ow×oh: rot 90/270-nél sh×sw.
 */
static void rotate_plane(const uint8_t *src, int sstride, int sw, int sh, uint8_t *dst, int dstride, int rot,
			 bool fh, bool fv, int bpp)
{
	int ow = (rot % 180) ? sh : sw, oh = (rot % 180) ? sw : sh;
	for (int oy = 0; oy < oh; oy++) {
		ptrdiff_t addr[2];
		for (int k = 0; k < 2; k++) {
			int x = fh ? ow - 1 - k : k, y = fv ? oh - 1 - oy : oy;
			int sx, sy;
			switch (rot) {
			case 90:
				sx = y;
				sy = sh - 1 - x;
				break;
			case 180:
				sx = sw - 1 - x;
				sy = sh - 1 - y;
				break;
			case 270:
				sx = sw - 1 - y;
				sy = x;
				break;
			default:
				sx = x;
				sy = y;
				break;
			}
			addr[k] = (ptrdiff_t)sy * sstride + (ptrdiff_t)sx * bpp;
		}
		ptrdiff_t step = addr[1] - addr[0];
		const uint8_t *p = src + addr[0];
		uint8_t *d = dst + (size_t)oy * dstride;
		if (bpp == 1) {
			for (int ox = 0; ox < ow; ox++, p += step)
				d[ox] = *p;
		} else {
			for (int ox = 0; ox < ow; ox++, p += step) {
				d[2 * ox] = p[0];
				d[2 * ox + 1] = p[1];
			}
		}
	}
}

static bool ensure_sws(struct slot *s, const struct hc_frame *f, int cw, int ch, int tw, int th)
{
	int key[7] = {cw, ch, (int)f->format, f->full_range, f->bt601, tw, th};
	if (s->sws && memcmp(key, s->sws_key, sizeof(key)) == 0)
		return true;
	sws_freeContext(s->sws);
	enum AVPixelFormat sf = f->format == HC_PIX_NV12 ? AV_PIX_FMT_NV12 : AV_PIX_FMT_YUV420P;
	s->sws = sws_getContext(cw, ch, sf, tw, th, AV_PIX_FMT_NV12, SWS_BICUBIC, NULL, NULL,
				NULL);
	if (!s->sws)
		return false;
	sws_setColorspaceDetails(s->sws, sws_getCoefficients(f->bt601 ? SWS_CS_ITU601 : SWS_CS_ITU709),
				 f->full_range ? 1 : 0, sws_getCoefficients(SWS_CS_ITU709), 0, 0, 1 << 16, 1 << 16);
	memcpy(s->sws_key, key, sizeof(key));
	return true;
}

/* Előnézet a kész (1080p NV12) képből: kicsinyítés BGRA-ra. A lock alatt hívandó. */
static void make_preview(struct slot *s, const uint8_t *nv12, uint64_t now)
{
	if (!s->prev_buf) {
		s->prev_buf = malloc((size_t)HCD_PREVIEW_W * HCD_PREVIEW_H * 4);
		if (!s->prev_buf)
			return;
	}
	if (!s->prev_sws) {
		s->prev_sws = sws_getContext(W, H, AV_PIX_FMT_NV12, HCD_PREVIEW_W, HCD_PREVIEW_H, AV_PIX_FMT_BGRA,
					     SWS_BILINEAR, NULL, NULL, NULL);
		if (!s->prev_sws)
			return;
		sws_setColorspaceDetails(s->prev_sws, sws_getCoefficients(SWS_CS_ITU709), 0,
					 sws_getCoefficients(SWS_CS_ITU709), 1, 0, 1 << 16, 1 << 16);
	}
	const uint8_t *src[4] = {nv12, nv12 + (size_t)W * H, NULL, NULL};
	int ss[4] = {W, W, 0, 0};
	uint8_t *d[4] = {s->prev_buf, NULL, NULL, NULL};
	int ds[4] = {HCD_PREVIEW_W * 4, 0, 0, 0};
	sws_scale(s->prev_sws, src, ss, 0, H, d, ds);
	s->prev_seq++;
	s->last_prev_ms = now;
}

/* Hova kerüljön a kép: a kamerára (ha egy app használja) és/vagy az előnézetbe. A lock alatt hívandó. */
static uint8_t *target_begin(struct slot *s, uint64_t now, bool *to_cam, bool *to_prev)
{
	*to_cam = consumer_active(s) && now - s->last_write_ms >= MIN_WRITE_MS;
	*to_prev = hc_atomic_load(&s->preview) && now - s->last_prev_ms >= PREVIEW_MS;
	if (*to_cam)
		return hcd_out_begin(s->out);
	if (!*to_prev)
		return NULL;
	if (!s->canvas)
		s->canvas = malloc(HCD_FRAME_BYTES);
	if (!s->canvas)
		*to_prev = false;
	return s->canvas;
}

static void on_frame(void *ctx, const struct hc_frame *f)
{
	struct slot *s = ctx;
	uint64_t now = hcd_now_ms();
	hcd_a64_store(&s->last_video_ms, (int64_t)now);
	hcd_a64_inc(&s->frames_in);
	if (f->width < 2 || f->height < 2)
		return;

	hc_mutex_lock(&s->lock);
	bool to_cam = (consumer_active(s) && now - s->last_write_ms >= MIN_WRITE_MS) ||
		      (hc_atomic_load(&s->preview) && now - s->last_prev_ms >= PREVIEW_MS);
	if (!to_cam)
		goto out; /* senki nem kéri a képet */

	long rot;
	bool fh, fv;
	hc_client_render_view(s->client, &rot, &fh, &fv);
	rot = ((rot % 360) + 360) % 360;
	if (rot % 90)
		rot = 0;
	uint32_t rw = (rot % 180) ? f->height : f->width, rh = (rot % 180) ? f->width : f->height;
	int cx = 0, cy = 0, cw = (int)f->width, ch = (int)f->height; /* a felhasznált forrásterület */
	int dw, dh; /* a kép mérete a kimeneten (középre) */
	if (hc_atomic_load(&s->fill)) {
		/* kitöltés: a forrásból a kimenet arányának megfelelő középső részt vágjuk ki */
		dw = W;
		dh = H;
		if ((uint64_t)rw * H > (uint64_t)rh * W) { /* a forrás szélesebb (elforgatva nézve) */
			uint32_t keep = (uint32_t)((uint64_t)rh * W / H);
			if (rot % 180)
				ch = (int)keep;
			else
				cw = (int)keep;
		} else {
			uint32_t keep = (uint32_t)((uint64_t)rw * H / W);
			if (rot % 180)
				cw = (int)keep;
			else
				ch = (int)keep;
		}
		cw &= ~1;
		ch &= ~1;
		cx = (((int)f->width - cw) / 2) & ~1;
		cy = (((int)f->height - ch) / 2) & ~1;
	} else if ((uint64_t)rw * H >= (uint64_t)rh * W) {
		dw = W;
		dh = (int)((uint64_t)rh * W / rw);
	} else {
		dh = H;
		dw = (int)((uint64_t)rw * H / rh);
	}
	dw &= ~1;
	dh &= ~1;
	if (dw < 2 || dh < 2 || cw < 2 || ch < 2)
		goto out;
	int tw = (rot % 180) ? dh : dw, th = (rot % 180) ? dw : dh; /* méretezés a forgatás előtt */
	int ox = ((W - dw) / 2) & ~1, oy = ((H - dh) / 2) & ~1;
	if (!ensure_sws(s, f, cw, ch, tw, th))
		goto out;

	const uint8_t *src[4] = {f->data[0] + (size_t)cy * f->linesize[0] + cx, NULL, NULL, NULL};
	if (f->format == HC_PIX_NV12) {
		src[1] = f->data[1] + (size_t)(cy / 2) * f->linesize[1] + cx;
	} else {
		src[1] = f->data[1] + (size_t)(cy / 2) * f->linesize[1] + cx / 2;
		src[2] = f->data[2] + (size_t)(cy / 2) * f->linesize[2] + cx / 2;
	}
	int sstride[4] = {(int)f->linesize[0], (int)f->linesize[1], (int)f->linesize[2], 0};
	bool to_prev;
	uint8_t *dst = target_begin(s, now, &to_cam, &to_prev);
	if (!dst)
		goto out;
	if (rot == 0 && !fh && !fv) {
		uint8_t *d[4] = {dst + (size_t)oy * W + ox, dst + (size_t)W * H + (size_t)(oy / 2) * W + ox, NULL, NULL};
		int ds[4] = {W, W, 0, 0};
		sws_scale(s->sws, src, sstride, 0, ch, d, ds);
	} else {
		size_t need = (size_t)tw * th * 3 / 2;
		if (s->scaled_cap < need) {
			uint8_t *n = realloc(s->scaled, need);
			if (!n) {
				if (to_cam)
					hcd_out_abort(s->out); /* a kamera az előző képet tartja */
				goto out;
			}
			s->scaled = n;
			s->scaled_cap = need;
		}
		uint8_t *d[4] = {s->scaled, s->scaled + (size_t)tw * th, NULL, NULL};
		int ds[4] = {tw, tw, 0, 0};
		sws_scale(s->sws, src, sstride, 0, ch, d, ds);
		rotate_plane(d[0], tw, tw, th, dst + (size_t)oy * W + ox, W, (int)rot, fh, fv, 1);
		rotate_plane(d[1], tw, tw / 2, th / 2, dst + (size_t)W * H + (size_t)(oy / 2) * W + ox, W, (int)rot, fh,
			     fv, 2);
	}
	fill_borders(dst, ox, oy, dw, dh);
	if (to_prev)
		make_preview(s, dst, now);
	if (to_cam)
		out_commit_locked(s, now);
out:
	hc_mutex_unlock(&s->lock);
}

/* ------------------------------------------------------------------ mag-visszahívások */

static void on_qr_show(void *ctx, const char *url)
{
	struct slot *s = ctx;
	emit(s->index, HCD_EV_QR_SHOW, 0, url, NULL, 0);
}

static void on_qr_hide(void *ctx, bool was_showing)
{
	struct slot *s = ctx;
	emit(s->index, HCD_EV_QR_HIDE, was_showing ? 1 : 0, NULL, NULL, 0);
}

static void on_clear(void *ctx)
{
	struct slot *s = ctx;
	hcd_a64_store(&s->last_video_ms, 0); /* állapotkép (pl. hővédelmi szünet) */
}

static void on_paired(void *ctx, const uint8_t fp[32], const char *name)
{
	struct slot *s = ctx;
	emit(s->index, HCD_EV_PAIRED, 0, name, fp, 32);
}

static void on_view(void *ctx, const struct hc_view *v)
{
	struct slot *s = ctx;
	struct hcd_view out;
	memset(&out, 0, sizeof(out));
	out.mode = v->mode;
	out.flip_h = v->flip_h;
	out.flip_v = v->flip_v;
	snprintf(out.camera, sizeof(out.camera), "%s", v->camera);
	out.light = v->light;
	out.light_level = v->light_level;
	emit(s->index, HCD_EV_VIEW, 0, NULL, &out, (int)sizeof(out));
}

/* A kamera-képeken és a hőállapotban megjelenő szövegek (magyar / angol, hcd_set_lang). */
static const char *tr(const char *hu, const char *en)
{
	return hc_atomic_load(&g.lang_en) ? en : hu;
}

static const char *on_text(void *ctx, const char *key)
{
	(void)ctx;
	static const struct {
		const char *k, *hu, *en;
	} t[] = {
		{"HortonCam.ThermalState", "Hőállapot:", "Thermal state:"},
		{"HortonCam.Thermal0", "teljes minőség", "full quality"},
		{"HortonCam.Thermal1", "melegszik – 24 FPS", "warming up – 24 FPS"},
		{"HortonCam.Thermal2", "forró – 1080p", "hot – 1080p"},
		{"HortonCam.Thermal3", "túlmelegedett – közvetítés szünetel, hűl", "overheated – paused, cooling down"},
	};
	for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++)
		if (strcmp(t[i].k, key) == 0)
			return tr(t[i].hu, t[i].en);
	return NULL;
}

/* ------------------------------------------------------------------ állapotkép és FPS (háttérszál) */

static void pump_slot(struct slot *s)
{
	struct hc_client_info info;
	hc_client_get_info(s->client, &info);
	uint64_t now = hcd_now_ms();

	/* FPS másodpercenként */
	if (now - s->fps_t >= 1000) {
		int64_t n = hcd_a64_load(&s->frames_in);
		if (s->fps_t)
			hc_atomic_set(&s->fps_x100, (long)((n - s->fps_frames) * 100000 / (int64_t)(now - s->fps_t)));
		s->fps_frames = n;
		s->fps_t = now;
	}

	hc_mutex_lock(&s->lock);
	out_try_open_locked(s);
	bool cam_used = consumer_active(s);

	/* Készenlét: ha egy app sem használja a kamerát, a telefon szüneteljen (azonnal folytat, ha kell). */
	bool consumer = cam_used || hc_atomic_load(&s->preview);
	if (consumer) {
		s->consumer_off_since = 0;
		if (s->idle) {
			s->idle = false;
			s->resume_ms = now;
			hc_client_set_idle(s->client, false);
		}
	} else {
		if (!s->consumer_off_since)
			s->consumer_off_since = now;
		if (!s->idle && now - s->consumer_off_since >= IDLE_DELAY_MS) {
			s->idle = true;
			hc_client_set_idle(s->client, true);
		}
	}

	int64_t lv = hcd_a64_load(&s->last_video_ms);
	bool video = lv && (int64_t)now - lv < VIDEO_FRESH_MS;
	bool want_cam = cam_used && now - s->last_write_ms >= 500;
	bool want_prev = hc_atomic_load(&s->preview) && now - s->last_prev_ms >= 500;
	if (!video && (want_cam || want_prev)) {
		char line1[160], line2[256];
		snprintf(line1, sizeof(line1), "Horton Cam – %s", info.paired && info.name[0] ? info.name : s->name);
		if (!info.paired)
			snprintf(line2, sizeof(line2), "%s",
				 tr("Nincs párosítva – párosítsd a Horton Cam Desktop appban",
				    "Not paired – pair it in the Horton Cam Desktop app"));
		else if (info.in_use_elsewhere || info.phone_busy)
			snprintf(line2, sizeof(line2), "%s",
				 tr("A telefont most egy másik program használja (pl. OBS)",
				    "The phone is used by another program (e.g. OBS)"));
		else if (info.thermal_text[0])
			snprintf(line2, sizeof(line2), "%s", info.thermal_text);
		else if (!info.connected)
			snprintf(line2, sizeof(line2), "%s",
				 tr("Nincs kapcsolat – nyisd meg a telefonon a Horton Cam appot",
				    "Not connected – open the Horton Cam app on the phone"));
		else if (s->resume_ms && now - s->resume_ms < 8000)
			snprintf(line2, sizeof(line2), "%s", tr("A telefon kamerája indul…", "The phone camera is starting…"));
		else
			snprintf(line2, sizeof(line2), "%s",
				 tr("Várakozás a telefonra… Nyisd meg rajta a Horton Cam appot",
				    "Waiting for the phone… Open the Horton Cam app on it"));
		char key[sizeof(s->status_key)];
		snprintf(key, sizeof(key), "%s\n%s", line1, line2);
		if (!s->status_frame || strcmp(key, s->status_key) != 0) {
			if (!s->status_frame)
				s->status_frame = malloc(HCD_FRAME_BYTES);
			if (s->status_frame && hcd_render_status(s->status_frame, line1, line2))
				snprintf(s->status_key, sizeof(s->status_key), "%s", key);
			else
				s->status_key[0] = 0;
		}
		if (s->status_frame && s->status_key[0]) {
			if (want_cam) {
				memcpy(hcd_out_begin(s->out), s->status_frame, HCD_FRAME_BYTES);
				out_commit_locked(s, now);
			}
			if (want_prev)
				make_preview(s, s->status_frame, now);
		}
	}
	hc_mutex_unlock(&s->lock);
}

static void *pump_main(void *arg)
{
	(void)arg;
	hc_thread_set_name("hcd-pump");
	while (!hc_atomic_load(&g.pump_stop)) {
		hc_mutex_lock(&g.table);
		for (int i = 0; i < HCD_MAX_SLOTS; i++)
			if (g.slots[i].running)
				pump_slot(&g.slots[i]);
		hc_mutex_unlock(&g.table);
		for (int w = 0; w < 250 && !hc_atomic_load(&g.pump_stop); w += 50)
			hc_sleep_ms(50);
	}
	return NULL;
}

/* ------------------------------------------------------------------ API */

void hcd_set_lang(const char *lang)
{
	hc_atomic_set(&g.lang_en, lang && strncmp(lang, "hu", 2) != 0 ? 1 : 0);
}

int hcd_init(const char *config_dir, hcd_event_fn cb, void *ctx)
{
	if (g.inited)
		return 0;
	if (!config_dir || !*config_dir)
		return -1;
	g.cb = cb;
	g.ctx = ctx;
	hc_set_log(core_log);
	hc_threading_init();
	if (!hc_net_init()) {
		hc_log(HC_LOG_ERROR, "A hálózat indítása sikertelen");
		hc_threading_free();
		return -2;
	}
	if (!hc_mkdirs(config_dir) || !hc_identity_init(&g.id, config_dir, "Horton Cam Desktop")) {
		hc_log(HC_LOG_ERROR, "A gép azonosítója nem hozható létre");
		hc_net_shutdown();
		hc_threading_free();
		return -3;
	}
	for (int i = 0; i < HCD_MAX_SLOTS; i++) {
		memset(&g.slots[i], 0, sizeof(g.slots[i]));
		g.slots[i].index = i;
		hc_mutex_init(&g.slots[i].lock);
	}
	hc_mdns_start();
	hc_atomic_set(&g.pump_stop, 0);
	if (!hc_thread_create(&g.pump, pump_main, NULL)) {
		hc_mdns_stop();
		hc_identity_free(&g.id);
		hc_net_shutdown();
		hc_threading_free();
		return -4;
	}
	g.inited = true;
	hc_log(HC_LOG_INFO, "Horton Cam Desktop natív réteg elindult (%s)", HCD_VERSION);
	return 0;
}

static void slot_release_locked(struct slot *s)
{
	out_close_locked(s);
	sws_freeContext(s->sws);
	s->sws = NULL;
	free(s->scaled);
	s->scaled = NULL;
	s->scaled_cap = 0;
	free(s->status_frame);
	s->status_frame = NULL;
	s->status_key[0] = 0;
	free(s->canvas);
	s->canvas = NULL;
	sws_freeContext(s->prev_sws);
	s->prev_sws = NULL;
	free(s->prev_buf);
	s->prev_buf = NULL;
	s->prev_seq = 0;
	s->last_prev_ms = 0;
}

static void slot_stop_locked(struct slot *s)
{
	if (!s->running)
		return;
	s->running = false;
	hc_client_destroy(s->client); /* megvárja a szálat: utána nem jön visszahívás */
	s->client = NULL;
	hc_mutex_lock(&s->lock);
	slot_release_locked(s);
	hc_atomic_set(&s->preview, 0);
	hc_mutex_unlock(&s->lock);
}

#ifndef _WIN32
/* Linux: az eszköz csak lezárva törölhető (hcd_vcam_remove hívja); a pump később újranyitja, ha kell. */
void hcd_slot_release_output(int slot)
{
	if (!g.inited || slot < 0 || slot >= HCD_MAX_SLOTS)
		return;
	struct slot *s = &g.slots[slot];
	hc_mutex_lock(&s->lock);
	out_close_locked(s);
	s->last_open_try = hcd_now_ms(); /* egy másodpercig ne nyissa újra (közben törlődik / újra létrejön) */
	hc_mutex_unlock(&s->lock);
}
#endif

void hcd_shutdown(void)
{
	if (!g.inited)
		return;
	hc_atomic_set(&g.pump_stop, 1);
	hc_thread_join(&g.pump);
	hc_mutex_lock(&g.table);
	for (int i = 0; i < HCD_MAX_SLOTS; i++)
		slot_stop_locked(&g.slots[i]);
	hc_mutex_unlock(&g.table);
	hc_mdns_stop();
	hc_identity_free(&g.id);
	mbedtls_psa_crypto_free();
	hc_threading_free();
	hc_net_shutdown();
	hc_set_log(NULL);
	g.inited = false;
	g.cb = NULL;
}

int hcd_machine_fingerprint(char out[65])
{
	if (!g.inited || !g.id.loaded)
		return -1;
	hc_to_hex(g.id.fingerprint, 32, out);
	return 0;
}

static bool valid_slot(int slot)
{
	return slot >= 0 && slot < HCD_MAX_SLOTS;
}

static void to_client_settings(const struct hcd_cam_settings *in, struct hc_client_settings *st)
{
	memset(st, 0, sizeof(*st));
	char fp[65];
	snprintf(fp, sizeof(fp), "%.*s", 64, in->fp_hex);
	st->paired = hc_from_hex(fp, st->fp, 32);
	if (st->paired) {
		hc_to_hex(st->fp, 8, st->id_hex);
		snprintf(st->name, sizeof(st->name), "%.*s", (int)sizeof(in->name) - 1, in->name);
	}
	char manual[64];
	snprintf(manual, sizeof(manual), "%.*s", (int)sizeof(in->manual_addr) - 1, in->manual_addr);
	st->manual_valid = manual[0] && hc_parse_address(manual, st->manual_ip, sizeof(st->manual_ip), &st->manual_port);
	int w = in->width, h = in->height;
	if (w < 320 || h < 240 || w > 7680 || h > 4320)
		w = h = 0;
	st->width = w;
	st->height = h;
	st->fps = (in->fps >= 1 && in->fps <= 60) ? in->fps : 30;
	st->bitrate_mbps = (in->bitrate_mbps >= 1 && in->bitrate_mbps <= 100) ? in->bitrate_mbps : 10;
	snprintf(st->codec, sizeof(st->codec), "%s", strncmp(in->codec, "h264", 4) == 0 ? "h264" : "h265");
}

int hcd_cam_start(int slot, const struct hcd_cam_settings *in, int pair_request)
{
	if (!g.inited || !valid_slot(slot) || !in)
		return -1;
	struct hc_client_settings st;
	to_client_settings(in, &st);
	hc_mutex_lock(&g.table);
	struct slot *s = &g.slots[slot];
	snprintf(s->name, sizeof(s->name), "%.*s", (int)sizeof(in->name) - 1, in->name);
	if (!s->running) {
		struct hc_client_callbacks cb = {
			.ctx = s,
			.frame = on_frame,
			.qr_show = on_qr_show,
			.qr_hide = on_qr_hide,
			.clear = on_clear,
			.paired = on_paired,
			.view_from_phone = on_view,
			.text = on_text,
		};
		s->client = hc_client_create(&g.id, HCD_APP_NAME, &cb, pair_request != 0);
		if (!s->client) {
			hc_mutex_unlock(&g.table);
			return -2;
		}
		hcd_a64_store(&s->last_video_ms, 0);
		s->fps_t = 0;
		hc_atomic_set(&s->fps_x100, 0);
		/* Indulás készenlétben (a CONFIG már ezt kéri); ha egy app használja a kamerát, azonnal folytat. */
		s->idle = true;
		s->consumer_off_since = 0;
		s->resume_ms = 0;
		hc_client_set_idle(s->client, true);
		s->running = true;
	} else if (pair_request) {
		hc_client_request_pairing(s->client);
	}
	hc_client_update(s->client, &st);
	hc_mutex_unlock(&g.table);
	return 0;
}

void hcd_cam_stop(int slot)
{
	if (!g.inited || !valid_slot(slot))
		return;
	hc_mutex_lock(&g.table);
	slot_stop_locked(&g.slots[slot]);
	hc_mutex_unlock(&g.table);
}

void hcd_cam_request_pairing(int slot)
{
	if (!g.inited || !valid_slot(slot))
		return;
	hc_mutex_lock(&g.table);
	if (g.slots[slot].running)
		hc_client_request_pairing(g.slots[slot].client);
	hc_mutex_unlock(&g.table);
}

void hcd_cam_set_preview(int slot, int on)
{
	if (!g.inited || !valid_slot(slot))
		return;
	hc_atomic_set(&g.slots[slot].preview, on ? 1 : 0);
}

int64_t hcd_cam_preview(int slot, uint8_t *bgra, int32_t stride, int64_t last_seq)
{
	if (!g.inited || !valid_slot(slot) || !bgra || stride < HCD_PREVIEW_W * 4)
		return 0;
	int64_t seq = 0;
	hc_mutex_lock(&g.table);
	struct slot *s = &g.slots[slot];
	hc_mutex_lock(&s->lock);
	if (s->running && s->prev_buf && s->prev_seq > 0) {
		seq = s->prev_seq;
		if (seq != last_seq)
			for (int y = 0; y < HCD_PREVIEW_H; y++)
				memcpy(bgra + (size_t)y * stride, s->prev_buf + (size_t)y * HCD_PREVIEW_W * 4,
				       (size_t)HCD_PREVIEW_W * 4);
	}
	hc_mutex_unlock(&s->lock);
	hc_mutex_unlock(&g.table);
	return seq;
}

void hcd_cam_set_fill(int slot, int fill)
{
	if (!g.inited || !valid_slot(slot))
		return;
	hc_atomic_set(&g.slots[slot].fill, fill ? 1 : 0);
}

void hcd_cam_set_view(int slot, const struct hcd_view *v)
{
	if (!g.inited || !valid_slot(slot) || !v)
		return;
	struct hc_view hv;
	memset(&hv, 0, sizeof(hv));
	hv.mode = hc_view_mode_valid(v->mode) ? v->mode : HC_VIEW_AUTO;
	hv.flip_h = v->flip_h != 0;
	hv.flip_v = v->flip_v != 0;
	char cam[16];
	snprintf(cam, sizeof(cam), "%.*s", (int)sizeof(v->camera) - 1, v->camera);
	if (hc_cam_id_valid(cam))
		snprintf(hv.camera, sizeof(hv.camera), "%s", cam);
	hv.light = v->light != 0;
	hv.light_level = (v->light_level >= 1 && v->light_level <= 100) ? v->light_level : 0;
	hc_mutex_lock(&g.table);
	if (g.slots[slot].running)
		hc_client_set_view(g.slots[slot].client, &hv);
	hc_mutex_unlock(&g.table);
}

int hcd_cam_image(int slot, struct hcd_image *img, struct hcd_image_caps *caps)
{
	if (img)
		memset(img, 0, sizeof(*img));
	if (caps)
		memset(caps, 0, sizeof(*caps));
	if (!g.inited || !valid_slot(slot))
		return -1;
	struct hc_image im;
	struct hc_image_caps cp;
	int rc = -1;
	hc_mutex_lock(&g.table);
	if (g.slots[slot].running) {
		hc_client_get_image(g.slots[slot].client, &im, &cp);
		rc = 0;
	}
	hc_mutex_unlock(&g.table);
	if (rc != 0)
		return rc;
	if (img) {
		img->ev10 = im.ev10;
		img->ae_lock = im.ae_lock;
		img->awb_lock = im.awb_lock;
		img->focus_lock = im.focus_lock;
		img->stabilization = im.stabilization;
	}
	if (caps) {
		caps->known = cp.known;
		caps->ev_min10 = cp.ev_min10;
		caps->ev_max10 = cp.ev_max10;
		caps->ev_step100 = cp.ev_step100;
		caps->ae_lock = cp.ae_lock;
		caps->awb_lock = cp.awb_lock;
		caps->focus_lock = cp.focus_lock;
		caps->stabilization = cp.stabilization;
	}
	return 0;
}

void hcd_cam_set_image(int slot, const struct hcd_image *img)
{
	if (!g.inited || !valid_slot(slot) || !img)
		return;
	struct hc_image im;
	memset(&im, 0, sizeof(im));
	im.ev10 = img->ev10 < -40 ? -40 : (img->ev10 > 40 ? 40 : img->ev10);
	im.ae_lock = img->ae_lock != 0;
	im.awb_lock = img->awb_lock != 0;
	im.focus_lock = img->focus_lock != 0;
	im.stabilization = img->stabilization != 0;
	hc_mutex_lock(&g.table);
	if (g.slots[slot].running)
		hc_client_set_image(g.slots[slot].client, &im);
	hc_mutex_unlock(&g.table);
}

int hcd_cam_status(int slot, struct hcd_status *out)
{
	if (!out)
		return -1;
	memset(out, 0, sizeof(*out));
	if (!g.inited || !valid_slot(slot))
		return -1;
	hc_mutex_lock(&g.table);
	struct slot *s = &g.slots[slot];
	if (s->running) {
		struct hc_client_info info;
		hc_client_get_info(s->client, &info);
		out->running = 1;
		out->paired = info.paired;
		out->connected = info.connected;
		out->in_use_elsewhere = info.in_use_elsewhere || info.phone_busy;
		snprintf(out->name, sizeof(out->name), "%s", info.name);
		snprintf(out->thermal, sizeof(out->thermal), "%s", info.thermal_text);
		snprintf(out->light_kind, sizeof(out->light_kind), "%s", info.light_kind);
		out->light_max = info.light_max;
		int n = info.cam_count < HCD_MAX_CAMS ? info.cam_count : HCD_MAX_CAMS;
		out->cam_count = n;
		for (int i = 0; i < n; i++) {
			snprintf(out->cams[i].id, sizeof(out->cams[i].id), "%s", info.cams[i].id);
			snprintf(out->cams[i].label, sizeof(out->cams[i].label), "%s", info.cams[i].label);
		}
		int64_t lv = hcd_a64_load(&s->last_video_ms);
		out->streaming = lv && (int64_t)hcd_now_ms() - lv < VIDEO_FRESH_MS;
		out->fps = out->streaming ? (float)hc_atomic_load(&s->fps_x100) / 100.0f : 0.0f;
		hc_mutex_lock(&s->lock);
		out->vcam_connected = s->out != NULL;
		out->idle = s->idle;
		out->consumer = consumer_active(s);
		hc_mutex_unlock(&s->lock);
	}
	hc_mutex_unlock(&g.table);
	return 0;
}
