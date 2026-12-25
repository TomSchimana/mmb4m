/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_bbc.c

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

// PLAY BBC SOUND and PLAY BBC ENVELOPE of version 8: the BBC Micro's SOUND and ENVELOPE, after
// Peter Mather's AudioBBC.c (PicoMite and CMM2). Called with the audio device locked, or from
// its callback.

#include <string.h>

#include "audio_bbc.h"
#include "utility.h"

#define BBC_CHANNELS    4
#define BBC_QUEUE_SIZE  16
#define BBC_ENVELOPES   16
#define BBC_MAX_LEVEL   126
#define BBC_RATE        44100
#define BBC_FOREVER     255
#define BBC_NO_REPEAT   0x80  // in T, of the pitch envelope

// One bit set: periodic noise sends it round the fifteen stages of the shift register, where
// all ones would never change.
#define BBC_NOISE_SEED  0x4000u

// Indices into an envelope.
enum { ENV_T = 0, ENV_PI1 = 1, ENV_PN1 = 4, ENV_AA = 7, ENV_AD, ENV_AS, ENV_AR, ENV_ALA, ENV_ALD };

typedef enum { kBbcAttack, kBbcDecay, kBbcSustain, kBbcRelease } BbcPhase;

typedef struct {
    int envelope;  // 0 for none
    int level;     // without an envelope
    int pitch;
    int duration;
    int sync;
} BbcNote;

typedef struct {
    BbcNote queue[BBC_QUEUE_SIZE];
    unsigned head, tail;
    bool active;
    BbcNote note;
    int remaining;  // of the duration in 100ths of a second, -1 without end
    int level;      // 0 .. BBC_MAX_LEVEL
    uint32_t phase;
    uint32_t step;  // of 'phase' for each frame
    int section;    // of the pitch envelope, 3 when it is done
    int steps_left; // in the section
    int pitch_offset;
    BbcPhase envelope_phase;
    int ticks;      // since the last step of the envelope
} BbcChannel;

static BbcChannel channels[BBC_CHANNELS];
static uint8_t envelopes[BBC_ENVELOPES + 1][BBC_ENVELOPE_SIZE];
static uint32_t noise_register = BBC_NOISE_SEED;
static unsigned noise_count;
static uint32_t noise_phase;  // for the noises that follow channel 1
static int tick_count;

// The top 16 bits of the phase's step for pitches 240 to 287 at 22050 Hz.
static const uint16_t pitch_steps[48] = {
    0x2D37, 0x2DDF, 0x2E8A, 0x2F37, 0x2FE7, 0x3099, 0x314E, 0x3206,
    0x32C0, 0x337D, 0x343D, 0x3500, 0x35C5, 0x368D, 0x3758, 0x3826,
    0x38F7, 0x39CB, 0x3AA3, 0x3B7D, 0x3C5B, 0x3D3B, 0x3E1F, 0x3F07,
    0x3FF1, 0x40DF, 0x41D1, 0x42C6, 0x43BF, 0x44BB, 0x45BB, 0x46BE,
    0x47C6, 0x48D1, 0x49E0, 0x4AF3, 0x4C0A, 0x4D26, 0x4E45, 0x4F68,
    0x5090, 0x51BC, 0x52EC, 0x5421, 0x555A, 0x5698, 0x57DB, 0x5922,
};

static bool is_waiting(const BbcChannel *c) {
    return c->head != c->tail;
}

static BbcNote *first_note(BbcChannel *c) {
    return &c->queue[c->head % BBC_QUEUE_SIZE];
}

static void set_step(BbcChannel *c) {
    const int pitch = max(0, min(255, c->note.pitch + c->pitch_offset));
    c->step = ((uint32_t) pitch_steps[pitch % 48] << 16) >> (6 - pitch / 48);
}

