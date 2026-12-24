/* longpress.c (wersja 2) - prawy klik przez przytrzymanie palca na ekranie dotykowym.
 *
 * Przechwytuje (EVIOCGRAB) prawdziwy ekran dotykowy i przekazuje zdarzenia dalej przez
 * klon uinput "longpress touchscreen". Poczatek dotyku jednym palcem jest wstrzymywany:
 *  - palec puszczony / ruszony / drugi palec przed uplywem DELAY_MS -> zdarzenia ida dalej
 *    bez zmian (zwykle stukniecie, przeciaganie, gesty),
 *  - palec trzymany w miejscu DELAY_MS -> dotyk NIE jest przekazywany wcale, a osobne
 *    urzadzenie "longpress right click" (wskaznik bezwzgledny) ustawia kursor w tym miejscu
 *    i wysyla sam prawy klik. Dzieki temu puszczenie palca nie zamyka menu.
 * Budowa: gcc -O2 -o longpress longpress.c $(pkg-config --cflags --libs libevdev)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <poll.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <libevdev/libevdev.h>
#include <libevdev/libevdev-uinput.h>

#define DELAY_MS 800
#define MAXEV 8192
#define MAXSLOT 16

static long now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

static struct libevdev *open_touch(void)
{
	DIR *d = opendir("/dev/input");
	struct dirent *e;
	char p[300];
	if (!d) return NULL;
	while ((e = readdir(d))) {
		struct libevdev *dev;
		int fd;
		if (strncmp(e->d_name, "event", 5)) continue;
		snprintf(p, sizeof p, "/dev/input/%s", e->d_name);
		fd = open(p, O_RDONLY | O_NONBLOCK);
		if (fd < 0) continue;
		if (libevdev_new_from_fd(fd, &dev) == 0) {
			if (libevdev_has_event_code(dev, EV_ABS, ABS_MT_POSITION_X) &&
			    libevdev_has_property(dev, INPUT_PROP_DIRECT) &&
			    strncmp(libevdev_get_name(dev), "longpress", 9)) {
				fprintf(stderr, "longpress: %s (%s)\n", p, libevdev_get_name(dev));
				closedir(d);
				return dev;
			}
			libevdev_free(dev);
		}
		close(fd);
	}
	closedir(d);
	return NULL;
}

static struct libevdev_uinput *clone;
static int out_slot = -1;

static void wr(unsigned type, unsigned code, int val)
{
	if (type == EV_ABS && code == ABS_MT_SLOT) {
		if (val == out_slot) return;
		out_slot = val;
	}
	libevdev_uinput_write_event(clone, type, code, val);
}

static struct input_event buf[MAXEV];
static int nbuf;

static void flush(void)
{
	int i;
	for (i = 0; i < nbuf; i++) wr(buf[i].type, buf[i].code, buf[i].value);
	nbuf = 0;
}

int main(void)
{
	struct libevdev *dev = open_touch(), *pd;
	struct libevdev_uinput *ptr;
	struct input_absinfo ax, ay;
	struct input_event fr[512];
	int nfr = 0, slot = 0, fslot = 0, fingers = 0, ids[MAXSLOT], sx[MAXSLOT] = {0}, sy[MAXSLOT] = {0};
	int state = 0;          /* 0 przekazuj, 1 wstrzymany poczatek dotyku, 2 polykaj do puszczenia */
	int hs = 0, x0 = 0, y0 = 0, thr, i, fd;
	long t0 = 0;

	if (!dev) { fprintf(stderr, "longpress: brak ekranu dotykowego\n"); return 1; }
	fd = libevdev_get_fd(dev);
	for (i = 0; i < MAXSLOT; i++) ids[i] = -1;
	ax = *libevdev_get_abs_info(dev, ABS_MT_POSITION_X);
	ay = *libevdev_get_abs_info(dev, ABS_MT_POSITION_Y);
	thr = (ax.maximum - ax.minimum) / 60;
	slot = libevdev_get_current_slot(dev); if (slot < 0) slot = 0;

	/* wskaznik bezwzgledny do prawego kliku */
	pd = libevdev_new();
	libevdev_set_name(pd, "longpress right click");
	libevdev_set_id_bustype(pd, BUS_VIRTUAL); libevdev_set_id_vendor(pd, 1); libevdev_set_id_product(pd, 2);
	libevdev_enable_event_code(pd, EV_KEY, BTN_LEFT, NULL);
	libevdev_enable_event_code(pd, EV_KEY, BTN_RIGHT, NULL);
	ax.value = ay.value = 0; ax.fuzz = ay.fuzz = 0; ax.flat = ay.flat = 0;
	libevdev_enable_event_code(pd, EV_ABS, ABS_X, &ax);
	libevdev_enable_event_code(pd, EV_ABS, ABS_Y, &ay);
	if (libevdev_uinput_create_from_device(pd, LIBEVDEV_UINPUT_OPEN_MANAGED, &ptr)) { perror("uinput ptr"); return 1; }

	/* klon ekranu dotykowego */
	libevdev_set_name(dev, "longpress touchscreen");
	if (libevdev_uinput_create_from_device(dev, LIBEVDEV_UINPUT_OPEN_MANAGED, &clone)) { perror("uinput clone"); return 1; }
	sleep(1);
	if (ioctl(fd, EVIOCGRAB, 1) < 0) { perror("EVIOCGRAB"); return 1; }

	for (;;) {
		struct pollfd pf = { fd, POLLIN, 0 };
		struct input_event ev;
		int to = -1, r, rc, flag = LIBEVDEV_READ_FLAG_NORMAL;

		if (state == 1) { to = DELAY_MS - (now_ms() - t0); if (to < 0) to = 0; }
		r = poll(&pf, 1, to);
		if (r < 0) { if (errno == EINTR) continue; break; }
		if (r == 0) {
			if (state == 1) {               /* dlugie przytrzymanie: prawy klik zamiast dotyku */
				nbuf = 0;
				libevdev_uinput_write_event(ptr, EV_ABS, ABS_X, x0 > ax.minimum ? x0 - 1 : x0 + 1);
				libevdev_uinput_write_event(ptr, EV_ABS, ABS_Y, y0);
				libevdev_uinput_write_event(ptr, EV_SYN, SYN_REPORT, 0);
				libevdev_uinput_write_event(ptr, EV_ABS, ABS_X, x0);
				libevdev_uinput_write_event(ptr, EV_SYN, SYN_REPORT, 0);
				usleep(30000);
				libevdev_uinput_write_event(ptr, EV_KEY, BTN_RIGHT, 1);
				libevdev_uinput_write_event(ptr, EV_SYN, SYN_REPORT, 0);
				usleep(30000);
				libevdev_uinput_write_event(ptr, EV_KEY, BTN_RIGHT, 0);
				libevdev_uinput_write_event(ptr, EV_SYN, SYN_REPORT, 0);
				state = 2;
			}
			continue;
		}
		if (pf.revents & (POLLHUP | POLLERR)) break;
		for (;;) {
			rc = libevdev_next_event(dev, flag, &ev);
			if (rc == LIBEVDEV_READ_STATUS_SYNC) flag = LIBEVDEV_READ_FLAG_SYNC;
			else if (rc == -EAGAIN) { if (flag == LIBEVDEV_READ_FLAG_SYNC) { flag = LIBEVDEV_READ_FLAG_NORMAL; continue; } break; }
			else if (rc < 0) return 1;
			if (ev.type == EV_SYN && ev.code == SYN_DROPPED) continue;

			if (nfr == 0) fslot = slot;
			if (nfr < 510) fr[nfr++] = ev;
			if (ev.type == EV_ABS) {
				if (ev.code == ABS_MT_SLOT) slot = ev.value & (MAXSLOT - 1);
				else if (ev.code == ABS_MT_TRACKING_ID) {
					if (ev.value >= 0 && ids[slot] < 0) fingers++;
					else if (ev.value < 0 && ids[slot] >= 0) fingers--;
					ids[slot] = ev.value;
				} else if (ev.code == ABS_MT_POSITION_X) sx[slot] = ev.value;
				else if (ev.code == ABS_MT_POSITION_Y) sy[slot] = ev.value;
			}
			if (!(ev.type == EV_SYN && ev.code == SYN_REPORT)) continue;

			/* pelna ramka */
			if (state == 0 && fingers == 1 && nbuf == 0) {
				int started = 0;
				for (i = 0; i < nfr; i++)
					if (fr[i].type == EV_ABS && fr[i].code == ABS_MT_TRACKING_ID && fr[i].value >= 0) started = 1;
				if (started) {
					for (hs = 0; hs < MAXSLOT && ids[hs] < 0; hs++) ;
					if (hs == MAXSLOT) hs = slot;
					x0 = sx[hs]; y0 = sy[hs]; t0 = now_ms(); state = 1;
				}
			}
			if (state == 0) {
				wr(EV_ABS, ABS_MT_SLOT, fslot);
				for (i = 0; i < nfr; i++) wr(fr[i].type, fr[i].code, fr[i].value);
			} else if (state == 1) {
				if (nbuf + nfr + 1 < MAXEV) {
					buf[nbuf].type = EV_ABS; buf[nbuf].code = ABS_MT_SLOT; buf[nbuf].value = fslot; nbuf++;
					memcpy(buf + nbuf, fr, nfr * sizeof fr[0]); nbuf += nfr;
				}
				if (fingers != 1 || abs(sx[hs] - x0) > thr || abs(sy[hs] - y0) > thr || nbuf > MAXEV - 600) {
					flush(); state = 0;
				}
			} else {                        /* state 2: polykaj az wszystkie palce puszcza */
				if (fingers <= 0) { fingers = 0; state = 0; }
			}
			nfr = 0;
		}
	}
	return 1;
}
