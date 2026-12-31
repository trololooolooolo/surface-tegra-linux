// SPDX-License-Identifier: MIT
// planedump OUTDIR: dump every active DRM plane (geometry + raw pixel data) so a screenshot can
// include the Xv overlay, which X itself cannot read back. Run as root (GETFB2 handles need it).
// Build: gcc -O2 -o planedump planedump.c $(pkg-config --cflags --libs libdrm)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

static uint64_t prop(int fd, uint32_t id, const char *name)
{
	drmModeObjectProperties *p = drmModeObjectGetProperties(fd, id, DRM_MODE_OBJECT_PLANE);
	uint64_t v = 0;
	for (uint32_t i = 0; p && i < p->count_props; i++) {
		drmModePropertyRes *r = drmModeGetProperty(fd, p->props[i]);
		if (r && !strcmp(r->name, name)) v = p->prop_values[i];
		drmModeFreeProperty(r);
	}
	drmModeFreeObjectProperties(p);
	return v;
}

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : ".";
	int fd = -1;
	for (int n = 0; n < 4 && fd < 0; n++) {	/* the first card that has planes (card0 can be the 3D-only node) */
		char dev[32]; snprintf(dev, sizeof dev, "/dev/dri/card%d", n);
		fd = open(dev, O_RDWR);
		if (fd < 0) continue;
		drmModeRes *r = drmModeGetResources(fd);
		if (!r || !r->count_crtcs) { close(fd); fd = -1; }
		drmModeFreeResources(r);
	}
	if (fd < 0) { fprintf(stderr, "no KMS card found\n"); return 1; }
	drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
	drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1);	// exposes the CRTC_ and SRC_ properties
	drmModePlaneRes *res = drmModeGetPlaneResources(fd);
	for (uint32_t i = 0; res && i < res->count_planes; i++) {
		drmModePlane *pl = drmModeGetPlane(fd, res->planes[i]);
		if (!pl || !pl->fb_id) continue;
		drmModeFB2 *fb = drmModeGetFB2(fd, pl->fb_id);
		if (!fb) { perror("getfb2"); continue; }
		printf("plane %u fb %u fmt %.4s %ux%u crtc %d,%d %llux%llu src %llu,%llu %llux%llu zpos %llu",
		       pl->plane_id, fb->fb_id, (char *)&fb->pixel_format, fb->width, fb->height,
		       (int)prop(fd, pl->plane_id, "CRTC_X"), (int)prop(fd, pl->plane_id, "CRTC_Y"),
		       (unsigned long long)prop(fd, pl->plane_id, "CRTC_W"), (unsigned long long)prop(fd, pl->plane_id, "CRTC_H"),
		       (unsigned long long)prop(fd, pl->plane_id, "SRC_X") >> 16, (unsigned long long)prop(fd, pl->plane_id, "SRC_Y") >> 16,
		       (unsigned long long)prop(fd, pl->plane_id, "SRC_W") >> 16, (unsigned long long)prop(fd, pl->plane_id, "SRC_H") >> 16,
		       (unsigned long long)prop(fd, pl->plane_id, "zpos"));
		for (int k = 0; k < 4 && fb->handles[k]; k++) {
			struct drm_mode_map_dumb m = { .handle = fb->handles[k] };
			uint32_t rows = k ? (fb->height + 1) / 2 : fb->height;
			size_t len = (size_t)fb->pitches[k] * rows;
			char name[256];
			printf(" | p%d pitch %u off %u", k, fb->pitches[k], fb->offsets[k]);
			if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m)) { perror(" map_dumb"); continue; }
			void *p = mmap(NULL, fb->offsets[k] + len, PROT_READ, MAP_SHARED, fd, m.offset);
			if (p == MAP_FAILED) { perror(" mmap"); continue; }
			snprintf(name, sizeof name, "%s/plane%u.p%d", dir, pl->plane_id, k);
			FILE *f = fopen(name, "wb");
			if (f) { fwrite((char *)p + fb->offsets[k], 1, len, f); fclose(f); }
			munmap(p, fb->offsets[k] + len);
		}
		printf("\n");
	}
	return 0;
}
