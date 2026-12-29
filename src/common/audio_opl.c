/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_opl.c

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

// PLAY OPL, PLAY MIDI and PLAY MIDIFILE of version 8, after Peter Mather's OPL.c (CMM2).
// MIDI is played as Doom does on an OPL: each program, and each drum of channel 9, is a patch
// of the GENMIDI bank, a note takes one or two of the 18 voices. Called with the audio device
// locked, or from its callback.

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_opl.h"
#include "audio_opl_chip.h"
#include "mmtime.h"
#include "path.h"
#include "utility.h"
#include "../third_party/freedoom_midi.h"

#define OPL_RATE           44100.0
#define OPL_RELEASE_TIME   (2 * 44100)  // frames after the last event of a file
#define OPL_LEVEL          (0.5f / 32768.0f)
#define OPL_VOICES         18
#define OPL_BANK2          0x100
#define OPL_ENDED          -1.0
#define OPL_MAX_ATTENUATION  63

#define MIDI_CHANNELS      16
#define MIDI_DRUMS         9
#define MIDI_FIRST_DRUM    35
#define MIDI_LAST_DRUM     81
#define MIDI_PROGRAMS      128
#define MIDI_MAX_TRACKS    64
#define MIDI_BEND_CENTRE   8192

// Registers of a voice, for its modulator; the carrier's are OPL_CARRIER further on.
#define OPL_REG_TREMOLO    0x20
#define OPL_REG_LEVEL      0x40
#define OPL_REG_ATTACK     0x60
#define OPL_REG_SUSTAIN    0x80
#define OPL_REG_FNUM       0xA0
#define OPL_REG_KEY        0xB0
#define OPL_REG_FEEDBACK   0xC0
#define OPL_REG_WAVEFORM   0xE0
#define OPL_CARRIER        3

// An instrument of the bank: flags, fine tuning, the note of a drum, then two voices.
#define GENMIDI_FIXED_NOTE    1
#define GENMIDI_TWO_VOICES    4
#define GENMIDI_FINE_TUNING   2
#define GENMIDI_NOTE          3
#define GENMIDI_VOICES        4
#define GENMIDI_VOICE_SIZE    16

// A voice of an instrument: modulator, feedback, carrier, a byte not used, note offset.
enum { VOICE_MODULATOR = 0, VOICE_FEEDBACK = 6, VOICE_CARRIER = 7, VOICE_OFFSET = 14 };
// An operator of a voice.
enum { OP_TREMOLO, OP_ATTACK, OP_SUSTAIN, OP_WAVEFORM, OP_SCALE, OP_LEVEL };

typedef enum { kLogImf, kLogDro1, kLogDro2, kLogVgm } LogFormat;

typedef struct {
    int program;
    int volume;
    int expression;
    int pan;
    int bend;
    bool sustain;
} MidiChannel;

typedef struct {
    bool on;
    bool held;  // let go while the sustain pedal was down
    int channel;
    int note;
    int velocity;
    int second;  // 1 for the second voice of the instrument
    const uint8_t *instrument;
    uint32_t age;
} MidiVoice;

typedef struct {
    uint64_t pos, end;
    uint64_t next;  // tick of the next event
    int running_status;
    bool done;
} MidiTrack;

static struct {
    OplMode mode;
    OplChip *chips[2];  // the second for a file of two OPL2s
    uint8_t *file;      // on the heap
    const uint8_t *song;
    uint64_t song_size;
    double due;         // frames to the next event
    bool events_done;
    int release;        // frames left after the last event

    // An OPL file.
    LogFormat format;
    uint64_t pos, end;
    double unit;        // frames for each unit of time of the file
    int dro_chip;
    int dro_short, dro_long;
    uint8_t dro_registers[128];

    // MIDI.
    MidiChannel channels[MIDI_CHANNELS];
    MidiVoice voices[OPL_VOICES];
    uint32_t age;
    MidiTrack tracks[MIDI_MAX_TRACKS];
    int num_tracks;
    int division;
    double us_per_tick;
    uint64_t tick;
} opl;

/** First operator of each of the nine voices of a bank. */
static const uint8_t operators[9] = {0, 1, 2, 8, 9, 10, 16, 17, 18};

