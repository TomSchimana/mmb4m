/*-*****************************************************************************

MMBasic for Linux (MMB4L)

watchdog.c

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

#include <setjmp.h>

#include "mmb4l.h"
#include "watchdog.h"
#include "../core/MMBasic.h"

int64_t watchdog_deadline_ns = 0;

static StartCause start_cause = kStartPowerOn;
static bool fired = false;
static bool reset_read = false;

void watchdog_set(int64_t timeout_ms) {
    watchdog_deadline_ns = timeout_ms
            ? mmtime_now_ns() + MILLISECONDS_TO_NANOSECONDS(timeout_ms) : 0;
}

void watchdog_note_start(StartCause cause) {
    watchdog_deadline_ns = 0;
    start_cause = cause;
    fired = cause == kStartWatchdog;
    reset_read = false;
}

void watchdog_restart(StartCause cause) {
    watchdog_note_start(cause);
    longjmp(mark, JMP_RESTART);
}

void watchdog_program_end(void) {
    watchdog_deadline_ns = 0;  // as on the PicoMite, whatever ended it
    fired = false;
}

bool watchdog_fired(void) {
    return fired;
}

StartCause watchdog_start_cause(void) {
    return start_cause;
}

const char *watchdog_read_reset(void) {
    if (reset_read) return "";
    reset_read = true;
    return start_cause == kStartPowerOn ? "Power-On" : "Software";
}
