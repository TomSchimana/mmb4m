/*-*****************************************************************************

MMBasic for Linux (MMB4L)

thread.c

Copyright 2011-2026 Geoff Graham, Peter Mather and Thomas Hugo Williams.
Copyright 2026 Thomas Schimana.

After core/Thread.c of the PicoMite and the Colour Maximite 2:
Copyright 2011-2026 Geoff Graham, Peter Mather and Gerry Allardice.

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


// Threads, after UKTailwind/PicoMite f118978 core/Thread.c and CMM2V1.5.

#include "thread.h"

#include <limits.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <sys/mman.h>
#include <unistd.h>
#endif
#if !defined(__APPLE__) && !defined(_WIN32)
#include <ucontext.h>
#endif

#include "Commands.h"
#include "commandtbl.h"
#include "funtbl.h"
#include "structs.h"
#include "tokentbl.h"
#include "vartbl.h"
#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/interrupt.h"
#include "../common/memory.h"
#include "../common/mmb4l.h"
#include "../common/mmtime.h"
#include "../common/parse.h"
#include "../common/streamio.h"
#include "../common/utility.h"

#define MAX_LOCKS          16
#define MAX_PRIORITY       10
#define MAX_THREAD_ARGS    16
#define MAX_CALL           (STRINGSIZE - 2 * (MAX_THREAD_ARGS + 1))  // the text that calls a thread's SUB:
                                                                  // reading it takes two bytes more an argument
#define MAX_OWNED          64
#define NO_LIMIT           INT64_MAX
#define THREAD_STACK_SIZE  (8 * 1024 * 1024)  // as the main program's; only what is used takes memory

extern jmp_buf ErrNext;
extern int fun_array_count;

typedef enum { kFree = 0, kReady, kDone, kSleep, kWait } ThreadState;
typedef enum { kWaitLock = 1, kWaitThread, kWaitFlag } WaitKind;

// PAUSE, THREAD WAIT or LOCK, cut short by an interrupt: after the routine this copy
// of the statement runs, waits to the same time, and the program goes on at
// 'next'. The statement itself may be gone by then, in IF ... THEN ... ELSE.
typedef struct {
    bool resume;
    int64_t limit_ns;
    char statement[TKNBUF_SIZE];
    const char *next;
    WaitKind kind;  // of a THREAD LOCK or WAIT, and of what
    int arg;
} Wait;

typedef struct {
    int type;
    union { MMINTEGER i; MMFLOAT f; } v;
    char s[STRINGSIZE];
} ThreadArg;

typedef struct {
    ThreadState state;
    int id;
    bool paused;       // THREAD PAUSE
    bool deaf;         // in a wait that takes no interrupt
    int doing;         // in PAUSE (1), or THREAD WAIT or LOCK (2), while it is the one running
    int priority;
    int64_t wake_ns;   // when its PAUSE or its wait ends
    WaitKind wait_kind;
    int wait_arg;
    const char *pending;  // an interrupt routine another thread handed to it

    char *stack;       // NULL for the main program
#if defined(__APPLE__)
    void *sp;
#elif !defined(_WIN32)
    ucontext_t context;
#endif
    char call[MAX_CALL];
    int arg_count;
    ThreadArg *args;

    // The interpreter's state while the thread does not run. Only the part
    // of the stacks that is in use is copied.
    const char *nextstmt, *cmdline, *current_line, *ep;
    CommandToken cmdtoken;
    int exec_depth, level;
    int for_count, do_count, gosub_count, temp_count;
    struct s_forstack for_stack[MAXFORLOOPS + 1];
    struct s_dostack do_stack[MAXDOLOOPS];
    const char *gosub_stack[MAXGOSUB], *error_stack[MAXGOSUB], *sub_stack[MAXGOSUB];
    int level_stack[MAXGOSUB];
    char *temp[MAXTEMPSTRINGS];
    int16_t temp_level[MAXTEMPSTRINGS];
    ErrorState error;
    jmp_buf err_next;
    int next_data;
    const char *next_data_line;
    DataReadState data_saves;
    char sub_name[MAXVARLEN + 2], interrupt_name[MAXVARLEN + 2];
    int16_t owner;
    int var_index, array_count, print_fnbr, print_mode;
    uint8_t in_page;
    const PageExpression *page_expression;
    char input[INPBUF_SIZE], tokens[TKNBUF_SIZE];
    StructWriteBack write_back;
    ProfileThread profile;
    bool pause_interrupted;
    int64_t pause_wakeup_ns;
    Wait wait;

    // What it draws with.
    MmSurfaceId surface;
    int cursor_x, cursor_y;
    MmGraphicsColour fcolour, bcolour;
    uint32_t font;
} Thread;

int thread_current = 0;
bool thread_active = false;

static Thread *threads[MAX_THREADS + 1];
static Thread *cur = NULL;          // NULL without threads
static Wait main_wait;              // the main program's, which waits without threads too
static int count = 0;               // those that run, without the main program
static bool stopping = false;
static bool ask = false;            // THREAD YIELD: a switch after this statement
static int slice_ms = 1;
static int main_priority = 1;
static int64_t slice_end_ns, first_wake_ns;
static int hold_count = 0, hold_by = 0;
static int lock_owner[MAX_LOCKS + 1];  // the thread that has it + 1, or 0
static int rotation = 0;            // the thread last chosen in turn
static Thread *handed = NULL;       // switched to for its interrupt routine alone, and
static Thread *give_back = NULL;    // the thread whose turn that cut: it has the rest of it
static int64_t give_back_ns = 0;
static struct { const char *routine; int id; } owned[MAX_OWNED];
static int owned_count = 0;
static char noted[2048];

static bool alive(const Thread *t) {
    return t && (t->state == kReady || t->state == kSleep || t->state == kWait);
}

/*********************************************************************************
 The change from one C stack to another
**********************************************************************************/