static void write_chip(int chip, int reg, int value) {
    if (opl.chips[chip]) opl_chip_write(opl.chips[chip], reg, value);
}

/** The file's byte at 'pos', 0 behind its end. */
static int byte_at(uint64_t pos) {
    return pos < opl.song_size ? opl.song[pos] : 0;
}

static uint32_t le16_at(uint64_t pos) {
    return (uint32_t) byte_at(pos) | (uint32_t) byte_at(pos + 1) << 8;
}

static uint32_t le32_at(uint64_t pos) {
    return le16_at(pos) | le16_at(pos + 2) << 16;
}

static uint32_t be32_at(uint64_t pos) {
    return (uint32_t) byte_at(pos) << 24 | (uint32_t) byte_at(pos + 1) << 16
           | (uint32_t) byte_at(pos + 2) << 8 | (uint32_t) byte_at(pos + 3);
}

static bool starts_with(const char *magic) {
    return opl.song_size >= strlen(magic) && memcmp(opl.song, magic, strlen(magic)) == 0;
}

////////////////////////////////////////////////////////////////////////////////
// OPL files. Each function does the writes that are due and returns the frames
// to the next ones, OPL_ENDED at the end.
////////////////////////////////////////////////////////////////////////////////

static double step_imf(void) {
    while (opl.pos + 4 <= opl.end) {
        const uint32_t delay = le16_at(opl.pos + 2);
        write_chip(0, byte_at(opl.pos), byte_at(opl.pos + 1));
        opl.pos += 4;
        if (delay) return delay * opl.unit;
    }
    return OPL_ENDED;
}

/** A register of the second chip, or of the second bank of an OPL3. */
static void write_dro(bool second, int reg, int value) {
    if (opl.chips[1]) {
        write_chip(second ? 1 : 0, reg, value);
    } else {
        write_chip(0, reg | (second ? OPL_BANK2 : 0), value);
    }
}

static double step_dro1(void) {
    while (opl.pos < opl.end) {
        int code = byte_at(opl.pos++);
        switch (code) {
            case 0:
                return (byte_at(opl.pos++) + 1) * opl.unit;
            case 1:
                opl.pos += 2;
                return (le16_at(opl.pos - 2) + 1) * opl.unit;
            case 2:
            case 3:
                opl.dro_chip = code - 2;
                break;
            case 4:  // an escape, for registers 0 to 4
                code = byte_at(opl.pos++);
                // Fall through.
            default:
                write_dro(opl.dro_chip == 1, code, byte_at(opl.pos++));
                break;
        }
    }
    return OPL_ENDED;
}

static double step_dro2(void) {
    while (opl.pos + 2 <= opl.end) {
        const int code = byte_at(opl.pos);
        const int value = byte_at(opl.pos + 1);
        opl.pos += 2;
        if (code == opl.dro_short) return (value + 1) * opl.unit;
        if (code == opl.dro_long) return ((value + 1) << 8) * opl.unit;
        write_dro(code & 0x80, opl.dro_registers[code & 0x7F], value);
    }
    return OPL_ENDED;
}

static double step_vgm(void) {
    while (opl.pos < opl.end) {
        const uint64_t pos = opl.pos;
        const int code = byte_at(pos);
        switch (code) {
            case 0x5A:  // YM3812
            case 0x5B:  // YM3526
            case 0x5C:  // Y8950
            case 0x5E:  // YMF262
                write_chip(0, byte_at(pos + 1), byte_at(pos + 2));
                break;
            case 0x5F:  // YMF262, second bank
                write_chip(0, OPL_BANK2 | byte_at(pos + 1), byte_at(pos + 2));
                break;
            case 0xAA:  // the second YM3812, YM3526
            case 0xAB:
                write_chip(1, byte_at(pos + 1), byte_at(pos + 2));
                break;
            case 0x61:
                opl.pos += 3;
                return le16_at(pos + 1) * opl.unit;
            case 0x62:
                opl.pos++;
                return 735 * opl.unit;
            case 0x63:
                opl.pos++;
                return 882 * opl.unit;
            case 0x66:
                return OPL_ENDED;
            case 0x67:  // a block of data
                opl.pos += 7 + (uint64_t) le32_at(pos + 3);
                continue;
            default:
                break;
        }
        if (code >= 0x70 && code <= 0x8F) {
            opl.pos++;
            return ((code & 15) + (code < 0x80 ? 1 : 0)) * opl.unit;
        }
        // Other chips' commands are passed over.
        if ((code >= 0x30 && code <= 0x3F) || code == 0x4F || code == 0x50) {
            opl.pos += 2;
        } else if ((code >= 0x40 && code <= 0x5F) || (code >= 0xA0 && code <= 0xBF)) {
            opl.pos += 3;
        } else if (code >= 0xC0 && code <= 0xDF) {
            opl.pos += 4;
        } else if (code >= 0xE0) {
            opl.pos += 5;
        } else {
            opl.pos++;
        }
    }
    return OPL_ENDED;
}

