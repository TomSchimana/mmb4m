/*-*****************************************************************************

MMBasic for Linux (MMB4L)

MMBasic.c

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
   be displayed on the console at startup (additional copyright messages may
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

// Provides the core functions used in MMBasic. These include parsing the command line and converting the key
// words into tokens, storage and management of the program in memory, storage and management of variables,
// the expression execution engine and other useful functions.

#include <assert.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#if !defined(_WIN32)
#include <sys/resource.h>
#endif

#include <SDL_mutex.h>
#include <SDL_thread.h>
#include <SDL_timer.h>

#include "structs.h"
#include "thread.h"
#include "MMBasic.h"
#include "Commands.h"
#include "compile.h"
#include "commandtbl.h"
#include "funtbl.h"
#include "maths.h"
#include "tokentbl.h"
#include "vartbl.h"
#include "../commands/cmd_frame.h"
#include "../commands/cmd_draw3d.h"
#include "../commands/cmd_nn.h"
#include "../commands/cmd_ray.h"
#include "../commands/cmd_tilemap.h"
#include "../common/audio.h"
#include "../common/audio_speech.h"
#include "../common/cstring.h"
#include "../common/console.h"
#include "../common/display.h"
#include "../common/events.h"
#include "../common/exit_codes.h"
#include "../common/flash.h"
#include "../common/fonttbl.h"
#include "../common/keybuf.h"
#include "../common/gamepad.h"
#include "../common/gpio.h"
#include "../common/gps.h"
#include "../common/interrupt.h"
#include "../common/logger.h"
#include "../common/gui.h"
#include "../common/screen_keyboard.h"
#include "../common/mmtime.h"
#include "../common/parse.h"
#include "../common/serial.h"
#include "../common/streamio.h"
#include "../common/utility.h"
#include "../common/watchdog.h"
#include "../common/web.h"

#define error error_throw_legacy

// fixed in PicoMite f118978
// An expression nested past the C stack is an error, not a crash: evaluate(),
// through which each bracket, index and argument goes, stops this far short of
// the end of the stack.
#define STACK_MARGIN (512 * 1024)
static uintptr_t stack_floor = 0;
static uintptr_t main_floor = 0;
// What evaluate() compares with: stack_floor, or above every address while a
// translated program is there. So one comparison finds both, and OPTION COMPILE
// costs an expression nothing while it is off.
static uintptr_t evaluate_floor = 0;

void mmbasic_set_evaluate_floor(void) {
    evaluate_floor = compile_live ? UINTPTR_MAX : stack_floor;
}

void mmbasic_stack_in_use(const char *thread_stack) {
    stack_floor = thread_stack ? (uintptr_t)thread_stack + STACK_MARGIN : main_floor;
    mmbasic_set_evaluate_floor();
}

static void init_stack_floor(void) {
#if !defined(_WIN32)
    struct rlimit limit;
    if (getrlimit(RLIMIT_STACK, &limit) == 0 && limit.rlim_cur != RLIM_INFINITY
            && limit.rlim_cur > STACK_MARGIN) {
        main_floor = (uintptr_t)__builtin_frame_address(0) - (limit.rlim_cur - STACK_MARGIN);
        stack_floor = main_floor;
        mmbasic_set_evaluate_floor();
    }
#endif
}

static bool is_other_hardware(const char *name, bool function);

SDL_atomic_t MMAbort;  // Accessed by main + keybuf threads

MmBasicState mmb_state = { .exiting = false, .exit_code = EX_OK };

int VarIndex;                                                       // Global set by findvar after a variable has been created or found
uint8_t in_page = 0;                                                // is an {expression} of a page being worked out
const PageExpression *page_expression = NULL;
int LocalIndex;                                                     // used to track the level of local variables
                                                                    // require extra byte to store optional type suffix
char CurrentSubFunName[MAXVARLEN + 2];                              // the name of the current sub or fun
char CurrentInterruptName[MAXVARLEN + 2];                           // the name of the current interrupt function

jmp_buf mark;                                                       // longjump to recover from an error and abort
jmp_buf ErrNext;                                                    // longjump to recover from an error and continue
char inpbuf[INPBUF_SIZE];                                           // used to store user keystrokes until we have a line
char tknbuf[TKNBUF_SIZE];                                           // used to store the tokenised representation of the users input line

const char DIGIT_CHARS[256] = {
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0x10
        0,0,0,0,0,0,0,0,0,0,0,1,0,1,1,0, //0x20
        1,1,1,1,1,1,1,1,1,1,0,0,0,0,0,0, //0x30
        0,0,0,0,0,1,0,0,0,0,0,0,0,0,0,0, //0x40
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0x50
        0,0,0,0,0,1,0,0,0,0,0,0,0,0,0,0, //0x60
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0x70
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0x80
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0x90
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0xA0
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0xB0
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0xC0
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0xD0
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //0xE0
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0  //0xF0
};

int NextData;                                                       // used to track the next item to read in DATA & READ stmts
const char *NextDataLine;                                           // used to track the next line to read in DATA & READ stmts

bool TraceOn;                                                       // used to track the state of TRON/TROFF
const char *TraceBuff[TRACE_BUFF_SIZE];
int TraceBuffIndex;                                                 // used for listing the contents of the trace buffer

///////////////////////////////////////////////////////////////////////////////////////////////
// Global information used by operators and functions
//
int targ;                                                           // the type of the returned value
MMFLOAT farg1, farg2, fret;                                         // the two float arguments and returned value
MMINTEGER iarg1, iarg2, iret;                                       // the two integer arguments and returned value
char *sarg1, *sarg2, *sret;                                         // the two string arguments and returned value

////////////////////////////////////////////////////////////////////////////////////////////////
// Global information used by functions
// functions use targ, fret and sret as defined for operators (above)
const char *ep;                                                     // pointer to the argument to the function terminated with a zero byte.
                                                                    // it is NOT trimmed of spaces

////////////////////////////////////////////////////////////////////////////////////////////////
// Global information used by commands
//
CommandToken cmdtoken;                                              // Token number of the command
const char *cmdline;                                                // Command line terminated with a zero char and trimmed of spaces
const char *nextstmt;                                               // Pointer to the next statement to be executed.
const char *CurrentLinePtr;                                         // Pointer to the current line (used in error reporting)
const char *ContinuePoint;                                          // Where to continue from if using the continue statement
int ContinueLocalIndex;                                             // and the SUB/FUNCTION level it was at (fixed in PicoMite fabae0a)
int RunDepth = 1;                                                   // the ExecuteProgram() depth RUN started the program at

const DelimType DELIM_COMMA[] = { ',', 0 };
const DelimType DELIM_BRA_COMMA[] = { '(', ',', 0 };

/////////////////////////////////////////////////////////////////////////////////////////////////
// Functions only used within MMBasic.c
//
void getexpr(char *);
void checktype(int *, int);
const char *getvalue(const char *p, MMFLOAT *fa, MMINTEGER *ia, char **sa, FunctionToken *oo, int *ta);


/********************************************************************************************************************************************
 Program management
 Includes the routines to initialise MMBasic, start running the interpreter, and to run a program in memory
*********************************************************************************************************************************************/

// Initialise MMBasic
MmResult InitBasic(void) {
    // LOG_FN_ENTRY();

    SDL_AtomicSet(&MMAbort, false);
    srand(0);  // seed the random generator with zero
    init_stack_floor();
    ProgMemory[0] = '\0';
    ProgMemory[1] = '\0';
    ProgMemory[2] = '\0';
    commandtbl_init();
    tokentbl_init();
    vartbl_init();
    ON_FAILURE_RETURN(ClearRuntime());
    ON_FAILURE_RETURN(streamio_init(&display_flush, &display_putc, &display_write));
    ON_FAILURE_RETURN(interrupt_init());
    ON_FAILURE_RETURN(mmtime_init());
    ON_FAILURE_RETURN(SwitchPlatform(mmb_state.default_simulate));

    RETURN_RESULT(kOk);
}



// run a program
// this will continuously execute a program until the end (marked by TWO zero chars)
// the argument p must point to the first line to be executed
// We need to suppress a spurious(?) warning about 'p' being clobbered by setjmp().
// fixed in PicoMite 74f8f23
// ON ERROR SKIP's count is used up by the statements of the ExecuteProgram
// that ran it, not by those of a FUNCTION one of them calls: a FUNCTION's body
// runs in an ExecuteProgram of its own, one deeper. A SUB's body runs in its
// caller's loop, so its statements count, as before. ExecDepth is the current
// depth (0 at the prompt), ErrorState.skip_depth the depth the count is used
// up at.
int ExecDepth = 0;
int ContinueErrorSkip = 0, ContinueErrorSkipDepth = 0;  // the program's ON ERROR, kept for CONTINUE
// Out of ExecuteProgram(), which is slower with it inside.
/** After an error: the calls the statement at this level had begun, and their locals. */
__attribute__((noinline)) static void drop_calls(int level) {
    if (LocalIndex > level) ClearVars(level + 1);
    LocalIndex = level;
    while (gosubindex > 0 && levelstack[gosubindex - 1] > level) gosubindex--;
}

static int runtime_count = 0;                                       // the programs begun, see ClearRuntime()

