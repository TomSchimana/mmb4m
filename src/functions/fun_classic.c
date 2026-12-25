/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_classic.c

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

MmResult classic_value(MmGamepadId id, const char *what) {
    static const struct {
        const char *name;
        MmResult (*read)(MmGamepadId id, int64_t *out);
        int sign;  // of a stick: up is the larger value, for SDL it is the smaller one; 0 for a button
    } values[] = {
        { "LX", gamepad_read_left_x, 1 },
        { "LY", gamepad_read_left_y, -1 },
        { "RX", gamepad_read_right_x, 1 },
        { "RY", gamepad_read_right_y, -1 },
        { "L", gamepad_read_left_analog_button, 0 },
        { "R", gamepad_read_right_analog_button, 0 },
    };
    targ = T_INT;
    if (checkstring(what, "B")) return gamepad_read_buttons(id, &iret);
    if (checkstring(what, "T")) {
        iret = 0xA4200101;  // I2C id for Wii Classic controller.
        return kOk;
    }
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        if (!checkstring(what, values[i].name)) continue;
        ON_FAILURE_RETURN(values[i].read(id, &iret));
        iret = values[i].sign ? gamepad_axis_to_byte(values[i].sign * iret) : gamepad_trigger_to_byte(iret);
        return kOk;
    }
    return kGamepadUnknownFunction;
}

/** CLASSIC({B|LX|LY|RX|RY|L|R|T} [, i2c]) */
void fun_classic(void) {
    if (mmb_features.gamepad_type != kGamepadTypeCmm2) {
        ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);
    }

    getargs(&ep, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) {
        ERROR_ARGUMENT_COUNT;
        return;
    }
    const int wii_i2c = (argc == 3) ? getint(argv[2], 1, 3) : 3;
    ON_FAILURE_ERROR(classic_value(gamepad_transform_wii_i2c(wii_i2c), argv[0]));
}