static void start_note(BbcChannel *c) {
    c->note = *first_note(c);
    c->head++;
    c->remaining = c->note.duration == BBC_FOREVER ? -1 : max(1, c->note.duration * 5);
    c->level = c->note.level;
    c->section = 0;
    c->steps_left = c->note.envelope ? envelopes[c->note.envelope][ENV_PN1] : 0;
    c->pitch_offset = 0;
    c->envelope_phase = kBbcAttack;
    c->ticks = 0;
    c->active = true;
    set_step(c);
    if (c == &channels[0]) {
        // The chip clears its shift register whenever the noise is set.
        noise_register = BBC_NOISE_SEED;
        noise_count = 0;
        noise_phase = 0;
    }
}

/** Channels idle with a note waiting that starts together with 'sync' others. */
static int count_sync(int sync) {
    int count = 0;
    for (int i = 0; i < BBC_CHANNELS; ++i) {
        BbcChannel *c = &channels[i];
        if (!c->active && is_waiting(c) && first_note(c)->sync == sync) count++;
    }
    return count;
}

static void start_waiting_notes(void) {
    for (int i = 0; i < BBC_CHANNELS; ++i) {
        BbcChannel *c = &channels[i];
        if (c->active || !is_waiting(c)) continue;
        const int sync = first_note(c)->sync;
        if (sync == 0) {
            start_note(c);
        } else if (count_sync(sync) > sync) {
            for (int j = 0; j < BBC_CHANNELS; ++j) {
                BbcChannel *other = &channels[j];
                if (!other->active && is_waiting(other) && first_note(other)->sync == sync) {
                    start_note(other);
                }
            }
        }
    }
}

static void step_pitch_envelope(BbcChannel *c, const uint8_t *e) {
    while (c->section < 3 && c->steps_left == 0) {
        c->section++;
        if (c->section < 3) {
            c->steps_left = e[ENV_PN1 + c->section];
        } else if (!(e[ENV_T] & BBC_NO_REPEAT) && (e[ENV_PN1] | e[ENV_PN1 + 1] | e[ENV_PN1 + 2])) {
            // Again from the start, unless no section has a step: that would never end.
            c->section = 0;
            c->steps_left = e[ENV_PN1];
            c->pitch_offset = 0;
        }
    }
    if (c->section < 3) {
        c->pitch_offset += (int8_t) e[ENV_PI1 + c->section];
        c->steps_left--;
        set_step(c);
    }
}

static void step_amplitude_envelope(BbcChannel *c, const uint8_t *e) {
    int level = c->level;
    switch (c->envelope_phase) {
        case kBbcAttack:
            level += (int8_t) e[ENV_AA];
            if (level >= e[ENV_ALA]) {
                level = e[ENV_ALA];
                c->envelope_phase = kBbcDecay;
            }
            break;
        case kBbcDecay:
            level += (int8_t) e[ENV_AD];
            if (level <= e[ENV_ALD]) {
                level = e[ENV_ALD];
                c->envelope_phase = kBbcSustain;
            }
            break;
        case kBbcSustain:
            level += (int8_t) e[ENV_AS];
            break;
        case kBbcRelease:
            level += (int8_t) e[ENV_AR];
            break;
    }
    c->level = max(0, min(BBC_MAX_LEVEL, level));
    if (c->envelope_phase == kBbcRelease && c->level == 0) c->active = false;
}

/** 100 times a second. */
static void tick(void) {
    for (int i = 0; i < BBC_CHANNELS; ++i) {
        BbcChannel *c = &channels[i];
        if (!c->active) continue;
        if (c->note.envelope) {
            const uint8_t *e = envelopes[c->note.envelope];
            if (++c->ticks >= max(1, e[ENV_T] & 0x7F)) {
                c->ticks = 0;
                step_pitch_envelope(c, e);
                step_amplitude_envelope(c, e);
            }
        }
        if (c->remaining > 0 && --c->remaining == 0) {
            if (c->note.envelope && c->envelope_phase != kBbcRelease) {
                c->envelope_phase = kBbcRelease;
            } else {
                c->active = false;
            }
        }
    }
    start_waiting_notes();
}

