/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_array.h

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

#if !defined(MMBASIC_AUDIO_ARRAY_H)
#define MMBASIC_AUDIO_ARRAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUDIO_ARRAY_MIN_FREQUENCY  10.0
#define AUDIO_ARRAY_MAX_FREQUENCY  48000.0

/** The envelope of one side of PLAY SAMPLE. */
typedef struct {
    int attack_ms;
    int decay_ms;
    int sustain;  // 0 .. 100
    int release_ms;
} AudioEnvelope;

/**
 * Starts PLAY ARRAY.
 *
 * @param  left, right  16-bit samples, read while they play.
 * @param  start, end   The first sample and the one after the last.
 * @param  step         Samples of the array for each frame played.
 */
void audio_array_start(const int16_t *left, const int16_t *right, int64_t start, int64_t end,
                       double step);

/** The next frame of PLAY ARRAY, false when the array has ended. */
bool audio_array_frame(float frame[2]);

/** Whether what PLAY ARRAY or PLAY SAMPLE started last begins in this memory. */
bool audio_array_uses(const char *memory, size_t bytes);
bool audio_sample_uses(const char *memory, size_t bytes);

/**
 * Starts PLAY SAMPLE.
 *
 * @param  left, right  One cycle, a 16-bit sample in each element.
 * @param  length       Elements in the cycle.
 * @param  frequency    Of the cycle, for the left and the right side.
 * @param  envelope     For the left and the right side.
 * @param  rate         Frames played a second.
 */
void audio_sample_start(const int64_t *left, const int64_t *right, int length,
                        const float frequency[2], const AudioEnvelope envelope[2], int rate);

/** The next frame of PLAY SAMPLE, false when both envelopes have ended. */
bool audio_sample_frame(float frame[2]);

/** Sends both envelopes of PLAY SAMPLE to their release. */
void audio_sample_release(void);

#endif // #if !defined(MMBASIC_AUDIO_ARRAY_H)
