#!/usr/bin/env python3
"""Test HellenDB (sdk/hellendb), the database.

    python3 tests/hdb.py            (or: make test-hdb)

The same source is built for Linux with g++ and tested there, where it is
quick and there is something to compare it with:

  1. over the network, with a small MariaDB client written here: logging in
     with and without a password, and about a hundred SELECTs whose answers
     are compared with those of SQLite for the same data (the sqlite3 module
     of Python: another engine, written by other people);
  2. what MariaDB would refuse must be refused with the same error number;
  3. the terminal: tests/hdb/*.sql go through "hellendb < file" and must give
     tests/hdb/*.out.

    python3 tests/hdb.py --cpc      (or: make test-hdb-cpc)

runs part 3 inside LinCPC, with the program that tools/lcc.py built, installed
from its own disc (dist/lincpc-hdb.dsk) as a user would; then the service
command. The headless emulator has no network, so no client connects there:
that is tried in Retro Virtual Machine, by hand (docs).
"""
import glob, hashlib, os, re, shutil, socket, sqlite3, struct, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "sdk", "hellendb")
BUILD = os.path.join(ROOT, "build", "hdb")
TESTS = os.path.join(ROOT, "tests", "hdb")
bad = 0


def check(what, ok, detail=""):
    global bad
    if ok:
        print("ok:   %s" % what)
    else:
        bad += 1
        print("FAIL: %s%s" % (what, ("\n      " + detail) if detail else ""))
    return ok


def build_linux():
    os.makedirs(BUILD, exist_ok=True)
    exe = os.path.join(BUILD, "hellendb")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-g", "-fsanitize=address,undefined",
                        "-fno-sanitize-recover=undefined", "-o", exe, os.path.join(SRC, "hellendb.cpp")],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode or "warning" in r.stdout:
        sys.exit("hellendb does not build cleanly on Linux:\n" + r.stdout)
    return exe


# ---- a MariaDB client: just enough of the protocol ----

class Refused(Exception):
    def __init__(self, code, text):
        Exception.__init__(self, "%d %s" % (code, text))
        self.code, self.text = code, text


class Client:
    def __init__(self, port, user="root", password="", db=None):
        self.s = socket.create_connection(("127.0.0.1", port), timeout=20)
        g = self.packet()
        assert g[0] == 10, "not a MariaDB greeting"
        end = g.index(b"\0", 1)
        self.version = g[1:end].decode()
        p = end + 1 + 4
        scramble = g[p:p + 8]
        p += 9
        caps = struct.unpack("<H", g[p:p + 2])[0]
        p += 2 + 1 + 2
        caps |= struct.unpack("<H", g[p:p + 2])[0] << 16
        p += 2 + 1 + 10
        scramble += g[p:p + 12]
        self.caps = caps
        token = b""
        if password:
            h1 = hashlib.sha1(password.encode()).digest()
            h3 = hashlib.sha1(scramble + hashlib.sha1(h1).digest()).digest()
            token = bytes(a ^ b for a, b in zip(h1, h3))
        mine = 0x0200 | 0x8000 | 0x80000 | 1 | 4 | (8 if db else 0)
        body = struct.pack("<IIB23x", mine, 1 << 24, 8) + user.encode() + b"\0" + bytes([len(token)]) + token
        if db:
            body += db.encode() + b"\0"
        body += b"mysql_native_password\0"
        self.send(body, 1)
        r = self.packet()
        if r[0] == 0xFF:
            raise Refused(struct.unpack("<H", r[1:3])[0], r[9:].decode())
        assert r[0] == 0, "no OK after the login"

    def send(self, body, seq=0):
        self.s.sendall(struct.pack("<I", len(body))[:3] + bytes([seq]) + body)

    def get(self, n):
        b = b""
        while len(b) < n:
            more = self.s.recv(n - len(b))
            if not more:
                raise EOFError("the server hung up")
            b += more
        return b

    def packet(self):
        h = self.get(4)
        return self.get(h[0] | h[1] << 8 | h[2] << 16)

    @staticmethod
    def lenenc(b, p):
        v = b[p]
        if v < 251:
            return v, p + 1
        if v == 252:
            return b[p + 1] | b[p + 2] << 8, p + 3
        if v == 253:
            return b[p + 1] | b[p + 2] << 8 | b[p + 3] << 16, p + 4
        return struct.unpack("<Q", b[p + 1:p + 9])[0], p + 9

    def query(self, sql):
        """-> ("ok", affected rows, insert id) or ("rows", headings, rows); a refusal is raised"""
        self.send(b"\x03" + sql.encode())
        r = self.packet()
        if r[0] == 0xFF:
            raise Refused(struct.unpack("<H", r[1:3])[0], r[9:].decode())
        if r[0] == 0:
            affected, p = self.lenenc(r, 1)
            insert_id, p = self.lenenc(r, p)
            return ("ok", affected, insert_id)
        ncols = self.lenenc(r, 0)[0]
        names, types = [], []
        for _ in range(ncols):
            c = self.packet()
            p, parts = 0, []
            for _ in range(6):
                n, p = self.lenenc(c, p)
                parts.append(c[p:p + n])
                p += n
            names.append(parts[4].decode())
            types.append(c[p + 7])
        assert self.packet()[0] == 0xFE
        rows = []
        while True:
            r = self.packet()
            if r[0] == 0xFE and len(r) < 9:
                return ("rows", names, rows)
            if r[0] == 0xFF:
                raise Refused(struct.unpack("<H", r[1:3])[0], r[9:].decode())
            p, row = 0, []
            for i in range(ncols):
                if r[p] == 0xFB:
                    row.append(None)
                    p += 1
                else:
                    n, p = self.lenenc(r, p)
                    text = r[p:p + n].decode("latin1")
                    row.append(int(text) if types[i] == 3 else text)
                    p += n
            rows.append(tuple(row))

    def close(self):
        try:
            self.send(b"\x01")
            self.s.close()
        except OSError:
            pass


