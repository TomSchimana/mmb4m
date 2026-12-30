/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_speech.h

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

#if !defined(MMB4L_AUDIO_SPEECH_H)
#define MMB4L_AUDIO_SPEECH_H

#include <stdbool.h>
#include <stddef.h>

#include "mmresult.h"

typedef struct speech_voice speech_voice;

/** Where the voices come from: a download of their own beside the program. */
#define SPEECH_VOICES_FROM  "https://github.com/TomSchimana/mmb4m/releases/latest/download/mmb4m-voices.zip"

/**
 * The texts of PLAY TTS that a voice of PicoTTS says, one after the other. The
 * audio callback makes the speech while it plays. Everything from
 * audio_speech_set_voice() on is called with the audio locked.
 */

/** Are the two files of a voice in the folder of the voices? */
bool audio_speech_is_there(const speech_voice *voice);

/** Is there any voice? If not, PLAY TTS is SAM. */
bool audio_speech_any(void);

/** The folder the voices are in, ending in a slash. */
const char *audio_speech_folder(void);

/** The voice, speed and pitch in per cent, for the texts that follow; name NULL or "" keeps the voice. */
MmResult audio_speech_set_voice(const char *name, int speed, int pitch);

/** Adds a text, which is copied, behind those that wait. */
MmResult audio_speech_add(const char *text, size_t length, const char *interrupt);

/** Makes speech ahead, for 'rate' frames a second; called at the start of every audio callback. */
void audio_speech_fill(int rate);

/** The next frame of the speech, or silence. */
void audio_speech_frame(float frame[2]);

/** Fires the interrupt of a text that has been said. Returns false when nothing is left. */
bool audio_speech_tasks(void);

/** Fires the interrupt of the next text that has been heard, if the program has taken the one before. */
void audio_speech_interrupts(void);

/** Another sound has the interrupt now: those of texts already heard are given up. */
void audio_speech_forget_interrupts(void);

/** Forgets all texts; the voice stays. */
void audio_speech_stop(void);

/** As audio_speech_stop(), and gives back the memory; the voice stays. */
void audio_speech_free(void);

/** As audio_speech_free(), and the next text is said by the first voice there is. */
void audio_speech_close(void);

#endif
