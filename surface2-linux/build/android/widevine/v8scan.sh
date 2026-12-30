#!/bin/bash
# v8scan.sh FILE...: print ELF class/arch, soong build-target strings and counts of ARMv8-only AArch32
# instructions (lda/stl acquire-release, crypto, vrint/vsel...) - those SIGILL on the Cortex-A15 (ARMv7).
for f in "$@"; do
	echo "== $f ($(stat -c %s "$f") B, sha256 $(sha256sum "$f" | cut -c1-16)…)"
	file -b "$f" | cut -c1-90
	strings -n 12 "$f" | grep -oE 'android_vendor[._0-9]*_arm[a-z0-9_-]*|_arm_armv[a-z0-9_-]*' | sort | uniq -c | head -3
	arm-linux-gnueabihf-objdump -d --no-show-raw-insn "$f" 2>/dev/null | awk '{print $2}' \
	| grep -cE '^(lda|ldab|ldah|ldaex[bhd]?|stl|stlb|stlh|stlex[bhd]?|sevl)$' | sed 's/^/acq-rel insns: /'
done