static void thread_main(void);

#if defined(__APPLE__)

// What a function has to keep is put on the stack in use, its pointer into
// *from; then the stack 'to' is taken and the same come back off it.
void thread_swap_stacks(void **from, void *to) __asm__("_mmb_thread_swap_stacks");

#if defined(__aarch64__)
#define SWAP_WORDS  20
#define SWAP_ENTRY  11  // x30
__asm__(
    ".text\n"
    ".globl _mmb_thread_swap_stacks\n"
    ".p2align 2\n"
    "_mmb_thread_swap_stacks:\n"
    "  sub sp, sp, #160\n"
    "  stp x19, x20, [sp, #0]\n"
    "  stp x21, x22, [sp, #16]\n"
    "  stp x23, x24, [sp, #32]\n"
    "  stp x25, x26, [sp, #48]\n"
    "  stp x27, x28, [sp, #64]\n"
    "  stp x29, x30, [sp, #80]\n"
    "  stp d8, d9, [sp, #96]\n"
    "  stp d10, d11, [sp, #112]\n"
    "  stp d12, d13, [sp, #128]\n"
    "  stp d14, d15, [sp, #144]\n"
    "  mov x9, sp\n"
    "  str x9, [x0]\n"
    "  mov sp, x1\n"
    "  ldp x19, x20, [sp, #0]\n"
    "  ldp x21, x22, [sp, #16]\n"
    "  ldp x23, x24, [sp, #32]\n"
    "  ldp x25, x26, [sp, #48]\n"
    "  ldp x27, x28, [sp, #64]\n"
    "  ldp x29, x30, [sp, #80]\n"
    "  ldp d8, d9, [sp, #96]\n"
    "  ldp d10, d11, [sp, #112]\n"
    "  ldp d12, d13, [sp, #128]\n"
    "  ldp d14, d15, [sp, #144]\n"
    "  add sp, sp, #160\n"
    "  ret\n");
#else
#define SWAP_WORDS  8   // six registers, the return address, one for the alignment
#define SWAP_ENTRY  6
__asm__(
    ".text\n"
    ".globl _mmb_thread_swap_stacks\n"
    ".p2align 4\n"
    "_mmb_thread_swap_stacks:\n"
    "  pushq %rbp\n"
    "  pushq %rbx\n"
    "  pushq %r12\n"
    "  pushq %r13\n"
    "  pushq %r14\n"
    "  pushq %r15\n"
    "  movq %rsp, (%rdi)\n"
    "  movq %rsi, %rsp\n"
    "  popq %r15\n"
    "  popq %r14\n"
    "  popq %r13\n"
    "  popq %r12\n"
    "  popq %rbx\n"
    "  popq %rbp\n"
    "  ret\n");
#endif

static void swap_stacks(Thread *from, Thread *to) {
    thread_swap_stacks(&from->sp, to->sp);
}

static void prepare_stack(Thread *t) {
    uintptr_t *top = (uintptr_t *) (t->stack + THREAD_STACK_SIZE);
    uintptr_t *sp = top - SWAP_WORDS;
    memset(sp, 0, SWAP_WORDS * sizeof(uintptr_t));
    sp[SWAP_ENTRY] = (uintptr_t) thread_main;
    t->sp = sp;
}

#elif !defined(_WIN32)

static void swap_stacks(Thread *from, Thread *to) {
    (void) swapcontext(&from->context, &to->context);
}

static void prepare_stack(Thread *t) {
    (void) getcontext(&t->context);
    t->context.uc_stack.ss_sp = t->stack;
    t->context.uc_stack.ss_size = THREAD_STACK_SIZE;
    t->context.uc_link = NULL;
    makecontext(&t->context, thread_main, 0);
}

#endif

#if defined(_WIN32)
static char *new_stack(void) { return NULL; }
static void free_stack(char *stack) { }
static void swap_stacks(Thread *from, Thread *to) { }
static void prepare_stack(Thread *t) { }
#else
/** A stack with a page at its lower end that must not be touched. */
static char *new_stack(void) {
    char *p = (char *) mmap(NULL, THREAD_STACK_SIZE, PROT_READ | PROT_WRITE,
                            MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED) return NULL;
    (void) mprotect(p, (size_t) sysconf(_SC_PAGESIZE), PROT_NONE);
    return p;
}

static void free_stack(char *stack) {
    if (stack) (void) munmap(stack, THREAD_STACK_SIZE);
}
#endif

/*********************************************************************************
 The interpreter's state
**********************************************************************************/

static void screen_save(Thread *t) {
    t->surface = graphics_current ? graphics_current->id : -1;
    t->cursor_x = graphics_current ? graphics_current->cursor_x : 0;
    t->cursor_y = graphics_current ? graphics_current->cursor_y : 0;
    t->fcolour = graphics_fcolour;
    t->bcolour = graphics_bcolour;
    t->font = graphics_font;
}

static void screen_load(const Thread *t) {
    const MmSurfaceId now = graphics_current ? graphics_current->id : -1;
    // While FRAMEBUFFER MERGE ,R has the screen a thread that draws on N draws on F.
    const MmSurfaceId surface = t->surface == GRAPHICS_SURFACE_N && graphics_merge_is_running()
            ? GRAPHICS_SURFACE_F : t->surface;
    if (surface != now && (surface == -1 || graphics_surface_exists(surface))) {
        (void) graphics_surface_write(surface);
    }
    if (graphics_current && graphics_current->id == surface) {
        graphics_current->cursor_x = t->cursor_x;
        graphics_current->cursor_y = t->cursor_y;
    }
    graphics_fcolour = t->fcolour;
    graphics_bcolour = t->bcolour;
    graphics_font = t->font;
}

#define COPY(to, from, n)  memcpy(to, from, (size_t) (n) * sizeof((from)[0]))