DIAGNOSTIC_IGNORE_CLOBBERED
void ExecuteProgram(const char *p) {
    // LOG_FN_ENTRY("p=%p", p);

    int i;
    int SaveLocalIndex = 0;
    // As they are for every statement here: a PRINT that is going on has a FUNCTION in it, TAB() counts in its file and
    // @(x, y, mode) holds to its end.
    const int SavePrintFnbr = streamio_print_fnbr, SavePrintMode = display_print_mode_now;
    const uint8_t SaveInPage = in_page;
    const PageExpression *SavePage = page_expression;
    const int SaveRuntime = runtime_count;
    const char *SaveLinePtr = NULL;
    int MyDepth = ++ExecDepth;
    jmp_buf SaveErrNext;                                            // we call ExecuteProgram() recursively so we need
    memcpy(SaveErrNext, ErrNext, sizeof(jmp_buf));                  // to store/restore old jump buffer between calls
    skipspace(p);                                                   // just in case, skip any whitespace
    while(1) {
        if(*p == 0) p++;                                            // step over the zero byte marking the beginning of a new element
        // LOG_DEBUG("Executing line %d: %s", CountLines(p), FMT_CSTRING(p));
        if(*p == T_NEWLINE) {
            CurrentLinePtr = p;                                     // and pointer to the line for error reporting
            if (mmb_profiling) profile_line(p);
#if !defined(MX170)
            TraceBuff[TraceBuffIndex] = p;                          // used by TRACE LIST
            if(++TraceBuffIndex >= TRACE_BUFF_SIZE) TraceBuffIndex = 0;
#endif
            assert(p < (char *) (ProgMemory + PROG_FLASH_SIZE));
            if (TraceOn) {
#if defined(__mmb4l__)
                // Copied from the CMM2,
                // looks like it has duplication with cmd_trace.c#TraceLines()
                static char buf[TKNBUF_SIZE];  // not on the stack of every level
                char buff[10];
                display_puts("[");
                if (thread_current) {
                    snprintf(buff, sizeof(buff), "#%d:", thread_current);
                    display_puts(buff);
                }
                memcpy(buf, p, sizeof(buf));
                char *ename, *cpos = NULL;
                // fixed in PicoMite 6aa8870
                // The loader's note "'|line" is the first '|' outside a string constant;
                // one inside a string is not the note. A line number and a label are
                // binary and stepped over, as a byte of them may be a '"'.
                bool in_quotes = false;
                for (i = 0; i < (int) sizeof(buf) - 1 && !(buf[i] == 0 && buf[i + 1] == 0); i++) {
                    if (buf[i] == 0) {
                        in_quotes = false;                              // a string ends with its element
                    } else if (!in_quotes && buf[i] == T_LINENBR) {
                        i += 2;
                    } else if (!in_quotes && buf[i] == T_LABEL) {
                        i += (unsigned char) buf[i + 1] + 1;
                    } else if (buf[i] == '"') {
                        in_quotes = !in_quotes;
                    } else if (buf[i] == '|' && !in_quotes) {
                        cpos = &buf[i];
                        break;
                    }
                }
                if (cpos != NULL) {
                    if ((ename = strrchr(cpos, ',')) != NULL) {  // the last: a file name may have one
                        *ename = 0;
                        cpos++;
                        ename++;
                        if (*cpos == '\'') cpos++;
                        display_puts(cpos);
                        display_puts(":");
                        display_puts(ename);
                    } else {
                        cpos++;
                        IntToStr(buff, atoi(cpos), 10);
                        display_puts(buff);
                    }
                }
                display_puts("]");
#else
                inpbuf[0] = '[';
                IntToStr(inpbuf + 1, CountLines(p), 10);
                strcat(inpbuf, "]");
                display_puts(inpbuf);
#endif
                ON_FAILURE_ERROR(display_flush());
                mmtime_sleep_ns(MICROSECONDS_TO_NANOSECONDS(1000)); // TODO: Why?
            }
            p++;                                                    // and step over the token
        }
        if(*p == T_LINENBR) p += 3;                                 // and step over the number
        skipspace(p);                                               // and skip any trailing white space
        if(p[0] == T_LABEL) {                                       // got a label
            p += p[1] + 2;                                          // skip over the label
            skipspace(p);                                           // and any following spaces
        }

        if(*p) {                                                    // if p is pointing to a command
            const CompiledStatement *compiled = __builtin_expect(compile_live, 0) ? compile_statement(p) : NULL;
            if (__builtin_expect(compiled != NULL, 0)) {
                cmdline = compiled->cmdline;
                nextstmt = compiled->next;
            } else {
                // A SUB is called by its name, which can be one letter: two bytes on is the next statement then.
                // fixed in PicoMite 9c1aeb9
                nextstmt = cmdline = p + (p[0] >= C_BASETOKEN) * sizeof(CommandToken);
                skipspace(cmdline);
                skipelement(nextstmt);
            }
            if(*p && *p != '\'') {                                  // ignore a comment line
                SaveLocalIndex = LocalIndex;                        // save this if we need to cleanup after an error
                SaveLinePtr = CurrentLinePtr;                       // READ leaves it at the DATA

#if defined(__APPLE__)
                // macOS's setjmp() also saves the signal mask, with two system
                // calls (sigprocmask and sigaltstack) on every statement; _setjmp()
                // does not, as glibc's setjmp() does not. Nothing jumps to ErrNext
                // from a signal handler, so there is no mask to restore. error.c
                // jumps back with the matching _longjmp().
                if (_setjmp(ErrNext) == 0) {                        // return to the else leg of this if error and OPTION ERROR SKIP/IGNORE is in effect
#else
                if (setjmp(ErrNext) == 0) {                         // return to the else leg of this if error and OPTION ERROR SKIP/IGNORE is in effect
#endif
                    if (p[0] >= C_BASETOKEN && p[1] >= C_BASETOKEN) {
                        cmdtoken = commandtbl_decode(p);
                        targ = T_CMD;
                        mmresult_clear();
                        if (mmb_profiling) profile_command(cmdtoken);
                        if (__builtin_expect(!compiled, 1) || !compile_run(compiled)) commandtbl[cmdtoken].fptr();  // execute the command
                        if (__builtin_expect(struct_write_back_count, 0)) struct_write_back(MyDepth);
                    } else if (__builtin_expect(!compiled, 1) || !compile_run(compiled)) {
                        if (!isnamestart(*p)) error("Invalid character: %", (int)(*p));
                        // it could be a defined command (subroutine)
                        i = compiled && compiled->sub >= 0 ? compiled->sub : FindSubFun(p, kSub);
                        if(i >= 0) {                                // >= 0 means it is a user defined command
                            DefinedSubFun(false, p, i, NULL, NULL, NULL, NULL);
                        }
                        else
                            error_unknown_command(p);
                    }
                } else {
                    drop_calls(SaveLocalIndex);                     // restore so that we can clean up any memory leaks
                    CurrentLinePtr = SaveLinePtr;
                    // Not after a RUN in a FUNCTION: what called it is over.
                    const bool same = SaveRuntime == runtime_count;
                    in_page = same ? SaveInPage : 0;
                    page_expression = same ? SavePage : NULL;
                    streamio_print_fnbr = same ? SavePrintFnbr : 0;
                    (void) display_print_mode(same ? SavePrintMode : 0);
                    ExecDepth = MyDepth;                            // the error may have come from a deeper call
                    struct_write_back_discard(MyDepth);
                    ClearTempMemory();
                }

                // if OPTION ERROR SKIP decrement the count - we do not error if it is greater than zero
                if (mmb_error_state_ptr->skip > 0 && ExecDepth <= mmb_error_state_ptr->skip_depth) {
                    mmb_error_state_ptr->skip--;
                    mmb_error_state_ptr->skip_depth = ExecDepth;    // a count a FUNCTION leaves goes on in its caller
                }
                if (TempMemoryIsChanged) ClearTempMemory();          // at the end of each command we need to clear any temporary string vars
                perform_background_tasks_after_statement();
                if (__builtin_expect(thread_active, 0)) thread_schedule();
                interrupt_check();                                  // check for an MMBasic interrupt and handle it
            }
            p = nextstmt;
        }

        if ((p[0] == 0 && p[1] == 0) || (p[0] == 0xff && p[1] == 0xff)) {
            break;                                                  // the end of the program is marked by TWO zero chars, empty flash by two 0xff
        }
    }

    memcpy(ErrNext, SaveErrNext, sizeof(jmp_buf));                  // restore jump buffer
    ExecDepth = MyDepth - 1;

    RETURN_VOID();
}
DIAGNOSTIC_RESTORE


/********************************************************************************************************************************************
 Code associated with processing user defined subroutines and functions
********************************************************************************************************************************************/

/**
 * @brief  Formats error message from a call to AddFunction().
 */
static const char *FormatAddFunctionError(MmResult result, FunType type) {
    switch (result) {
        case kDuplicateFunction:
            if (type == kLabel) return "Duplicate label";
            break;
        case kInvalidName:
            switch (type) {
                case kFunction:
                    return "Invalid function name";
                case kLabel:
                    // Does not seem to be possible;
                    // the tokeniser doesn't recognise it as a label.
                    return "Invalid label";
                default:
                    return "Invalid subroutine name";
            }
            break;
        case kNameTooLong:
            switch (type) {
                case kFunction:
                    return "Function name too long";
                case kLabel:
                    // Does not seem to be possible;
                    // the tokeniser doesn't recognise it as a label.
                    return "Label too long";
                default:
                    return "Subroutine name too long";
            }
            break;
        default:
            break;
    }

    return mmresult_to_string(result);
}

/**
 * @brief  Adds a function, label or subroutine to the function table.
 */
static MmResult AddFunction(const char **p, FunType type, const char *addr) {
    char name[MAXVARLEN + 1];
    MmResult result = parse_name(p, name);
    if (SUCCEEDED(result)) {
        int fun_idx = -1;
        result = funtbl_add(name, type, addr, &fun_idx);
    }
    return result;
}

/**
 * @brief  Populates the function table by searching ProgMemory for functions,
 *         labels and subroutines.
 */
static MmResult PrepareFunctionTable(bool abort_on_error) {
    const char *p = ProgMemory;
    CurrentLinePtr = NULL;

    ON_FAILURE_RETURN(funtbl_clear());

    for (;;) {

        // If we are not at the start of a line then look for the '/0' marking
        // the start of a statement and step over it.
        if (*p != T_NEWLINE) {
            while(*p) p++;
            p++;
        }

        if (*p == 0) break;                         // The end of the program.
        if (*p == T_NEWLINE) CurrentLinePtr = p++;  // Record newline and step over token.
        if (*p == T_LINENBR) p += 3;                // Step over token and 2-byte line number

        skipspace(p);

        // Have we found a label ?
        if (*p == T_LABEL) {
            p += 2; // Step over the token and the length byte.
            MmResult result = AddFunction(&p, kLabel, CurrentLinePtr);
            if (FAILED(result) && abort_on_error) {
                return mmresult_ex(result, FormatAddFunctionError(result, kLabel));
            }
            skipspace(p);
        }

        // Have we found a function or subroutine ?
        const CommandToken cmd = commandtbl_decode(p);
        if (cmd == cmdSUB || cmd == cmdCSUB || cmd == cmdFUN || cmd == cmdCFUN) {
            int type = (cmd == cmdSUB || cmd == cmdCSUB) ? kSub : kFunction;
            const char *addr = p;
            p += sizeof(CommandToken); // Step over the token.
            MmResult result = AddFunction(&p, type, addr);
            if (FAILED(result) && abort_on_error) {
                return mmresult_ex(result, FormatAddFunctionError(result, type));
            }
        }
    }

    return kOk;
}

/**
 * @brief  Populates the font table by searching for font entries in CFunctionFlash.
 */
static MmResult PrepareFontTable() {
    font_clear_user_defined();

    uint32_t *p = (uint32_t *) CFunctionFlash;

    if (!p) return kOk; // To handle unit-tests that have not setup CFunctionFlash.

    while (*p != 0xFFFFFFFF) {
        const uint64_t font_id = *((uint64_t *) p) + 1;
        if (font_id <= (uint64_t) FONT_TABLE_SIZE) {
            FontTable[font_id] = (unsigned char *) (p + 3);
        }
        p += 2;  // Skip the font number / CSub address.
        const uint32_t length = *p;
        p += 1;  // Skip the length.
        p += length / 4;  // Skip the data.
        while ((uintptr_t) p % 8 != 0) {
            // Expect zeroes until the next 64-bit boundary.
            if (*p != 0x00) return INTERNAL_FAULT;
            p++;
        }
    }

    return kOk;
}

MmResult PrepareProgram(bool abort_on_error) {
    // LOG_FN_ENTRY("abort_on_error=%d", abort_on_error);
    compile_stop();
    ON_FAILURE_RETURN(PrepareFunctionTable(abort_on_error));
    {
        MmResult result = struct_prepare();
        if (FAILED(result) && abort_on_error) return result;
    }
    ON_FAILURE_RETURN(PrepareFontTable());
    compile_start();
    RETURN_RESULT(kOk);
}

/**
 * @brief  Finds a FUNCTION/SUBroutine by name in the function table.
 *
 * @param[in]  p          pointer to start of function name.
 * @param[in]  type_mask  kSub             - to find a subroutine.
 *                        kFunction        - to find a function.
 *                        kSub | kFunction - to find a subroutine or function.
 * @return                the index of the function in funtbl[],
 *                        or -1 if the function could not be found.
 */
int FindSubFun(const char *p, uint8_t type_mask) {
    assert(type_mask >= 1 || type_mask <= 3);

    if (__builtin_expect(struct_type_count, 0) && struct_find_base(p, NULL) >= 0) return -1;  // name.member

    char name[MAXVARLEN + 1];
    MmResult result = parse_name(&p, name);

    int fun_idx = -1;
    if (SUCCEEDED(result)) result = funtbl_find(name, type_mask, &fun_idx);

    const char *msg = NULL;
    switch (result) {
        case kOk:
            CASE_FALLTHROUGH;
        case kFunctionNotFound:
            return fun_idx;
        case kNameTooLong:
            switch (type_mask) {
                case kFunction:
                    msg = "Function name too long";
                    break;
                case kSub:
                    msg = "Subroutine name too long";
                    break;
                case kFunction | kSub:
                    msg = "Function/subroutine name too long";
                    break;
                default:
                    break;
            }
            break;
        case kFunctionTypeMismatch:
            if (funtbl[fun_idx].type == kLabel) return -1;
            switch (type_mask) {
                case kSub:
                    msg = "Not a subroutine";
                    break;
                case kFunction | kSub:
                    // I don't think this is currently possible.
                    msg = "Not a function/subroutine";
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }

    error_throw_ex(result, msg ? msg : mmresult_to_string(result));
    return -1;
}



bool IsLoopOfCaller(int level, const char *start, const char *end) {
    if (cmdline > start && cmdline < end) return false;             // back in it, by a GOTO out of the SUB
    for (int i = gosubindex - 1; i >= 0; i--) {
        if (substack[i]) return level < levelstack[i];              // not a GOSUB, which may leave a loop around it
    }
    return false;
}

void loops_end(const void *memory, size_t bytes) {
    const char *from = (const char *) memory;
    int kept = 0;
    for (int i = 0; i < forindex; i++) {
        struct s_forstack loop = forstack[i];
        if ((const char *) loop.var >= from && (const char *) loop.var < from + bytes) {
            loop.var = NULL;
            // One that a GOTO left goes when the same FOR is ended again, so that they do not fill the table.
            for (int k = 0; k < kept; k++) {
                if (!forstack[k].var && forstack[k].forptr == loop.forptr && forstack[k].level == loop.level) {
                    memmove(&forstack[k], &forstack[k + 1], (size_t) (--kept - k) * sizeof(loop));
                    break;
                }
            }
        }
        forstack[kept++] = loop;
    }
    forindex = kept;
}

static int over_calls = 0, over_level = 0;

void calls_are_over(bool over) {
    over_calls = over ? gosubindex : 0;
    over_level = over ? LocalIndex : 0;
}

bool calls_live(void) {
    return LocalIndex > over_level;
}

/** Is a global variable in the text from p to the end of the line, or with commands false of the statement? */
static bool text_uses(const char *p, const char *variable, bool commands) {
    bool command = commands;  // what comes next is one
    for (;;) {
        skipspace(p);
        if (*p == 0) {
            if (!commands || p[1] == 0 || p[1] == T_NEWLINE) return false;
            p++;
            command = true;
        } else if (*p == '\'') {
            p += strlen(p);
        } else if ((unsigned char) *p >= C_BASETOKEN) {
            if (command) {
                const CommandToken token = commandtbl_decode(p);
                // The text EXECUTE runs is not seen here, nor the READ that takes a value from a DATA line.
                if (token == cmdDATA || commandfunction(token) == cmd_execute) return true;
                if (token == cmdLOOP || token == cmdWEND) {  // the test may stand at the DO
                    for (int i = doindex - 1; i >= 0; i--) {
                        if (dostack[i].loopptr != p) continue;
                        if (dostack[i].evalptr && text_uses(dostack[i].evalptr, variable, false)) return true;
                        break;
                    }
                }
                command = false;
                p += sizeof(CommandToken);
            } else {
                const FunctionToken token = tokentbl_read(&p);
                if ((tokentype(token) & T_FUN) && tokenfunction(token) == fun_eval) return true;
                command = token == tokenTHEN || token == tokenELSE;
            }
        } else if (*p == '"') {
            p = strchr(p + 1, '"');
            if (!p) return true;
            p++;
            command = false;
        } else if (isnamestart(*p)) {
            const char *name = p;
            while (isnamechar(*p)) p++;
            // A member of a structure is behind its name and a dot.
            const size_t length = strnlen(variable, MAXVARLEN);
            if ((size_t) (p - name) >= length && strncasecmp(name, variable, length) == 0
                    && ((size_t) (p - name) == length || name[length] == '.' || length == MAXVARLEN)) return true;
            command = false;
        } else {
            p++;
            command = false;
        }
    }
}

/** Is the name that of a local variable, at this level? */
static bool is_local_name(const char *name, int level) {
    for (int i = 0; level > 0 && i < varcnt; i++) {
        if (vartbl[i].type != T_NOTYPE && vartbl_level(&vartbl[i]) == level
                && strncasecmp(vartbl[i].name, name, MAXVARLEN) == 0) return true;
    }
    return false;
}

void erase_in_function(int var_idx) {
    const char *name = vartbl[var_idx].name;
    for (const PageExpression *e = page_expression; e; e = e->outer) {
        if (text_uses(e->text, name, false)) error_throw_legacy("Invalid in a function");
    }
    for (int i = over_calls; i < gosubindex; i++) {
        if (gosubstack[i]) continue;  // not a FUNCTION
        const char *line = errorstack[i];
        // At the prompt the line has gone. After a jump the place is somewhere in the line.
        bool uses = !line || line < ProgMemory || line >= ProgMemory + PROG_FLASH_SIZE;
        if (!uses) {
            if (*line != T_NEWLINE) line = error_line_start(line);
            if (*line == T_NEWLINE) line++;
            if (*line == T_LINENBR) line += 3;
            skipspace(line);
            if (*line == T_LABEL) line += (unsigned char) line[1] + 2;
            uses = text_uses(line, name, true) && !is_local_name(name, levelstack[i] - 1);
        }
        if (uses) error_throw_legacy("Invalid in a function");
    }
}

/** Has a SUB whose locals are above this level been given the variable, or a part of it, as an argument? */
static bool variable_is_argument(int var_idx, int level, int to_level) {
    const struct s_vartbl *var = &vartbl[var_idx];
    const char *data = (const char *) &var->val;
    size_t bytes = sizeof(var->val);
    if (var->dims[0] != 0 || (var->type & (T_STR | T_STRUCT))) {
        data = var->val.s;
        bytes = redim_bytes(var);
    }
    for (int i = 0; i < varcnt; i++) {
        if (!(vartbl[i].type & T_PTR) || vartbl_level(&vartbl[i]) <= level || vartbl_level(&vartbl[i]) > to_level) continue;
        if (vartbl[i].val.s >= data && vartbl[i].val.s < data + bytes) return true;
    }
    return false;
}

bool static_is_live(int var_idx) {
    return vartbl[var_idx].owner != 0 && variable_is_argument(var_idx, over_level, LocalIndex);
}

void erase_check(int var_idx) {
    erase_in_function(var_idx);
    if (variable_is_argument(var_idx, over_level, LocalIndex)) {
        char name[MAXVARLEN + 1] = { 0 };
        memcpy(name, vartbl[var_idx].name, MAXVARLEN);
        error_throw_legacy("$ is in use by a subroutine", name);
    }
    // Typed at the prompt: the SUB that a break left cannot go on.
    if (ContinuePoint && variable_is_argument(var_idx, 0, INT_MAX)) ContinuePoint = NULL;
}

void variable_loops_end(int var_idx) {
    if (forindex == 0) return;
    const struct s_vartbl *var = &vartbl[var_idx];
    loops_end(&var->val, sizeof(var->val));
    if (!(var->type & T_PTR) && (var->dims[0] > 0 || (var->type & (T_STR | T_STRUCT)))) loops_end(var->val.s, redim_bytes(var));
}

void DefinedSubFunSaveState(DefinedSubFunState *state) {
    state->line_ptr = CurrentLinePtr;
    state->nextstmt = nextstmt;
    state->cmdtoken = cmdtoken;
    state->cmdline = cmdline;
    state->gosubindex = gosubindex;
    state->localindex = LocalIndex;
}

void DefinedSubFunRestoreState(DefinedSubFunState *state) {
    if (LocalIndex != state->localindex) ClearVars(LocalIndex);  // delete any local variables
    TempMemoryIsChanged = true;

    CurrentLinePtr = state->line_ptr;
    nextstmt = state->nextstmt;
    cmdtoken = state->cmdtoken;
    cmdline = state->cmdline;
    gosubindex = state->gosubindex;
    LocalIndex = state->localindex;
}

void DefinedSubFunRestoreStateCb(void *state) {
    DefinedSubFunRestoreState((DefinedSubFunState *) state);
}

/**
 * An element for an array parameter, as in show a(3): the array begins there and ends with
 * the one it is of. It kept the whole one's bounds and could be read and written past its end.
 * Several dimensions stay: the last that has room is shortened to whole rows, and an index
 * reaches what is left of a row, see findvar(). Those behind it have one element.
 */
static void array_from_element(struct s_vartbl *param, const struct s_vartbl *whole, const char *element) {
    const VarPart *part = vartbl_part(whole);
    if (part) vartbl_parts[param - vartbl] = *part;
    if (element == whole->val.s) return;
    int64_t size = 8, stride[MAXDIM + 1] = { 1 };
    if (whole->type & T_STRUCT) size = struct_type(whole->size)->size;
    else if (whole->type & T_STR) size = whole->size + 1;
    int n = 0;
    for (; n < MAXDIM && whole->dims[n] != 0; n++) stride[n + 1] = stride[n] * (DimUpper(whole->dims[n]) + 1 - mmb_options.base);
    const int64_t before = (element - whole->val.s) / size;
    const int64_t left = (part ? part->left : stride[n]) - before;
    if (before <= 0 || left <= 0) return;
    if (part) n = part->dim + 1;
    while (n-- > 0) {
        const int elements = left < stride[n] ? 1 : (int) (left / stride[n]);
        const int upper = elements - 1 + mmb_options.base;
        param->dims[n] = upper ? upper : DIM_ONE;
        if (left < stride[n]) continue;
        vartbl_parts[param - vartbl] = (VarPart) { (int) left, n };
        break;
    }
}

/** Is index i, above its bound, in what is left of a row? Not inline: it is rare, and findvar() is not. */
static __attribute__((noinline, cold)) bool index_in_part(const struct s_vartbl *var, const DIMTYPE *dim, int i) {
    if (dim[i] < mmb_options.base) return false;
    int64_t offset = 0, step = 1;
    for (int k = 0; k <= i; k++) {
        offset += (dim[k] - mmb_options.base) * step;
        step *= DimUpper(var->dims[k]) + 1 - mmb_options.base;
    }
    return vartbl_in_part(var, i, offset);
}

char *text_of_call(const char *name, const char *args) {
    skipspace(args);
    const char *end = args;
    for (bool quoted = false; *end && (quoted || *end != '\''); end++) {  // no comment, and not the number of the line
        if (*end == '"') quoted = !quoted;
    }
    while (end > args && end[-1] == ' ') end--;
    const bool wrap = *args == '(' && getclosebracket(args) + 1 < end;
    char *text = GetTempMemory(strlen(name) + (end - args) + 4);
    sprintf(text, wrap ? "%s(%.*s)" : "%s %.*s", name, (int) (end - args), args);
    return text;
}

/** Is this argument, a name to its end, a() with nothing in the brackets? */
bool is_whole_array(const char *arg) {
    const char *end = arg + strlen(arg);
    while (end > arg && end[-1] == ' ') end--;
    if (end == arg || *--end != ')') return false;
    while (end > arg && end[-1] == ' ') end--;
    return end > arg && end[-1] == '(';
}

// This function is responsible for executing a defined subroutine or function.
// As these two are similar they are processed in the one lump of code.
//
// The arguments when called are:
//   isfun    = true if we are executing a function
//   cmd      = pointer to the command name used by the caller (in program memory)
//   index    = index into funtbl[i] which points to the definition of the sub or funct
//   fa, i64a, sa and typ are pointers to where the return value is to be stored (used by functions only)
int fun_array_count = 0;

void DefinedSubFun(int isfun, const char *cmd, int index, MMFLOAT *fa, MMINTEGER *i64a, char **sa, int *typ) {
    const bool array_allowed = fun_array_count < 0;
    fun_array_count = 0;
    const char *fun_dims = NULL;                                    // the bounds of a FUNCTION that returns an array
    DefinedSubFunState caller_state;
    DefinedSubFunSaveState(&caller_state);
    error_set_callback(DefinedSubFunRestoreStateCb, &caller_state);
    const char *SubLinePtr = funtbl[index].addr;                    // used for error reporting
    // A CSUB or CFUNCTION holds machine code for the device it was written for.
    const CommandToken def_token = commandtbl_decode(SubLinePtr);
    if (def_token == cmdCSUB || def_token == cmdCFUN) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    const char *p =  SubLinePtr + sizeof(CommandToken);             // point to the sub or function definition
    skipspace(p);
    const char *ttp = p;

    // copy the sub/fun name from the definition into temp storage and terminate
    // p is left pointing to the end of the name (ie, start of the argument list in the definition)
    CurrentLinePtr = SubLinePtr;                                    // report errors at the definition
    char fun_name[MAXVARLEN + 2];  // Include extra byte for optional type suffix
    {
        char *tp = fun_name;
        *tp++ = *p++; while(isnamechar(*p)) *tp++ = *p++;
        if(*p == '$' || *p == '%' || *p == '!') {
            if(!isfun) {
                error("Type specification is invalid: @", (int)(*p));
            }
            *tp++ = *p++;
        }
        *tp = 0;
    }

    if(isfun && *p != '(' && (*SubLinePtr != cmdCFUN)) error("Function definition");

    // find the end of the caller's identifier, tp is left pointing to the start of the caller's argument list
    CurrentLinePtr = caller_state.line_ptr;                         // report errors at the caller
    const char *tp = cmd + 1;
    while(isnamechar(*tp)) tp++;
    if(*tp == '$' || *tp == '%' || *tp == '!') {
        if(!isfun) error("Type specification");
        tp++;
    }
    if(p[-1] != tp[-1] && toupper(p[-1]) != toupper(tp[-1])) error("Inconsistent type suffix");

    // if this is a function we check to find if the function's type has been specified with AS <type> and save it
    CurrentLinePtr = SubLinePtr;                                    // report errors at the definition
    int FunType = T_NOTYPE;
    if(isfun) {
        ttp = skipvar(ttp, false);                                  // point to after the function name and bracketed arguments
        skipspace(ttp);
        if (tokentbl_peek(ttp) == tokenAS) {                        // are we using Microsoft syntax (eg, AS INTEGER)?
            tokentbl_read(&ttp);                                    // step over the AS token
            if (!struct_type_count || !struct_check_type(ttp, &FunType)) {
                ttp = CheckIfTypeSpecified(ttp, &FunType, true);    // get the type
            }
            if(!(FunType & T_IMPLIED)) error("Variable type");
            skipspace(ttp);
            if (*ttp == '(') {                                      // AS INTEGER(5)
                if (!(FunType & (T_INT | T_NBR))) error("Variable type");
                if (!array_allowed) {
                    CurrentLinePtr = caller_state.line_ptr;         // the error is the caller's
                    error("Array function is only valid in an array assignment");
                }
                fun_dims = ttp;
            }
        }
        FunType |= (V_FIND | V_DIM_VAR | V_LOCAL | V_EMPTY_OK);
    }


    // from now on
    // tp  = the caller's argument list
    // p   = the argument list for the definition
    skipspace(tp); skipspace(p);

#if defined(MICROMITE)
    const CommandToken cmd = commandtbl_decode(SubLinePtr);

    // if this is a CFUNCTION we can skip all the rest and just execute the CFUNCTION and return its value
    if (cmd == cmdCFUN) {
        skipspace(p);
        if(*p != '(')
            *typ = T_INT;
        else {                                                      // find the type
            char *pp = p;
            while(*pp != ')' && *pp != 0) pp++;
            if(*pp == 0) ERROR_SYNTAX;
            pp++; skipspace(pp);
            CheckIfTypeSpecified(pp, typ, false);
            *typ &= ~T_IMPLIED;
        }
        switch(*typ) {                                              // return the correct type of value
            union {
                float ftmp;
                int itmp;
            } u;
            case T_INT:  *i64a = CallCFunction(SubLinePtr, tp, p, CallersLinePtr); break;
            case T_NBR:  u.itmp = (int)CallCFunction(SubLinePtr, tp, p, CallersLinePtr);
                         *fa = u.ftmp;
                         #if !defined(MX170)
                           RoundDoubleFloat(fa);
                         #endif
                         break;
            case T_STR:  *sa = (char *)((unsigned int)CallCFunction(SubLinePtr, tp, p, CallersLinePtr)); break;
        }
        TempMemoryIsChanged = true;                                 // signal that temporary memory should be checked
        return;
    }

    // similar if this is a CSUB
    if (cmd == cmdCSUB) {
        CallCFunction(SubLinePtr, tp, p, CallersLinePtr);           // run the CSUB
        TempMemoryIsChanged = true;                                 // signal that temporary memory should be checked
        return;
    }
#endif

    // from now on we have a user defined sub or function (not a C routine)

    // fixed in PicoMite 54c2de4
    // A SUB called with its arguments in brackets, MySub(a, b): nothing may
    // follow the closing bracket. MySub (a - b) \ 8 - 1 passed a - b and
    // dropped the rest without a word, as MySub (a), b dropped b. A
    // FUNCTION's bracket is followed by the rest of its expression.
    if (!isfun && *tp == '(') {
        CurrentLinePtr = caller_state.line_ptr;                     // the error is the caller's
        checkend(getclosebracket(tp) + 1);
        CurrentLinePtr = SubLinePtr;
    }

    if(gosubindex >= MAXGOSUB) error("Too many nested SUB/FUN");
    errorstack[gosubindex] = caller_state.line_ptr;
    levelstack[gosubindex] = LocalIndex + 1;
    // fixed in PicoMite b0f448e
    substack[gosubindex] = SubLinePtr;
    gosubstack[gosubindex++] = isfun ? NULL : nextstmt;             // NULL signifies that this is returned to by ending ExecuteProgram()
    if (mmb_profiling) profile_sub_enter(index, gosubindex);

    // allocate memory for processing the arguments
    union u_argval {
        MMFLOAT f;                                                  // the value if it is a float
        MMINTEGER i;                                                // the value if it is an integer
        MMFLOAT *fa;                                                // pointer to the allocated memory if it is an array of floats
        MMINTEGER *ia;                                              // pointer to the allocated memory if it is an array of integers
        char *s;                                                    // pointer to the allocated memory if it is a string
    };

    enum ParamConvention {
        kParamConventionDefault,
        kParamConventionByVal,
        kParamConventionByRef
    };

    struct s_args {
        union u_argval val[MAX_ARG_COUNT];
        int type[MAX_ARG_COUNT];
        struct s_vartbl *var[MAX_ARG_COUNT];                        // the caller's variable; what follows is not cleared

        // Arguments provided by caller.
        char buf1[ARGBUF_SIZE];
        char *v1[MAX_ARG_COUNT];
        int c1;

        // Parameters in sub/fun definition.
        char buf2[ARGBUF_SIZE];
        char *v2[MAX_ARG_COUNT];
        enum ParamConvention convention[MAX_ARG_COUNT];
        int c2;
    } *args = GetTempMemoryPart(sizeof(struct s_args), offsetof(struct s_args, buf1));

    // now split up the arguments in the caller.
    CurrentLinePtr = caller_state.line_ptr;                         // report errors at the caller
    args->c1 = 0;
    if (*tp) makeargs(&tp, MAX_ARG_COUNT, args->buf1, args->v1, &args->c1,
                      (*tp == '(') ? DELIM_BRA_COMMA : DELIM_COMMA);

    // split up the arguments in the definition.
    CurrentLinePtr = SubLinePtr;                                    // report errors at the definition
    args->c2 = 0;
    if (*p) makeargs(&p, MAX_ARG_COUNT, args->buf2, args->v2, &args->c2,
                     (*p == '(') ? DELIM_BRA_COMMA : DELIM_COMMA);

    // Step through arguments in definition determining the calling convention.
    // Note this updates the args->v2[] values to jump over the BYREF/BYVAL string
    // and just point at the argument name.
    for (int i = 0; i < args->c2; i += 2) {
        args->convention[i] = kParamConventionDefault;
        skipspace(args->v2[i]);
        if ((args->v2[i][0] | 0x20) != 'b' || (args->v2[i][1] | 0x20) != 'y') continue;
        if ((checkstring(args->v2[i] + 2, "VAL")) != NULL) {        // if BYVAL
            args->v2[i] += 5;                                       // skip to the variable start
            args->convention[i] = kParamConventionByVal;
        } else if ((checkstring(args->v2[i] + 2, "REF")) != NULL) { // if BYREF
            args->v2[i] += 5;                                       // skip to the variable start
            args->convention[i] = kParamConventionByRef;
        }
        skipspace(args->v2[i]);
    }

    // error checking
    if (args->c2 && (args->c2 & 1) == 0) error("Argument list");
    CurrentLinePtr = caller_state.line_ptr;                         // report errors at the caller
    if (args->c1 > args->c2 || (args->c1 && (args->c1 & 1) == 0)) error("Argument list");

    // step through the arguments supplied by the caller and get the value supplied
    // these can be:
    //    - missing (ie, caller did not supply that parameter)
    //    - a variable, in which case we need to get a pointer to that variable's data and save its index so later we can get its type
    //    - an expression, in which case we evaluate the expression and get its value and type
    for (int i = 0; i < args->c2; i += 2) {  // count through the arguments in the definition of the sub/fun
        if(i < args->c1 && *args->v1[i]) {
            // check if the argument is a valid variable
            if(i < args->c1 && isnamestart(*args->v1[i]) && *skipvar(args->v1[i], false) == 0) {
                // yes, it is a variable (or perhaps a user defined function which looks the same)?
                if(!(FindSubFun(args->v1[i], kFunction) >= 0 && strchr(args->v1[i], '(') != NULL)) {
                    // This is a valid variable.
                    // Set args->value to point to the variable's data and args->type to its type.
                    args->val[i].s = findvar(args->v1[i], V_FIND | V_EMPTY_OK);     // get a pointer to the variable's data
                    args->type[i] = vartbl[VarIndex].type;                          // and the variable's type
                    args->var[i] = &vartbl[VarIndex];
                    if (VarIndex >= MAXVARS) {                      // a member of a structure
                        if (struct_is_strided(&vartbl[VarIndex])) {
                            error("A member of all elements cannot be an argument: $", args->v1[i]);
                        }
                        args->var[i] = (struct s_vartbl *) GetTempMemory(sizeof(struct s_vartbl));
                        *args->var[i] = vartbl[VarIndex];
                    }
                    if(args->type[i] & T_CONST) {
                        args->type[i] = 0;                                          // we don't want to point to a constant
                    } else {
                        args->type[i] |= T_PTR;                                     // flag this as a pointer
                    }
                }
            }

            switch (args->convention[i]) {
                case kParamConventionByRef:
                    if ((args->type[i] & T_PTR) == 0) error("Variable required for BYREF");
                    break;
                case kParamConventionByVal:
                    if (args->type[i] & T_STRUCT) {
                        args->type[i] &= ~T_PTR;                    // copied below
                    } else if ((args->type[i] & T_PTR) && !is_whole_array(args->v1[i])) {
                        // Its value is here. Evaluating it again would work out an element's index a second time.
                        const char *data = args->val[i].s;
                        args->type[i] = TypeMask(args->type[i]);
                        if (args->type[i] & T_STR) {
                            args->val[i].s = GetTempStrMemory();
                            Mstrcpy(args->val[i].s, data);
                        } else {
                            args->val[i].i = *(const MMINTEGER *) data;  // or the float's bits
                        }
                    } else {
                        args->type[i] = 0; // Remove any pointer flag in the caller.
                    }
                    break;
                default:
                    // Do nothing.
                    break;
            }

            // a FUNCTION that returns a structure
            if (args->type[i] == 0 && struct_type_count && isnamestart(*args->v1[i])) {
                const int fun_idx = FindSubFun(args->v1[i], kFunction);
                if (fun_idx >= 0 && strchr(args->v1[i], '(') && struct_is_function(fun_idx)
                        && *skipvar(args->v1[i], false) == 0) {
                    int struct_idx = 0;
                    args->val[i].s = struct_value(args->v1[i], &struct_idx);
                    args->type[i] = T_STRUCT;
                    args->var[i] = (struct s_vartbl *) GetTempMemory(sizeof(struct s_vartbl));
                    args->var[i]->type = T_STRUCT;
                    args->var[i]->size = (uint8_t) struct_idx;
                }
            }

            // if argument is present and is not a pointer to a variable then evaluate it as an expression
            if (args->type[i] == 0) {
                MMFLOAT fa = 0.0;
                MMINTEGER ia = 0;
                char *sa = NULL;
                evaluate(args->v1[i], &fa, &ia, &sa, &args->type[i], false);  // get the value and type of the argument
                if (args->type[i] & T_NBR) {
                    args->val[i].f = fa;
                } else if (args->type[i] & T_INT) {
                    args->val[i].i = ia;
                } else if(args->type[i] & T_STR) {
                    args->val[i].s = GetTempStrMemory();
                    Mstrcpy(args->val[i].s, sa);
                }
            }
        }
    }

    // now we step through the parameters in the definition of the sub/fun
    // for each one we create the local variable and compare its type to that supplied in the callers list
    // fixed in PicoMite b98e203
    // A call typed at the prompt runs at level 1, over the locals an error
    // or a break left in a SUB or FUNCTION ("already declared"): that call
    // is over, so its locals and loops go, and CONTINUE cannot go back into
    // it. Not at the prompt itself: CONTINUE after a break needs them.
    if (caller_state.line_ptr == NULL && LocalIndex == 0) {
        ClearVars(1);
        if (ContinueLocalIndex > 0) ContinuePoint = NULL;
    }
    LocalIndex++;
    char *tp2;                                                      // temporary non-const char *
                                                                    // it will be pointing into the items of args->v2[] which we know
                                                                    // are not constants so we can cast away const-ness as necessary
                                                                    // to remove warnings.

    for (int i = 0; i < args->c2; i += 2) {                         // count through the arguments in the definition of the sub/fun
        CurrentLinePtr = SubLinePtr;                                // report errors at the definition

        int ArgType = T_NOTYPE;
        tp2 = (char *) skipvar(args->v2[i], false);                 // point to after the variable
        skipspace(tp2);
        if (tokentbl_peek(tp2) == tokenAS) {                        // are we using Microsoft syntax (eg, AS INTEGER)?
            *tp2++ = '\0';                                          // terminate the string and step over the AS token
            for (int i = 1; i < tokensize(tokenAS); ++i) *tp2++ = ' ';
            if (!struct_type_count || !struct_check_type(tp2, &ArgType)) {
                tp2 = (char *) CheckIfTypeSpecified(tp2, &ArgType, true);  // and get the type
            }
            if(!(ArgType & T_IMPLIED)) error("Variable type");
        }
        ArgType |= (V_FIND | V_DIM_VAR | V_LOCAL | V_EMPTY_OK);
        (void) findvar(args->v2[i], ArgType);                       // declare the local variable
        if(vartbl[VarIndex].dims[0] > 0) error("Argument list");    // if it is an array it must be an empty array

        CurrentLinePtr = caller_state.line_ptr;                     // report errors at the caller

        // a structure takes one of its own type and nothing else does
        if (args->type[i] && ((vartbl[VarIndex].type | args->type[i]) & T_STRUCT)) {
            if (!(args->type[i] & T_STRUCT)) error("Expected a structure variable");
            if (!(vartbl[VarIndex].type & T_STRUCT)) error("Incompatible type: $", args->v1[i]);
            if (vartbl[VarIndex].size != args->var[i]->size) error("Structure type mismatch");
            if (vartbl[VarIndex].dims[0] == 0 && args->var[i]->dims[0] != 0
                    && args->val[i].s == args->var[i]->val.s) {
                // The whole array for one structure, unless it is written as its first element.
                if (is_whole_array(args->v1[i])) error("Expected a structure variable");
            }
        }

        // if the definition called for an array, special processing and checking will be required
        if(vartbl[VarIndex].dims[0] == -1) {
            int j;
            if(!args->var[i] || args->var[i]->dims[0] == 0) error("Expected an array");
            if(TypeMask(vartbl[VarIndex].type) != TypeMask(args->type[i])) {
                error("Incompatible type: $", args->v1[i]);
            }
            if (!(args->type[i] & T_PTR)) error("Dimensions");      // BYVAL and an element: no array, as with a whole one
            vartbl[VarIndex].val.s = NULL;
            for(j = 0; j < MAXDIM; j++)                             // copy the dimensions of the supplied variable into our local variable
                vartbl[VarIndex].dims[j] = args->var[i]->dims[j];
            array_from_element(&vartbl[VarIndex], args->var[i], args->val[i].s);
        }

        // if this is a pointer and the type is NOT the same as that requested in the sub/fun definition
        if((args->type[i] & T_PTR) && TypeMask(vartbl[VarIndex].type) != TypeMask(args->type[i])) {
            if (args->convention[i] == kParamConventionByRef) error("BYREF requires same types: $", args->v1[i]);
            if((TypeMask(vartbl[VarIndex].type) & T_STR) || (TypeMask(args->type[i]) & T_STR))
                error("Incompatible type: $", args->v1[i]);
            // fixed in PicoMite ee680d4
            // make this into an ordinary argument; args->val[i].s already points
            // to the data, an array's element or a pointer variable's target
            args->val[i].i = *(MMINTEGER *)args->val[i].s;
            args->type[i] &= ~T_PTR;                                // and remove the pointer flag
        }

        // if this is a pointer (note: at this point the caller type and the required type must be the same)
        if(args->type[i] & T_PTR) {
            // the argument supplied was a variable so we must setup the local variable as a pointer
            if((vartbl[VarIndex].type & (T_STR | T_STRUCT)) && vartbl[VarIndex].val.s != NULL) {
                FreeMemory(vartbl[VarIndex].val.s);                            // free up the local variable's memory if it is a pointer to a string
            }
            vartbl[VarIndex].val.s = args->val[i].s;                           // point to the data of the variable supplied as an argument
            vartbl[VarIndex].type |= T_PTR;                                    // set the type to a pointer
            vartbl[VarIndex].size = args->var[i]->size;            // just in case it is a string copy the size
        // this is not a pointer
        } else if(args->type[i] != 0) {                                        // in getting the memory args->type[] is initialised to zero
            // the parameter was an expression or a just straight variables with different types (therefore not a pointer))
            if (args->type[i] & T_STRUCT) {                                     // a copy of a structure
                if (vartbl[VarIndex].dims[0] != 0) error("Dimensions");         // not of an array
                memcpy(vartbl[VarIndex].val.s, args->val[i].s, struct_type(vartbl[VarIndex].size)->size);
            } else if((vartbl[VarIndex].type & T_STR) && (args->type[i] & T_STR)) {   // both are a string
                Mstrcpy(vartbl[VarIndex].val.s, args->val[i].s);
                ClearSpecificTempMemory(args->val[i].s);
            } else if((vartbl[VarIndex].type & T_NBR) && (args->type[i] & T_NBR)) // both are a float
                vartbl[VarIndex].val.f = args->val[i].f;
            else if((vartbl[VarIndex].type & T_NBR) && (args->type[i] & T_INT))   // need a float but supplied an integer
                vartbl[VarIndex].val.f = args->val[i].i;
            else if((vartbl[VarIndex].type & T_INT) && (args->type[i] & T_INT))   // both are integers
                vartbl[VarIndex].val.i = args->val[i].i;
            else if((vartbl[VarIndex].type & T_INT) && (args->type[i] & T_NBR))   // need an integer but was supplied with a MMFLOAT
                vartbl[VarIndex].val.i = FloatToInt64(args->val[i].f);
            else 
                error("Incompatible type: $", args->v1[i]);
        }
    }

    // temp memory used in setting up the arguments can be deleted now
    ClearSpecificTempMemory(args);

    // set the CurrentSubFunName which is used to create static variables
    strcpy(CurrentSubFunName, fun_name);

    // if it is a defined command we simply point to the first statement in our command and allow ExecuteProgram() to carry on as before
    // exit from the sub is via cmd_return which will decrement LocalIndex
    if(!isfun) {
        skipelement(p);
        CurrentLinePtr = nextstmt = p;                              // point to the body of the subroutine, which may be in its line
        error_clear_callback();
        return;
    }

    const bool regex_pattern = mmb_regex_pattern;
    mmb_regex_pattern = false;                                      // not for the strings in the function

    // if it is a defined function we have a lot more work to do.  We must:
    //   - Create a local variable for the function's name
    //   - Save the globals being used by the current command that caused the function to be called
    //   - Invoke another instance of ExecuteProgram() to execute the body of the function
    //   - When that returns we need to restore the global variables
    //   - Get the variable's value and save that in the return value globals (fret or sret)
    //   - Return to the expression parser
    char *pvar;
    if (fun_dims) {
        // The bounds are read now: they may depend on the arguments.
        const size_t len = (size_t) (getclosebracket(fun_dims) + 1 - fun_dims);
        char name[STRINGSIZE + MAXVARLEN + 2];
        if (len > STRINGSIZE) error("Dimensions");
        strcpy(name, fun_name);
        strncat(name, fun_dims, len);
        CurrentLinePtr = SubLinePtr;                                // report errors at the definition
        pvar = findvar(name, FunType | V_FUNCT);
        CurrentLinePtr = caller_state.line_ptr;
        if (vartbl[VarIndex].dims[0] < 0) error("Dimensions");
    } else {
        pvar = findvar(fun_name, FunType | V_FUNCT);                // declare the local variable
    }
    FunType = vartbl[VarIndex].type;
    if (fun_dims) {                                                 // our own memory, at the previous level
        int count = 1;
        for (int i = 0; i < MAXDIM && vartbl[VarIndex].dims[i] != 0; i++) {
            count *= DimUpper(vartbl[VarIndex].dims[i]) + 1 - mmb_options.base;
        }
        FreeMemory(vartbl[VarIndex].val.s);
        vartbl[VarIndex].type |= T_PTR;
        LocalIndex--;
        pvar = vartbl[VarIndex].val.s = GetTempMemory((size_t) count * 8);
        LocalIndex++;
        skipelement(p);
        error_clear_callback();
        CurrentLinePtr = p;
        ExecuteProgram(p);
        if (mmb_profiling) profile_sub_leave(gosubindex);
        *sa = pvar;
        *typ = FunType;
        DefinedSubFunRestoreState(&caller_state);
        mmb_regex_pattern = regex_pattern;
        fun_array_count = count;
        return;
    }
    if(FunType & T_STR) {
        FreeMemory(vartbl[VarIndex].val.s);                         // free the memory if it is a string
        vartbl[VarIndex].type |= T_PTR;
        LocalIndex--;                                               // allocate the memory at the previous level
        vartbl[VarIndex].val.s = GetTempMemory(STRINGSIZE);         // and use our own memory
        pvar = vartbl[VarIndex].val.s;
        LocalIndex++;
    }
    if (FunType & T_STRUCT) {                                       // the same for a structure
        FunType |= STRUCT_TYPE_BITS(vartbl[VarIndex].size);
        FreeMemory(vartbl[VarIndex].val.s);
        vartbl[VarIndex].type |= T_PTR;
        LocalIndex--;
        vartbl[VarIndex].val.s = GetTempMemory(struct_type(vartbl[VarIndex].size)->size);
        pvar = vartbl[VarIndex].val.s;
        LocalIndex++;
    }
    skipelement(p);                                                 // point to the body of the function

    error_clear_callback();
    const uint8_t page = in_page;
    if (page) in_page = IN_PAGE_ANSWERED;                           // the names here are the program's
    CurrentLinePtr = p;                                             // its body may be in its line
    ExecuteProgram(p);                                              // execute the function's code
    if (page) in_page = page;
    if (mmb_profiling) profile_sub_leave(gosubindex);

    mmb_regex_pattern = regex_pattern;
    // return the value of the function's variable to the caller
    if(FunType & T_NBR)
        *fa = *(MMFLOAT *) pvar;
    else if(FunType & T_INT)
        *i64a = *(MMINTEGER *) pvar;
    else
        *sa = pvar;                                                 // for a string we just need to return the local memory
    *typ = FunType;                                                 // save the function type for the caller

    DefinedSubFunRestoreState(&caller_state);
}



/********************************************************************************************************************************************
 take an input line and turn it into a line with tokens suitable for saving into memory
********************************************************************************************************************************************/

//take an input string in inpbuf[] and copy it to tknbuf[] and:
// - convert the line number to a binary number
// - convert a label to the token format
// - convert keywords to tokens
// - convert the colon to a zero char
// the result in tknbuf[] is terminated with MMFLOAT zero chars
// if the arg console is true then do not add a line number

// A command's name as a variable's, as in version 8: at the start of a statement
// NAME = x, or NAME$, NAME% or NAME! = x, is an assignment, so a program that
// used the name before the command came still runs. Not where the name is a
// keyword, an operator or a function as well (FOR, TIMER, DATE$: the variable
// could not be read back), nor where NAME = is the command's own. An array's
// element, NAME(i) = x, only for the few names that cannot start a comparison,
// as IF (a) = b THEN does.
static bool command_name_is_variable(int command, const char *after) {
    static const char *const own[] = { "Flags", "Case", "Rem", "Run", "Data" };
    static const char *const arrays[] = { "Git", "NN", "Tile", "Type" };
    const char *name = commandtbl[command].name;
    // fixed in PicoMite 08fb9f2
    // With its type letter a name is a variable or an array, BOX%(1) = 5 and DATA% = 5; a REM stays one.
    const bool typed = *after == '$' || *after == '%' || *after == '!';
    if (typed) after++;
    skipspace(after);
    if (*after == '(') {
        bool is_array = typed;
        for (size_t i = 0; i < sizeof(arrays) / sizeof(arrays[0]); i++) {
            is_array |= strcasecmp(name, arrays[i]) == 0;
        }
        if (!is_array) return false;
        int depth = 0;
        bool in_quotes = false;
        for (; *after; after++) {
            if (*after == '"') in_quotes = !in_quotes;
            if (in_quotes) continue;
            if (*after == '(') depth++;
            if (*after == ')' && --depth == 0) break;
        }
        if (*after) after++;
        skipspace(after);
    }
    if (*after != '=') return false;
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); i++) {
        if ((!typed || command == cmdREM) && strcasecmp(name, own[i]) == 0) return false;
    }
    for (int i = 0; i < tokentbl_size - 1; i++) {
        if (strcasecmp(name, tokentbl[i].name) == 0) return false;
    }
    return true;
}

