/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_device.c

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

#include <stdint.h>

#include "../common/gamepad.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "fun_mouse.h"
#include "fun_nunchuk.h"

/** DEVICE(GAMEPAD id%, funct) */
MmResult fun_device_gamepad(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ON_FAILURE_RETURN(kArgumentCount);
    MmGamepadId gamepad_id = (argc == 3) ? getint(argv[0], 1, 4) : 1;
    const char *funct = argv[argc - 1];
    const char *p2;

    if (mmb_features.gamepad_type == kGamepadTypePicomiteUsb) {
        gamepad_id -= 2;
        if (FAILED(gamepad_open(gamepad_id)) && !checkstring(funct, "RAW")) {
            targ = T_INT;  // as on the PicoMite, where a gamepad that is not there reads as 0
            iret = 0;
            return kOk;
        }
    }

    MmResult result = kOk;
    bool is_trigger = false;
    targ = T_INT;
    if ((p2 = checkstring(funct, "B"))) {
        result = gamepad_read_buttons(gamepad_id, &iret);
        return result;
    } else if ((p2 = checkstring(funct, "LX"))) {
        result = gamepad_read_left_x(gamepad_id, &iret);
    } else if ((p2 = checkstring(funct, "LY"))) {
        result = gamepad_read_left_y(gamepad_id, &iret);
    } else if ((p2 = checkstring(funct, "RX"))) {
        result = gamepad_read_right_x(gamepad_id, &iret);
    } else if ((p2 = checkstring(funct, "RY"))) {
        result = gamepad_read_right_y(gamepad_id, &iret);
    } else if ((p2 = checkstring(funct, "L"))) {
        result = gamepad_read_left_analog_button(gamepad_id, &iret);
        is_trigger = true;
    } else if ((p2 = checkstring(funct, "R"))) {
        result = gamepad_read_right_analog_button(gamepad_id, &iret);
        is_trigger = true;
    } else if ((p2 = checkstring(funct, "H"))) {
        return gamepad_read_hat(gamepad_id, &iret);
    } else if ((p2 = checkstring(funct, "T"))) {
        return gamepad_read_type(gamepad_id, &iret);
    } else if (checkstring(funct, "RAW")) {
        ERROR_NOT_SUPPORTED_ON_PLATFORM;  // SDL does not pass on a gamepad's reports
    } else {
        static const char *const sensors[] = { "GX", "GY", "GZ", "AX", "AY", "AZ" };
        for (int i = 0; i < 6; ++i) {
            if (!checkstring(funct, sensors[i])) continue;
            return gamepad_read_sensor(gamepad_id, i < 3 ? kGamepadGyro : kGamepadAccelerometer,
                                       i % 3, &iret);
        }
        result = kGamepadUnknownFunction;
    }

    if (SUCCEEDED(result)) {
        switch (mmb_features.gamepad_type) {
            case kGamepadTypeMmb4w:
            case kGamepadTypePicomiteUsb:
                iret = is_trigger ? gamepad_trigger_to_byte(iret) : gamepad_axis_to_byte(iret);
                break;
            default:
                // Do nothing.
                break;
        }
    }

    return result;
}

void fun_device(void) {
    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(ep, "GAMEPAD"))) {
        result = fun_device_gamepad(p);
    } else if ((p = checkstring(ep, "MOUSE"))) {
        result = fun_device_mouse(p);
    } else if ((p = checkstring(ep, "WII")) || (p = checkstring(ep, "CLASSIC"))) {
        result = classic_value(gamepad_transform_wii_i2c(3), p);
    } else if ((p = checkstring(ep, "NUNCHUCK"))) {
        result = nunchuk_value(gamepad_transform_wii_i2c(3), p);
    } else {
        ERROR_UNKNOWN_SUBFUNCTION("DEVICE");
    }
    ON_FAILURE_ERROR(result);
}
