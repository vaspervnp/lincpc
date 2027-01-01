#!/bin/sh
# =============================================================================
#  LinCPC - a folder for Windows with the 1984 emulator, ready to run LinCPC
#  with the hardware it uses (plan item 50):
#
#    a CPC 6128 with 576K (the SYMBiFACE II's 512K; MEMORY=4160 for the 4MB
#    of a Yarek board, which needs the 1985 fork of 1984), the M4 Board (SD card
#    folder, TCP/IP), the SYMBiFACE II's real-time clock and PS/2 mouse,
#    and the ROM board with LinCPC's five ROMs in slots 1-5, cpk's two in 8 and 9.
#
#    tools/mk1984.sh /path/to/1984          (or EMU1984=/path/to/1984)
#    MEMORY=4160 tools/mk1984.sh /path/to/1985-build
#
#  The path is a folder with the Windows build of 1984: 1984.exe, its DLLs
#  and roms/ (OS_6128.ROM, BASIC_1.1.ROM, AMSDOS.ROM, M4ROM.ROM). It is only
#  read. The result is $OUT (default dist/lincpc-1984) and the same as a zip:
#
#    LinCPC.bat          LinCPC from the ROMs: |LINCPC, about 20 seconds (the boot
#                        disc in drive A all the same, as /media/fd0)
#    LinCPC-disc.bat     LinCPC from the floppy disks/lincpc.dsk: RUN"LINCPC"
#    disks/              lincpc.dsk and the package discs that make built
#    rom/                LINCPC.ROM LCK1 LCK2 LCU1 LCU2, LCP1 LCP2 LCP3 (cpk)
#    sd/                 the M4's SD card (/mnt in LinCPC): cpk itself, the
#                        packages for cpk -s /mnt/repo/0.9.0, the discs' files
#    1984.exe ... roms/  the emulator
#    README.txt
#
#  Each .bat writes lincpc.conf beside it first (the M4's SD folder must be
#  an absolute path), so the folder can be moved anywhere; 1984's own
#  configuration in %APPDATA% is not used or changed. Arguments after the
#  .bat go to 1984.exe (say --headless --screenshot-at=1000:shot.ppm).
# =============================================================================
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
EMU=${1:-$EMU1984}
OUT=${OUT:-$ROOT/dist/lincpc-1984}
MEMORY=${MEMORY:-576}
case $MEMORY in
    576) RAMTXT="576K of RAM        the SYMBiFACE II's 512K expansion" ;;
    *)   RAMTXT="${MEMORY}K of RAM       $((MEMORY - 64))K of expansion (Yarek's 4MB board's banking)" ;;
esac
DIST=$ROOT/dist

[ -n "$EMU" ] || { echo "usage: $0 /path/to/1984   (the folder with 1984.exe)" >&2; exit 2; }
[ -f "$EMU/1984.exe" ] || { echo "no 1984.exe in $EMU" >&2; exit 1; }
for f in OS_6128.ROM BASIC_1.1.ROM AMSDOS.ROM M4ROM.ROM; do
    [ -f "$EMU/roms/$f" ] || { echo "no roms/$f in $EMU" >&2; exit 1; }
done
[ -f "$DIST/lincpc.dsk" ] && [ -f "$ROOT/build/cpk/CPK" ] && [ -f "$ROOT/build/MORE" ] || { echo "no dist/lincpc.dsk - run make dsk first" >&2; exit 1; }
for f in LINCPC LCK1 LCK2 LCU1 LCU2 LCP1 LCP2 LCP3; do
    [ -f "$DIST/rom/$f.ROM" ] || { echo "no dist/rom/$f.ROM - run make rom first" >&2; exit 1; }
done

rm -rf "$OUT"
mkdir -p "$OUT/roms" "$OUT/rom" "$OUT/disks" "$OUT/sd"

