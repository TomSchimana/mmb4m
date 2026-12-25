/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_wii.c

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

#include "../common/error.h"
#include "../common/gamepad.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/commandtbl.h"
#include "cmd_wii.h"

#define PICOMITE_CONNECTOR  3

static MmResult open_nunchuk(int i2c, const char *z_interrupt, const char *c_interrupt,
                             bool any_button) {
    const MmGamepadId id = gamepad_transform_wii_i2c(i2c);
    if (gamepad_is_open(id)) return mmresult_ex(kError, "I2C already OPEN");
    return gamepad_open_nunchuk(id, z_interrupt, c_interrupt, any_button);
}

static MmResult close_controller(int i2c, bool is_nunchuk) {
    const MmGamepadId id = gamepad_transform_wii_i2c(i2c);
    if (!gamepad_is_open(id) || gamepad_is_nunchuk(id) != is_nunchuk) return kGamepadNotOpen;
    return gamepad_close(id);
}

MmResult cmd_wii_classic_do(const char *p) {
    const char *p2;
    if ((p2 = checkstring(p, "OPEN"))) {
        getargs(&p2, 3, DELIM_COMMA);
        if (argc == 2) return kArgumentCount;
        const char *interrupt = has_arg(0) ? GetIntAddress(argv[0]) : NULL;
        const uint16_t bitmask = has_arg(2) ? getint(argv[2], 0, GAMEPAD_BITMASK_ALL)
                                            : GAMEPAD_BITMASK_ALL;
        const MmGamepadId id = gamepad_transform_wii_i2c(PICOMITE_CONNECTOR);
        if (gamepad_is_open(id)) return mmresult_ex(kError, "I2C already OPEN");
        ON_FAILURE_RETURN(gamepad_open(id));
        return interrupt ? gamepad_interrupt_enable(id, interrupt, bitmask) : kOk;
    } else if ((p2 = checkstring(p, "CLOSE"))) {
        if (!parse_is_end(p2)) return kUnexpectedText;
        return close_controller(PICOMITE_CONNECTOR, false);
    }
    ERROR_UNKNOWN_SUBCOMMAND("WII");
    return kOk;
}

MmResult cmd_wii_nunchuck_do(const char *p) {
    const char *p2;
    if ((p2 = checkstring(p, "OPEN"))) {
        getargs(&p2, 1, DELIM_COMMA);
        const char *interrupt = has_arg(0) ? GetIntAddress(argv[0]) : NULL;
        // On the CMM2 it is the Z button's only.
        const bool is_cmm2 = mmb_features.gamepad_type == kGamepadTypeCmm2;
        return open_nunchuk(PICOMITE_CONNECTOR, interrupt, NULL, !is_cmm2);
    } else if ((p2 = checkstring(p, "CLOSE"))) {
        if (!parse_is_end(p2)) return kUnexpectedText;
        return close_controller(PICOMITE_CONNECTOR, true);
    }
    ERROR_UNKNOWN_SUBCOMMAND("WII NUNCHUCK");
    return kOk;
}

MmResult cmd_controller_nunchuk(const char *p) {
    if (mmb_features.gamepad_type != kGamepadTypeCmm2) return kUnsupportedOnCurrentDevice;
    const char *p2;
    if ((p2 = checkstring(p, "OPEN"))) {
        getargs(&p2, 5, DELIM_COMMA);
        const int i2c = has_arg(0) ? getint(argv[0], 1, 3) : 3;
        const char *z_interrupt = has_arg(2) ? GetIntAddress(argv[2]) : NULL;
        const char *c_interrupt = has_arg(4) ? GetIntAddress(argv[4]) : NULL;
        return open_nunchuk(i2c, z_interrupt, c_interrupt, false);
    } else if ((p2 = checkstring(p, "CLOSE"))) {
        getargs(&p2, 1, DELIM_COMMA);
        return close_controller(has_arg(0) ? getint(argv[0], 1, 3) : 3, true);
    }
    ERROR_UNKNOWN_SUBCOMMAND("CONTROLLER NUNCHUK");
    return kOk;
}

/** WII ..., which is CONTROLLER ... on the CMM2 and the Classic on the PicoMite */
void cmd_wii(void) {
    if (mmb_features.gamepad_type == kGamepadTypeCmm2) {
        cmd_device();
    } else {
        ON_FAILURE_ERROR(cmd_wii_classic_do(cmdline));
    }
}

/** WII NUNCHUCK ... */
void cmd_wii_nunchuck(void) {
    ON_FAILURE_ERROR(cmd_wii_nunchuck_do(cmdline));
}
