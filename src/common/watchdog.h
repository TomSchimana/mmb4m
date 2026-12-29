/*-*****************************************************************************

MMBasic for Linux (MMB4L)

watchdog.h

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.
Copyright 2026 Thomas Schimana.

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

#if !defined(MMB4L_WATCHDOG_H)
#define MMB4L_WATCHDOG_H

#include <stdbool.h>
#include <stdint.h>

#include "mmtime.h"

/** What MMBasic was last started by, for MM.INFO(BOOT), MM.INFO(RESET) and MM.WATCHDOG. */
typedef enum { kStartPowerOn, kStartRestart, kStartWatchdog } StartCause;

/** When WATCHDOG restarts MMBasic, on mmtime_now_ns()'s clock; 0: it is off. */
extern int64_t watchdog_deadline_ns;

/** Starts MMBasic afresh by a jump to the main loop, as CPU RESTART does. */
void watchdog_restart(StartCause cause) __attribute__((noreturn));

/** Restarts MMBasic if the time WATCHDOG gave is up. Called after every statement. */
static inline void watchdog_check(void) {
    if (watchdog_deadline_ns && mmtime_now_ns() >= watchdog_deadline_ns) {
        watchdog_restart(kStartWatchdog);
    }
}

/** WATCHDOG timeout, in milliseconds; 0 turns it off. */
void watchdog_set(int64_t timeout_ms);

/** The program has ended: MM.WATCHDOG is 0 from now on. */
void watchdog_program_end(void);

/** Was MMBasic restarted by WATCHDOG, and has no program ended since? */
bool watchdog_fired(void);

StartCause watchdog_start_cause(void);

/** Notes a restart that the main loop makes itself, for ON ERROR RESTART. */
void watchdog_note_start(StartCause cause);

/** MM.INFO(RESET), the CMM2's words. It can be read once. */
const char *watchdog_read_reset(void);

#endif