// A comment's character as the tokeniser keeps it, in ASCII, as the bytes of
// 0x80 and more are tokens in a tokenised line.
static char tokenise_ascii(char c) {
    c &= 0x7f;
    return (c < ' ' || c == 0x7f) ? ' ' : c;
}

// Does an expression begin at p with a function, or with NOT or INV? "PI = 3" does not count.
static bool starts_with_function(const char *p) {
    if (checkstring(p, "NOT") || checkstring(p, "INV")) return true;
    for (int i = 0; i < tokentbl_size - 1; i++) {
        if (!(tokentbl[i].type & (T_FUN | T_FNA)) || !keyword_on_device(tokentbl[i].devices)) continue;
        const char *tp = tokentbl[i].name, *tp2 = p;
        while (toupper(*tp2) == toupper(*tp) && *tp != 0) {
            tp++; tp2++;
            if (*tp == '(') skipspace(tp2);
        }
        if (*tp != 0 || (isnameend(*(tp - 1)) && isnamechar(*tp2))) continue;
        skipspace(tp2);
        return *tp2 != '=' || !(tokentbl[i].type & T_FNA);
    }
    return false;
}

// Is there an operator at p, which goes on from what stands before it?
static bool starts_with_operator(const char *p) {
    if (strncmp(p, "/*", 2) == 0 || strncmp(p, "*/", 2) == 0) return false;
    return (*p && strchr("+-*/\\^<>", *p)) || checkstring(p, "MOD") || checkstring(p, "AND")
            || checkstring(p, "OR") || checkstring(p, "XOR");
}

// Is the name at p a SUB of the program? One of these is called, whatever follows its name.
static bool names_sub(const char *p) {
    const int i = FindSubFun(p, kSub | kFunction);
    return i >= 0 && funtbl[i].type == kSub;
}

// Is there nothing but a number at p, up to the end of the statement or an ELSE? THEN and ELSE jump to it.
static bool is_line_number(const char *p) {
    if (!isdigit(*p)) return false;
    while (isdigit(*p)) p++;
    skipspace(p);
    return *p == '\0' || *p == ':' || *p == '\'' || checkstring(p, "ELSE");
}

// Writes the CALC an expression at the prompt stands for, and MM.ANSWER if it goes on from the last one.
// What is left of the line, at p, needs up to two bytes a character without a CALC of its own.
static void implied_calc(char **op, const char *p, bool goes_on) {
    if (*op + 2 * strlen(p) > tknbuf + TKNBUF_SIZE - 32) ERROR_STRING_TOO_LONG;
    commandtbl_encode(op, commandtbl_get("Calc"));
    if (goes_on) {
        memcpy(*op, "MM.ANSWER", 9);
        *op += 9;
    }
}


