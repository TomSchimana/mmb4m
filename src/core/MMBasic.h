/*-*****************************************************************************

MMBasic for Linux (MMB4L)

MMBasic.h

Copyright 2011-2026 Geoff Graham, Peter Mather and Thomas Hugo Williams.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holders nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

4. The name MMBasic be used when referring to the interpreter in any
   documentation and promotional material and the original copyright message
   be displayed  on the console at startup (additional copyright messages may
   be added).

5. All advertising materials mentioning features or use of this software must
   display the following acknowledgement: This product includes software
   developed by Geoff Graham, Peter Mather and Thomas Hugo Williams.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*******************************************************************************/

#if !defined(MMBASIC_H)
#define MMBASIC_H

#include <ctype.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <SDL_atomic.h>

#include "../Configuration.h"
#include "../common/mmresult.h"
#include "../common/options.h"

// Types used to define an item of data. Often they are ORed together.
// Used in tokens, variables and arguments to functions
#define T_NOTYPE       0                            // type not set or discovered
#define T_NBR       0x01                            // number (or float) type
#define T_STR       0x02                            // string type
#define T_INT       0x04                            // 64 bit integer type
#define T_PTR       0x08                            // the variable points to another variable's data
#define T_IMPLIED   0x10                            // the variables type does not have to be specified with a suffix
#define T_CONST     0x20                            // the contents of this variable cannot be changed
#define T_STRUCT    0x40                            // a structure, see structs.h

#define TypeMask(a) ((a) & (T_NBR | T_INT | T_STR)) // macro to isolate the variable type bits

// types of tokens.  These are or'ed with the data types above to fully define a token
#define T_INV       0                               // an invalid token
#define T_NA        0                               // an invalid token
#define T_CMD       0x10                            // a command
#define T_OPER      0x20                            // an operator
#define T_FUN       0x40                            // a function (also used for a function that can operate as a command)
#define T_FNA       0x80                            // a function that has no arguments

// flags used in the program lines
#define T_CMDEND    0                               // end of a command
#define T_NEWLINE   1                               // Single byte indicating the start of a new line
#define T_LINENBR   2                               // three bytes for a line number
#define T_LABEL     3                               // variable length indicating a label

// these constants are used in the second argument of the findvar() function, they should be or'd together
#define V_FIND              0x0000                    // a straight forward find, if the variable is not found it is created and set to zero
#define V_NOFIND_ERR        0x0200                    // throw an error if not found
#define V_NOFIND_NULL       0x0400                    // return a null pointer if not found
#define V_DIM_VAR           0x0800                    // dimension an array
#define V_LOCAL             0x1000                    // create a local variable
#define V_EMPTY_OK          0x2000                    // allow an empty array variable.  ie, var()
#define V_FUNCT             0x4000                    // we are defining the name of a function

// these flags are used in the last argument in expression()
#define E_NOERROR           true
#define E_ERROR             0
#define E_DONE_GETVAL       0b10

// this flag is used to signal that automatic precision is to be used in FloatToStr()
#define STR_AUTO_PRECISION  999

extern int VarIndex;                                  // index of the current variable.  set after the findvar() function has found/created a variable
extern int ExecDepth;                                 // how deep ExecuteProgram() is nested, 0 at the prompt
extern int ContinueErrorSkip, ContinueErrorSkipDepth;  // the program's ON ERROR, kept for CONTINUE
#define IN_PAGE_EXPRESSION 1                          // in an {expression} of a page: an undeclared name is 0
#define IN_PAGE_ANSWERED   2                          // the same, and in a FUNCTION called there
extern uint8_t in_page;

/** The {expression} being worked out, in tokens, and the one whose FUNCTION sends this page; for ERASE. */
typedef struct s_page_expression {
    const char *text;
    const struct s_page_expression *outer;
} PageExpression;
extern const PageExpression *page_expression;
bool IsLoopOfCaller(int level, const char *start, const char *end);  // not of the running SUB or FUNCTION
extern int LocalIndex;                                // used to track the level of local variables

#define MAXLINENBR          65001                                   // maximim acceptable line number

// skip whitespace
// finishes with x pointing to the next non space char
#define skipspace(x)    while(*x == ' ') x++

// skip to the next element
// finishes pointing to the zero char that preceeds an element
#define skipelement(x)  x += strlen(x)

/**
 * After a jump: what follows on the line jumped to is reported with that line. ExecuteProgram()
 * sees a line only at its start; error_get_line_and_file() finds the start from any place in it.
 */
#define line_after_jump() \
    do { \
        if (CurrentLinePtr) CurrentLinePtr = nextstmt; \
    } while (0)

// skip to the next line
// skips text and and element separators until it is pointing to the zero char marking the start of a new line.
// the next byte will be either the newline token or zero char if end of program
#define skipline(x)     while(!(x[-1] == 0 && (x[0] == T_NEWLINE || x[0] == 0))) x += strlen(x) + 1

