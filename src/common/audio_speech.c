/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_speech.c

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.
Copyright 2026 Thomas Schimana.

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

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_speech.h"
#include "file.h"
#include "error.h"
#include "interrupt.h"
#include "path.h"
#include "../third_party/picotts/resample.h"
#include "../third_party/picotts/speech.h"

/**
 * The speech that is made ahead, 1.5 s: a long sentence keeps the engine busy
 * for 10000 steps, 25 ms on a Mac, before its first sample. In one callback it
 * gets this many steps, a few ms.
 */
#define RING_SIZE      65536u
#define STEPS_AT_ONCE  1500
#define MOST_SAMPLES   ((SPEECH_STEP + RESAMPLE_TAPS) * RESAMPLE_MAX)  // of one step

typedef struct SpeechText {
    struct SpeechText *next;
    const speech_voice *voice;
    speech_style style;
    const char *interrupt;
    bool made;
    uint32_t end;  // speech_put when its last sample was in the ring
    size_t length;
    char *text;
} SpeechText;

static SpeechText *speech_first, *speech_last;
static SpeechText *heard_first, *heard_last;  // heard, but their interrupts are not fired yet
static SpeechText *speech_making;        // the one the engine is at, or NULL
static const speech_voice *speech_voice_now;   // for the texts that follow; NULL: the first there is
static speech_style speech_style_now = { 100, 100, 100 };
static const speech_voice *speech_loaded;
static void *speech_memory;

static int16_t speech_ring[RING_SIZE];
static uint32_t speech_put, speech_got;  // counts, which wrap
static int speech_rate;

/** Found once, before the first text is taken: the audio callback reads it too. */
const char *audio_speech_folder(void) {
    static char folder[PATH_MAX];
    if (*folder) return folder;
    if (FAILED(file_get_config_dir(folder, sizeof(folder)))
            || FAILED(file_append_path(folder, "tts/", sizeof(folder)))) {
        folder[0] = '\0';
    }
    return folder;
}

bool audio_speech_is_there(const speech_voice *voice) {
    const char *files[2] = { voice->ta, voice->sg };
    for (int i = 0; i < 2; ++i) {
        char path[PATH_MAX];
        const int n = snprintf(path, sizeof(path), "%s%s", audio_speech_folder(), files[i]);
        if (n < 0 || n >= (int) sizeof(path) || !path_is_regular(path)) return false;
    }
    return true;
}

static const speech_voice *first_voice(void) {
    for (int i = 0; i < speech_nvoices; ++i) {
        if (audio_speech_is_there(&speech_voices[i])) return &speech_voices[i];
    }
    return NULL;
}

bool audio_speech_any(void) {
    return first_voice() != NULL;
}

/** In the audio callback too, so it leaves the error message to its caller. */
static bool load_voice(const speech_voice *voice) {
    if (voice == speech_loaded) return true;
    speech_loaded = NULL;
    if (!speech_memory) speech_memory = malloc(SPEECH_MEMORY);
    if (!speech_memory
            || speech_open(voice, audio_speech_folder(), speech_memory, SPEECH_MEMORY)) {
        return false;
    }
    speech_loaded = voice;
    return true;
}

static MmResult load_error(void) {
    return speech_memory ? mmresult_ex(kError, "%s", speech_error()) : kOutOfMemory;
}

MmResult audio_speech_set_voice(const char *name, int speed, int pitch) {
    const speech_voice *voice = name && *name ? speech_find(name)
            : speech_voice_now ? speech_voice_now : first_voice();
    if (!voice && name && *name) {
        return mmresult_ex(kError, "There is no such voice, only gb, us, de, fr, es and it");
    }
    if (!voice) {
        return mmresult_ex(kFileNotFound, "No voices in %s, see mmbasic --help voices",
                           audio_speech_folder());
    }
    if (!audio_speech_is_there(voice)) {
        return mmresult_ex(kFileNotFound, "Voice %s needs %s and %s in %s", voice->country, voice->ta,
                           voice->sg, audio_speech_folder());
    }
    // While another voice speaks, this one is loaded when its turn comes.
    if (!speech_making && !load_voice(voice)) return load_error();
    speech_voice_now = voice;
    speech_style_now.speed = speed;
    speech_style_now.pitch = pitch;
    return kOk;
}

