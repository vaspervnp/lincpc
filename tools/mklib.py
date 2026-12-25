#!/usr/bin/env python3
"""Build the C library file that the compiler on the CPC links programs with.

    tools/mklib.py [-o build/libc.lib]

cc (sdk/cc) cannot assemble or pick functions out of a library: it puts the
whole library, linked once here, in front of every program. The file holds

    +0   "LL", 1
    +3   the number of routines that compiled code calls (HELPERS)
    +4   the size of the library's code
    +6   the number of addresses in it that the loader adjusts
    +8   the number of names
    +10  where the address of main() goes (the operand of crt0's call)
    +12  the size of the table of names in bytes
    +14  0
    +16  the addresses of the routines, in the order of HELPERS (cc2.c: H_...)
         the code: crt0.asm and all of libc.asm, assembled at 0
         the addresses to adjust (offsets of 16 bit words)
         the names: length, text, address - C names without their underscore

--parts makes the one that is in front of every part of a program that is larger than
a bank: the kind (+2) is 2; +14 is the number of addresses that point into the private
memory, which follow the others; behind the routines' addresses are the places of the
part's number and of the number of parts (in __trace), and the size of the library's
variables, which lie in front of the names as they start.
"""
import argparse, os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "sdk", "lib")
DELTA = 0x2301

# in the order of the enum in sdk/cc/cc2.c
HELPERS = ["__enter", "__rev", "__neg", "__not", "__eq", "__ne", "__lt", "__gt", "__le", "__ge",
           "__shl", "__sar", "__mul", "__sdiv", "__ult", "__ugt", "__ule", "__uge", "__shr", "__div",
           "__jphl"]
# routines that the code of lcc.py calls and the code of cc never does: they stay out of the file, since
# every program cc builds carries all of it
PC_ONLY = ["__leave1", "__leave2", "__leave3", "__leave4", "__leaven", "__enter0", "_div64",
           "_ptrace",                   # (a debugger is built on the PC: no room for it in every program of cc)
           "_gfx_open", "_gfx_close", "_gfx_inks", "_gfx_keys", "_gfx_scroll", "_gfx_wait", "_gfx_press", "_gfx_state",
           "_gfx_blit", "_gfx_blitm", "_gfx_save", "_gfx_fill", "_gfx_copy", "__gfxp", "__gfx4",     # (nor for games)
           "_lang_sys",                 # (only lang loads the language module)
           "_rerun",                    # (only Mail's window starts mail over)
           "_romread",                  # (only cpkrom reads the ROMs)
           "_setnice",                  # (only Apps lowers cpk's priority)
           "_desk_sys", "_desk_call", "_gfx_mouse",   # (nor the desktop's module and the mouse)
           "_ptyopen", "_ptyclose", "_ptyread", "_waitpid",     # (nor its terminal)
           "_snd_play", "_snd_stop", "_snd_busy", "_snd_close", "__sndc",
           "_fe_mula", "_fe_sqra", "_fe_mulxa", "_fe_mulwa", "__femul", "_fe_adda", "_fe_suba", "__fe3",  # (nor for the cryptography of an sshd)
           "_sha256_blka", "_sha512_blka", "_aes128_blka", "_aes128_ctra", "__aesblk", "_ghash_mula", "_ghash_mul8a",
           "_ghash8_blocksa", "__g8mul",
           "_gfx_scene", "_gfx_glyphs", "_gfx_unrle",  # (nor for LinCPC.Graphics' scenes, fonts, pictures)
           "__cse1", "__cse2", "__cse4", "__cse8", "__csch", "__cslat", "__csladd"]  # (nor for C#: they call its runtime)
# what cc1 calls for cout and cin (sdk/cc/cc0.c: first[])
STREAMS = ["__pstr", "__pint", "__puns", "__phex", "__putc", "__flush", "__cin_i", "__cin_s"]