void tokenise(int console) {
    char *p, *op;
    int i;
    int firstnonwhite;
    int labelvalid;

    // first, make sure that only printable characters are in the line. A byte
    // of 0x80 or more is kept for now, as in a string constant it is part of
    // a UTF-8 character such as an umlaut.
    p = inpbuf;
    while(*p) {
        if((unsigned char) *p < ' ' || *p == 0x7f)  *p = ' ';
        p++;
    }

    // setup the input and output buffers
    p = inpbuf;
    op = tknbuf;
    if(!console) *op++ = T_NEWLINE;

    // get the line number if it exists
    {
        char *tp = p;
        skipspace(tp);
        for(i = 0; i < 8; i++) if(!isxdigit(tp[i])) break;  // test if this is eight hex digits
        if(isdigit(*tp) && i < 8) {                         // if it a digit and not an 8 digit hex number (ie, it is CFUNCTION data) then try for a line number
            char *endptr;
            i = strtol(tp, &endptr, 10);
            tp = endptr;
            if(!console && i > 0 && i <= MAXLINENBR) {
                *op++ = T_LINENBR;
                *op++ = (i>>8);
                *op++ = (i & 0xff);
            }
            p = tp;
        }
    }

    // process the rest of the line
    firstnonwhite = true;
    labelvalid = true;
    bool after_then = false;                                        // the statement follows a THEN or ELSE
    while(*p) {

        // just copy a space
        if(*p == ' ') {
            *op++ = *p++;
            continue;
        }

        // first look for quoted text and copy it across
        // this will also accept a string without the closing quote and it will add the quote in
        if(*p == '"') {
            do {
                *op++ = *p++;
            } while(*p != '"' && *p);
            *op++ = '"';
            if(*p == '"') p++;
            continue;
        }

        // copy anything after a comment ('), as ASCII as before
        if(*p == '\'') {
            char t;
            do {
                t = tokenise_ascii(*p++);
                *op++ = t;
            } while(*p);
            if (t == '\'') *op++ = 32;
            continue;
        }

        // check for multiline separator (colon) and replace with a zero char
        if(*p == ':') {
            *op++ = 0;
            p++;
            while(*p == ':') {                                      // insert a space between consecutive colons
                *op++ = ' ';
                *op++ = 0;
                p++;
            }
            firstnonwhite = true;
            after_then = false;
            continue;
        }

        // a member of an element of an array of structures, pts(3).x: copied
        // as text, as it may be named like a function or start like an exponent
        if(*p == '.' && op > tknbuf && *(op - 1) == ')' && isnamestart(p[1])) {
            do {
                *op++ = *p++;
            } while(isnamechar(*p));
            firstnonwhite = false;
            labelvalid = false;
            continue;
        }

        // An expression at the prompt is CALC, as in PicoMite core/MMBasic.c tokenise(); main.c sees to one at
        // the start of the line that has no name there.
        if (firstnonwhite && console == TOKENISE_PROMPT) {
            const bool goes_on = !isnamestart(*p) && starts_with_operator(p);
            if (goes_on || (isdigit(*p) && !(after_then && is_line_number(p))) || *p == '(' || (*p == '.' && isdigit(p[1]))) {
                implied_calc(&op, p, goes_on);
                firstnonwhite = labelvalid = false;
            }
        }

        // not whitespace or string or comment - try a number
        if(isdigit(*p) || *p == '.') {                              // valid chars at the start of a number
            while(isdigit(*p) || *p == '.' || *p == 'E' || *p == 'e')
                if (*p == 'E' || *p == 'e') {   // check for '+' or '-' as part of the exponent
                    *op++ = *p++;                                   // copy the number
                    if (*p == '+' || *p == '-') {                   // BUGFIX by Gerard Sexton
                        *op++ = *p++;                               // copy the '+' or '-'
                    }
                } else {
                    *op++ = *p++;                                   // copy the number
                }
            firstnonwhite = false;
            continue;
        }

        // not whitespace or string or comment or number - see if we can find a label or a token identifier
        if(firstnonwhite) {                                         // first entry on the line must be a command
            // these variables are only used in the search for a command code
            char *tp2, *match_p = NULL;
            int64_t match_i = -1, match_l = 0;
            // first test if it is a print shortcut char (?) - this needs special treatment
            if(*p == '?') {
                match_i = cmdPRINT;
                if(*++p == ' ') p++;                                // eat a trailing space
                match_p = p;
            } else {
                // now try for a command in the command table
                // this works by scanning the entire table looking for the match with the longest command name
                // this is needed because we need to differentiate between END and END SUB for example.
                // without looking for the longest match we might think that we have a match when we found just END.
                const char *tp;
                for(i = 0 ; i < commandtbl_size - 1; i++) {
                    if (!keyword_on_device(commandtbl[i].devices)) continue;
                    tp2 = p;
                    tp = commandtbl[i].name;
                    while(toupper(*tp2) == toupper(*tp) && *tp != 0) {
                        if(*tp == ' ')
                            skipspace(tp2);                         // eat up any extra spaces between keywords
                        else
                            tp2++;
                        tp++;
                        if(*tp == '(') skipspace(tp2);              // eat up space between a keyword and bracket
                    }
                    // we have a match
                    if(*tp == 0 && (!isnamechar(*tp2) || (commandtbl[i].type & T_FUN))) {
                        if(*(tp - 1) != '(' && isnamechar(*tp2)) continue;   // skip if not the function
                        // save the details if it is the longest command found so far
                        if((int64_t) strlen(commandtbl[i].name) > match_l) {
                            match_p = tp2;
                            match_l = strlen(commandtbl[i].name);
                            match_i = i;
                        }
                    }
                }
            }

            if (match_i > -1 && isnamestart(*p) && command_name_is_variable(match_i, match_p)) {
                match_i = -1;                                       // the name is copied as text below
            }

            if (match_i > -1) {
                // we have found a command
                commandtbl_encode(&op, match_i);
                p = match_p;                                        // step over the command in the source
                if (match_i == cmdREM)                              // check if it is a REM command
                    while(*p) *op++ = tokenise_ascii(*p++);         // and in that case just copy everything
                else {
                    if(isalpha(*(p-1)) && *p == ' ')                // if the command is followed by a space
                        p++;                                        // skip over it (llist will restore the space)
                }
                firstnonwhite = false;
                labelvalid = false;                                 // we do not want any labels after this
                continue;
            }

            // next test if it is a label
            if(labelvalid && isnamestart(*p)) {
                const char *tp;
                for(i = 0, tp = p + 1; i < MAXVARLEN - 1; i++, tp++)
                    if(!isnamechar(*tp)) break;                     // search for the first invalid char
                if(*tp == ':') {                                    // Yes !!  It is a label
                    labelvalid = false;                             // we do not want any more labels
                    *op++ = T_LABEL;                                // insert the token
                    *op++ = tp - p;                                 // insert the length of the label
                    for(i = tp - p; i > 0; i--) *op++ = *p++;       // copy the label
                    p++;                                            // step over the terminating colon
                    continue;
                }
            }

            if (console == TOKENISE_PROMPT && isnamestart(*p) && starts_with_function(p) && !names_sub(p)) {
                implied_calc(&op, p, false);
                firstnonwhite = labelvalid = false;
                continue;
            }
        } else {
            // >>> is the Colour Maximite 2's shift right keeping the sign. It is
            // read here, ahead of the table search that would take it for >>.
            if (p[0] == '>' && p[1] == '>' && p[2] == '>') {
                tokentbl_write(&op, tokentbl_get(">>>"));
                p += 3;
                firstnonwhite = false;
                continue;
            }
            // check to see if it is a function or keyword
            const char *tp;
            char *tp2 = NULL;
            for(i = 0 ; i < tokentbl_size - 1; i++) {
                if (!keyword_on_device(tokentbl[i].devices)) continue;
                tp2 = p;
                tp = tokentbl[i].name;
                // check this entry
                while(toupper(*tp2) == toupper(*tp) && *tp != 0) {
                    tp++; tp2++;
                    if(*tp == '(') skipspace(tp2);
                }
                if(*tp == 0 && (!isnameend(*(tp - 1)) || !isnamechar(*tp2))) break;
            }
            if (i != tokentbl_size - 1) {
                // we have a  match
                const FunctionToken funtok = i + C_BASETOKEN;
                tokentbl_write(&op, funtok);
                p = tp2;                                            // and step over it in the source text
//                if(isalpha(*(p-1)) && *p == ' ') {                // if the token is an alpha string followed by a space
//                    p++;                                          // skip over it (llist will restore the space)
//                }
                if (funtok == tokenTHEN || funtok == tokenELSE)
                    firstnonwhite = after_then = true;              // a command is valid after a THEN or ELSE
                else
                    firstnonwhite = false;
                continue;
            }
        }

        // not whitespace or string or comment or token identifier or number
        // try for a variable name which could be a user defined subroutine or an implied let
        if(isnamestart(*p)) {                                       // valid chars at the start of a variable name
            if (firstnonwhite) {                                    // first entry on the line?
                const char *tp = skipvar(p, true);                  // find the char after the variable
                skipspace(tp);
                if (*tp == '=') {
                    commandtbl_encode(&op, cmdLET);
                } else if (console == TOKENISE_PROMPT && starts_with_operator(tp) && !names_sub(p)) {
                    implied_calc(&op, p, false);  // a SUB is called: "show -1, 2" is no expression
                }
            }
            while(isnamechar(*p)) *op++ = *p++;                     // copy the variable name
            firstnonwhite = false;
            labelvalid = false;                                     // we do not want any labels after this
            continue;
        }

        // special case where the character to copy is an opening parenthesis
        // we search back to see if the previous non space char was the end of an identifier and, if it is, we remove any spaces following the identifier
        // this enables the programmer to put spaces after a function name or array identifier without causing a confusing error
        if(*p == '(') {
            char *tp = op - 1;
            if(*tp == ' ') {
                while(*tp == ' ') tp--;
                if(isnameend(*tp)) op = tp + 1;
            }
        }

        // something else, so just copy the one character; a byte of 0x80 or
        // more outside a string would be read as a token
        if((unsigned char) *p >= 0x80) error_throw_legacy("Invalid character: only a string may hold non-ASCII text");
        *op++ = *p++;
       labelvalid = false;                                          // we do not want any labels after this
       firstnonwhite = false;

    }
    // end of loop, trim any trailing blanks (but not part of a line number)
    while(*(op - 1) == ' ' && op > tknbuf + 3) *--op = 0;
    // make sure that it is terminated properly
    *op++ = 0;  *op++ = 0;  *op++ = 0;                              // terminate with  zero chars
}




/********************************************************************************************************************************************
 routines for evaluating expressions
 the main functions are getnumber(), getinteger() and getstring()
********************************************************************************************************************************************/

/**
 * Convenience wrapper around evaluate() that returns the result as a
 * type-dispatched void pointer instead of writing to separate float,
 * integer and string output parameters.
 *
 * Suitable for call sites that need only the result value and its type, and
 * do not need to know how far through the token stream parsing advanced.
 * Call sites that need the post-expression position (e.g. to continue
 * parsing the same line) should call evaluate() directly.
 *
 * The result is stored in one of three function-scoped static variables, so
 * the returned pointer remains valid until the next call to DoExpression().
 * This function is therefore not reentrant.
 *
 * The expression must be correctly terminated (NUL, comma, closing
 * parenthesis or comment character); an error is thrown if it is not.
 * To suppress that check use evaluate() directly with the E_NOERROR flag.
 *
 * @param[in]     p  Pointer to the start of the expression in tokenised
 *                   memory.  Leading spaces are skipped automatically.
 * @param[in,out] t  On entry, an optional type constraint:
 *                     - T_NBR, T_INT or T_STR: throws an error if the
 *                       expression does not yield that type (coercion between
 *                       T_NBR and T_INT is performed where possible).
 *                     - T_NOTYPE: accepts any type without error.
 *                   On exit, holds the actual type of the result (T_NBR,
 *                   T_INT or T_STR).
 *
 * @return A void pointer to the result, which must be cast by the caller
 *         according to the type in @p t on exit:
 *           - T_NBR: cast to MMFLOAT *
 *           - T_INT: cast to MMINTEGER *
 *           - T_STR: cast to char * (MMBasic length-prefixed string)
 *         Returns NULL only if an internal fault is detected, in which case
 *         an error will also have been thrown.
 */
void mmbasic_check_stack(void) {
    if ((uintptr_t)__builtin_frame_address(0) < stack_floor) error("Stack overflow");
}

void *DoExpression(const char *p, int *t) {
    static MMFLOAT f = 0.0;
    static MMINTEGER i64 = 0;
    static char *s = NULL;

    // LOG_FN_ENTRY("p={%s}, *t=%d", FMT_CSTRING(p), *t);

    evaluate(p, &f, &i64, &s, t, false);
    if (*t & T_INT) {
        // LOG_FN_EXIT("*t=%d, result=%" PRId64, *t, i64);
        return &i64;
    } else if (*t & T_NBR) {
        // LOG_FN_EXIT("*t=%d, result=%g", *t, f);
        return &f;
    } else if (*t & T_STR) {
        // LOG_FN_EXIT("*t=%d, result=p{%s}", *t, FMT_PSTRING(s));
        return s;
    }

    ON_FAILURE_ERROR_EX(INTERNAL_FAULT, NULL);
    return NULL;  // To keep the compiler happy
}

/**
 * Evaluates a tokenised MMBasic expression.
 *
 * Parses and evaluates the expression beginning at @p p, dispatching through
 * getvalue() and doexpr() to handle operator precedence recursively.  On
 * return, exactly one of @p fa, @p ia or @p sa will hold the result, depending
 * on the type recorded in @p ta.
 *
 * @param[in]     p     Pointer to the start of the expression in tokenised
 *                      memory.  Leading spaces are skipped automatically.
 * @param[out]    fa    Receives the result when the expression yields T_NBR,
 *                      or the float equivalent when a T_INT result is coerced
 *                      to T_NBR by the type hint in @p ta.
 * @param[out]    ia    Receives the result when the expression yields T_INT,
 *                      or the integer equivalent when a T_NBR result is coerced
 *                      to T_INT by the type hint in @p ta.
 * @param[out]    sa    Receives a pointer to the result string when the
 *                      expression yields T_STR.
 * @param[in,out] ta    On entry, an optional type constraint:
 *                        - T_NBR, T_INT or T_STR: throws an error if the
 *                          expression does not yield that type (coercion between
 *                          T_NBR and T_INT is performed where possible).
 *                        - T_NOTYPE: accepts any type without error.
 *                      On exit, holds the actual type of the result (T_NBR,
 *                      T_INT or T_STR).
 * @param[in]     flags Behavioural flags.  Pass E_NOERROR to suppress the check
 *                      that the expression is followed by a valid terminator
 *                      (NUL, comma, closing parenthesis or comment character).
 *
 * @return Pointer to the first token in the stream immediately after the end
 *         of the expression, ready to be passed to the next parser call.
 */
const char *evaluate(const char *p, MMFLOAT *fa, MMINTEGER *ia, char **sa, int *ta, int flags) {
    // LOG_FN_ENTRY("p={%s}, fa=0x%" PRIxPTR ", ia=0x%" PRIxPTR ", sa=0x%" PRIxPTR
    //              ", *ta=%d, flags=%d",
    //              FMT_CSTRING(p), (uintptr_t)fa, (uintptr_t)ia, (uintptr_t)sa, *ta, flags);

    FunctionToken o;
    int t = *ta;
    char *s = NULL;

    if ((uintptr_t)__builtin_frame_address(0) < evaluate_floor) {
        if (compile_live) {
            const char *end = compile_evaluate(p, fa, ia, sa, ta, flags);
            if (end) return end;
        }
        mmbasic_check_stack();
    }

    p = getvalue(p, fa, ia, &s, &o, &t);                            // get the left hand side of the expression, the operator is returned in o
    while(o != E_END) p = doexpr(p, fa, ia, &s, &o, &t);            // get the right hand side of the expression and evaluate the operator in o

    // check that the types match and convert them if we can
    if((*ta & T_NBR || *ta & T_INT) && t & T_STR) error("Expected a number");
    if(*ta & T_STR && (t & T_NBR || t & T_INT)) {
        error("Expected a string");
    }
    if(o != E_END) error("Argument count");
    if((*ta & T_NBR) && (t & T_INT)) *fa = *ia;
    if((*ta & T_INT) && (t & T_NBR)) *ia = FloatToInt64(*fa);
    *ta = t;
    *sa = s;

    // check that the expression is terminated correctly
    if(!(flags & E_NOERROR)) {
        skipspace(p);
        if (!(*p == 0 || *p == ',' || *p == ')' || *p == '\'')) {
            error("Expression syntax");
        }
    }

    // LOG_FN_EXIT("p={%s}, *fa=%g, *ia=%" PRId64 ", *sa=p{%s}, *ta=%d", FMT_CSTRING(p), *fa, *ia,
    //             FMT_PSTRING(*sa), *ta);
    return p;
}


// evaluate an expression to get a number
MMFLOAT getnumber(const char *p) {
    int t = T_NBR;
    MMFLOAT f = 0.0;
    MMINTEGER i64 = 0;
    char *s = NULL;

    evaluate(p, &f, &i64, &s, &t, false);
    if(t & T_INT) return (MMFLOAT)i64;
    return f;
}


// evaluate an expression and return a 64 bit integer
MMINTEGER getinteger(const char *p) {
    int t = T_INT;
    MMFLOAT f = 0.0;
    MMINTEGER i64 = 0;
    char *s = NULL;

    evaluate(p, &f, &i64, &s, &t, false);
    if(t & T_NBR) return FloatToInt64(f);
    return i64;
}



// evaluate an expression and return an integer
// this will throw an error is the integer is outside a specified range
// this will correctly round the number if it is a fraction of an integer
MMINTEGER getint(const char *p, MMINTEGER min, MMINTEGER max) {
    MMINTEGER i = getinteger(p);
    int_check(i, min, max);
    return i;
}

void int_check(MMINTEGER i, MMINTEGER min, MMINTEGER max) {
    if (i < min || i > max) {
        // fixed in PicoMite 6aa8870
        // '%' in error() takes an int, so the 64-bit values are printed here.
        char buf[STRINGSIZE];
        sprintf(buf, "%" PRId64 " is invalid (valid is %" PRId64 " to %" PRId64 ")", i, min, max);
        error("$", buf);
    }
}



// evaluate an expression to get a string
char *getstring(const char *p) {
    int t = T_STR;
    MMFLOAT f = 0.0;
    MMINTEGER i64 = 0;
    char *s = NULL;

    evaluate(p, &f, &i64, &s, &t, false);
    return s;
}



char *string_to_change(const char *p, int *size, const char *not_a_string) {
    char *s = findvar(p, V_NOFIND_ERR);
    if (vartbl[VarIndex].type & T_CONST) ERROR_CANNOT_CHANGE_A_CONSTANT;
    if (!(vartbl[VarIndex].type & T_STR)) error(not_a_string);
    *size = vartbl[VarIndex].size;
    const char *end = skipvar(p, true);
    skipspace(end);
    if (!*end) return s;
    *size = MAXSTRLEN;
    char *copy = GetTempStrMemory();
    Mstrcpy(copy, getstring(p));
    return copy;
}



// evaluate an expression to get a string using the C style for a string
// as against the MMBasic style returned by getstring()
char *getCstring(const char *p) {
    char *tp;
    tp = GetTempStrMemory();                                        // this will last for the life of the command
    if (FAILED(Mstrcpy(tp, getstring(p)))) {                        // get the string and save in a temp place
        ClearSpecificTempMemory(tp);
        return NULL;
    }
    MtoC(tp);                                                       // convert to a C style string
    return tp;
}

bool calls_function(const char *p, FunctionToken o) {
    if (!funtbl_has_function) return false;
    int depth = 0;
    bool value = false;                                             // one has been met, so an operator is not a sign
    while (*p && *p != '\'') {
        if (*p == ' ') {
            p++;
        } else if (*p >= C_BASETOKEN) {
            const FunctionToken token = tokentbl_peek(p);
            const int type = tokentype(token);
            if (type & T_FUN) {                                     // the token has the opening bracket
                if (tokenfunction(token) == fun_call || tokenfunction(token) == fun_eval) return true;
                depth++;
            } else if (depth == 0 && o != E_END) {
                if ((type & T_OPER) && value && tokenprecedence(o) <= tokenprecedence(token)) return false;
                if (!(type & (T_OPER | T_FNA))) return false;       // THEN, TO ...
            }
            value = !(type & T_OPER);
            p += tokensize(token);
        } else if (*p == '"') {
            p = strchr(p + 1, '"');
            if (!p) return false;
            p++;
            value = true;
        } else if (isnamestart(*p)) {
            const char *after = p;
            while (isnamechar(*after)) after++;
            if (*after == '$' || *after == '%' || *after == '!') after++;
            if (*after == '(') {
                char name[MAXVARLEN + 1];
                int index = -1;
                if (SUCCEEDED(parse_name(&p, name)) && SUCCEEDED(funtbl_find(name, kFunction, &index))) return true;
            }
            p = after;
            value = true;
        } else {
            if (*p == '(') depth++;
            else if (*p == ')' && depth-- == 0) return false;
            else if (*p == ',' && depth == 0 && o != E_END) return false;
            p++;
            value = true;
        }
    }
    return false;
}

/** string_kept() for an expression with a bracket in it. Out of doexpr(), which is slower with it inside. */
void *findvar_type(const char *arg, int action) {
    if (!calls_function(arg, E_END)) return findvar(arg, action);
    // Each index becomes the base: s(f(1, 2), i).v() is s(0, 0).v().
    char *copy = (char *) GetTempMemory(strlen(arg) + 1);
    char *to = copy;
    int depth = 0;
    bool first = false;                                             // of an index: the base is written once
    for (const char *p = arg; *p; ) {
        if (depth == 0) {
            if (*p >= C_BASETOKEN) break;                           // beyond the variable
            if (*p == '(') {
                depth = 1;
                first = true;
            }
            *to++ = *p++;
        } else if (*p >= C_BASETOKEN) {
            const FunctionToken token = tokentbl_peek(p);
            if (tokentype(token) & T_FUN) depth++;                  // the token has the opening bracket
            p += tokensize(token);
            if (first) *to++ = '0' + mmb_options.base;
            first = false;
        } else if (*p == '"') {
            const char *end = strchr(p + 1, '"');
            p = end ? end + 1 : p + strlen(p);
        } else {
            if (*p == '(') depth++;
            if ((*p == ')' && --depth == 0) || (*p == ',' && depth == 1)) {
                first = *p == ',';
                *to++ = *p++;
                continue;
            }
            if (*p != ' ' && first) {
                *to++ = '0' + mmb_options.base;
                first = false;
            }
            p++;
        }
    }
    *to = '\0';
    return findvar(copy, action);
}

static __attribute__((noinline)) char *string_copied(char *s, const char *p, FunctionToken o) {
    // The last temporary string made here is no variable's.
    if (StrTmpIndex > 0 && s == StrTmp[StrTmpIndex - 1] && StrTmpLocalIndex[StrTmpIndex - 1] >= LocalIndex) return s;
    if (!calls_function(p, o)) return s;
    char *copy = GetTempStrMemory();                                // this will last for the life of the command
    Mstrcpy(copy, s);
    return copy;
}

char *string_kept(char *s, const char *p, FunctionToken o) {
    if (!funtbl_has_function) return s;
    // Most operands have no bracket before they end.
    bool value = false;
    for (const char *q = p; *q; q++) {
        if (*q == '(') return string_copied(s, p, o);
        if (*q >= C_BASETOKEN) {
            if (value && o != E_END) {
                const FunctionToken token = tokentbl_peek(q);
                if (!(tokentype(token) & T_OPER) || tokenprecedence(o) <= tokenprecedence(token)) return s;
            }
            return string_copied(s, p, o);
        }
        if (o != E_END && (*q == ',' || *q == ')')) return s;
        if (*q == '"') {
            q = strchr(q + 1, '"');
            if (!q) return s;
        }
        if (*q != ' ') value = true;
    }
    return s;
}

char *argstring_kept(char *s, char **argv, int argc, int i) {
    if (!funtbl_has_function) return s;
    char *kept = s;
    for (i += 2; i < argc && kept == s; i += 2) kept = string_kept(s, argv[i], E_END);
    return kept;
}

