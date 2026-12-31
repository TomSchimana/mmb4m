/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_play.c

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
   be displayed on the console at startup (additional copyright messages may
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

#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/audio.h"
#include "../common/audio_speech.h"
#include "../common/audio_tables.h"
#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/mmb4l.h"
#include "../common/mmtime.h"
#include "../common/parse.h"
#include "../common/path.h"
#include "../common/utility.h"
#include "../core/MMBasic.h"
#include "../core/maths.h"
#include "../third_party/sam.h"

/**
 * fixed in PicoMite de2bde3
 * A bare letter (PLAY SOUND 1, L, S, 440) is the whole argument:
 * checkstring() alone takes l$ or s(1) for the letter, whatever they hold;
 * those belong to the string form.
 */
static bool cmd_play_letter(const char *p, const char *letter) {
    const char *tp = checkstring(p, letter);
    return tp && parse_is_end(tp);
}

static MmResult cmd_play_continue(const char *p) {
    // The PicoMite plays this on its VS1053 codec.
    ERROR_NOT_SUPPORTED_ON_PLATFORM;
    return kNotSupportedOnPlatform;
}

/** PLAY EFFECT file$ [, interrupt] */
static MmResult cmd_play_effect(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const char *interrupt = has_arg(2) ? GetIntAddress(argv[2]) : NULL;

    return audio_play_effect(filename, interrupt);
}

/** PLAY FLAC file$ [, interrupt] */
static MmResult cmd_play_flac(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const char *interrupt = has_arg(2) ? GetIntAddress(argv[2]) : NULL;

    return audio_play_flac(filename, interrupt);
}

/** PLAY OPL file$ [, interrupt], PLAY MIDIFILE file$ [, interrupt] */
static MmResult cmd_play_opl_file(const char *p, OplMode mode) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const char *interrupt = has_arg(2) ? GetIntAddress(argv[2]) : NULL;

    return audio_play_opl(mode, filename, interrupt);
}

/** PLAY OPL WRITE reg, value [, reg, value ...] */
static MmResult cmd_play_opl_write(const char *p) {
    getargs(&p, MAX_ARG_COUNT, DELIM_COMMA);
    if (argc < 3 || (argc + 1) % 4 != 0) return kArgumentCount;
    for (int i = 0; i < argc; i += 4) {
        const int reg = getint(argv[i], 0, 0x1FF);
        const int value = getint(argv[i + 2], 0, 255);
        ON_FAILURE_RETURN(audio_write_opl(reg, value));
    }
    return kOk;
}

/** PLAY OPL TEST [seconds [, voices]] */
static MmResult cmd_play_opl_test(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc > 3) return kArgumentCount;
    const int seconds = has_arg(0) ? getint(argv[0], 1, 60) : 1;
    const int voices = has_arg(2) ? getint(argv[2], 0, 18) : 18;
    if (strcmp(audio_state_name(), "OFF") != 0) return kAudioInUse;

    int64_t ns = 0;
    for (int i = 0; i < seconds; ++i) {
        const int64_t elapsed = audio_opl_time(44100, voices);
        if (elapsed < 0) return kOutOfMemory;
        ns += elapsed;
        perform_background_tasks();
    }
    char buf[STRINGSIZE];
    snprintf(buf, sizeof(buf),
             "OPL3 (ymfm), %d voice%s, %d s of 44100 Hz stereo: %.3f ms, %.1f%% of a CPU core\r\n",
             voices, voices == 1 ? "" : "s", seconds, ns / 1e6, ns / 1e7 / seconds);
    return display_puts(buf);
}

/**
 * PLAY OPL
 * PLAY OPL file$ [, interrupt]
 * PLAY OPL WRITE | RESET | TEST ...
 */
static MmResult cmd_play_opl(const char *p) {
    const char *q;
    if ((q = checkstring(p, "WRITE"))) return cmd_play_opl_write(q);
    if ((q = checkstring(p, "TEST"))) return cmd_play_opl_test(q);
    if ((q = checkstring(p, "RESET"))) {
        if (!parse_is_end(q)) return kUnexpectedText;
        return audio_reset_opl();
    }
    skipspace(p);
    if (!parse_is_end(p)) return cmd_play_opl_file(p, kOplFile);
    return audio_play_opl(kOplRegisters, NULL, NULL);
}