static double step_log(void) {
    switch (opl.format) {
        case kLogImf:  return step_imf();
        case kLogDro1: return step_dro1();
        case kLogDro2: return step_dro2();
        case kLogVgm:  return step_vgm();
    }
    return OPL_ENDED;
}

/**
 * The format from the first bytes of the file, IMF from its extension.
 *
 * @param[out]  two_chips  true if the file is for two OPL2s.
 */
static MmResult open_log(const char *filename, bool *two_chips) {
    *two_chips = false;
    if (starts_with("\x1F\x8B")) return mmresult_ex(kError, "A compressed VGM: unpack it first");
    if (starts_with("DBRAWOPL") && opl.song_size >= 26) {
        const int version = (int) le16_at(8);
        opl.unit = OPL_RATE / 1000.0;
        // 0 is an OPL2; two of them are 1 in version 2 and 2 in the older one, an OPL3 the other.
        *two_chips = byte_at(20) == (version == 2 ? 1 : 2);
        if (version == 2) {
            const int num_registers = byte_at(25);
            opl.format = kLogDro2;
            opl.dro_short = byte_at(23);
            opl.dro_long = byte_at(24);
            for (int i = 0; i < min(num_registers, 128); ++i) {
                opl.dro_registers[i] = (uint8_t) byte_at(26 + i);
            }
            opl.pos = 26 + num_registers;
            opl.end = opl.pos + (uint64_t) le32_at(12) * 2;
        } else {
            opl.format = kLogDro1;
            // The field for the hardware is one byte long in old files, else four.
            opl.pos = (byte_at(21) | byte_at(22) | byte_at(23)) ? 21 : 24;
            opl.end = opl.pos + le32_at(16);
        }
    } else if (starts_with("Vgm ") && opl.song_size >= 0x40) {
        const uint32_t version = le32_at(8);
        opl.format = kLogVgm;
        opl.unit = 1.0;
        opl.pos = version >= 0x150 && le32_at(0x34) ? 0x34 + (uint64_t) le32_at(0x34) : 0x40;
        opl.end = opl.song_size;
        *two_chips = version >= 0x151 && (le32_at(0x50) & 0x40000000);
    } else if (path_has_extension(filename, ".IMF", true)
               || path_has_extension(filename, ".WLF", true)) {
        const uint32_t size = le16_at(0);
        opl.format = kLogImf;
        opl.unit = OPL_RATE / (path_has_extension(filename, ".WLF", true) ? 700 : 560);
        if (size && size % 4 == 0 && size + 2 <= opl.song_size) {
            opl.pos = 2;
            opl.end = 2 + size;
        } else {
            opl.end = opl.song_size;
        }
    } else {
        return mmresult_ex(kError, "Not an OPL file it can play (IMF, DRO or VGM)");
    }
    opl.end = min(opl.end, opl.song_size);
    return kOk;
}

////////////////////////////////////////////////////////////////////////////////
// MIDI
////////////////////////////////////////////////////////////////////////////////

static int voice_bank(int v) {
    return v < 9 ? 0 : OPL_BANK2;
}

static const uint8_t *voice_patch(const MidiVoice *voice) {
    return voice->instrument + GENMIDI_VOICES + voice->second * GENMIDI_VOICE_SIZE;
}

/** Velocity, volume and expression in steps of the chip's level, 0.75 dB. */
static int get_attenuation(const MidiVoice *voice) {
    const MidiChannel *c = &opl.channels[voice->channel];
    const float gain = voice->velocity / 127.0f * (c->volume / 127.0f) * (c->expression / 127.0f);
    if (gain <= 0.0005f) return OPL_MAX_ATTENUATION;
    return min(OPL_MAX_ATTENUATION, (int) (-20.0f * log10f(gain) / 0.75f + 0.5f));
}