/**
 * Recursively evaluates a binary operator and its right-hand operand,
 * respecting operator precedence.
 *
 * On entry the caller supplies the left-hand value (in @p fa / @p ia / @p sa),
 * its type (in @p ta), and the operator that binds it to the right (in @p oo).
 * doexpr() then calls getvalue() to fetch the right-hand operand and peeks at
 * the operator beyond it (@p o2).  Two cases arise:
 *
 *   - If @p o2 has lower or equal precedence to @p o1, the pending operator
 *     @p o1 is applied immediately: the two operands are coerced to a common
 *     type as required by @p o1, the operator function is invoked via the
 *     token dispatch table, and the result is written back through @p fa /
 *     @p ia / @p sa and @p ta.  @p o2 is returned through @p oo so that
 *     evaluate()'s loop can continue with the next operator.
 *
 *   - If @p o2 has higher precedence than @p o1, doexpr() recurses with the
 *     right-hand value and @p o2 as the new left-hand state, effectively
 *     binding the higher-precedence operator first before returning to apply
 *     @p o1.
 *
 * Type coercion rules applied before dispatching the operator:
 *   - Operator requires T_NBR only: any T_INT operand is widened to T_NBR.
 *   - Operator requires T_INT only: any T_NBR operand is narrowed via
 *     FloatToInt64().
 *   - Operator accepts T_NBR | T_INT: if the operands are mixed, the T_INT
 *     operand is widened to T_NBR.
 *
 * @param[in]     p   Pointer to the token immediately after the operator
 *                    consumed by the caller (i.e. the start of the right-hand
 *                    operand).  Leading spaces are skipped by getvalue().
 * @param[in,out] fa  On entry, the left-hand float operand.  On exit, the
 *                    float result of applying operator @p oo (via the global
 *                    fret set by the operator function).
 * @param[in,out] ia  On entry, the left-hand integer operand.  On exit, the
 *                    integer result of applying operator @p oo (via iret).
 * @param[in,out] sa  On entry, the left-hand string operand.  On exit, the
 *                    string result of applying operator @p oo (via sret).
 * @param[in,out] oo  On entry, the pending binary operator token (o1) that
 *                    binds the left-hand value to the right.  On exit, the
 *                    next operator token (o2) found after the right-hand
 *                    operand, or E_END if no further operator exists.
 * @param[in,out] ta  On entry, the type of the left-hand operand (T_NBR,
 *                    T_INT or T_STR), masked via TypeMask().  On exit, the
 *                    type of the result after the operator has been applied.
 *
 * @return Pointer to the first token in the stream after the right-hand
 *         operand and the operator written to @p oo, ready for the next
 *         iteration of evaluate()'s loop or a further recursive call.
 */
const char *doexpr(const char *p, MMFLOAT *fa, MMINTEGER *ia, char **sa, FunctionToken *oo,
                   int *ta) {
    // LOG_FN_ENTRY("p={%s}, *fa=%g, *ia=%ld, *sa=p{%s}, *oo=%d, *ta=%d", FMT_CSTRING(p), *fa, *ia, FMT_PSTRING(*sa),
    //              *oo, *ta);
    // LOG_DEBUG("sret=p{%s}", FMT_PSTRING(sret));

    MMFLOAT fa1 = 0.0, fa2 = 0.0;
    MMINTEGER ia1 = 0, ia2 = 0;
    FunctionToken o1 = 0x0, o2 = 0x0;
    int t1 = 0, t2 = 0;
    char *sa1 = NULL, *sa2 = NULL;

    fa1 = *fa;
    ia1 = *ia;
    sa1 = *sa;
    t1 = TypeMask(*ta);
    o1 = *oo;
    if ((t1 & T_STR) && funtbl_has_function) sa1 = string_kept(sa1, p, o1);  // a FUNCTION in the right operand may change its variable
    p = getvalue(p, &fa2, &ia2, &sa2, &o2, &t2);
    while(1) {
        if(o2 == E_END || tokenprecedence(o1) <= tokenprecedence(o2)) {
            if((t1 & T_STR) != (t2 & T_STR)) error("Incompatible types in expression");
            targ = tokentype(o1) & (T_NBR | T_INT);
            if(targ == T_NBR) {                                     // if the operator does not work with ints convert the args to floats
                if(t1 & T_INT) { fa1 = ia1; t1 = T_NBR; }           // at this time the only example of this is op_div (/)
                if(t2 & T_INT) { fa2 = ia2; t2 = T_NBR; }
            }
            if(targ == T_INT) {                                     // if the operator does not work with floats convert the args to ints
                if(t1 & T_NBR) { ia1 = FloatToInt64(fa1); t1 = T_INT; }
                if(t2 & T_NBR) { ia2 = FloatToInt64(fa2); t2 = T_INT; }
            }
            if(targ == (T_NBR | T_INT)) {                               // if the operator will work with both floats and ints
                if(t1 & T_NBR && t2 & T_INT) { fa2 = ia2; t2 = T_NBR; } // if one arg is float convert the other to a float
                if(t1 & T_INT && t2 & T_NBR) { fa1 = ia1; t1 = T_NBR; }
            }
            if(!(tokentype(o1) & T_OPER) || !(tokentype(o1) & t1)) {
                error("Invalid operator");
            }
            farg1 = fa1; farg2 = fa2;                               // setup the float args (incase it is a float)
            sarg1 = sa1; sarg2 = sa2;                               // ditto string args
            iarg1 = ia1; iarg2 = ia2;                               // ditto integer args
            targ = t1;                                              // this is what both args are
            mmresult_clear();
            tokenfunction(o1)();                                    // call the operator function

            if (!(targ & T_STR)) {
                // sret should not be used, but log it anyway to catch stale values
                // LOG_DEBUG("after function call: targ=%d sret=p{%s}", targ, FMT_PSTRING(sret));
            }

            *oo = o2;
            *ta = targ;
            if (targ & T_NBR) *fa = fret;
            if (targ & T_INT) *ia = iret;
            if (targ & T_STR) *sa = sret;

            return p;
        }
        // the next operator has a higher precedence, recursive call to evaluate it
        else
            p = doexpr(p, &fa2, &ia2, &sa2, &o2, &t2);
    }

    // LOG_FN_EXIT("p={%s}, *fa=%g, *ia=%ld, *sa=%s, *oo=%d, *ta=%d", FMT_CSTRING(p), *fa, *ia, FMT_PSTRING(*sa),
    //          *oo, *ta);
}

/**
 * Copies a function's argument into its fresh buffer. Apart from getvalue(), which
 * then has fewer registers to save; for "x" the loop takes less than memcpy().
 */
__attribute__((noinline)) static void copy_argument(char *to, const char *from, size_t length) {
    if (length > 4) {
        memcpy(to, from, length);
    } else {
        for (size_t i = 0; i < length; i++) to[i] = from[i];
    }
}

/**
 * Fetches a single value from the token stream.
 *
 * Reads the next atomic value starting at @p p and returns it together with
 * the operator token that immediately follows it.  The value may be any of:
 *   - a unary prefix operator (NOT, INV, unary +, unary -) applied
 *     recursively to the next value;
 *   - a built-in function call (T_FUN with arguments, or T_FNA without);
 *   - a user-defined function call (identifier followed by parentheses);
 *   - a plain variable reference;
 *   - a decimal, floating-point, or based integer literal (&H, &O, &B);
 *   - a parenthesised sub-expression (delegated back to evaluate());
 *   - a quoted string constant (converted to MMBasic string format via CtoM()).
 *
 * This function is the leaf-level parser called by doexpr() and evaluate() to
 * obtain operands.  It does not perform type constraint checking; that is the
 * responsibility of evaluate().
 *
 * @param[in]  p   Pointer to the start of the value in tokenised memory.
 *                 Leading spaces are skipped automatically.
 * @param[out] fa  Receives the result as a float (MMFLOAT) when the value
 *                 yields T_NBR.
 * @param[out] ia  Receives the result as a 64-bit integer (MMINTEGER) when
 *                 the value yields T_INT.  Also used as an intermediate when
 *                 coercing a T_NBR result through the INV operator.
 * @param[out] sa  Receives a pointer to the result string when the value
 *                 yields T_STR, or to temporary memory allocated for a string
 *                 constant or function return value.
 * @param[out] oo  Receives the token of the binary operator immediately
 *                 following the value, or E_END if no operator is present.
 *                 This is consumed by doexpr() to drive the precedence loop.
 * @param[out] ta  Receives the type of the value that was fetched: T_NBR,
 *                 T_INT or T_STR.  Always written on exit; never read on entry.
 *
 * @return Pointer to the first token in the stream after the value and its
 *         trailing operator (i.e. after the token written to @p oo), ready
 *         for the next call to doexpr().
 */
const char *getvalue(const char* p, MMFLOAT* fa, MMINTEGER* ia, char** sa, FunctionToken* oo, int* ta) {
    MMFLOAT f = 0;
    MMINTEGER i64 = 0;
    char *s = NULL;
    int t = T_NOTYPE;
    const char *tp;
    int i;

    skipspace(p);
    if (*p >= C_BASETOKEN) { //don't waste time if not a built-in function
        const FunctionToken funtok = tokentbl_peek(p);
        // special processing for the NOT operator
        // just get the next value and invert its logical value
        if (tokenfunction(funtok) == op_not) {
            FunctionToken ro;
            p += tokensize(funtok);
            t = T_NOTYPE;
            p = getvalue(p, &f, &i64, &s, &ro, &t);                     // get the next value
            if (t & T_NBR)
                f = (MMFLOAT)((f != 0) ? 0 : 1);                        // invert the value returned
            else if (t & T_INT)
                i64 = ((i64 != 0) ? 0 : 1);
            else
                error("Expected a number");
            skipspace(p);
            if (t & T_NBR) *fa = f;                                     // save what we have
            if (t & T_INT) *ia = i64;
            if (t & T_STR) *sa = s;                                     // should never happen but just in case
            *ta = t;
            *oo = ro;
            return p;                                                   // return straight away as we already have the next operator
        }

        if (tokenfunction(funtok) == op_inv) {
            FunctionToken ro;
            uint64_t ut;
            p += tokensize(funtok);
            t = T_NOTYPE;
            p = getvalue(p, &f, &i64, &s, &ro, &t);                     // get the next value
            if (t & T_NBR)
                i64 = FloatToInt64(f);
            else if (!(t & T_INT))
                error("Expected a number");
            ut = ~(uint64_t)i64;
            i64 = (int64_t)ut;
            t = T_INT;
            skipspace(p);
            *ta = T_INT;
            *ia = i64;                                                  // save what we have (always T_INT)
            *oo = ro;
            return p;                                                   // return straight away as we already have the next operator
        }

        // special processing for the unary - operator
        // just get the next value and negate it
        if (tokenfunction(funtok) == op_subtract) {
            FunctionToken ro;
            p += tokensize(funtok);
            t = T_NOTYPE;
            p = getvalue(p, &f, &i64, &s, &ro, &t);                     // get the next value
            // fixed in PicoMite ad6d52f
            // The powers that follow the value are applied before it is
            // negated, left to right as doexpr() applies them: -2^2 is
            // -(2^2) = -4, and -2^3^2 is -((2^3)^2) = -64.
            while (ro != E_END && tokenfunction(ro) == op_exp)
                p = doexpr(p, &f, &i64, &s, &ro, &t);
            if (t & T_NBR)
                f = -f;                                                 // negate the MMFLOAT returned
            else if (t & T_INT)
                i64 = (MMINTEGER) -(uint64_t) i64;                      // negate the integer returned
            else
                error("Expected a number");
            skipspace(p);
            if (t & T_NBR) *fa = f;                                     // save what we have
            if (t & T_INT) *ia = i64;
            if (t & T_STR) *sa = s;                                     // should never happen but just in case
            *ta = t;
            *oo = ro;
            return p;                                                   // return straight away as we already have the next operator
        }

        if (tokenfunction(funtok) == op_add) {
            FunctionToken ro;
            p += tokensize(funtok);
            t = T_NOTYPE;
            p = getvalue(p, &f, &i64, &s, &ro, &t);                     // get the next value
            skipspace(p);
            if (t & T_NBR) *fa = f;                                     // save what we have
            if (t & T_INT) *ia = i64;
            if (t & T_STR) *sa = s;
            *ta = t;
            *oo = ro;
            return p;                                                   // return straight away as we already have the next operator
        }

        // if a function execute it and save the result
        if (tokentype(funtok) & (T_FUN | T_FNA)) {
            int tmp;
            tp = p;
            // if it is a function with arguments we need to locate the closing bracket
            // and copy the argument to a temporary variable so that functions like getarg() will work.
            if (tokentype(funtok) & T_FUN) {
                const char *p1 = p + tokensize(funtok);
                p = getclosebracket(p);                                 // find the closing bracket
                char *p2 = (char *) GetTempMemory(STRINGSIZE);          // this will last for the life of the command
                ep = p2;
                copy_argument(p2, p1, (size_t) (p - p1));
                p++;
            } else {
                p += tokensize(funtok);
            }
            targ = TypeMask(tokentype(funtok));                         // set the type of the function (which might need to know this)
            tmp = targ;
            tokenfunction(funtok)();                                    // execute the function

            if ((tmp & targ) == 0) {
                ON_FAILURE_ERROR_EX(
                    INTERNAL_FAULT_EX("function returned unexpected type: expected=%d, got=%d", tmp,
                                      targ),
                    NULL);
            }

            // Save the type of the function
            t = targ;

            // Save the result
            if (targ & T_NBR) f = fret;
            if (targ & T_INT) i64 = iret;
            if (targ & T_STR) s = sret;
        }
    }
    else {
        // if it is a variable or a defined function, find it and get its value
        if (isnamestart(*p)) {
            // first check if it is terminated with a bracket
            tp = p + 1;
            while (isnamechar(*tp)) tp++;                               // search for the end of the identifier
            if (*tp == '$' || *tp == '%' || *tp == '!') tp++;
            i = -1;
            if (*tp == '(') i = FindSubFun(p, kFunction);               // if terminated with a bracket it could be a function
            if (i >= 0) {                                               // >= 0 means it is a user defined function
                DefinedSubFun(true, p, i, &f, &i64, &s, &t);
            }
            else {
                void *val = findvar(p, V_FIND);
                t = TypeMask(vartbl[VarIndex].type);
                if (t & T_NBR) f = (*(MMFLOAT *)val);
                if (t & T_INT) i64 = (*(MMINTEGER *)val);
                if (t & T_STR) s = (char *)val;
            }
            // TypeMask() leaves nothing of a structure; a FUNCTION gives the flag back.
            if (__builtin_expect(!(t & (T_NBR | T_INT | T_STR)), 0)) error("A structure is not a value: $", p);
            // The end of the name is known; only what is in brackets is still to be stepped over.
            const char *bracket = tp;
            skipspace(bracket);
            p = *bracket == '(' ? skipvar(p, false) : tp;
        }
        // is it an ordinary numeric constant?  get its value if yes
        // a leading + or - might have been converted to a token so we need to check for them also
        else if (isdigit(*p) || *p == '.') {
            char ts[31], *tsp;
            int isi64 = true;
            tsp = ts;
            int isf = true;
            MMINTEGER scale = 0;
            // copy the first digit of the string to a temporary place
            if (*p == '.') {
                isi64 = false;
                scale = 1;
            }
            else if (isdigit(*p)) {
                i64 = (*p - '0');
            }
            *tsp++ = *p++;

            // now concatenate the remaining digits
            while ((DIGIT_CHARS[(uint8_t)*p]) && (tsp - ts) < 30) {
                if (*p >= '0' && *p <= '9') {
                    i64 = (MMINTEGER) ((uint64_t) i64 * 10 + (*p - '0'));
                    if (scale)scale *= 10;
                }
                else {
                    if ((*p) == '.') {
                        isi64 = false;
                        scale = 1;
                    }
                    else {
                        if (toupper(*p) == 'E' || *p == '-' || *p == '+') {
                            isi64 = false;
                            isf = false;
                        }
                    }
                }
                *tsp++ = *p++;                                          // copy the string to a temporary place
            }
            *tsp = 0;                                                   // terminate it
            if (isi64) {
                t = T_INT;
            }
            else if (isf && (tsp - ts) < 18) {
                f = (MMFLOAT)i64 / (MMFLOAT)scale;
                t = T_NBR;
            }
            else {
                f = (MMFLOAT)strtod(ts, &tsp);                          // and convert to a MMFLOAT
                t = T_NBR;
            }
        }


        // if it is a numeric constant starting with the & character then get its base and convert to an integer
        else if (*p == '&') {
            p++; i64 = 0;
            switch (toupper(*p++)) {
                case 'H':
                    while (isxdigit(*p)) {
                        i64 = (MMINTEGER) ((uint64_t) i64 << 4) | ((toupper(*p) >= 'A') ? toupper(*p) - 'A' + 10 : *p - '0');
                        p++;
                    }
                    break;
                case 'O':
                    while (*p >= '0' && *p <= '7') {
                        i64 = (i64 << 3) | (*p++ - '0');
                    }
                    break;
                case 'B':
                    while (*p == '0' || *p == '1') {
                        i64 = (i64 << 1) | (*p++ - '0');
                    }
                    break;
                default:
                    error("Type prefix");
            }
            t = T_INT;
        }
        // if opening bracket then first evaluate the contents of the bracket
        else if (*p == '(') {
            p++;                                                        // step over the bracket
            p = evaluate(p, &f, &i64, &s, &t, true);                    // recursively get the contents
            if (*p != ')') error("No closing bracket");
            ++p;                                                        // step over the closing bracket
        }
        // if it is a string constant, return a pointer to that.  Note: tokenise() guarantees that strings end with a quote
        else if (*p == '"') {
            p++;                                                        // step over the quote
            char *p1 = s = (char *) GetTempMemory(STRINGSIZE);          // this will last for the life of the command
            tp = strchr(p, '"');
            p1 += parse_string_constant(p, tp, p1);                     // OPTION ESCAPE replaces escape sequences
            p = tp;
            p++;
            CtoM(s);                                                    // convert to a MMBasic string
            t = T_STR;
        }
        else
            ERROR_SYNTAX;
    }
    skipspace(p);

    // Unconditional writes are safe here: f, i64 and s are freshly initialized
    // locals (0, 0, NULL) and only the active channel was written above, so the
    // inactive channels carry harmless zero/NULL rather than stale caller state.
    *fa = f;
    *ia = i64;
    *sa = s;
    *ta = t;

    // get the next operator, if there is not an operator set the operator to end of expression (E_END)
    if (tokentype(tokentbl_peek(p)) & T_OPER)
        *oo = tokentbl_read(&p);
    else
        *oo = E_END;

    return p;
}



// search through program memory looking for a line number. Stops when it has a matching or larger number
// returns a pointer to the T_NEWLINE token or a pointer to the two zero characters representing the end of the program
char *findline(int nbr, int mustfind) {
    int i;
    char *p = ProgMemory;

    while(1) {
        if(p[0] == 0 && p[1] == 0) {
            i = MAXLINENBR;
            break;
        }

        if(p[0] == T_NEWLINE) {
            p++;
            continue;
        }

        if(p[0] == T_LINENBR) {
            i = (p[1] << 8) | p[2];
            if(mustfind) {
                if(i == nbr) break;
            } else {
                if(i >= nbr) break;
            }
            p += 3;
            continue;
        }

        if(p[0] == T_LABEL) {
            p += p[1] + 2;
            continue;
        }

        p++;
    }
    if(mustfind && i != nbr)
        error("Line number");
    return p;
}


// search through program memory looking for a label.
// returns a pointer to the T_NEWLINE token or throws an error if not found
// non cached version
const char *findlabel(const char *labelptr) {
    char name[MAXVARLEN + 1];
    MmResult result = parse_name(&labelptr, name);

    int fun_idx = -1;
    if (SUCCEEDED(result)) result = funtbl_find(name, kLabel, &fun_idx);

    switch (result) {
        case kOk:
            return funtbl[fun_idx].addr;
        case kFunctionNotFound:
            error_throw_ex(result, "Label not found");
            return NULL;
        case kFunctionTypeMismatch:
            error_throw_ex(result, "Not a label");
            return NULL;
        case kNameTooLong:
            error_throw_ex(result, "Label too long");
            return NULL;
        default:
            error_throw(result);
            return NULL;
    }
}


// returns true if 'line' is a valid line in the program
int IsValidLine(int nbr) {
    char *p;
    p = findline(nbr, false);
    if(*p == T_NEWLINE) p++;
    if(*p == T_LINENBR) {
        if(((p[1] << 8) | p[2]) == nbr) return true;
    }
    return false;
}


// count the number of lines up to and including the line pointed to by the argument
// used for error reporting in programs that do not use line numbers
int CountLines(const char *target) {
    char *p;
    int cnt;

    p = ProgMemory;
    cnt = 0;

    while(1) {
        if(*p == 0xff || (p[0] == 0 && p[1] == 0))                  // end of the program
            return cnt;

        if(*p == T_NEWLINE) {
            p++;                                                    // and step over the line number
            cnt++;
            if(p >= target) return cnt;
            continue;
        }

        if(*p == T_LINENBR) {
            p += 3;                                                 // and step over the line number
            continue;
        }

        if(*p == T_LABEL) {
            p += p[0] + 2;                                          // still looking! skip over the label
            continue;
        }

        if(p++ > target) return cnt;

    }
}



/********************************************************************************************************************************************
routines for storing and manipulating variables
********************************************************************************************************************************************/


/**
 * Finds the indices in "(i, j + 1)", p at the '(', when they are only names,
 * numbers and operators: then they can be evaluated where they stand, without
 * makeargs() taking them apart into a copy first.
 *
 * @return  how many, or 0 if it is anything else, which is left to makeargs().
 */
static int simple_indices(const char *p, const char *index[MAXDIM]) {
    int count = 0;
    do {
        p++;
        if (count == MAXDIM) return 0;
        index[count++] = p;
        bool empty = true;
        for (; *p != ',' && *p != ')'; p++) {
            if (isnameend(*p)) {
                empty = false;
            } else if (*p != ' ') {
                if (*p < C_BASETOKEN || *p == 0xFF) return 0;
                const int type = tokentype((FunctionToken) *p);
                if (!(type & T_OPER) || (type & (T_FUN | T_FNA))) return 0;
            }
        }
        if (empty) return 0;
    } while (*p == ',');
    return count;
}