/** A square wave, its edges smoothed (polyBLEP) so that high notes do not beat with their aliases. */
static float tone_frame(BbcChannel *c) {
    c->phase += c->step;
    const uint32_t half = 0x80000000u;
    const float value = (c->phase & half) ? (float) c->level : (float) -c->level;

    // How far the nearest edge is; both halves of the wave begin and end with one.
    const uint32_t in_half = c->phase & (half - 1);
    const uint32_t distance = min(in_half, half - in_half);
    if (distance >= c->step) return value;
    const float t = 1.0f - (float) distance / (float) c->step;
    return value - value * t * t;
}

/**
 * Bits 0-1 of the pitch are the rate, 3 being that of channel 1, and bit 2 the kind:
 * periodic, a buzz, or white.
 */
static float noise_frame(BbcChannel *c) {
    bool advance;
    if ((c->note.pitch & 3) == 3) {
        if (channels[1].step == 0) return 0.0f;  // channel 1 had no pitch yet
        // Twice the step, as the register is clocked by each edge of the square wave.
        const uint32_t previous = noise_phase;
        noise_phase += channels[1].step << 1;
        advance = noise_phase < previous;
    } else {
        advance = ++noise_count >= (4u << (c->note.pitch & 3));
        if (advance) noise_count = 0;
    }
    if (advance) {
        const uint32_t bit = ((c->note.pitch & 4) ? noise_register ^ (noise_register >> 1)
                                                  : noise_register) & 1;
        noise_register = (noise_register >> 1) | (bit << 14);
    }
    return (noise_register & 1) ? (float) c->level : (float) -c->level;
}

bool audio_bbc_frame(float frame[2]) {
    tick_count += 100;
    if (tick_count >= BBC_RATE) {
        tick_count -= BBC_RATE;
        tick();
    }

    float mix = 0.0f;
    bool more = false;
    for (int i = 0; i < BBC_CHANNELS; ++i) {
        BbcChannel *c = &channels[i];
        if (c->active || is_waiting(c)) more = true;
        if (c->active && c->level > 0) mix += i == 0 ? noise_frame(c) : tone_frame(c);
    }
    frame[0] = frame[1] = mix / (BBC_CHANNELS * 128.0f);
    return more;
}

bool audio_bbc_queue(int channel, int amplitude, int pitch, int duration) {
    BbcChannel *c = &channels[channel & 3];
    if (channel & 0x10) {
        c->head = c->tail;
        c->active = false;
    }
    if (c->tail - c->head >= BBC_QUEUE_SIZE) return false;
    c->queue[c->tail % BBC_QUEUE_SIZE] = (BbcNote){
        .envelope = max(0, amplitude),
        .level = amplitude > 0 ? 0 : -amplitude * 8,
        .pitch = pitch,
        .duration = duration,
        .sync = (channel >> 8) & 3,
    };
    c->tail++;
    start_waiting_notes();
    return true;
}

int audio_bbc_free(int channel) {
    int least = BBC_QUEUE_SIZE;
    for (int i = 0; i < BBC_CHANNELS; ++i) {
        if (channel >= 0 && channel != i) continue;
        least = min(least, BBC_QUEUE_SIZE - (int) (channels[i].tail - channels[i].head));
    }
    return least;
}

void audio_bbc_envelope(int number, const uint8_t values[BBC_ENVELOPE_SIZE]) {
    memcpy(envelopes[number], values, BBC_ENVELOPE_SIZE);
}

void audio_bbc_reset(void) {
    for (int i = 0; i < BBC_CHANNELS; ++i) {
        // Channel 1 goes on setting the pitch of the noises that follow it.
        channels[i] = (BbcChannel){ .step = channels[i].step };
    }
    tick_count = 0;
}

void audio_bbc_clear(void) {
    memset(channels, 0, sizeof(channels));
    memset(envelopes, 0, sizeof(envelopes));
}