static void set_level(int v, int op, const uint8_t *operator_patch, int attenuation) {
    const int level = min(OPL_MAX_ATTENUATION, (operator_patch[OP_LEVEL] & 0x3F) + attenuation);
    write_chip(0, voice_bank(v) + OPL_REG_LEVEL + operators[v % 9] + op,
               (operator_patch[OP_SCALE] & 0xC0) | level);
}

static void set_voice_level(int v) {
    const MidiVoice *voice = &opl.voices[v];
    const uint8_t *patch = voice_patch(voice);
    const int attenuation = get_attenuation(voice);
    // The modulator is heard itself if the two are added.
    const bool additive = patch[VOICE_FEEDBACK] & 1;
    set_level(v, OPL_CARRIER, patch + VOICE_CARRIER, attenuation);
    set_level(v, 0, patch + VOICE_MODULATOR, additive ? attenuation : 0);
}

static void set_voice_pitch(int v, bool key) {
    const MidiVoice *voice = &opl.voices[v];
    const uint8_t *instrument = voice->instrument;
    const uint8_t *patch = voice_patch(voice);
    const int note = (instrument[0] & GENMIDI_FIXED_NOTE) ? instrument[GENMIDI_NOTE] : voice->note;
    const int offset = (int16_t) (patch[VOICE_OFFSET] | patch[VOICE_OFFSET + 1] << 8);
    float semitones = note + offset - 69
                      + (opl.channels[voice->channel].bend - MIDI_BEND_CENTRE)
                            * (2.0f / MIDI_BEND_CENTRE);
    if (voice->second) semitones += (instrument[GENMIDI_FINE_TUNING] / 2 - 64) / 32.0f;
    const float frequency = 440.0f * powf(2.0f, semitones / 12.0f);

    float number = 0.0f;
    int block = 0;
    for (; block < 8; ++block) {
        number = frequency * (float) (1 << (20 - block)) / 49716.0f;
        if (number < 1024.0f) break;
    }
    if (block > 7) {
        block = 7;
        number = 1023.0f;
    }
    const int fnum = min(1023, (int) (number + 0.5f));
    write_chip(0, voice_bank(v) + OPL_REG_FNUM + v % 9, fnum & 0xFF);
    write_chip(0, voice_bank(v) + OPL_REG_KEY + v % 9, (key ? 0x20 : 0) | block << 2 | fnum >> 8);
}

static void stop_voice(int v) {
    opl.voices[v].on = false;
    opl.voices[v].held = false;
    set_voice_pitch(v, false);
}

/** The voice free the longest, else the one with the oldest note. */
static int find_voice(void) {
    int best = -1;
    for (int v = 0; v < OPL_VOICES; ++v) {
        if (opl.voices[v].on) continue;
        if (best < 0 || opl.voices[v].age < opl.voices[best].age) best = v;
    }
    if (best >= 0) return best;
    best = 0;
    for (int v = 1; v < OPL_VOICES; ++v) {
        if (opl.voices[v].age < opl.voices[best].age) best = v;
    }
    stop_voice(best);
    return best;
}

static void set_operator(int v, int op, const uint8_t *patch) {
    const int base = voice_bank(v) + operators[v % 9] + op;
    write_chip(0, base + OPL_REG_TREMOLO, patch[OP_TREMOLO]);
    write_chip(0, base + OPL_REG_ATTACK, patch[OP_ATTACK]);
    write_chip(0, base + OPL_REG_SUSTAIN, patch[OP_SUSTAIN]);
    write_chip(0, base + OPL_REG_WAVEFORM, patch[OP_WAVEFORM]);
}

