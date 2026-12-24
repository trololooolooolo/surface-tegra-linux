#!/usr/bin/env python3
# grate fragment-program encoding fixes for Tegra114 (found by diffing against libgrate's
# assembler, whose conformance cases pass on this hardware):
#  * ALU operand D: when D is disabled every D bit must be 0 - Tegra114 reads them as extra
#    opcodes. The old code cleared them only when the register selector was also 0.
#  * ALU schedule word: keep the Tegra20-style schedule in the low byte as libgrate does.
import sys
p = sys.argv[1] + '/src/gallium/drivers/grate/fp/pack.c'
s = open(p).read()
a = "   if (!tmp.rD_reg_select) {\n"
b = "   if (!tmp.rD_enable) {\n      tmp.rD_reg_select = 0;\n"
if a in s:
    s = s.replace(a, b)
a = "      uint32_t word;\n   } tmp = {\n      .num_instructions = sched->num_instructions,\n      .address = sched->address,\n      .unk24_31 = 0xe0,\n   };\n   return tmp.word;"
b = "      uint32_t word;\n   } tmp = {\n      .num_instructions = sched->num_instructions,\n      .address = sched->address,\n      .unk24_31 = 0xe0,\n   };\n   return tmp.word | (grate_fp_pack_sched(sched) & 0xff);"
if a in s:
    s = s.replace(a, b)
open(p, 'w').write(s)