static void context_out(Thread *t) {
    screen_save(t);
    t->nextstmt = nextstmt;
    t->cmdline = cmdline;
    t->current_line = CurrentLinePtr;
    t->ep = ep;
    t->cmdtoken = cmdtoken;
    t->exec_depth = ExecDepth;
    t->level = LocalIndex;
    t->for_count = forindex;
    COPY(t->for_stack, forstack, forindex);
    t->do_count = doindex;
    COPY(t->do_stack, dostack, doindex);
    t->gosub_count = gosubindex;
    COPY(t->gosub_stack, gosubstack, gosubindex);
    COPY(t->error_stack, errorstack, gosubindex);
    COPY(t->level_stack, levelstack, gosubindex);
    COPY(t->sub_stack, substack, gosubindex);
    t->temp_count = StrTmpIndex;
    COPY(t->temp, StrTmp, StrTmpIndex);
    COPY(t->temp_level, StrTmpLocalIndex, StrTmpIndex);
    t->error = mmb_normal_error_state;
    memcpy(t->err_next, ErrNext, sizeof(jmp_buf));
    t->next_data = NextData;
    t->next_data_line = NextDataLine;
    t->data_saves = cmd_read_state;
    strcpy(t->sub_name, CurrentSubFunName);
    strcpy(t->interrupt_name, CurrentInterruptName);
    t->owner = vartbl_owner;
    t->var_index = VarIndex;
    t->array_count = fun_array_count;
    t->print_fnbr = streamio_print_fnbr;
    t->in_page = in_page;
    t->page_expression = page_expression;
    t->print_mode = display_print_mode(0);
    memcpy(t->input, inpbuf, sizeof(t->input));
    memcpy(t->tokens, tknbuf, sizeof(t->tokens));
    struct_write_back_exchange(&t->write_back);
    if (mmb_profiling) profile_exchange(&t->profile);
    t->pause_interrupted = interrupt_pause_needs_resuming();
    t->pause_wakeup_ns = cmd_pause_wakeup_ns;
}

static void context_in(Thread *t) {
    mmbasic_stack_in_use(t->stack);
    nextstmt = t->nextstmt;
    cmdline = t->cmdline;
    CurrentLinePtr = t->current_line;
    ep = t->ep;
    cmdtoken = t->cmdtoken;
    ExecDepth = t->exec_depth;
    LocalIndex = t->level;
    forindex = t->for_count;
    COPY(forstack, t->for_stack, forindex);
    doindex = t->do_count;
    COPY(dostack, t->do_stack, doindex);
    gosubindex = t->gosub_count;
    COPY(gosubstack, t->gosub_stack, gosubindex);
    COPY(errorstack, t->error_stack, gosubindex);
    COPY(levelstack, t->level_stack, gosubindex);
    COPY(substack, t->sub_stack, gosubindex);
    StrTmpIndex = t->temp_count;
    COPY(StrTmp, t->temp, StrTmpIndex);
    COPY(StrTmpLocalIndex, t->temp_level, StrTmpIndex);
    TempMemoryIsChanged = true;
    mmb_normal_error_state = t->error;
    memcpy(ErrNext, t->err_next, sizeof(jmp_buf));
    NextData = t->next_data;
    NextDataLine = t->next_data_line;
    cmd_read_state = t->data_saves;
    strcpy(CurrentSubFunName, t->sub_name);
    strcpy(CurrentInterruptName, t->interrupt_name);
    vartbl_owner = t->owner;
    VarIndex = t->var_index;
    fun_array_count = t->array_count;
    streamio_print_fnbr = t->print_fnbr;
    in_page = t->in_page;
    page_expression = t->page_expression;
    (void) display_print_mode(t->print_mode);
    memcpy(inpbuf, t->input, sizeof(t->input));
    memcpy(tknbuf, t->tokens, sizeof(t->tokens));
    struct_write_back_exchange(&t->write_back);
    if (mmb_profiling) profile_exchange(&t->profile);
    interrupt_set_pause_flag(t->pause_interrupted);
    cmd_pause_wakeup_ns = t->pause_wakeup_ns;
    screen_load(t);
}

/** Frees the locals and the temporary memory of a thread that does not run. */
static void free_variables(Thread *t) {
    vartbl_delete_all(t->id * LEVELS_PER_THREAD);
    for (int i = 0; i < t->temp_count; i++) FreeMemory(t->temp[i]);
    t->temp_count = 0;
}

static void free_thread(Thread *t) {
    free_stack(t->stack);
    free(t->write_back.copies);
    free(t->profile.stack);
    free(t->args);
    free(t);
}

/** The main program runs on alone. */
static void threads_off(void) {
    mmbasic_stack_in_use(NULL);
    free_thread(threads[0]);
    threads[0] = cur = NULL;
    thread_active = false;
    thread_current = 0;
    stopping = false;
    rotation = 0;
    handed = give_back = NULL;
}

/** Frees the threads that have ended, from another one's stack. */
static void reap(void) {
    for (int i = 1; i <= MAX_THREADS; i++) {
        if (threads[i] && threads[i]->state == kDone) {
            free_thread(threads[i]);
            threads[i] = NULL;
        }
    }
    if (count == 0 && cur == threads[0]) threads_off();
}

/*********************************************************************************
 Whose turn it is
**********************************************************************************/

static bool wait_over(WaitKind kind, int arg) {
    switch (kind) {
        case kWaitLock:   return lock_owner[arg] == 0;
        case kWaitThread: return !alive(threads[arg]);
        default:          return (mmb_flags >> arg) & 1;
    }
}

/** No switch now: in an interrupt routine, in THREAD HOLD, or at the program's end. */
static bool held(void) {
    return stopping || hold_count || interrupt_running();
}