static void note_on(int channel, int note, int velocity) {
    const uint8_t *instrument;
    if (channel == MIDI_DRUMS) {
        if (note < MIDI_FIRST_DRUM || note > MIDI_LAST_DRUM) return;
        instrument = freedoom_genmidi
                     + (MIDI_PROGRAMS + note - MIDI_FIRST_DRUM) * FREEDOOM_INSTRUMENT_SIZE;
    } else {
        instrument = freedoom_genmidi + opl.channels[channel].program * FREEDOOM_INSTRUMENT_SIZE;
    }
    const int pan = opl.channels[channel].pan;
    const int speakers = pan < 48 ? 0x10 : pan > 80 ? 0x20 : 0x30;
    const int num_voices = (instrument[0] & GENMIDI_TWO_VOICES) ? 2 : 1;
    for (int second = 0; second < num_voices; ++second) {
        const int v = find_voice();
        opl.voices[v] = (MidiVoice){
            .on = true,
            .channel = channel,
            .note = note,
            .velocity = velocity,
            .second = second,
            .instrument = instrument,
            .age = ++opl.age,
        };
        const uint8_t *patch = voice_patch(&opl.voices[v]);
        set_operator(v, 0, patch + VOICE_MODULATOR);
        set_operator(v, OPL_CARRIER, patch + VOICE_CARRIER);
        write_chip(0, voice_bank(v) + OPL_REG_FEEDBACK + v % 9,
                   speakers | (patch[VOICE_FEEDBACK] & 0x0F));
        set_voice_level(v);
        set_voice_pitch(v, true);
    }
}

static void note_off(int channel, int note) {
    for (int v = 0; v < OPL_VOICES; ++v) {
        MidiVoice *voice = &opl.voices[v];
        if (!voice->on || voice->held || voice->channel != channel || voice->note != note) continue;
        if (opl.channels[channel].sustain) {
            voice->held = true;
        } else {
            stop_voice(v);
        }
    }
}

static void stop_channel(int channel, bool only_held) {
    for (int v = 0; v < OPL_VOICES; ++v) {
        const MidiVoice *voice = &opl.voices[v];
        if (voice->on && voice->channel == channel && (voice->held || !only_held)) stop_voice(v);
    }
}

static void set_channel_level(int channel) {
    for (int v = 0; v < OPL_VOICES; ++v) {
        if (opl.voices[v].on && opl.voices[v].channel == channel) set_voice_level(v);
    }
}

static void set_channel_pitch(int channel) {
    for (int v = 0; v < OPL_VOICES; ++v) {
        if (opl.voices[v].on && opl.voices[v].channel == channel) set_voice_pitch(v, true);
    }
}

static void set_controller(int channel, int controller, int value) {
    MidiChannel *c = &opl.channels[channel];
    switch (controller) {
        case 7:
            c->volume = value;
            set_channel_level(channel);
            break;
        case 10:
            c->pan = value;
            break;
        case 11:
            c->expression = value;
            set_channel_level(channel);
            break;
        case 64:
            c->sustain = value >= 64;
            if (!c->sustain) stop_channel(channel, true);
            break;
        case 120:  // all sound off
        case 123:  // all notes off
            stop_channel(channel, false);
            break;
        case 121:  // the controllers at their defaults
            c->volume = 100;
            c->expression = 127;
            c->bend = MIDI_BEND_CENTRE;
            c->sustain = false;
            stop_channel(channel, true);  // what the pedal held; fixed in CMM2 8.00.00RC7 1fa3071
            set_channel_level(channel);
            break;
        default:
            break;
    }
}

void audio_opl_midi_event(int status, int data1, int data2) {
    const int channel = status & 15;
    switch (status & 0xF0) {
        case 0x80:
            note_off(channel, data1);
            break;
        case 0x90:
            if (data2) {
                note_on(channel, data1, data2);
            } else {
                note_off(channel, data1);
            }
            break;
        case 0xB0:
            set_controller(channel, data1, data2);
            break;
        case 0xC0:
            opl.channels[channel].program = data1;
            break;
        case 0xE0:
            opl.channels[channel].bend = data1 | data2 << 7;
            set_channel_pitch(channel);
            break;
        default:
            break;
    }
}

/** The channels at their defaults, every voice free, the chip as an OPL3 with 18 voices. */
static void reset_midi(void) {
    for (int i = 0; i < MIDI_CHANNELS; ++i) {
        opl.channels[i] = (MidiChannel){
            .volume = 100, .expression = 127, .pan = 64, .bend = MIDI_BEND_CENTRE};
    }
    memset(opl.voices, 0, sizeof(opl.voices));
    opl.age = 0;
    write_chip(0, 0x105, 0x01);
    write_chip(0, 0x104, 0x00);
    write_chip(0, 0x01, 0x20);
    write_chip(0, 0xBD, 0x00);
}

