/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_cpu.c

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

#include "../common/error.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/watchdog.h"
#include "../core/thread.h"
#include "cmd_pause.h"

// CPU RESTART starts MMBasic afresh, where a board resets its processor. What
// runs then is OPTION AUTORUN's to say, as there.
// CPU SLEEP s is a PAUSE of s seconds, as on the CMM2 V8.
// CPU SPEED sets a board's clock: not supported here.
void cmd_cpu(void) {
    const char *p;
    if ((p = checkstring(cmdline, "SLEEP"))) {
        if (pause_goes_on()) return;
        const MMFLOAT seconds = getnumber(p);
        if (seconds <= 0) error_throw_legacy("Invalid period");
        if (seconds > 9e9) ERROR_NUMBER_OUT_OF_BOUNDS;  // the nanoseconds in 64 bits
        pause_for_ns((int64_t) (seconds * 1000000000.0));
    } else if ((p = checkstring(cmdline, "RESTART"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        watchdog_restart(kStartRestart);
    } else {
        ERROR_NOT_SUPPORTED_ON_PLATFORM;
    }
}
