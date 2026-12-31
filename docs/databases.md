# Databases

Store thousands of records in one file and ask for the ones you need, with SQLite.

![Three members are put into a database at the prompt and come back sorted by their points](images/databases.webp)

```basic
SQL OPEN "club.db"
SQL EXEC "CREATE TABLE IF NOT EXISTS member(id INTEGER PRIMARY KEY, name TEXT, points INTEGER)"
SQL EXEC "INSERT INTO member(name, points) VALUES(?, ?)", "Ada", 12
SQL EXEC "INSERT INTO member(name, points) VALUES(?, ?)", "Bo", 40

SQL QUERY "SELECT name, points FROM member WHERE points > ? ORDER BY name", 10
DO WHILE SQL(NEXT)
  PRINT SQL(1); TAB(8); SQL(2)
LOOP
SQL CLOSE
```

```text
Ada     12
Bo      40
```

`SQL EXEC` does something, `SQL QUERY` asks. `SQL(NEXT)` goes to the next row and gives 0 after the last one, and `SQL(1)` is the first column of that row.

> [!TIP]
> Always put values in with `?` and never with `+`. A name such as `O'Hara` would break the statement otherwise.

## Work with records

A [record](records.md) can be a row. `SQL CREATE` makes the table from the `TYPE`, with a column for each field:

```basic
TYPE Member
  id AS INTEGER
  name AS STRING LENGTH 20
  points AS INTEGER
END TYPE
DIM m AS Member

SQL OPEN "records.db"
SQL CREATE Member
m.name = "Cleo" : m.points = 7
SQL INSERT m
PRINT "Saved as number"; m.id

SQL QUERY "SELECT * FROM member"
DO WHILE SQL(FETCH m)
  PRINT m.id; " "; m.name; m.points
LOOP
SQL CLOSE
```

```text
Saved as number 1
 1 Cleo 7
```

The field `id` gets the number SQLite gives the row. Set `m.id = 0` before you insert the next one from the same record.

## Fill an array at once

```basic
DIM name$(9), n
SQL OPEN "club.db"
n = SQL(SELECT "SELECT name FROM member ORDER BY points DESC", name$())
PRINT n; " found, first is "; name$(0)
SQL CLOSE
```

```text
 2 found, first is Bo
```

## Make many changes fast

Put them between `BEGIN` and `COMMIT`. SQLite then writes to the disk once and not a thousand times:

```basic
SQL OPEN ":memory:"
SQL EXEC "CREATE TABLE n(v INTEGER)"
SQL EXEC "BEGIN"
FOR i = 1 TO 1000
  SQL EXEC "INSERT INTO n VALUES(?)", i
NEXT
SQL EXEC "COMMIT"
SQL QUERY "SELECT count(*), sum(v) FROM n"
IF SQL(NEXT) THEN PRINT SQL(1), SQL(2)
SQL CLOSE
```

```text
 1000	 500500
```

`ROLLBACK` in place of `COMMIT` undoes everything since `BEGIN`. A database named `":memory:"` is gone when the program ends.

On Linux the SQLite library must be there, on Debian and Ubuntu `libsqlite3-0`. What you can write in a statement is described by [SQLite](https://www.sqlite.org/lang.html). [Notes that stay](example-notes-database.md) is a whole program.
