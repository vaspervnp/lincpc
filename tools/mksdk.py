#!/usr/bin/env python3
"""Write the SDK's constant files from src/defs.asm, so that programs built
outside the system image use the same numbers as the kernel.

    tools/mksdk.py        writes sdk/include/lincpc.inc (assembler)
                          and sdk/include/lincpc.h      (C / C++)
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WANT = re.compile(r"^(NR_\w+|O_\w+|E[A-Z0-9]+|SIG[A-Z]+|S_IF\w+|WNOHANG|WUNTRACED|"
                  r"TIOC\w+|SIOC\w+|TL_\w+|SI_\w+|PT_\w+|GFX_\w+|SND_\w+|HZ|COOKED|U_\w+|UY_\w+)\s+equ\s+([^;]+?)\s*(?:;\s*(.*))?$")

def value(text, known):
    text = text.strip().replace("#", "0x")
    for name, val in known.items():
        text = re.sub(r"\b%s\b" % name, str(val), text)
    try:
        return int(eval(text, {"__builtins__": {}}))
    except Exception:
        return None

def main():
    known, rows = {}, []
    for line in open(os.path.join(ROOT, "src", "defs.asm")):
        m = WANT.match(line)
        if not m:
            continue
        name, expr, note = m.group(1), m.group(2), m.group(3) or ""
        val = value(expr, known)
        if val is None:
            continue
        known[name] = val
        rows.append((name, val, note))
    inc = ["; LinCPC SDK - the kernel's numbers (written by tools/mksdk.py from",
           "; src/defs.asm: do not edit)", ""]
    hdr = ["/* LinCPC SDK - the kernel's numbers (written by tools/mksdk.py from",
           "   src/defs.asm: do not edit) */", "#ifndef LINCPC_H", "#define LINCPC_H", ""]
    for name, val, note in rows:
        inc.append("%-15s equ %-6d%s" % (name, val, ("  ; " + note) if note else ""))
        if name.startswith("U"):
            continue                # the layout of a process area: the library's business
        num = "%-6d" % val if val < 32768 else "0x%04X" % val     # (above that a C compiler makes a long of a decimal number)
        hdr.append("#define %-15s %s%s" % (name, num, ("  /* " + note + " */") if note else ""))
    inc += ["", "macro SYS nr", "        rst #08", "        db {nr}", "mend", ""]
    hdr += ["", "#endif", ""]
    out = os.path.join(ROOT, "sdk", "include")
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, "lincpc.inc"), "w").write("\n".join(inc))
    open(os.path.join(out, "lincpc.h"), "w").write("\n".join(hdr))
    print("%d constants -> sdk/include/lincpc.inc, lincpc.h" % len(rows))

if __name__ == "__main__":
    main()
