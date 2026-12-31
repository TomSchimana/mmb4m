# Read and write files

Save what a program knows into a file, read it back, and work through a whole folder.

![A program in the terminal that prints a letter with a number before each line](images/files.webp)

```basic
OPEN "shopping.txt" FOR OUTPUT AS #1
PRINT #1, "Milk"
PRINT #1, "Bread"
CLOSE #1

OPEN "shopping.txt" FOR INPUT AS #1
DO WHILE NOT EOF(#1)
  LINE INPUT #1, item$
  PRINT "- "; item$
LOOP
CLOSE #1
```

```text
- Milk
- Bread
```

`#1` is the number of the open file. A program can have **128** files open at once.

| Open it `FOR` | What happens |
| --- | --- |
| `INPUT` | reads, and stops with an error if the file is not there |
| `OUTPUT` | writes a new file and replaces an old one of that name |
| `APPEND` | writes at the end of the file |
| `RANDOM` | reads and writes anywhere, `SEEK #1, 100` goes to a place |

> [!WARNING]
> `OUTPUT` empties an existing file at once, without a question.

## Check before you open

```basic
file$ = "scores.txt"
IF MM.INFO(EXISTS FILE file$) THEN
  PRINT "Found"
ELSE
  PRINT "No scores yet"
ENDIF
```

```text
No scores yet
```

## Where files are

A name without a folder means the folder you started `mmbasic` in, not the folder of the program. `MM.INFO$(PATH)` is the folder of the program, so this finds a file beside it from everywhere:

```basic
OPEN MM.INFO$(PATH) + "shopping.txt" FOR INPUT AS #1
PRINT LOF(#1); " bytes"
CLOSE #1
```

```text
 13 bytes
```

`~/notes.txt` means your home folder. `A:/`, `B:/` and `C:/` are [three folders of MMBasic](your-files.md).

## Go through a folder

`DIR$` gives the first name that fits, and the next one each time you call it without a value:

```basic
MKDIR "notes"
FOR i = 1 TO 3
  OPEN "notes/day" + STR$(i) + ".txt" FOR OUTPUT AS #1
  PRINT #1, "Day"; i
  CLOSE #1
NEXT
name$ = DIR$("notes/*.txt", FILE)
DO WHILE name$ <> ""
  INC count
  name$ = DIR$()
LOOP
PRINT count; " files"
```

```text
 3 files
```

## Copy, rename, delete

```basic
COPY "shopping.txt" TO "old.txt"
RENAME "old.txt" AS "last-week.txt"
KILL "last-week.txt"
MKDIR "archive"
CHDIR "archive"
CHDIR ".."
RMDIR "archive"
```

`KILL` deletes at once and does not use the bin. `COPY` and `RENAME` replace a file of the same name without a question. `FILES` lists the folder at the prompt, and `FM` opens a [file manager](running.md#the-file-manager).

## Keep variables for the next time

For a high score you need no file of your own:

```basic
VAR RESTORE
INC visits
PRINT "Visit number"; visits
VAR SAVE visits
```

```text
Visit number 1
```

All programs share this store, so choose names no other program uses. `VAR CLEAR` empties it.