// find a token
// finishes pointing to the token or zero char if not found in the line
#define findtoken(x)    while(*x != (tkn) && *x)x++

// What a character may be in the name of a variable. A table, as the names of a
// program are read at every use, and isalpha() and the like are calls.
#define NAME_START      0x01                                        // A-Z, a-z and _
#define NAME_CHAR       0x02                                        // the same, 0-9 and .
#define NAME_END        0x04                                        // the same, $ ! and %
#define NAME_LOWER      0x20                                        // a-z; the bit that makes it lower case
static inline uint8_t name_class(uint8_t c) {
    // Rows of 16 from 0x00; nothing from 0x80 on, where the tokens are.
    static const uint8_t classes[256] = {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0x00, 0x04, 0x00, 0x00, 0x04, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00,
        0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
        0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x00, 0x00, 0x00, 0x00, 0x07,
        0x00, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27,
        0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x27, 0x00, 0x00, 0x00, 0x00, 0x00
    };
    return classes[c];
}
#define isnamestart(c)  (name_class(c) & NAME_START)                // true if valid start of a variable name
#define isnamechar(c)   (name_class(c) & NAME_CHAR)                 // true if valid part of a variable name
#define isnameend(c)    (name_class(c) & NAME_END)                  // true if valid at the end of a variable name

// this macro will allocate temporary memory space and build an argument table in it
// x = pointer to the basic text to be split up (char *)
// y = maximum number of args (will throw an error if exceeded) (int)
// s = a string of characters to be used in detecting where to split the text (char *)
#define ARGBUF_SIZE  STRINGSIZE + STRINGSIZE/2
#define getargs(x, y, s) char argbuf[ARGBUF_SIZE]; char *argv[y]; int argc; makeargs(x, y, argbuf, argv, &argc, s)

#define has_arg(x)  ((argc >= (x) + 1) && *argv[(x)])

extern SDL_atomic_t MMAbort;                    // Accessed by main + keybuf threads
extern jmp_buf mark;                            // longjump to recover from an error

extern int ProgMemSize;

extern int NextData;                            // used to track the next item to read in DATA & READ stmts
extern const char *NextDataLine;                // used to track the next line to read in DATA & READ stmts
extern const char *CurrentLinePtr;              // pointer to the current line being executed
extern const char *ContinuePoint;               // Where to continue from if using the continue statement
extern int ContinueLocalIndex;                  // and the SUB/FUNCTION level it was at
extern int RunDepth;                            // the ExecuteProgram() depth RUN started the program at

extern char inpbuf[];                           // used to store user keystrokes until we have a line
extern char tknbuf[];                           // used to store the tokenised representation of the users input line
extern char lastcmd[];                          // used to store the command history in case the user uses the up arrow at the command prompt

extern MMFLOAT farg1, farg2, fret;              // Global floating point variables used by operators
extern MMINTEGER iarg1, iarg2, iret;            // Global integer variables used by operators
extern char *sarg1, *sarg2, *sret;              // Global string pointers used by operators
extern int targ;                                // Global type of argument (string or MMFLOAT) returned by an operator

typedef uint16_t CommandToken;
typedef uint16_t FunctionToken;
typedef FunctionToken DelimType;

extern CommandToken cmdtoken;                   // Token number of the command
extern const char *cmdline;                     // Command line terminated with a zero char and trimmed of spaces
extern const char *nextstmt;                    // Pointer to the next statement to be executed.
/** The error "Stack overflow" if the C stack is nearly used up. */
void mmbasic_check_stack(void);

/** After compile_live has changed: evaluate() sees that by its check of the stack. */
void mmbasic_set_evaluate_floor(void);

extern const char *ep;                          // Pointer to the argument to a function

extern const DelimType DELIM_COMMA[];
extern const DelimType DELIM_BRA_COMMA[];

                                                // require extra byte to store optional type suffix
extern char CurrentSubFunName[MAXVARLEN + 2];   // the name of the current sub or fun
extern char CurrentInterruptName[MAXVARLEN + 2];// the name of the current interrupt function

// used for the trace function
extern bool TraceOn;
extern const char *TraceBuff[TRACE_BUFF_SIZE];  // TRACE_BUFF_SIZE defined in 'Configuration.h'
extern int TraceBuffIndex;

typedef struct {
    bool exiting;
    uint8_t exit_code;
    bool in_mm_end;  // END has called MM.END
    OptionsSimulate default_simulate;
    bool host_by_program;  // no -s: program_host_device() says which name the device has
} MmBasicState;

extern MmBasicState mmb_state;

MmResult InitBasic(void);

/** A thread's stack, at its lower end, is in use from now on; NULL: the main program's. */
void mmbasic_stack_in_use(const char *thread_stack);

