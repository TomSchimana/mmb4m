/*
 * SAM, Software Automatic Mouth: English text to phonemes, and phonemes to sound.
 *
 * The program is from 1982, by Don't Ask Software (now SoftVoice, Inc.). This is
 * the C version of github.com/s-macke/SAM as Peter Mather has it in the firmware
 * of the Colour Maximite 2 (UKTailwind/CMM2V1.5: Src/sam.c, render.c, reciter.c).
 * For the licence Peter Mather names github.com/Imrane03/better-sam, which carries
 * the Unlicense; its text is in LICENSE-sam.
 *
 */

#ifndef SAM_H
#define SAM_H

#include <stddef.h>
#include <stdint.h>

#define SAM_SAMPLE_RATE 22050
#define SAM_TEXT_SIZE 256

/**
 * Turns English into phonemes, in place.
 *
 * @param  text  Ends with a '['; the phonemes end with a character 155.
 * @return       0 for a character it has no rule for.
 */
int sam_text_to_phonemes(char text[SAM_TEXT_SIZE]);

/**
 * Speaks phonemes.
 *
 * @param[out] samples  16 bits, mono, valid until the next call.
 * @return              Their number, 0 if the phonemes are not valid or there is no memory.
 */
size_t sam_speak(const char phonemes[SAM_TEXT_SIZE], unsigned char speed_, unsigned char pitch_,
                 unsigned char mouth_, unsigned char throat_, const int16_t **samples);

#endif