class Server:
    def __init__(self, exe, data):
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        self.port = s.getsockname()[1]
        s.close()
        self.p = subprocess.Popen([exe, "-d", data, "-s", "-p", str(self.port)], stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT)
        for _ in range(100):
            try:
                socket.create_connection(("127.0.0.1", self.port), timeout=1).close()
                return
            except OSError:
                time.sleep(0.05)
        sys.exit("the server does not come up")

    def stop(self):
        self.p.terminate()
        out = self.p.communicate()[0].decode()
        return out


# ---- 1. the answers, against SQLite ----

PEOPLE = [("Anna", "Athens", 31, None), ("Nikos", "Patras", 45, 1), ("Maria", "Athens", 28, 1),
          ("Giorgos", None, 52, 2), ("Eleni", "Volos", None, 2), ("Kostas", "Patras", 39, 1),
          ("Sofia", "Athens", 45, 3), ("Petros", "Chania", 23, 3), ("Ioanna", "Volos", 36, None),
          ("Dimitris", "Athens", 61, 4), ("Katerina", "Larisa", 28, 4), ("Vasilis", "Chania", 47, 9),
          ("Zoe", None, None, 9), ("Thanos", "Patras", 33, 6), ("Rena", "Kavala", 19, 6)]
CITIES = [("Athens", "GR", 3150), ("Patras", "GR", 215), ("Volos", "GR", 140), ("Chania", "GR", 110),
          ("Larisa", "GR", 165), ("Sparta", "GR", 35), ("Nicosia", "CY", 245)]

