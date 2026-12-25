/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_bbc.h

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

#if !defined(MMBASIC_AUDIO_BBC_H)
#define MMBASIC_AUDIO_BBC_H

#include <stdbool.h>
#include <stdint.h>

/** Values of an envelope after its number: T, PI1-3, PN1-3, AA, AD, AS, AR, ALA, ALD. */
#define BBC_ENVELOPE_SIZE  13

/**
 * Queues a note of PLAY BBC SOUND.
 *
 * @param  channel    Bits 0-1 the channel, &H10 empties its queue and stops its note first,
 *                    &H100 to &H300 the number of other channels to start together with.
 * @param  amplitude  -15 .. 0 a volume, 1 .. 16 an envelope.
 * @param  pitch      0 .. 255 in quarter semitones, 89 is 440 Hz.
 * @param  duration   In 20ths of a second, 255 without end.
 * @return            false if the queue is full.
 */
bool audio_bbc_queue(int channel, int amplitude, int pitch, int duration);

/** Free places in the queue of a channel, or of the fullest (-1). */
int audio_bbc_free(int channel);

/** Defines envelope 1 .. 16. */
void audio_bbc_envelope(int number, const uint8_t values[BBC_ENVELOPE_SIZE]);

/** Silences all channels and empties their queues; the envelopes stay. */
void audio_bbc_reset(void);

/** Forgets the envelopes too. */
void audio_bbc_clear(void);

/** The next frame at 44100 Hz, false when nothing plays and nothing waits. */
bool audio_bbc_frame(float frame[2]);

#endif // #if !defined(MMBASIC_AUDIO_BBC_H)
