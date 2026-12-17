/*
 * Horton Cam Desktop – a virtuális kamera kimenete Linuxon: v4l2loopback eszköz (/dev/videoN).
 * A kép YUV420 (I420) formátumban megy ki (a böngészők és a videóhívó appok ezt biztosan ismerik).
 * Hogy egy app használja-e a kamerát, a v4l2loopback „client usage” eseménye mondja meg (0.12.6+);
 * ha a modul ezt nem ismeri, úgy vesszük, hogy mindig használják (akkor nincs készenlét).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "hcd-port.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/videodev2.h>

/* v4l2loopback.h (GPL-2.0+ WITH Linux-syscall-note): a „client usage” esemény */
#define HCD_MAX_SLOTS_INTERNAL 8
#define HCD_V4L2LOOPBACK_EVENT_CLIENT_USAGE (V4L2_EVENT_PRIVATE_START + 0x08E00000 + 1)

struct hcd_out {
	int slot;
	int fd;
	bool events;   /* a modul küldi a „client usage” eseményt */
	bool consumer; /* utolsó ismert állapot */
	uint8_t *nv12;
	uint8_t *i420;
};

static bool write_all(int fd, const uint8_t *p, size_t n)
{
	while (n) {
		ssize_t w = write(fd, p, n);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			return false;
		}
		p += w;
		n -= (size_t)w;
	}
	return true;
}

static void black(uint8_t *nv12)
{
	memset(nv12, 16, (size_t)HCD_W * HCD_H);
	memset(nv12 + (size_t)HCD_W * HCD_H, 128, (size_t)HCD_W * HCD_H / 2);
}

hcd_out *hcd_out_open(int slot)
{
	int nr = hcd_vcam_devnr(slot);
	if (nr < 0)
		return NULL;
	char path[32];
	snprintf(path, sizeof(path), "/dev/video%d", nr);
	static int last_err[HCD_MAX_SLOTS_INTERNAL];
	int fd = open(path, O_WRONLY | O_CLOEXEC);
	if (fd < 0) {
		/* másodpercenként újrapróbáljuk: a napló csak a hiba változásakor szól */
		if (slot >= 0 && slot < HCD_MAX_SLOTS_INTERNAL && last_err[slot] != errno) {
			last_err[slot] = errno;
			hc_log(HC_LOG_WARNING, "[%d] %s nem nyitható meg: %s", slot, path, strerror(errno));
		}
		return NULL;
	}
	if (slot >= 0 && slot < HCD_MAX_SLOTS_INTERNAL)
		last_err[slot] = 0;
	struct v4l2_format f;
	memset(&f, 0, sizeof(f));
	f.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
	f.fmt.pix.width = HCD_W;
	f.fmt.pix.height = HCD_H;
	f.fmt.pix.pixelformat = V4L2_PIX_FMT_YUV420;
	f.fmt.pix.field = V4L2_FIELD_NONE;
	f.fmt.pix.bytesperline = HCD_W;
	f.fmt.pix.sizeimage = HCD_FRAME_BYTES;
	f.fmt.pix.colorspace = V4L2_COLORSPACE_REC709;
	if (ioctl(fd, VIDIOC_S_FMT, &f) < 0 || f.fmt.pix.width != HCD_W || f.fmt.pix.height != HCD_H ||
	    f.fmt.pix.pixelformat != V4L2_PIX_FMT_YUV420) {
		hc_log(HC_LOG_WARNING, "[%d] %s: a képformátum nem állítható be (%s)", slot, path, strerror(errno));
		close(fd);
		return NULL;
	}
	hcd_out *o = calloc(1, sizeof(*o));
	uint8_t *nv12 = malloc(HCD_FRAME_BYTES), *i420 = malloc(HCD_FRAME_BYTES);
	if (!o || !nv12 || !i420) {
		free(o);
		free(nv12);
		free(i420);
		close(fd);
		return NULL;
	}
	o->slot = slot;
	o->fd = fd;
	o->nv12 = nv12;
	o->i420 = i420;

	struct v4l2_event_subscription sub;
	memset(&sub, 0, sizeof(sub));
	sub.type = HCD_V4L2LOOPBACK_EVENT_CLIENT_USAGE;
	sub.flags = V4L2_EVENT_SUB_FL_SEND_INITIAL;
	o->events = ioctl(fd, VIDIOC_SUBSCRIBE_EVENT, &sub) == 0;
	o->consumer = !o->events;
	if (!o->events)
		hc_log(HC_LOG_INFO, "[%d] a v4l2loopback modul nem jelzi a használatot – készenlét nélkül", slot);

	/* Az első kép: amíg nem írtunk, a (kizárólagos képességű) eszköz nem látszik kameraként az appoknak. */
	black(o->nv12);
	hcd_out_begin(o);
	if (!hcd_out_commit(o)) {
		hcd_out_close(o);
		return NULL;
	}
	hc_log(HC_LOG_INFO, "[%d] a virtuális kamera elérhető (%s)", slot, path);
	return o;
}

void hcd_out_close(hcd_out *o)
{
	if (!o)
		return;
	close(o->fd);
	free(o->nv12);
	free(o->i420);
	free(o);
}

bool hcd_out_consumer(hcd_out *o)
{
	if (!o->events)
		return true;
	struct pollfd p = {.fd = o->fd, .events = POLLPRI};
	while (poll(&p, 1, 0) > 0 && (p.revents & POLLPRI)) {
		struct v4l2_event ev;
		memset(&ev, 0, sizeof(ev));
		if (ioctl(o->fd, VIDIOC_DQEVENT, &ev) < 0)
			break;
		if (ev.type == HCD_V4L2LOOPBACK_EVENT_CLIENT_USAGE) {
			uint32_t count;
			memcpy(&count, ev.u.data, sizeof(count));
			o->consumer = count != 0;
		}
		p.revents = 0;
	}
	return o->consumer;
}

uint8_t *hcd_out_begin(hcd_out *o)
{
	return o->nv12;
}

/* NV12 → I420 (a Y sík ugyanaz, az UV-párokat két síkra bontjuk), majd ki a kamerára. */
bool hcd_out_commit(hcd_out *o)
{
	const size_t ysz = (size_t)HCD_W * HCD_H, csz = ysz / 4;
	memcpy(o->i420, o->nv12, ysz);
	const uint8_t *uv = o->nv12 + ysz;
	uint8_t *u = o->i420 + ysz, *v = u + csz;
	for (size_t i = 0; i < csz; i++) {
		u[i] = uv[2 * i];
		v[i] = uv[2 * i + 1];
	}
	if (!write_all(o->fd, o->i420, HCD_FRAME_BYTES)) {
		hc_log(HC_LOG_WARNING, "[%d] írás a virtuális kamerára sikertelen: %s", o->slot, strerror(errno));
		return false;
	}
	return true;
}

void hcd_out_abort(hcd_out *o)
{
	(void)o;
}
