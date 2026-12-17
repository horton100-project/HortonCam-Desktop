/*
 * Horton Cam Desktop – a virtuális kamerák felvétele / törlése Linuxon (v4l2loopback vezérlőeszköz:
 * /dev/v4l2loopback; a .deb udev-szabálya a bejelentkezett felhasználónak ad hozzá jogot).
 * A kamerák a gép újraindításáig élnek; az app induláskor név alapján újra megtalálja vagy létrehozza őket.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#define HCD_BUILD
#include "hcd.h"
#include "hcd-port.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/types.h>

/* v4l2loopback.h (GPL-2.0+ WITH Linux-syscall-note), 0.13+ szerkezet; az ioctl-számok a 0.15-ös és a régi alak */
struct hcd_v4l2_loopback_config {
	__s32 output_nr;
	__s32 unused; /* capture_nr */
	char card_label[32];
	__u32 min_width;
	__u32 max_width;
	__u32 min_height;
	__u32 max_height;
	__s32 max_buffers;
	__s32 max_openers;
	__s32 debug;
	__s32 announce_all_caps;
};
#define HCD_CTL_ADD _IOW('~', 1, struct hcd_v4l2_loopback_config)
#define HCD_CTL_REMOVE _IOW('~', 2, __u32)
#define HCD_CTL_ADD_LEGACY 0x4C80
#define HCD_CTL_REMOVE_LEGACY 0x4C81

static int g_devnr[HCD_MAX_SLOTS] = {-1, -1, -1, -1, -1, -1, -1, -1};
static hc_mutex g_mx = HC_MUTEX_INIT;

int hcd_vcam_devnr(int slot)
{
	if (slot < 0 || slot >= HCD_MAX_SLOTS)
		return -1;
	hc_mutex_lock(&g_mx);
	int n = g_devnr[slot];
	hc_mutex_unlock(&g_mx);
	return n;
}

/* A kártya neve legfeljebb 31 bájt (UTF-8 karaktert nem vágunk ketté). */
static void make_label(const char *name, char out[32])
{
	size_t n = strlen(name);
	if (n > 31) {
		n = 31;
		while (n > 0 && ((unsigned char)name[n] & 0xC0) == 0x80)
			n--;
	}
	memcpy(out, name, n);
	out[n] = 0;
}

/* Meglévő loopback-eszköz a megadott névvel (a gép újraindításáig megmaradnak). -1 = nincs. */
static int find_by_label(const char *label)
{
	DIR *d = opendir("/sys/devices/virtual/video4linux");
	if (!d)
		return -1;
	int found = -1;
	struct dirent *e;
	while ((e = readdir(d)) != NULL && found < 0) {
		int nr;
		if (sscanf(e->d_name, "video%d", &nr) != 1)
			continue;
		char path[300], buf[64] = {0};
		snprintf(path, sizeof(path), "/sys/devices/virtual/video4linux/%s/name", e->d_name);
		FILE *f = fopen(path, "r");
		if (!f)
			continue;
		if (fgets(buf, sizeof(buf), f)) {
			buf[strcspn(buf, "\n")] = 0;
			if (strcmp(buf, label) == 0)
				found = nr;
		}
		fclose(f);
	}
	closedir(d);
	return found;
}

/* A vezérlő megnyitása; hibánál -errno (a naplózás nem írhatja felül). */
static int ctl_open(void)
{
	int fd = open("/dev/v4l2loopback", O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		int err = errno;
		hc_log(HC_LOG_ERROR,
		       "A v4l2loopback vezérlő (/dev/v4l2loopback) nem nyitható meg: %s – telepítve van a "
		       "v4l2loopback-dkms, és újraindult a gép a telepítés után?",
		       strerror(err));
		return -err;
	}
	return fd;
}

/* Egy másik hely már ezt az eszközt használja-e (azonos nevű kamerák). */
static bool devnr_taken(int nr, int except_slot)
{
	bool taken = false;
	hc_mutex_lock(&g_mx);
	for (int i = 0; i < HCD_MAX_SLOTS; i++)
		if (i != except_slot && g_devnr[i] == nr)
			taken = true;
	hc_mutex_unlock(&g_mx);
	return taken;
}

int32_t hcd_vcam_add(int slot, const char *name)
{
	if (slot < 0 || slot >= HCD_MAX_SLOTS || !name || !*name)
		return -EINVAL;
	char label[32];
	make_label(name, label);
	int nr = find_by_label(label);
	if (nr >= 0 && devnr_taken(nr, slot))
		nr = -1; /* azonos nevű kamera egy másik telefonhoz: ennek külön eszköz kell */
	if (nr < 0) {
		int fd = ctl_open();
		if (fd < 0)
			return fd;
		struct hcd_v4l2_loopback_config cfg;
		memset(&cfg, 0, sizeof(cfg));
		cfg.output_nr = -1;
		cfg.unused = -1;
		memcpy(cfg.card_label, label, sizeof(label));
		cfg.max_width = HCD_W;
		cfg.max_height = HCD_H;
		cfg.max_buffers = 2;
		cfg.max_openers = 10;
		cfg.announce_all_caps = 0; /* csak akkor látszik kameraként, ha az app ír rá */
		nr = ioctl(fd, HCD_CTL_ADD, &cfg);
		if (nr < 0 && (errno == ENOTTY || errno == EINVAL))
			nr = ioctl(fd, HCD_CTL_ADD_LEGACY, &cfg);
		int err = errno;
		close(fd);
		if (nr < 0) {
			hc_log(HC_LOG_ERROR, "[%d] a virtuális kamera nem hozható létre: %s", slot, strerror(err));
			return -err;
		}
		hc_log(HC_LOG_INFO, "[%d] virtuális kamera létrehozva: /dev/video%d (%s)", slot, nr, label);
	}
	hc_mutex_lock(&g_mx);
	g_devnr[slot] = nr;
	hc_mutex_unlock(&g_mx);
	return 0;
}

int32_t hcd_vcam_remove(int slot, const char *name)
{
	if (slot < 0 || slot >= HCD_MAX_SLOTS || !name)
		return -EINVAL;
	char label[32];
	make_label(name, label);
	/* az eszköz csak lezárva törölhető: előbb a hely kimenetét engedjük el */
	hcd_slot_release_output(slot);
	hc_mutex_lock(&g_mx);
	int mine = g_devnr[slot];
	g_devnr[slot] = -1;
	hc_mutex_unlock(&g_mx);
	int nr = mine >= 0 ? mine : find_by_label(label);
	if (nr < 0 || devnr_taken(nr, slot))
		return 0; /* nincs ilyen eszköz, vagy egy másik telefoné */
	int fd = ctl_open();
	if (fd < 0)
		return fd;
	int r = ioctl(fd, HCD_CTL_REMOVE, nr);
	if (r < 0 && (errno == ENOTTY || errno == EINVAL))
		r = ioctl(fd, HCD_CTL_REMOVE_LEGACY, nr);
	int err = errno;
	close(fd);
	if (r < 0) {
		hc_log(HC_LOG_WARNING, "[%d] a virtuális kamera (/dev/video%d) nem törölhető: %s", slot, nr, strerror(err));
		return -err;
	}
	return 0;
}