int32_t FloatToInt32(MMFLOAT x);
MMINTEGER FloatToInt64(MMFLOAT x);

void makeargs(const char **tp, int maxargs, char *argbuf, char *argv[], int *argc,
              const DelimType *delim);
void *findvar(const char *, int);
void erasearray(char *n);
void ClearVars(int level);
void ClearStack(void);
MmResult ClearRuntime(void);
extern uint64_t mmb_flags;  // FLAG(), FLAGS, MM.FLAGS
extern int64_t mmb_persistent;  // SAVE PERSISTENT, MM.PERSISTENT: kept until MMBasic ends
extern char mmb_end_command[];  // END cmd$, run at the prompt
extern bool mmb_option_escape;  // OPTION ESCAPE, MM.ESC
extern bool mmb_regex_pattern;  // a regular expression is being read: its \ are its own
extern bool mmb_option_milliseconds;  // OPTION MILLISECONDS: TIME$ as HH:MM:SS.mmm
extern bool mmb_option_error_continue;  // OPTION ERROR CONTINUE: a file error only sets MM.ERRNO and MM.ERRMSG$
extern bool mmb_option_logging;  // OPTION LOGGING: each error message added to log.txt
extern int mmb_option_crlf;  // OPTION CRLF: 0 unset, 1 LF, 2 CR, 3 CRLF for Enter in INKEY$
extern bool mmb_turtle_started;  // TURTLE has set itself up in this program
extern bool mmb_option_crlf_lf;  // OPTION CRLF CRLF: the LF after a CR still to come

// OPTION PROFILING and LIST PROFILE
extern bool mmb_profiling;
MmResult profile_enable(bool on);
void profile_reset(void);
void profile_line(const char *p);
void profile_command(CommandToken cmd);
void profile_sub_enter(int index, int level);
void profile_sub_leave(int level);

typedef struct { int index; int level; int64_t start_ns; int64_t child_ns; } ProfileFrame;

/** What OPTION PROFILING keeps for each thread: the SUBs it is in and its line. */
typedef struct {
    ProfileFrame *stack;
    int depth;
    int line_offset;
    int64_t left_ns;  // when it last ran
} ProfileThread;

void profile_exchange(ProfileThread *other);
void profile_report(void);
bool profile_line_stats(const char *p, uint32_t *count, int64_t *ns);
MmResult SwitchPlatform(OptionsSimulate platform);
bool keyword_on_device(unsigned char devices);

/** Stops at a statement that is no command: "Unknown command", or hardware that is not here. */
void error_unknown_command(const char *p);
bool default_mode_valid(unsigned mode);
extern OptionsSimulate keyword_device;
void *DoExpression(const char *p, int *t);
const char *getvalue(const char *p, MMFLOAT *fa, MMINTEGER *ia, char **sa, FunctionToken *oo, int *ta);
const char *evaluate(const char *p, MMFLOAT *fa, MMINTEGER *ia, char **sa, int *ta, int noerror);
const char *doexpr(const char *p, MMFLOAT *fa, MMINTEGER *ia, char **sa, FunctionToken *oo, int *t);
MMFLOAT getnumber(const char *p);
MMINTEGER getinteger(const char *p);
MMINTEGER getint(const char *p, MMINTEGER min, MMINTEGER max);

/**
 * The string of MID$(s$, ...) = and BYTE(s$, n) =, found once, as its index can call a FUNCTION. More than a variable,
 * as in a$ + b$, is a string of its own, and the change is lost.
 */
char *string_to_change(const char *p, int *size, const char *not_a_string);

/** The error of getint() for a number read before its limits are known. */
void int_check(MMINTEGER i, MMINTEGER min, MMINTEGER max);
char *getstring(const char *p);

/*
 * A string's value is a pointer, a variable's to the variable's own text. A FUNCTION in what is evaluated next may change
 * that text, so whoever still needs the string has to keep a copy: s$ + change$() used the changed s$. The text is looked
 * at first, as few expressions call one. As on the PicoMite and the CMM2.
 */

/**
 * Can the expression at p call a FUNCTION?
 *
 * @param  o  E_END for all of the text, or the operator before p for its right operand alone.
 */
bool calls_function(const char *p, FunctionToken o);

/**
 * findvar() for the type of an array that is looked up again: vartbl[VarIndex] is the variable's,
 * and the address that of its first element if its index has a FUNCTION, which is not run here.
 */
void *findvar_type(const char *arg, int action);

/** Is this argument, a name to its end, a() with nothing in the brackets? */
bool is_whole_array(const char *arg);

/** The string s, or a copy of it if the expression at p can call a FUNCTION. */
char *string_kept(char *s, const char *p, FunctionToken o);

/** The string s of argv[i], safe from a FUNCTION in the arguments after it. */
char *argstring_kept(char *s, char **argv, int argc, int i);

