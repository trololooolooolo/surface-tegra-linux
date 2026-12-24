// s2present.so - LD_PRELOAD for the WebKitGTK (GTK 3, X11) window process on the Surface 2.
//
// What WebKit does with every frame of an accelerated page: gbm_bo_map() the GPU buffer the page
// process rendered, wrap the mapping in a cairo image surface, cairo_paint() it (mirrored in Y) to
// the window.  cairo then copies all of it (6 MB at 1600x950) into a MIT-SHM segment and the X
// server copies it again into GPU memory before it can blit.
//
// What this does instead: the buffer is handed to the X server once, as a pixmap (DRI3
// PixmapFromBuffer, which our xf86-video-opentegra implements), and WebKit gets a cairo *xlib*
// surface of that pixmap in place of the image surface.  The same cairo_paint() then becomes one
// GPU composite in the server, and no pixel passes through the CPU.
//
// Hooks: gbm_bo_map (remember which buffer a mapping belongs to), cairo_image_surface_create_for_data
// (swap the surface), gbm_bo_destroy (free the pixmap).  Anything unexpected -> the original
// behaviour.  S2PRESENT=0 disables, S2PRESENT_DEBUG=1 logs to stderr.
//
// gcc -O2 -shared -fPIC -o s2present.so s2present.c -ldl -lX11 -lX11-xcb -lxcb -lxcb-dri3 -lXrender -lcairo -lgbm
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <gbm.h>
#include <cairo.h>
#include <cairo-xlib.h>
#include <cairo-xlib-xrender.h>
#include <X11/Xlib.h>
#include <X11/Xlib-xcb.h>
#include <X11/extensions/Xrender.h>
#include <xcb/dri3.h>

#define N 16

static struct { void *ptr; struct gbm_bo *bo; } maps[N];
static struct { struct gbm_bo *bo; Pixmap pix; Display *dpy; int w, h, depth; } pixmaps[N];
static int enabled = -1, debug;
static unsigned long n_swapped, n_plain;

#define DBG(...) do { if (debug) fprintf(stderr, "s2present: " __VA_ARGS__); } while (0)

static void *(*real_map)(struct gbm_bo *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t *, void **);
static void (*real_destroy)(struct gbm_bo *);
static cairo_surface_t *(*real_create)(unsigned char *, cairo_format_t, int, int, int);

static void init(void)
{
	const char *e = getenv("S2PRESENT");

	real_map = dlsym(RTLD_NEXT, "gbm_bo_map");
	real_destroy = dlsym(RTLD_NEXT, "gbm_bo_destroy");
	real_create = dlsym(RTLD_NEXT, "cairo_image_surface_create_for_data");
	debug = getenv("S2PRESENT_DEBUG") != NULL;
	enabled = !(e && e[0] == '0');
}

static Display *display(void)
{
	void *(*get_default)(void) = dlsym(RTLD_DEFAULT, "gdk_display_get_default");
	Display *(*get_xdisplay)(void *) = dlsym(RTLD_DEFAULT, "gdk_x11_display_get_xdisplay");
	void *gdk;

	if (!get_default || !get_xdisplay)
		return NULL;

	gdk = get_default();

	return gdk ? get_xdisplay(gdk) : NULL;
}

void *gbm_bo_map(struct gbm_bo *bo, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
		 uint32_t flags, uint32_t *stride, void **map_data)
{
	void *ptr;
	int i;

	if (enabled < 0)
		init();

	ptr = real_map(bo, x, y, w, h, flags, stride, map_data);

	if (enabled && ptr && flags == GBM_BO_TRANSFER_READ && !x && !y &&
	    w == gbm_bo_get_width(bo) && h == gbm_bo_get_height(bo)) {
		for (i = 0; i < N; i++)
			if (!maps[i].ptr || maps[i].ptr == ptr || maps[i].bo == bo)
				break;
		if (i == N)
			i = 0;
		maps[i].ptr = ptr;
		maps[i].bo = bo;
	}

	return ptr;
}

void gbm_bo_destroy(struct gbm_bo *bo)
{
	int i;

	if (enabled < 0)
		init();

	for (i = 0; i < N; i++) {
		if (maps[i].bo == bo)
			maps[i].ptr = NULL, maps[i].bo = NULL;

		if (pixmaps[i].bo == bo) {
			DBG("free pixmap 0x%lx\n", pixmaps[i].pix);
			XFreePixmap(pixmaps[i].dpy, pixmaps[i].pix);
			pixmaps[i].bo = NULL;
		}
	}

	real_destroy(bo);
}

