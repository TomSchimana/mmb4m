/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_array.c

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

// PLAY ARRAY and PLAY SAMPLE of version 8, after Peter Mather's Audio.c (PicoMite and CMM2).
// Called with the audio device locked, or from its callback.

#include "audio_array.h"
#include "audio_tables.h"
#include "utility.h"

typedef enum { kEnvIdle, kEnvAttack, kEnvDecay, kEnvSustain, kEnvRelease } EnvelopePhase;

typedef struct {
    const int16_t *data[2];
    int64_t end;
    double pos;
    double step;
} ArrayState;

typedef struct {
    const int64_t *data[2];
    int length;
    double pos[2];
    double step[2];
    EnvelopePhase phase[2];
    double level[2];  // 0.0 .. 1.0
    double attack[2], decay[2], sustain[2], release[2];
} SampleState;

static ArrayState array;
static SampleState sample;

void audio_array_start(const int16_t *left, const int16_t *right, int64_t start, int64_t end,
                       double step) {
    array = (ArrayState){ .data = { left, right }, .end = end, .pos = (double) start, .step = step };
}

// The devices repeat each sample a whole number of times and set their clock to match. Here the
// clock is fixed, so a frame is the mean of the samples it covers; at 44100 Hz and its whole
// fractions that is the sample itself.
bool audio_array_frame(float frame[2]) {
    frame[0] = frame[1] = 0.0f;
    if (array.pos >= (double) array.end) return false;

    const double to = array.pos + array.step;
    double sum[2] = { 0.0, 0.0 };
    for (int64_t i = (int64_t) array.pos; i < array.end && (double) i < to; ++i) {
        const double part = min(to, (double) (i + 1)) - max(array.pos, (double) i);
        sum[0] += part * array.data[0][i];
        sum[1] += part * array.data[1][i];
    }
    frame[0] = (float) (sum[0] / array.step / 32768.0);
    frame[1] = (float) (sum[1] / array.step / 32768.0);
    array.pos = to;
    return true;
}

/** What a level changes by in each frame to cover 'distance' in 'ms'. */
static double level_step(double distance, int ms, int rate) {
    return ms > 0 ? distance / ((double) ms * rate / 1000.0) : 1.0;
}

static bool is_in(const void *data, const char *memory, size_t bytes) {
    return (const char *) data >= memory && (const char *) data < memory + bytes;
}

bool audio_array_uses(const char *memory, size_t bytes) {
    return is_in(array.data[0], memory, bytes) || is_in(array.data[1], memory, bytes);
}

bool audio_sample_uses(const char *memory, size_t bytes) {
    return is_in(sample.data[0], memory, bytes) || is_in(sample.data[1], memory, bytes);
}

void audio_sample_start(const int64_t *left, const int64_t *right, int length,
                        const float frequency[2], const AudioEnvelope envelope[2], int rate) {
    sample = (SampleState){ .data = { left, right }, .length = length };
    for (int c = 0; c < 2; ++c) {
        const AudioEnvelope *e = &envelope[c];
        sample.step[c] = (double) length * frequency[c] / rate;
        sample.sustain[c] = e->sustain == 0 ? 0.0 : min(1.0, mapping[e->sustain] / 2000.0);
        sample.attack[c] = level_step(1.0, e->attack_ms, rate);
        sample.decay[c] = level_step(1.0 - sample.sustain[c], e->decay_ms, rate);
        sample.release[c] = e->sustain == 0 ? 1.0
                                            : level_step(sample.sustain[c], e->release_ms, rate);
        sample.phase[c] = kEnvAttack;
    }
}

static void envelope_tick(int c) {
    double *level = &sample.level[c];
    switch (sample.phase[c]) {
        case kEnvAttack:
            *level += sample.attack[c];
            if (*level >= 1.0) {
                *level = 1.0;
                sample.phase[c] = kEnvDecay;
            }
            break;
        case kEnvDecay:
            *level -= sample.decay[c];
            if (*level <= sample.sustain[c]) {
                *level = sample.sustain[c];
                sample.phase[c] = *level > 0.0 ? kEnvSustain : kEnvIdle;
            }
            break;
        case kEnvRelease:
            *level -= sample.release[c];
            if (*level <= 0.0) {
                *level = 0.0;
                sample.phase[c] = kEnvIdle;
            }
            break;
        default:
            break;
    }
}

bool audio_sample_frame(float frame[2]) {
    frame[0] = frame[1] = 0.0f;
    if (sample.phase[0] == kEnvIdle && sample.phase[1] == kEnvIdle) return false;

    for (int c = 0; c < 2; ++c) {
        // The low 16 bits of the element are the sample.
        const int16_t value = (int16_t) sample.data[c][(int) sample.pos[c]];
        frame[c] = (float) (value / 32768.0 * sample.level[c]);
        sample.pos[c] += sample.step[c];
        while (sample.pos[c] >= sample.length) sample.pos[c] -= sample.length;
        envelope_tick(c);
    }
    return true;
}

void audio_sample_release(void) {
    sample.phase[0] = sample.phase[1] = kEnvRelease;
}
