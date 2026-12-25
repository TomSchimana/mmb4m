/*-*****************************************************************************

MMBasic for Linux (MMB4L)

pointer.h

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

#if !defined(MMBASIC_POINTER_H)
#define MMBASIC_POINTER_H

#include <stdbool.h>
#include <stdint.h>

#include "graphics.h"
#include "mmresult.h"

/** GUI CURSOR's shapes. */
#define POINTER_ARROW   0
#define POINTER_CROSS   1
#define POINTER_LOADED  2

/**
 * GUI CURSOR: a pointer the window shows over what is drawn, which it never changes. And what
 * presses there: the mouse's left button or GUI CLICK, with the gestures made of the presses.
 */
typedef struct {
    int last_x;  // where the last press ended, -1 before the first
    int last_y;
    int swipe;     // 1 left, 2 right, 3 up, 4 down
    bool tap;
    bool double_tap;
    bool hold;
    int pinch;     // 1 apart, 2 together
    int rotate;    // 1 clockwise, 2 anticlockwise
    bool two_tap;
} PointerEvents;

extern PointerEvents pointer_events;

/** For a new program: arrow, white, top left, off, and nothing pressed. */
void pointer_reset(void);

/** A program has ended: the pointer it had turned on goes. */
void pointer_program_end(void);

/** MODE: on the CMM2 the pointer goes; its point is on the new screen. */
void pointer_mode_changed(int width, int height);

/** The pointer's shape, POINTER_LOADED only after pointer_load(). */
int pointer_shape(void);
bool pointer_is_loaded(void);
bool pointer_is_on(void);

void pointer_on(int shape, int x, int y);
void pointer_off(void);
void pointer_hide(bool hide);
void pointer_colour(MmGraphicsColour colour);
void pointer_link(bool link);

/** GUI CURSOR LOAD: a file like a sprite's, with the active point in its first line. */
MmResult pointer_load(const char *filename);

/** The window it is in, or, not being on, the one GUI CURSOR ON would show it in; NULL if none. */
MmSurface *pointer_screen(void);

/** The pointer's active point; with a link to the mouse, the mouse goes there too. */
void pointer_move_to(int x, int y);
void pointer_position(int *x, int *y);

/** GUI CLICK's button. */
void pointer_click(bool down);

/** Whether the mouse's left button or GUI CLICK's is down. */
bool pointer_is_down(void);

/** Whether the last press was GUI CLICK's and not the mouse's. */
bool pointer_is_emulated(void);

/** A press or a release, for the GUI controls. */
typedef struct {
    bool down;
    int x;
    int y;
} PointerTouch;

/** The next one since pointer_forget_touches(), false if there is none. */
bool pointer_next_touch(PointerTouch *touch);
void pointer_forget_touches(void);

/** Where the press is now, false without one. */
bool pointer_touch_position(int *x, int *y);

/** Looks at the button and how long it has been held. */
void pointer_update(void);

/** A finger more on a touch screen, or one is about to lift. */
void pointer_fingers_changed(void);
void pointer_fingers_lifting(int finger);

/** Has the window redrawn if the pointer is not where it was last shown. */
void pointer_refresh(void);

/** Draws the pointer over what the renderer of a window holds. */
void pointer_render(const MmSurface *window);

#endif