MmResult audio_speech_add(const char *text, size_t length, const char *interrupt) {
    if (!speech_voice_now) ON_FAILURE_RETURN(audio_speech_set_voice(NULL, 100, 100));
    if (!speech_making && !load_voice(speech_voice_now)) return load_error();
    SpeechText *item = calloc(1, sizeof(*item));
    if (item) item->text = speech_text(text, length, &item->length);
    if (!item || !item->text) {
        free(item);
        return kOutOfMemory;
    }
    item->voice = speech_voice_now;
    item->style = speech_style_now;
    item->interrupt = interrupt;
    if (speech_last) speech_last->next = item; else speech_first = item;
    speech_last = item;
    return kOk;
}

static uint32_t speech_waiting(void) {
    return speech_put - speech_got;
}

static void keep_samples(const int16_t *samples, int count) {
    int16_t out[RESAMPLE_MAX];
    for (int i = 0; i < count; ++i) {
        const int n = resample(samples[i], out);
        for (int k = 0; k < n; ++k) speech_ring[speech_put++ % RING_SIZE] = out[k];
    }
}

/** One step of the engine. Returns false if every text has been made. */
static bool make_samples(void) {
    static const int16_t nothing[RESAMPLE_TAPS];
    if (!speech_making) {
        SpeechText *item = speech_first;
        while (item && item->made) item = item->next;
        if (!item) return false;
        if (load_voice(item->voice)
                && speech_begin(item->text, item->length, &item->style) == 0) {
            speech_making = item;
        } else {
            item->made = true;  // its files have gone since: passed over
            item->end = speech_put;
        }
        return true;
    }
    int16_t out[SPEECH_STEP];
    int count = 0;
    const int more = speech_step(out, &count);
    if (more > 0) {
        keep_samples(out, count);
        return true;
    }
    if (more < 0) speech_loaded = NULL;  // the engine is gone: loaded again for the next text
    keep_samples(nothing, RESAMPLE_TAPS);  // the last sound is still in the resampler
    speech_making->made = true;
    speech_making->end = speech_put;
    speech_making = NULL;
    return true;
}

void audio_speech_fill(int rate) {
    if (rate != speech_rate) {
        resample_start(SPEECH_RATE, rate);
        speech_rate = rate;
    }
    for (int steps = 0; steps < STEPS_AT_ONCE; ++steps) {
        if (speech_waiting() > RING_SIZE - MOST_SAMPLES || !make_samples()) break;
    }
}

void audio_speech_frame(float frame[2]) {
    const float value = speech_waiting() > 0
            ? (float) speech_ring[speech_got++ % RING_SIZE] / 32768.0f : 0.0f;
    frame[0] = frame[1] = value;
}

static SpeechText *take_first(SpeechText **first, SpeechText **last) {
    SpeechText *item = *first;
    *first = item->next;
    if (!*first) *last = NULL;
    item->next = NULL;
    return item;
}

static void drop_first(void) {
    SpeechText *item = take_first(&speech_first, &speech_last);
    free(item->text);
    free(item);
}

void audio_speech_interrupts(void) {
    // An interrupt the program has not taken yet goes first.
    if (!heard_first || interrupt_pending(kInterruptAudio1)) return;
    SpeechText *item = take_first(&heard_first, &heard_last);
    interrupt_enable(kInterruptAudio1, item->interrupt);
    interrupt_fire(kInterruptAudio1);
    free(item);
}

void audio_speech_forget_interrupts(void) {
    while (heard_first) free(take_first(&heard_first, &heard_last));
}

bool audio_speech_tasks(void) {
    // The sound ends with the last text, whether the program can take the interrupts now or not.
    while (speech_first && speech_first->made && (int32_t) (speech_got - speech_first->end) >= 0) {
        if (!speech_first->interrupt) {
            drop_first();
            continue;
        }
        SpeechText *item = take_first(&speech_first, &speech_last);
        free(item->text);
        item->text = NULL;
        if (heard_last) heard_last->next = item; else heard_first = item;
        heard_last = item;
    }
    audio_speech_interrupts();
    return speech_first != NULL;
}

void audio_speech_stop(void) {
    if (speech_making && speech_stop()) speech_loaded = NULL;
    speech_making = NULL;
    while (speech_first) drop_first();
    speech_put = speech_got = 0;
    speech_rate = 0;
}

void audio_speech_close(void) {
    audio_speech_free();
    speech_voice_now = NULL;
    speech_style_now.speed = speech_style_now.pitch = 100;
}

void audio_speech_free(void) {
    audio_speech_stop();
    audio_speech_forget_interrupts();
    speech_close();
    speech_loaded = NULL;
    free(speech_memory);
    speech_memory = NULL;
}
