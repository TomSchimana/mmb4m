/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio.h

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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

#if !defined(MMBASIC_AUDIO_H)
#define MMBASIC_AUDIO_H

#include "audio_array.h"
#include "audio_bbc.h"
#include "audio_opl.h"
#include "mmresult.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAXSOUNDS  4
#define AUDIO_KEEP_PAN  1000  // for audio_change_modsample()

typedef enum {
   kChannelLeft = 0x1,
   kChannelRight = 0x2,
   kChannelBoth = 0x3
} Channel;

typedef enum {
  kSoundTypeSine,
  kSoundTypeSquare,
  kSoundTypeTriangular,
  kSoundTypeSawTooth,
  kSoundTypePeriodicNoise,
  kSoundTypeWhiteNoise,
  kSoundTypeUser,
  kSoundTypeNull
} SoundType;

/** Initialised the audio module. */
MmResult audio_init();

/** Terminates the audio module. */
MmResult audio_term();

/** Stops all playing audio. */
MmResult audio_stop();

/** Perform audio background tasks, e.g. keeping the sound buffers filled. */
MmResult audio_background_tasks();

/** Plays next FLAC, MP3 or WAV track. */
MmResult audio_play_next();

/** Pauses playing audio. */
MmResult audio_pause();

/** Plays previous FLAC, MP3 or WAV track. */
MmResult audio_play_previous();

/** Resumes playing audio. */
MmResult audio_resume();

/**
 * Loads and play a .wav file at the same time as a .mod file is playing.
 *
 * If a previous effect file is playing this will immediately terminate it and commence playing
 * the new file.
 *
 * NOTE: .wav files must have the same sample rate as the .mod file output.
 *       Files can be mono or stereo.
 *
 * @param  filename   The file to load.
 * @param  interrupt  Pointer to optional interrupt routine to call when/if the .wav file ends.
 *                    Use NULL for no interrupt routine.
 */
MmResult audio_play_effect(const char *filename, const char *interrupt);

/**
 * Plays a simple sound at a given frequency.
 * Up to 4 sound may be played simultaneously.
 *
 * @param  sound_no   The sound to play 0 .. 3.
 * @param  channel    Left, right or stereo.
 * @param  type       The type of waveform to play.
 * @param  frequency  The frequency to play.
 * @param  volume     Volume 0 .. 25.
 */
MmResult audio_play_sound(uint8_t sound_no, Channel channel, SoundType type, float frequency,
                          uint8_t volume);

/**
 * Loads and plays a .mod file asynchronously.
 *
 * @param  filename     The file to load.
 * @param  sample_rate  Sample rate to play the MOD file at.
 * @param  interrupt    Pointer to optional interrupt routine to call when/if the .mod file ends.
 *                      Use NULL for no interrupt routine.
 */
MmResult audio_play_modfile(const char *filename, unsigned sample_rate, const char *interrupt);

/**
 * Plays a sample/effect concurrently with an already playing .mod file.
 *
 * @param  sample_num   Sample number 1 .. 31.
 * @param  channel_num  Channel number 1 .. 4.
 * @param  volume       Volume 0 .. 64.
 * @param  sample_rate  Sample rate to play the effect at.
 * @param  pan          -100 (left) .. 100 (right).
 * @param  loop         Repeat it until it is stopped.
 */
MmResult audio_play_modsample(uint8_t sample_num, uint8_t channel_num, uint8_t volume,
                              unsigned sample_rate, int pan, bool loop);

/** Changes a playing effect; -1, 0 and AUDIO_KEEP_PAN leave the volume, the rate and the pan. */
MmResult audio_change_modsample(uint8_t channel_num, int volume, unsigned sample_rate, int pan);

/** Stops the effect on a channel, 0 for all of them. */
MmResult audio_stop_modsample(uint8_t channel_num);

/** Whether an effect is playing on a channel, for MM.INFO(SAMPLE PLAYING). */
bool audio_is_modsample_playing(uint8_t channel_num);

/** Sets the waveform of PLAY SOUND type U: 4096 values around 2000, read while they play. */
MmResult audio_load_sound(const uint16_t *table);

/**
 * Plays 16-bit samples from memory, which are read while they play.
 *
 * @param  start, end  The first sample and the one after the last.
 * @param  rate        Samples a second.
 * @param  interrupt   Called when the array has ended, NULL for none.
 */
MmResult audio_play_array(const int16_t *left, const int16_t *right, int64_t start, int64_t end,
                          float rate, const char *interrupt);

