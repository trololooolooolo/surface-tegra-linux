// t-dri3.c: check the X driver's DRI3 pixmap import.  A GBM buffer gets a pattern (top half red,
// bottom half blue, left 100 px column green), becomes an X pixmap through DRI3, and is drawn to a
// window twice: plain copy on the left, mirrored in Y through RENDER on the right.  Reads the window
// back and compares.  gcc t-dri3.c -o t-dri3 -I/opt/grate/include -L$L -lgbm -lX11 -lX11-xcb -lxcb -lxcb-dri3 -lXrender
#include <fcntl.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <gbm.h>
#include <X11/Xlib.h>
#include <X11/Xlib-xcb.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrender.h>
#include <xcb/dri3.h>

#define W 640
#define H 400

static int check(XImage *im, int x, int y, unsigned want, const char *what)
{
	unsigned got = XGetPixel(im, x, y) & 0xffffff;
	int ok = got == want;
	printf("  %-28s at %4d,%3d: %06x %s\n", what, x, y, got, ok ? "ok" : "WRONG");
	return !ok;
}

int main(void)
{
	Display *d = XOpenDisplay(NULL);
	if (!d) return 1;
	xcb_connection_t *c = XGetXCBConnection(d);
	xcb_dri3_query_version_reply_t *v = xcb_dri3_query_version_reply(c, xcb_dri3_query_version(c, 1, 0), NULL);
	if (!v) { printf("no DRI3 on this server\n"); return 2; }
	printf("DRI3 %d.%d\n", v->major_version, v->minor_version);

	int fd = open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
	struct gbm_device *g = gbm_create_device(fd);
	struct gbm_bo *bo = g ? gbm_bo_create(g, W, H, GBM_FORMAT_XRGB8888, GBM_BO_USE_RENDERING) : NULL;
	if (!bo) { printf("no gbm bo\n"); return 3; }
	uint32_t stride; void *md;
	uint32_t *p = gbm_bo_map(bo, 0, 0, W, H, GBM_BO_TRANSFER_WRITE, &stride, &md);
	if (!p) { printf("map failed\n"); return 3; }
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			((uint32_t *)((char *)p + y * stride))[x] = x < 100 ? 0xff00ff00 : y < H / 2 ? 0xffff0000 : 0xff0000ff;
	/* stays mapped: the second gbm_bo_map() of this driver fails, and one mapping is all the test needs */

	int scr = DefaultScreen(d);
	Window win = XCreateSimpleWindow(d, RootWindow(d, scr), 60, 120, 2 * W + 20, H, 0, 0, 0x808080);
	XSetWindowAttributes a = { .override_redirect = True };
	XChangeWindowAttributes(d, win, CWOverrideRedirect, &a);
	XMapRaised(d, win); XSync(d, False); usleep(300000);

	Pixmap pix = xcb_generate_id(c);
	xcb_void_cookie_t ck = xcb_dri3_pixmap_from_buffer_checked(c, pix, win, gbm_bo_get_stride(bo) * H, W, H,
								   gbm_bo_get_stride(bo), 24, 32, gbm_bo_get_fd(bo));
	xcb_generic_error_t *e = xcb_request_check(c, ck);
	if (e) { printf("pixmap_from_buffer failed: error %d\n", e->error_code); return 4; }

	GC gc = XCreateGC(d, win, 0, NULL);
	XCopyArea(d, pix, win, gc, 0, 0, W, H, 0, 0);

	XRenderPictFormat *f = XRenderFindVisualFormat(d, DefaultVisual(d, scr));
	Picture sp = XRenderCreatePicture(d, pix, f, 0, NULL), dp = XRenderCreatePicture(d, win, f, 0, NULL);
	XTransform t = {{{ XDoubleToFixed(1), 0, 0 }, { 0, XDoubleToFixed(-1), XDoubleToFixed(H) }, { 0, 0, XDoubleToFixed(1) }}};
	XRenderSetPictureTransform(d, sp, &t);
	XRenderComposite(d, PictOpOver, sp, None, dp, 0, 0, 0, 0, W + 20, 0, W, H);
	XSync(d, False); usleep(300000);

	XImage *im = XGetImage(d, win, 0, 0, 2 * W + 20, H, AllPlanes, ZPixmap);
	int bad = 0;
	bad += check(im, 300, 50, 0xff0000, "copy: top red");
	bad += check(im, 300, H - 50, 0x0000ff, "copy: bottom blue");
	bad += check(im, 50, 200, 0x00ff00, "copy: left green");
	bad += check(im, W + 20 + 300, 50, 0x0000ff, "mirrored: top blue");
	bad += check(im, W + 20 + 300, H - 50, 0xff0000, "mirrored: bottom red");
	bad += check(im, W + 20 + 50, 200, 0x00ff00, "mirrored: left green");

	// the server must see later changes of the buffer: it is the same memory, not a copy
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			((uint32_t *)((char *)p + y * stride))[x] = 0xffffff00;
	gbm_bo_unmap(bo, md);
	XCopyArea(d, pix, win, gc, 0, 0, W, H, 0, 0);
	XSync(d, False); usleep(300000);
	im = XGetImage(d, win, 0, 0, W, H, AllPlanes, ZPixmap);
	bad += check(im, 300, 200, 0xffff00, "after rewrite: yellow");

	XFreePixmap(d, pix);
	XSync(d, False);
	printf(bad ? "FAILED (%d)\n" : "ALL PASS\n", bad);
	return bad != 0;
}
