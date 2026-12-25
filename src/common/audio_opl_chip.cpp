/*-*****************************************************************************

MMBasic for Linux (MMB4L)

audio_opl_chip.cpp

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

// ymfm's YMF262 for audio_opl.c, after Peter Mather's OPLChip.cpp (CMM2).

#include <exception>

#include "audio_opl_chip.h"
#include "../third_party/ymfm/ymfm_opl.h"

static constexpr float CHIP_RATE = 14318180.0f / 288.0f;
static constexpr float OUTPUT_RATE = 44100.0f;
static constexpr unsigned QUEUE_SIZE = 256;

/**
 * Writes wait in a queue and are applied one for each sample of the chip, as a real one takes
 * them: it acts on a key only at its next sample, so a key let go and struck again at once
 * would never reach it.
 */
struct OplChip {
    ymfm::ymfm_interface host;  // its defaults: no timers, no interrupts, no memory
    ymfm::ymf262 opl;
    float position = 1.0f;  // of the output between 'previous' and 'current'
    float previous[2] = {0.0f, 0.0f};
    float current[2] = {0.0f, 0.0f};
    uint16_t queue_reg[QUEUE_SIZE];
    uint8_t queue_value[QUEUE_SIZE];
    unsigned head = 0;
    unsigned tail = 0;

    OplChip() : opl(host) { opl.reset(); }

    void apply_next() {
        const unsigned i = head++ % QUEUE_SIZE;
        if (queue_reg[i] & 0x100) {
            opl.write_address_hi(queue_reg[i] & 0xFF);
        } else {
            opl.write_address(queue_reg[i] & 0xFF);
        }
        opl.write_data(queue_value[i]);
    }

    void step() {
        if (head != tail) apply_next();
        ymfm::ymf262::output_data out;
        opl.generate(&out, 1);
        for (int c = 0; c < 2; ++c) {
            previous[c] = current[c];
            current[c] = (float) out.data[c];
        }
    }
};

extern "C" OplChip *opl_chip_create(void) {
    try {
        return new OplChip();
    } catch (const std::exception &) {
        return nullptr;
    }
}

extern "C" void opl_chip_free(OplChip *chip) {
    delete chip;
}

extern "C" void opl_chip_reset(OplChip *chip) {
    chip->head = chip->tail;
    chip->opl.reset();
}

extern "C" void opl_chip_write(OplChip *chip, int reg, int value) {
    if (chip->tail - chip->head == QUEUE_SIZE) chip->apply_next();
    const unsigned i = chip->tail++ % QUEUE_SIZE;
    chip->queue_reg[i] = (uint16_t) (reg & 0x1FF);
    chip->queue_value[i] = (uint8_t) value;
}

extern "C" void opl_chip_frame(OplChip *chip, float frame[2]) {
    while (chip->position >= 1.0f) {
        chip->step();
        chip->position -= 1.0f;
    }
    for (int c = 0; c < 2; ++c) {
        frame[c] = chip->previous[c] + (chip->current[c] - chip->previous[c]) * chip->position;
    }
    chip->position += CHIP_RATE / OUTPUT_RATE;
}
