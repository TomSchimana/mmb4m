/*-*****************************************************************************

MMBasic for Linux (MMB4L)

mouse.h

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

#if !defined(MMBASIC_MOUSE_H)
#define MMBASIC_MOUSE_H

#include <stdbool.h>
#include <stdint.h>

#include "graphics.h"
#include "mmresult.h"

/** The computer's mouse is the channel of a USB mouse on the PicoMite and the CMM2. */
#define MOUSE_CHANNEL  2

#define MOUSE_BUTTON_LEFT    0x01
#define MOUSE_BUTTON_RIGHT   0x02
#define MOUSE_BUTTON_MIDDLE  0x04

#define MOUSE_MAX_FINGERS  10

typedef struct {
    MmSurfaceId window;  // the window it was last in, GRAPHICS_NONE before that
    int x;               // in the pixels of the window
    int y;               // from the top, whatever OPTION Y_AXIS says, as on the CMM2
    int wheel;
    unsigned buttons;
} MouseState;

typedef struct {
    bool down;
    int x;
    int y;
} MouseFinger;

extern MouseState mouse_state;

/** The fingers on a touch screen; the first is the mouse's left button as well. */
extern MouseFinger mouse_fingers[MOUSE_MAX_FINGERS];

/** For a new program: no interrupts are armed any more, by interrupt_clear(). */
void mouse_reset(void);

/** The window the mouse is in, else the one drawn to, else the first; NULL if there is none. */
MmSurface *mouse_screen(void);

/** The window drawn to, where a program puts the mouse, else mouse_screen(). */
MmSurface *mouse_write_screen(void);

/** Puts the mouse at x, y of a window, which may be NULL; the computer's pointer stays. */
void mouse_set_point(const MmSurface *screen, int x, int y);

/** The same, and the computer's pointer with it when it is in the window. */
void mouse_move_to(const MmSurface *screen, int x, int y);

/** A new screen: the mouse is at its centre. */
void mouse_centre(int width, int height);

/** Whether the left button was double clicked, once. */
bool mouse_double_click(void);

/** A window is closed: its mouse buttons and fingers are up. */
void mouse_window_closed(MmSurfaceId window);

// What the mouse and the touch screen report, the position in the pixels of the window.
void mouse_on_motion(MmSurfaceId window, int x, int y, unsigned buttons);
void mouse_on_button(MmSurfaceId window, int x, int y, unsigned button, bool down, uint32_t now_ms);
void mouse_on_wheel(int clicks);
void mouse_on_finger(int64_t finger_id, int x, int y, bool down);

#endif
