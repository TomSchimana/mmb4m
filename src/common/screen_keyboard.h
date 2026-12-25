/*-*****************************************************************************

MMBasic for Linux (MMB4L)

screen_keyboard.h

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

#if !defined(MMBASIC_SCREEN_KEYBOARD_H)
#define MMBASIC_SCREEN_KEYBOARD_H

#include <stdbool.h>

#include "graphics.h"
#include "mmresult.h"

/**
 * KEYBOARD ON: version 8's keyboard at the bottom of the screen, OPTION SCREEN KEYBOARD percent of it high,
 * typed on with the mouse or a touch screen. The text of the console stays above it.
 */

/** KEYBOARD ON and OFF, in a program or at the prompt. */
MmResult screen_keyboard_on(void);
void screen_keyboard_off(void);

/** KEYBOARD ON is in force in the program: MM.INFO$(KEYBOARD) of a PicoMite. */
bool screen_keyboard_is_programs(void);

/** A program starts: it has the whole screen. */
void screen_keyboard_run_start(void);

/** Before each prompt: there if OPTION SCREEN KEYBOARD is set and the prompt is on the screen. */
void screen_keyboard_prompt(void);

/** A surface has been cleared: a program's keyboard is gone with that, the prompt's is drawn again. */
void screen_keyboard_cleared(const MmSurface *surface);

/** MODE has made a new screen without it. */
void screen_keyboard_forget(void);

/** The surface is destroyed; another may get its id. */
void screen_keyboard_destroyed(const MmSurface *surface);

/** The height left for text: the whole of the surface, or the rows above the keyboard. */
int screen_keyboard_text_height(const MmSurface *surface);

/** A press or a release; whether it was the keyboard's. */
bool screen_keyboard_touch(bool down, int x, int y);

/** Looks at the second finger, for OPTION SCREEN KEYBOARD n, M. */
void screen_keyboard_poll(void);

#endif