# the emulator: the program, the DLLs beside it, the CPC 6128's ROMs and the M4's
cp "$EMU/1984.exe" "$OUT/"
for f in "$EMU"/*.dll; do [ -f "$f" ] && cp "$f" "$OUT/"; done
for f in OS_6128.ROM BASIC_1.1.ROM AMSDOS.ROM M4ROM.ROM; do cp "$EMU/roms/$f" "$OUT/roms/"; done

# LinCPC: the ROMs, the discs, the SD card
for f in LINCPC LCK1 LCK2 LCU1 LCU2 LCP1 LCP2 LCP3; do cp "$DIST/rom/$f.ROM" "$OUT/rom/"; done
for f in "$DIST"/lincpc*.dsk; do cp "$f" "$OUT/disks/"; done
[ -d "$DIST/repo" ] && cp -r "$DIST/repo" "$OUT/sd/repo"
cp "$ROOT/build/cpk/CPK" "$OUT/sd/cpk"     # (for the disc boot: the ROM boot has it from LCP1 to LCP3)
cp "$ROOT/build/MORE" "$OUT/sd/more"             # (more, the same way)
if [ -d "$DIST/sd" ]; then
    for d in "$DIST"/sd/*; do [ -e "$d" ] && cp -r "$d" "$OUT/sd/"; done
fi
# HellenDB's kit on the card, from this build (a copy kept in dist/sd once went stale): the
# program is two files, HELLENDB and HELLENDB.1, and both go to /usr/bin
if [ -f "$ROOT/build/hdb/HELLENDB" ] && [ -f "$ROOT/build/SERVICE" ]; then
    mkdir -p "$OUT/sd/hdb"
    rm -f "$OUT/sd/hdb/hellendb" "$OUT/sd/hdb/hellendb.1"
    cp "$ROOT/build/hdb/HELLENDB" "$OUT/sd/hdb/hellendb"
    [ -f "$ROOT/build/hdb/HELLENDB.1" ] && cp "$ROOT/build/hdb/HELLENDB.1" "$OUT/sd/hdb/hellendb.1"
    cp "$ROOT/build/SERVICE" "$OUT/sd/hdb/service"
    cp "$ROOT/tests/hdb/shop.sql" "$OUT/sd/hdb/shop.sql"
    {
        echo "# Install HellenDB, the database. As root:"
        echo "#     mount /mnt"
        echo "#     sh /mnt/hdb/hdbinst.sh"
        echo "# Then: hellendb (statements at the keyboard), or"
        echo "# service hellendb start (answers clients on port 3306)."
        echo "cp /mnt/hdb/hellendb /usr/bin/hellendb"
        if [ -f "$OUT/sd/hdb/hellendb.1" ]; then
            echo "cp /mnt/hdb/hellendb.1 /usr/bin/hellendb.1"
            echo "chmod 755 /usr/bin/hellendb.1"
        fi
        echo "cp /mnt/hdb/service /usr/bin/service"
        echo "chmod 755 /usr/bin/hellendb /usr/bin/service"
        echo "echo HellenDB is installed: hellendb, or service hellendb start"
        echo "exit"
    } > "$OUT/sd/hdb/hdbinst.sh"
fi

# mail's TLS bridge (plan item 81): runs on this PC beside the emulator
cp "$ROOT/tools/mailbridge.py" "$OUT/mailbridge.py"

# the configuration both launchers write: the hardware LinCPC uses
crlf() { sed 's/$/\r/'; }
conf() {
    sed "s/@MEMORY@/$MEMORY/" <<'BAT'
cd /d "%~dp0"
> lincpc.conf echo # written by %~nx0 at every start: edit the .bat, not this
>> lincpc.conf echo [machine]
>> lincpc.conf echo model=6128
>> lincpc.conf echo memory=@MEMORY@
>> lincpc.conf echo [hardware]
>> lincpc.conf echo mx4=true
>> lincpc.conf echo rom_board=true
>> lincpc.conf echo m4=true
>> lincpc.conf echo m4_path=%~dp0sd
>> lincpc.conf echo rtc=true
>> lincpc.conf echo symbiface_mouse=true
>> lincpc.conf echo [display]
>> lincpc.conf echo scale=2
BAT
}

{
    printf '%s\n' '@echo off'
    printf '%s\n' "rem LinCPC in 1984: from the ROMs in slots 1-5 and 8-10 (|LINCPC), the boot disc in drive A for /media/fd0. CPC 6128, ${MEMORY}K, M4 (sd), SYMBiFACE II RTC and mouse"
    conf
    printf '%s\n' 'start "" 1984.exe --config="%~dp0lincpc.conf" --rom-slot=1:"%~dp0rom\LINCPC.ROM" --rom-slot=2:"%~dp0rom\LCK1.ROM" --rom-slot=3:"%~dp0rom\LCK2.ROM" --rom-slot=4:"%~dp0rom\LCU1.ROM" --rom-slot=5:"%~dp0rom\LCU2.ROM" --rom-slot=8:"%~dp0rom\LCP1.ROM" --rom-slot=9:"%~dp0rom\LCP2.ROM" --rom-slot=10:"%~dp0rom\LCP3.ROM" --disk-a="%~dp0disks\lincpc.dsk" --paste="|lincpc\n" %*'
} | crlf > "$OUT/LinCPC.bat"

{
    printf '%s\n' '@echo off'
    printf '%s\n' 'rem LinCPC in 1984: from the floppy disks\lincpc.dsk in drive A (RUN"LINCPC"); the same hardware'
    conf
    printf '%s\n' 'start "" 1984.exe --config="%~dp0lincpc.conf" --disk-a="%~dp0disks\lincpc.dsk" --paste="|disc\nrun\"lincpc\n" %*'
} | crlf > "$OUT/LinCPC-disc.bat"

sed "s/@RAM@/$RAMTXT/" <<'TXT' | crlf > "$OUT/README.txt"
LinCPC in the 1984 emulator
===========================

Double-click LinCPC.bat. The emulator starts a CPC 6128 and types |LINCPC;
LinCPC boots from its ROMs in about 20 seconds and asks for a login.
The boot disc is in drive A all the same: /media/fd0 in LinCPC.
LinCPC-disc.bat boots the same system from the floppy disks\lincpc.dsk instead
(slower, as a CPC without the ROMs would).

The emulated hardware, what LinCPC finds at boot:

  @RAM@
  M4 Board           its SD card is the folder sd\ here, /mnt in LinCPC;
                     TCP/IP goes through this PC's network; a service in
                     LinCPC (telnetd, service hellendb start, nc -l) listens
                     on that port of this PC (Windows may ask once whether
                     1984.exe may be reached from the network)
  SYMBiFACE II      real-time clock (the date is the PC's) and PS/2 mouse
  ROM board          LinCPC's five ROMs in slots 1-5, cpk's two in 8 and 9
                     (rom\)

Accounts:  root / lincpc     cpc / amstrad (may use sudo)     guest / guest

cpk, the package manager, comes from its two ROMs: at the first boot from
them LinCPC writes it to /usr/bin/cpk (on the card), so  cpk update  works at
once. Booted from the disc (LinCPC-disc.bat) it is not installed at first;
once, as root (or with sudo as cpc):
  mount /mnt
  cp /mnt/cpk /usr/bin; chmod 755 /usr/bin/cpk
(cpk was called linpk until 15 December 2026: a system with linpk gets cpk
with  linpk -s /mnt/repo/0.9.0 upgrade , and cpk takes over from it.)
/usr and /home are the SD card's folders sd\usr and sd\home (mounted at
boot): what is installed in /usr and what users keep at home stays on the
card and takes no memory. A user's home is made there at the first login.
more (a screen at a time: ps | more) comes the same way:
  cp /mnt/more /usr/bin; chmod 755 /usr/bin/more
Owners and modes on the card are kept in a PERM.SAV in each folder of it
(LinCPC's ls does not show them).

Saving: about ten seconds after something changes LinCPC saves the rest of
its file system to sd\LINCPC.SAV, and stands still meanwhile (about 5
seconds for each 100K it holds). A file STOP.SAV in sd\ stops that: then
only sync (or shutdown, reboot) saves.

Packages without the network, from the SD card:
  cpk -s /mnt/repo/0.9.0 install <package>
or from a package disc: put one of disks\lincpc-*.dsk in drive A from 1984's
menu, then  cpk -s /media/fd0 install <package>.

Email: as root, cpk install mail (or cpk -s /mnt/repo/0.9.0 install mail).
Mail between LinCPC's users works at once (mail -s "Hi" cpc < file, or mail).

Web pages over https, maps, and a real mailbox (Gmail, Outlook ...) come by
LinCPC Bridge, a program on this PC (lincpc-bridge-setup.exe, or the folder
bridge in LinCPC's source). When it runs, in LinCPC, once, as root:
  cpk install bridge
  bridge 127.0.0.1
For mail alone, with Python 3:  python mailbridge.py gmail
Then press a in LinCPC's mail: the bridge's PC 127.0.0.1, its ports 1143 and
1025, and an app password of the mail service.

The settings are in lincpc.conf, which each .bat writes again at every start
(so the folder can be moved); change them in the .bat. Anything after the .bat's
name goes to 1984.exe as it is. 1984's own settings (in %APPDATA%\1984) are
not used or changed.
TXT

( cd "$(dirname "$OUT")" && rm -f "$(basename "$OUT").zip" && \
  python3 -c "import shutil,sys; shutil.make_archive(sys.argv[1], 'zip', '.', sys.argv[1])" "$(basename "$OUT")" )
echo "folder: $OUT"
echo "zip:    $OUT.zip"
