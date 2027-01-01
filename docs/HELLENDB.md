# HellenDB: a database for LinCPC

HellenDB is a small relational database that speaks a part of MariaDB's SQL and MariaDB's client protocol. On LinCPC it runs two ways: at the keyboard, as `hellendb`, and as a **service** that waits on TCP port 3306 (through the M4 Board) for the clients that talk to MariaDB and MySQL: the `mariadb` and `mysql` command line programs, and whatever is built on their protocol.

```
pc> mysql -h 192.168.1.50 -u root -t
mysql> select * from t order by id;
+------+----------+------+
| id   | name     | n    |
+------+----------+------+
|    1 | amstrad  | 6128 |
|    2 | spectrum |   48 |
|    3 | c64      |   64 |
+------+----------+------+
```

It is one source for two machines (`sdk/hellendb`, 5900 lines of C++): `tools/lcc.py` makes the LinCPC program of it, and `g++` a program for the PC that behaves the same, which is where most of its testing happens.

| | |
|---|---|
| ![hellendb](img/hellendb.png) | ![service](img/rvm-hellendb.png) |
| At the keyboard | As a service, in Retro Virtual Machine with the M4 add-on |

## 1. Installing

HellenDB is the package `hellendb` for `cpk` ([CPK.md](CPK.md)), on the network and on its own disc, `dist/lincpc-hdb.dsk`. It needs a RAM expansion (it is five banks of code). As root:

```
root@lincpc:/root# cpk install hellendb              (or from its disc: cpk -s /media/fd0 install hellendb)
2 to install: service 1.0 hellendb 1.6
```

It puts `hellendb` in `/usr/bin` (116K, more than a file of LinCPC holds: `hellendb` and `hellendb.1` beside it), and the example `/usr/share/hellendb/shop.sql`. It brings the package `service`, the command that starts it as a service. `/usr/bin` is part of what LinCPC saves, so this is done once.

`SHOP.SQL` on the same disc is an example to put to it: `hellendb -t < /media/fd0/shop.sql`.

## 2. At the keyboard

```
hellendb [-d directory] [-t] [database | -e "statement" | -s [-p port]]
```

