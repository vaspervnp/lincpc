# =============================================================================
#  LinCPC - build pipeline (RASM + iDSK)
#
#    make            assemble everything, build dist/lincpc.dsk and the ROMs
#    make dsk        Extended DSK image only
#    make rom        ROM images only
#    make check      list the DSK catalogue and the ROM headers
#    make test       run tests/smoke.lcs against the DSK in the headless emulator
#    make rvm        boot in Retro Virtual Machine with M4 + SYMBiFACE II
#    make clean
#
#  Tools: rasm (assembler), iDSK (disc images). Override with RASM= / IDSK=.
# =============================================================================
RASM   ?= rasm
IDSK   ?= iDSK
PYTHON ?= python3

BUILD  := build
DIST   := dist
DSK    := $(DIST)/lincpc.dsk
SRC    := $(shell find src rootfs -type f)

# system images: name on disc, load address
IMAGES := LCLOW.BIN LCROOT.BIN LCK1.BIN LCK2.BIN LCU1.BIN LCU2.BIN

all: dsk rom

# ---- 1. assemble --------------------------------------------------------------
# One RASM run assembles the kernel core, both kernel banks, both user banks
# and the seed root file system; SAVE directives in src/lincpc.asm write the
# images. tools/fixjr.py reruns RASM, widening JR to JP where RASM reports an
# out-of-range relative jump, until the build is clean.
$(BUILD)/LCLOW.BIN: $(SRC) tools/fixjr.py
	@mkdir -p $(BUILD)
	$(PYTHON) tools/fixjr.py
	$(RASM) src/lincpc.asm -o $(BUILD)/lincpc -s

$(BUILD)/LCLOAD.BIN: src/loader.asm
	@mkdir -p $(BUILD)
	$(RASM) src/loader.asm -o $(BUILD)/loader

# ---- 2. Extended DSK ------------------------------------------------------------
# iDSK -n creates and formats a blank DATA format image; -i imports a file,
# -t 1 = binary with an AMSDOS header, -c = load address, -e = entry point.
dsk: $(DSK)
# LINCPC.BAS is a three line ASCII BASIC program (-t 0) that loads and calls
# the machine code loader, so RUN"LINCPC" keeps the disc ROM initialised.
$(DSK): $(BUILD)/LCLOW.BIN $(BUILD)/LCLOAD.BIN src/boot/LINCPC.BAS
	@mkdir -p $(DIST)
	rm -f $(DSK)
	$(IDSK) $(DSK) -n
	$(IDSK) $(DSK) -i src/boot/LINCPC.BAS -t 0
	$(IDSK) $(DSK) -i $(BUILD)/LCLOAD.BIN -t 1 -c 8000 -e 8000
	$(IDSK) $(DSK) -i $(BUILD)/LCLOW.BIN  -t 1 -c 4000
	$(IDSK) $(DSK) -i $(BUILD)/LCROOT.BIN -t 1 -c 9000
	$(IDSK) $(DSK) -i $(BUILD)/LCK1.BIN   -t 1 -c 4000
	$(IDSK) $(DSK) -i $(BUILD)/LCK2.BIN   -t 1 -c 4000
	$(IDSK) $(DSK) -i $(BUILD)/LCU1.BIN   -t 1 -c 4000
	$(IDSK) $(DSK) -i $(BUILD)/LCU2.BIN   -t 1 -c 4000
	$(IDSK) $(DSK) -l

# ---- 3. ROM images ---------------------------------------------------------------
# src/rom/stub.asm is the RAM part of the ROM boot; src/rom/roms.asm wraps the
# same bank images that go on the disc into five 16K ROMs with CPC headers.
ROMS := $(DIST)/rom/LINCPC.ROM
ROMDSK := $(DIST)/lincpc-rom.dsk
rom: $(ROMS)
$(ROMS): $(BUILD)/LCLOW.BIN src/rom/stub.asm src/rom/roms.asm
	@mkdir -p $(DIST)/rom
	$(RASM) src/rom/stub.asm -o $(BUILD)/romstub
	$(RASM) src/rom/roms.asm -o $(BUILD)/roms
	$(RASM) src/rom/install.asm -o $(BUILD)/rominst
	@ls -l $(DIST)/rom
# A second disc carries the ROM files and ROMINST.BAS, which writes them into
# SYMBiFACE II ROM slots 1-5:  RUN"ROMINST", reset, |LINCPC
	rm -f $(ROMDSK)
	$(IDSK) $(ROMDSK) -n
	$(IDSK) $(ROMDSK) -i src/boot/ROMINST.BAS -t 0
	$(IDSK) $(ROMDSK) -i $(BUILD)/LCROMS.BIN -t 1 -c 8800 -e 8800
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LINCPC.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCK1.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCK2.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCU1.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCU2.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -l

check: $(DSK) $(ROMS)
	$(IDSK) $(DSK) -l
	@for r in $(DIST)/rom/*.ROM; do printf '%-24s ' $$r; od -A n -t x1 -N 8 $$r; done

# tests/smoke.lcs drives the disc image in a headless CPC 6128 emulator
# (tools/cpctest.py; it expects the "cpcemu" Python binding in ~/cpcemu).
test: $(DSK)
	$(PYTHON) tools/cpctest.py run tests/smoke.lcs

rvm: $(DSK)
	tools/rvm.sh run

clean:
	rm -f $(BUILD)/*.BIN $(BUILD)/*.sym $(BUILD)/*.cpr $(BUILD)/*.rom $(BUILD)/*.bin
	rm -rf $(DIST)

.PHONY: all dsk rom check test clean rvm