/** The same for getstring(argv[i]). Here, as most programs have no FUNCTION and MID$() is called often. */
extern bool funtbl_has_function;
static inline char *getstring_kept(char **argv, int argc, int i) {
    char *s = getstring(argv[i]);
    return funtbl_has_function ? argstring_kept(s, argv, argc, i) : s;
}

#define TOKENISE_PROMPT  2  // for tokenise(): a line typed at the prompt
void tokenise(int console);
void ExecuteProgram(const char *);
void SaveProgramToFlash(char *pm, int msg);
//void AddProgramLine(int append);
char *findline(int, int);
const char *findlabel(const char *labelptr);
const char *skipvar(const char *p, int noerror);
const char *skipexpression(const char *p);

/** The text of a call for CALL: the name and the arguments, in one pair of brackets, as "F (3), 4" would be F(3). */
char *text_of_call(const char *name, const char *args);
const char *GetNextCommand(const char *p, const char **CLine, const char *EOFMsg);
const char *IfInlineCommand(const char *p);
int FunctionType(char *p);
const char *getclosebracket(const char *p);
const char *GetAssignedValue(const char *p);
void makeupper(char *p);
void checkend(const char *p);
const char *GetIntAddress(const char *p);
const char *GetIntAddressOrNull(const char *p);
#define checkstring  parse_check_string
int GetLineLength(char *p);
char *MtoC(char *p);
char *CtoM(char *p);
MmResult Mstrcpy(char *dest, const char *src);
void Mstrcat(char *dest, const char *src);
int Mstrcmp(const char *s1, const char *s2);
char *getCstring(const char *p);
int IsValidLine(int line);
void InsertLastcmd(char *s);
int CountLines(const char *target);
/** What a call of a SUB or FUNCTION keeps of its caller. */
typedef struct {
    const char *line_ptr;
    const char *nextstmt;
    CommandToken cmdtoken;
    const char *cmdline;
    int gosubindex;
    int localindex;
} DefinedSubFunState;

/*
 * ERASE, REDIM and SAVE CONTEXT CLEAR give a variable's memory back. Whoever is still using it has its address: the
 * statement that called a FUNCTION which is still running, as it may have looked up an element already, and a SUB that
 * was given the variable as an argument. The PicoMite and the CMM2 refuse them in every FUNCTION; here only for a
 * variable that the calling line uses, as there are programs, MMB4L's own tests among them, that do it for others.
 */

/** Stops with an error if a FUNCTION is running and the line that called it uses this variable. */
void erase_in_function(int var_idx);

/** Stops with an error if this variable is still being used, see above. */
void erase_check(int var_idx);

/** Is this the data of a STATIC whose SUB or FUNCTION is running? */
bool static_is_live(int var_idx);

/** Is a SUB or FUNCTION running? Not one that a break or an error left. */
bool calls_live(void);

/** At the prompt and in MM.END the calls and locals that are still there are over; false: they go on. */
void calls_are_over(bool over);

/**
 * The FORs that count in this memory are over. They stay in the table, so that EXIT FOR leaves that loop and not
 * the one around it, but their NEXT finds no FOR.
 */
void loops_end(const void *memory, size_t bytes);
void variable_loops_end(int var_idx);

void DefinedSubFunSaveState(DefinedSubFunState *state);
void DefinedSubFunRestoreState(DefinedSubFunState *state);
void DefinedSubFunRestoreStateCb(void *state);

void DefinedSubFun(int iscmd, const char *cmd, int index, MMFLOAT *fa, MMINTEGER *i64, char **sa, int *t);
// A FUNCTION that returns a whole array, AS INTEGER(5): only LET's a() = f()
// takes one. It sets this to -1 for DefinedSubFun(), which leaves the number of
// elements here, 0 if the FUNCTION returned a single value.
extern int fun_array_count;
int FindSubFun(const char *p, uint8_t type);
MmResult PrepareProgram(bool abort_on_error);
void IntToStrPad(char *p, MMINTEGER nbr, signed char padch, int maxch, int radix);
void IntToStr(char *strr, MMINTEGER nbr, unsigned int base);
void FloatToStr(char *p, MMFLOAT f, int m, int n, unsigned char ch);
const char *CheckIfTypeSpecified(const char *p, int *type, int AllowDefaultType);
void getargaddress(char *p, MMINTEGER **ip, MMFLOAT **fp, int *n);
MmResult get_current_function_name(char *buf, size_t buf_sz);

/**
 * Peforms "background" tasks:
 *  - check for an abort (CTRL-C)
 *  - pump for console input
 *  - pump for serial port input
 *  - pump for events
 *  - refresh graphics windows
 *  - perform audio background tasks
 */
void perform_background_tasks();
void perform_background_tasks_term();
void perform_background_tasks_after_statement();

#endif // #if !defined(MMBASIC_H)