static MmResult cmd_play_halt(const char *p) {
    // The PicoMite plays this on its VS1053 codec.
    ERROR_NOT_SUPPORTED_ON_PLATFORM;
    return kNotSupportedOnPlatform;
}

/**
 * An integer array that is read while it plays, so a global one.
 *
 * @return  the number of its elements.
 */
static int cmd_play_get_array(const char *p, int64_t **data, int argno) {
    DIMTYPE dims[MAXDIM];
    const int size = parseintegerarray(p, data, argno, 1, dims, false);
    if (!array_is_global(*data)) error_throw_legacy("Must be a global variable");
    return size;
}

/** The two arrays of PLAY ARRAY and PLAY SAMPLE. */
static int cmd_play_get_arrays(const char *p_left, const char *p_right, int64_t **left,
                               int64_t **right) {
    const int size = cmd_play_get_array(p_left, left, 1);
    if (cmd_play_get_array(p_right, right, 2) != size) ERROR_ARRAY_SIZE_MISMATCH;
    return size;
}

static float cmd_play_get_frequency(const char *p) {
    const MMFLOAT frequency = getnumber(p);
    if (!(frequency >= AUDIO_ARRAY_MIN_FREQUENCY && frequency <= AUDIO_ARRAY_MAX_FREQUENCY)) {
        error_throw_legacy("Invalid frequency 10.0 - 48000.0");
    }
    return (float)frequency;
}

/** PLAY ARRAY left%(), right%(), rate [, start] [, end] [, interrupt] */
static MmResult cmd_play_array(const char *p) {
    getargs(&p, 11, DELIM_COMMA);
    if (argc != 5 && argc != 7 && argc != 9 && argc != 11) return kArgumentCount;

    int64_t *left = NULL, *right = NULL;
    // Four samples to an element.
    int end = cmd_play_get_arrays(argv[0], argv[2], &left, &right) * 4;
    const float rate = cmd_play_get_frequency(argv[4]);
    const int start = has_arg(6) ? getint(argv[6], 0, end - 1) : 0;
    if (has_arg(8)) end = getint(argv[8], start, end);
    const char *interrupt = has_arg(10) ? GetIntAddress(argv[10]) : NULL;

    return audio_play_array((const int16_t *)left, (const int16_t *)right, start, end, rate,
                            interrupt);
}

/** PLAY BBC SOUND channel, amplitude, pitch, duration */
static MmResult cmd_play_bbc_sound(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 7) return kArgumentCount;
    const int channel = getint(argv[0], 0, 0xFFFF);
    const int amplitude = getint(argv[2], -15, 16);
    const int pitch = getint(argv[4], 0, 255);
    const int duration = getint(argv[6], 0, 255);

    // As on the BBC, a full queue makes the program wait.
    bool queued = false;
    for (;;) {
        ON_FAILURE_RETURN(audio_play_bbc_sound(channel, amplitude, pitch, duration, &queued));
        if (queued) return kOk;
        perform_background_tasks();
        mmtime_sleep_ns(MILLISECONDS_TO_NANOSECONDS(1));
    }
}

/** PLAY BBC ENVELOPE n, T, PI1, PI2, PI3, PN1, PN2, PN3, AA, AD, AS, AR, ALA, ALD */
static MmResult cmd_play_bbc_envelope(const char *p) {
    static const int16_t limits[BBC_ENVELOPE_SIZE][2] = {
        {0, 255}, {-128, 127}, {-128, 127}, {-128, 127}, {0, 255}, {0, 255}, {0, 255},
        {-127, 127}, {-127, 127}, {-127, 127}, {-127, 127}, {0, 126}, {0, 126}};
    getargs(&p, 27, DELIM_COMMA);
    if (argc != 27) return kArgumentCount;
    const int number = getint(argv[0], 1, 16);
    uint8_t values[BBC_ENVELOPE_SIZE];
    for (int i = 0; i < BBC_ENVELOPE_SIZE; ++i) {
        values[i] = (uint8_t) getint(argv[(i + 1) * 2], limits[i][0], limits[i][1]);
    }
    return audio_set_bbc_envelope(number, values);
}

