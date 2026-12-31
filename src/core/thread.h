/*-*****************************************************************************

MMBasic for Linux (MMB4L)

thread.h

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

#if !defined(MMB4L_THREAD_H)
#define MMB4L_THREAD_H

#include <stdbool.h>
#include <stdint.h>

// Threads of a BASIC program, THREAD START and the rest, as in Peter Mather's
// core/Thread.c. A thread is a SUB with a C stack of its own; the main program
// is thread 0. All run in the one thread of the operating system, and change
// over between two statements only, so nothing in C has to be re-entrant.

#define MAX_THREADS  16

// The local variables of thread n are at the levels from n * LEVELS_PER_THREAD.
#define LEVELS_PER_THREAD  1200

/** The number of the thread that runs, 0 for the main program. */
extern int thread_current;

/** Has the program threads ? Everything below does nothing without. */
extern bool thread_active;

/** After each statement: another thread runs if this one's turn is over. */
void thread_schedule(void);

/** PAUSE: the others run until 'until_ns', or sooner if none can; the caller looks again. */
void thread_sleep(int64_t until_ns);

/**
 * Keeps a copy of the statement that runs, for an interrupt routine to return
 * to: in IF ... THEN ... ELSE the statement itself is gone by then.
 */
const char *thread_keep_statement(void);

/** At the start of such a statement: when it is the copy, the program goes on after the original, true. */
bool thread_resume_statement(void);

/** As thread_sleep(), for a wait that takes no interrupt: INPUT (0), SYNC. */
void thread_poll(int64_t until_ns);

/** Notes that the running thread set up this interrupt routine. */
void thread_interrupt_own(const char *routine);

/** Is a page of WEB TRANSMIT PAGE in work, here or in a thread that waits for its turn ? */
bool thread_is_on_a_page(void);

/** Can this interrupt be taken now, by the running thread or the one it belongs to ? */
bool thread_interrupt_may(const char *routine);

/** Is it the running thread's ? If not, 'what' has been handed over: the routine, or what stands for the event. */
bool thread_interrupt_here(const char *routine, const char *what);

/** An interrupt another thread handed to this one, or NULL. */
const char *thread_interrupt_take(void);

/** The end of an interrupt routine. */
void thread_interrupt_done(void);

/** Error, if a thread other than the main program runs this command. */
void thread_main_only(void);

/** Error, if any thread runs beside the main program. */
void thread_none(void);

/** The program is ending: no other thread runs any more. */
void thread_stop_all(void);

/** MODE: what the running thread draws with now is every thread's. */
void thread_screen_reset(void);

/** An error or a break: writes down where each thread is. */
void thread_note_state(void);

/** Prints what thread_note_state() wrote down. */
void thread_show_state(void);

/** All threads end. From the main program's stack only. */
void thread_end_all(void);

/** MM.INFO(THREAD ...) and MM.INFO(STACK FREE); false if 'p' is neither. */
bool thread_mminfo(const char *p);

#endif // #if !defined(MMB4L_THREAD_H)
