#!/usr/bin/env python3
"""mkicons - the desktop's icons (plan item 88, docs/DESKTOP.md), drawn here by hand.

    python3 tools/mkicons.py build/desk/icons.h

An icon is 8x7 pixels of Mode 1: two bytes a line, seven lines, in the desktop's four pens:
'.' none (what is under it shows), 'w' pen 0 (the inside of windows), '#' pen 1 (black), 'o' pen 2
(orange), 'b' pen 3 (blue). Seven lines, so that an icon fits a row of a grid (4x7 cells: an icon
takes two), a line of a list, a title bar. The header has `icons[NICON * 14]` (the bytes) and
`icon_mask[NICON * 14]` (1 bits where the icon has a pixel), and sdk/include/desk.h has their
names, in the same order (ICON_UP ...).
"""
import sys

ICONS = [
    ("UP", ["........",
            "...##...",
            "..####..",
            ".######.",
            "########",
            "........",
            "........"]),
    ("DOWN", ["........",
              "........",
              "########",
              ".######.",
              "..####..",
              "...##...",
              "........"]),
    ("LEFT", ["....#...",
              "...##...",
              "..###...",
              ".####...",
              "..###...",
              "...##...",
              "....#..."]),
    ("RIGHT", ["...#....",
               "...##...",
               "...###..",
               "...####.",
               "...###..",
               "...##...",
               "...#...."]),
    ("CLOSE", [".##..##.",
               "..####..",
               "...##...",
               "..####..",
               ".##..##.",
               "........",
               "........"]),
    ("FOLDER", [".###....",
                "#ooo####",
                "#oooooo#",
                "#oooooo#",
                "#oooooo#",
                "########",
                "........"]),
    ("FILE", [".####...",
              ".#ww##..",
              ".#www##.",
              ".#w##w#.",
              ".#wwww#.",
              ".######.",
              "........"]),
    ("TERMINAL", ["########",
                  "#bbbbbb#",
                  "#b#bbbb#",
                  "#bb#bbb#",
                  "#b#b##b#",
                  "########",
                  "..####.."]),
    ("NOTEPAD", [".oooooo.",
                 ".#wwww#.",
                 ".#w##w#.",
                 ".#wwww#.",
                 ".#w##w#.",
                 ".#wwww#.",
                 ".######."]),
    ("SETTINGS", [".#...#..",
                  "ooo..#..",
                  ".#...#..",
                  ".#..ooo.",
                  ".#...#..",
                  ".#...#..",
                  "........"]),
    ("TASKS", ["oo.####.",
               "........",
               "oo.####.",
               "........",
               "oo.####.",
               "........",
               "........"]),
    ("INFO", ["..###...",
              ".#bwb#..",
              "#bbbbb#.",
              "#bbwbb#.",
              "#bbwbb#.",
              ".#bwb#..",
              "..###..."]),
    ("HELLO", ["..####..",
               ".#oooo#.",
               "#o#oo#o#",
               "#oooooo#",
               "#o####o#",
               ".#oooo#.",
               "..####.."]),
    ("OK", [".......#",
            "......##",
            "#....##.",
            "##..##..",
            ".####...",
            "..##....",
            "........"]),
    ("WARN", ["...##...",
              "..#oo#..",
              "..#oo#..",
              ".#o##o#.",
              ".#oooo#.",
              "#oo##oo#",
              "########"]),
    ("DISK", ["#######.",
              "#w###w##",
              "#w###w.#",
              "#wwwwww#",
              "#w####w#",
              "#w####w#",
              "########"]),
    ("HOME", ["...##...",
              "..####..",
              ".######.",
              "########",
              ".#ww#w#.",
              ".#ww#w#.",
              ".######."]),
    ("LEAVE", [".####...",
               ".#ww#...",
               ".#ww#.#.",
               ".#w#####",
               ".#ww#.#.",
               ".#ww#...",
               ".####..."]),
    ("WINDOW", ["########",
                "#oooo#o#",
                "########",
                "#wwwwww#",
                "#wwwwww#",
                "########",
                "........"]),
    ("PLAY", ["..#.....",
              "..##....",
              "..###...",
              "..####..",
              "..###...",
              "..##....",
              "..#....."]),
    ("SHEET", ["bbbbbbbb",
               "b##w#ww#",
               "########",
               "b##w#ww#",
               "########",
               "b##w#ww#",
               "########"]),
    ("DOC", ["#####...",
             "#www##..",
             "#bbbbw#.",
             "#wwwww#.",
             "#w###w#.",
             "#w##ww#.",
             "#######."]),
    ("MAIL", ["########",
              "##wwww##",
              "#w#ww#w#",
              "#ww##ww#",
              "#wwwwww#",
              "#wwwwww#",
              "########"]),
    ("WEB", ["..####..",
             ".#bwwb#.",
             "#bwbbwb#",
             "########",
             "#bwbbwb#",
             ".#bwwb#.",
             "..####.."]),
    ("PAINT", ["..####..",
               ".#wwbb#.",
               "#oowbbw#",
               "#oowwww#",
               "#wwww##.",
               ".#w#w#..",
               "..####.."]),
    ("MUSIC", ["..######",
               "..######",
               "..#....#",
               "..#....#",
               ".##...##",
               "###..###",
               ".#....#."]),
    ("CARDS", ["######..",
               "#wwww###",
               "#wo#wwo#",
               "#ooowww#",
               "#wowwww#",
               "#wwww###",
               "######.."]),
    ("MINE", ["#..##..#",
              ".######.",
              ".#ww###.",
              "##w#####",
              ".######.",
              ".######.",
              "#..##..#"]),
    ("SLIDES", ["########",
                "#bbbbbb#",
                "#bwwbbb#",
                "#bbbwwb#",
                "########",
                "...##...",
                "..#..#.."]),
    ("CALENDAR", ["#o#oo#o#",
                  "########",
                  "#w#w#w##",
                  "#wwwwww#",
                  "#w#wow##",
                  "#wwwwww#",
                  "########"]),
    ("CHESS", ["...##...",
               "..####..",
               ".###w##.",
               ".######.",
               "..#####.",
               "..####..",
               ".######."]),
    ("ZIP", ["###o####",
             "#wwowww#",
             "#wwwoww#",
             "#wwowww#",
             "#ww##ww#",
             "#ww##ww#",
             "########"]),
]

