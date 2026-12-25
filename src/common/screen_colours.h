/*-*****************************************************************************

MMBasic for Linux (MMB4L)

screen_colours.h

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

#if !defined(MMB4L_SCREEN_COLOURS_H)
#define MMB4L_SCREEN_COLOURS_H

#include <stdbool.h>
#include <stdint.h>

#include "mmcolour.h"

/**
 * What the screen shows in place of the colours drawn: MAP's palette and TILE's colours.
 * Surfaces keep the colours drawn, PIXEL( and SAVE IMAGE see those.
 */

typedef enum {
    kPaletteNone = 0,
    kPalette16,   // the PicoMite's 16 colours, RGB121
    kPalette256,  // 256 colours, RGB332
} PaletteKind;

/** No colour mapped and no tile coloured. */
void screen_colours_reset(void);

/** The default colour of a number of a palette. */
MmGraphicsColour screen_colours_default(PaletteKind kind, int n);

/** MAP(n) = colour: shown from the next screen_colours_commit(). */
void screen_colours_map(PaletteKind kind, int n, MmGraphicsColour colour);

/** MAP SET. */
void screen_colours_commit(void);

/** MAP RESET. */
void screen_colours_map_reset(void);

/** Sets the height of the tiles, which are 8 wide, and forgets their colours. */
void screen_colours_tile_height(int height);

int screen_colours_get_tile_height(void);

/**
 * Colours a rectangle of tiles: what is drawn on them in a colour other than black shows
 * in 'fg', what is black in 'bg'. -1 leaves that one as it is.
 */
void screen_colours_tile(int x, int y, int w, int h, int64_t fg, int64_t bg);

/** Forgets the colours of the tiles. */
void screen_colours_tiles_reset(void);

/** The colour a pixel of this one shows in on its tile. */
MmGraphicsColour screen_colours_on_tile(int x, int y, MmGraphicsColour colour);

/** The pixels to show for a screen's pixels: themselves while nothing is mapped. */
const uint32_t *screen_colours_apply(const uint32_t *pixels, int width, int height);

#endif
