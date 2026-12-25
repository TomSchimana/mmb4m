/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_opl_chip.h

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

#if !defined(MMBASIC_AUDIO_OPL_CHIP_H)
#define MMBASIC_AUDIO_OPL_CHIP_H

#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

/** An OPL3 (Yamaha YMF262) heard at 44100 Hz. */
typedef struct OplChip OplChip;

/** @return  NULL if there is no memory. */
OplChip *opl_chip_create(void);

void opl_chip_free(OplChip *chip);

/** Every register back to its reset value, which silences the chip. */
void opl_chip_reset(OplChip *chip);

/** Writes a register, 0 .. &H1FF, from &H100 on the second bank. */
void opl_chip_write(OplChip *chip, int reg, int value);

/** The next frame, 16-bit values. */
void opl_chip_frame(OplChip *chip, float frame[2]);

#if defined(__cplusplus)
}
#endif

#endif // #if !defined(MMBASIC_AUDIO_OPL_CHIP_H)