/** Attack, decay, sustain and release of PLAY SAMPLE. */
static AudioEnvelope cmd_play_get_envelope(char **argv) {
    // One after the other: C leaves the order open within a list.
    AudioEnvelope envelope = { 0 };
    envelope.attack_ms = getint(argv[0], 0, 30000);
    envelope.decay_ms = getint(argv[2], 0, 30000);
    envelope.sustain = getint(argv[4], 0, 100);
    envelope.release_ms = getint(argv[6], 0, 30000);
    return envelope;
}

/** PLAY SAMPLE left%(), right%(), freq, a, d, s, r [, freqR, aR, dR, sR, rR] [, interrupt] */
static MmResult cmd_play_sample(const char *p) {
    getargs(&p, 25, DELIM_COMMA);
    if (argc != 13 && argc != 15 && argc != 23 && argc != 25) return kArgumentCount;

    int64_t *left = NULL, *right = NULL;
    const int length = cmd_play_get_arrays(argv[0], argv[2], &left, &right);
    float frequency[2];
    AudioEnvelope envelope[2];
    frequency[0] = frequency[1] = cmd_play_get_frequency(argv[4]);
    envelope[0] = envelope[1] = cmd_play_get_envelope(argv + 6);
    if (argc >= 23) {
        frequency[1] = cmd_play_get_frequency(argv[14]);
        envelope[1] = cmd_play_get_envelope(argv + 16);
    }
    const char *interrupt = (argc == 15 || argc == 25) ? GetIntAddress(argv[argc - 1]) : NULL;

    return audio_play_sample(left, right, length, frequency, envelope, interrupt);
}

/** PLAY RELEASE */
static MmResult cmd_play_release(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    return audio_release_sample();
}

/** PLAY LOAD SOUND array%(): the waveform of PLAY SOUND type U, 4096 values, four to an element. */
static MmResult cmd_play_load_sound(const char *p) {
    int64_t *data = NULL;
    if (cmd_play_get_array(p, &data, 1) != 1024) error_throw_ex(kError, "Array size");
    return audio_load_sound((const uint16_t *)data);
}

/** PLAY MIDI CMD cmd, data1 [, data2] */
static MmResult cmd_play_midi_cmd(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) return kArgumentCount;
    const int status = getint(argv[0], 128, 255);
    const int data1 = getint(argv[2], 0, 127);
    const int data2 = has_arg(4) ? getint(argv[4], 0, 127) : 0;
    return audio_play_midi_event(status, data1, data2);
}

/**
 * PLAY MIDI
 * PLAY MIDI CMD cmd, data1 [, data2]
 * PLAY MIDI TEST [n]
 */
static MmResult cmd_play_midi(const char *p) {
    const char *q;
    if ((q = checkstring(p, "CMD"))) return cmd_play_midi_cmd(q);
    if ((q = checkstring(p, "TEST"))) {
        // The PicoMite's codec has three tests, here each is the same tune.
        if (!parse_is_end(q)) (void) getint(q, 1, 3);
        return audio_play_opl(kOplMidiTest, NULL, NULL);
    }
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    return audio_play_opl(kOplMidi, NULL, NULL);
}

/** PLAY MIDIFILE file$ [, interrupt] */
static MmResult cmd_play_midifile(const char *p) {
    return cmd_play_opl_file(p, kOplMidiFile);
}

static MmResult cmd_play_next(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) error_throw(kUnexpectedText);
    return audio_play_next();
}

/**
 * PLAY NOTE ON channel, note, velocity
 * PLAY NOTE OFF channel, note [, velocity]
 */
