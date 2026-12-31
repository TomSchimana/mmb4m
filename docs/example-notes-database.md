# Notes that stay

Keep notes in a database, find them again and tick them off, all from the shell.

A text file is quickly written and slowly searched. A database finds, counts and sorts for you, and SQLite keeps it in one file.

[![In a shell two notes are added and listed. The first is ticked off, and the list is shorter](images/example-notes-database.webp)](recordings/example-notes-database.cast)

## Try it

1. Save the program below as `notes.bas`.
2. Write something down and look at it:

   ```sh
   mmbasic notes.bas add buy milk
   mmbasic notes.bas
   ```

| Type | What it does |
| --- | --- |
| `notes.bas` | lists what is open |
| `notes.bas add buy milk` | adds a note |
| `notes.bas find milk` | lists the notes with that word |
| `notes.bas done 3` | ticks off number 3 |

The notes are in `notes.db` in your home folder. On Linux the [SQLite library](install.md#on-linux) must be there.

## How it works

**The first word is the verb**, the rest belongs to it. `FIELD$` takes the one, `MID$` the other:

```basic
line$ = "add buy milk"
verb$ = FIELD$(line$, 1, " ")
rest$ = TRIM$(MID$(line$, LEN(verb$) + 1), " ", "B")
PRINT "[" + verb$ + "] [" + rest$ + "]"
```

```text
[add] [buy milk]
```

**The table makes itself.** `CREATE TABLE IF NOT EXISTS` does nothing from the second time on.

**Question marks, not `+`.** What you typed goes into the statement through `?`. A note such as `Bo's birthday` would break it otherwise. In the shell put such a note into double quotes.

**Ticked off is not gone.** `done` becomes 1, and the list shows only notes with 0. So nothing is lost by a wrong number.

**One `SUB` for two lists.** `LIKE '%'` fits every note, so the list is a search for anything.

## The whole program

```basic title="notes.bas"
' Notes in a database: notes.bas add buy milk, notes.bas find milk, notes.bas done 3
OPTION EXPLICIT
DIM verb$ = LCASE$(FIELD$(MM.CMDLINE$, 1, " "))
DIM rest$ = TRIM$(MID$(MM.CMDLINE$, LEN(verb$) + 1), " ", "B")

SQL OPEN MM.INFO$(ENVVAR "HOME") + "/notes.db"
SQL EXEC "CREATE TABLE IF NOT EXISTS note(id INTEGER PRIMARY KEY, day TEXT, words TEXT, done INTEGER DEFAULT 0)"

SELECT CASE verb$
  CASE "add"
    IF rest$ = "" THEN PRINT "Use: add <text>" : SQL CLOSE : END 1
    SQL EXEC "INSERT INTO note(day, words) VALUES(date('now', 'localtime'), ?)", rest$
    PRINT "Noted: " + rest$
  CASE "done"
    SQL EXEC "UPDATE note SET done = 1 WHERE id = ?", VAL(rest$)
    PRINT CHOICE(SQL(ROWS), "Ticked off number ", "There is no number ") + rest$
  CASE "find"
    Show "%" + rest$ + "%"
  CASE ""
    Show "%"
  CASE ELSE
    PRINT "Use: add <text>, find <word>, done <number>, or nothing for the list"
END SELECT
SQL CLOSE

SUB Show(pattern$)
  LOCAL INTEGER n
  SQL QUERY "SELECT id, day, words FROM note WHERE done = 0 AND words LIKE ? ORDER BY id", pattern$
  DO WHILE SQL(NEXT)
    PRINT STR$(SQL(1), 3); "  "; SQL(2); "  "; SQL(3)
    INC n
  LOOP
  IF n = 0 THEN PRINT "Nothing there."
END SUB
```

## Make it yours

- **Its own command.** Two lines make it `notes` in every folder, see [Programs as commands](programs-as-commands.md).
- **See what is done.** A verb `old` with `WHERE done = 1`.
- **A date to do it by.** A column `due`, and `ORDER BY due`. Delete `notes.db` first, because the old table does not get the column.
