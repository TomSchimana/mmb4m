/*-*****************************************************************************

MMBasic for Linux (MMB4L)

compile.h

See LICENSE for the terms of use.

*******************************************************************************/

/*
 * OPTION COMPILE: each statement is translated the first time it runs, into a
 * form with its expressions parsed and its names found; what is not translated
 * runs as text as before, and gives the same errors.
 */

#if !defined(COMPILE_H)
#define COMPILE_H

#include <stdbool.h>
#include <stdint.h>

#include "commandtbl.h"
#include "../Configuration.h"

typedef struct CompiledStatement CompiledStatement;

struct CompiledStatement {
    uint8_t tag;
    uint8_t kind;
    CommandToken token;
    int sub;               // of a SUB's call, its index in funtbl, else -1
    const char *text;      // its first byte in the program
    const char *cmdline;
    const char *next;
};

// Inlined, what these do costs each statement and expression registers to save,
// with OPTION COMPILE off too.
#define COMPILE_APART __attribute__((noinline))

/** Is there a translated program? Only between compile_start() and compile_stop(). */
extern bool compile_live;

/** Forgets what is translated; before the program's text changes. */
void compile_stop(void);

/** After a program is prepared: translates it from here on if OPTION COMPILE says so. */
void compile_start(void);

/** The statement at p, or NULL if it is not of the program. */
COMPILE_APART const CompiledStatement *compile_statement(const char *p);

/** Runs a statement, or returns false: it has to run as text. */
COMPILE_APART bool compile_run(const CompiledStatement *s);

/**
 * evaluate() for a translated expression.
 *
 * @return  where evaluate() would end, or NULL if it has to be done as text.
 */
COMPILE_APART const char *compile_evaluate(const char *p, MMFLOAT *fa, MMINTEGER *ia, char **sa, int *ta, int flags);

/** makeargs() copies the argument at 'text' to 'copy'. */
COMPILE_APART void compile_argument(const char *copy, const char *text);

/** For MM.INFO$(COMPILE). */
void compile_report(char *buf, size_t size);

#endif  // #if !defined(COMPILE_H)
