#!/usr/bin/env python3
"""packbridge - the published LinCPC Bridge and its README as one file for a system (tools/mkbridge.sh runs it)

    python3 tools/packbridge.py DIRECTORY README OUTDIR NAME

NAME.zip for Windows (win- in the name), else NAME.tar.gz, where the program may be run and nobody of this PC is named
as the owner of a file. All lies in the directory NAME.
"""
import os, sys, tarfile, zipfile


def main(folder, readme, out, name):
    files = [(readme, "README.txt")]
    for at, _, names in os.walk(folder):
        files += [(os.path.join(at, n), os.path.relpath(os.path.join(at, n), folder)) for n in names]
    files.sort(key=lambda f: f[1])
    if "win-" in name:
        to = os.path.join(out, name + ".zip")
        with zipfile.ZipFile(to, "w", zipfile.ZIP_DEFLATED) as z:
            for src, inside in files:
                z.write(src, name + "/" + inside)
    else:
        def nobody(t):
            t.uid = t.gid = 0
            t.uname = t.gname = ""
            t.mode = 0o755 if os.path.basename(t.name) == "lincpc-bridge" else 0o644
            return t
        to = os.path.join(out, name + ".tar.gz")
        with tarfile.open(to, "w:gz") as z:
            for src, inside in files:
                z.add(src, name + "/" + inside, filter=nobody)
    print("%s: %.1f MB, %s" % (to, os.path.getsize(to) / 1e6, ", ".join(f[1] for f in files)))


if __name__ == "__main__":
    main(*sys.argv[1:])
