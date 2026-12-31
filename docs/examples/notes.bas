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