# (queries without ORDER BY are compared as sets of rows)
QUERIES = """
select * from people order by id
select * from people order by 2
select * from people order by 4 desc, 1
select name, age from people order by 2, 1
select p.*, c.country from people p join cities c on p.city = c.name order by 6, 2 desc
select city, count(*) from people group by 1 order by 1
select name, age from people where age > 40 order by name
select name from people where age >= 28 and age <= 45 order by age, name
select name from people where city = 'Athens' or city = 'Volos' order by name desc
select name from people where not (city = 'Athens') order by name
select name from people where city is null order by name
select name from people where city is not null and age is null
select name, age from people where age is null or age < 25 order by name
select name from people where name like 'K%' order by name
select name from people where name like '%os' order by name
select name from people where name like '_o%' order by name
select name from people where name not like '%a' order by id
select name from people where city in ('Patras', 'Chania', 'Sparta') order by name
select name from people where age not in (28, 45) order by name
select name from people where age between 30 and 40 order by age
select name from people where age not between 30 and 40 order by age, name
select id, age + 1, age - 1, age * 2, age div 7, age mod 7 from people order by id
select id from people where age * 2 - 10 > 70 order by id
select id, -age from people where -age < -40 order by id
select name from people where (age > 30 and city = 'Athens') or (age < 30 and city <> 'Athens') order by name
select name from people where boss = 1 and age > 30 order by name
select name from people where id = boss + 1 order by name
select name, city from people order by city, name
select name, city from people order by city desc, name desc
select name, age from people order by age desc, name limit 5
select name from people order by name limit 3, 4
select name from people order by name limit 4 offset 10
select name from people order by id limit 0
select name, age from people order by 2, 1
select name as who, age as years from people where age > 50 order by years desc
select count(*) from people
select count(*), count(age), count(city) from people
select sum(age), min(age), max(age) from people
select min(name), max(name), min(city), max(city) from people
select count(*) from people where age > 100
select sum(age), min(age), max(name) from people where age > 100
select count(*), sum(age) from people where city = 'Athens'
select city, count(*) from people group by city
select city, count(*), sum(age), min(age), max(age) from people group by city order by city
select city, count(*) from people where age > 30 group by city order by city desc
select boss, count(*), max(name) from people group by boss
select age, count(*) from people where age is not null group by age order by age
select city, boss, count(*) from people group by city, boss
select city from people group by city
select people.name, cities.pop from people, cities where people.city = cities.name order by people.name
select p.name, c.country, c.pop from people p join cities c on p.city = c.name where c.pop < 200 order by p.name
select p.name, c.name from people as p inner join cities as c on p.city = c.name and c.country = 'GR' order by c.name, p.name
select c.name, count(*), sum(p.age) from people p join cities c on p.city = c.name group by c.name order by c.name
select count(*) from people, cities
select count(*) from people p, cities c where p.age > c.pop
select p.name, c.name from people p, cities c where p.age > c.pop order by p.name, c.name
select a.name, b.name from people a join people b on a.boss = b.id order by a.name
select a.name, b.name from people a, people b where a.age = b.age and a.id < b.id order by a.name
select b.name, count(*) from people a join people b on a.boss = b.id group by b.name order by b.name
select name, pop from cities where country = 'GR' and pop > 150 order by pop desc
select country, count(*), sum(pop), max(pop) from cities group by country order by country
select name from cities where name not in ('Athens') and pop div 100 = 1 order by name
select name from cities where pop mod 2 = 1 order by name
select 1 + 2 * 3, (1 + 2) * 3, 10 - 4 - 3, 17 div 5, 17 mod 5, -17 div 5, -17 mod 5
select 1 < 2, 2 < 1, 1 = 1, 1 <> 1, 2 >= 2, 3 <= 2, not 1, not 0
select 1 and 0, 1 or 0, 0 or 0, 1 and 1, null is null, 1 is null, 1 is not null
select null and 0, null or 1, null and 1 is null, null = null is null, 5 + null is null
select 'abc' like 'a%', 'abc' like '%c', 'abc' like 'a_c', 'abc' like 'abcd', 'abc' like '%'
select length(name), name from people where length(name) > 6 order by name
select name from people where city = 'ATHENS' order by name
select name from people where name > 'N' order by name
select name from people where name <= 'Eleni' order by name
select id from people where id > 3 and id < 12 and (id mod 2 = 0 or id mod 3 = 0) order by id desc
select max(id) - min(id), sum(age) div count(age) from people where id > 2
select city, max(age) - min(age) from people group by city order by city
""".strip().split("\n")


def to_sqlite(q):
    q = q.replace(" div ", " / ").replace(" mod ", " % ")
    return q


