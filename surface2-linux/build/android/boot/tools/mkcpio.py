#!/usr/bin/env python3
"""Write a newc cpio archive from a spec list, without root.

Every entry is owned by 0:0 and gets a fixed mtime, so the output is reproducible.
Spec lines (one per line, '#' comments allowed):
    dir   <path> <mode>
    file  <path> <mode> <source-file>
    slink <path> <target>
    nod   <path> <mode> c|b <major> <minor>
Modes are octal permission bits (e.g. 0755). Paths are archive paths without leading '/'.

usage: mkcpio.py SPEC OUT.cpio
"""
import os
import stat
import sys

MTIME = 1798156800  # 2026-12-25 00:00 UTC, fixed for reproducibility


def hdr(ino, mode, nlink, size, name, rmaj=0, rmin=0):
    namez = name.encode() + b"\0"
    h = "070701" + "".join("%08X" % v for v in (
        ino, mode, 0, 0, nlink, MTIME, size, 0, 0, rmaj, rmin, len(namez), 0))
    out = h.encode() + namez
    out += b"\0" * ((4 - len(out) % 4) % 4)
    return out


def pad(data):
    return data + b"\0" * ((4 - len(data) % 4) % 4)


def main(spec, outpath):
    entries = []
    with open(spec) as f:
        for ln, line in enumerate(f, 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            w = line.split()
            kind, path = w[0], w[1].lstrip("/")
            if kind == "dir":
                entries.append((path, stat.S_IFDIR | int(w[2], 8), b"", 0, 0))
            elif kind == "file":
                with open(w[3], "rb") as src:
                    data = src.read()
                entries.append((path, stat.S_IFREG | int(w[2], 8), data, 0, 0))
            elif kind == "slink":
                entries.append((path, stat.S_IFLNK | 0o777, w[2].encode(), 0, 0))
            elif kind == "nod":
                t = stat.S_IFCHR if w[3] == "c" else stat.S_IFBLK
                entries.append((path, t | int(w[2], 8), b"", int(w[4]), int(w[5])))
            else:
                sys.exit("%s:%d: unknown entry kind %r" % (spec, ln, kind))
    seen = set()
    with open(outpath + ".tmp", "wb") as o:
        for ino, (path, mode, data, rmaj, rmin) in enumerate(entries, 1):
            if path in seen:
                sys.exit("duplicate path " + path)
            seen.add(path)
            parent = os.path.dirname(path)
            if parent and parent not in seen:
                sys.exit("parent of %s not declared before it" % path)
            nlink = 2 if stat.S_ISDIR(mode) else 1
            o.write(hdr(ino, mode, nlink, len(data), path, rmaj, rmin))
            o.write(pad(data))
        o.write(hdr(0, 0, 1, 0, "TRAILER!!!"))
    os.replace(outpath + ".tmp", outpath)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
