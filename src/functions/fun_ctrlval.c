/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_ctrlval.c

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

#include <string.h>

#include "../common/error.h"
#include "../common/gui.h"
#include "../common/interrupt.h"
#include "../common/mmb4l.h"
#include "../common/mmtime.h"
#include "../common/mouse.h"
#include "../common/pointer.h"
#include "../common/utility.h"
#include "../core/commandtbl.h"
#include "../core/thread.h"

/** CTRLVAL(#ref) */
void fun_ctrlval(void) {
    getargs(&ep, 1, DELIM_COMMA);
    if (argc != 1) ERROR_ARGUMENT_COUNT;
    if (*argv[0] == '#') argv[0]++;
    const int n = getint(argv[0], 1, GUI_MAX_CONTROLS);
    const GuiControl *c = gui_control(n);
    if (!c) {
        error_throw_ex(kError, "Control #% does not exist", n);
        return;
    }
    switch (c->type) {
        case kGuiTextbox:
        case kGuiFormatbox:
        case kGuiDisplaybox:
        case kGuiCaption: {
            // While it is typed the text is still the one before; "##..." is only shown.
            const char *text = n == gui_open_ref ? gui_open_text : c->text;
            const bool is_typed = c->type == kGuiTextbox || c->type == kGuiFormatbox;
            sret = GetTempStrMemory();
            if (!is_typed || strncmp(text, "##", 2) != 0) strcpy(sret, text);
            CtoM(sret);
            targ = T_STR;
            break;
        }
        default:
            fret = c->value;
            targ = T_NBR;
            break;
    }
}

/** Runs the interrupt routines that are due, from within an expression. */
static void run_interrupts(void) {
    char program[4] = { 0 };  // a statement that does nothing
    char *p = program;
    commandtbl_encode(&p, cmdENDIF);
    const char *next_cache = nextstmt;
    const char *cmdline_cache = cmdline;
    const CommandToken cmdtoken_cache = cmdtoken;
    LocalIndex++;  // keeps the temporary memory of the expression
    ExecuteProgram(program);
    LocalIndex--;
    cmdline = cmdline_cache;
    cmdtoken = cmdtoken_cache;
    nextstmt = next_cache;
    TempMemoryIsChanged = true;
    mmtime_sleep_ns(MILLISECONDS_TO_NANOSECONDS(1));
}

/** The button of the message at a point, -1 for none. */
static int message_button_at(const GuiMessage *m, int x, int y) {
    if (y < m->button_y1 || y > m->button_y2) return -1;
    for (int i = 0; i < m->num_buttons; ++i) {
        if (x >= m->button_x[i] && x <= m->button_x[i] + m->button_width) return i;
    }
    return -1;
}

/** MSGBOX(message$, button$ [, button$ [, button$ [, button$]]]) */
void fun_msgbox(void) {
    thread_main_only();
    if (pointer_is_emulated()) {
        error_throw_ex(kError, "MsgBox needs a real touch or mouse - cursor cannot be steered while"
                               " MsgBox is open");
    }
    getargs(&ep, 9, DELIM_COMMA);
    if (argc < 3 || !(argc & 1)) ERROR_ARGUMENT_COUNT;
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);
    gui_start();

    GuiMessage *m = GetTempMemory(sizeof(GuiMessage));
    const char *p = getCstring(argv[0]);
    const int max_lines = sizeof(m->lines) / sizeof(m->lines[0]);
    while (m->num_lines < max_lines) {
        const size_t length = strcspn(p, "~");
        memcpy(m->lines[m->num_lines++], p, length);
        p += length;
        if (!*p++) break;
    }
    m->num_buttons = (argc - 1) / 2;
    for (int i = 0; i < m->num_buttons; ++i) strcpy(m->buttons[i], getCstring(argv[i * 2 + 2]));

    // A press that goes on does not count, for ten seconds.
    const int64_t until_ns = mmtime_now_ns() + SECONDS_TO_NANOSECONDS(10);
    do {
        run_interrupts();
    } while (pointer_is_down() && mmtime_now_ns() < until_ns);

    const MmSurfaceId surface = graphics_current ? graphics_current->id : GRAPHICS_NONE;
    ON_FAILURE_ERROR(gui_message_draw(m));
    int button = -1;
    while (button < 0) {
        run_interrupts();
        if (!graphics_surface_exists(surface)) {
            gui_cover_all(false);
            error_throw(kGraphicsInvalidWriteSurface);
        }
        int x, y;
        if (pointer_touch_position(&x, &y) && gui_is_mouse_on(&graphics_surfaces[surface])) {
            button = message_button_at(m, x, y);
        }
    }
    gui_message_press(m, button);
    while (pointer_is_down()) run_interrupts();
    gui_message_erase(m);
    iret = button + 1;
    targ = T_INT;
}