// find or create a variable
// the action parameter can be the following (these can be ORed together)
// - V_FIND    a straight forward find, if the variable is not found it is created and set to zero
// - V_NOFIND_ERR    throw an error if not found
// - V_NOFIND_NULL   return a null pointer if not found
// - V_DIM_VAR       dimension an array
// - V_EMPTY_OK      empty array dimension, e.g. foo() allowed
// - V_FUNCT         define the name of a function
// - V_LOCAL         create a local variable
//
// there are four types of variable:
//  - T_NOTYPE a free slot that was used but is now free for reuse
//  - T_STR string variable
//  - T_NBR holds a float
//  - T_INT integer variable
//
// A variable can have a number of characteristics
//  - T_PTR     the variable points to another variable's data
//  - T_IMPLIED the variables type does not have to be specified with a suffix
//  - T_CONST   the contents of this variable cannot be changed
//
// storage of the variable's data:
//      if it is type T_NBR or T_INT the value is held in the variable slot
//      for T_STR a block of memory of MAXSTRLEN size (or size determined by the LENGTH keyword) will be malloc'ed and the pointer stored in the variable slot.
void *findvar(const char *p, int action) {

    // The owner of a STATIC applies to its own name. The names in its
    // dimensions and LENGTH are looked up as everywhere else.
    const int16_t owner = vartbl_owner;
    vartbl_owner = 0;

    // name.member of a structure.
    if (__builtin_expect(struct_type_count, 0) && !(action & (V_DIM_VAR | V_LOCAL | V_FUNCT))) {
        const char *dot = NULL;
        const int idx = struct_find_base(p, &dot);
        if (idx >= 0) {
            if (vartbl[idx].dims[0] != 0) {
                error("Array dimensions");
                return NULL;
            }
            return struct_resolve(vartbl[idx].val.s, vartbl[idx].size, dot, action, NULL);
        }
    }

    // Get the name.
    char name[MAXVARLEN + 1] = {0};
    MmResult result = parse_name(&p, name);
    switch (result) {
        case kOk:
            break;
        case kInvalidName:
            error_throw_ex(result, "Invalid variable name");
            return NULL;
        case kNameTooLong:
            error_throw_ex(result, "Variable name too long");
            return NULL;
        default:
            error_throw(result);
            return NULL;
    }

    // Check the terminating character to determine the variable type.
    int vtype = T_NOTYPE;
    if (*p == '$') {
        if ((action & T_IMPLIED) && !(action & T_STR)) {
            error("Conflicting variable type");
            return NULL;
        }
        vtype = T_STR;
        p++;
    } else if (*p == '%') {
        if ((action & T_IMPLIED) && !(action & T_INT)) {
            error("Conflicting variable type");
            return NULL;
        }
        vtype = T_INT;
        p++;
    } else if (*p == '!') {
        if ((action & T_IMPLIED) && !(action & T_NBR)) {
            error("Conflicting variable type");
            return NULL;
        }
        vtype = T_NBR;
        p++;
    } else if ((action & V_DIM_VAR) && mmb_options.default_type == T_NOTYPE &&
               !(action & T_IMPLIED)) {
        error("Variable type not specified");
        return NULL;
    }

    // Check if this is an array.
    int dnbr = 0;  // Number of dimensions
                   // -1 : empty array used in fun/sub calls
                   //  0 : scalar.
    DIMTYPE dim[MAXDIM] = {0};
    // fixed in PicoMite 6aa8870
    // An index below OPTION BASE where a caller accepts "not found" is only an
    // error once an array of that name exists: SX(-24) may be a FUNCTION call.
    bool dim_error_deferred = false;
    const char *member = NULL;  // The '.' of array(...).member.
    if (__builtin_expect(struct_type_count, 0) && *p == '(' && !(action & (V_DIM_VAR | V_LOCAL))) {
        member = getclosebracket(p) + 1;
        if (*member != '.') member = NULL;
    }
    if (*p == '(') {
        const char *pp = p + 1;
        skipspace(pp);
        if (action & V_EMPTY_OK && *pp == ')') {                    // if this is an empty array.  eg  ()
            dnbr = -1;                                              // flag this
        } else {                                                    // else, get the dimensions
            // split the argument into individual elements
            // find the value of each dimension and store in dims[]
            char argbuf[ARGBUF_SIZE];
            char *argv[MAXDIM * 2];
            const char *index[MAXDIM];
            int count = __builtin_expect(struct_type_count, 0) ? 0 : simple_indices(p, index);
            if (count == 0) {
                // the bracket in "(," is a signal to makeargs that the list is in brackets
                int argc;
                makeargs(&p, MAXDIM * 2, argbuf, argv, &argc, DELIM_BRA_COMMA);
                if ((argc & 0x01) == 0) {
                    error_throw(kInvalidArrayDimensions);
                    return NULL;
                }
                count = argc / 2 + 1;
                if (count > MAXDIM) {
                    error_throw(kInvalidArrayDimensions);
                    return NULL;
                }
                for (int i = 0; i < count; i++) index[i] = argv[i * 2];
            }
            dnbr = count;
            for (int i = 0; i < count; i++) {
                MMFLOAT f = 0.0;
                MMINTEGER in = 0;
                char *s = NULL;
                int targ = T_NOTYPE;
                evaluate(index[i], &f, &in, &s, &targ, false);      // get the value and type of the argument
                if (targ & T_STR) {
                    dnbr = MAXDIM;                                  // force an error to be thrown later (with the correct message)
                    // fixed in PicoMite 9a9f201
                    if (action & V_DIM_VAR) in = -1;                // or below, as DIM makes any size
                }
                if (targ & T_NBR) in = FloatToInt32(f);             // a FUNCTION's type has T_IMPLIED set too
                if (in > DIMTYPE_MAX) {
                    error("Array bound exceeds maximum: %", DIMTYPE_MAX);
                    return NULL;
                }
                dim[i] = in;
                if (dim[i] < mmb_options.base) {
                    // fixed in PicoMite 6aa8870
                    if (action & V_NOFIND_NULL) {
                        dim_error_deferred = true;
                    } else {
                        error_throw(kInvalidArrayDimensions);
                        return NULL;
                    }
                }
            }
        }
    }

    // Check for an existing variable.
    int var_idx = -1;
    {
        int global_idx = -1;
        vartbl_owner = owner;
        result = vartbl_find(name, LocalIndex, &var_idx, &global_idx);
        vartbl_owner = 0;
        switch (result) {
            case kOk:
                break;
            case kVariableNotFound:
                // If we are not explicitly declaring a LOCAL variable then use a
                // GLOBAL variable if we found one.
                if (!(action & V_LOCAL)) var_idx = global_idx;
                break;
            default:
                error_throw(result);
                return NULL;
        }
    }

    if (var_idx >= 0 && var_idx < varcnt) {  // We found an existing variable.

        // Are we trying to explicitly declare the same variable (DIM or LOCAL)
        // at the same scope ?
        if ((action & V_LOCAL) || (action & V_DIM_VAR)) {
            error("$ already declared", name);
            return NULL;
        }

        VarIndex = var_idx;  // Set the global VarIndex.

        // Check that the dimensions match.
        {
            int i;
            for (i = 0; i < MAXDIM && vartbl[var_idx].dims[i] != 0; i++) ;
            if (dnbr == -1) {
                if (i == 0) {
                    error("Array dimensions");
                    return NULL;
                }
            } else {
                if (i != dnbr) {
                    error("Array dimensions");
                    return NULL;
                }
            }
        }

        if (vtype == T_NOTYPE) {
            if (!(vartbl[var_idx].type & (mmb_options.default_type | T_IMPLIED))) {
                error("$ already declared", name);
                return NULL;
            }
        } else {
            if (!(vartbl[var_idx].type & vtype)) {
                error("$ already declared", name);
                return NULL;
            }
        }

        if (__builtin_expect(member != NULL, 0) && !(vartbl[var_idx].type & T_STRUCT)) {
            error("$ is not a structure", name);
            return NULL;
        }
        if (member && dnbr == -1) {  // pts().x: that member of all elements
            return struct_resolve(vartbl[var_idx].val.s, vartbl[var_idx].size, member, action, &vartbl[var_idx]);
        }

        // if it is a non arrayed variable or an empty array it is easy, just calculate and return a pointer to the value
        if (dnbr == -1 || vartbl[var_idx].dims[0] == 0) {
            if (dnbr == -1 || vartbl[var_idx].type & (T_PTR | T_STR | T_STRUCT)) {
                return vartbl[var_idx].val.s;                        // if it is a string or pointer just return the pointer to the data
            } else if (vartbl[var_idx].type & (T_INT)) {
                return &(vartbl[var_idx].val.i);                     // must be an integer, point to its value
            } else {
                return &(vartbl[var_idx].val.f);                     // must be a straight number (float), point to its value
            }
        }

        // if we reached this point it must be a reference to an existing array
        // check that we are not using DIM and that all parameters are within the dimensions
        // fixed in PicoMite 6aa8870
        if (dim_error_deferred) {
            error_throw(kInvalidArrayDimensions);
            return NULL;
        }
        if (action & V_DIM_VAR) {
            // THW 15-Aug-2022: I do not think there is any code-path to reach
            // this that does not throw "$ already declared" first.
            error("Cannot re dimension array");
            return NULL;
        }
        for (int i = 0; i < dnbr; i++) {
            if (dim[i] > DimUpper(vartbl[var_idx].dims[i]) || dim[i] < mmb_options.base) {
                if (index_in_part(&vartbl[var_idx], dim, i)) continue;
                error("Index out of bounds");
                return NULL;
            }
        }

        // then calculate the index into the array.  Bug fix by Gerard Sexton.
        int nbr = dim[0] - mmb_options.base;
        int j = 1;
        for (int i = 1; i < dnbr; i++) {
            j *= (DimUpper(vartbl[var_idx].dims[i - 1]) + 1 - mmb_options.base);
            nbr += (dim[i] - mmb_options.base) * j;
        }
        if (vartbl[var_idx].type & T_STRUCT) {
            char *element = vartbl[var_idx].val.s + (size_t) nbr * struct_type(vartbl[var_idx].size)->size;
            return member ? struct_resolve(element, vartbl[var_idx].size, member, action, NULL) : element;
        }
        // finally return a pointer to the value
        if (vartbl[var_idx].type & T_NBR) {
            return vartbl[var_idx].val.s + (nbr * sizeof(MMFLOAT));
        } else if (vartbl[var_idx].type & T_INT) {
            return vartbl[var_idx].val.s + (nbr * sizeof(MMINTEGER));
        } else {
            return vartbl[var_idx].val.s + (nbr * (vartbl[var_idx].size + 1));
        }
    }

    // We reached this point if no existing variable has been found.
    if (action & V_NOFIND_ERR) {
        error("Cannot find $", name);
        return NULL;
    }
    if (action & V_NOFIND_NULL) return NULL;
    if (((mmb_options.explicit_type && !(in_page & IN_PAGE_EXPRESSION)) || dnbr != 0) && !(action & V_DIM_VAR)) {
        if (dnbr != 0 && is_other_hardware(name, true)) ERROR_NOT_SUPPORTED_ON_PLATFORM;
        error("$ is not declared", name);
        return NULL;
    }
    if (vtype == T_NOTYPE) {
        if (action & T_IMPLIED)
            vtype = (action & (T_NBR | T_INT | T_STR | T_STRUCT));
        else
            vtype = mmb_options.default_type;
        if (vtype == T_NOTYPE) {
            // OPTION DEFAULT NONE and no type given. The variable table marks a
            // free slot with type 0, so a variable without a type must not be made.
            error("Variable type not specified");
            return NULL;
        }
    }

    // Check the sub/fun table to make sure that there is not a sub/fun with the same name.
    // Don't do this if we are defining the local variable for a function name.
    if (!(action & V_FUNCT)) {
        int fun_idx = -1;
        MmResult result = funtbl_find(name, kFunction | kSub, &fun_idx);
        switch (result) {
            case kOk:
                error_throw_legacy("A function/subroutine has the same name: $", name);
                return NULL;
            case kFunctionTypeMismatch:
                // Found a label.
                CASE_FALLTHROUGH;
            case kFunctionNotFound:
                break;
            default:
                error_throw(result);
                return NULL;
        }
    }

    // If we are declaring a new array then no bound may be below OPTION BASE. A
    // bound equal to it is a dimension of one element, as in version 8; 0 means
    // "no such dimension" to vartbl_add(), so it is passed as DIM_ONE.
    for (int i = 0; i < dnbr; ++i) {
        if (dim[i] < mmb_options.base) {
            error_throw(kInvalidArrayDimensions);
            return NULL;
        }
        dim[i] = DimEncode(dim[i]);
    }

    // If it is an array we must be dimensioning it.
    // If it is a string array we skip over the dimension values and look for
    // the LENGTH keyword and if found set 'slen'.
    uint8_t slen = MAXSTRLEN;
    if (action & V_DIM_VAR) {
        if (vtype & T_STR) {
            int i = 0;
            if (*p == '(') {
                do {
                    if (*p == '(') {
                        i++;
                        p++;
                    } else if (*p == ')') {
                        i--;
                        p++;
                    } else {
                        const FunctionToken funtok = tokentbl_read_text(&p);  // a string's ( and ) do not count
                        if (tokentype(funtok) & T_FUN) i++;
                    }
                } while (i);
            }
            skipspace(p);
            const char *p2;
            if ((p2 = checkstring(p, "LENGTH")) != NULL) {
                slen = getint(p2, 1, MAXSTRLEN);
                if (slen == 0) return NULL;
            } else {
                if (*p == ',' || *p == 0) {
                    // Do nothing.
                } else {
                    const FunctionToken funtok = tokentbl_peek(p);
                    if (tokenfunction(funtok) != op_equal && tokenfunction(funtok) != op_invalid) {
                        error("Unexpected text: $", p);
                        return NULL;
                    }
                }
            }
        }
    }

    if (dnbr == -1) dim[0] = -1;  // "empty" array for fun/sub parameters.
    vartbl_owner = owner;
    result = vartbl_add(
            name,
            vtype | (action & (T_IMPLIED | T_CONST)),
            (action & V_LOCAL) ? LocalIndex : 0,
            dnbr == 0 ? NULL : dim,
            (vtype & T_STR) ? slen : (vtype & T_STRUCT) ? STRUCT_TYPE_OF(action) : 0,
            &var_idx);
    vartbl_owner = 0;
    VarIndex = var_idx;
    switch (result) {
        case kOk:
            if (vartbl[var_idx].dims[0] != 0) {
                return vartbl[var_idx].val.s;
            } else if (vartbl[var_idx].type & T_INT) {
                return &(vartbl[var_idx].val.i);
            } else if (vartbl[var_idx].type & T_NBR) {
                return &(vartbl[var_idx].val.f);
            } else {
                return vartbl[var_idx].val.s;
            }
        default:
            error_throw(result);
            return NULL;
    }
}



/********************************************************************************************************************************************
 utility routines
 these routines form a library of functions that any command or function can use when dealing with its arguments
 by centralising these routines it is hoped that bugs can be more easily found and corrected (unlike bwBasic !)
*********************************************************************************************************************************************/

static inline bool is_delim(const DelimType *delim, uint16_t c) {
    for (; *delim; ++delim) {
        if (c == *delim) return true;
    }
    return false;
}

// take a line of basic code and split it into arguments
// this function should always be called via the macro getargs
//
// a new argument is created by any of the chars in the string delim (not in brackets or quotes)
// with this function commands have much less work to do to evaluate the arguments
//
// The arguments are:
//   pointer to a pointer which points to the string to be broken into arguments.
//   the maximum number of arguments that are expected.  an error will be thrown if more than this are found.
//   buffer where the returned strings are to be stored
//   pointer to an array of strings that will contain (after the function has returned) the values of each argument
//   pointer to an integer that will contain (after the function has returned) the number of arguments found
//   pointer to a string that contains the characters to be used in spliting up the line.  If the first char of that
//   string is an opening bracket '(' this function will expect the arg list to be enclosed in brackets.
void makeargs(const char **p, int maxargs, char *argbuf, char *argv[], int *argc,
              const DelimType *delim) {
    char * const limit = argbuf + ARGBUF_SIZE - 4;
    const char *tp = *p;
    char *op = argbuf;
    *argc = 0;
    bool inarg = false;
    bool expect_cmd = false;
    bool expect_bracket = false;

    // skip leading spaces
    while(*tp == ' ') tp++;

    // check if we are processing a list enclosed in brackets and if so
    //  - skip the opening bracket
    //  - flag that a closing bracket should be found
    if (delim[0] == '(') {
        if (*tp != '(') ON_FAILURE_ERROR(kSyntax);
        expect_bracket = true;
        delim++;
        tp++;
    }

    // the main processing loop
    while (*tp && op < limit) {

        if(expect_bracket == true && *tp == ')') break;

        // comment char causes the rest of the line to be skipped
        if(*tp == '\'') {
            break;
        }

        // the special characters that cause the line to be split up are in the string delim
        // any other chars form part of the one argument
        FunctionToken funtok = tokentbl_peek(tp);
        if (is_delim(delim, funtok) && !expect_cmd) {
            funtok = tokentbl_read(&tp);
            if (funtok == tokenTHEN || funtok == tokenELSE) expect_cmd = true;
            if(inarg) {                                             // if we have been processing an argument
                while(op > argbuf && *(op - 1) == ' ') op--;        // trim trailing spaces
                *op++ = 0;                                          // terminate it
            } else if(*argc) {                                      // otherwise we have two delimiters in a row (except for the first argument)
                if (*argc >= maxargs) ON_FAILURE_ERROR(kSyntax);
                argv[(*argc)++] = op;                               // create a null argument to go between the two delimiters
                *op++ = 0;                                          // and terminate it
            }

            inarg = false;
            if (*argc >= maxargs) ON_FAILURE_ERROR(kSyntax);
            argv[(*argc)++] = op;                                   // save the pointer for this delimiter
            tokentbl_write(&op, funtok);
            *op++ = 0;                                              // terminate it
            continue;
        }

        // check if we have a THEN or ELSE token and if so flag that a command should be next
        if (funtok == tokenTHEN || funtok == tokenELSE) expect_cmd = true;

        // remove all spaces (outside of quoted text and bracketed text)
        if(!inarg && *tp == ' ') {
            tp++;
            continue;
        }

        // not a special char so we must start a new argument
        if(!inarg) {
            if (*argc >= maxargs) ON_FAILURE_ERROR(kSyntax);
            argv[(*argc)++] = op;                                   // save the pointer for this arg
            if (__builtin_expect(compile_live, 0)) compile_argument(op, tp);
            inarg = true;
        }

        // if an opening bracket '(' copy everything until we hit the matching closing bracket
        // this includes special characters such as , and ; and keeps track of any nested brackets
        if (*tp == '(' || ((tokentype(funtok) & T_FUN) && !expect_cmd)) {
            int x;
            x = (getclosebracket(tp) - tp) + 1;
            if (op + x >= limit) {
                op = limit;
                break;
            }
            memcpy(op, tp, x);
            op += x; tp += x;
            continue;
        }

        // if quote mark (") copy everything until the closing quote
        // this includes special characters such as , and ;
        // the tokenise() function will have ensured that the closing quote is always there
        if(*tp == '"') {
            do {
                *op++ = *tp++;
                if(*tp == 0) ON_FAILURE_ERROR(kSyntax);
            } while(*tp != '"' && op < limit);
            *op++ = *tp++;
            continue;
        }

        if (expect_cmd) {
            // Two bytes for a command, but a SUB can be one letter, and the element end behind it.
            const bool token = tp[0] >= C_BASETOKEN;
            *op++ = *tp++;
            if (token) *op++ = *tp++;
            expect_cmd = false;
        } else {
            funtok = tokentbl_read(&tp);
            tokentbl_write(&op, funtok);
            // the rest of a name or number: none of these is ever a delimiter
            while (isnamechar(*tp) && op < limit) *op++ = *tp++;
        }
    }

    if (op >= limit) {
        *argc = 0;
        ON_FAILURE_ERROR(kArgumentBufferOverflow);
    }

    if (expect_bracket && *tp != ')') ON_FAILURE_ERROR(kSyntax);
    while(op - 1 > argbuf && *(op-1) == ' ') --op;                  // trim any trailing spaces on the last argument
    *op = 0;                                                        // terminate the last argument
    // fixed in PicoMite d33a1f9
    // After a trailing delimiter, or with no arguments, the next one reads as empty.
    if (*argc < maxargs) argv[*argc] = op;
}



/**********************************************************************************************
 Routines to convert floats and integers to formatted strings
 These replace the sprintf() libraries with much less flash usage
**********************************************************************************************/

#define IntToStrBufSize 65

// convert a integer to a string.
// sstr is a buffer where the chars are to be written to
// sum is the number to be converted
// base is the numbers base radix (10 = decimal, 16 = hex, etc)
// if base 10 the number will be signed otherwise it will be unsigned
void IntToStr(char *strr, MMINTEGER nbr, unsigned int base) {
    int i, negative;
    unsigned char digit;
    UNSIGNED_MMINTEGER sum;

    unsigned char str[IntToStrBufSize];

    if(nbr < 0 && base == 10) {                                     // we can have negative numbers in base 10 only
        nbr = (long long) -(unsigned long long) nbr;
        negative = true;
    } else
        negative = false;

    // this generates the digits in reverse order
    sum = (UNSIGNED_MMINTEGER) nbr;
    i = 0;
    do {
        digit = sum % base;
        if (digit < 0xA)
            str[i++] = '0' + digit;
        else
            str[i++] = 'A' + digit - 0xA;
        sum /= base;
    } while (sum && i < IntToStrBufSize);

    if(negative) *strr++ = '-';

    // we now need to reverse the digits into their correct order
    for(i--; i >= 0; i--) *strr++ = str[i];
    *strr = 0;
}


// convert an integer to a string padded with a leading character
// p is a pointer to the destination
// nbr is the number to convert (can be signed in which case the number is preceeded by '-')
// padch is the leading padding char (usually a space)
// maxch is the desired width of the resultant string (incl padding chars)
// radix is the base of the number.  Base 10 is signed, all others are unsigned
// Special case (used by FloatToStr() only):
//     if padch is negative and nbr is zero prefix the number with the - sign
void IntToStrPad(char *p, MMINTEGER nbr, signed char padch, int maxch, int radix) {
    char sign = 0;
    if ((nbr < 0 && radix == 10) || padch < 0) {  // if the number is negative or we are forced to use a - symbol
        sign = '-';                                                 // set the sign
        if (nbr != LLONG_MIN) nbr *= -1;                            // convert to a positive nbr, which -2^63 has none of
        padch = abs(padch);
    }
    else {
        if (nbr >= 0 && maxch < 0 && radix == 10)                   // should we display the + sign?
            sign = '+';
    }

    char buf[IntToStrBufSize];
    // fixed in CMM2 8.00.00RC7: with zeros in front -2^63 had its sign behind them
    if (nbr == LLONG_MIN && radix == 10) strcpy(buf, "9223372036854775808");
    else IntToStr(buf, nbr, radix);
    int j = abs(maxch) - strlen(buf);                               // calc padding required
    if (j <= 0) j = 0;
    else memset(p, padch, abs(maxch));                              // fill the buffer with the padding char
    if (sign != 0) {                                                // if we need a sign
        if (j == 0) j = 1;                                          // make space if necessary
        if (padch == '0')
            p[0] = sign;                                            // for 0 padding the sign is before the padding
        else
            p[j - 1] = sign;                                        // for anything else the padding is before the sign
    }
    strcpy(&p[j], buf);
}