static MmResult cmd_play_note(const char *p) {
    const char *q;
    const bool on = (q = checkstring(p, "ON")) != NULL;
    if (!on && !(q = checkstring(p, "OFF"))) return kSyntax;
    getargs(&q, 5, DELIM_COMMA);
    if (argc != 5 && (on || argc != 3)) return kArgumentCount;
    const int channel = getint(argv[0], 0, 15);
    const int note = getint(argv[2], 0, 127);
    const int velocity = argc == 5 ? getint(argv[4], 0, 127) : 0;
    return audio_play_midi_event((on ? 0x90 : 0x80) | channel, note, velocity);
}

/**
 * PLAY MODFILE file$ [, sample_rate] [, interrupt]
 *
 * PicoMite{VGA}: 'sample_rate' argument is unsupported.
 * MMB4W:         'interrupt' argument is unsupported.
 * PLAY MODFILE file$, interrupt is the PicoMite's form, which all others know too.
 */
static MmResult cmd_play_modfile(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 1 && argc != 3 && argc != 5) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    unsigned sample_rate = 44100;
    const char *interrupt = NULL;
    switch (mmb_features.play_modfile_params) {
        case kPlayModfileTypeWithBoth:
            if (argc == 3 && isnamestart(*argv[2]) && FindSubFun(argv[2], kSub) >= 0) {
                interrupt = GetIntAddress(argv[2]);
                break;
            }
            sample_rate = has_arg(2) ? getint(argv[2], 0, 48000) : 44100;
            interrupt = has_arg(4) ? GetIntAddress(argv[4]) : NULL;
            break;
        case kPlayModfileTypeWithInterrupt:
            if (has_arg(4)) return kUnsupportedParameterOnCurrentDevice;
            interrupt = has_arg(2) ? GetIntAddress(argv[2]) : NULL;
            break;
        case kPlayModfileTypeWithSampleRate:
            if (has_arg(4)) return kUnsupportedParameterOnCurrentDevice;
            sample_rate = has_arg(2) ? getint(argv[2], 0, 48000) : 44100;
            break;
        default:
            return INTERNAL_FAULT_EX("invalid FeaturesPlayModfileParams: %d",
                                     mmb_features.play_modfile_params);
    }

    return audio_play_modfile(filename, sample_rate, interrupt);
}

/** PLAY MODSAMPLE CHANGE channel_num [, volume] [, sample_rate] [, pan] */
static MmResult cmd_play_modsample_change(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 1 && argc != 3 && argc != 5 && argc != 7) return kArgumentCount;
    const uint8_t channel_num = (uint8_t) getint(argv[0], 1, 4);
    const int volume = has_arg(2) ? getint(argv[2], 0, 64) : -1;
    const unsigned sample_rate = has_arg(4) ? (unsigned) getint(argv[4], 150, 500000) : 0;
    const int pan = has_arg(6) ? getint(argv[6], -100, 100) : AUDIO_KEEP_PAN;
    return audio_change_modsample(channel_num, volume, sample_rate, pan);
}

/**
 * PLAY MODSAMPLE sample_num, channel_num [, volume] [, sample_rate] [, pan] [, LOOP]
 * PLAY MODSAMPLE CHANGE ...
 * PLAY MODSAMPLE STOP [channel_num]
 */
static MmResult cmd_play_modsample(const char *p) {
    const char *q;
    if ((q = checkstring(p, "STOP"))) {
        return audio_stop_modsample(parse_is_end(q) ? 0 : (uint8_t) getint(q, 1, 4));
    }
    if ((q = checkstring(p, "CHANGE"))) return cmd_play_modsample_change(q);
    getargs(&p, 11, DELIM_COMMA);
    bool loop = false;
    if (argc >= 5 && cmd_play_letter(argv[argc - 1], "LOOP")) {
        loop = true;
        argc -= 2;
    }
    if (argc != 3 && argc != 5 && argc != 7 && argc != 9) return kArgumentCount;
    const uint8_t sample_num = (uint8_t) getint(argv[0], 1, 31);
    const uint8_t channel_num = (uint8_t) getint(argv[2], 1, 4);
    const uint8_t volume = max(0, has_arg(4) ? (uint8_t) getint(argv[4], 0, 64) : 64);
    const unsigned sample_rate = has_arg(6) ? (uint32_t) getint(argv[6], 150, 500000) : 16000;
    const int pan = has_arg(8) ? getint(argv[8], -100, 100) : 0;

    return audio_play_modsample(sample_num, channel_num, volume, sample_rate, pan, loop);
}