/** Ends PLAY ARRAY or PLAY SAMPLE if it reads this memory, which is about to be freed. */
void audio_forget_array(const char *memory, size_t bytes);

/**
 * Plays the 16-bit samples of speech, which are read while they play.
 *
 * @param  rate       Samples a second.
 * @param  interrupt  Called when the speech has ended, NULL for none.
 */
MmResult audio_play_speech(const int16_t *samples, size_t count, float rate, const char *interrupt);

/**
 * PLAY TTS with a voice of PicoTTS: says the text, or adds it behind those that
 * are waiting to be said.
 */
MmResult audio_speak(const char *text, size_t length, const char *interrupt);

/** PLAY TTS VOICE: the voice, speed and pitch for the texts that follow. */
MmResult audio_speak_with(const char *name, int speed, int pitch);

/** PLAY TTS CLOSE. */
MmResult audio_speak_close(void);

/** Repeats one cycle of a waveform under an envelope, until audio_release_sample(). */
MmResult audio_play_sample(const int64_t *left, const int64_t *right, int length,
                           const float frequency[2], const AudioEnvelope envelope[2],
                           const char *interrupt);

/** Sends the envelopes of audio_play_sample() to their release. */
MmResult audio_release_sample(void);

/**
 * Queues a note as audio_bbc_queue() does and plays the queues.
 *
 * @param[out] queued  false if the queue of the channel is full: try again later.
 */
MmResult audio_play_bbc_sound(int channel, int amplitude, int pitch, int duration, bool *queued);

/** Defines an envelope for audio_play_bbc_sound(). */
MmResult audio_set_bbc_envelope(int number, const uint8_t values[BBC_ENVELOPE_SIZE]);

/** Free places in the queue of a channel, or of the fullest (-1), for MM.INFO(BBC BUFFER). */
int audio_get_bbc_free(int channel);

/**
 * Switches the OPL3 synthesizer on, for register writes, for MIDI or with a file.
 *
 * @param  filename   For kOplFile and kOplMidiFile, else NULL.
 * @param  interrupt  Called when the file has ended, NULL for none.
 */
MmResult audio_play_opl(OplMode mode, const char *filename, const char *interrupt);

/** Sets every register of the OPL3 back to its reset value. */
MmResult audio_reset_opl(void);

/** Writes a register of the OPL3, 0 .. &H1FF. */
MmResult audio_write_opl(int reg, int value);

/** Plays a MIDI channel message, status &H80 .. &HEF. */
MmResult audio_play_midi_event(int status, int data1, int data2);

/**
 * Plays a simple sine-wave tone.
 *
 * @param  f_left     Frequency to play on left channel.
 * @param  f_right    Frequency to play on right channel.
 * @param  duration   Duration in milliseconds to play the tone for.
 * @param  interrupt  Pointer to optional interrupt routine to call when the duration ends.
 *                    Use NULL for no interrupt routine.
 */
MmResult audio_play_tone(float f_left, float f_right, int64_t duration, const char *interrupt);

/**
 * Loads and plays a .flac file asynchronously.
 *
 * @param  filename   The file to load.
 * @param  interrupt  Pointer to optional interrupt routine to call when/if the .mp3 file ends.
 *                    Use NULL for no interrupt routine.
 */
MmResult audio_play_flac(const char *filename, const char *interrupt);

/**
 * Loads and plays a .mp3 file asynchronously.
 *
 * @param  filename   The file to load.
 * @param  interrupt  Pointer to optional interrupt routine to call when/if the .mp3 file ends.
 *                    Use NULL for no interrupt routine.
 */
MmResult audio_play_mp3(const char *filename, const char *interrupt);

/**
 * Loads and plays a .wav file asynchronously.
 *
 * @param  filename   The file to load.
 * @param  interrupt  Pointer to optional interrupt routine to call when/if the .wav file ends.
 *                    Use NULL for no interrupt routine.
 */
MmResult audio_play_wav(const char *filename, const char *interrupt);

/**
 * Sets the audio volume.
 *
 * @param  left  Volume for left channel 0 .. 100.
 * @param  right  Volume for right channel 0 .. 100.
 */
MmResult audio_set_volume(uint8_t left, uint8_t right);

/** What is playing, for MM.INFO(SOUND): "OFF", "TONE", "WAV", "PAUSED MP3" ... as on the PicoMite. */
const char *audio_state_name(void);

/** The file playing, for MM.INFO(TRACK), or "OFF". */
const char *audio_track_name(void);

#endif // #if !defined(MMBASIC_AUDIO_H)