// First a thread that has an interrupt to serve, then the one whose turn that
// cut, then the one whose PAUSE ended first, so that what is timed is on time
// beside busy threads; else the next in number after the one last chosen in
// turn. With none it is the main program, whose wait looks again.
static Thread *next_ready(void) {
    const int64_t now = mmtime_now_ns();
    for (int i = 0; i <= MAX_THREADS; i++) {
        Thread *t = threads[i];
        if (alive(t) && t != cur && t->pending && !t->paused && !t->deaf) {
            t->state = kReady;
            return t;
        }
    }
    if (give_back && !handed) {
        Thread *t = give_back;
        if (t != cur && t->state == kReady && !t->paused) return t;
        give_back = NULL;
    }
    Thread *due = NULL;
    for (int i = 0; i <= MAX_THREADS; i++) {
        Thread *t = threads[i];
        if (!t || t->paused || (t->state != kSleep && t->state != kWait) || t->wake_ns > now) continue;
        if (!due || t->wake_ns < due->wake_ns) due = t;
    }
    if (due) {
        due->state = kReady;
        return due;
    }
    for (int i = 1; i <= MAX_THREADS + 1; i++) {
        Thread *t = threads[(rotation + i) % (MAX_THREADS + 1)];
        if (!t || t->paused) continue;
        if (t->state == kReady || (t->state == kWait && wait_over(t->wait_kind, t->wait_arg))) {
            t->state = kReady;
            rotation = t->id;
            return t;
        }
    }
    threads[0]->state = kReady;
    return threads[0];
}

// The slices in a thread's turn: its priority, or that of a thread that waits
// for a lock it has, if that is higher.
static int turn(const Thread *t) {
    int n = t->priority;
    for (int i = 0; i <= MAX_THREADS; i++) {
        const Thread *w = threads[i];
        if (w && w->state == kWait && w->wait_kind == kWaitLock && w->priority > n
                && lock_owner[w->wait_arg] == t->id + 1) n = w->priority;
    }
    return n;
}

/** A turn for the running thread, which a thread whose PAUSE ends may cut short. */
static void start_turn(void) {
    slice_end_ns = mmtime_now_ns() + (int64_t) MILLISECONDS_TO_NANOSECONDS(slice_ms) * turn(cur);
    if (cur == give_back && !handed) {
        slice_end_ns = mmtime_now_ns() + give_back_ns;
        give_back = NULL;
    }
    first_wake_ns = NO_LIMIT;
    for (int i = 0; i <= MAX_THREADS; i++) {
        const Thread *t = threads[i];
        if (t && t != cur && !t->paused && (t->state == kSleep || t->state == kWait)
                && t->wake_ns < first_wake_ns) first_wake_ns = t->wake_ns;
    }
}

static void switch_to(Thread *to) {
    Thread *from = cur;
    context_out(from);
    context_in(to);
    cur = to;
    thread_current = to->id;
    start_turn();
    swap_stacks(from, to);
    reap();  // here again when 'from' runs next
}

static void disown(int id) {
    for (int k = 1; k <= MAX_LOCKS; k++) {
        if (lock_owner[k] == id + 1) lock_owner[k] = 0;
    }
    if (hold_count && hold_by == id) hold_count = 0;
    for (int k = 0; k < owned_count; k++) {
        if (owned[k].id == id) owned[k].id = 0;  // the main program's from now on
    }
}

/** The running thread has ended. */
static void finish(void) {
    Thread *old = cur;
    vartbl_owner = 0;
    LocalIndex = old->id * LEVELS_PER_THREAD;
    vartbl_delete_all(LocalIndex);
    ClearTempMemory();
    context_out(old);
    old->state = kDone;
    if (handed == old) handed = NULL;
    count--;
    disown(old->id);
    Thread *to = next_ready();
    context_in(to);
    cur = to;
    thread_current = to->id;
    start_turn();
    swap_stacks(old, to);
    abort();  // nothing switches to a thread that has ended
}

/** What a new thread does, on its own stack. */
static void thread_main(void) {
    reap();
    ExecuteProgram(cur->call);
    finish();
}

void thread_schedule(void) {
    if (!cur || held() || cur->pending) return;
    if (!ask) {
        const int64_t now = mmtime_now_ns();
        if (now < slice_end_ns && now < first_wake_ns) return;
    }
    ask = false;
    Thread *to = next_ready();
    if (to != cur) switch_to(to);
    else start_turn();
}

static void sleep_in(ThreadState state, int64_t until_ns) {
    if (!cur || held()) return;
    cur->wake_ns = until_ns;
    cur->state = state;
    Thread *to = next_ready();
    if (to != cur) switch_to(to);
    if (cur) cur->state = kReady;
}

void thread_sleep(int64_t until_ns) {
    if (cur) cur->doing = 1;
    sleep_in(kSleep, until_ns);
    if (cur) cur->doing = 0;
}

void thread_poll(int64_t until_ns) {
    if (!cur || held()) return;
    cur->deaf = true;
    (void) interrupt_check();  // those of the other threads
    if (cur) sleep_in(until_ns ? kSleep : kReady, until_ns);
    if (cur) cur->deaf = false;
}

/*********************************************************************************
 Interrupts: a routine runs in the thread that set it up
**********************************************************************************/

static Thread *owner_of(const char *routine) {
    for (int k = 0; k < owned_count; k++) {
        if (owned[k].routine == routine) {
            Thread *t = threads[owned[k].id];
            return alive(t) ? t : threads[0];
        }
    }
    return threads[0];
}

void thread_interrupt_own(const char *routine) {
    if (!cur || !routine) return;
    int k = 0;
    while (k < owned_count && owned[k].routine != routine) k++;
    if (k == owned_count) {
        if (cur->id == 0) return;
        if (owned_count == MAX_OWNED) error_throw_ex(kError, "Too many interrupt routines set up in threads");
        owned[owned_count++].routine = routine;
    }
    owned[k].id = cur->id;
}

