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

It is one source for two machines (`sdk/hellendb`, 4200 lines of C++): `tools/lcc.py` makes the LinCPC program of it, and `g++` a program for the PC that behaves the same, which is where most of its testing happens.

| | |
|---|---|
| ![hellendb](img/hellendb.png) | ![service](img/rvm-hellendb.png) |
| At the keyboard | As a service, in Retro Virtual Machine with the M4 add-on |

## 1. Installing

HellenDB is 65K, more than the boot disc has left, so it has a disc of its own, `dist/lincpc-hdb.dsk`, and a directory for the M4's SD card, `dist/sd/hdb`. It needs a RAM expansion (it is five banks of code). As root, from the disc:

```
root@lincpc:/root# mount /media/fd0
root@lincpc:/root# sh /media/fd0/hdbinst.sh
HellenDB is installed: hellendb, or service hellendb start
```

or from the SD card, with `dist/sd/hdb` copied to it as `/hdb`: `mount /mnt`, then `sh /mnt/hdb/hdbinst.sh`. The script copies `hellendb` to `/usr/bin` (65K: it just fits in one file of LinCPC), and `service`, the command that starts it as a service, which is a program of its own (the same one the boot disc has). `/usr/bin` is part of what LinCPC saves, so this is done once.

A system that was saved while `service` was still part of LinCPC itself has HellenDB in `/usr/bin` and no `service` there: run the script again, or copy that one file (`cp /mnt/hdb/service /usr/bin/service; chmod 755 /usr/bin/service`), then `sync`. Until then a `service hellendb start` in `/etc/rc` finds no command at boot.

`SHOP.SQL` on the same disc is an example to put to it: `hellendb -t < /media/fd0/shop.sql`.

## 2. At the keyboard

```
hellendb [-d directory] [-t] [database | -e "statement" | -s [-p port]]
```

