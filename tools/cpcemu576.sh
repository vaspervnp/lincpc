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
#     tools/cpcemu576.sh 2m       build/cpcemu2m: four 512K segments (#7Fxx-#7Cxx), 2112K: a
#                                 large machine, as the 4MB board's banking (bits 7-6 of the
#                                 gate array's byte hold the segment, so four at most)
#
# Both have a ROM board too, as a SYMBiFACE II's: cpcemu_set_rom(h, slot, data) puts 16K in an upper
# ROM slot 0-31 (tests/romboot.py boots LinCPC from its ROMs that way). And a printer: what a program
# sends to #EFxx with the strobe is kept (cpcemu_printed), its busy line is the test's (cpcemu_busy: 0
# ready, 1 busy, n > 1: busy after each n bytes until it is asked for again; tests/print.py).
set -e
cd "$(dirname "$0")/.."
src=${CPCEMU_SRC:-$HOME/cpcemu}
dst=build/cpcemu576
segs=1
if [ "$1" = 1m ]; then dst=build/cpcemu1m; segs=2; fi
if [ "$1" = 2m ]; then dst=build/cpcemu2m; segs=4; fi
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
patch(dst + "/chips/systems/cpc.h", [
    ("uint8_t rom_amsdos[0x4000];", "uint8_t rom_amsdos[0x4000];\n    uint8_t* rom_board[32];      /* a ROM board's slots (NULL: the CPC's own) */"),
    ("rom1_ptr = (rom_select == 7) ? sys->rom_amsdos : sys->rom_basic;",
     "rom1_ptr = sys->rom_board[rom_select & 31] ? sys->rom_board[rom_select & 31]\n"
     "                 : (rom_select == 7) ? sys->rom_amsdos : sys->rom_basic;"),
])
patch(dst + "/chips/systems/cpc.h", [
    ("    uint8_t* rom_board[32];", "    uint8_t* prn_buf;           /* a printer: what it got, how many, the strobe as it was, busy */\n"
     "    int prn_n, prn_strobe, prn_busy;\n    uint8_t* rom_board[32];"),
    ("            if (sys->crtc.vs) {\n                ppi_pins |= I8255_PB0;   // VSYNC\n            }\n",
     "            if (sys->crtc.vs) {\n                ppi_pins |= I8255_PB0;   // VSYNC\n            }\n"
     "            if (sys->prn_busy == 1 || (sys->prn_busy > 1 && sys->prn_n >= sys->prn_busy)) {\n"
     "                ppi_pins |= I8255_PB6;\n            }\n"),
    ("        am40010_iorq(&sys->ga, cpu_pins);\n",
     "        am40010_iorq(&sys->ga, cpu_pins);\n"
     "        if ((cpu_pins & (Z80_A12|Z80_WR)) == Z80_WR) {\n"
     "            const uint8_t d = Z80_GET_DATA(cpu_pins);\n"
     "            if ((d & 0x80) && !sys->prn_strobe) {\n"
     "                if (!sys->prn_buf) { sys->prn_buf = malloc(1 << 20); }\n"
     "                if (sys->prn_n < (1 << 20)) { sys->prn_buf[sys->prn_n++] = d & 0x7F; }\n"
     "            }\n"
     "            sys->prn_strobe = d & 0x80;\n"
     "        }\n"),
])
patch(dst + "/cpcheadless.c", [
    ("if (bank < 0 || bank > 7) return NULL;", "if (bank < 0 || bank > %d) return NULL;" % (nbanks - 1)),
])
# SHIFT as a key of its own, code 0x0E (the emulator only presses it with a character): a test holds
# it down while it presses a cursor key (the desktop's selection, tests/deskedit.py)
patch(dst + "/chips/systems/cpc.h", [
    ("kbd_register_key(&sys->kbd, 0x03, 8, 2, 0); // escape",
     "kbd_register_key(&sys->kbd, 0x03, 8, 2, 0); // escape\n"
     "    kbd_register_key(&sys->kbd, 0x0E, 2, 5, 0); // shift alone"),
])
s = open(dst + "/cpcheadless.c").read()
s += """
// a ROM board: 16K into upper ROM slot 0-31
void cpcemu_set_rom(void* h, int slot, const uint8_t* data) {
    cpc_t* sys = &((emu_t*)h)->cpc;
    if (slot < 0 || slot > 31) return;
    if (!sys->rom_board[slot]) sys->rom_board[slot] = malloc(0x4000);
    memcpy(sys->rom_board[slot], data, 0x4000);
}
// the printer: what it got (and nothing is kept of it any more), its busy line
int cpcemu_printed(void* h, uint8_t* out, int max) {
    cpc_t* sys = &((emu_t*)h)->cpc;
    int n = sys->prn_n < max ? sys->prn_n : max;
    if (n) memcpy(out, sys->prn_buf, n);
    sys->prn_n = 0;
    return n;
}
void cpcemu_busy(void* h, int how) { ((emu_t*)h)->cpc.prn_busy = how; }
// the Z80's stack pointer: tools/deskprof.py finds who called a routine of the library by it
uint16_t cpcemu_get_sp(void* h) { return ((emu_t*)h)->cpc.cpu.sp; }
// runs for so long: the lowest stack pointer between lo and hi while the word at cur is proc (tests/stacks.py: how
// deep the stack of one process goes)
uint32_t cpcemu_minsp(void* h, uint32_t us, uint32_t cur, uint32_t proc, uint32_t lo, uint32_t hi) {
    cpc_t* sys = &((emu_t*)h)->cpc;
    uint32_t n = us * 4, low = 65535;
    uint64_t pins = sys->pins;
    for (uint32_t t = 0; t < n; t++) {
        pins = _cpc_tick(sys, pins);
        uint16_t sp = sys->cpu.sp;
        if (sp < low && sp >= lo && sp < hi && z80_opdone(&sys->cpu)
            && (uint16_t)(mem_rd(&sys->mem, (uint16_t)cur) | mem_rd(&sys->mem, (uint16_t)(cur + 1)) << 8) == proc) low = sp;
    }
    sys->pins = pins;
    return low;
}
"""
open(dst + "/cpcheadless.c", "w").write(s)
PY
gcc -O2 -shared -fPIC -o "$dst/libcpcheadless.so" "$dst/cpcheadless.c" -lm
echo "built $dst/libcpcheadless.so"