bool thread_is_on_a_page(void) {
    if (in_page) return true;
    for (int i = 0; cur && i <= MAX_THREADS; ++i) {
        if (threads[i] != cur && alive(threads[i]) && threads[i]->in_page) return true;
    }
    return false;
}

bool thread_interrupt_may(const char *routine) {
    if (!cur) return true;
    const Thread *o = owner_of(routine);
    if (o == cur) return !cur->deaf;
    return !o->paused && !o->deaf && !o->pending && !held();
}

bool thread_interrupt_here(const char *routine, const char *what) {
    if (!cur) return true;
    Thread *o = owner_of(routine);
    if (o == cur) return true;
    o->pending = what;
    o->state = kReady;  // out of its PAUSE or wait, which looks again
    if (!handed) {
        const int64_t left = slice_end_ns - mmtime_now_ns();
        if (left > 0 && cur->state == kReady && !cur->deaf) {
            give_back = cur;
            give_back_ns = left;
        }
        handed = o;
    }
    switch_to(o);
    return false;
}

const char *thread_interrupt_take(void) {
    if (!cur || !cur->pending || interrupt_running()) return NULL;
    const char *routine = cur->pending;
    cur->pending = NULL;
    return routine;
}

void thread_interrupt_done(void) {
    if (!cur || cur != handed) return;
    handed = NULL;
    if (give_back) ask = true;
}

/*********************************************************************************
 The program's end, and what it shows
**********************************************************************************/

void thread_main_only(void) {
    if (cur && cur->id != 0) error_throw_ex(kError, "Not allowed in a thread");
}

void thread_none(void) {
    if (count) error_throw_ex(kError, "Not allowed while a thread is running");
}

void thread_stop_all(void) {
    if (cur) stopping = true;
}

void thread_screen_reset(void) {
    if (!cur) return;
    for (int i = 0; i <= MAX_THREADS; i++) {
        if (alive(threads[i])) screen_save(threads[i]);
    }
}

static int line_of(const char *p) {
    if (!p) return 0;
    const char *now = CurrentLinePtr;
    char file[STRINGSIZE];
    int line = -1;
    CurrentLinePtr = p;
    error_get_line_and_file(&line, file);
    CurrentLinePtr = now;
    return line;
}

/** THREAD LIST's text: each thread, the line it is at and what it is doing. */
static void describe(char *out, size_t sz) {
    *out = '\0';
    if (!cur) (void) cstring_cat(out, "No threads\r\n", sz);
    for (int i = 0; cur && i <= MAX_THREADS; i++) {
        const Thread *t = threads[i];
        if (!alive(t)) continue;
        char b[160];
        int n = i ? snprintf(b, sizeof(b), "Thread %d:", i) : snprintf(b, sizeof(b), "Main program:");
        const int line = line_of(t == cur ? CurrentLinePtr : t->current_line);
        if (line > 0) n += snprintf(b + n, sizeof(b) - n, " line %d", line);
        const char *what = NULL;
        if (t->paused) {
            what = ", paused";
        } else if (t->state == kSleep || (t == cur && t->doing == 1)) {
            what = ", in PAUSE";
        } else if (t->state == kWait || (t == cur && t->doing == 2)) {
            if (t->wait_kind == kWaitLock) {
                n += snprintf(b + n, sizeof(b) - n, ", waiting for lock %d", t->wait_arg);
                const int o = lock_owner[t->wait_arg];
                if (o == 1) n += snprintf(b + n, sizeof(b) - n, " (the main program has it)");
                else if (o) n += snprintf(b + n, sizeof(b) - n, " (thread %d has it)", o - 1);
            } else {
                n += snprintf(b + n, sizeof(b) - n, ", waiting for %s %d",
                              t->wait_kind == kWaitThread ? "thread" : "flag", t->wait_arg);
            }
        } else {
            what = t == cur ? ", running" : ", ready";
        }
        if (what) n += snprintf(b + n, sizeof(b) - n, "%s", what);
        if (t->priority != 1 || turn(t) != 1) {
            n += snprintf(b + n, sizeof(b) - n, ", priority %d", t->priority);
            if (turn(t) != t->priority) {
                n += snprintf(b + n, sizeof(b) - n, " (%d while its lock is waited for)", turn(t));
            }
        }
        (void) cstring_cat(out, b, sz);
        (void) cstring_cat(out, "\r\n", sz);
    }
}

void thread_note_state(void) {
    *noted = '\0';
    if (count && !stopping) describe(noted, sizeof(noted));
}

void thread_show_state(void) {
    if (*noted) display_puts(noted);
    *noted = '\0';
}

void thread_end_all(void) {
    slice_ms = 1;
    main_priority = 1;
    hold_count = 0;
    memset(lock_owner, 0, sizeof(lock_owner));
    owned_count = 0;
    ask = false;
    main_wait.resume = false;
    if (!cur) return;
    if (cur != threads[0]) {
        // The program stopped in a thread. Its error is the program's.
        const ErrorState error = mmb_normal_error_state;
        context_out(cur);
        context_in(threads[0]);
        mmb_normal_error_state = error;
        cur = threads[0];
    }
    for (int i = 1; i <= MAX_THREADS; i++) {
        if (!threads[i]) continue;
        if (threads[i]->state != kDone) free_variables(threads[i]);
        free_thread(threads[i]);
        threads[i] = NULL;
    }
    count = 0;
    threads_off();
}

/*********************************************************************************
 THREAD
**********************************************************************************/