// convert a float to a string including scientific notation if necessary
// p is the buffer to store the string
// f is the number
// m is the nbr of chars before the decimal point (if negative print the + sign)
// n is the nbr chars after the point
//     if n == STR_AUTO_PRECISION we should automatically determine the precision
//     if n is negative always use exponential format
// ch is the leading pad char
void FloatToStr(char *p, MMFLOAT f, int m, int n, unsigned char ch) {
    int exp, trim = false, digit;
    MMFLOAT rounding;
    char *pp;

    // fixed in PicoMite a40112b
    if(isinf(f) || isnan(f)) {
        strcpy(p, isnan(f) ? "NAN" : (f > 0 ? "INF" : "-INF"));
        return;
    }
    ch &= 0x7f;                                                     // make sure that ch is an ASCII char
    if(f == 0)
        exp = 0;
    else
        exp = floor(log10(fabs(f)));                                // get the exponent part
    if(((fabs(f) < 0.0001 || fabs(f) >= 1000000) && f != 0 && n == STR_AUTO_PRECISION) || n < 0
            || f >= 9223372036854775808.0 || f < -9223372036854775808.0) {  // fixed in CMM2 8.00.00RC7 ee1341a: 2^63 does not fit an integer, -2^63 does
        // we must use scientific notation
        if(exp < -300) { f *= 1e300; f /= pow(10, exp + 300); }     // pow(10, -324) is 0
        else f /= pow(10, exp);                                     // scale the number to 1.2345
        if(n < 0) n = -n;                                           // negative indicates always use exponantial format
        // fixed in PicoMite c4af551
        // 10, or 10 once it is rounded to the digits shown: 9.99999999999E20 was 10e+20.
        if(fabs(f) + 0.5 / pow(10, n == STR_AUTO_PRECISION ? STR_SIG_DIGITS : n) >= 10) { f /= 10; exp++; }
        FloatToStr(p, f, m, n, ch);                                 // recursively call ourself to convert that to a string
        p = p + strlen(p);
        *p++ = 'e';                                                 // add the exponent
        if(exp >= 0) {
            *p++ = '+';
            IntToStrPad(p, exp, '0', 2, 10);                        // add a positive exponent
        } else {
            *p++ = '-';
            IntToStrPad(p, exp * -1, '0', 2, 10);                   // add a negative exponent
        }
    } else {
        // we can treat it as a normal number

        // first figure out how many decimal places we want.
        // n == STR_AUTO_PRECISION means that we should automatically determine the precision
        if(n == STR_AUTO_PRECISION) {
            trim = true;
            n = STR_SIG_DIGITS - exp;
            if(n < 0) n = 0;
        }

        // calculate rounding to hide the vagaries of floating point
        if(n > 0)
            rounding = 0.5/pow(10, n);
        else
            rounding = 0.5;
        if(f > 0) f += rounding;                                    // add rounding for positive numbers
        if(f < 0) f -= rounding;                                    // add rounding for negative numbers

        // convert the digits before the decimal point
        if(f > -1 && f < 0)
            IntToStrPad(p, 0, -ch, m, 10);                          // convert -0 incl padding if necessary
        else
            IntToStrPad(p, f, ch, m, 10);                           // convert the integer incl padding if necessary
        p += strlen(p);                                             // point to the end of the integer
        pp = p;

        // convert the digits after the decimal point
        if(f < 0) f = -f;                                           // make the number positive
        if(n > 0) {                                                 // if we need to have a decimal point and following digits
            *pp++ = '.';                                            // add the decimal point
            f -= floor(f);                                          // get just the fractional part
            while(n--) {
                f *= 10;
                digit = floor(f);                                   // get the next digit for the string
                f -= digit;
                *pp++ = digit + '0';
            }

            // if we do not have a fixed number of decimal places step backwards removing trailing zeros and the decimal point if necessary
            while(trim && pp > p) {
                pp--;
                if(*pp == '.') break;
                if(*pp != '0') { pp++; break; }
            }
        }
        *pp = 0;
    }
}



/**********************************************************************************************
Various routines to clear memory or the interpreter's state
**********************************************************************************************/


// clear (or delete) variables
// if level is not zero it will only delete local variables at that level or greater
// if level is zero to will delete all variables and reset global settings
void ClearVars(int level) {

    vartbl_delete_all(level);

    // Step through the for...next table and remove any loops at the level or greater
    for (int i = 0; i < forindex; i++) {
        if(forstack[i].level >= level) {
            forindex = i;
            break;
        }
    }

    // Step through the do...loop table and remove any loops at the level or greater
    for (int i = 0; i < doindex; i++) {
        if(dostack[i].level >= level) {
            doindex = i;
            break;
        }
    }

    if (level != 0) return;

    // fixed in PicoMite 42071fa
    // Without its variables a program that has stopped cannot go on.
    ContinuePoint = NULL;

    assert(varcnt == 0);
    assert(vartbl_free_idx == 0);

    forindex = 0;
    doindex = 0;
    LocalIndex = 0;                                                 // signal that all space is to be cleared
    ClearTempMemory();                                              // clear temp string space

    mmb_options.base = 0;
    DimUsed = false;
}

extern void cmd_read_clear_cache(void);

// clear all stack pointers (eg, FOR/NEXT stack, DO/LOOP stack, GOSUB stack, etc)
// this is done at the command prompt or at any break
void ClearStack(void) {
    NextData = 0;
    NextDataLine = ProgMemory;
    forindex = 0;
    doindex = 0;
    gosubindex = 0;
    LocalIndex = 0;
    calls_are_over(false);
    TempMemoryIsChanged = true;                                     // signal that temporary memory should be checked
    cmd_read_clear_cache();
    interrupt_clear();
}


// clear the runtime (eg, variables, external I/O, etc) includes ClearStack() and ClearVars()
// this is done before running a program
MmResult ClearRuntime(void) {
    // LOG_FN_ENTRY();

    // Facilitate unit-tests that have not initialised the state.
    if (mmb_state.default_simulate == kSimulateUnspecified) {
        mmb_state.default_simulate = SIMULATE_HOST;
    }

    thread_end_all();
    sql_close();
    web_clear();
    ON_FAILURE_RETURN(gamepad_term());
    ON_FAILURE_RETURN(audio_term());
    audio_speech_close();  // the voice chosen too
    ON_FAILURE_RETURN(gpio_term());
    ClearStack();
    mmb_options.explicit_type = false;
    runtime_count++;
    struct_write_back_count = 0;                                    // a RUN in a FUNCTION: its statement is over
    in_page = 0;                                                    // a RUN in a FUNCTION of a page
    page_expression = NULL;
    streamio_print_fnbr = 0;                                        // or of a PRINT @(x, y, 2)
    (void) display_print_mode(0);
    mmb_options.default_type = T_NBR;
    mmb_options.codepage = NULL;
    mmb_options.simulate = mmb_state.default_simulate;
#if defined(__ANDROID__)
    mmb_options.simulate = kSimulatePicocalc;
#endif
    ON_FAILURE_RETURN(features_init(&mmb_features, mmb_options.simulate));
    // LOG_DEBUG("mmb_options.console=%d", mmb_options.console);
    graphics_cmm2_set_features();
#if defined(__ANDROID__)
    (void) graphics_set_mode(1, 32, RGB_BLACK);
#endif
    ON_FAILURE_RETURN(graphics_reset());
    ON_FAILURE_RETURN(streamio_close_all());
    mmb_error_state_ptr = &mmb_normal_error_state;
    ON_FAILURE_RETURN(error_init(mmb_error_state_ptr));
    ON_FAILURE_RETURN(memory_clear_heap());
    ClearVars(0);
    CurrentLinePtr = NULL;
    ContinuePoint = NULL;
    ContinueLocalIndex = 0;
    ON_FAILURE_RETURN(funtbl_clear());
    TraceOn = false;
    if (mmb_profiling) profile_reset();
    mmb_flags = 0;
    mmb_option_escape = false;
    graphics_y_up = false;
    graphics_legacy = false;
    graphics_legacy_x = graphics_legacy_y = 0;
    mmb_option_milliseconds = false;
    mmb_option_logging = false;
    mmb_option_error_continue = false;
    mmb_option_crlf = 0;
    mmb_option_crlf_lf = false;
    mmb_turtle_started = false;
    frame_reset();
    gui_reset();
    screen_keyboard_run_start();
    draw3d_reset();
    ray_reset();
    nn_reset();
    tilemap_reset();

    // LOG_DEBUG("mmb_options.console=%d", mmb_options.console);
    RETURN_RESULT(kOk);
}


// The device RUN reads a program for, while it loads it (loading clears the
// runtime, and with it the device); kSimulateUnspecified otherwise.
OptionsSimulate keyword_device = kSimulateUnspecified;

/**
 * Whether a table entry is a keyword under the current -s device: devices 0
 * is every device, else T_DEV_PICOMITE or T_DEV_CMM2 (commandtbl.h).
 */
bool keyword_on_device(unsigned char devices) {
    if (!devices) return true;
    switch (keyword_device != kSimulateUnspecified ? keyword_device : mmb_options.simulate) {
        case kSimulateCmm2:
            return devices & T_DEV_CMM2;
        case kSimulateGamemite:
        case kSimulatePicocalc:
        case kSimulatePicomiteHdmi:
        case kSimulatePicomiteVga:
        case kSimulatePicomiteVgaUsb:
            return devices & T_DEV_PICOMITE;
        default:
            return false;
    }
}

/**
 * Is this the name of hardware that only another board than the current -s device has? It is no
 * keyword then, so that a program can use it, and asked for only when nothing else has the name.
 */
static bool is_other_hardware(const char *name, bool function) {
    size_t len = 0;
    while (isnamechar(name[len])) len++;
    if (function) {
        for (int i = 0; *tokentbl[i].name; i++) {
            if (tokentbl[i].devices && tokentbl[i].fptr == fun_unsupported
                    && strncasecmp(tokentbl[i].name, name, len) == 0
                    && strcmp(tokentbl[i].name + len, "(") == 0) return true;
        }
    } else {
        for (int i = 0; *commandtbl[i].name; i++) {
            if (commandtbl[i].devices && commandtbl[i].fptr == cmd_unsupported
                    && strncasecmp(commandtbl[i].name, name, len) == 0
                    && !commandtbl[i].name[len]) return true;
        }
    }
    return false;
}

void error_unknown_command(const char *p) {
    if (is_other_hardware(p, false)) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    error("Unknown command");
}

/**
 * Whether mode can be OPTION DEFAULT MODE on the current device: the CMM2
 * V8's list of start modes, and the PicoMite's modes.
 */
bool default_mode_valid(unsigned mode) {
    switch (mmb_features.has_cmd_page ? kGraphicsTypeCmm2 : mmb_features.graphics_type) {
        case kGraphicsTypeCmm2:
            return mode == 1 || (mode >= 8 && mode <= 19 && mode != 13 && mode != 17);
        case kGraphicsTypePicomiteHdmi:
            return mode >= MIN_PICOMITE_HDMI_MODE && mode <= MAX_PICOMITE_HDMI_MODE && graphics_hdmi_has_mode(mode);
        case kGraphicsTypePicomiteVga:
            return mode >= MIN_PICOMITE_VGA_MODE && mode <= MAX_PICOMITE_VGA_MODE;
        default:
            return false;
    }
}

// The mode a program starts in: OPTION DEFAULT MODE on the device it was set
// for, else mode 1; and its depth, 8 or 16 bits, which only the CMM2 has.
static unsigned start_mode(unsigned *bits) {
    const unsigned mode = (unsigned) mmb_options.default_mode;
    const bool valid = mmb_features.has_cmd_mode && mode && mmb_options.default_mode_device == mmb_options.simulate
            && default_mode_valid(mode);
    *bits = valid && mmb_features.has_cmd_page ? (unsigned) mmb_options.default_depth : 8;
    return valid ? mode : 1;
}

MmResult SwitchPlatform(OptionsSimulate platform) {
    mmb_options.simulate =
        (platform == kSimulateUnspecified) ? mmb_state.default_simulate : platform;

    // Take a copy of the old platform feature set and update to the new platform.
    // The copy allows us to determine what graphics re-initialisation needs performing.
    Features old_features;
    memcpy(&old_features, &mmb_features, sizeof(Features));
    ON_FAILURE_RETURN(features_init(&mmb_features, mmb_options.simulate));
    if (mmb_features.graphics_type != kGraphicsTypePicomiteHdmi) graphics_hdmi_forget_resolution();

    // Initialise support for "flash memory".
    ON_FAILURE_RETURN(mmb_features.has_cmd_flash ? flash_init() : flash_term());

    // Initialise graphics.
    if (mmb_features.graphics_type != kGraphicsTypeMmb4l) {
        ON_FAILURE_RETURN(graphics_init());  // NOP if already initialised.
        unsigned bits;
        const unsigned mode = start_mode(&bits);
        if (graphics_mode != mode || (mmb_features.has_cmd_page && graphics_cmm2_get_bits() != bits) || graphics_mode_number() != mode || strcmp(mmb_features.device, old_features.device) != 0 ||
            strcmp(mmb_features.platform, old_features.platform) != 0) {
            ON_FAILURE_RETURN(graphics_set_mode_cmm2_bits(mode, bits, RGB_BLACK));
        }
    }

    return kOk;
}


#if defined(__mmb4l__)
int32_t FloatToInt32(MMFLOAT x) {
    if (isnan(x) || x < (MMFLOAT) INT32_MIN - 0.5 || x > (MMFLOAT) INT32_MAX + 0.5)
        error("Number too large");
    return x >= 0 ? (int32_t)(x + 0.5) : (int32_t)(x - 0.5);
}

int64_t FloatToInt64(MMFLOAT x) {
    // fixed in PicoMite a40112b
    if (isnan(x) || x < -9223372036854775808.0 || x >= 9223372036854775808.0)
        error("Number too large");
    // fixed in PicoMite ee680d4
    // Rounded half away from zero at any size; round() is exact for every
    // double, and from 2^52 on every double is a whole number already.
    return (int64_t) round(x);
}

#else
// round a float to an integer
int FloatToInt32(MMFLOAT x) {
    if(x < LONG_MIN - 0.5 || x > LONG_MAX + 0.5)
        error("Number too large");
    return (x >= 0 ? (int)(x + 0.5) : (int)(x - 0.5)) ;
}



MMINTEGER FloatToInt64(MMFLOAT x) {
    if(x < (-(0x7fffffffffffffffLL) -1) - 0.5 || x > 0x7fffffffffffffffLL + 0.5)
        error("Number too large");
   if ((x < -FLOAT_ROUNDING_LIMIT) || (x > FLOAT_ROUNDING_LIMIT))
       return (MMINTEGER)(x);
   else
       return (x >= 0 ? (MMINTEGER)(x + 0.5) : (MMINTEGER)(x - 0.5)) ;
}
#endif



// make a string uppercase
void makeupper(char *p) {
    while(*p) {
        *p = toupper(*p);
        p++;
    }
}



// skip to the end of a variable
const char *skipvar(const char *p, int noerror) {
    const char *pp;
    const char *tp;
    int i;
    int inquote = false;

    tp = p;
    // check the first char for a legal variable name
    skipspace(p);
    if(!isnamestart(*p)) return tp;

    do {
        p++;
    } while(isnamechar(*p));

    // The names in name.member.member count each on their own.
    if(p - tp > MAXVARLEN && !memchr(tp, '.', p - tp)) {
        if(noerror) return p;
        error("Variable name too long");
        return NULL;
    }

    // check the terminating char.
    if(*p == '$' || *p == '%' || *p == '!') p++;

    // THW: 22-Jan-2025: moved above the check for the terminating char.
    // if(p - tp > MAXVARLEN) {
    //     if(noerror) return p;
    //     error("A Variable name too long");
    // }

    pp = p; skipspace(pp); if(*pp == '(') p = pp;
again:
    if(*p == '(') {
        // this is an array - THW: actually might be a function.

        p++;

        // THW: 22-Jan-2025: removed, I don't think it makes sense, and
        //                   why is it including the opening bracket in
        //                   the variable name length?
        // if(p - tp > MAXVARLEN) {
        //     if(noerror) return p;
        //     error("Variable name too long");
        // }

        // step over the parameters keeping track of nested brackets
        i = 1;
        while(i) {
            switch (*p) {
                case '\0':
                    if (noerror) return p;
                    error("Expected closing bracket");
                    return NULL;

                case '\"':
                    inquote = !inquote;
                    break;

                case ')':
                    if (!inquote) i--;
                    break;

                case '(':
                    if (!inquote) i++;
                    break;

                default: {
                    if (!inquote) {
                        const FunctionToken funtok = tokentbl_read(&p);
                        p--;
                        if (tokentype(funtok) & T_FUN) i++;
                    }
                    break;
                }
            }

            if (i > 0) p++;
        }
        p++;  // step over the closing bracket

        // a member of an element of an array of structures
        if(*p == '.' && isnamestart(p[1])) {
            do p++; while(isnamechar(*p));
            if(*p == '$' || *p == '%' || *p == '!') p++;
            goto again;
        }
    }
    return p;
}



// skip to the end of an expression (terminates on null, comma, comment or unpaired ')'
const char *skipexpression(const char *p) {
    int i, inquote;

    for(i = inquote = 0; *p; p++) {
        if(*p == '\"') inquote = !inquote;
        if(!inquote) {
            if(*p == ')') i--;
            if(*p == '(' || (tokentype(tokentbl_peek(p)) & T_FUN)) i++;
        }
        if(i < 0 || (i == 0 && (*p == ',' || *p == '\''))) break;
    }
    return p;
}


// find the next command in the program
// this contains the logic for stepping over a line number and label (if present)
// p is the current place in the program to start the search from
// CLine is a pointer to a char pointer which in turn points to the start of the current line for error reporting (if NULL it will be ignored)
// EOFMsg is the error message to use if the end of the program is reached
// returns a pointer to the next command
const char *GetNextCommand(const char *p, const char **CLine, const char *EOFMsg) {
    do {
        if(*p != T_NEWLINE) {                                       // if we are not already at the start of a line
            while(*p) p++;                                          // look for the zero marking the start of an element
            p++;                                                    // step over the zero
        }
        if(*p == 0) {
            if(EOFMsg == NULL) return p;
            error(EOFMsg);
        }
        if(*p == T_NEWLINE) {
            if(CLine) *CLine = p;                                   // and a pointer to the line also for error reporting
            p++;
        }
        if(*p == T_LINENBR) p += 3;

        skipspace(p);
        if(p[0] == T_LABEL) {                                       // got a label
            p += p[1] + 2;                                          // skip over the label
            skipspace(p);                                           // and any following spaces
        }
    } while(*p < C_BASETOKEN);
    return p;
}


// fixed in PicoMite 953a4f4
// The command right after the next THEN or ELSE of a single-line IF,
// searching its element from p (the IF's command token, or a command this
// returned), or NULL when there is none before the element's end or a
// comment. The tokeniser does not end an element at THEN or ELSE, so
// GetNextCommand() never stops at a command there: the searches for a
// FOR's NEXT and a DO's LOOP ask this for the FOR or DO in
// IF c THEN FOR ...: ...: NEXT, whose NEXT (or LOOP) they do see.
const char *IfInlineCommand(const char *p) {
    if (p[0] >= C_BASETOKEN && p[1] >= C_BASETOKEN) p += sizeof(CommandToken);  // its bytes can look like THEN
    while (*p && *p != '\'') {
        const FunctionToken tok = tokentbl_read_text(&p);
        if (tok == tokenTHEN || tok == tokenELSE) {
            skipspace(p);
            if (p[0] >= C_BASETOKEN && p[1] >= C_BASETOKEN) return p;  // a command, not THEN 100
        }
    }
    return NULL;
}


// scans text looking for the matching closing bracket
// it will handle nested strings, brackets and functions
// it expects to be called pointing at the opening bracket or a function token
const char *getclosebracket(const char *p) {
    assert((*p == '(') || (tokentype(tokentbl_peek(p)) & T_FUN));
    int i = 0;
    int inquote = false;

    do {
        if(*p == 0) error("Expected closing bracket");
        if(*p == '\"') inquote = !inquote;
        if(!inquote) {
            switch (*p) {
                case ')':
                    i--;
                    break;
                case '(':
                    i++;
                    break;
                default: {
                    const FunctionToken funtok = tokentbl_read(&p);
                    if (tokentype(funtok) & T_FUN) i++;
                    p--;
                    break;
                }
            }
        }
        p++;
    } while(i);
    return p - 1;
}


// fixed in PicoMite ad5caaf
// For an assignment written NAME(args) = value whose command token carries
// the '(' (MID$(, LMID(, BYTE(, BIT(, FLAG(): p is just after that '('. Steps
// over the arguments to the ')' that closes them (a string is stepped over,
// a function token opens a bracket, as in getclosebracket()) and returns the
// value's text after the '=' that must follow it. The first '=' in the
// statement is no use: a comparison inside the brackets is the same token.
const char *GetAssignedValue(const char *p) {
    int depth = 1;
    while (depth) {
        if (*p == 0) ERROR_SYNTAX;
        const FunctionToken funtok = tokentbl_read_text(&p);
        if (funtok == ')') {
            depth--;
        } else if (funtok == '(' || (tokentype(funtok) & T_FUN)) {
            depth++;
        }
    }
    skipspace(p);
    if (tokentbl_read(&p) != tokenEQUAL) ERROR_SYNTAX;
    skipspace(p);
    if (!*p) ERROR_SYNTAX;
    return p;
}


// Out of checkend(), which every other statement calls.
__attribute__((noinline)) static void error_unexpected_text(const char *p) {
    char text[STRINGSIZE];
    (void) cstring_cpy(text, p, sizeof(text));
    char *note = strstr(text, "'|");                                // the loader's note of file and line
    if (note) *note = '\0';
    error("Unexpected text: $", text);
}

