// The instruments and the test tune of PLAY MIDI, from Freedoom (BSD-3-Clause, see freedoom_midi.c).

#if !defined(FREEDOOM_MIDI_H)
#define FREEDOOM_MIDI_H

#define FREEDOOM_INSTRUMENT_SIZE  36
#define FREEDOOM_GENMIDI_SIZE     (175 * FREEDOOM_INSTRUMENT_SIZE)

/** The 128 General MIDI programs, then the drums of notes 35 to 81. */
extern const unsigned char freedoom_genmidi[];

/** A MIDI file. */
extern const unsigned char freedoom_tune[];
extern const unsigned int freedoom_tune_size;

#endif