/** PLAY PAUSE */
static MmResult cmd_play_pause(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    return audio_pause();
}

/** PLAY PREVIOUS */
static MmResult cmd_play_previous(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    return audio_play_previous();
}

/** PLAY RESUME */
static MmResult cmd_play_resume(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    return audio_resume();
}

/** PLAY SOUND sound_no, channel_no, type [, frequency] [, volume] */
static MmResult cmd_play_sound(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc != 5 && argc != 7 && argc != 9) return kArgumentCount;

    int sound_no = getint(argv[0], 1, MAXSOUNDS) - 1;

    Channel channel = kChannelBoth;
    if (cmd_play_letter(argv[2], "L")) {
        channel = kChannelLeft;
    } else if (cmd_play_letter(argv[2], "R")) {
        channel = kChannelRight;
    } else if (cmd_play_letter(argv[2], "B")) {
        channel = kChannelBoth;
    } else {
        char *s = getCstring(argv[2]);
        if (cstring_casecmp("L", s) == 0) {
            channel = kChannelLeft;
        } else if (cstring_casecmp("R", s) == 0) {
            channel = kChannelRight;
        } else if (cstring_casecmp("B", s) == 0) {
            channel = kChannelBoth;
        } else {
            return mmresult_ex(kSyntax, "Channel number must be L, R or B");
        }
        ClearSpecificTempMemory(s);
    }

    SoundType type = kSoundTypeNull;
    if (cmd_play_letter(argv[4], "N")) {
        type = kSoundTypeWhiteNoise;
    } else if (cmd_play_letter(argv[4], "O")) {
        type = kSoundTypeNull;
    } else if (cmd_play_letter(argv[4], "P")) {
        type = kSoundTypePeriodicNoise;
    } else if (cmd_play_letter(argv[4], "Q")) {
        type = kSoundTypeSquare;
    } else if (cmd_play_letter(argv[4], "S")) {
        type = kSoundTypeSine;
    } else if (cmd_play_letter(argv[4], "T")) {
        type = kSoundTypeTriangular;
    } else if (cmd_play_letter(argv[4], "U")) {
        type = kSoundTypeUser;
    } else if (cmd_play_letter(argv[4], "W")) {
        type = kSoundTypeSawTooth;
    } else {
        char *s = getCstring(argv[4]);
        if (cstring_casecmp("N", s) == 0) {
            type = kSoundTypeWhiteNoise;
        } else if (cstring_casecmp("O", s) == 0) {
            type = kSoundTypeNull;
        } else if (cstring_casecmp("P", s) == 0) {
            type = kSoundTypePeriodicNoise;
        } else if (cstring_casecmp("Q", s) == 0) {
            type = kSoundTypeSquare;
        } else if (cstring_casecmp("S", s) == 0) {
            type = kSoundTypeSine;
        } else if (cstring_casecmp("T", s) == 0) {
            type = kSoundTypeTriangular;
        } else if (cstring_casecmp("U", s) == 0) {
            type = kSoundTypeUser;
        } else if (cstring_casecmp("W", s) == 0) {
            type = kSoundTypeSawTooth;
        } else {
            return mmresult_ex(kSyntax, "Sound type must be N, O, P, Q, S, T, U or W");
        }
        ClearSpecificTempMemory(s);
    }

    if (type != kSoundTypeNull && argc < 7) return kArgumentCount;

    float frequency = has_arg(6) ? (float)getnumber(argv[6]) : 0.0;
    int volume = has_arg(8) ? getint(argv[8], 0, 100 / MAXSOUNDS) : 100 / MAXSOUNDS;

    return audio_play_sound(sound_no, channel, type, frequency, volume);
}

