/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_nunchuk.c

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

#include "../common/gamepad.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "fun_nunchuk.h"

MmResult nunchuk_value(MmGamepadId id, const char *what) {
    if (!gamepad_is_nunchuk(id)) return kGamepadNotOpen;
    GamepadNunchuk n;
    ON_FAILURE_RETURN(gamepad_read_nunchuk(id, &n));
    const int zero = NUNCHUK_ACCEL_ZERO;
    const int one = NUNCHUK_ACCEL_ZERO + NUNCHUK_ACCEL_ONE_G;
    const struct {
        const char *name;
        int64_t value;
    } values[] = {
        { "JX", n.stick_x }, { "JXL", 0 },   { "JXC", 128 }, { "JXR", 255 },
        { "JY", n.stick_y }, { "JYB", 0 },   { "JYC", 128 }, { "JYT", 255 },
        { "AX", n.accel[0] }, { "AX0", zero }, { "AX1", one },
        { "AY", n.accel[1] }, { "AY0", zero }, { "AY1", one },
        { "AZ", n.accel[2] }, { "AZ0", zero }, { "AZ1", one },
        { "Z", n.z },
        { "C", n.c },
        // A CMM2 opens a Classic as a Nunchuk too, and by this a program sees that it has the
        // Classic's buttons. The PicoMite refuses one, so there it is always a Nunchuk.
        { "T", mmb_features.gamepad_type == kGamepadTypeCmm2 ? 0xA4200101 : 0xA4200000 },
    };
    targ = T_INT;
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        if (!checkstring(what, values[i].name)) continue;
        iret = values[i].value;
        return kOk;
    }
    return kGamepadUnknownFunction;
}

/** NUNCHUK(what [, i2c]) */
void fun_nunchuk(void) {
    if (mmb_features.gamepad_type != kGamepadTypeCmm2) {
        ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);
    }
    getargs(&ep, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_ARGUMENT_COUNT;
    const int wii_i2c = (argc == 3) ? getint(argv[2], 1, 3) : 3;
    ON_FAILURE_ERROR(nunchuk_value(gamepad_transform_wii_i2c(wii_i2c), argv[0]));
}