def answers(c, exe):
    c.query("create database t")
    c.query("use t")
    check("create table", c.query("create table people (id int primary key auto_increment, name varchar(20) not null,"
                                  " city varchar(12), age int, boss int)") == ("ok", 0, 0))
    c.query("create table cities (name varchar(12) primary key, country char(2), pop int)")
    lite = sqlite3.connect(":memory:")
    lite.execute("create table people (id integer primary key autoincrement, name varchar(20) collate nocase not null,"
                 " city varchar(12) collate nocase, age int, boss int)")
    lite.execute("create table cities (name varchar(12) collate nocase primary key, country char(2) collate nocase,"
                 " pop int)")
    quote = lambda v: "NULL" if v is None else str(v) if isinstance(v, int) else "'%s'" % v
    for i in range(0, len(PEOPLE), 4):          # a few rows per statement
        rows = PEOPLE[i:i + 4]
        r = c.query("insert into people (name, city, age, boss) values " +
                    ", ".join("(%s)" % ", ".join(quote(v) for v in row) for row in rows))
        if r != ("ok", len(rows), i + 1):
            check("insert", False, repr(r))
        lite.executemany("insert into people (name, city, age, boss) values (?, ?, ?, ?)", rows)
    for row in CITIES:
        c.query("insert into cities values (%s)" % ", ".join(quote(v) for v in row))
        lite.execute("insert into cities values (?, ?, ?)", row)
    wrong = 0

    def compare(tag):
        nonlocal wrong
        for q in QUERIES:
            try:
                kind, names, rows = c.query(q)
            except Refused as e:
                wrong += 1
                print("FAIL: %s: %s\n      refused: %s" % (tag, q, e))
                continue
            want = [tuple(r) for r in lite.execute(to_sqlite(q)).fetchall()]
            key = lambda r: tuple((v is not None, v if isinstance(v, int) else str(v).lower()) if v is not None
                                  else (False, 0) for v in r)
            if " order by " not in q:
                rows, want = sorted(rows, key=key), sorted(want, key=key)
            same = len(rows) == len(want) and all(
                len(a) == len(b) and all(x == y or (isinstance(x, str) and isinstance(y, str) and x.lower() == y.lower())
                                         for x, y in zip(a, b)) for a, b in zip(rows, want))
            if not same:
                wrong += 1
                print("FAIL: %s: %s\n      here:   %r\n      sqlite: %r" % (tag, q, rows[:8], want[:8]))

    compare("fresh")
    check("%d SELECTs give what SQLite gives" % len(QUERIES), wrong == 0)
    # the same after the tables have been changed, with free rows in the files
    wrong = 0
    for both in ("update people set age = age + 1 where city = 'Athens'",
                 "update people set city = 'Sparta', boss = boss + 1 where age is null",
                 "delete from people where age > 50 or name like 'T%'",
                 "delete from cities where pop < 120",
                 "insert into people (name, city, age, boss) values ('Aris', 'Volos', 44, 2), ('Lina', 'Larisa', 30, 5)",
                 "update cities set pop = pop * 2 where country = 'CY'",
                 "update people set boss = null where boss > 5",
                 "insert into cities values ('Kavala', 'GR', 70)"):
        r = c.query(both)
        n = lite.execute(both).rowcount
        if r[0] != "ok" or r[1] != n:
            wrong += 1
            print("FAIL: %s\n      rows changed: %r, sqlite: %d" % (both, r, n))
    compare("after changes")
    check("and again after UPDATE, DELETE and INSERT", wrong == 0)
    r = c.query("select count(*) from people")
    check("rows that were deleted are used again", r[2][0][0] == lite.execute("select count(*) from people").fetchone()[0]
          and os.path.getsize(os.path.join(c.data, "t", "people")) <= 16 + 5 * 20 + 15 * 49)


# ---- 2. what must be refused ----

REFUSED = [
    (1064, "selec 1"),
    (1054, "select * from people order by 9"),
    (1054, "select name from people order by 2"),
    (1064, "select from people"),
    (1064, "select * from people where"),
    (1064, "select 1 +"),
    (1064, "insert into people values (1, 'x'"),
    (1064, "select 'never ends"),
    (1064, "select 1 2 3 from people where"),
    (1146, "select * from nothere"),
    (1054, "select nothing from people"),
    (1054, "select name from people where nothing = 1"),
    (1054, "select q.name from people p"),
    (1054, "update people set nothing = 1"),
    (1054, "insert into people (nothing) values (1)"),
    (1052, "select name from people, cities"),
    (1049, "use nothere"),
    (1007, "create database t"),
    (1008, "drop database nothere"),
    (1050, "create table people (a int)"),
    (1051, "drop table nothere"),
    (1062, "insert into people (id, name) values (1, 'again')"),
    (1062, "insert into cities values ('athens', 'GR', 1)"),
    (1062, "update people set id = 2 where id = 1"),
    (1048, "insert into people (name) values (null)"),
    (1048, "update people set name = null where id = 1"),
    (1364, "insert into people (age) values (5)"),
    (1136, "insert into people (name, age) values ('x')"),
    (1136, "insert into cities values ('x', 'GR')"),
    (1136, "insert into people (name) values ('x'), ('y', 2)"),
    (1406, "insert into people (name) values ('a name that is much too long for the column')"),
    (1406, "update cities set country = 'GRC' where name = 'Athens'"),
    (1366, "insert into people (name, age) values ('x', 'old')"),
    (1264, "insert into people (name, age) values ('x', '99999999999')"),
    (1690, "select 2000000000 + 2000000000"),
    (1690, "select 100000 * 100000"),
    (1690, "select sum(pop * 1000000) from cities"),
    (1060, "create table two (a int, A int)"),
    (1068, "create table two (a int primary key, b int primary key)"),
    (1075, "create table two (a int auto_increment)"),
    (1118, "create table two (a varchar(200), b varchar(200))"),
    (1074, "create table two (a varchar(300))"),
    (1059, "create table a_name_that_is_too_long (a int)"),
    (1235, "create table two (a float)"),
    (1235, "select 7 / 2"),
    (1235, "select avg(age) from people"),
    (1235, "select distinct city from people"),
    (1235, "select city from people group by city order by count(*)"),
    (1235, "select * from people a left join cities c on a.city = c.name"),
    (1235, "select 1.5"),
    (1305, "select nosuchfunction(1)"),
    (1193, "select @@nosuchvariable"),
    (1046, None),                               # (a table with no database chosen: its own connection, below)
]


