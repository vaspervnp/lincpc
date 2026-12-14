#!/usr/bin/env python3
"""vrouves.py - the data of Let's Go for Vrouves, for its C# port (sdk/vrouves, plan item 47).

    tools/vrouves.py [../VrouvesCPC] [-o sdk/vrouves]

The game is the user's tower defence for the Amstrad CPC, in Z80 assembly: VrouvesCPC. Everything
it draws, says and plays is made by its own generator (tools/gen_assets.py, with art.py, font.py and
texts.py); this tool takes it from there, by the same functions, and writes it as files the C#
port reads when it runs, and C# constants for the names:

    data/VROUVES.DAT    pens, the font (8 lines a glyph), the sprites, the texts the game says, sound
                        and music
    data/STAGEnn.DAT    a stage: its tiles (numbers in TILES.DAT) and map, cells, sacks, flag,
                        defenders, roads, waves, and its three texts in both languages (nn = 01 .. 20)
    data/TILES.DAT      the tiles of all the stages, each once (48 bytes: 4 bytes by 12 lines)
    data/TITLE.DAT      what only the title pages need: their texts, the default high scores, the
                        picture of the village
    data/ENDING.DAT     the wedding feast after the last stage: its inks, its 200 lines
    Gen.cs              the numbers of the sprites, texts, sounds and glyphs, as constants

The files are committed: lincpc builds without VrouvesCPC. A file is "VRV" and a version byte,
the number of sections, a table of (offset, length) words, then the sections.
"""
import argparse, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def load(src):
    sys.dont_write_bytecode = True      # (nothing is written into VrouvesCPC)
    sys.path.insert(0, os.path.join(src, "tools"))
    import gen_assets, art, font, texts
    return gen_assets, art, font, texts


# the gate array's colour numbers -> the firmware's (LinCPC.Graphics.Colour)
HW_TO_FW = [13, 13, 19, 25, 1, 7, 10, 16, 7, 25, 24, 26, 6, 8, 15, 17,
            1, 19, 18, 20, 0, 2, 9, 11, 4, 22, 21, 23, 3, 5, 12, 14]


def pack(sections):
    """VRV1, the count, (offset, length) words, the sections."""
    head = 4 + 1 + 4 * len(sections)
    out = bytearray(b"VRV1") + bytes([len(sections)])
    off = head
    for s in sections:
        out += struct.pack("<HH", off, len(s))
        off += len(s)
    for s in sections:
        out += bytes(s)
    assert len(out) < 65536
    return bytes(out)


def notes(entries):
    """(period, noise, volume, frames) -> LinCPC.Audio notes, 6 bytes each (Sound.SetNote)."""
    out = bytearray()
    for period, noise, volume, frames in entries:
        while frames > 0:
            n = min(frames, 255)
            out += struct.pack("<HBBBb", period, noise, volume & 15, n, 0)
            frames -= n
    return out


