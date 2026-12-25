/*-*****************************************************************************

MMBasic for Linux (MMB4L)

gamepad.h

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

#if !defined(MMBASIC_GAMEPAD_H)
#define MMBASIC_GAMEPAD_H

#include <stdbool.h>

#include "mmresult.h"

/** Bitmask to pass to gamepad_open() to interrupt on all digital button presses. */
#define GAMEPAD_BITMASK_ALL  0b111111111111111

typedef enum {
    kButtonR      = 0x01,
    kButtonStart  = 0x02,
    kButtonHome   = 0x04,
    kButtonSelect = 0x08,
    kButtonL      = 0x10,
    kButtonDown   = 0x20,
    kButtonRight  = 0x40,
    kButtonUp     = 0x80,
    kButtonLeft   = 0x100,
    kButtonZR     = 0x200,
    kButtonX      = 0x400,
    kButtonA      = 0x800,
    kButtonY      = 0x1000,
    kButtonB      = 0x2000,
    kButtonZL     = 0x4000,
} GamepadButton;

typedef int32_t MmGamepadId;

/** A Nunchuk's accelerometer: what it says at rest, and how much more for one g. */
#define NUNCHUK_ACCEL_ZERO  512
#define NUNCHUK_ACCEL_ONE_G  200

/** What a Nunchuk would say, read from a gamepad: the values are 0 to 255, the acceleration 0 to 1023. */
typedef struct {
    int stick_x;
    int stick_y;   // 255 is up
    int accel[3];  // to the left, to the back, up
    bool z;
    bool c;
} GamepadNunchuk;

typedef enum {
    kGamepadGyro,
    kGamepadAccelerometer,
} GamepadSensor;

MmResult gamepad_init();
MmResult gamepad_term();
MmResult gamepad_info(MmGamepadId id, char *buf);
MmResult gamepad_open(MmGamepadId id);
MmResult gamepad_close(MmGamepadId id);
MmResult gamepad_close_all();
MmResult gamepad_interrupt_disable(MmGamepadId id);
MmResult gamepad_interrupt_enable(MmGamepadId id, const char *interrupt, uint16_t bitmask);
MmResult gamepad_on_analog(int32_t sdlId, uint8_t sdlAxis, int16_t value);
MmResult gamepad_on_button_down(int32_t sdlId, uint8_t sdlButton);
MmResult gamepad_on_button_up(int32_t sdlId, uint8_t sdlButton);

/**
 * Opens a gamepad as a Nunchuk: the left stick or the d-pad is its stick, A or a trigger its Z,
 * B or a shoulder button its C. Either interrupt may be NULL; with any_button the
 * first is for both, and both pressed together are one call.
 */
MmResult gamepad_open_nunchuk(MmGamepadId id, const char *z_interrupt, const char *c_interrupt,
                              bool any_button);

bool gamepad_is_open(MmGamepadId id);
bool gamepad_is_nunchuk(MmGamepadId id);
MmResult gamepad_read_nunchuk(MmGamepadId id, GamepadNunchuk *out);

/** The d-pad: 0 for up, then clockwise to 7 for up and left; 255 if it is not pressed. */
MmResult gamepad_read_hat(MmGamepadId id, int64_t *out);

/** An axis of a sensor in the units of a PS4's own reports; 0 if the gamepad does not have it. */
MmResult gamepad_read_sensor(MmGamepadId id, GamepadSensor sensor, int axis, int64_t *out);

/** The kind of gamepad, by the PicoMite's numbers: 128 for a PS4's ... */
MmResult gamepad_read_type(MmGamepadId id, int64_t *out);

/** A stick's -32768 to 32767 as 0 to 255, with some play around the centre. */
int gamepad_axis_to_byte(int value);

/** A trigger's 0 to 32767 as 0 to 255. */
int gamepad_trigger_to_byte(int value);

MmResult gamepad_read_buttons(MmGamepadId id, int64_t *out);
MmResult gamepad_read_left_x(MmGamepadId id, int64_t *out);
MmResult gamepad_read_left_y(MmGamepadId id, int64_t *out);
MmResult gamepad_read_right_x(MmGamepadId id, int64_t *out);
MmResult gamepad_read_right_y(MmGamepadId id, int64_t *out);
MmResult gamepad_read_left_analog_button(MmGamepadId id, int64_t *out);
MmResult gamepad_read_right_analog_button(MmGamepadId id, int64_t *out);
MmResult gamepad_rumble(MmGamepadId id, uint16_t low_freq, uint16_t high_freq,
                        uint32_t duration_ms);
MmResult gamepad_rumble_triggers(MmGamepadId id, uint16_t left, uint16_t right,
                                 uint32_t duration_ms);
MmResult gamepad_set_led(MmGamepadId id, uint8_t red, uint8_t green, uint8_t blue);

/**
 * Transforms CMM2 Wii Classic Controller i2c channel to a corresponding MmGamepadId.
 */
MmGamepadId gamepad_transform_wii_i2c(int32_t i2c);

#endif // #if !defined(MMBASIC_GAMEPAD_H)