def refusals(c, port):
    wrong = 0
    before = c.query("select count(*) from people")[2][0][0]
    for code, q in REFUSED:
        if q is None:
            continue
        try:
            r = c.query(q)
            wrong += 1
            print("FAIL: not refused: %s -> %r" % (q, r))
        except Refused as e:
            if e.code != code:
                wrong += 1
                print("FAIL: %s\n      error %d %s, MariaDB says %d" % (q, e.code, e.text, code))
    c.close()
    c2 = Client(port)
    try:
        c2.query("select * from people")
        wrong += 1
    except Refused as e:
        wrong += e.code != 1046
    check("%d mistakes are refused with MariaDB's error numbers" % len(REFUSED), wrong == 0)
    check("and nothing was changed by them", c2.query("select count(*) from t.people")[2] == [(before,)]
          and c2.query("select name from t.people where id = 1")[2] == [("Anna",)])
    c = c2
    c.query("use t")
    try:
        c.query("select " + "1 + " * 400 + "1")
        ok = False
    except Refused as e:
        ok = e.code == 1153
    check("a statement that is too long is refused, and the connection lives", ok and c.query("select 1")[2] == [(1,)])
    r = c.query("select name from people where name = 'O''Neil' or name = \"x\\\"y\" or name = 'a\\\\b'")
    check("quotes inside strings", r[0] == "rows")
    c.query("create table q (s varchar(30))")
    c.query("insert into q values ('it''s'), (\"say \\\"hi\\\"\"), ('tab\\there'), ('100%'), ('a_b')")
    check("... are stored as they are meant", c.query("select s from q")[2] == [
        ("it's",), ('say "hi"',), ("tab\there",), ("100%",), ("a_b",)])
    check("LIKE with \\% and \\_", c.query("select s from q where s like '%\\%' or s like 'a\\_b'")[2] == [
        ("100%",), ("a_b",)])
    c.close()


# ---- logging in ----

def logins(port):
    c = Client(port)
    check("root comes in without a password at first", c.query("select user()")[2] == [("root@%",)])
    check("the version begins like MariaDB's", c.version.startswith("10."), c.version)
    c.query("create user 'anna'@'%' identified by 'fish and chips'")
    c.query("set password = password('secret')")
    c.close()
    for user, pw, ok in (("root", "", False), ("root", "wrong", False), ("root", "secret", True),
                         ("anna", "fish and chips", True), ("anna", "", False), ("nobody", "", False)):
        try:
            c = Client(port, user, pw)
            got = c.query("select user()")[2] == [(user + "@%",)]
            c.close()
        except Refused as e:
            got = False if e.code == 1045 else None
        check("%s with %s: %s" % (user, "'%s'" % pw if pw else "no password", "in" if ok else "refused"), got == ok)
    c = Client(port, "anna", "fish and chips", "t")
    check("a database named at login", c.query("select database()")[2] == [("t",)])
    c.query("set password for 'root' = password('')")
    c.query("drop user anna")
    c.close()
    try:
        Client(port, "anna", "fish and chips")
        ok = False
    except Refused:
        ok = True
    check("a user that was dropped stays out", ok)
    try:
        Client(port, "root", "", "nothere")
        ok = False
    except Refused as e:
        ok = e.code == 1049
    check("an unknown database at login is refused", ok)


# ---- MySQL Workbench: two connections at once, and what it asks; more clients ----

