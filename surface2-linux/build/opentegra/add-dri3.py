#!/usr/bin/python3
# add-dri3.py SRC: minimal DRI3 for xf86-video-opentegra - a client can turn a dma-buf (a GPU buffer
# it rendered into) into an X pixmap, so the buffer is composited by the GPU instead of being read
# back and pushed through MIT-SHM.  Used by build/browser/s2present (WebKitGTK window process).
# Only pixmap_from_fd is real; nothing is exported back.  OPENTEGRA_DRI3=0 in the server's
# environment turns it off.  Mesa clients would start to use DRI3 + Present once it is advertised:
# /opt/grate/env sets LIBGL_DRI3_DISABLE=1 to keep them on the tested DRI2 path.
import sys
p = sys.argv[1] + '/src/dri2.c'; s = open(p).read()
done = 'tegra_dri3_pixmap_from_fd' in s
a = '''void TegraDRI2ScreenExit(ScreenPtr screen)
'''
assert s.count(a) == 1
s = s.replace(a, '''#include <xorg/dri3.h>

static int tegra_dri3_open_client(ClientPtr client, ScreenPtr screen,
                                  RRProviderPtr provider, int *out)
{
    TegraPtr tegra = TegraPTR(xf86ScreenToScrn(screen));
    int fd;

    if (!tegra->path)
        return BadAlloc;

    fd = open(tegra->path, O_RDWR | O_CLOEXEC);
    if (fd < 0)
        return BadAlloc;

    *out = fd;

    return Success;
}

static PixmapPtr tegra_dri3_pixmap_from_fd(ScreenPtr screen, int fd,
                                           CARD16 width, CARD16 height,
                                           CARD16 stride, CARD8 depth,
                                           CARD8 bpp)
{
    ScrnInfoPtr scrn = xf86ScreenToScrn(screen);
    TegraPtr tegra = TegraPTR(scrn);
    struct tegra_pixmap *priv;
    struct drm_tegra_bo *bo;
    PixmapPtr pixmap;
    uint32_t size;

    if (bpp != 32 || (depth != 24 && depth != 32) || !width || !height ||
        stride < width * 4 || (stride & 3))
        return NULL;

    if (drm_tegra_bo_from_dmabuf(&bo, tegra->drm, fd, 0) < 0)
        return NULL;

    if (drm_tegra_bo_get_size(bo, &size) < 0 || size < (uint32_t) stride * height)
        goto err_bo;

    pixmap = screen->CreatePixmap(screen, 0, 0, depth, 0);
    if (!pixmap)
        goto err_bo;

    if (!screen->ModifyPixmapHeader(pixmap, width, height, depth, bpp,
                                    stride, NULL))
        goto err_pixmap;

    priv = exaGetPixmapDriverPrivate(pixmap);
    if (!priv || priv->type != TEGRA_EXA_PIXMAP_TYPE_NONE)
        goto err_pixmap;

    /* same shape as a scanout pixmap: a BO that somebody else also holds */
    priv->type = TEGRA_EXA_PIXMAP_TYPE_BO;
    priv->bo = bo;
    priv->tegra_data = true;
    priv->offscreen = true;
    priv->accel = true;
    priv->dri = true;
    priv->base = pixmap;

    return pixmap;

err_pixmap:
    screen->DestroyPixmap(pixmap);
err_bo:
    drm_tegra_bo_unref(bo);

    return NULL;
}

static int tegra_dri3_fd_from_pixmap(ScreenPtr screen, PixmapPtr pixmap,
                                     CARD16 *stride, CARD32 *size)
{
    return -1;
}

static const dri3_screen_info_rec tegra_dri3_info = {
    .version = 1,
    .open_client = tegra_dri3_open_client,
    .pixmap_from_fd = tegra_dri3_pixmap_from_fd,
    .fd_from_pixmap = tegra_dri3_fd_from_pixmap,
};

static void tegra_dri3_screen_init(ScreenPtr screen)
{
    ScrnInfoPtr scrn = xf86ScreenToScrn(screen);
    const char *env = getenv("OPENTEGRA_DRI3");

    if (env && env[0] == '0')
        return;

    if (!TegraPTR(scrn)->exa_enabled)
        return;

    if (dri3_screen_init(screen, &tegra_dri3_info))
        xf86DrvMsg(scrn->scrnIndex, X_INFO, "DRI3 initialized (pixmap import only)\\n");
    else
        xf86DrvMsg(scrn->scrnIndex, X_WARNING, "DRI3 initialization failed\\n");
}

''' + a)
a = '''    xf86DrvMsg(scrn->scrnIndex, X_INFO, "DRI2 initialized\\n");

    return TRUE;
'''
assert s.count(a) == 1
s = s.replace(a, '''    xf86DrvMsg(scrn->scrnIndex, X_INFO, "DRI2 initialized\\n");

    tegra_dri3_screen_init(screen);

    return TRUE;
''')
a = '#include "driver.h"\n'
assert s.count(a) == 1
s = s.replace(a, a + '\nstatic void tegra_dri3_screen_init(ScreenPtr screen);\n')
open(p, 'w').write(s)

# drm_tegra_bo_from_dmabuf() of the bundled libdrm copy never worked: lseek(SEEK_CUR) on a dma-buf
# fails with EINVAL (only SEEK_END and SEEK_SET are allowed), and its error path then walks a list
# that was never initialised and crashes the server.
p = sys.argv[1] + '/src/tegradrm/tegra.c'; s = open(p).read()
if 'dma-buf: SEEK_SET' not in s:
    a = '''	size = lseek(fd, 0, SEEK_END);
	lseek(fd, 0, SEEK_CUR);
'''
    assert s.count(a) == 1
    s = s.replace(a, '''	size = lseek(fd, 0, SEEK_END);
	/* dma-buf: SEEK_SET, a dma-buf refuses SEEK_CUR */
	lseek(fd, 0, SEEK_SET);
''')
    a = '''	atomic_set(&bo->ref, 1);
	bo->handle = handle;
	bo->flags = flags;
	bo->size = size;
	bo->drm = drm;
'''
    i = s.index(a, s.index('int drm_tegra_bo_from_dmabuf('))
    s = s[:i] + s[i:].replace(a, a + '''
	DRMINITLISTHEAD(&bo->mapping_list_v3);
	DRMINITLISTHEAD(&bo->push_list);
	DRMINITLISTHEAD(&bo->bo_list);
''', 1)
    open(p, 'w').write(s)
