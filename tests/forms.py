#!/usr/bin/env python3
"""Test Forms (sdk/desk/forms.cpp, plan item 260): HellenDB's tables as forms, a new table, the design, a report.

    python3 tests/forms.py [SHOTS]   (or: make test-forms; the 1MB emulator)
"""
import os, re, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
bad = 0
T = "Forms"


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:2500], flush=True)
    return ok


SQL = """create database shop;
use shop;
create table customers (id int not null auto_increment primary key, name varchar(30), phone varchar(14), town varchar(20));
insert into customers (name, phone, town) values ('Maria Papa', '210 555', 'Athens'), ('Νίκος', '2310', 'Salonica'), ('O''Hara', null, 'Dublin');
create table log (what varchar(10), n int);
insert into log values ('one', 1), ('two', 2);
"""


def main():
    import deskrig
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    work = tempfile.mkdtemp(prefix="forms")
    open(work + "/shop.txt", "w").write(SQL)
    rig = deskrig.Desk("forms", [("build/desk/DESKFORMS", "/usr/bin/deskforms"), ("build/desk/DESKOPEN", "/usr/bin/deskopen"), ("build/hdb/HELLENDB", "/usr/bin/hellendb"),
                                 ("build/hdb/HELLENDB.1", "/usr/bin/hellendb.1"), (work + "/shop.txt", "/root/shop.sql")],
                       apps=[("sdk/desk/forms.app", "forms")], shots=shots)
    s = rig.s
    check("installed", not rig.failed, rig.failed)
    check("a base with two tables, made at the shell", rig.until("hellendb < /root/shop.sql", "db", 30000), s.text)
    rig.startx("1 0 2 1")
    check("Forms from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    title = lambda: next((w[1] for w in rig.windows() if w[1].startswith("Forms")), None)

    def idle():
        rig.idle("deskforms", "hellendb")

    def rows():
        return [r.rstrip() for r in rig.page(title())[0]]

    say = lambda: rows()[19][:44].rstrip()
    which = lambda: rows()[19][44:].strip()

    def sql(q):
        t = [l.rstrip() for l in rig.shell('clear; hellendb shop -e "%s"; echo .end' % q, 12000)[1:]]
        s.fkey(1)
        s.frames(60)
        return t[:t.index(".end")] if ".end" in t else t
    rig.wait(lambda: rig.brim("deskforms", "DESKFORMS"), 60, 1)
    idle()
    check("the bases", rows()[0] == "shop" and say() == "RETURN opens it", rows)
    s.type("\n")
    idle()
    check("   and the tables of one", rows()[:3] == ["shop", "    customers", "    log"], rows)
    s.press(deskrig.DOWN)
    idle()
    s.type("\n")
    idle()
    r = rows()
    check("a table as a form, its first row", title() == "Forms - shop.customers" and [x[:20].rstrip() for x in r[:4]] == ["Id", "Name", "Phone", "Town"] and
          [x[22:] for x in r[:4]] == ["1", "Maria Papa", "210 555", "Athens"] and which() == "1 of 3", (title(), r))
    rig.shot("form")
    s.press(deskrig.RIGHT)
    idle()
    s.press(deskrig.RIGHT)
    idle()
    check("the cursor keys: another row; what is NULL", [x[22:] for x in rows()[:4]] == ["3", "O'Hara", "-", "Dublin"] and which() == "3 of 3", rows)
    for _ in range(2):
        s.press(deskrig.DOWN)
        idle()
    s.type("01 77'5\n")
    idle()
    s.type("\x7f" * 6 + "Galway\n")     # (the last line: it is saved)
    idle()
    r = sql("select * from customers where id = 3")
    check("lines changed, and in the table after the last one", re.search(r"3 +\| +O'Hara +\| +01 77'5 +\| +Galway", " ".join(r)) or "01 77'5" in " ".join(r) and "Galway" in " ".join(r), (r, rows()))
    check("   it is said", say() == "It is in the table", say)
    rig.push(title(), "New")
    idle()
    check("New: an empty one, the number comes by itself", which() == "a new one" and rows()[0][22:] == "(by itself)", rows)
    s.type("Zoe\n")
    idle()
    s.type("\n")
    idle()
    s.type("Patra")
    idle()
    rig.push(title(), "Save")
    idle()
    check("   saved", which() == "4 of 4" and [x[22:] for x in rows()[:4]] == ["4", "Zoe", "-", "Patra"], rows)
    s.press(deskrig.LEFT)
    idle()
    s.press(deskrig.UP)
    idle()
    s.type("x")
    idle()
    a = rows()[2]
    s.type("\x1b")
    idle()
    check("ESC: as it was", a != rows()[2] and which() == "3 of 4", (a, rows()))

    # ---- found
    for _ in range(5):
        s.press(deskrig.UP)
    idle()
    s.press(deskrig.DOWN)
    idle()
    rig.push(title(), "Find")
    rig.wait(lambda: rig.win("Find"), 60)
    s.frames(60)
    s.type("o\n")
    idle()
    check("Find in a column", which() == "1 of 2" and rows()[1][22:] == "O'Hara" and say().startswith("Only what was found"), rows)
    rig.menu(title(), 2, 5)
    idle()
    check("   and all of them again", which() == "1 of 4", rows)

    # ---- as a table
    rig.menu(title(), 1, 2)
    idle()
    r = rows()
    check("the rows below each other", r[0].split() == ["Id", "Name", "Phone", "Town"] and [x.split()[:2] for x in r[1:5]] == [["1", "Maria"], ["2", "Νίκος"], ["3", "O'Hara"], ["4", "Zoe"]], r)
    rig.shot("table")
    s.press(deskrig.DOWN)
    idle()
    s.type("\n")
    idle()
    check("   RETURN: that one as a form", which() == "2 of 4" and rows()[1][22:] == "Νίκος", rows)

    # ---- a table of one's own
    rig.menu(title(), 0, 2)
    idle()
    for l in ("orders", "customer of customers", "what text 20", "price number"):
        s.type(l + "\n")
        idle()
    rig.shot("new-table")
    rig.menu(title(), 0, 3)
    idle()
    check("a new table: its form", title() == "Forms - shop.orders" and [x[:20].rstrip() for x in rows()[:4]] == ["Id", "Customer", "What", "Price"] and which() == "a new one", (title(), rows()))
    rig.push(title(), "New")
    idle()
    for who, what, price in (("mar", "Bread", "12"), ("zo", "Wine", "300"), ("mar", "Oil", "1050"), ("2", "Salt | pepper", "7")):
        s.type(who + "\n")
        idle()
        if what == "Bread":
            check("   a customer by the beginning of the name", rows()[1][22:] == "1  Maria Papa", rows)
        s.type(what + "\n")
        idle()
        s.type(price + "\n")
        idle()
    check("   four orders", which() == "a new one" and say().startswith("It is in the table. The next"), rows)
    s.type("nobody\n")
    idle()
    check("   a name that there is not", say().startswith("There is nobody"), rows)
    s.type("\x1b")
    idle()
    s.press(deskrig.LEFT)
    idle()
    check("   the last of them", which() == "4 of 4" and [x[22:] for x in rows()[:4]] == ["4", "2  Νίκος", "Salt | pepper", "7"], rows)
    rig.shot("order")
    s.press(deskrig.DOWN)
    idle()
    s.press(deskrig.DOWN)
    idle()
    s.type("\x7f7x\n")
    idle()
    check("   letters in a number: said", say() == "A number belongs there", rows)
    s.type("\x1b")
    idle()

    # ---- the design
    rig.menu(title(), 1, 3)
    idle()
    s.press(deskrig.DOWN)
    idle()
    s.type("\x7f" * 8 + "Who\n")
    idle()
    s.press(deskrig.DOWN)               # (at What, then Price)
    idle()
    s.type("\x7f" * 5 + "Euro")
    idle()
    s.press(deskrig.RIGHT)
    idle()
    s.type("+")
    idle()
    r = rows()
    rig.shot("design")
    check("the design: names, another order", [x[:36].split() for x in r[1:5]] == [["id", "Id"], ["customer", "Who"], ["price", "Euro"], ["what", "What"]] and r[2][42:] == "customers.id.name", r)
    rig.menu(title(), 1, 1)
    idle()
    check("   and the form goes by it", [x[:20].rstrip() for x in rows()[:4]] == ["Id", "Who", "Euro", "What"], rows)

    # ---- the report
    rig.menu(title(), 1, 4)
    idle()
    s.type("\x7f" * 6 + "What we sold\n")
    idle()
    s.type("price > 10\n")
    idle()
    s.type("price\n")
    idle()
    s.type("cust\n")
    idle()
    check("the report: a column that there is not", say() == "There is no column of that name", rows)
    s.type("omer\n")
    idle()
    s.press(deskrig.DOWN)               # id, customer, then price
    idle()
    s.press(deskrig.DOWN)
    idle()
    for _ in range(3):
        s.press(deskrig.RIGHT)
        idle()
    s.type(" ")
    idle()
    r = rows()
    rig.shot("report")
    check("   a sum of a column", r[0].split(None, 1)[1] == "What we sold" and r[7].split()[-1] == "yes" and r[3].split() == ["Grouped", "by", "customer"], r)
    rig.menu(title(), 3, 2)
    rig.wait(lambda: any(w[1].startswith("Save") for w in rig.windows()), 80)
    rig.dialog("sold.md")
    idle()
    t = ""
    for c in ("head -14 /root/sold.md", "tail -14 /root/sold.md"):
        t += "\n".join(l.rstrip() for l in rig.shell("clear; %s; echo .end" % c, 2000)[1:]) + "\n"
    s.fkey(1)
    s.frames(60)
    print("      " + t.replace("\n", "\n      "))
    check("   made: groups with the names of another table, sums", "# What we sold" in t and "## Who: Maria Papa" in t and re.search(r"Bread +\|", t) and re.search(r"\| +Sum +\| +1062 \|", t) and "## Who: Zoe" in t and
          "Salt" not in t and re.search(r"\| Sum +\| +1362 \|", t) and "3 rows" in t, t)
    left = rig.margin("deskforms", "DESKFORMS", 41)
    print("      (its stack: %d bytes untouched)" % left)
    check("room on its stack", left > 150, left)

    # ---- a row goes; a table without a key; the design is there the next time
    rig.menu(title(), 1, 1)
    idle()
    rig.push(title(), "Delete")
    rig.wait(lambda: rig.win("Delete"), 60)
    s.frames(60)
    rig.push("Delete", "Delete")
    idle()
    check("Delete", which() == "3 of 3" and say() == "It is gone", rows)
    rig.close(title(), 100)
    rig.wait(lambda: not title(), 80)
    rig.start(T)
    rig.wait(lambda: rig.win(T))
    idle()
    s.type("\n")
    idle()
    for _ in range(3):
        s.press(deskrig.DOWN)
    idle()
    s.type("\n")
    idle()
    check("the next time: the design is as it was left", [x[:20].rstrip() for x in rows()[:4]] == ["Id", "Who", "Euro", "What"] and title() == "Forms - shop.orders", (title(), rows()))
    rig.menu(title(), 0, 0)
    idle()
    s.press(deskrig.DOWN)
    s.press(deskrig.DOWN)
    idle()
    s.type("\n")
    idle()
    s.type("x\n")
    idle()
    s.type("5\n")
    idle()
    check("a table without a key is only looked at", title() == "Forms - shop.log" and say().startswith("This table has no key") and "15" not in " ".join(sql("select * from log")), (title(), rows()))
    print("forms: " + ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
