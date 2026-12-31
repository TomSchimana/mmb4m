# A quiz in the terminal

Ask questions with three answers each, in colour, and count the points.

You want to learn words, capitals or dates. The questions stand at the end of the program, so a new quiz needs only new lines there.

[![Three questions in the terminal. Two answers are right and shown in green, one is wrong and shown in red](images/example-quiz.webp)](recordings/example-quiz.cast)

## Try it

1. Save the program below as `quiz.bas`.
2. Start it with `mmbasic quiz.bas`.
3. Type the number of an answer and press Enter.

## How it works

**The questions are data.** `DATA` lines hold them, and `READ` takes one value after the other. The first line says how many follow. Each question is one text, three answers and the number of the right one:

```basic
READ question$, a1$, a2$, a3$, right
PRINT question$
PRINT "The right one is "; CHOICE(right = 1, a1$, CHOICE(right = 2, a2$, a3$))
DATA "How many bits has a byte?", "8", "10", "16", 1
```

```text
How many bits has a byte?
The right one is 8
```

**One question, one `SUB`.** `Ask` prints, waits and judges. The main program only counts through.

**Nonsense is not accepted.** `INPUT` stands in a loop that ends with a number from 1 to 3.

**Colour** comes from `CONSOLE FOREGROUND`, and `CONSOLE RESET` ends it. Without the reset your shell would stay coloured.

## The whole program

```basic title="quiz.bas"
' A quiz in the terminal: questions, colours and a result
OPTION EXPLICIT
DIM INTEGER i, answer, right, points, count
DIM question$, a$(3)

READ count
CONSOLE CLEAR
FOR i = 1 TO count
  READ question$, a$(1), a$(2), a$(3), right
  Ask
NEXT

PRINT
CONSOLE FOREGROUND BRIGHT YELLOW
PRINT "You have"; points; " of"; count; " points."
CONSOLE RESET
IF points = count THEN PRINT "Everything right!"

SUB Ask
  LOCAL INTEGER n
  CONSOLE FOREGROUND BRIGHT CYAN
  PRINT STR$(i) + ". " + question$
  CONSOLE RESET
  FOR n = 1 TO 3 : PRINT "  "; STR$(n); "  "; a$(n) : NEXT
  DO
    INPUT "Your answer (1 to 3)"; answer
  LOOP UNTIL answer >= 1 AND answer <= 3
  IF answer = right THEN
    INC points
    CONSOLE FOREGROUND BRIGHT GREEN
    PRINT "Right."
  ELSE
    CONSOLE FOREGROUND BRIGHT RED
    PRINT "No, it is " + a$(right) + "."
  ENDIF
  CONSOLE RESET
  PRINT
END SUB

DATA 3
DATA "Which planet is the largest?", "Saturn", "Jupiter", "Earth", 2
DATA "How many bits has a byte?", "8", "10", "16", 1
DATA "What does INKEY$ read?", "a file", "the mouse", "a key", 3
```

## Make it yours

- **Your questions.** Add `DATA` lines and raise the first number.
- **A time limit.** `TIMER = 0` before the question, and no point when `TIMER` is above 10000.
- **Questions from a file.** Read them as shown in [CSV and JSON](csv-and-json.md#read-a-table).
