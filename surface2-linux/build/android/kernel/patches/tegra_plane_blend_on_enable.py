#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""tegra-drm, legacy blending (Tegra20/30/114): recompute the windows' blending state when a plane is
switched on or off.

tegra_plane_check_transparency() only looked at zpos and opacity. A plane that is enabled with its
default zpos therefore left every window's blending[] state at its reset value (no alpha, not on top):
the 2WIN weights of both windows stay 0 and the region where two windows overlap is black. Android's
hardware composer enables the second window exactly this way (app layer on window A, the rest on
window B): two full-screen windows gave a completely black screen (frame CRC 0).
Idempotent. Usage: <script> <kernel tree>"""
import sys
p = sys.argv[1] + "/drivers/gpu/drm/tegra/plane.c"
s = open(p).read()
a = """	if (old->normalized_zpos == state->base.normalized_zpos &&
	    to_tegra_plane_state(old)->opaque == state->opaque)
		return 0;
"""
b = """	if (old->normalized_zpos == state->base.normalized_zpos &&
	    to_tegra_plane_state(old)->opaque == state->opaque &&
	    !old->fb == !state->base.fb) /* blend-on-enable */
		return 0;
"""
if "blend-on-enable" in s:
    print("tegra plane blend-on-enable: already applied"); sys.exit(0)
assert s.count(a) == 1, "pattern"
open(p, "w").write(s.replace(a, b)); print("tegra plane blend-on-enable applied")