// The statement a new thread starts with: its SUB's name and arguments. Each
// value is evaluated here, in the thread that starts the new one, and the call
// asks for it by MM.INFO(@n), which gives it back exactly. A whole
// array goes by its name, so it must be a global one.
static int call_text(char *out, ThreadArg *args, const char *sub, int argc, char **argv) {
    int n = 0;
    char *o = out;
    const char *end = out + MAX_CALL - 4;
#define PUT_TEXT(s) do { \
        const size_t len_ = strlen(s); \
        if (o + len_ > end) error_throw_ex(kError, "Arguments too long for a thread"); \
        memcpy(o, s, len_); \
        o += len_; \
    } while (0)
    PUT_TEXT(sub);
    for (int i = 4; i < argc; i += 2) {
        PUT_TEXT(i == 4 ? " " : ",");
        const char *a = argv[i];
        skipspace(a);
        if (!*a) continue;  // left out: the SUB's own default
        if (isnamestart(*a) && *skipvar(a, false) == '\0') {
            const char *b = strchr(a, '(');
            if (b) {
                b++;
                skipspace(b);
            }
            if (b && *b == ')' && FindSubFun(a, kFunction) < 0) {
                (void) findvar(a, V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
                if (vartbl[VarIndex].level != 0 || (vartbl[VarIndex].type & T_PTR)) {
                    error_throw_ex(kError, "Only a global array can be passed to a thread");
                }
                PUT_TEXT(a);
                continue;
            }
        }
        if (n == MAX_THREAD_ARGS) error_throw_ex(kError, "Too many arguments for a thread");
        int t = T_NOTYPE;
        char *s = NULL;
        MMFLOAT f = 0.0;
        MMINTEGER i64 = 0;
        (void) evaluate(a, &f, &i64, &s, &t, false);
        ThreadArg *arg = &args[n++];
        arg->type = t & (T_INT | T_NBR | T_STR);
        if (t & T_INT) arg->v.i = i64;
        else if (t & T_NBR) arg->v.f = f;
        else if (t & T_STR) Mstrcpy(arg->s, s);
        else error_throw_ex(kError, "Invalid argument for a thread");
        char b[20];
        char *q = b;
        tokentbl_write(&q, tokentbl_get("MM.Info("));
        snprintf(q, sizeof(b) - 4, "@%d)", n);  // short: the call has a line's room
        PUT_TEXT(b);
    }
#undef PUT_TEXT
    memset(o, 0, 4);
    return n;
}

static void start(int n, int priority, char *name, int argc, char **argv) {
    if (!CurrentLinePtr) error_throw_ex(kError, "Invalid at the command prompt");
    char sub[MAXVARLEN + 1];
    const char *p = name;
    skipspace(p);
    ON_FAILURE_ERROR(parse_name(&p, sub));
    if (!parse_is_end(p)) ERROR_SYNTAX;
    if (alive(threads[n])) error_throw_ex(kError, "Thread % is running", n);
    int fun_idx = -1;
    if (FAILED(funtbl_find(sub, kSub, &fun_idx)) || commandtbl_decode(funtbl[fun_idx].addr) != cmdSUB) {
        error_throw_ex(kError, "$ is not a SUB", sub);
    }
    char call[MAX_CALL];
    ThreadArg *args = (ThreadArg *) GetTempMemory(MAX_THREAD_ARGS * sizeof(ThreadArg));
    const int arg_count = call_text(call, args, sub, argc, argv);
    if (alive(threads[n])) error_throw_ex(kError, "Thread % is running", n);  // a FUNCTION in an argument may start it
    if (cur) reap();

    Thread *t = (Thread *) calloc(1, sizeof(Thread));
    Thread *main_thread = cur ? threads[0] : (Thread *) calloc(1, sizeof(Thread));
    if (t) {
        t->stack = new_stack();
        t->args = (ThreadArg *) calloc((size_t) arg_count + 1, sizeof(ThreadArg));
    }
    if (!t || !t->stack || !t->args || !main_thread) {
        if (t) free_thread(t);
        if (!cur) free(main_thread);
        error_throw_ex(kOutOfMemory, "Not enough memory for a thread");
    }
    if (!cur) {
        main_thread->state = kReady;
        main_thread->priority = main_priority;
        threads[0] = cur = main_thread;
        thread_active = true;
    }
    t->state = kReady;
    t->id = n;
    t->priority = priority;
    t->level = n * LEVELS_PER_THREAD;
    t->current_line = CurrentLinePtr;  // its SUB's call is reported at this line
    t->next_data_line = ProgMemory;
    memcpy(t->call, call, sizeof(call));
    t->arg_count = arg_count;
    memcpy(t->args, args, (size_t) arg_count * sizeof(ThreadArg));
    ON_FAILURE_ERROR(error_init(&t->error));
    screen_save(t);
    prepare_stack(t);
    threads[n] = t;
    if (count++ == 0) start_turn();
}

static void exit_thread(void) {
    // An interrupt routine sets a flag its thread's loop tests.
    if (interrupt_running()) error_throw_ex(kError, "Invalid in an interrupt routine");
    finish();
}

static void stop(int n) {
    Thread *t = threads[n];
    if (!alive(t)) return;
    if (t == cur) exit_thread();
    free_variables(t);
    t->state = kDone;
    if (t == give_back) give_back = NULL;
    if (t == handed) handed = NULL;
    count--;
    disown(n);
    reap();
}

static Wait *my_wait(void) {
    return cur && cur->id ? &cur->wait : &main_wait;
}

static bool is_kept(const Wait *w) {
    return cmdline >= w->statement && cmdline < w->statement + sizeof(w->statement);
}

const char *thread_keep_statement(void) {
    Wait *w = my_wait();
    if (!is_kept(w)) {
        char *p = w->statement;
        commandtbl_encode(&p, cmdtoken);
        if (strlen(cmdline) + 4 > sizeof(w->statement)) ON_FAILURE_ERROR_EX(kLineTooLong, NULL);
        strcpy(p, cmdline);
        w->next = nextstmt;
    }
    return w->statement;
}

bool thread_resume_statement(void) {
    const Wait *w = my_wait();
    if (!is_kept(w)) return false;
    nextstmt = w->next;
    return true;
}

