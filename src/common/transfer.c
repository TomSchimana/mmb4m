/*-*****************************************************************************

MMBasic for Linux (MMB4L)

transfer.c

Copyright 2021-2026 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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

#include <stdio.h>

#include <SDL.h>

#include "console.h"
#include "events.h"
#include "keybuf.h"
#include "mmb4l.h"
#include "mmtime.h"
#include "transfer.h"

void transfer_begin(void) {
    fflush(stdout);
    keybuf_set_binary(true);
    console_set_binary(true);
}

void transfer_end(void) {
    fflush(stdout);
    console_set_binary(false);
    keybuf_set_binary(false);
    keybuf_clear();
}

int transfer_getc(int64_t timeout_us) {
    static int64_t next_pump_ns = 0;
    const int64_t end_ns = mmtime_now_ns() + timeout_us * 1000;
    for (;;) {
        const int64_t now_ns = mmtime_now_ns();
        if (now_ns >= next_pump_ns) {
            events_pump();  // the window stays alive and can be closed
            next_pump_ns = now_ns + MILLISECONDS_TO_NANOSECONDS(20);
        }
        if (SDL_AtomicGet(&MMAbort)) return -1;
        const int ch = keybuf_getc_binary();
        if (ch != -1) return ch;
        if (now_ns >= end_ns || keybuf_exhausted()) return -1;
        SDL_Delay(1);
    }
}

void transfer_write(const void *buf, size_t sz) {
    (void) fwrite(buf, 1, sz, stdout);
    (void) fflush(stdout);
}
