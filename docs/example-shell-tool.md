# The most frequent words

Write a tool for the shell that finds the words a text uses most often.

You have written a letter or an article and want to know which words come too often. The tool takes the name of the file and how many words you want to see.

![The eight most frequent words of a letter, with garden and apples at the top](images/example-shell-tool.webp)

## Try it

1. Save the program below as `topwords.bas`.
2. Run it with a text file:

   ```sh
   mmbasic topwords.bas letter.txt 8
   ```

The name of the file must have no space, because a space ends it here.

## How it works

**Arguments first.** Without a file the program says how it is used and ends with 2. With a file that does not exist it ends with 1. A script that calls it can tell the two apart.

**Letter by letter.** `INPUT$(1, #1)` reads one character, so a line may be of any length. Letters are collected in `w$`. Anything else ends the word, and one with more than three letters is counted. That leaves out "the", "and" and "is".

**Two arrays belong together.** `word$(5)` is the word and `count(5)` how often it came. `SORT` puts the counts in order and writes into `place%()` where each one stood before. That leads to the word:

```basic
OPTION BASE 0
DIM count(2) = (3, 9, 5), word$(2) = ("tea", "milk", "bread"), place%(2)
SORT count(), place%(), 1
FOR i = 0 TO 2 : PRINT count(i); " "; word$(place%(i)) : NEXT
```

```text
 9 milk
 5 bread
 3 tea
```

The 1 sorts from large to small.

## The whole program

```basic title="topwords.bas"
#!/usr/bin/env mmbasic
' The most frequent words of a text: topwords.bas letter.txt 5
OPTION EXPLICIT
OPTION BASE 0
CONST MOST = 5000
DIM word$(MOST) LENGTH 30, count(MOST), place%(MOST), c$, w$
DIM text$ = FIELD$(MM.CMDLINE$, 1, " ")
DIM INTEGER n, i, k, limit = VAL(FIELD$(MM.CMDLINE$, 2, " "))

IF text$ = "" THEN PRINT "Use: topwords.bas <file> [how many]" : END 2
IF NOT MM.INFO(EXISTS text$) THEN PRINT "There is no " + text$ : END 1
IF limit = 0 THEN limit = 10

OPEN text$ FOR INPUT AS #1
DO WHILE NOT EOF(#1)
  c$ = LCASE$(INPUT$(1, #1))
  IF INSTR("abcdefghijklmnopqrstuvwxyz'", c$) THEN
    IF LEN(w$) < 30 THEN CAT w$, c$
  ELSE
    CountWord w$
    w$ = ""
  ENDIF
LOOP
CountWord w$
CLOSE #1
IF n = 0 THEN PRINT "No words." : END 1

SORT count(), place%(), 1, 0, n
FOR i = 0 TO MIN(limit, n) - 1
  PRINT STR$(count(i), 5); "  "; word$(place%(i))
NEXT

SUB CountWord(t$)
  IF LEN(t$) < 4 THEN EXIT SUB
  FOR k = 0 TO n - 1
    IF word$(k) = t$ THEN INC count(k) : EXIT SUB
  NEXT
  IF n < MOST THEN word$(n) = t$ : count(n) = 1 : INC n
END SUB
```

## Make it yours

- **Start it by its name.** `chmod +x topwords.bas` is enough, the first line is there already. See [Programs as commands](programs-as-commands.md).
- **Umlauts.** They are two bytes each in a text file. Add both bytes to the letters that count.
- **Longer texts.** Raise `MOST`. For whole books a [database](databases.md) that counts with `GROUP BY` is faster.