/** PLAY STOP */
static MmResult cmd_play_stop(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    audio_speech_forget_interrupts();
    return audio_stop();
}

/** PLAY TONE left [, right] [, dur] [, interrupt] */
static MmResult cmd_play_tone(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 3 && argc != 5 && argc != 7) return kArgumentCount;
    float f_left = (float)getnumber(argv[0]);
    float f_right = (float)getnumber(argv[2]);
    int64_t duration = has_arg(4) ? getint(argv[4], 0, INT_MAX) : -1;
    const char *interrupt = has_arg(6) ? GetIntAddress(argv[6]) : NULL;

    return audio_play_tone(f_left, f_right, duration, interrupt);
}

static MmResult cmd_play_stream(const char *p) {
    // The PicoMite plays this on its VS1053 codec.
    ERROR_NOT_SUPPORTED_ON_PLATFORM;
    return kNotSupportedOnPlatform;
}

/** PLAY MP3 file$ [, interrupt] */
static MmResult cmd_play_mp3(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const char *interrupt = has_arg(2) ? GetIntAddress(argv[2]) : NULL;

    return audio_play_mp3(filename, interrupt);
}

/** PLAY TTS FILE file$ [, interrupt] */
static MmResult cmd_play_tts_file(const char *p, const char *interrupt) {
    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(p, filename, STRINGSIZE));
    FILE *file = path_is_regular(filename) ? fopen(filename, "rb") : NULL;
    if (!file) return kFileNotFound;
    char *text = NULL;
    size_t length = 0, size = 0;
    for (;;) {
        if (length == size) {
            char *bigger = realloc(text, size = size * 2 + 65536);
            if (!bigger) break;
            text = bigger;
        }
        const size_t n = fread(text + length, 1, size - length, file);
        if (n == 0) break;
        length += n;
    }
    const bool complete = feof(file) && !ferror(file);
    fclose(file);
    MmResult result = complete ? audio_speak(text, length, interrupt)
                               : mmresult_ex(kError, "Cannot read %s", filename);
    free(text);
    return result;
}

/** What follows a word of PLAY TTS, or NULL, also if it is a variable's name: VOICE$, FILE(1). */
static const char *tts_word(const char *p, const char *word) {
    p = checkstring(p, word);
    return p && *p && strchr("$%!(+", *p) ? NULL : p;
}

/** Whether what follows the text is the interrupt; a number, also a variable or a function, is SAM's speed. */
static bool tts_is_interrupt(const char *p) {
    if (!isnamestart(*p)) return false;
    const char *end = p;
    char name[MAXVARLEN + 1];
    int fun_idx = -1;
    if (FAILED(parse_name(&end, name))) return true;  // GetIntAddress() says what is wrong
    if (SUCCEEDED(funtbl_find(name, kLabel | kSub, &fun_idx))) return true;
    if (SUCCEEDED(funtbl_find(name, kFunction, &fun_idx))) return false;
    skipspace(end);
    if (strchr("$%!(", *end) && *end) return false;  // a variable, whose index is not run here
    return !findvar(p, V_FIND | V_NOFIND_NULL);
}

/**
 * PLAY TTS with the voices of PicoTTS, as the CMM2 V8 and the PicoMite have it:
 *   PLAY TTS text$ | text%() [, interrupt]
 *   PLAY TTS FILE file$ [, interrupt]
 *   PLAY TTS VOICE voice$ [, speed [, pitch]]
 *   PLAY TTS CLOSE
 * Returns kUnimplemented for what is SAM's: PHONETIC, his parameters, and a
 * text when no voice is there.
 */
