# Your first program

Write a small game in MMBasic's own editor, run it with one key and change it.

[![The editor with the guessing game, then the game itself. After a few guesses the number is found](images/first-program.webp)](recordings/first-program.cast)

## Write and run it

1. Make a folder for your programs and start MMBasic there:

   ```sh
   mkdir -p ~/basic
   cd ~/basic
   mmbasic
   ```

   The `>` you see is the prompt. What you type there runs at once.

2. Open the editor with a new file:

   ```text
   > EDIT "guess.bas"
   ```

3. Type this, or paste it:

   ```basic title="guess.bas"
   RANDOMIZE
   secret = INT(RND * 20) + 1
   PRINT "I think of a number from 1 to 20."
   DO
     INPUT "Your guess"; guess
     INC tries
     IF guess < secret THEN PRINT "Higher."
     IF guess > secret THEN PRINT "Lower."
   LOOP UNTIL guess = secret
   PRINT "Right, after"; tries; " tries."
   ```

4. Press `F2`. The editor saves the file and runs it.

After the program you are back at the prompt. `EDIT` opens the same file again, and `RUN` starts it once more.

## What it does

- `RANDOMIZE` makes the game choose another number at each start.
- `RND` gives a number from 0 up to 1. Times 20, cut by `INT` and one added, it is a whole number from **1 to 20**.
- `DO` and `LOOP UNTIL` repeat what stands between them until the guess is right.
- `INPUT` prints a question and puts the answer into the variable `guess`.
- `INC tries` adds one. A variable starts at 0, so nobody has to set it first.

## Change it

- **A bigger range.** Write `RND * 100` and change the text above to match.
- **A limit.** Put `IF tries = 5 THEN PRINT "It was"; secret : END` before `LOOP`.
- **Another round.** `RUN` as the last line starts the program again.

## When something goes wrong

Write `PRNT` in place of `PRINT`, and MMBasic stops with the line and the reason:

```basic
PRINT "Ready"
PRNT "Go"
```

```text
Ready
Error in line 2: Unknown command
```

`EDIT` then opens the file with the cursor on that line. `Ctrl-C` stops a program that does not end by itself.

## Leave

`QUIT` ends MMBasic. From the shell you start the program directly:

```sh
mmbasic guess.bas
```

[The words used here](concepts.md) explains what the prompt, a window and a simulated machine are. [Draw your first window](graphics.md) goes on with graphics.
