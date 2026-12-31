# Tidy up a folder

Sort the files of a full folder into folders for pictures, documents and music.

Downloads pile up. The program looks at the ending of each file and moves it to where it belongs. Before it moves anything it shows you what it would do.

[![In a shell the program first lists five files and their new folders, then moves them](images/example-tidy.webp)](recordings/example-tidy.cast)

## Try it

1. Save the program below as `tidy.bas`.
2. Look at what it would do. Nothing is moved yet:

   ```sh
   mmbasic tidy.bas ~/Downloads
   ```

3. When you agree, add `yes`:

   ```sh
   mmbasic tidy.bas ~/Downloads yes
   ```

> [!WARNING]
> There is no way back but by hand. Try it with a copy of a folder first.

## How it works

**First the names, then the work.** `DIR$` goes through a folder one file at a time. Moving files meanwhile would confuse it, so all names go into an array first. It takes 1000 files at a time. Start the program again for the rest.

**The ending decides.** `KindOf$` goes back from the end to the last dot. `SELECT CASE` turns what follows into the name of a folder. An ending it does not know gives an empty name, and the file stays:

```basic
name$ = "holiday.in.rome.jpg"
i = LEN(name$)
DO WHILE i > 0 AND MID$(name$, MAX(i, 1), 1) <> "." : INC i, -1 : LOOP
PRINT MID$(name$, i + 1)
```

```text
jpg
```

**Nothing is overwritten.** If a file of that name is there already, the program says so and leaves both.

**`RENAME`** with another folder in the new name moves the file.

## The whole program

```basic title="tidy.bas"
' Sorts the files of a folder into one folder for each kind
' tidy.bas <folder> shows what it would do, tidy.bas <folder> yes does it
OPTION EXPLICIT
OPTION BASE 0
DIM folder$ = MM.CMDLINE$, sure = RIGHT$(folder$, 4) = " yes"
IF sure THEN folder$ = LEFT$(folder$, LEN(folder$) - 4)
DIM file$(999) LENGTH 200, kind$, f$
DIM INTEGER n, i, moved

IF folder$ = "" THEN PRINT "Use: tidy.bas <folder> [yes]" : END 1
CHDIR folder$
f$ = DIR$("*", FILE)                        ' first all names, then the work
DO WHILE f$ <> "" AND n < 1000
  IF LEFT$(f$, 1) <> "." THEN file$(n) = f$ : INC n
  f$ = DIR$()
LOOP

FOR i = 0 TO n - 1
  kind$ = KindOf$(file$(i))
  IF kind$ <> "" THEN
    IF MM.INFO(EXISTS kind$ + "/" + file$(i)) THEN
      PRINT "skipped, already there: "; file$(i)
    ELSE
      PRINT file$(i); TAB(28); "-> "; kind$
      INC moved
      IF sure THEN
        IF NOT MM.INFO(EXISTS kind$) THEN MKDIR kind$
        RENAME file$(i) AS kind$ + "/" + file$(i)
      ENDIF
    ENDIF
  ENDIF
NEXT
PRINT moved; CHOICE(sure, " files moved.", " files would move. Add yes to do it.")

FUNCTION KindOf$(name$)
  LOCAL INTEGER i = LEN(name$)
  DO WHILE i > 0 AND MID$(name$, MAX(i, 1), 1) <> "." : INC i, -1 : LOOP
  IF i = 0 THEN EXIT FUNCTION
  SELECT CASE LCASE$(MID$(name$, i + 1))
    CASE "jpg", "jpeg", "png", "gif", "webp" : KindOf$ = "Pictures"
    CASE "pdf", "txt", "md", "docx", "odt"   : KindOf$ = "Documents"
    CASE "mp3", "wav", "flac", "mid"         : KindOf$ = "Music"
    CASE "zip", "tgz", "gz", "dmg"           : KindOf$ = "Downloads"
    CASE "bas", "inc"                        : KindOf$ = "Basic"
  END SELECT
END FUNCTION
```

## Make it yours

- **Other kinds.** A new `CASE` line is enough, `CASE "csv", "xlsx" : KindOf$ = "Tables"`.
- **By year.** `MM.INFO$(MODIFIED name$)` is the date of a file. Its year makes a good folder.
- **Every evening.** See [Run it at fixed times](programs-as-commands.md#run-it-at-fixed-times).