`hellendb` reads statements and answers them; each ends with `;` and may go over several lines (a line of LinCPC's terminal holds 62 characters, a statement 640). `quit` leaves. `hellendb shop` begins in the database `shop`. `-e "statement"` does one statement and ends.

When its input is not a terminal it reads statements from it and prints the answers bare, columns separated by tabs, as `mysql -B` does: `hellendb < script.sql > answers.txt`. `-t` draws the boxes there too.

`-d` names the directory the databases are in. Without it that is `/var/lib/hellendb`, which is made when it is not there.

### As a client

`hellendb -h host` sends the statements to a server elsewhere instead, HellenDB on another CPC or on the PC, or a MariaDB or MySQL, and shows the answers in the same boxes, as the `mysql` client does:

```
hellendb -h host [-P port] [-u user] [-p[password]] [-t] [database | -e "statement"]

root@lincpc:/root# hellendb -h 192.168.1.60 -p shop
Enter password: *******
HellenDB [shop]> select * from items;
```

`-P` is the port (3306), `-u` the user (`root`), `-psecret` the password, `-p` alone asks for it (shown as `*`); a database named at the end is used from the login on. It logs in with `mysql_native_password`, so the password itself does not cross the network; the statements and the answers do, as they are. Everything at the keyboard works as above, files of statements too; a statement whose answer is a box is sent twice, once for the widths of its columns. It needs the M4 Board's network (one of its four sockets); without it, `hellendb: cannot connect`.

## 3. As a service

```
root@lincpc:/root# service hellendb start
hellendb: running, pid 6
root@lincpc:/root# service
telnetd: stopped
hellendb: running, pid 6
root@lincpc:/root# service hellendb stop
hellendb: stopped
```

That is `hellendb -s` started without a terminal (see "Services" in [USAGE.md](USAGE.md)); what it has to say is in `/var/log/hellendb.log`. To have it at every boot, put the line `service hellendb start` in `/etc/rc`. It answers several clients at a time, a statement of one, then of the next (MySQL Workbench alone comes with two connections and keeps both): on LinCPC as many as the M4 Board has sockets free, which is four when nothing else uses one (`telnetd` takes one), on the PC sixteen; one more gets through when one of them has gone. `-p` chooses another port.

From the PC, with the address `ifconfig` shows on the CPC:

```
mysql -h 192.168.1.50 -u root
```

In the 1984 emulator the address `ifconfig` shows (192.168.1.100) is made up by 1984: the service listens on the PC that runs it, so a client on that PC connects to `127.0.0.1`, and one elsewhere to that PC's address.

**MySQL Workbench.** A new connection with the hostname as above, port 3306, user `root`, and in its SSL tab *Use SSL: No* (HellenDB has none). Workbench may say that it does not know the server's version: *Continue Anyway*. Its schema tree lists the databases, their tables and their columns, with types and keys; the editor runs statements, and *Select Rows* shows a table. **Rows are changed in the grid** (since 1.6): a cell typed over, a row added or taken away, then *Apply*. The table needs a primary key, or a `UNIQUE` column that is `NOT NULL`, and the `SELECT` must have that column; Workbench writes each change as a prepared statement of its own, and nothing holds them together: HellenDB has no transactions, so with an error in the third the first two are done. *Alter Table* finds what it needs in `SHOW CREATE TABLE` and sends `ALTER TABLE`. What HellenDB does not have stays empty or says so in the output panel: the table inspector, the query statistics and the server's status pages are not there.

**mysqldump** writes a table's definition and rows (it says that it has no status information for a table, and goes on):

```bash
mysqldump -h 192.168.1.50 -u root --skip-lock-tables --skip-triggers --no-tablespaces --column-statistics=0 --force mydb > mydb.sql
```

**Passwords.** A fresh HellenDB lets `root` in without a password, from anywhere on the network: give it one first.

```sql
SET PASSWORD = PASSWORD('amstrad');
CREATE USER 'anna'@'%' IDENTIFIED BY 'fish and chips';
DROP USER anna;
```

Users are for logging in only: whoever is in may do everything. Passwords are kept as MariaDB keeps them for `mysql_native_password` (SHA-1 of SHA-1), in the file `hdb.users` of the data directory, and are checked without crossing the network; everything else does cross it as it is, statements and answers. Use it on a network you trust.

**Memory beside the service.** The program takes 35 of the 127 pages of memory that all processes of LinCPC share on a CPC with a RAM expansion; `init` and a shell take 8, and some 84 are left: the editor (32), `cc` (44), a C# program or the small tools (`ls`, `ps`, `cat`, `service` ..., 2 or 3 pages each) run beside it, and a program that needs more lies over the sleeping service's pages, which wait in the pool until it answers again. (Before the screen moved to base RAM page 1 there were 64 pages, and only the small tools fitted.) While nobody is connected the service sleeps in the system; while a client is, it looks at its clients and for a second one, at the longest every 0.64 s when nothing happens, and each time a program that lies over its pages gives them back for a moment: a client left connected slows such a program down.

## 3a. HellenDB Workbench

On LinCPC's desktop (`startx`, [DESKTOP.md](DESKTOP.md)) HellenDB has a window of its own: the package `workbench` (`cpk install workbench`, or Install in Apps), which brings `hellendb` too. Its entry in the start menu is **HellenDB Workbench**.

On the left the databases and, under them, the tables of the one chosen: a click on a database uses it, a click on a table shows its rows (`SELECT * FROM table LIMIT 100`). On the right, the statement: type it into its line (DEL rubs out, the cursor keys move, a click puts the cursor there) and RETURN runs it. The answer comes below, the names of the columns in inverse, each column as wide as what it holds (20 characters at most), with a scroll bar and arrows that move it across; 200 rows at most are shown. The status line says how many rows there were, or the error, which the grid also shows whole. The menus: **Database** (Refresh, Quit) and **Query** (Run, Clear, Tables, Databases).

It is a C# program (`sdk/hellendb/workbench.cs`, `LinCPC.Desktop`). It runs `hellendb` beside it, through two pipes: one hellendb for all the statements, so its 116K are loaded once, at the start. That is the local data directory, `/var/lib/hellendb`, the one `hellendb` at the keyboard and the service use (`workbench -d directory` for another). As with a second `hellendb` at the keyboard, stop the service first (`service hellendb stop`): two programs writing the same tables at once would spoil them. Not yet: a server elsewhere on the network, and editing rows in the grid (an `UPDATE` typed does it).

`make test-workbench` installs it as a user would (hellendb with `cpk` from its disc) and goes through it on the desktop in the 1MB emulator.

## 3b. Forms and reports

**Forms** on the desktop (`cpk install deskforms`; plan item 260) is for who has something to note down rather than statements to write.

- **A row as a form**, a line for each column. Cursor keys up and down go from line to line, left and right from row to row; RETURN takes a line and goes on, and what was written is in the table when one leaves the row. *New*, *Save*, *Delete*, *Find* in the line with the cursor; ESC: as it was. *View, Table* shows the rows below each other.
- **New tables** without `CREATE TABLE`: a line for each column, such as `title text 40`, `price number`, `customer number of customers`. The column `id`, which counts by itself, comes along.
- **Columns from another table**: where an order has the customer 7 the form shows `7  Maria Papa`, and who writes `mar` there gets the 7. `customer number of customers` sets that up; in *View, Design* it is `customers.id.name`: the table, its key, what is to be seen.
- **The design of the form**: names for people, which columns show, in which order.
- **Reports**: a title, which rows (`price > 10`), sorted and grouped by which columns, the widths, and sums of numbers, for each group and for all. *Show* opens it in Markdown, *Print* sends it to the printer ([USAGE.md](USAGE.md#24-printing)), *Save* writes a `.md` file.

The designs are kept in `~/.forms/BASE/TABLE`. To change or delete a row its table needs a `PRIMARY KEY`, or a column that is `UNIQUE` and `NOT NULL`; any other can be looked at. Sixteen columns, rows of 300 bytes. As with the Workbench, stop the service first, or work with it: `deskforms -h 127.0.0.1 -u root`, or a MariaDB elsewhere.

```
# What we sold

## Who: Maria Papa

|       Id |     Euro | What                 |
|---------:|---------:|----------------------|
|        1 |       12 | Bread                |
|        3 |     1050 | Oil                  |
| Sum      |     1062 |                      |

2 rows
```

`sdk/desk/forms.cpp`, and `sdk/hellendb/asksql.h`, with which any C++ program can have hellendb beside it: `db_start("")`, `db_ask("select ...")`, `db_line(line, size)`. `make test-forms` goes through all of this but the printer and a server elsewhere, which have not been tried.

## 4. Where the data is

A database is a directory and a table a file in it, in `/var/lib/hellendb` on the RAM file system. That is part of what LinCPC writes to `LINCPC.SAV`: with an M4 a few seconds after a change, otherwise at `sync`, `shutdown` or `reboot`. Reset before that and the changes are gone.

The tables cannot be put on the SD card or on a disc directly (`-d /mnt/...`): files there are read and written from start to end only, and a table needs to be written in the middle. The statement that tries says `ERROR 1030: Got an error from the file of table`.

A file of the RAM file system holds 64K at most. A table that is larger goes on in more files beside the first, `+1name`, `+2name` and so on, and its indexes in `-1name`, `-2name`: sixteen files each, so a table can have about 1MB (and what the RAM and the swap file hold; until 1.5 it was one file). Nobody has to know of them: `SHOW TABLES` lists the table once, `DROP TABLE` takes them all. A table of version 1.5 is as it was.

## 5. The SQL it knows

```sql
CREATE DATABASE [IF NOT EXISTS] name          DROP DATABASE [IF EXISTS] name
USE name                                      SHOW DATABASES [LIKE 'pattern']
SHOW [FULL] TABLES [FROM db] [LIKE 'pattern'] SHOW [FULL] COLUMNS FROM table [LIKE 'pattern']
SHOW [SESSION | GLOBAL] VARIABLES [LIKE 'pattern']
CREATE TABLE [IF NOT EXISTS] name (column type [NOT NULL] [PRIMARY KEY | UNIQUE] [AUTO_INCREMENT], ...
                                   [, PRIMARY KEY (column)] [, UNIQUE [name] (column)] [, KEY [name] (column)])
DROP TABLE [IF EXISTS] name                   DESCRIBE name
ALTER TABLE name change, change ...           RENAME TABLE name TO name
SHOW CREATE TABLE name
CREATE [UNIQUE] INDEX name ON table (column)  DROP INDEX name ON table
SHOW INDEX FROM table                         EXPLAIN SELECT ...
INSERT INTO name [(columns)] VALUES (...), (...)
UPDATE name SET column = expression, ... [WHERE ...]
DELETE FROM name [WHERE ...]
SELECT [DISTINCT] expressions | * | table.*
       FROM a [[INNER | CROSS | LEFT | RIGHT] JOIN b ON ... | , b]
       [WHERE ...] [GROUP BY ...] [HAVING ...] [ORDER BY ... [ASC | DESC]] [LIMIT [offset,] n | LIMIT n OFFSET offset]
```

The changes of `ALTER TABLE`:

```sql
ADD [COLUMN] column type ... [FIRST | AFTER column]           DROP [COLUMN] column
MODIFY [COLUMN] column type ... [FIRST | AFTER column]        CHANGE [COLUMN] column newname type ... [FIRST | AFTER column]
ADD PRIMARY KEY (column)                                      DROP PRIMARY KEY
ADD [UNIQUE] {INDEX | KEY} [name] (column)                    DROP {INDEX | KEY} name
RENAME [TO] name    RENAME COLUMN column TO name              RENAME {INDEX | KEY} name TO name
AUTO_INCREMENT = number
```

- **Types**: `INT` (32 bits), `VARCHAR(n)` and `CHAR(n)` with n up to 255. Strings compare as in MariaDB: no difference between capitals and small letters, blanks at the end do not count.
- **Expressions**: `+ - *`, `DIV`, `MOD`, `= <> != < <= > >=`, `AND OR NOT`, `IS [NOT] NULL`, `[NOT] LIKE` with `%` and `_`, `[NOT] IN (...)`, `[NOT] BETWEEN ... AND ...`, brackets; `NULL` behaves as in SQL (`1 AND NULL` is `NULL`, `0 AND NULL` is 0).
- **Functions**: `COUNT(*)`, `COUNT(x)`, `SUM`, `AVG`, `MIN`, `MAX`, each also `(DISTINCT x)`, all of a statement of the same x; `LENGTH`, `DATABASE()`, `USER()`, `VERSION()`, `LAST_INSERT_ID()`, `CONNECTION_ID()`.
- Names for columns and tables (`AS`), columns of two tables told apart with `table.column`, `ORDER BY` and `GROUP BY` by expression, by a name given with `AS` or by position (`ORDER BY 2 DESC`).
- `AVG` gives four places behind the point, as MariaDB does (`385.6667`): to be shown, compared (`HAVING AVG(price) > 100`), not to be reckoned with. Its sum has 64 bits, that of `SUM` 32.
- `HAVING` knows the names `AS` gives. `SELECT DISTINCT` is sorted by what it gives; the columns of its `ORDER BY` must be among them.
- One statement at a time: `a; b;` on one line is a syntax error.
- What clients send on their own is accepted and does nothing: `SET NAMES ...`, `SET autocommit = ...`, any other `SET`, `DO ...`, `BEGIN`, `COMMIT`, `ROLLBACK`; `SELECT @@version_comment` and a few such variables have answers, and `SHOW VARIABLES` lists them. The `SHOW`s of what HellenDB has none of answer with no rows: `STATUS`, `ENGINES`, `CHARSET`, `CHARACTER SET`, `COLLATION`, `TRIGGERS`, `PROCEDURE STATUS`, `FUNCTION STATUS`. `SHOW FULL` adds what MariaDB adds: the type of a table (`BASE TABLE`), and of a column its collation, privileges and comment.

It is strict, as MariaDB is in its strict mode: a value that does not fit its column is an error, not something else silently. Errors carry MariaDB's numbers and texts (`ERROR 1054 (42S22): Unknown column 'x' in 'field list'`), so a client reacts to them as it would to MariaDB's.

**What it does not know.** Where it understands what is asked it says so, `ERROR 1235 ... doesn't yet support`: `/` and decimal numbers (numbers are integers: write `DIV`), more than two tables in a statement, keys of more than one column, `ORDER BY` something else than the `GROUP BY` has, `DISTINCT` of two different things in one statement or together with `GROUP BY`, `DEFAULT` with a value, the other `SHOW`s. The rest is a syntax error or an unknown function: subqueries, dates and their functions, `CONCAT` and the other string functions. Transactions do not exist: `ROLLBACK` is accepted and rolls nothing back.

**Prepared statements** (the protocol's: `mysql_stmt_prepare` and what other languages' clients make of it, not `PREPARE` typed as a statement) work since 1.6: sixteen at a time for each client, up to 16 values for `?` in each, numbers of 32 bits, strings and `NULL`. The rows then come in the binary form. How many columns an answer has is said when it comes, not when the statement is prepared. They wait in files, `/tmp/.hdb.*`.

**Limits**, which are those of the machine:

| | |
|---|---|
| a statement | 640 characters |
| a table | 16 columns, rows of 300 bytes, 16 files of 64K, 65,534 rows |
| names | 12 characters for a database or table (they are file names), 15 for a column |
| a `SELECT` | 2 tables, 16 columns in the answer, 4 columns to sort or group by, 4 of `COUNT SUM AVG MIN MAX` |
| an expression | 64 parts in a statement, brackets 10 deep, 24 operators on top of each other |
| sorting | 500 to 750 rows, fewer the longer a row is (`ERROR 1038: Out of sort memory`); of `SELECT DISTINCT` only the different ones count; without `ORDER BY` and `GROUP BY` any number |
| clients | four at a time on LinCPC (the M4 Board's four sockets, less what other programs use), sixteen on the PC |

**How fast**: a statement on a small table takes 0.1 to 0.6 seconds over the network (Retro Virtual Machine, M4 add-on); the 36 statements of `SHOP.SQL` take 20 seconds at the keyboard, three of them for loading the program. With an index a statement does not have to read the whole table. In a table of 240 rows (the 576K emulator, at the keyboard):

| | version 1.4, no indexes | 1.5 |
|---|---|---|
| a row by its primary key | 2.5 s | 0.45 s |
| `COUNT(*)` of the 6 rows with one value of a `KEY` column | 2.5 s | 0.5 s |
| a row inserted (is its primary key there already?) | 2.3 s | 0.45 s |
| the 240 rows inserted, 20 at a time | 253 s | 35 s |
| joined with 40 rows by their primary key | 106 s | 10 s |

### ALTER TABLE

What only concerns names, keys or the counter is written into the table's file as it is (a new key makes the indexes anew). Anything else makes a new table beside the old one, `#alter`, puts every row into it as it is to be, and only then takes the old one away: it needs that much room while it works, and a mistake on the way (a value too long for the new type, one twice where the key allows it once) leaves all as it was. A column that is added is `NULL` in the rows there are, 0 or an empty string if it is `NOT NULL`, and one that is `AUTO_INCREMENT` numbers them. On the CPC a table of 280 rows takes 20 seconds.

### Indexes

`PRIMARY KEY` and `UNIQUE` columns have an index by themselves; `KEY (column)` in `CREATE TABLE` or `CREATE INDEX name ON table (column)` gives one to another column. An index is of one column: of `KEY (a, b)` the first.

- **When it is used**: in `SELECT`, `UPDATE` and `DELETE` for `column = value` that stands by itself in the `WHERE` or is put together with others by `AND`; in a join for `a.column = b.column`, where HellenDB reads the table without the index first and looks up the other. A string column is only looked up by a string. Not for `<`, `>`, `LIKE`, `OR`, `ORDER BY`.
- **`EXPLAIN SELECT ...`** says how it would be done, with MariaDB's columns: `type` is `ALL` when every row is read, `const`, `eq_ref` or `ref` when an index named in `key` finds them.
- **What it costs**: each index is updated with every row that changes, 0.03 s a row, and takes 256 bytes and 4 for each row. All indexes of a table are in one file, `.table`, beside the table's, and where 64K are not enough (more than 64K / (4 x indexes) rows, 5400 with three of them) in more of them.
- **It cannot be wrong for long**: the file says for which state of the table it was right. If it is not there (a table of version 1.4), or a change was cut off, or the columns with an index are others, HellenDB makes it anew from the table by itself.
- In a large table a chain grows long: 128 of them share the rows, so with 10,000 rows a lookup by a primary key goes through some 40 places on the average.
- `SHOW INDEX FROM table` lists them; `DROP INDEX name ON table` takes one away, but not the primary key's.

## 6. On the PC

```bash
make hellendb                     # g++ → build/hellendb
build/hellendb -d data            # at the keyboard
build/hellendb -d data -s -p 3307 # as a server
```

The same source, with `sdk/hellendb/pf_linux.cpp` underneath instead of `pf_lincpc.cpp`: those two files are all that knows the system. Table files have their numbers written byte by byte in a stated order, so one made on either machine should read on the other (not tried: a file that crosses on a CP/M disc comes out longer, in whole 128-byte records, and would have to be cut).

## 7. How it is built

| File | |
|---|---|
| `hdb.h` | what the parts share: limits, the types, the `pf_` functions |
| `store.cpp` | tables as files: a 16-byte header, 20 bytes a column, then rows of one size (a byte "in use", two of NULL bits, the columns) |
| `sql.cpp` | reads a statement into a small tree (no memory is allocated: 64 nodes, the text itself holds the names) |
| `index.cpp` | indexes: which rows have a value, in a file beside the table |
| `alter.cpp` | `ALTER TABLE` (its changes are read by `sql.cpp` when the table is there, and done to a copy of the definition), `SHOW CREATE TABLE` |
| `exec.cpp` | does it: chooses an index or reads all, joins by nested loops, sorts row numbers and reads the rows again, groups after sorting |
| `proto.cpp` | MariaDB's protocol: handshake, `mysql_native_password`, text and binary result sets, prepared statements; several clients by turns |
| `sha1.cpp` | SHA-1, for the passwords |
| `hellendb.cpp` | the terminal: boxes, tabs, the shell, `main` |
| `client.cpp` | the client (`-h`): the other side of the protocol, the same boxes |
| `pf_lincpc.cpp`, `pf_linux.cpp` | files, directories, the terminal, sockets |

No `malloc`: a statement works in fixed buffers and a 1600-byte arena that is emptied for the next one. On LinCPC the program is eight parts in eight RAM banks, 116K in two files (94K in six before `ALTER TABLE`, large tables and prepared statements), with 7.3K of data and 1.4K of stack in 35 pages of private memory. Getting it down to that from 48 pages is why `tools/lcc.py` now leaves strings in the code's banks where it can (see "Programs larger than a bank" in [SDK.md](SDK.md)). The stack is why expressions have limits: what calls itself checks `stackroom()` first and answers `ERROR 1436` instead of running out.

## 8. Tests

```bash
make test-hdb          # on the PC
make test-hdb-cpc      # inside LinCPC, in the emulator with the RAM expansion
```

`test-hdb` builds the PC program with the address and undefined-behaviour checkers on and talks to it over the network with a MariaDB client written for the test: 127 `SELECT`s whose answers are compared with SQLite's for the same data (another engine, by other people), before and after `UPDATE`, `DELETE` and `INSERT`, without and with indexes; 400 changes at random to a table with indexes, to one without and to SQLite's, which must agree after each; `ALTER TABLE` step by step and 250 times at random beside a model of the table; a table of 9000 rows in eight files against SQLite; every `SELECT` again as a prepared statement; 64 mistakes that must be refused with MariaDB's error numbers and change nothing; logins with and without passwords, users made and dropped; what MySQL Workbench asks over its two connections, in its order (read in its source: a connection is refused there when most of it is), and a third client that gets in when one of the two has gone; and the five scripts of `tests/hdb` through the terminal, against answers that were read through once (`*.out`).

`test-hdb-cpc` installs the LinCPC program from its disc with the script on it and gives it the same five scripts (a table of 72K among them): the answers must be those of the PC, character for character. It also tries `service`, which the script has installed, as far as an emulator without a network allows (`make test-service` is the test of `service` itself).

Tried in 1984 (the 1985 fork, which has the M4's server sockets; its Linux build, headless), whose M4 uses the PC's sockets: LinCPC booted from a disc whose `/etc/rc` started `hellendb -s` from the SD card, and the questions of MySQL Workbench of `test-hdb` came from the PC over two connections at once, all answered as on the PC (some 35 statements in 10 s); a third client was refused while the two were in (the board listens on no socket then) and got in when one of them had gone.

Tried by hand in Retro Virtual Machine with the M4 add-on, because nothing else here has a network: installed from the SD card; `service hellendb start`; the `mysql` client of MySQL 8.0 on Windows connecting, `SHOW`, `DESCRIBE`, `SELECT`s, an error; a password set and then a wrong one, none and the right one; a second user with a database named at login; a client that hangs up in the middle of a packet; stop and start; the line in `/etc/rc`, `sync`, a reset: the service up before anyone logs in, the data and the password still there; and a telnet session (`telnetd 2323`) open while a client asks the database, both answered, each still there after the other has gone. That last one failed at first: the kernel kept the socket a process waits for in one place for all processes, so two services waiting at once both woke for the client of one. It is fixed in the kernel (`sock_nap` in `src/k2/m4.asm`).

Tried by hand on the PC (version 1.6): MySQL's own client library (`libmysql` 9.7), which prepared, bound, did and fetched statements as Workbench does; `mysql` and `mysqldump` 8.0.

**Not tested**: real hardware; the `mariadb` client (only `mysql` was at hand); MySQL Workbench itself (its questions and what its grid sends were read in its source, and the tests replay them), and other graphical clients (HeidiSQL, DBeaver ask the server many things at connect that HellenDB may refuse); several clients at once on a real M4 or in Retro Virtual Machine (if their board cannot listen again while a connection is open, the second client is refused and the first goes on as before); what happens when the RAM file system is full in the middle of a statement; two machines exchanging table files.
