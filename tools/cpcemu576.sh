#!/bin/sh
# Build a copy of the headless CPC emulator that has a 512K RAM expansion
# (dk'tronics style: bits 5-3 of the gate array's RAM byte pick one of eight
# 64K blocks), 576K in all. The emulator the tests normally use (~/cpcemu, a
# floooh/chips CPC 6128) is left alone: the copy goes to build/cpcemu576.
#
#     tools/cpcemu576.sh && CPCEMU_DIR=build/cpcemu576 python3 tests/cc.py --native
#
# The compiler that runs inside LinCPC (sdk/cc) needs that memory.
set -e
cd "$(dirname "$0")/.."
src=${CPCEMU_SRC:-$HOME/cpcemu}
dst=build/cpcemu576
[ -f "$src/cpcheadless.c" ] || { echo "cpcemu576: no emulator sources in $src" >&2; exit 1; }
rm -rf "$dst"
mkdir -p "$dst"
cp -r "$src/cpc.py" "$src/cpcheadless.c" "$src/chips" "$src/roms" "$dst/"
python3 - "$dst" <<'PY'
import sys
dst = sys.argv[1]

def patch(path, pairs):
    s = open(path).read()
    for old, new in pairs:
        if s.count(old) != 1:
            sys.exit("cpcemu576: %s does not look as expected (%r)" % (path, old))
        s = s.replace(old, new)
    open(path, "w").write(s)

patch(dst + "/chips/chips/am40010.h", [
    ("uint8_t ram_dirty = (ga->ram_config ^ data) & 7;", "uint8_t ram_dirty = (ga->ram_config ^ data) & 0x3F;"),
    ("ga->ram_config = data & 7;", "ga->ram_config = data & 0x3F;"),
])
patch(dst + "/chips/systems/cpc.h", [
    ("uint8_t ram[8][0x4000];", "uint8_t ram[36][0x4000];"),
    ("    const int i0 = _cpc_ram_config[ram_config_index][0];\n"
     "    const int i1 = _cpc_ram_config[ram_config_index][1];\n"
     "    const int i2 = _cpc_ram_config[ram_config_index][2];\n"
     "    const int i3 = _cpc_ram_config[ram_config_index][3];\n",
     "    /* banks 4-7 come from the 64K block that bits 5-3 select */\n"
     "    const int blk = (CPC_TYPE_6128 == sys->type) ? ((ram_config >> 3) & 7) * 4 : 0;\n"
     "    #define _CPC_BANK(n) (_cpc_ram_config[ram_config_index][n] + (_cpc_ram_config[ram_config_index][n] >= 4 ? blk : 0))\n"
     "    const int i0 = _CPC_BANK(0);\n"
     "    const int i1 = _CPC_BANK(1);\n"
     "    const int i2 = _CPC_BANK(2);\n"
     "    const int i3 = _CPC_BANK(3);\n"),
])
patch(dst + "/cpcheadless.c", [
    ("if (bank < 0 || bank > 7) return NULL;", "if (bank < 0 || bank > 35) return NULL;"),
])
PY
gcc -O2 -shared -fPIC -o "$dst/libcpcheadless.so" "$dst/cpcheadless.c" -lm
echo "built $dst/libcpcheadless.so"
