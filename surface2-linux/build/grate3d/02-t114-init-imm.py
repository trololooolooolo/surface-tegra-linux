#!/usr/bin/env python3
# grate: the Tegra114 init wrote reg 0x501 with a host1x IMM opcode, but the value needs 32 bits.
# The overflow turned the word into a GATHER opcode (0x67010007) that swallowed the next word and
# sent the channel to a bogus address -> every draw hung until the job timeout. Use INCR instead.
import sys
p = sys.argv[1] + '/src/gallium/drivers/grate/grate_draw.c'
s = open(p).read()
a = "      grate_stream_push(stream, host1x_opcode_imm(0x501, (0x2200 << 16) | 0x7));\n"
b = "   {\n      grate_stream_push(stream, host1x_opcode_incr(0x501, 1));\n      grate_stream_push(stream, (0x2200 << 16) | 0x7);\n   }\n"
if a in s:
    s = s.replace("   if (context->tegra114)\n" + a, "   if (context->tegra114)\n" + b)
    assert a not in s
    open(p, 'w').write(s)
