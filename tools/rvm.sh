#!/bin/sh
# =============================================================================
#  LinCPC - run the disc image in Retro Virtual Machine with the M4 Board and
#  SYMBiFACE II add-ons (https://github.com/vaspervnp/RVM_M4_ADDON and
#  RVM_SYMBiFACEII_ADDON), i.e. with SD storage, TCP/IP, a real-time clock,
#  512K of extra RAM and a PS/2 mouse.
#
#    tools/rvm.sh prepare     write the SD card folder and the machine file
#    tools/rvm.sh run         prepare, then start RVM on the current display
#
#  Everything lives in $RIG (default build/rvm): RIG/lua holds the add-ons
#  (install each with  ./install.sh --lua-dir RIG/lua --no-machine), RIG/home
#  is a private HOME so the user's own RVM configuration is never touched.
#  The M4 runs /AUTOEXEC.BAS from its SD card at power-on; ours enters the
#  disc image (a .dsk on the SD card works like a folder) and runs the loader.
#  In RVM press Alt+M to hand the mouse to the CPC.
# =============================================================================
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
RIG=${RIG:-$ROOT/build/rvm}
DSK=${DSK:-$ROOT/dist/lincpc.dsk}

prepare() {
    [ -f "$DSK" ] || { echo "no $DSK - run make dsk first" >&2; exit 1; }
    mkdir -p "$RIG/sd" "$RIG/machine" "$RIG/home/.config/Retro Virtual Machine v2.x"
    cp "$DSK" "$RIG/sd/LINCPC.DSK"
    # linpk, for root to copy to /usr/bin (as from the boot disc; /etc/motd says how)
    [ -f "$ROOT/build/linpk/LINPK" ] && cp "$ROOT/build/linpk/LINPK" "$RIG/sd/linpk"
    [ -f "$ROOT/build/MORE" ] && cp "$ROOT/build/MORE" "$RIG/sd/more"
    # the packages (make repo), for linpk without the network: linpk -s /mnt/repo/0.9.0 install ...
    # (over the network: tools/linpkd.py on this PC, linpk -s http://127.0.0.1:8080/0.9.0 ...)
    if [ -d "$ROOT/dist/repo" ]; then
        rm -rf "$RIG/sd/repo"
        cp -r "$ROOT/dist/repo" "$RIG/sd/repo"
    fi
    # AUTOEXEC.BAS: 10 |CD,"LINCPC.DSK":RUN"LINCPC"  as a tokenised BASIC
    # program with an AMSDOS header (what the M4 ROM expects to RUN at boot)
    python3 - "$RIG/sd/AUTOEXEC.BAS" <<'PY'
import sys
line = bytes([0x7C, 0x00]) + b"C" + bytes([ord("D") | 0x80]) + b',"LINCPC.DSK"' \
     + bytes([0x01, 0xCA]) + b'"LINCPC"' + b"\0"
prog = bytes([len(line) + 4, 0, 10, 0]) + line + b"\0\0"
h = bytearray(128)
h[1:12] = b"AUTOEXECBAS"
h[18] = 0                                   # BASIC
h[21:23] = (0x0170).to_bytes(2, "little")   # load address
h[24:26] = len(prog).to_bytes(2, "little")
h[64:67] = len(prog).to_bytes(3, "little")
h[67:69] = (sum(h[:67]) & 0xFFFF).to_bytes(2, "little")
open(sys.argv[1], "wb").write(bytes(h) + prog)
PY
    cat > "$RIG/machine/LinCPC.rvm" <<MACHINE
{
  class : 'rvm.machine.amstradcpc.symbiface2.cpc6128',
  devices : {
    {
      class : 'rvm.machine.amstradcpc.devices.misc.m4',
      sd : '$RIG/sd',
      log : '$RIG/m4.log',
      wifi : true,
      netName : 'LINCPC'
    },
    {
      class : 'rvm.machine.amstradcpc.devices.misc.symbiface2',
      mouse : true,
      ram : true
    }
  }
}
MACHINE
    printf "{\n  '%s'\n}\n" "$RIG/machine/LinCPC.rvm" \
        > "$RIG/home/.config/Retro Virtual Machine v2.x/machines.lson"
    echo "SD card folder: $RIG/sd"
    echo "machine file:   $RIG/machine/LinCPC.rvm"
}

case "${1:-run}" in
prepare) prepare ;;
run)
    prepare
    [ -d "$RIG/lua/rvm" ] || { echo "add-ons missing in $RIG/lua (see the header of this script)" >&2; exit 1; }
    cd "$RIG/lua"
    # RVM needs DESKTOP_SESSION; software GL keeps it working under WSL / Xvfb
    HOME="$RIG/home" DESKTOP_SESSION=${DESKTOP_SESSION:-ubuntu} WAYLAND_DISPLAY= \
        LIBGL_ALWAYS_SOFTWARE=1 exec RetroVirtualMachine -nc
    ;;
*) echo "usage: $0 [prepare|run]" >&2; exit 2 ;;
esac