def assemble(src, org, tmp, tag):
    out = os.path.join(tmp, tag)
    r = subprocess.run(["rasm", src, "-DLX_ORG=%d" % org, "-o", out, "-s",
                        "-I" + LIB + os.sep, "-I" + os.path.join(ROOT, "sdk", "include") + os.sep],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode != 0 or not os.path.exists(out + ".bin"):
        sys.stderr.write(r.stdout)
        sys.exit("mklib: the assembler failed")
    return open(out + ".bin", "rb").read(), out + ".sym"


PARTS_DATA = """
        org LX_DORG
__data: dw 0,0
__arg0: db "prog",0
_errno: dw 0
__seed: dw 12345
__ofd:  db 1
__brk:  dw 0
__argv: ds 26
__olen: db 0
__obuf: ds 64
__prec: ds 32
_main   equ __data
__dimg  equ LX_ORG
__dzero equ __data
__dend  equ __data
"""


def build_parts(whole, names, tmp):
    """The library for a program in several parts: its variables are in private memory (the 4 bytes of the
    far stack, then PARTS_DATA, then the records of the 8 parts), and cc2 fills in what crt0.asm starts with."""
    text = "CC_LIB  equ 1\nLX_CMP1 equ 1\n" + PARTS_DATA \
        + '        include "crt0.asm"\n        include "%s"\n__cend:\n' % whole \
        + '        save "c.bin",LX_ORG,__cend-LX_ORG\n        save "d.bin",__data+4,__prec-__data-4\n'
    out = []
    for tag, org, dorg, part, parts in (("p", 0, 0x8000, 0, 8), ("q", DELTA, 0x8000, 0, 8), ("r", 0, 0x8000 + DELTA, 0, 8),
                                        ("s", 0, 0x8000, 1, 8), ("t", 0, 0x8000, 0, 7)):
        d = os.path.join(tmp, tag)
        os.mkdir(d)
        open(os.path.join(d, "lib.asm"), "w").write(text)
        r = subprocess.run(["rasm", "lib.asm", "-o", "out", "-s", "-DLX_PARTS=1", "-DLX_ORG=%d" % org,
                            "-DLX_DORG=%d" % dorg, "-DLX_PART=%d" % part, "-DLX_NPARTS=%d" % parts,
                            "-I" + LIB + os.sep, "-I" + os.path.join(ROOT, "sdk", "include") + os.sep],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=d)
        if r.returncode != 0:
            sys.stderr.write(r.stdout)
            sys.exit("mklib: the assembler failed")
        out.append([open(os.path.join(d, f), "rb").read() for f in ("c.bin", "d.bin")])
    sym = symbols(os.path.join(tmp, "p", "out.sym"))
    a, data = out[0]
    if any(o[1] != data or len(o[0]) != len(a) for o in out[1:]):
        sys.exit("mklib: the parts' library is not the same everywhere")
    rel, drel = relocations(a, out[1][0]), relocations(a, out[2][0])
    ops = [[i for i in range(len(a)) if a[i] != o[0][i]] for o in out[3:]]
    if [len(o) for o in ops] != [1, 1] or ops[0] > ops[1]:
        sys.exit("mklib: __trace does not name its part as cc2 expects: %r" % ops)
    # what cc2.c fills in: ld hl,__dimg / ld de,__data / ld bc,size / ldir ... ld bc,zeroes / ldir / ld hl,__dend
    if [a[i] for i in (1, 4, 7, 10, 17, 20, 22)] != [0x21, 0x11, 0x01, 0xED, 0x01, 0xED, 0x21] or 2 not in rel or 23 not in drel:
        sys.exit("mklib: crt0.asm does not begin as cc2.c expects")
    a = bytearray(a)
    for r in drel:                      # (offsets into private memory)
        v = (a[r] | a[r + 1] << 8) - 0x8000
        a[r:r + 2] = (v & 0xFFFF).to_bytes(2, "little")
    return bytes(a), rel, drel, sym, ops[0][0], ops[1][0], data


def symbols(path):
    sym = {}
    for line in open(path):
        parts = line.split()
        if len(parts) >= 2 and parts[1].startswith("#"):
            sym[parts[0].upper()] = int(parts[1][1:], 16)
    return sym


def relocations(a, b):
    """The offsets of the words that are DELTA apart in two assemblies."""
    if len(a) != len(b):
        sys.exit("mklib: the two assemblies differ in length")
    out, i = [], 0
    while i < len(a):
        if a[i] == b[i]:
            i += 1
            continue
        if i + 1 >= len(a) or ((b[i] | b[i + 1] << 8) - (a[i] | a[i + 1] << 8)) & 0xFFFF != DELTA:
            sys.exit("mklib: offset %d holds part of an address" % i)
        out.append(i)
        i += 2
    return out


def build(parts=False):
    libc = open(os.path.join(LIB, "libc.asm")).read()
    crt0 = open(os.path.join(LIB, "crt0.asm")).read()
    # every function, used or not - but for what only the compiler on the PC makes use of
    whole = re.sub(r"(?m)^ifused\s+(%s)\b" % "|".join(PC_ONLY), "if 0", libc)
    whole = re.sub(r"(?m)^ifused\s+\w+", "if 1", whole)
    names = {}                  # RASM writes symbols in capitals: the real spelling
    for m in re.finditer(r"(?m)^(_\w+):", crt0 + "\n" + libc):
        names[m.group(1).upper()] = m.group(1)
    with tempfile.TemporaryDirectory() as tmp:
        open(os.path.join(tmp, "libcall.asm"), "w").write(whole)
        src = os.path.join(tmp, "lib.asm")
        open(src, "w").write('_main   equ 0\nCC_LIB  equ 1\nLX_CMP1 equ 1\n        include "crt0.asm"\n        include "%s"\n'
                             % os.path.join(tmp, "libcall.asm"))
        if parts:
            a, relocs, drel, sym, op1, op2, data = build_parts(os.path.join(tmp, "libcall.asm"), names, tmp)
        else:
            a, symfile = assemble(src, 0, tmp, "a")
            sym = symbols(symfile)
            relocs = relocations(a, assemble(src, DELTA, tmp, "b")[0])
            drel = []
    for h in HELPERS + STREAMS + ["__callmain"]:
        if h.upper() not in sym:
            sys.exit("mklib: the library has no %s" % h)
    exports = b""
    count = 0
    for upper, name in sorted(names.items()):
        if upper not in sym or name in ("_start", "_main"):
            continue
        if not (re.match(r"_[a-z]", name) or name in STREAMS):
            continue            # the library's own business
        short = name[1:].encode()
        exports += bytes([len(short)]) + short + sym[upper].to_bytes(2, "little")
        count += 1
    w = lambda v: v.to_bytes(2, "little")
    head = b"LL" + bytes([2 if parts else 1, len(HELPERS)]) + w(len(a)) + w(len(relocs)) + w(count) \
        + w(sym["__CALLMAIN"] + 1) + w(len(exports)) + w(len(drel)) + b"".join(w(sym[h.upper()]) for h in HELPERS)
    if parts:
        head += w(op1) + w(op2) + w(len(data))
    out = head + a + b"".join(w(r) for r in relocs + drel) + (data if parts else b"") + exports
    return out, len(a), len(relocs) + len(drel), count


def main():
    ap = argparse.ArgumentParser(description="build the library file of the LinCPC C compiler")
    ap.add_argument("-o", "--output", default=os.path.join(ROOT, "build", "libc.lib"))
    ap.add_argument("--parts", action="store_true", help="the one for programs in several parts (LIBCP.LIB)")
    args = ap.parse_args()
    data, code, nrel, count = build(args.parts)
    open(args.output, "wb").write(data)
    print("%s: %d bytes (library %d, %d relocations, %d names)" % (args.output, len(data), code, nrel, count))


if __name__ == "__main__":
    main()
