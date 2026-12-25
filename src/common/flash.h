/*-*****************************************************************************

MMBasic for Linux (MMB4L)

flash.c

Copyright 2021-2022 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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

#if !defined(MMB4L_FLASH)
#define MMB4L_FLASH

#include "mmresult.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FLASH_NUM_SLOTS  3
#define FLASH_NUM_RAM_SLOTS  5
#define FLASH_NUM_IMAGE_SLOTS  (FLASH_NUM_SLOTS + FLASH_NUM_RAM_SLOTS)  // For an image or data.
#define FLASH_SLOT_SIZE  (256 * 1024)  // From 88K to 256K, by the board.

MmResult flash_init();
MmResult flash_term();
MmResult flash_get_addr(unsigned index, char **addr);

/**
 * The image FLASH LOAD IMAGE put into a slot: the PicoMite's 16 colours, two pixels in a byte, the
 * left one its low half, each row from a new byte on.
 *
 * @param  pixels  May be NULL.
 */
MmResult flash_get_image(unsigned index, int *width, int *height, const uint8_t **pixels);

/** Forgets the data in a slot. */
MmResult flash_erase(unsigned index);

/** The size of the data in a slot, 0 for none. */
int flash_data_size(unsigned index);

/**
 * Puts data into a slot. That of a flash slot is kept in the file flash1.bin and so on in
 * MMBasic's directory, where a board uses its flash; that of a RAM slot until MMBasic ends.
 */
MmResult flash_store(unsigned index, const void *data, size_t size);

/** Puts the bytes of a file into a slot. */
MmResult flash_disk_load(unsigned index, const char *filename, bool overwrite);

#endif // #if !defined(MMB4L_FLASH)
