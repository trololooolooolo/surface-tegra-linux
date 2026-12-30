#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""tegra-drm: module parameters logical_width / logical_height (default 0 = off).

Android here draws every pixel on the CPU, so the cost of everything is per pixel. With
logical_width=1280 logical_height=720 the panel's connector offers (and prefers) a 1280x720 mode. The
panel is still driven with its native timings (the encoder check restores them in adjusted_mode); each
window's destination rectangle is scaled from logical to native coordinates, so the display
controller's scaler stretches the picture. User space sees an ordinary 1280x720 display.
Set the parameters before user space first asks for the connector's modes. Idempotent.
Usage: <script> <kernel tree>"""
import sys
d = sys.argv[1] + "/drivers/gpu/drm/tegra/"
def rep(s, a, b, n=1):
    assert s.count(a) == n, a
    return s.replace(a, b)
o = open(d + "output.c").read()
if "tegra_logical_w" in o:
    print("tegra logical mode: already applied"); sys.exit(0)
o = rep(o, "int tegra_output_connector_get_modes(struct drm_connector *connector)\n{",
"""unsigned int tegra_logical_w, tegra_logical_h, tegra_native_w, tegra_native_h;
module_param_named(logical_width, tegra_logical_w, uint, 0644);
module_param_named(logical_height, tegra_logical_h, uint, 0644);

static int tegra_output_add_logical_mode(struct drm_connector *connector, int count)
{
	struct drm_display_mode *mode, *native = NULL, *logical;

	if (!tegra_logical_w || !tegra_logical_h)
		return count;

	list_for_each_entry(mode, &connector->probed_modes, head) {
		if (!native || (mode->type & DRM_MODE_TYPE_PREFERRED))
			native = mode;
	}

	if (!native || tegra_logical_w >= native->hdisplay ||
	    tegra_logical_h >= native->vdisplay)
		return count;

	logical = drm_mode_duplicate(connector->dev, native);
	if (!logical)
		return count;

	tegra_native_w = native->hdisplay;
	tegra_native_h = native->vdisplay;
	logical->hdisplay = tegra_logical_w;
	logical->vdisplay = tegra_logical_h;
	logical->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	native->type &= ~DRM_MODE_TYPE_PREFERRED;
	drm_mode_set_name(logical);
	drm_mode_probed_add(connector, logical);

	return count + 1;
}

int tegra_output_connector_get_modes(struct drm_connector *connector)
{""")
o = rep(o, "\t\tif (err > 0)\n\t\t\treturn err;\n", "\t\tif (err > 0)\n\t\t\treturn tegra_output_add_logical_mode(connector, err);\n")
if "linux/module.h" not in o:
    o = rep(o, "#include <linux/i2c.h>\n", "#include <linux/i2c.h>\n#include <linux/module.h>\n")
open(d + "output.c", "w").write(o)

h = open(d + "drm.h").read()
h = rep(h, "int tegra_output_probe(struct tegra_output *output);", "extern unsigned int tegra_logical_w, tegra_logical_h, tegra_native_w, tegra_native_h;\nint tegra_output_probe(struct tegra_output *output);")
open(d + "drm.h", "w").write(h)

s = open(d + "dsi.c").read()
s = rep(s, "\tstate->pclk = crtc_state->mode.clock * 1000;\n",
"""	/* logical mode: the panel always gets its native timings */
	if (tegra_logical_w && tegra_native_w &&
	    crtc_state->adjusted_mode.hdisplay == tegra_logical_w &&
	    crtc_state->adjusted_mode.vdisplay == tegra_logical_h) {
		crtc_state->adjusted_mode.hdisplay = tegra_native_w;
		crtc_state->adjusted_mode.vdisplay = tegra_native_h;
		drm_mode_set_crtcinfo(&crtc_state->adjusted_mode, 0);
	}

	state->pclk = crtc_state->mode.clock * 1000;
""")
open(d + "dsi.c", "w").write(s)

c = open(d + "dc.c").read()
c = rep(c, "\twindow.dst.h = drm_rect_height(&new_state->dst);\n\twindow.bits_per_pixel = fb->format->cpp[0] * 8;\n",
"""	window.dst.h = drm_rect_height(&new_state->dst);

	/* logical mode: destination from logical to native coordinates */
	if (new_state->crtc->state) {
		const struct drm_display_mode *lm = &new_state->crtc->state->mode;
		const struct drm_display_mode *am = &new_state->crtc->state->adjusted_mode;

		if (lm->hdisplay && lm->vdisplay &&
		    (lm->hdisplay != am->hdisplay || lm->vdisplay != am->vdisplay)) {
			unsigned int x2 = new_state->dst.x2 * am->hdisplay / lm->hdisplay;
			unsigned int y2 = new_state->dst.y2 * am->vdisplay / lm->vdisplay;

			window.dst.x = new_state->dst.x1 * am->hdisplay / lm->hdisplay;
			window.dst.y = new_state->dst.y1 * am->vdisplay / lm->vdisplay;
			window.dst.w = x2 - window.dst.x;
			window.dst.h = y2 - window.dst.y;
		}
	}

	window.bits_per_pixel = fb->format->cpp[0] * 8;
""")
open(d + "dc.c", "w").write(c)
print("tegra logical mode applied")