def merge(frames):
    """A sound effect, frame by frame, as notes: equal frames that follow each other are one note."""
    out = []
    for period, noise, volume in frames:
        if out and out[-1][:3] == (period, noise, volume):
            out[-1] = (period, noise, volume, out[-1][3] + 1)
        else:
            out.append((period, noise, volume, 1))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("src", nargs="?", default=os.path.join(os.path.dirname(ROOT), "VrouvesCPC"))
    ap.add_argument("-o", default=os.path.join(ROOT, "sdk", "vrouves"))
    a = ap.parse_args()
    ga, art, font, texts = load(os.path.abspath(a.src))
    data = os.path.join(a.o, "data")
    os.makedirs(data, exist_ok=True)
    consts = []                         # (class, name, value)

    def enc(s):
        """A text as glyphs: 0xFE between lines, 0xFF at the end."""
        out = []
        for n, line in enumerate(s.split("\n")):
            if n:
                out.append(0xFE)
            out += font.encode(line)
        return out + [0xFF]

    def cname(s, prefix):
        s = s[len(prefix):] if s.startswith(prefix) else s
        return "".join(p.capitalize() for p in s.lower().split("_"))

    # ---- the font: a cell of 8 lines, a blank one, the glyph's 6 rows of 3 pixels, a blank one; the
    # leftmost pixel in bit 7 (LinCPC.Graphics.Font) ----
    glyphs = bytearray()
    for i in range(len(font.GLYPHS)):
        glyphs.append(0)
        for r in font.glyph_rows(i):
            glyphs.append((r & 7) << 5)
        glyphs.append(0)
    for nm, ch in (("Space", " "), ("Zero", "0"), ("Slash", "/"), ("Plus", "+"), ("Minus", "-"), ("Percent", "%"),
                   ("Colon", ":")):
        consts.append(("Glyph", nm, font.glyph_index(ch)))
    consts.append(("Glyph", "Count", len(font.GLYPHS)))

    # ---- sprites: w bytes, h lines, a byte for two pixels, pen 0 the transparent one ----
    sprites = [(n, r) for n, r in art.SPRITES] + [(n, r) for n, r in art.EXTRA_SPRITES]
    names = [n for n, _ in sprites]
    for n, rows, mirrored in art.ENEMY_FRAMES:      # the frames that walk left: mirrored here, once
        if mirrored and n + "_l" not in names:
            sprites.append((n + "_l", art.mirror(rows)))
            names.append(n + "_l")
    for n, rows in (("spr_lyra_t", art.LYRA), ("spr_shepherd_t", art.SHEPHERD_T), ("spr_priest_t", art.PRIEST_T)):
        if n not in names:              # (the title's pictures of them: the same pictures)
            pass
    images = bytearray()                # as LinCPC.Graphics.Scene takes them: per image its place, w,
    pics = []                           # h (4 bytes), then the pictures
    for i, (n, rows) in enumerate(sprites):
        pics.append(ga.sprite_bytes(rows))
        consts.append(("Spr", cname(n, "spr_"), i))
    consts.append(("Spr", "Count", len(sprites)))
    at = 4 * len(pics)
    for b in pics:
        images += struct.pack("<HBB", at, b[0], b[1])
        at += len(b) - 2
    for b in pics:
        images += bytes(b[2:])
    frames = []                         # per enemy type, direction (down, left, right), frame
    for n, rows, mirrored in art.ENEMY_FRAMES:
        frames.append(names.index(n + "_l" if mirrored else n))
    efr = bytearray(frames)

    # ---- texts ----
    strings = list(texts.STRINGS) + [("T_STORY", texts.wrap(texts.STORY_EN), texts.wrap(texts.STORY_GR))]
    game_ids = [s for s in strings if not s[0].startswith("T_")]
    title_ids = [s for s in strings if s[0].startswith("T_")]

    def table(items):
        en, gr, blob = [], [], bytearray()
        for sid, e, g in items:
            for lst, t in ((en, e), (gr, g if g is not None else e)):
                lst.append(len(blob))
                blob += bytes(enc(t))
        return struct.pack("<%dH" % len(en), *en), struct.pack("<%dH" % len(gr), *gr), blob
    for i, (sid, e, g) in enumerate(game_ids):
        consts.append(("Str", cname(sid, ""), i))
    for i, (sid, e, g) in enumerate(title_ids):
        consts.append(("TStr", cname(sid, "T_"), i))
    sen, sgr, sblob = table(game_ids)
    score = bytearray()
    for txt in texts.SCORE_TEXT:        # "SCORE ", " LIVES ": the top bar in a game
        score += bytes(enc(txt[0])) + bytes(enc(txt[1]))

    # ---- sound effects and the music ----
    sfx_names = list(ga.SFX)
    sfx_tab, sfx_notes = bytearray([len(sfx_names)]), bytearray()
    for i, n in enumerate(sfx_names):
        ns = merge(ga.SFX[n])
        assert len(ns) <= 8, n          # a queue holds 8
        sfx_tab += struct.pack("<HBB", len(sfx_notes) // 6, len(ns), ga.SFX_PRIO.get(n, 0))
        sfx_notes += notes(ns)
        consts.append(("Sfx", cname(n, "SFX_"), i))
    mel = ga.parse_mel(ga.MEL_A) + ga.parse_mel(ga.MEL_A) + ga.parse_mel(ga.MEL_B)
    bass = ga.bass_line()

    def voice(seq, volume):
        return notes([(0 if n == "R" else ga.note_period(n), 0, 0 if n == "R" else volume, d) for n, d in seq])
    melody, bassv = voice(mel, 11), voice(bass, 9)

    pens = bytes(art.PALETTE_FW)
    common = [pens, glyphs, images, efr, sen, sgr, sblob, score, sfx_tab, sfx_notes, melody, bassv]
    open(os.path.join(data, "VROUVES.DAT"), "wb").write(pack(common))
    for i, nm in enumerate(("Pens", "Glyphs", "Images", "EnemyFrames", "StringsEn", "StringsGr",
                            "StringData", "ScoreText", "SfxTable", "SfxNotes", "Melody", "Bass")):
        consts.append(("Section", nm, i))

    # ---- the stages ----
    nstage, max_tiles = len(ga.STAGES), 0
    bank, bank_at = [], {}              # the tiles of all the stages, each once (586 of 991)
    for k, st in enumerate(ga.STAGES):
        grid = ga.carve_path(st.map, st.ground)
        if st.ground2:
            grid = ga.carve_path(grid, st.ground2)
        cv_full = ga.render_background(st, grid, True)
        cv_empty = ga.render_background(st, grid, False)
        tiles, tile_list, tilemap, cellmap = {}, [], bytearray(), bytearray()

        def tile_index(tb):
            if tb not in tiles:
                tiles[tb] = len(tile_list)
                tile_list.append(tb)
            return tiles[tb]
        for r in range(ga.MH):
            for c in range(ga.MW):
                tilemap.append(tile_index(ga.cell_bytes(cv_full, c, r)))
                t = grid[r][c]
                cellmap.append(0 if t in '.F' else 1 if t == '#' else 3 if t in 'KP' else 2)
        sacks = bytearray()
        for (c, r) in st.sacks:
            full = tilemap[r * ga.MW + c]
            empty = tile_index(ga.cell_bytes(cv_empty, c, r))
            sacks += bytes([c, r, full, empty])
        assert len(tile_list) < 256
        roads = []                      # each: x0, y0, sub0, rem0, then (dx, dy, n) ..., 0, 0, 0
        for wps in (st.ground, st.air) + ((st.ground2,) if st.ground2 else ()):
            segs = []
            for (c0, r0), (c1, r1) in zip(wps, wps[1:]):
                dc, dr = c1 - c0, r1 - r0
                segs.append(((dc > 0) - (dc < 0), (dr > 0) - (dr < 0), 12 * max(abs(dc), abs(dr))))
            c0, r0 = wps[0]
            x0, y0, sub0, rem0 = c0 * 4, r0 * 12, 0, segs[0][2]
            while y0 < 2:               # (as the CPC game starts them)
                dx, dy, _ = segs[0]
                y0 += dy
                sub0 += 1
                if sub0 == 3:
                    sub0 = 0
                    x0 += dx
                rem0 -= 1
            road = bytearray([x0, y0, sub0, rem0])
            for dx, dy, n in segs:
                road += bytes([dx & 255, dy & 255, n])
            roads.append(road + bytes(3))
        types, ann = ga.UNLOCKS[k]
        mask = sum(1 << (t - 1) for t in types)
        ann_ids = [[s[0] for s in game_ids].index(l) for l in ann] if ann else [255, 255]
        waves = bytearray()
        wv = getattr(ga, st.waves)
        assert len(wv) == 10
        for w in wv:
            for (t, n, iv) in w:
                waves += bytes([t, n, iv])
            waves.append(0)
        info = bytearray([mask & 255, mask >> 8] + ann_ids + [st.toughness, 1 if st.ground2 else 0,
                                                             st.flag[0], st.flag[1], len(tile_list)])
        strs = []
        for sid in ("B_STAGE", "B_WIN", "B_LOSE"):
            for lang in (0, 1):
                strs.append(bytes(enc(st.strings[sid][lang])))
        idx = []                        # the stage's tiles: their numbers in the bank, TILES.DAT
        for tb in tile_list:
            tb = bytes(tb)
            if tb not in bank_at:
                bank_at[tb] = len(bank)
                bank.append(tb)
            idx.append(bank_at[tb])
        sec = [info, tilemap, cellmap, sacks, roads[0], roads[1], roads[2] if len(roads) > 2 else b"", waves,
               struct.pack("<%dH" % len(idx), *idx)] + strs
        open(os.path.join(data, "STAGE%02d.DAT" % (k + 1)), "wb").write(pack(sec))
        max_tiles = max(max_tiles, len(tile_list))
    for i, nm in enumerate(("Info", "TileMap", "CellMap", "Sacks", "Ground", "Air", "Ground2", "Waves", "Tiles",
                            "StageEn", "StageGr", "WinEn", "WinGr", "LoseEn", "LoseGr")):
        consts.append(("StageSection", nm, i))
    open(os.path.join(data, "TILES.DAT"), "wb").write(pack([b"".join(bank)]))
    consts.append(("Stage", "Count", nstage))
    consts.append(("Stage", "MaxTiles", max_tiles))     # (the port keeps one buffer for the tiles of all)

    # ---- the title pages ----
    ten, tgr, tblob = table(title_ids)
    raw = bytearray()
    for lbl, en, gr in texts.TITLE_RAW:
        raw += bytes(enc(en)) + bytes(enc(gr))
        consts.append(("TRaw", cname(lbl, "tr_"), len([c for c in consts if c[0] == "TRaw"])))
    hs = bytearray()
    for name, pts in texts.HISCORES:
        hs += bytes(font.encode(name)) + struct.pack("<H", pts)
    _, art_raw = ga.title_art()         # the village under the title: lines 40-167, run-length coded
    title = [ten, tgr, tblob, raw, bytes(font.encode(texts.NAME_CHARS)), hs, bytes(ga.rle(art_raw))]
    open(os.path.join(data, "TITLE.DAT"), "wb").write(pack(title))
    for i, nm in enumerate(("StringsEn", "StringsGr", "StringData", "Raw", "NameChars", "HiScores", "Art")):
        consts.append(("TitleSection", nm, i))

    # ---- the ending: the wedding feast, VrouvesCPC's build/ENDING.SCR (made by its make_ending.py
    # and png_to_scr.py): a Mode 0 screen with its inks (hardware numbers) at #07D0. Here: the 16
    # inks as firmware colours, then the 200 lines of 80 bytes one after the other ----
    scr = os.path.join(os.path.abspath(a.src), "build", "ENDING.SCR")
    if os.path.exists(scr):
        m = open(scr, "rb").read()
        end = bytearray(HW_TO_FW[m[0x7D0 + i] & 31] for i in range(16))
        for y in range(200):
            at = (y & 7) * 2048 + (y >> 3) * 80
            end += m[at:at + 80]
        open(os.path.join(data, "ENDING.DAT"), "wb").write(pack([bytes(end[:16]), bytes(end[16:])]))
    else:
        print("vrouves: no %s (build VrouvesCPC first): ENDING.DAT not made" % scr)

    # ---- Gen.cs ----
    out = ["// Gen.cs - made by tools/vrouves.py from VrouvesCPC's generator: do not edit.",
           "// The numbers of what the data files (data/*.DAT) hold."]
    for cls in dict.fromkeys(c for c, _, _ in consts):
        out.append("static class %s" % cls)
        out.append("{")
        for c, n, v in consts:
            if c == cls:
                out.append("    public const int %s = %d;" % (n, v))
        out.append("}")
    open(os.path.join(a.o, "Gen.cs"), "w").write("\n".join(out) + "\n")
    print("vrouves: %d sprites, %d texts, %d stages, %d sounds -> %s" % (len(sprites), len(strings), nstage,
                                                                         len(sfx_names), data))


if __name__ == "__main__":
    main()