def workbench(port):
    """What MySQL Workbench 8.0 sends, read in its source (library/cdbc/src/driver_manager.cpp,
    backend/wbprivate/sqlide/wb_sql_editor_form.cpp and wb_sql_editor_tree_controller.cpp), in its
    order: it opens two connections and keeps both, one for the schema tree and one for the editor,
    and gives up when most of these are refused. Then the turns the server takes between them."""
    def connect(editor):
        c = Client(port)
        ok = c.query("SELECT current_user()")[2] == [("root@%",)]
        c.query("SET CHARACTER SET utf8")
        c.query("SET NAMES utf8")
        if editor:
            c.query("SET SQL_SAFE_UPDATES=1")
        else:
            ok &= c.query("SHOW SESSION VARIABLES LIKE 'sql_mode'")[2] == [("sql_mode", "STRICT_TRANS_TABLES")]
        ok &= isinstance(c.query("SELECT CONNECTION_ID()")[2][0][0], int)
        ok &= c.query("show character set where charset = 'utf8mb4'")[2] == []
        c.query("SET NAMES 'utf8'")
        ok &= c.query("SHOW SESSION STATUS LIKE 'Ssl_cipher'")[2] == []
        return c, ok

    try:
        aux, ok = connect(False)
        ed, ok2 = connect(True)         # while the first stays
    except (Refused, OSError, EOFError) as e:
        check("MySQL Workbench's two connections come in", False, str(e))
        return
    check("MySQL Workbench's two connections come in, one beside the other", ok and ok2)

    def var(name):
        r = ed.query("SHOW SESSION VARIABLES LIKE '%s'" % name)[2]
        return r[0][1] if r else None
    check("its questions about the server", var("sql_mode") == "STRICT_TRANS_TABLES"
          and var("version_comment") == "HellenDB" and var("version").startswith("10.")
          and var("lower_case_table_names") == "1" and var("wait_timeout") is None
          and ed.query("SELECT current_user()")[2] == [("root@%",)]
          and all(ed.query(q)[2] == [] for q in ("show engines", "show charset", "show collation"))
          and [r[0] for r in ed.query("show variables")[2]] == ["autocommit", "lower_case_table_names",
              "max_allowed_packet", "sql_mode", "version", "version_comment"])
    tables = aux.query("SHOW FULL TABLES FROM `t`")
    cols = aux.query("SHOW FULL COLUMNS FROM `t`.`people`")
    check("the schema tree: databases, tables, columns", "t" in [r[0] for r in aux.query("SHOW DATABASES")[2]]
          and tables[1] == ["Tables_in_t", "Table_type"] and ("people", "BASE TABLE") in tables[2]
          and cols[1] == ["Field", "Type", "Collation", "Null", "Key", "Default", "Extra", "Privileges", "Comment"]
          and cols[2][0][:7] == ("id", "int(11)", None, "NO", "PRI", None, "auto_increment")
          and cols[2][1][:4] == ("name", "varchar(20)", "latin1_swedish_ci", "NO"),
          "%r %r" % (tables, cols))
    check("... and no routines, triggers or indexes to list",
          all(aux.query(q)[2] == [] for q in ("SHOW PROCEDURE STATUS WHERE Db='t'",
              "SHOW FUNCTION STATUS WHERE Db='t'", "SHOW TRIGGERS FROM `t` LIKE 'people'",
              "SHOW INDEXES FROM `t`.`people`")))
    n = aux.query("select count(*) from t.people")[2][0][0]
    check("the editor: DO 1 (its ping), USE, SELECT ... LIMIT 0, 1000", ed.query("do 1")[0] == "ok"
          and ed.query("USE `t`")[0] == "ok" and len(ed.query("SELECT * FROM t.people LIMIT 0, 1000")[2]) == n
          and aux.query("select database()")[2] == [(None,)])

    third = Client(port)                # a third beside the two (plan item 91): logged in and answered,
    ok = third.query("select 6 * 7")[2] == [(42,)]          # turn by turn with the others
    ok = ok and aux.query("select database()")[2] == [(None,)] and third.query("select 1")[2] == [(1,)]
    check("a third client comes in beside the two, each answered in turn", ok)
    more = []                           # up to sixteen (on the PC; on LinCPC the M4's four sockets),
    try:                                # each logged in (the server answers a login to its end)
        for _ in range(13):
            more.append(Client(port))
        full = all(m.query("select 2")[2] == [(2,)] for m in more)
    except (Refused, OSError, EOFError):
        full = False
    late = socket.create_connection(("127.0.0.1", port), timeout=1)   # the seventeenth waits at the socket
    try:                                # that listens
        late.settimeout(1)
        late.recv(1)
        waits = False
    except socket.timeout:
        waits = True
    third.s.close()                     # (gone without a word)
    came = False
    try:
        late.settimeout(10)
        came = len(late.recv(1)) == 1   # (the greeting)
    except socket.timeout:
        pass
    late.close()
    for m in more:
        m.s.close()
    check("sixteen at once; the seventeenth waits until one has gone, then comes in", full and waits and came,
          "%s %s %s" % (full, waits, came))
    aux.s.close()
    check("and the one that stayed is still answered, its database still chosen",
          ed.query("select database()")[2] == [("t",)] and ed.query("select count(*) from people")[2] == [(n,)])
    ed.close()


# ---- 3. the terminal ----

def terminal(exe):
    for sql in sorted(glob.glob(os.path.join(TESTS, "*.sql"))):
        want = open(sql[:-4] + ".out").read()
        with tempfile.TemporaryDirectory() as data:
            boxes = ["-t"] if sql.endswith("-t.sql") else []
            got = subprocess.run([exe, "-d", data] + boxes, stdin=open(sql), stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, text=True, timeout=60).stdout
        ok = got == want
        check("hellendb < %s" % os.path.basename(sql), ok)
        if not ok:
            open(os.path.join(BUILD, os.path.basename(sql)[:-4] + ".got"), "w").write(got)
            w, g = want.split("\n"), got.split("\n")
            for i in range(max(len(w), len(g))):
                a, b = (w[i] if i < len(w) else None), (g[i] if i < len(g) else None)
                if a != b:
                    print("      line %d wanted: %r\n      line %d got:    %r" % (i + 1, a, i + 1, b))
                    break


