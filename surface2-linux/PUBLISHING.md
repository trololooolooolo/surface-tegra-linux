# Surface 2: what this export contains

Produced by `build/make-public-export.py` from the working directory. Only our own scripts,
sources and notes; home paths, the LAN addresses and the SSH key name are replaced
(`/home/user`, `192.0.2.x`, `id_surface`). The script fails if the WiFi credentials or any
private marker is still found; this export passed with 0 findings.

## Left out on purpose
- Everything binary or generated: root filesystems, installer images, kernels, DTBs, modules,
  `*.so`, logs, the generated `browser/adblock.json` (built from public filter lists by
  `browser/make-adblock.py`).
- Third-party files: the Microsoft boot files and BCD stores, Open-RT kernel payload,
  `busybox`/`xz` packages, the vendored reference repositories (see `resources/REFERENCES.md`).
- `build/grate3d/exp/` and `tests/tr-*.txt`: dumps made with NVIDIA's closed shader compiler
  from L4T used as a black box, and traces of the reference driver.
- `build/wifi.txt`.

## Patches against other projects (our changes, upstream context lines included)
| File | Applies to | Upstream licence |
|---|---|---|
| `build/grate3d/20-grate-driver.patch` | grate-driver Mesa 22.2.4 (`src/gallium/drivers/grate`) | MIT |
| `build/opentegra/opentegra-surface2.patch` (+ `add-dri3.py`, `allow-flip.py`) | grate-driver xf86-video-opentegra, commit 9be4b4a | MIT |
| `build/kernel-mainline/patches/*.py` | Linux 7.4-rc5 (`drivers/gpu/drm/tegra`, `drivers/gpu/host1x`) | GPL-2.0 |
| `build/kernel-mainline/dts/*-accel.dts` | includes the Open-RT `tegra114-microsoft-surface-2-drm.dts` (not shipped) | GPL-2.0 |
| `build/gst-gl/patch-gstgl.py` | GStreamer `gst-libs/gst/gl` | LGPL-2.1+ |

Suggested licensing (to be confirmed by the repository owner): the patches follow their
upstream licence; everything else under MIT. Apart from the DTS no file carries a licence
header yet.

## State of the pieces
- `build/01..06`: the first installer (kernel 5.17 + Phosh), not maintained since 2026-12-22.
  Historical; stage 02 needs the Open-RT images.
- `build/07-build-golden-installer.sh`: captures a working tablet over SSH; cannot be
  reproduced without one.
- The running system (kernel 7.4-rc5, opentegra, grate Mesa, browser) was assembled on the
  tablet with the scripts in the subdirectories; `STATUS.md` (Polish) is the work log.
- `STATUS.md` and `CLAUDE.md` are working notes: they describe one home setup (host names
  `surface2.lan`, a laptop used as USB host). Read them once before publishing.
