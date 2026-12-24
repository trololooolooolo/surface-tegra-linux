#!/usr/bin/env python3
# Adds tools/glsltest to the grate test suite: like tools/assembler, but a fragment shader
# file ending in .frag is compiled from GLSL by the vendor compiler (libcgdrv), and the
# ALU buffer size / EXEC count the compiler reports are passed on to the hardware setup.
import sys, re
root = sys.argv[1]
p = root + '/src/libgrate/shader-cgc.c'
s = open(p).read()
s = s.replace("\t\tshader->pseq_to_dw_nb = 1;\n\t\tshader->alu_buf_size = 1;",
              "\t\tshader->pseq_to_dw_nb = fs->unknown1 ? fs->unknown1 : 1;\n\t\tshader->alu_buf_size = fs->unknown0 ? fs->unknown0 : 1;\n"
              "\t\tif (getenv(\"GLSLTEST_ALU\")) shader->alu_buf_size = atoi(getenv(\"GLSLTEST_ALU\"));\n"
              "\t\tif (getenv(\"GLSLTEST_NB\")) shader->pseq_to_dw_nb = atoi(getenv(\"GLSLTEST_NB\"));")
if '#include <stdlib.h>' not in s:
    s = '#include <stdlib.h>\n' + s
open(p, 'w').write(s)
a = open(root + '/tools/assembler.c').read()
old = "\tfs = grate_shader_parse_fragment_asm_from_file(test.fs_path);\n"
new = '''\tif (strstr(test.fs_path, ".frag")) {
		static char src[65536];
		const char *lines[1] = { src };
		FILE *f = fopen(test.fs_path, "r");
		size_t n = f ? fread(src, 1, sizeof(src) - 1, f) : 0;
		src[n] = 0;
		if (f) fclose(f);
		fs = grate_shader_new(grate, GRATE_SHADER_FRAGMENT, lines, 1);
		if (fs && getenv("GLSLTEST_DISASM"))
			fprintf(stderr, "%s\\n", grate_shader_disasm_fs(fs) ?: "");
	} else
\t''' + old
assert old in a
a = a.replace(old, new)
if '#include <string.h>' not in a:
    a = '#include <string.h>\n' + a
open(root + '/tools/glsltest.c', 'w').write(a)
m = root + '/tools/meson.build'
s = open(m).read()
if "'glsltest'" not in s:
    s = s.replace("\t'assembler',", "\t'assembler',\n\t'glsltest',")
open(m, 'w').write(s)
