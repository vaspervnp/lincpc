#!/usr/bin/env python3
"""mkmapfont - the desktop's two fonts for the maps that the web site draws (plan item 225).

    python3 tools/mkmapfont.py bridge/LinCPC.Bridge/Map/MapFonts.cs

The site is built without Python, so what this writes is kept with its sources: run it again after a change
of mkfont4.py or mkfont8.py (tests/web.py says when they differ).
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mkfont4, mkfont8


def text():
    small = [sum(4 >> i for i, p in enumerate(r) if p == "#") for g in [mkfont4.G[chr(c)] for c in range(32, 127)] + mkfont4.GREEK for r in g]
    large = [int(r.replace("#", "1").replace(".", "0"), 2) for g in mkfont8.glyphs() for r in g]
    greek = mkfont8.NAMES.replace("\u03a2", ".")
    out = ["namespace LinCPC.Bridge.Map;", "",
           "/// <summary>The desktop's fonts, made by tools/mkmapfont.py: do not edit. A letter is eight rows, its left pixel the highest bit.</summary>",
           "static class MapFonts", "{",
           "    /// <summary>The Greek letters, behind the 95 of ASCII (the dot is no letter).</summary>",
           '    public const string Greek = "%s";' % greek]
    for name, bits, data in (("Small", 3, small), ("Large", 7, large)):
        out += ["", "    /// <summary>%d pixels wide.</summary>" % bits, "    public static readonly byte[] %s =" % name, "    ["]
        for i in range(0, len(data), 32):
            out.append("        " + ", ".join("%d" % v for v in data[i:i + 32]) + ",")
        out.append("    ];")
    return "\n".join(out + ["}", ""])


if __name__ == "__main__":
    open(sys.argv[1], "w", encoding="utf-8").write(text())