PEN = {'.': None, 'w': 0, '#': 1, 'o': 2, 'b': 3}


def encode(rows):
    data, mask = [], []
    for r in rows:
        assert len(r) == 8, r
        for half in (r[:4], r[4:]):
            b = m = 0
            for p, ch in enumerate(half):
                pen = PEN[ch]
                if pen is None:
                    continue
                m |= 0x88 >> p
                if pen & 1:
                    b |= 0x80 >> p
                if pen & 2:
                    b |= 0x08 >> p
            data.append(b)
            mask.append(m)
    return data, mask


def main():
    out = sys.argv[1]
    data, mask = [], []
    for name, rows in ICONS:
        assert len(rows) == 7, name
        d, m = encode(rows)
        data += d
        mask += m
    mask = [mask[i] & 0xF0 | mask[i + 1] & 15 for i in range(0, len(mask), 2)]      # (a pixel is a bit in both halves: a byte a row)
    with open(out, "w") as f:
        f.write("/* icons.h, made by tools/mkicons.py: the desktop's icons, 8x7, two bytes a line */\n")
        f.write("enum { NICON = %d };\n" % len(ICONS))
        for name, arr in (("icons", data), ("icon_mask", mask)):
            f.write("const unsigned char %s[%d] = {\n" % (name, len(arr)))
            for i in range(0, len(arr), len(arr) // len(ICONS)):
                f.write("    " + ", ".join("%d" % v for v in arr[i:i + len(arr) // len(ICONS)]) + ",\n")
            f.write("};\n")
    print("mkicons: %d icons" % len(ICONS))


if __name__ == "__main__":
    main()
