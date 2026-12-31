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