static MmResult cmd_play_tts_voices(const char *tp) {
    const char *p;
    if (checkstring(tp, "PHONETIC")) return kUnimplemented;
    if ((p = tts_word(tp, "CLOSE"))) {
        if (!parse_is_end(p)) return kUnexpectedText;
        return audio_speak_close();
    }
    if ((p = tts_word(tp, "VOICE"))) {
        getargs(&p, 5, DELIM_COMMA);
        if (!(argc & 1)) return kArgumentCount;
        const char *name = has_arg(0) ? getCstring(argv[0]) : "";
        const int speed = has_arg(2) ? getint(argv[2], 20, 500) : 100;
        const int pitch = has_arg(4) ? getint(argv[4], 50, 200) : 100;
        return audio_speak_with(name, speed, pitch);
    }

    const char *file = tts_word(tp, "FILE");
    if (file) tp = file;
    getargs(&tp, 11, DELIM_COMMA);
    if (!(argc & 1)) return kArgumentCount;
    const bool long_text = !file && parse_matches_longstring_pattern(argv[0]);
    if (!file && !long_text) {
        if (argc > 3 || !audio_speech_any()) return kUnimplemented;
        if (argc == 3 && *argv[2] && !tts_is_interrupt(argv[2])) return kUnimplemented;
    }
    if (argc > 3) return kArgumentCount;
    const char *interrupt = has_arg(2) ? GetIntAddress(argv[2]) : NULL;
    if (file) return cmd_play_tts_file(argv[0], interrupt);
    if (long_text) {
        int64_t *text = findvar(argv[0], V_FIND | V_EMPTY_OK);
        ERROR_ON_LONGSTRING_ELEMENT(text);
        if (!(vartbl[VarIndex].type & T_INT) || vartbl[VarIndex].dims[0] <= 0
                || vartbl[VarIndex].dims[1] != 0) {
            ERROR_ARG_NOT_INTEGER_ARRAY(1);
        }
        const int64_t room = (int64_t) (DimUpper(vartbl[VarIndex].dims[0]) - mmb_options.base) * 8;
        if (text[0] < 0 || text[0] > room) return mmresult_ex(kError, "Invalid long string");
        return audio_speak((const char *) (text + 1), (size_t) text[0], interrupt);
    }
    const char *text = getstring(argv[0]);
    return audio_speak(text + 1, (unsigned char) *text, interrupt);
}

/**
 * PLAY TTS text$ [, speed] [, pitch] [, mouth] [, throat] [, interrupt]
 * PLAY TTS PHONETIC phonemes$ [, speed] [, pitch] [, mouth] [, throat] [, interrupt]
 */
static MmResult cmd_play_tts(const char *p) {
    MmResult result = cmd_play_tts_voices(p);
    if (result != kUnimplemented) return result;

    // The samples of the speech that plays are read by the audio callback.
    if (strcmp(audio_state_name(), "OFF") != 0) return kAudioInUse;

    const char *phonetic = checkstring(p, "PHONETIC");
    if (phonetic) p = phonetic;
    getargs(&p, 11, DELIM_COMMA);
    if (!(argc & 1)) return kArgumentCount;

    // A text needs its end mark within the first 254 characters, or it is read twice.
    char text[SAM_TEXT_SIZE] = { 0 };
    const char *s = getCstring(argv[0]);
    const size_t len = min(strlen(s), sizeof(text) - (phonetic ? 2 : 3));
    memcpy(text, s, len);

    const int speed = has_arg(2) ? getint(argv[2], 1, 255) : 72;
    const int pitch = has_arg(4) ? getint(argv[4], 1, 255) : 64;
    const int mouth = has_arg(6) ? getint(argv[6], 1, 255) : 128;
    const int throat = has_arg(8) ? getint(argv[8], 1, 255) : 128;
    const char *interrupt = has_arg(10) ? GetIntAddress(argv[10]) : NULL;

    if (phonetic) {
        for (size_t i = 0; i < len; ++i) text[i] = (char)toupper((unsigned char)text[i]);
        text[len] = (char)0x9B;
    } else {
        text[len] = '[';
        if (!sam_text_to_phonemes(text)) return mmresult_ex(kError, "Failed phonetic conversion");
    }

    // A function in the arguments may have started a sound since.
    if (strcmp(audio_state_name(), "OFF") != 0) return kAudioInUse;
    const int16_t *samples = NULL;
    const size_t count = sam_speak(text, speed, pitch, mouth, throat, &samples);
    if (count == 0) return mmresult_ex(kError, "Invalid phonetic text");

    return audio_play_speech(samples, count, SAM_SAMPLE_RATE, interrupt);
}

