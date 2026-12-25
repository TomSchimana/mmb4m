/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_getscanline.c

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

#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/mmtime.h"
#include "../core/thread.h"

static const int64_t frame_ns = SECONDS_TO_NANOSECONDS(1) / 60;

// Until GETSCANLINE next is past the last line that is seen, as PAGE COPY ..., B and FRAMEBUFFER WAIT do.
void frame_wait(void) {
    const int64_t blanking = frame_ns * 480 / 525;
    const int64_t now = mmtime_now_ns();
    const int64_t end = now - (now - blanking) % frame_ns + frame_ns;
    while (mmtime_now_ns() < end) {
        perform_background_tasks();
        thread_poll(end);
        mmtime_sleep_ns(MICROSECONDS_TO_NANOSECONDS(50));
    }
}

// GETSCANLINE: the line the screen is at. A window has no beam, so it is worked out from the time:
// 60 pictures a second, each with 525 lines for 480 that are seen, as VGA's 640x480 has them.
// The PicoMite counts the lines of the 480, the others those of the mode.
void fun_getscanline(void) {
    const bool picomite = !mmb_features.has_cmd_page
            && mmb_features.graphics_type == kGraphicsTypePicomiteVga;
    const int height = !picomite && graphics_current ? graphics_current->height : 480;
    g_integer_rtn = (mmtime_now_ns() % frame_ns) * (height * 525 / 480) / frame_ns;
    g_rtn_type = T_INT;
}