/** Is this THREAD LOCK or WAIT the one an interrupt cut short? Its arguments are not worked out again. */
static bool wait_goes_on(WaitKind kind) {
    const Wait *w = my_wait();
    return w->resume && w->kind == kind && is_kept(w) && !interrupt_running();
}

// Waits until the thing is so (1) or its time is up (0). -1 is an interrupt
// for this thread: the statement runs again after the routine.
static int wait_for(WaitKind kind, int arg, int64_t limit_ns) {
    Wait *w = my_wait();
    const bool resume = w->resume;
    if (wait_over(kind, arg)) {
        if (!interrupt_running()) w->resume = false;
        return 1;
    }
    if (interrupt_running()) error_throw_ex(kError, "Cannot wait in an interrupt routine");
    if (hold_count) error_throw_ex(kError, "Cannot wait while the threads are held");
    w->resume = false;
    if (!resume) w->limit_ns = limit_ns < 0 ? NO_LIMIT : mmtime_now_ns() + limit_ns;
    (void) thread_keep_statement();

    for (;;) {
        if (wait_over(kind, arg)) return 1;
        if (mmtime_now_ns() >= w->limit_ns) return 0;
        if (cur) {
            cur->wait_kind = kind;
            cur->wait_arg = arg;
            cur->doing = 2;
        }
        perform_background_tasks();
        if (interrupt_check()) {
            interrupt_return_to(w->statement);
            w->resume = true;
            w->kind = kind;
            w->arg = arg;
            if (cur) cur->doing = 0;
            return -1;
        }
        const bool over = wait_over(kind, arg);
        if (!over) sleep_in(kWait, w->limit_ns);
        if (cur) cur->doing = 0;
        if (!over && !wait_over(kind, arg)) mmtime_sleep_ns(MICROSECONDS_TO_NANOSECONDS(1));
    }
}

/** A number that SIZE, LOCALS and the like may follow. */
static int option_value(const char **p, int low, int high) {
    MMFLOAT f = 0.0;
    MMINTEGER i = 0;
    char *s = NULL;
    int t = T_NBR | T_INT;
    *p = evaluate(*p, &f, &i, &s, &t, true);
    if (t & T_NBR) i = FloatToInt64(f);
    else if (!(t & T_INT)) error_throw_ex(kError, "Expected a number");
    if (i < low || i > high) error_throw_ex(kError, "% is invalid (valid is % to %)", (int) i, low, high);
    return (int) i;
}

// Bounds of THREAD SIZE and THREAD START's options. A thread here has as much
// room as the main program, so SIZE, LOCALS and NEST are read and change nothing.
#define STACK_MIN    6
#define STACK_MAX    512
#define LOCALS_MIN  8
#define LOCALS_MAX  512
#define NEST_MIN    4
#define NEST_MAX    100

static void start_options(const char *p, int *n, int *priority) {
    static const struct { const char *name; int low, high; } options[] = {
        { "SIZE", STACK_MIN, STACK_MAX }, { "LOCALS", LOCALS_MIN, LOCALS_MAX },
        { "NEST", NEST_MIN, NEST_MAX }, { "PRIORITY", 1, MAX_PRIORITY } };
    unsigned given = 0;
    *n = option_value(&p, 1, MAX_THREADS);
    for (;;) {
        skipspace(p);
        if (!*p) return;
        const char *q = NULL;
        for (int i = 0; i < 4 && !q; i++) {
            if ((given & (1u << i)) || !(q = checkstring(p, options[i].name))) continue;
            given |= 1u << i;
            const int value = option_value(&q, options[i].low, options[i].high);
            if (i == 3) *priority = value;
        }
        if (!q) ERROR_SYNTAX;
        p = q;
    }
}

static int64_t time_limit(int argc, char **argv) {
    if (argc != 3) return -1;
    const MMFLOAT ms = getnumber(argv[2]);
    if (ms < 0) ERROR_NUMBER_OUT_OF_BOUNDS;
    return ms > 1e12 ? -1 : (int64_t) (ms * 1e6);
}

static Thread *named(const char *p) {
    const int n = getint(p, 1, MAX_THREADS);
    if (!alive(threads[n])) error_throw_ex(kError, "Thread % is not running", n);
    return threads[n];
}

static void cmd_thread_start(const char *p) {
    int n = 0, priority = 1;
    getargs(&p, MAX_ARG_COUNT * 2 - 1, DELIM_COMMA);
    if (argc < 3 || !(argc & 1)) ERROR_SYNTAX;
    start_options(argv[0], &n, &priority);
    start(n, priority, argv[2], argc, argv);
}

static void cmd_thread_lock(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_SYNTAX;
    const bool again = wait_goes_on(kWaitLock);
    const int k = again ? my_wait()->arg : getint(argv[0], 1, MAX_LOCKS);
    const int64_t limit_ns = again ? -1 : time_limit(argc, argv);  // it can have locked it, too
    if (lock_owner[k] == thread_current + 1) error_throw_ex(kError, "Lock % is already held by this thread", k);
    switch (wait_for(kWaitLock, k, limit_ns)) {
        case 1: lock_owner[k] = thread_current + 1; break;
        case 0: error_throw_ex(kError, "Lock % timed out", k); break;
        default: break;
    }
}

static void cmd_thread_wait(const char *p) {
    WaitKind kind = kWaitThread;
    const char *q = checkstring(p, "FLAG");
    if (q) {
        kind = kWaitFlag;
        p = q;
    }
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_SYNTAX;
    const bool again = wait_goes_on(kind);
    const int k = again ? my_wait()->arg
            : kind == kWaitFlag ? getint(argv[0], 0, 63) : getint(argv[0], 1, MAX_THREADS);
    const int64_t limit_ns = again ? -1 : time_limit(argc, argv);
    if (kind == kWaitThread && k == thread_current) error_throw_ex(kError, "A thread cannot wait for itself");
    // Inside THREAD HOLD the hold is let go while the thread waits and taken
    // again after it, as a condition variable's wait does with its mutex.
    int hold = 0;
    if (hold_count && !interrupt_running() && !wait_over(kind, k)) {
        hold = hold_count;
        hold_count = 0;
    }
    (void) wait_for(kind, k, limit_ns);
    if (hold) {
        hold_count = hold;
        hold_by = thread_current;
    }
}