/** PLAY VOLUME left [, right] */
static MmResult cmd_play_volume(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) return kArgumentCount;
    uint8_t left = (uint8_t)getint(argv[0], 0, 100);
    uint8_t right = has_arg(2) ? (uint8_t)getint(argv[2], 0, 100) : left;

    return audio_set_volume(left, right);
}

/** PLAY WAV file$ [, interrupt] */
static MmResult cmd_play_wav(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const char *interrupt = has_arg(2) ? GetIntAddress(argv[2]) : NULL;

    return audio_play_wav(filename, interrupt);
}

void cmd_play(void) {
    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(cmdline, "CLOSE"))) {
        result = cmd_play_stop(p); // CLOSE is a synonym of STOP.
    } else if ((p = checkstring(cmdline, "CONTINUE"))) {
        result = cmd_play_continue(p);
    } else if ((p = checkstring(cmdline, "EFFECT"))) {
        result = cmd_play_effect(p);
    } else if ((p = checkstring(cmdline, "FLAC"))) {
        result = cmd_play_flac(p);
    } else if ((p = checkstring(cmdline, "HALT"))) {
        result = cmd_play_halt(p);
    } else if ((p = checkstring(cmdline, "LOAD SOUND"))) {
        result = cmd_play_load_sound(p);
    } else if ((p = checkstring(cmdline, "MIDI"))) {
        result = cmd_play_midi(p);
    } else if ((p = checkstring(cmdline, "MIDIFILE"))) {
        result = cmd_play_midifile(p);
    } else if ((p = checkstring(cmdline, "MODFILE"))) {
        result = cmd_play_modfile(p);
    } else if ((p = checkstring(cmdline, "MODSAMPLE"))) {
        result = cmd_play_modsample(p);
    } else if ((p = checkstring(cmdline, "MP3"))) {
        result = cmd_play_mp3(p);
    } else if ((p = checkstring(cmdline, "NEXT"))) {
        result = cmd_play_next(p);
    } else if ((p = checkstring(cmdline, "NOTE"))) {
        result = cmd_play_note(p);
    } else if ((p = checkstring(cmdline, "PAUSE"))) {
        result = cmd_play_pause(p);
    } else if ((p = checkstring(cmdline, "PREVIOUS"))) {
        result = cmd_play_previous(p);
    } else if ((p = checkstring(cmdline, "RESUME"))) {
        result = cmd_play_resume(p);
    } else if ((p = checkstring(cmdline, "SOUND"))) {
        result = cmd_play_sound(p);
    } else if ((p = checkstring(cmdline, "STOP"))) {
        result = cmd_play_stop(p);
    } else if ((p = checkstring(cmdline, "STREAM"))) {
        result = cmd_play_stream(p);
    } else if ((p = checkstring(cmdline, "TONE"))) {
        result = cmd_play_tone(p);
    } else if ((p = checkstring(cmdline, "VOLUME"))) {
        result = cmd_play_volume(p);
    } else if ((p = checkstring(cmdline, "WAV"))) {
        result = cmd_play_wav(p);
    } else if ((p = checkstring(cmdline, "ARRAY"))) {
        result = cmd_play_array(p);
    } else if ((p = checkstring(cmdline, "BBC ENVELOPE"))) {
        result = cmd_play_bbc_envelope(p);
    } else if ((p = checkstring(cmdline, "BBC SOUND"))) {
        result = cmd_play_bbc_sound(p);
    } else if ((p = checkstring(cmdline, "OPL"))) {
        result = cmd_play_opl(p);
    } else if ((p = checkstring(cmdline, "RELEASE"))) {
        result = cmd_play_release(p);
    } else if ((p = checkstring(cmdline, "SAMPLE"))) {
        result = cmd_play_sample(p);
    } else if ((p = checkstring(cmdline, "TTS"))) {
        result = cmd_play_tts(p);
    } else {
        ERROR_UNKNOWN_SUBCOMMAND("PLAY");
    }
    ON_FAILURE_ERROR(result);
}