/** A number of up to four bytes, seven bits each. */
static uint32_t read_varlen(MidiTrack *track) {
    uint32_t value = 0;
    for (int i = 0; i < 4 && track->pos < track->end; ++i) {
        const int byte = byte_at(track->pos++);
        value = value << 7 | (byte & 0x7F);
        if (!(byte & 0x80)) break;
    }
    return value;
}

static void step_track(MidiTrack *track) {
    int status = byte_at(track->pos);
    if (status & 0x80) {
        track->pos++;
    } else {
        status = track->running_status;
    }
    if (status == 0xFF) {
        const int type = byte_at(track->pos++);
        const uint32_t size = read_varlen(track);
        if (type == 0x51 && size == 3) {
            const uint32_t us = be32_at(track->pos) >> 8;
            opl.us_per_tick = (double) us / opl.division;
        } else if (type == 0x2F) {
            track->done = true;
        }
        track->pos += size;
    } else if (status == 0xF0 || status == 0xF7) {
        const uint32_t size = read_varlen(track);
        track->pos += size;
    } else if (status & 0x80) {
        const int data1 = byte_at(track->pos++) & 0x7F;
        const bool one_byte = (status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0;
        const int data2 = one_byte ? 0 : byte_at(track->pos++) & 0x7F;
        track->running_status = status;
        audio_opl_midi_event(status, data1, data2);
    } else {
        track->done = true;  // data without a status: the track is damaged
    }
    if (track->pos >= track->end) track->done = true;
    if (!track->done) track->next += read_varlen(track);
}

/** As the functions for OPL files do. */
static double step_midi(void) {
    for (;;) {
        MidiTrack *track = NULL;
        for (int i = 0; i < opl.num_tracks; ++i) {
            if (opl.tracks[i].done) continue;
            if (!track || opl.tracks[i].next < track->next) track = &opl.tracks[i];
        }
        if (!track) return OPL_ENDED;
        if (track->next > opl.tick) {
            const double ticks = (double) (track->next - opl.tick);
            opl.tick = track->next;
            return ticks * opl.us_per_tick * OPL_RATE / 1e6;
        }
        step_track(track);
    }
}

static MmResult open_midi(void) {
    if (!starts_with("MThd") || opl.song_size < 14) return mmresult_ex(kError, "Not a MIDI file");
    opl.division = byte_at(12) << 8 | byte_at(13);
    if (opl.division == 0 || (opl.division & 0x8000)) {
        return mmresult_ex(kError, "MIDI timing not supported");
    }
    opl.us_per_tick = 500000.0 / opl.division;
    uint64_t pos = 8 + (uint64_t) be32_at(4);
    while (pos + 8 <= opl.song_size && opl.num_tracks < MIDI_MAX_TRACKS) {
        const uint64_t end = pos + 8 + be32_at(pos + 4);
        if (memcmp(opl.song + pos, "MTrk", 4) == 0) {
            MidiTrack *track = &opl.tracks[opl.num_tracks++];
            track->pos = pos + 8;
            track->end = min(end, opl.song_size);
            track->next = read_varlen(track);
            track->done = track->pos >= track->end;
        }
        pos = end;
    }
    return kOk;
}

////////////////////////////////////////////////////////////////////////////////

static MmResult load_file(const char *filename) {
    FILE *f = fopen(filename, "rb");
    if (!f) return errno;
    MmResult result = kOk;
    long size = -1;
    if (fseek(f, 0, SEEK_END) == 0) size = ftell(f);
    if (size < 0 || fseek(f, 0, SEEK_SET) != 0) result = errno;
    if (SUCCEEDED(result)) {
        opl.file = malloc((size_t) size + 1);
        if (!opl.file) result = kOutOfMemory;
    }
    if (SUCCEEDED(result)) {
        opl.song = opl.file;
        opl.song_size = fread(opl.file, 1, (size_t) size, f);
        if (ferror(f)) result = errno;
    }
    fclose(f);
    return result;
}

MmResult audio_opl_start(OplMode mode, const char *filename) {
    memset(&opl, 0, sizeof(opl));
    opl.mode = mode;

    MmResult result = kOk;
    bool two_chips = false;
    switch (mode) {
        case kOplFile:
            result = load_file(filename);
            if (SUCCEEDED(result)) result = open_log(filename, &two_chips);
            break;
        case kOplMidiFile:
            result = load_file(filename);
            if (SUCCEEDED(result)) result = open_midi();
            break;
        case kOplMidiTest:
            opl.song = freedoom_tune;
            opl.song_size = freedoom_tune_size;
            result = open_midi();
            break;
        case kOplRegisters:
        case kOplMidi:
            break;
    }

    for (int i = 0; SUCCEEDED(result) && i < (two_chips ? 2 : 1); ++i) {
        opl.chips[i] = opl_chip_create();
        if (!opl.chips[i]) result = kOutOfMemory;
    }

    if (FAILED(result)) {
        audio_opl_stop();
    } else if (audio_opl_is_midi()) {
        reset_midi();
    }
    return result;
}

void audio_opl_stop(void) {
    for (int i = 0; i < 2; ++i) {
        if (opl.chips[i]) opl_chip_free(opl.chips[i]);
    }
    free(opl.file);
    memset(&opl, 0, sizeof(opl));
}

OplMode audio_opl_mode(void) {
    return opl.mode;
}

bool audio_opl_is_midi(void) {
    return opl.mode == kOplMidi || opl.mode == kOplMidiFile || opl.mode == kOplMidiTest;
}

void audio_opl_reset(void) {
    for (int i = 0; i < 2; ++i) {
        if (opl.chips[i]) opl_chip_reset(opl.chips[i]);
    }
    if (audio_opl_is_midi()) reset_midi();
}

void audio_opl_write(int reg, int value) {
    write_chip(0, reg, value);
}

bool audio_opl_frame(float frame[2]) {
    frame[0] = frame[1] = 0.0f;
    if (opl.song) {
        while (!opl.events_done && opl.due < 1.0) {
            const double frames = opl.mode == kOplFile ? step_log() : step_midi();
            if (frames < 0.0) {
                opl.events_done = true;
                opl.release = OPL_RELEASE_TIME;
            } else {
                opl.due += frames;
            }
        }
        if (opl.events_done) {
            if (opl.release == 0) return false;
            opl.release--;
        } else {
            opl.due -= 1.0;
        }
    }

    for (int i = 0; i < 2 && opl.chips[i]; ++i) {
        float part[2];
        opl_chip_frame(opl.chips[i], part);
        for (int c = 0; c < 2; ++c) frame[c] += part[c] * OPL_LEVEL;
    }
    return true;
}

int64_t audio_opl_time(int num_frames, int voices) {
    OplChip *chip = opl_chip_create();
    if (!chip) return -1;
    opl_chip_write(chip, 0x105, 0x01);
    opl_chip_write(chip, 0xBD, 0xC0);
    for (int v = 0; v < voices; ++v) {
        const int fnum = 0x157 + v * 23;
        for (int op = 0; op <= OPL_CARRIER; op += OPL_CARRIER) {
            const int base = voice_bank(v) + operators[v % 9] + op;
            opl_chip_write(chip, base + OPL_REG_TREMOLO, 0xE1);
            opl_chip_write(chip, base + OPL_REG_LEVEL, op ? 0x08 : 0x18);
            opl_chip_write(chip, base + OPL_REG_ATTACK, 0xF4);
            opl_chip_write(chip, base + OPL_REG_SUSTAIN, 0x25);
            opl_chip_write(chip, base + OPL_REG_WAVEFORM, op ? 0x01 : 0x00);
        }
        opl_chip_write(chip, voice_bank(v) + OPL_REG_FEEDBACK + v % 9, 0x36);
        opl_chip_write(chip, voice_bank(v) + OPL_REG_FNUM + v % 9, fnum & 0xFF);
        opl_chip_write(chip, voice_bank(v) + OPL_REG_KEY + v % 9, 0x20 | 4 << 2 | fnum >> 8);
    }
    const int64_t start = mmtime_now_ns();
    for (int i = 0; i < num_frames; ++i) {
        float frame[2];
        opl_chip_frame(chip, frame);
    }
    const int64_t elapsed = mmtime_now_ns() - start;
    opl_chip_free(chip);
    return elapsed;
}
