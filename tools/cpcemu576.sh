#!/bin/sh
# Build a copy of the headless CPC emulator that has a 512K RAM expansion
# (dk'tronics style: bits 5-3 of the gate array's RAM byte pick one of eight
# 64K blocks), 576K in all. The emulator the tests normally use (~/cpcemu, a
# floooh/chips CPC 6128) is left alone: the copy goes to build/cpcemu576.
#
#     tools/cpcemu576.sh && CPCEMU_DIR=build/cpcemu576 python3 tests/cc.py --native
#
# The compiler that runs inside LinCPC (sdk/cc) needs that memory.
#
#     tools/cpcemu576.sh 1m       build/cpcemu1m: a second 512K on port #7Exx (the port's
#                                 A10-A8 pick the segment, as bank_set does), 1088K in all:
#                                 what the desktop wants (tests/desk.py)
set -e
cd "$(dirname "$0")/.."
src=${CPCEMU_SRC:-$HOME/cpcemu}
dst=build/cpcemu576
segs=1
if [ "$1" = 1m ]; then dst=build/cpcemu1m; segs=2; fi
[ -f "$src/cpcheadless.c" ] || { echo "cpcemu576: no emulator sources in $src" >&2; exit 1; }
rm -rf "$dst"
mkdir -p "$dst"
cp -r "$src/cpc.py" "$src/cpcheadless.c" "$src/chips" "$src/roms" "$dst/"
python3 - "$dst" "$segs" <<'PY'
import sys
dst = sys.argv[1]
segs = int(sys.argv[2])
nbanks = 4 + 32 * segs

def patch(path, pairs):
    s = open(path).read()
    for old, new in pairs:
        if s.count(old) != 1:
            sys.exit("cpcemu576: %s does not look as expected (%r)" % (path, old))
        s = s.replace(old, new)
    open(path, "w").write(s)

if segs == 1:
    patch(dst + "/chips/chips/am40010.h", [
        ("uint8_t ram_dirty = (ga->ram_config ^ data) & 7;", "uint8_t ram_dirty = (ga->ram_config ^ data) & 0x3F;"),
        ("ga->ram_config = data & 7;", "ga->ram_config = data & 0x3F;"),
    ])
else:
    # bit 6 of ram_config: the second segment (#7Exx); other segments are not there
    patch(dst + "/chips/chips/am40010.h", [
        ("uint8_t ram_dirty = (ga->ram_config ^ data) & 7;",
         "const int seg = 7 - (int)((pins >> 8) & 7);\n"
         "                    if (seg >= %d) break;\n"
         "                    const uint8_t rc = (data & 0x3F) | (seg << 6);\n"
         "                    uint8_t ram_dirty = ga->ram_config ^ rc;" % segs),
        ("ga->ram_config = data & 7;", "ga->ram_config = rc;"),
    ])
patch(dst + "/chips/systems/cpc.h", [
    ("uint8_t ram[8][0x4000];", "uint8_t ram[%d][0x4000];" % nbanks),
    ("    const int i0 = _cpc_ram_config[ram_config_index][0];\n"
     "    const int i1 = _cpc_ram_config[ram_config_index][1];\n"
     "    const int i2 = _cpc_ram_config[ram_config_index][2];\n"
     "    const int i3 = _cpc_ram_config[ram_config_index][3];\n",
     ("    /* banks 4-7 come from the 64K block that bits 5-3 (and the segment, bit 6) select */\n"
     "    const int blk = (CPC_TYPE_6128 == sys->type) ? ((ram_config >> 3) & %d) * 4 : 0;\n"
     "    #define _CPC_BANK(n) (_cpc_ram_config[ram_config_index][n] + (_cpc_ram_config[ram_config_index][n] >= 4 ? blk : 0))\n"
     "    const int i0 = _CPC_BANK(0);\n"
     "    const int i1 = _CPC_BANK(1);\n"
     "    const int i2 = _CPC_BANK(2);\n"
     "    const int i3 = _CPC_BANK(3);\n") % (8 * segs - 1)),
])
patch(dst + "/cpcheadless.c", [
    ("if (bank < 0 || bank > 7) return NULL;", "if (bank < 0 || bank > %d) return NULL;" % (nbanks - 1)),
])
PY
gcc -O2 -shared -fPIC -o "$dst/libcpcheadless.so" "$dst/cpcheadless.c" -lm
echo "built $dst/libcpcheadless.so"
