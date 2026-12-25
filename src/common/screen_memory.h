/*-*****************************************************************************

MMBasic for Linux (MMB4L)

screen_memory.h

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

#if !defined(MMB4L_SCREEN_MEMORY_H)
#define MMB4L_SCREEN_MEMORY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "graphics.h"

/**
 * The memory of a simulated device's screen as programs know it: the bytes at MM.INFO(WRITEBUFF)
 * and MM.INFO(PAGE ADDRESS n), with 1, 4, 8, 12, 16 or 32 bits for a pixel as in the screen's mode.
 *
 * The surfaces here have 32 bits for a pixel, so these addresses are none of this computer's, and
 * PEEK, POKE, MEMORY, LOAD DATA and SAVE DATA go through the functions below.
 */

/** The address of a surface's first pixel, 0 where the device has none. */
uintptr_t screen_memory_address(MmSurfaceId id);

/** Reads or writes n bytes at an address, of the screen or of this computer. */
void memory_read(void *to, uintptr_t from, size_t n);
void memory_write(uintptr_t to, const void *from, size_t n);

/** Whether an address is one of the screen's. */
bool screen_memory_has(uintptr_t address);

#endif