# ---- hellendb as a client (plan item 76) ----

def client(exe):
    """The same scripts through hellendb -h, a client of a server: the same answers, as the terminal
    gives them; and a password asked for, an error's status, a server that is not there."""
    for sql in sorted(glob.glob(os.path.join(TESTS, "*.sql"))):
        want = open(sql[:-4] + ".out").read()
        with tempfile.TemporaryDirectory() as data:
            srv = Server(exe, data)
            try:
                boxes = ["-t"] if sql.endswith("-t.sql") else []
                got = subprocess.run([exe, "-h", "127.0.0.1", "-P", str(srv.port)] + boxes, stdin=open(sql),
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=120).stdout
            finally:
                srv.stop()
        # (a client sends a statement without its ; as mysql does: the error of a syntax quotes it so)
        want = re.sub(r";' at line", "' at line", want)
        ok = got == want
        check("hellendb -h server < %s: what the terminal gives" % os.path.basename(sql), ok)
        if not ok:
            open(os.path.join(BUILD, os.path.basename(sql)[:-4] + ".client"), "w").write(got)
            w, g = want.split("\n"), got.split("\n")
            for i in range(max(len(w), len(g))):
                a, b = (w[i] if i < len(w) else None), (g[i] if i < len(g) else None)
                if a != b:
                    print("      line %d wanted: %r\n      line %d got:    %r" % (i + 1, a, i + 1, b))
                    break
    with tempfile.TemporaryDirectory() as data:
        srv = Server(exe, data)
        try:
            run = lambda *a, **k: subprocess.run([exe, "-h", "127.0.0.1", "-P", str(srv.port)] + list(a),
                                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                                 timeout=30, **k)
            r = run("-e", "select nope")
            check("a client's error: MariaDB's text, status 1", r.returncode == 1 and "ERROR 1054" in r.stdout,
                  r.stdout)
            run("-e", "SET PASSWORD = PASSWORD('amstrad')")
            r1 = run("-e", "select 1")
            r2 = run("-pamstrad", "-e", "select user()")
            r3 = run("-p", "-e", "select 7", input="amstrad\n")
            check("a password: refused without it, -psecret, -p and typed",
                  "ERROR 1045" in r1.stdout and "root@%" in r2.stdout and "7" in r3.stdout,
                  r1.stdout + r2.stdout + r3.stdout)
            r = run("-pamstrad", "nosuchdb", "-e", "select 1")
            check("a database named at login that is not there: its error", "ERROR 1049" in r.stdout, r.stdout)
        finally:
            srv.stop()
    r = subprocess.run([exe, "-h", "127.0.0.1", "-P", "1", "-e", "select 1"], stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True, timeout=30)
    check("no server there: it says so", r.returncode == 1 and "cannot connect" in r.stdout, r.stdout)


# ---- the same on the CPC ----