static void cmd_thread_priority(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) ERROR_SYNTAX;
    const int n = getint(argv[0], 0, MAX_THREADS);
    const int priority = getint(argv[2], 1, MAX_PRIORITY);
    if (n == 0) main_priority = priority;
    if (n != 0 && !alive(threads[n])) error_throw_ex(kError, "Thread % is not running", n);
    if (threads[n]) threads[n]->priority = priority;
}

static void cmd_thread_size(const char *p) {
    static const int low[] = { STACK_MIN, LOCALS_MIN, NEST_MIN };
    static const int high[] = { STACK_MAX, LOCALS_MAX, NEST_MAX };
    getargs(&p, 5, DELIM_COMMA);
    if (argc == 0) ERROR_SYNTAX;
    int k = 0;
    for (int i = 0; i < argc; i++) {  // any may be left out: SIZE , 48
        if (*argv[i] == ',') {
            if (++k > 2) ERROR_SYNTAX;
        } else if (*argv[i]) {
            (void) getint(argv[i], low[k], high[k]);
        }
    }
}

void cmd_thread(void) {
#if defined(_WIN32)
    ERROR_NOT_SUPPORTED_ON_PLATFORM;
#endif
    thread_resume_statement();
    const char *p;
    if ((p = checkstring(cmdline, "YIELD"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        if (interrupt_running()) error_throw_ex(kError, "Invalid in an interrupt routine");
        if (count) ask = true;
    } else if ((p = checkstring(cmdline, "START"))) {
        cmd_thread_start(p);
    } else if ((p = checkstring(cmdline, "LOCK"))) {
        cmd_thread_lock(p);
    } else if ((p = checkstring(cmdline, "UNLOCK"))) {
        const int k = getint(p, 1, MAX_LOCKS);
        if (lock_owner[k] != thread_current + 1) error_throw_ex(kError, "Lock % is not held by this thread", k);
        lock_owner[k] = 0;
    } else if ((p = checkstring(cmdline, "HOLD"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        hold_count++;
        hold_by = thread_current;
    } else if ((p = checkstring(cmdline, "RELEASE"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        if (hold_count == 0) error_throw_ex(kError, "The threads are not held");
        hold_count--;
    } else if ((p = checkstring(cmdline, "WAIT"))) {
        cmd_thread_wait(p);
    } else if ((p = checkstring(cmdline, "LIST"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        char *text = (char *) GetTempMemory(sizeof(noted));
        describe(text, sizeof(noted));
        display_puts(text);
    } else if ((p = checkstring(cmdline, "EXIT"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        if (thread_current == 0) error_throw_ex(kError, "Not in a thread");
        exit_thread();
    } else if ((p = checkstring(cmdline, "STOP"))) {
        stop(getint(p, 1, MAX_THREADS));
    } else if ((p = checkstring(cmdline, "PAUSE"))) {
        Thread *t = named(p);
        t->paused = true;
        if (t == cur) ask = true;
    } else if ((p = checkstring(cmdline, "RESUME"))) {
        named(p)->paused = false;
        ask = true;  // its PAUSE may have ended meanwhile
    } else if ((p = checkstring(cmdline, "PRIORITY"))) {
        cmd_thread_priority(p);
    } else if ((p = checkstring(cmdline, "SLICE"))) {
        slice_ms = getint(p, 1, 100);
        if (cur) start_turn();
    } else if ((p = checkstring(cmdline, "SIZE"))) {
        cmd_thread_size(p);
    } else {
        ERROR_SYNTAX;
    }
}

/*********************************************************************************
 MM.INFO
**********************************************************************************/

/** 0 not running, 1 running or ready to, 2 in PAUSE, 3 paused, 4 waiting. */
static int state_of(int n) {
    if (n == 0) return 1;
    const Thread *t = threads[n];
    if (!alive(t)) return 0;
    return t->paused ? 3 : t->state == kSleep ? 2 : t->state == kWait ? 4 : 1;
}

bool thread_mminfo(const char *p) {
    const char *q;
    if (checkstring(p, "STACK FREE")) {
        const char here = 0;
        g_integer_rtn = cur && cur->stack ? &here - cur->stack : THREAD_STACK_SIZE;
    } else if (*p != '@' && !(p = checkstring(p, "THREAD"))) {
        return false;
    } else if (parse_is_end(p)) {
        g_integer_rtn = thread_current;
    } else if ((q = *p == '@' ? p + 1 : checkstring(p, "ARG"))) {
        const int n = (int) getinteger(q);
        if (!cur || n < 1 || n > cur->arg_count) error_throw_ex(kError, "Thread argument % does not exist", n);
        const ThreadArg *a = &cur->args[n - 1];
        g_rtn_type = a->type;
        if (a->type & T_INT) {
            g_integer_rtn = a->v.i;
        } else if (a->type & T_NBR) {
            g_float_rtn = a->v.f;
        } else {
            g_string_rtn = GetTempStrMemory();
            Mstrcpy(g_string_rtn, a->s);
        }
        return true;
    } else if ((q = checkstring(p, "LOCK"))) {
        g_integer_rtn = lock_owner[getint(q, 1, MAX_LOCKS)] - 1;
    } else if ((q = checkstring(p, "FREE"))) {
        if (!parse_is_end(q)) ERROR_SYNTAX;
        g_integer_rtn = FreeSpaceOnHeap();
    } else {
        g_integer_rtn = state_of(getint(p, 0, MAX_THREADS));
    }
    g_rtn_type = T_INT;
    return true;
}