// check that there is no excess text following an element
// will skip spaces and abort if a zero char is not found
void checkend(const char *p) {
    skipspace(p);
    if(*p == '\'') return;
    if(*p) error_unexpected_text(p);
}


// count the length of a program line excluding the terminating zero byte
// the pointer p must be pointing to the T_NEWLINE token at the start of the line
int GetLineLength(char *p) {
    char *start;
    start = p;
    p++;                                                            // step over the newline token
    if(*p == T_LINENBR) p += 3;                                     // step over a line number
    while(!(p[0] == 0 && (p[1] == 0 || p[1] == T_NEWLINE))) p++;
    return (p - start);
}



/********************************************************************************************************************************************
 string routines
 these routines form a library of functions for manipulating MMBasic strings.  These strings differ from ordinary C strings in that the length
 of the string is stored in the first byte and the string is NOT terminated with a zero valued byte.  This type of string can store the full
 range of binary values (0x00 to 0xff) in each character.
*********************************************************************************************************************************************/

// convert a MMBasic string to a C style string
// if the MMstr contains a null byte that byte is skipped and not copied
char *MtoC(char *p) {
    int i;
    char *p1, *p2;
    i = *p;
    p1 = p + 1; p2 = p;
    while(i) {
        if(p1) *p2++ = *p1;
        p1++;
        i--;
    }
    *p2 = 0;
    return p;
}


// convert a c style string to a MMBasic string
char *CtoM(char *p) {
    int len, i;
    char *p1, *p2;
    len = i = strlen(p);
    if(len > MAXSTRLEN) error("String too long");
    p1 = p + len; p2 = p + len - 1;
    while(i--) *p1-- = *p2--;
    *p = len;
    return p;
}


// copy a MMBasic string to a new location
MmResult Mstrcpy(char *dest, const char *src) {
    if (!src) return kInvalidString;
    int i;
    i = *src + 1;
    while(i--) *dest++ = *src++;
    return kOk;
}



// concatenate two MMBasic strings
void Mstrcat(char *dest, const char *src) {
    int i;
    i = *src;
    *dest += i;
    dest += *dest + 1 - i; src++;
    while(i--) *dest++ = *src++;
}



// compare two MMBasic style strings
// returns 1 if s1 > s2  or  0 if s1 = s2  or  -1 if s1 < s2
int Mstrcmp(const char *s1, const char *s2) {
    register int i;
    register const char *p1, *p2;

    // get the smaller length
    i = *s1 < *s2 ? *s1 : *s2;

    // skip the length byte and point to the char array
    p1 = s1 + 1; p2 = s2 + 1;

    // compare each char
    while(i--) {
        if(*p1 > *p2) return 1;
        if(*p1 < *p2) return -1;
        p1++; p2++;
    }
    // up to this point the strings matched - make the decision based on which one is shorter
    if(*s1 > *s2) return 1;
    if(*s1 < *s2) return -1;
    return 0;
}


// utility routine used by DoDim() and other places in the interpreter
// checks if the type has been explicitly specified as in DIM FLOAT A, B, ... etc
const char *CheckIfTypeSpecified(const char *p, int *type, int AllowDefaultType) {
    const char *tp;

    if((tp = checkstring(p, "INTEGER")) != NULL)
        *type = T_INT | T_IMPLIED;
    else if((tp = checkstring(p, "STRING")) != NULL)
        *type = T_STR | T_IMPLIED;
    else if((tp = checkstring(p, "FLOAT")) != NULL)
        *type = T_NBR | T_IMPLIED;
    else {
        if(!AllowDefaultType) error("Variable type");
        tp = p;
        *type = mmb_options.default_type;  // if the type is not specified use the default
    }
    return tp;
}


/**
 * Gets the address for a MMBasic interrupt.
 *
 * This will handle a line number, a label or a subroutine,
 * all areas of MMBasic that can generate an interrupt use this function.
 */
const char *GetIntAddress(const char *p) {
    if (isnamestart(*p)) {          // if it starts with a valid name char
        char name[MAXVARLEN + 1];
        MmResult result = parse_name(&p, name);

        int fun_idx = -1;
        if (SUCCEEDED(result)) result = funtbl_find(name, kLabel | kSub, &fun_idx);
        switch (result) {
            case kOk:
                thread_interrupt_own(funtbl[fun_idx].addr);
                return funtbl[fun_idx].addr;
            case kNameTooLong:
                error_throw_ex(result, "Label/subroutine name too long");
                return NULL;
            case kFunctionNotFound:
                error_throw_ex(result, "Label/subroutine not found");
                return NULL;
            case kFunctionTypeMismatch:
                error_throw_ex(result, "Not a label/subroutine");
                return NULL;
            default:
                error_throw(result);
                return NULL;
        }
    }

    return findline(getinteger(p), true);  // otherwise try for a line number
}


const char *GetIntAddressOrNull(const char *p) {
    if (*p == '0' && !isdigit(*(p + 1))) {
        return NULL;
    } else {
        return GetIntAddress(p);
    }
}


#if defined(DEBUGMODE)

// debug,  dump the variable table
void DumpVarTbl(void) {
    int i;
    dp("idx  name        type level");
    for(i = 0; i < varcnt; i++) {
        char c;
        c = vartbl[i].name[10]; vartbl[i].name[10] = 0;
        dp("%2d: %-10s  %4X  %2d", i, vartbl[i].name, vartbl[i].type, vartbl[i].level);
        vartbl[i].name[10] = c;
    }
}
#endif

// fixed in PicoMite 4848185
// Whether p starts with the name of a user FUNCTION.
static bool getargaddress_is_function(const char *p) {
    char name[MAXVARLEN + 1];
    int fun_idx = -1;
    return SUCCEEDED(parse_name(&p, name)) && funtbl_find(name, kFunction, &fun_idx) == kOk;
}

void getargaddress(char *p, MMINTEGER **ip, MMFLOAT **fp, int *n) {
    unsigned char *ptr = NULL;
    *fp = NULL;
    *ip = NULL;
    const char *pp = p;  // it was copied into 256 bytes, and an argument can be longer
    // A user FUNCTION's call is an expression, like a literal: findvar()
    // would evaluate its arguments as indices (fixed in PicoMite 4848185).
    if (!isnamestart(pp[0]) || getargaddress_is_function(pp)) {  // found a literal
        *n = 1;
        return;
    }
    // An element, a(i), or its member is a value: known by its text, so that the caller alone works its index out.
    const char *q = pp;
    while (isnamechar(*q)) q++;
    if (*q == '%' || *q == '!' || *q == '$') q++;
    skipspace(q);
    if (*q == '(') {
        q++;
        skipspace(q);
        if (*q != ')') {
            *n = 1;
            return;
        }
    }
    ptr = findvar(pp, V_FIND | V_EMPTY_OK | V_NOFIND_NULL);
    if (ptr && vartbl[VarIndex].type & (T_NBR | T_INT)) {
        if (vartbl[VarIndex].dims[0] <= 0) {  // simple variable
            *n = 1;
            return;
        } else {  // array
            if (*n == 0)
                *n = DimUpper(vartbl[VarIndex].dims[0]) + 1 - mmb_options.base;
            else
                *n = (DimUpper(vartbl[VarIndex].dims[0]) + 1 - mmb_options.base) < *n
                         ? (DimUpper(vartbl[VarIndex].dims[0]) + 1 - mmb_options.base)
                         : *n;
        }
        if (vartbl[VarIndex].dims[1] != 0) ERROR_INVALID_VARIABLE;
        if (vartbl[VarIndex].type & T_NBR)
            *fp = (MMFLOAT *)ptr;
        else
            *ip = (MMINTEGER *)ptr;
    } else {
        *n = 1;  // may be a function call
    }
}

// How often the event pump and the window refresh are looked at while a
// program runs, in ms. Each keeps its own interval (events.c POLL_MS 8,
// graphics.c FRAME_MS 16); this only says how late after that it may be noticed.
#define BACKGROUND_MS  4

// What the thread has told the statement loop: nothing (0), the pump and the
// refresh are due (1), or no statement took the last one, so the thread waits
// for background_wake (2). The check after every statement is the read of this
// rather than two calls that each read the clock.
#define BACKGROUND_NONE      0
#define BACKGROUND_DUE       1
#define BACKGROUND_SLEEPING  2
static SDL_atomic_t background_due;
static SDL_atomic_t background_stop;
static SDL_sem *background_wake = NULL;
static SDL_Thread *background_thread = NULL;
// 0 before the first statement, 1 with the thread running, -1 if SDL could not
// start it or it has ended: then the pump and the refresh run after every statement.
static int background_state = 0;

static int background_thread_fn(void *data) {
    (void) data;
    while (!SDL_AtomicGet(&background_stop)) {
        SDL_Delay(BACKGROUND_MS);
        if (SDL_AtomicCAS(&background_due, BACKGROUND_NONE, BACKGROUND_DUE)) continue;
        // No statement since the last one: at the prompt, in INPUT, in PAUSE,
        // which pump for themselves. Sleep until the next statement wakes us.
        if (SDL_AtomicCAS(&background_due, BACKGROUND_DUE, BACKGROUND_SLEEPING)) {
            SDL_SemWait(background_wake);
        }
    }
    return 0;
}

// Ends the thread and waits for it, before exit() runs the library destructors:
// where SDL is a shared library unloaded there, a thread still inside SDL would
// jump to address 0, as the keyboard thread did (keybuf_term()). An SDL timer
// cannot be waited for, so a thread of our own does the timer's work.
void perform_background_tasks_term() {
    if (background_thread) {
        SDL_AtomicSet(&background_stop, 1);
        SDL_SemPost(background_wake);
        SDL_WaitThread(background_thread, NULL);
        background_thread = NULL;
    }
    if (background_wake) {
        SDL_DestroySemaphore(background_wake);
        background_wake = NULL;
    }
    background_state = -1;
}

/** Ctrl-C jumps back to the input prompt, SIGTERM ends MMBasic. */
__attribute__((noinline)) static void leave_program(void) {
    if (events_quit) mmb_state.exit_code = EX_BREAK;
    longjmp(mark, events_quit ? JMP_QUIT : JMP_BREAK);
}

// Seldom due, and kept out of the statement loop, which gets slower with it inside.
__attribute__((noinline)) static void background_pump(void) {
    events_pump();
    graphics_refresh_windows();
    watchdog_check();
    gps_background();
    web_background();
}

static void background_tasks(bool pump) {
    if (SDL_AtomicGet(&MMAbort)) leave_program();

    // Pump all the serial port connections for input. This runs after every
    // statement, so with 128 file numbers the loop is skipped when no port is open.
    for (int fnbr = 1; serial_open_count > 0 && fnbr <= MAXOPENFILES; ++fnbr) {
        if (streamio_is_serial(fnbr)) {
            serial_pump_input(fnbr);
        }
    }

    if (pump) background_pump();
    ON_FAILURE_ERROR(audio_background_tasks());
}

// For the loops that wait (the prompt, INPUT, PAUSE, the editor): the pump and
// the refresh every time, as they keep their own intervals.
void perform_background_tasks() {
    background_tasks(true);
}

// After a statement: the pump and the refresh only when the thread says so.
void perform_background_tasks_after_statement() {
    if (background_state == 0) {
        SDL_AtomicSet(&background_due, BACKGROUND_DUE);
        background_wake = SDL_CreateSemaphore(0);
        background_thread = background_wake
                ? SDL_CreateThread(background_thread_fn, "background", NULL) : NULL;
        background_state = background_thread ? 1 : -1;
    }
    int due = background_state < 0 ? BACKGROUND_DUE : SDL_AtomicGet(&background_due);
    if (due != BACKGROUND_NONE) {
        SDL_AtomicSet(&background_due, BACKGROUND_NONE);
        if (due == BACKGROUND_SLEEPING) SDL_SemPost(background_wake);
    }
    background_tasks(due != BACKGROUND_NONE);
}

MmResult get_current_function_name(char *buf, size_t buf_sz) {
    int result = 0;
    if (LocalIndex == 0) {
        // We are at the top-level.
        result = cstring_cat(buf, "<GLOBAL>", buf_sz);
    } else if (*CurrentInterruptName) {
        // We are in an interrupt.
        result = cstring_cpy(buf, CurrentInterruptName, buf_sz);
    } else {
        // We are in a normal sub/fun: that of the innermost call that has one, as
        // CurrentSubFunName still names one that has returned.
        const char *def = NULL;
        for (int k = gosubindex - 1; k >= 0 && !def; k--) def = substack[k];
        if (def) {
            def += sizeof(CommandToken);
            skipspace(def);
            size_t n = 0;
            for (; n < buf_sz - 1 && isnamechar(def[n]); n++) buf[n] = toupper(def[n]);
            if (n < buf_sz - 1 && (def[n] == '$' || def[n] == '%' || def[n] == '!')) {
                buf[n] = def[n];
                n++;
            }
            buf[n] = '\0';
        } else {
            result = cstring_cpy(buf, CurrentSubFunName, buf_sz);
        }
    }
    return result == 0 ? kOk : kStringTooLong;
}

/********************************************************************************************************************************************
 OPTION PROFILING, as on the PicoMite, and the per-line counts LIST PROFILE shows, as on the Colour Maximite 2
*********************************************************************************************************************************************/

bool mmb_profiling = false;

typedef struct {
    uint32_t *cmd_count;        // [commandtbl_size]
    uint32_t *sub_calls;        // [MAXSUBFUN]
    int64_t *sub_incl_ns;       // [MAXSUBFUN] inclusive, callees counted
    int64_t *sub_excl_ns;       // [MAXSUBFUN] exclusive, self only
    uint32_t *line_count;       // [PROG_FLASH_SIZE] by offset of the line's T_NEWLINE
    int64_t *line_ns;           // [PROG_FLASH_SIZE]
    uint64_t statements;
    uint32_t user_subs;
    int64_t start_ns;
    int64_t line_start_ns;
    int line_offset;            // -1 before the first line
    ProfileFrame *stack;        // [MAXGOSUB], each thread's own: profile_exchange()
    int depth;
} Profile;

static Profile profile = { 0 };

static bool profile_alloc(void) {
    if (!profile.cmd_count) {
        profile.cmd_count = calloc(commandtbl_size, sizeof(uint32_t));
        profile.sub_calls = calloc(MAXSUBFUN, sizeof(uint32_t));
        profile.sub_incl_ns = calloc(MAXSUBFUN, sizeof(int64_t));
        profile.sub_excl_ns = calloc(MAXSUBFUN, sizeof(int64_t));
        profile.line_count = calloc(PROG_FLASH_SIZE, sizeof(uint32_t));
        profile.line_ns = calloc(PROG_FLASH_SIZE, sizeof(int64_t));
    }
    return profile.cmd_count && profile.sub_calls && profile.sub_incl_ns && profile.sub_excl_ns
            && profile.line_count && profile.line_ns;
}

void profile_reset(void) {
    if (!profile_alloc()) return;
    memset(profile.cmd_count, 0, commandtbl_size * sizeof(uint32_t));
    memset(profile.sub_calls, 0, MAXSUBFUN * sizeof(uint32_t));
    memset(profile.sub_incl_ns, 0, MAXSUBFUN * sizeof(int64_t));
    memset(profile.sub_excl_ns, 0, MAXSUBFUN * sizeof(int64_t));
    memset(profile.line_count, 0, PROG_FLASH_SIZE * sizeof(uint32_t));
    memset(profile.line_ns, 0, PROG_FLASH_SIZE * sizeof(int64_t));
    profile.statements = 0;
    profile.user_subs = 0;
    profile.start_ns = mmtime_now_ns();
    profile.line_offset = -1;
    profile.depth = 0;
}

MmResult profile_enable(bool on) {
    if (on) {
        if (!profile_alloc()) return kOutOfMemory;
        profile_reset();
    }
    mmb_profiling = on;
    return kOk;
}

/** At the start of each program line: the time since the last one goes to that line. */
void profile_line(const char *p) {
    if (p < ProgMemory || p >= ProgMemory + PROG_FLASH_SIZE) {
        profile.line_offset = -1;                                   // a line at the prompt
        return;
    }
    const int64_t now = mmtime_now_ns();
    if (profile.line_offset >= 0) profile.line_ns[profile.line_offset] += now - profile.line_start_ns;
    profile.line_offset = p - ProgMemory;
    profile.line_count[profile.line_offset]++;
    profile.line_start_ns = now;
}

void profile_command(CommandToken cmd) {
    profile.statements++;
    if (cmd < commandtbl_size) profile.cmd_count[cmd]++;
}

/** Exchanges the running thread's part with 'other'. The time a thread does not run is nobody's. */
void profile_exchange(ProfileThread *other) {
    const int64_t now = mmtime_now_ns();
    if (profile.line_offset >= 0) profile.line_ns[profile.line_offset] += now - profile.line_start_ns;
    const ProfileThread mine = { profile.stack, profile.depth, profile.line_offset, now };
    profile.stack = other->stack;
    profile.depth = other->depth;
    profile.line_offset = other->depth || other->left_ns ? other->line_offset : -1;
    profile.line_start_ns = now;
    for (int i = 0; i < profile.depth; i++) profile.stack[i].start_ns += now - other->left_ns;
    *other = mine;
}

/** A SUB or FUNCTION is entered at call depth 'level' (gosubindex after the push). */
void profile_sub_enter(int index, int level) {
    while (profile.depth > 0 && profile.stack[profile.depth - 1].level >= level) profile.depth--;
    if (profile.depth >= MAXGOSUB || index < 0 || index >= MAXSUBFUN) return;
    if (!profile.stack && !(profile.stack = calloc(MAXGOSUB, sizeof(ProfileFrame)))) return;
    profile.statements++;
    profile.user_subs++;
    profile.sub_calls[index]++;
    profile.stack[profile.depth].index = index;
    profile.stack[profile.depth].level = level;
    profile.stack[profile.depth].start_ns = mmtime_now_ns();
    profile.stack[profile.depth].child_ns = 0;
    profile.depth++;
}

/** The SUB or FUNCTION at call depth 'level' returns. */
void profile_sub_leave(int level) {
    while (profile.depth > 0 && profile.stack[profile.depth - 1].level > level) profile.depth--;
    if (profile.depth == 0 || profile.stack[profile.depth - 1].level != level) return;
    profile.depth--;
    const int64_t incl = mmtime_now_ns() - profile.stack[profile.depth].start_ns;
    const int index = profile.stack[profile.depth].index;
    profile.sub_incl_ns[index] += incl;
    profile.sub_excl_ns[index] += incl - profile.stack[profile.depth].child_ns;
    if (profile.depth > 0) profile.stack[profile.depth - 1].child_ns += incl;
}

static void profile_sub_name(int index, char *name) {
    int j = 0;
    while (j < MAXVARLEN && funtbl[index].name[j]) {
        name[j] = funtbl[index].name[j];
        j++;
    }
    name[j] = '\0';
    if (!j) strcpy(name, "(unknown)");
}

/** The [PERF] report END prints under OPTION PROFILING ON, in the PicoMite's layout. */
void profile_report(void) {
    if (!profile.cmd_count) return;
    char buf[200];
    const int64_t elapsed_us = (mmtime_now_ns() - profile.start_ns) / 1000;
    snprintf(buf, sizeof(buf), "\r\n[PERF] elapsed=%lld us  statements=%llu  user_subs=%u\r\n",
             (long long) elapsed_us, (unsigned long long) profile.statements, profile.user_subs);
    display_puts(buf);

    display_puts("[PERF] top commands by dispatch count:\r\n");
    uint32_t *counts = calloc(commandtbl_size, sizeof(uint32_t));
    if (counts) {
        memcpy(counts, profile.cmd_count, commandtbl_size * sizeof(uint32_t));
        for (int rank = 0; rank < 20; rank++) {
            int best = -1;
            for (int k = 0; k < commandtbl_size; k++) {
                if (counts[k] && (best < 0 || counts[k] > counts[best])) best = k;
            }
            if (best < 0) break;
            snprintf(buf, sizeof(buf), "  %10u  %s\r\n", counts[best], commandname(best));
            display_puts(buf);
            counts[best] = 0;
        }
        free(counts);
    }

    char name[MAXVARLEN + 1];
    int64_t *excl = calloc(MAXSUBFUN, sizeof(int64_t));
    uint32_t *calls = calloc(MAXSUBFUN, sizeof(uint32_t));
    if (excl && calls && profile.user_subs) {
        memcpy(excl, profile.sub_excl_ns, MAXSUBFUN * sizeof(int64_t));
        memcpy(calls, profile.sub_calls, MAXSUBFUN * sizeof(uint32_t));
        display_puts("[PERF] top SUBs by exclusive (self) time:\r\n");
        display_puts("       self_us    incl_us     calls   self_us/call  name\r\n");
        for (int rank = 0; rank < 20; rank++) {
            int best = -1;
            for (int k = 0; k < MAXSUBFUN; k++) {
                if (calls[k] && (best < 0 || excl[k] > excl[best])) best = k;
            }
            if (best < 0) break;
            profile_sub_name(best, name);
            snprintf(buf, sizeof(buf), "  %12lld  %10lld  %8u  %12lld  %s\r\n",
                     (long long) (excl[best] / 1000), (long long) (profile.sub_incl_ns[best] / 1000),
                     calls[best], (long long) (excl[best] / 1000 / calls[best]), name);
            display_puts(buf);
            calls[best] = 0;
        }
        memcpy(calls, profile.sub_calls, MAXSUBFUN * sizeof(uint32_t));
        display_puts("[PERF] top SUBs by call count:\r\n");
        for (int rank = 0; rank < 20; rank++) {
            int best = -1;
            for (int k = 0; k < MAXSUBFUN; k++) {
                if (calls[k] && (best < 0 || calls[k] > calls[best])) best = k;
            }
            if (best < 0) break;
            profile_sub_name(best, name);
            snprintf(buf, sizeof(buf), "  %10u  %s\r\n", calls[best], name);
            display_puts(buf);
            calls[best] = 0;
        }
    }
    free(excl);
    free(calls);
    (void) display_flush();
}

bool profile_line_stats(const char *p, uint32_t *count, int64_t *ns) {
    if (!profile.line_count || p < ProgMemory || p >= ProgMemory + PROG_FLASH_SIZE) return false;
    *count = profile.line_count[p - ProgMemory];
    *ns = profile.line_ns[p - ProgMemory];
    return true;
}