static Pixmap pixmap_of(Display *dpy, struct gbm_bo *bo, int w, int h, int depth)
{
	xcb_connection_t *c = XGetXCBConnection(dpy);
	xcb_generic_error_t *err;
	uint32_t stride = gbm_bo_get_stride(bo);
	Pixmap pix;
	int i, fd, slot = -1;

	for (i = 0; i < N; i++) {
		if (pixmaps[i].bo == bo) {
			if (pixmaps[i].dpy == dpy && pixmaps[i].w == w && pixmaps[i].h == h &&
			    pixmaps[i].depth == depth)
				return pixmaps[i].pix;
			XFreePixmap(pixmaps[i].dpy, pixmaps[i].pix);
			pixmaps[i].bo = NULL;
		}
		if (!pixmaps[i].bo && slot < 0)
			slot = i;
	}

	if (slot < 0)
		return None;

	fd = gbm_bo_get_fd(bo);
	if (fd < 0)
		return None;

	pix = xcb_generate_id(c);
	/* the fd goes to the server with the request; xcb closes our copy */
	err = xcb_request_check(c, xcb_dri3_pixmap_from_buffer_checked(c, pix,
			DefaultRootWindow(dpy), stride * h, w, h, stride, depth, 32, fd));
	if (err) {
		DBG("PixmapFromBuffer failed, X error %d\n", err->error_code);
		free(err);
		return None;
	}

	pixmaps[slot].bo = bo; pixmaps[slot].pix = pix; pixmaps[slot].dpy = dpy;
	pixmaps[slot].w = w; pixmaps[slot].h = h; pixmaps[slot].depth = depth;
	DBG("pixmap 0x%lx for bo %p %dx%d depth %d stride %u\n", pix, (void *)bo, w, h, depth, stride);

	return pix;
}

cairo_surface_t *cairo_image_surface_create_for_data(unsigned char *data, cairo_format_t format,
						     int width, int height, int stride)
{
	static int have_dri3 = -1;
	struct gbm_bo *bo = NULL;
	cairo_surface_t *surface;
	Display *dpy;
	Pixmap pix;
	int i;

	if (enabled < 0)
		init();

	if (enabled && data && (format == CAIRO_FORMAT_RGB24 || format == CAIRO_FORMAT_ARGB32)) {
		for (i = 0; i < N; i++) {
			if (maps[i].ptr == data) {
				bo = maps[i].bo;
				maps[i].ptr = NULL; maps[i].bo = NULL;
				break;
			}
		}
	}

	if (!bo || (int)gbm_bo_get_width(bo) != width || (int)gbm_bo_get_height(bo) != height ||
	    !(dpy = display()))
		goto plain;

	if (have_dri3 < 0) {
		xcb_connection_t *c = XGetXCBConnection(dpy);
		xcb_dri3_query_version_reply_t *v =
			xcb_dri3_query_version_reply(c, xcb_dri3_query_version(c, 1, 0), NULL);
		have_dri3 = v != NULL;
		free(v);
		DBG("DRI3 on the server: %s\n", have_dri3 ? "yes" : "no");
	}
	if (!have_dri3)
		goto plain;

	pix = pixmap_of(dpy, bo, width, height, format == CAIRO_FORMAT_ARGB32 ? 32 : 24);
	if (pix == None) {
		enabled = 0;	/* do not try again for every frame */
		goto plain;
	}

	if (format == CAIRO_FORMAT_ARGB32)
		surface = cairo_xlib_surface_create_with_xrender_format(dpy, pix,
				DefaultScreenOfDisplay(dpy),
				XRenderFindStandardFormat(dpy, PictStandardARGB32), width, height);
	else
		surface = cairo_xlib_surface_create(dpy, pix,
				DefaultVisual(dpy, DefaultScreen(dpy)), width, height);

	if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(surface);
		enabled = 0;
		goto plain;
	}

	if (!(++n_swapped & 0x3ff))
		DBG("%lu frames as pixmaps, %lu as images\n", n_swapped, n_plain);

	return surface;

plain:
	if (bo)
		n_plain++;

	return real_create(data, format, width, height, stride);
}