`hellendb` reads statements and answers them; each ends with `;` and may go over several lines (a line of LinCPC's terminal holds 62 characters, a statement 640). `quit` leaves. `hellendb shop` begins in the database `shop`. `-e "statement"` does one statement and ends.

When its input is not a terminal it reads statements from it and prints the answers bare, columns separated by tabs, as `mysql -B` does: `hellendb < script.sql > answers.txt`. `-t` draws the boxes there too.

`-d` names the directory the databases are in. Without it that is `/var/lib/hellendb`, which is made when it is not there.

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

That is `hellendb -s` started without a terminal (see "Services" in [USAGE.md](USAGE.md)); what it has to say is in `/var/log/hellendb.log`. To have it at every boot, put the line `service hellendb start` in `/etc/rc`. It answers one client at a time: while one is connected, nobody else gets through. `-p` chooses another port.

From the PC, with the address `ifconfig` shows on the CPC:

```
mysql -h 192.168.1.50 -u root
```

**Passwords.** A fresh HellenDB lets `root` in without a password, from anywhere on the network: give it one first.

```sql
SET PASSWORD = PASSWORD('amstrad');
CREATE USER 'anna'@'%' IDENTIFIED BY 'fish and chips';
DROP USER anna;
```

Users are for logging in only: whoever is in may do everything. Passwords are kept as MariaDB keeps them for `mysql_native_password` (SHA-1 of SHA-1), in the file `hdb.users` of the data directory, and are checked without crossing the network; everything else does cross it as it is, statements and answers. Use it on a network you trust.

**While the service is up there is no room for a second `hellendb`** at the keyboard: the program takes 32 of the 64 pages of memory that all processes of LinCPC share, `init` and a shell take 8, and what is left, 24, is not enough for another copy (`Cannot allocate memory`). Ask over the network, or stop the service first. The small tools (`ls`, `ps`, `cat`, `service` ...) take 2 or 3 pages each and run beside it; `cc` does not fit.

## 4. Where the data is

A database is a directory and a table a file in it, in `/var/lib/hellendb` on the RAM file system. That is part of what LinCPC writes to `LINCPC.SAV`: with an M4 a few seconds after a change, otherwise at `sync`, `shutdown` or `reboot`. Reset before that and the changes are gone.

The tables cannot be put on the SD card or on a disc directly (`-d /mnt/...`): files there are read and written from start to end only, and a table needs to be written in the middle. The statement that tries says `ERROR 1030: Got an error from the file of table`.

A table file is 64K at most, which is what a file of the RAM file system holds.

## 5. The SQL it knows

```sql
CREATE DATABASE [IF NOT EXISTS] name          DROP DATABASE [IF EXISTS] name
USE name                                      SHOW DATABASES
CREATE TABLE [IF NOT EXISTS] name (column type [NOT NULL] [PRIMARY KEY | UNIQUE] [AUTO_INCREMENT], ...
                                   [, PRIMARY KEY (column)])
DROP TABLE [IF EXISTS] name                   SHOW TABLES
DESCRIBE name                                 SHOW COLUMNS FROM name
INSERT INTO name [(columns)] VALUES (...), (...)
UPDATE name SET column = expression, ... [WHERE ...]
DELETE FROM name [WHERE ...]
SELECT expressions | * | table.* FROM a [[INNER | CROSS] JOIN b ON ... | , b]
       [WHERE ...] [GROUP BY ...] [ORDER BY ... [ASC | DESC]] [LIMIT [offset,] n | LIMIT n OFFSET offset]
```

- **Types**: `INT` (32 bits), `VARCHAR(n)` and `CHAR(n)` with n up to 255. Strings compare as in MariaDB: no difference between capitals and small letters, blanks at the end do not count.
- **Expressions**: `+ - *`, `DIV`, `MOD`, `= <> != < <= > >=`, `AND OR NOT`, `IS [NOT] NULL`, `[NOT] LIKE` with `%` and `_`, `[NOT] IN (...)`, `[NOT] BETWEEN ... AND ...`, brackets; `NULL` behaves as in SQL (`1 AND NULL` is `NULL`, `0 AND NULL` is 0).
- **Functions**: `COUNT(*)`, `COUNT(x)`, `SUM`, `MIN`, `MAX`; `LENGTH`, `DATABASE()`, `USER()`, `VERSION()`, `LAST_INSERT_ID()`, `CONNECTION_ID()`.
- Names for columns and tables (`AS`), columns of two tables told apart with `table.column`, `ORDER BY` and `GROUP BY` by expression, by a name given with `AS` or by position (`ORDER BY 2 DESC`).
- One statement at a time: `a; b;` on one line is a syntax error.
- What clients send on their own is accepted and does nothing: `SET NAMES ...`, `SET autocommit = ...`, `BEGIN`, `COMMIT`, `ROLLBACK`; `SELECT @@version_comment` and a few such variables have answers.

It is strict, as MariaDB is in its strict mode: a value that does not fit its column is an error, not something else silently. Errors carry MariaDB's numbers and texts (`ERROR 1054 (42S22): Unknown column 'x' in 'field list'`), so a client reacts to them as it would to MariaDB's.

**What it does not know.** Where it understands what is asked it says so, `ERROR 1235 ... doesn't yet support`: `/` and decimal numbers (numbers are integers: write `DIV`), `AVG`, `DISTINCT`, `HAVING`, `LEFT JOIN`, more than two tables in a statement, keys of more than one column, `DEFAULT` with a value, the other `SHOW`s. The rest is a syntax error or an unknown function: subqueries, `ALTER TABLE`, `CREATE INDEX` (a key is checked by reading the table), dates and their functions, `CONCAT` and the other string functions. Transactions do not exist: `ROLLBACK` is accepted and rolls nothing back. Prepared statements are an unknown command.

**Limits**, which are those of the machine:

| | |
|---|---|
| a statement | 640 characters |
| a table | 16 columns, rows of 300 bytes, a file of 64K |
| names | 12 characters for a database or table (they are file names), 15 for a column |
| a `SELECT` | 2 tables, 16 columns in the answer, 4 columns to sort or group by, 4 of `COUNT SUM MIN MAX` |
| an expression | 64 parts in a statement, brackets 10 deep, 24 operators on top of each other |
| sorting | 500 to 750 rows, fewer the longer a row is (`ERROR 1038: Out of sort memory`); without `ORDER BY` and `GROUP BY` any number |
| clients | one at a time |

**How fast**: a statement on a small table takes 0.1 to 0.6 seconds over the network (Retro Virtual Machine, M4 add-on); the 36 statements of `SHOP.SQL` take 20 seconds at the keyboard, three of them for loading the program. There are no indexes: `WHERE` reads the whole table, a join reads the second table once for every row of the first.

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
| `exec.cpp` | does it: scans, joins by nested loops, sorts row numbers and reads the rows again, groups after sorting |
| `proto.cpp` | MariaDB's protocol: handshake, `mysql_native_password`, text result sets |
| `sha1.cpp` | SHA-1, for the passwords |
| `hellendb.cpp` | the terminal: boxes, tabs, the shell, `main` |
| `pf_lincpc.cpp`, `pf_linux.cpp` | files, directories, the terminal, sockets |

No `malloc`: a statement works in fixed buffers and a 1600-byte arena that is emptied for the next one. On LinCPC the program is five parts in five RAM banks, 65K in one file (69K in two, before the compiler learned to share repeated code), with 6.7K of data and 1.4K of stack in 32 pages of private memory. Getting it down to that from 48 pages is why `tools/lcc.py` now leaves strings in the code's banks where it can (see "Programs larger than a bank" in [SDK.md](SDK.md)). The stack is why expressions have limits: what calls itself checks `stackroom()` first and answers `ERROR 1436` instead of running out.

## 8. Tests

```bash
make test-hdb          # on the PC
make test-hdb-cpc      # inside LinCPC, in the emulator with the RAM expansion
```

`test-hdb` builds the PC program with the address and undefined-behaviour checkers on and talks to it over the network with a MariaDB client written for the test: 75 `SELECT`s whose answers are compared with SQLite's for the same data (another engine, by other people), before and after `UPDATE`, `DELETE` and `INSERT`; 53 mistakes that must be refused with MariaDB's error numbers and change nothing; logins with and without passwords, users made and dropped; and the three scripts of `tests/hdb` through the terminal, against answers that were read through once (`*.out`).

`test-hdb-cpc` installs the LinCPC program from its disc with the script on it and gives it the same three scripts: the answers must be those of the PC, character for character. It also tries `service`, which the script has installed, as far as an emulator without a network allows (`make test-service` is the test of `service` itself).

Tried by hand in Retro Virtual Machine with the M4 add-on, because nothing else here has a network: installed from the SD card; `service hellendb start`; the `mysql` client of MySQL 8.0 on Windows connecting, `SHOW`, `DESCRIBE`, `SELECT`s, an error; a password set and then a wrong one, none and the right one; a second user with a database named at login; a client that hangs up in the middle of a packet; stop and start; the line in `/etc/rc`, `sync`, a reset: the service up before anyone logs in, the data and the password still there; and a telnet session (`telnetd 2323`) open while a client asks the database, both answered, each still there after the other has gone. That last one failed at first: the kernel kept the socket a process waits for in one place for all processes, so two services waiting at once both woke for the client of one. It is fixed in the kernel (`sock_nap` in `src/k2/m4.asm`).

**Not tested**: real hardware; the `mariadb` client (only `mysql` was at hand) and graphical clients (MySQL Workbench, HeidiSQL, DBeaver ask the server many things at connect that HellenDB may refuse); tables near 64K and what happens when the RAM file system is full in the middle of a statement; two machines exchanging table files.
