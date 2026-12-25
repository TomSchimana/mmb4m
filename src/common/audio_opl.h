/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_opl.h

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

#if !defined(MMBASIC_AUDIO_OPL_H)
#define MMBASIC_AUDIO_OPL_H

#include <stdbool.h>
#include <stdint.h>

#include "mmresult.h"

typedef enum {
    kOplRegisters,  // PLAY OPL
    kOplFile,       // PLAY OPL file$
    kOplMidi,       // PLAY MIDI
    kOplMidiFile,   // PLAY MIDIFILE
    kOplMidiTest    // PLAY MIDI TEST
} OplMode;

/**
 * Starts the synthesizer; audio_opl_stop() has to be called before the next start.
 *
 * @param  filename  For kOplFile and kOplMidiFile, NULL for the others.
 */
MmResult audio_opl_start(OplMode mode, const char *filename);

/** Frees everything. */
void audio_opl_stop(void);

/** What is on; only between audio_opl_start() and audio_opl_stop(). */
OplMode audio_opl_mode(void);

/** Whether MIDI is on, not an OPL file or register writes. */
bool audio_opl_is_midi(void);

/** Every register back to its reset value. */
void audio_opl_reset(void);

/** Writes a register, 0 .. &H1FF. */
void audio_opl_write(int reg, int value);

/** Plays a MIDI channel message, status &H80 .. &HEF. */
void audio_opl_midi_event(int status, int data1, int data2);

/** The next frame at 44100 Hz, false when a file has ended. */
bool audio_opl_frame(float frame[2]);

/** Sounds 'voices' (0 .. 18) without playing them. @return  the time it took in ns, -1 without memory. */
int64_t audio_opl_time(int num_frames, int voices);

#endif // #if !defined(MMBASIC_AUDIO_OPL_H)
