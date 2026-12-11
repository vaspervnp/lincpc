#!/usr/bin/env python3
"""Assemble; turn every 'jr' that RASM reports as out of range into 'jp'.
Repeats until the assembly has no range errors left."""
import re, subprocess, sys
ansi = re.compile(r'\x1b\[[0-9;]*m')
for _ in range(30):
    out = ansi.sub('', subprocess.run(['rasm', 'src/lincpc.asm', '-o', 'build/lincpc', '-s'],
                                      capture_output=True, text=True).stdout)
    errs = re.findall(r'\[([^\]:]+):(\d+)\] relative offset -?\d+ too far', out)
    if not errs:
        print(out)
        break
    byfile = {}
    for f, n in errs:
        byfile.setdefault(f, set()).add(int(n))
    for f, lines in byfile.items():
        src = open(f).read().split('\n')
        for n in lines:
            l = src[n - 1]
            if re.search(r'\bdjnz\b', l):
                print('djnz out of range:', f, n, l); sys.exit(1)
            src[n - 1] = re.sub(r'\bjr\b', 'jp', l, count=1)
        open(f, 'w').write('\n'.join(src))
    print('fixed', len(errs), 'jumps')