def cpc():
    """HellenDB as LinCPC's user gets it: installed from its disc with the script
    that is on it, then tests/hdb/*.sql through it, and the service command."""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    sys.path.insert(0, os.path.join(ROOT, "tests"))
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    disc = os.path.join(ROOT, "dist", "lincpc-hdb.dsk")
    if not os.path.exists(disc):
        sys.exit("there is no dist/lincpc-hdb.dsk: make hdb")
    dsk = os.path.join(BUILD, "test.dsk")
    shutil.copy(disc, dsk)
    scripts = sorted(glob.glob(os.path.join(TESTS, "*.sql")))
    on_it = subprocess.run(["iDSK", dsk, "-l"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
    two = os.path.exists(os.path.join(BUILD, "HELLENDB.1"))    # (in its package, beside the first)
    with tempfile.TemporaryDirectory() as tmp:
        more = [f for f in scripts if os.path.basename(f)[:-4].upper().ljust(8) + ".SQL" not in on_it]
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "cpmtext.py")] + more + ["-d", tmp], check=True)
        for f in more:
            subprocess.run(["iDSK", dsk, "-i", os.path.join(tmp, os.path.basename(f).upper()), "-t", "2"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    if cpctest.disc_free(dsk)[0] < 0:
        sys.exit("FAIL: the test disc is full")
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))

    def sh(cmd, frames=3000):           # (a line of the shell holds 62 characters)
        assert len(cmd) <= 50, cmd
        s.line("clear; %s; echo rc=$?" % cmd)
        n = 0
        while not any(l.startswith("rc=") for l in s.screen()) and n < frames:
            s.frames(25)
            n += 25
        s.frames(10)
        return n / 50, any(l.startswith("rc=0") for l in s.screen())

    j0 = s.word(s.sym["JIFFIES"])       # cpk from the system disc, then HellenDB's disc in, and its packages
    ok = cctest.cpk(s, "hellendb", disc=dsk)
    t = ((s.word(s.sym["JIFFIES"]) - j0) & 0xFFFF) / 50
    t2, ok2 = sh("hellendb -e 'select 6 * 7'", 3000)
    if not check("cpk installs it and service from its disc (%.0f s; the program is in %s; it starts in %.1f s)"
                 % (t, "two files" if two else "one file", t2), ok and ok2 and "42" in s.text()):
        s.show("screen")
        return 1
    t, ok = sh("hellendb -h 10.0.0.1 -e 'select 1'", 3000)  # a client, with no network here
    check("as a client without a network: it says it cannot connect", not ok and "cannot connect" in s.text(),
          s.text)
    for i, sql in enumerate(scripts):
        name = os.path.basename(sql)[:-4]
        short = name[:8]                # (what the disc calls it)
        boxes = " -t" if name.endswith("-t") else ""
        sh("cp /media/fd0/%s.sql /tmp/a" % short)
        t, ok = sh("hellendb -d /tmp/d%d%s </tmp/a >/tmp/o" % (i, boxes), 90000)
        sh("cp /tmp/o /media/fd0/%s.out" % short, 6000)
        got = None
        with tempfile.TemporaryDirectory() as tmp:
            open(os.path.join(tmp, "d.dsk"), "wb").write(bytes(s.cpc.disc_image()))
            subprocess.run(["iDSK", "d.dsk", "-g", short.upper() + ".OUT"], cwd=tmp, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
            for f in os.listdir(tmp):   # (iDSK gives whole blocks: the text ends at the first #1A)
                if f.upper() == short.upper() + ".OUT":
                    got = open(os.path.join(tmp, f), "rb").read().split(b"\x1a")[0].decode("latin1")
        want = open(sql[:-4] + ".out").read()
        same = got is not None and got.rstrip("\n") == want.rstrip("\n")
        check("in LinCPC: hellendb < %s.sql gives what it gives on Linux (%.0f s on the CPC)" % (name, t), ok and same)
        if not (ok and same):
            if got is None:
                s.show("screen")
            else:
                open(os.path.join(BUILD, name + ".cpc"), "w").write(got)
                w, g = want.split("\n"), got.split("\n")
                for k in range(max(len(w), len(g))):
                    a, b = (w[k] if k < len(w) else None), (g[k] if k < len(g) else None)
                    if a != b:
                        print("      line %d wanted: %r\n      line %d got:    %r" % (k + 1, a, k + 1, b))
                        break
    # what was written is there for the next program (boxes-t.sql leaves its database behind)
    n = [os.path.basename(f) for f in scripts].index("boxes-t.sql")
    t, ok = sh("hellendb -d /tmp/d%d lib -e 'select * from books'" % n)
    check("tables written by one hellendb are read by the next (%.1f s)" % t,
          ok and "Zorba the Greek" in s.text() and "204" in s.text() and "Odyssey" not in s.text())
    if bad:
        s.show("screen")
    # the service: this emulator has no network, so it cannot stay; one that can stay does
    sh("service")
    listed = "hellendb: stopped" in s.text() and "telnetd: stopped" in s.text()
    t, ok = sh("service hellendb start", 3000)
    check("service lists HellenDB, and says that it did not start where there is no network",
          listed and not ok and "hellendb: did not start" in s.text())
    sh("echo nap:/bin/sleep 300 >>/etc/svctab")
    t, ok = sh("service nap start")
    up = ok and "nap: running, pid" in s.text()
    sh("ps")
    detached = any(l.split()[-1:] == ["sleep"] and "?" in l.split() for l in s.screen())
    t, ok = sh("service nap stop")
    down = ok and "nap: stopped" in s.text()
    t, ok = sh("service nap status")
    check("service starts a program without a terminal, finds it again and stops it",
          up and detached and down and not ok and "nap: stopped" in s.text())
    return 1 if bad else 0


def main():
    if "--cpc" in sys.argv[1:]:
        return cpc()
    exe = build_linux()
    with tempfile.TemporaryDirectory() as data:
        srv = Server(exe, data)
        try:
            c = Client(srv.port)
            c.data = data
            answers(c, exe)
            refusals(c, srv.port)
            logins(srv.port)
            workbench(srv.port)
        finally:
            out = srv.stop()
        check("the server ran clean (address and undefined behaviour checks)", "ERROR" not in out and "runtime error" not in out,
              out[-600:])
    terminal(exe)
    client(exe)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
