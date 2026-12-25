/*-*****************************************************************************

MMBasic for Linux (MMB4L)

gamepad.c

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

#include <math.h>

#include "../Configuration.h"
#include "cstring.h"
#include "error.h"
#include "events.h"
#include "gamepad.h"
#include "gamepad_private.h"
#include "interrupt.h"
#include "utility.h"

#define MAX_GAMEPADS  4

// The Nunchuk's buttons, as programs that take either controller have them: Z is A and C is B.
// The triggers and the shoulder buttons are where the fingers are on a Nunchuk.
#define NUNCHUK_Z  (kButtonA | kButtonZL | kButtonZR)
#define NUNCHUK_C  (kButtonB | kButtonL | kButtonR)

#define CHECK_GAMEPAD_OPEN(id) \
    if (id < 1 || id > MAX_GAMEPADS) return kGamepadInvalidId; \
    GamepadDevice *gamepad = &gamepad_devices[id]; \
    if (!gamepad->controller) return kGamepadNotOpen;

static const SDL_GameControllerAxis SUPPORTED_SDL_CONTROLLER_AXES[] = {
    SDL_CONTROLLER_AXIS_LEFTX,
    SDL_CONTROLLER_AXIS_LEFTY,
    SDL_CONTROLLER_AXIS_RIGHTX,
    SDL_CONTROLLER_AXIS_RIGHTY,
    SDL_CONTROLLER_AXIS_TRIGGERLEFT,
    SDL_CONTROLLER_AXIS_TRIGGERRIGHT,
    SDL_CONTROLLER_AXIS_MAX
};

static const SDL_GameControllerButton SUPPORTED_SDL_CONTROLLER_BUTTONS[] = {
    SDL_CONTROLLER_BUTTON_A,
    SDL_CONTROLLER_BUTTON_B,
    SDL_CONTROLLER_BUTTON_X,
    SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_BACK,
    SDL_CONTROLLER_BUTTON_GUIDE,
    SDL_CONTROLLER_BUTTON_START,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
    SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
    SDL_CONTROLLER_BUTTON_DPAD_UP,
    SDL_CONTROLLER_BUTTON_DPAD_DOWN,
    SDL_CONTROLLER_BUTTON_DPAD_LEFT,
    SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
    SDL_CONTROLLER_BUTTON_MAX
};

static bool gamepad_initialised = false;
GamepadDevice gamepad_devices[MAX_GAMEPADS + 1]; // 0'th element is unused.

static MmResult gamepad_api_error() {
    const char* emsg = SDL_GetError();
    if (!emsg) emsg = "none";
    return mmresult_ex(kGamepadApiError, "Gamepad error: %s", emsg);
}

MmResult gamepad_init() {
    if (gamepad_initialised) return kOk;
    MmResult result = events_init();
    if (FAILED(result)) return result;

    memset(gamepad_devices, 0, sizeof(gamepad_devices));
    for (MmGamepadId id = 1; id <= MAX_GAMEPADS; ++id) {
        gamepad_devices[id].id = id;
    }

    // Configure SDL so that controllers send events.
    SDL_GameControllerEventState(SDL_ENABLE);

    gamepad_initialised = true;
    return kOk;
}

MmResult gamepad_term() {
    if (!gamepad_initialised) return kOk;
    MmResult result = gamepad_close_all();
    gamepad_initialised = false;
    return result;
}

MmResult gamepad_info(MmGamepadId id, char *buf) {
    if (!gamepad_initialised) gamepad_init();
    buf[0] = '\0';
    if (SDL_NumJoysticks() < id) return kGamepadNotFound;
    SDL_GameController *controller = SDL_GameControllerOpen(id - 1);
    if (!controller) {
        return gamepad_api_error();
    }
    char *mapping = SDL_GameControllerMapping(controller);
    if (!mapping) {
        return gamepad_api_error();
    }
    cstring_cpy(buf, mapping, MAXSTRLEN);
    return kOk;
}

MmResult gamepad_interrupt_disable(MmGamepadId id) {
    CHECK_GAMEPAD_OPEN(id);
    gamepad->interrupt_bitmask = 0x0;
    interrupt_disable(kInterruptGamepad1 + id - 1);
    return kOk;
}

MmResult gamepad_interrupt_enable(MmGamepadId id, const char *interrupt, uint16_t bitmask) {
    CHECK_GAMEPAD_OPEN(id);
    gamepad->interrupt_bitmask = bitmask;
    interrupt_enable(kInterruptGamepad1 + id - 1, interrupt);
    return kOk;
}

static inline MmResult gamepad_on_button_down_internal(GamepadDevice *gamepad,
                                                       SDL_GameControllerButton sdlButton);

static inline MmResult gamepad_on_analog_internal(GamepadDevice *gamepad,
                                                  SDL_GameControllerAxis sdlAxis, int16_t value);

MmResult gamepad_open(MmGamepadId id) {
    if (!gamepad_initialised) gamepad_init();
    if (id < 1 || id > 4) return kGamepadInvalidId;
    GamepadDevice *gamepad = &gamepad_devices[id];
    if (gamepad->controller) return kOk; // Safe to open an already open controller.

    gamepad->joystick = SDL_JoystickOpen(id - 1);
    if (!gamepad->joystick) {
        return gamepad_api_error();
    }
    gamepad->controller = SDL_GameControllerOpen(id - 1);
    if (!gamepad->controller) {
        return gamepad_api_error();
    }
    gamepad->sdlId = SDL_JoystickInstanceID(gamepad->joystick);

    // Read initial button state because buttons may already be down before event
    // processing starts,
    // TODO: Eliminate the cache entirely and always directly query the controller ?
    MmResult result = kOk;
    gamepad->buttons = 0x0;
    gamepad->interrupt_bitmask = 0x0; // So no interrupts are fired.
    for (size_t i = 0; SUCCEEDED(result); ++i) {
        const SDL_GameControllerButton sdlButton = SUPPORTED_SDL_CONTROLLER_BUTTONS[i];
        if (sdlButton == SDL_CONTROLLER_BUTTON_MAX) break;
        if (SDL_GameControllerGetButton(gamepad->controller, sdlButton)) {
            gamepad_on_button_down_internal(gamepad, sdlButton);
        }
    }

    // Read initial axes state.
    for (size_t i = 0; SUCCEEDED(result); ++i) {
        const SDL_GameControllerAxis sdlAxis = SUPPORTED_SDL_CONTROLLER_AXES[i];
        if (sdlAxis == SDL_CONTROLLER_AXIS_MAX) break;
        result = gamepad_on_analog_internal(gamepad, sdlAxis,
                                            SDL_GameControllerGetAxis(gamepad->controller,
                                                                      sdlAxis));
    }

    return result;
}

MmResult gamepad_close(MmGamepadId id) {
    if (!gamepad_initialised) gamepad_init();
    if (id < 1 || id > 4) return kGamepadInvalidId;
    GamepadDevice *gamepad = &gamepad_devices[id];
    if (!gamepad->controller) return kOk;

    if (gamepad->controller) {
        SDL_GameControllerClose(gamepad->controller);
        SDL_JoystickClose(gamepad->joystick);
        memset(gamepad, 0x0, sizeof(GamepadDevice));
        gamepad->sdlId = -1;
        gamepad->id = id;
    }

    interrupt_disable(kInterruptGamepad1 + id - 1);
    interrupt_disable(kInterruptNunchukC1 + id - 1);

    return kOk;
}

MmResult gamepad_close_all() {
    MmResult result = kOk;
    for (MmGamepadId id = 1; id <= MAX_GAMEPADS; ++id) {
        MmResult r = gamepad_close(id);
        if (SUCCEEDED(result)) result = r;
    }
    return result;
}

/** Calls for the interrupts of the buttons of a Nunchuk that have gone down. */
static void gamepad_check_nunchuk(GamepadDevice *gamepad) {
    if (!gamepad->is_nunchuk) return;
    const bool z = gamepad->buttons & NUNCHUK_Z;
    const bool c = gamepad->buttons & NUNCHUK_C;
    if (z && !gamepad->nunchuk_z) interrupt_fire(kInterruptGamepad1 + gamepad->id - 1);
    if (c && !gamepad->nunchuk_c) {
        // Both together are one call then, as on the PicoMite.
        interrupt_fire((gamepad->nunchuk_any ? kInterruptGamepad1 : kInterruptNunchukC1)
                       + gamepad->id - 1);
    }
    gamepad->nunchuk_z = z;
    gamepad->nunchuk_c = c;
}

static inline MmResult gamepad_on_analog_internal(GamepadDevice *gamepad,
                                                  SDL_GameControllerAxis sdlAxis, int16_t value) {
    CHECK_PARAM(gamepad != NULL);

    switch (sdlAxis) {
        case SDL_CONTROLLER_AXIS_LEFTX:
            gamepad->left_analog_x = value;
            break;
        case SDL_CONTROLLER_AXIS_LEFTY:
            gamepad->left_analog_y = value;
            break;
        case SDL_CONTROLLER_AXIS_RIGHTX:
            gamepad->right_analog_x = value;
            break;
        case SDL_CONTROLLER_AXIS_RIGHTY:
            gamepad->right_analog_y = value;
            break;
        case SDL_CONTROLLER_AXIS_TRIGGERLEFT:
            gamepad->left_analog_button = value;
            if (value > SDL_JOYSTICK_AXIS_MAX / 2) {
                gamepad->buttons |= kButtonZL;
            } else {
                gamepad->buttons &= ~kButtonZL;
            }
            break;
        case SDL_CONTROLLER_AXIS_TRIGGERRIGHT:
            gamepad->right_analog_button = value;
            if (value > SDL_JOYSTICK_AXIS_MAX / 2) {
                gamepad->buttons |= kButtonZR;
            } else {
                gamepad->buttons &= ~kButtonZR;
            }
            break;
        default:
            return INTERNAL_FAULT_EX("invalid SDL controller axis: %d", sdlAxis);
    }
    gamepad_check_nunchuk(gamepad);

    return kOk;
}

MmResult gamepad_on_analog(int32_t sdlId, uint8_t sdlAxis, int16_t value) {
    GamepadDevice *gamepad = NULL;
    for (MmGamepadId i = 1; i <= MAX_GAMEPADS; ++i) {
        if (sdlId == gamepad_devices[i].sdlId) {
            gamepad = &gamepad_devices[i];
            break;
        }
    }
    return gamepad_on_analog_internal(gamepad, sdlAxis, value);
}

static inline GamepadButton gamepad_map_button(SDL_GameControllerButton sdlButton) {
    switch (sdlButton) {
        case SDL_CONTROLLER_BUTTON_A:             return kButtonA;
        case SDL_CONTROLLER_BUTTON_B:             return kButtonB;
        case SDL_CONTROLLER_BUTTON_X:             return kButtonX;
        case SDL_CONTROLLER_BUTTON_Y:             return kButtonY;
        case SDL_CONTROLLER_BUTTON_BACK:          return kButtonSelect;
        case SDL_CONTROLLER_BUTTON_GUIDE:         return kButtonHome;
        case SDL_CONTROLLER_BUTTON_START:         return kButtonStart;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK:     return 0x0; // UNSUPPORTED
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK:    return 0x0; // UNSUPPORTED
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return kButtonL;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return kButtonR;
        case SDL_CONTROLLER_BUTTON_DPAD_UP:       return kButtonUp;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return kButtonDown;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return kButtonLeft;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return kButtonRight;
        default: {
            printf("Unknown button: %d\n", sdlButton);
            return 0x0;
        }
    }
}

static inline MmResult gamepad_on_button_down_internal(GamepadDevice *gamepad,
                                                       SDL_GameControllerButton sdlButton) {
    CHECK_PARAM(gamepad != NULL);

    const GamepadButton btn = gamepad_map_button(sdlButton);
    gamepad->buttons |= btn;
    if (btn & gamepad->interrupt_bitmask) {
        interrupt_fire(kInterruptGamepad1 + gamepad->id - 1);
    }
    gamepad_check_nunchuk(gamepad);
    return kOk;
}

MmResult gamepad_on_button_down(int32_t sdlId, uint8_t sdlButton) {
    for (MmGamepadId id = 1; id <= MAX_GAMEPADS; ++id) {
        if (sdlId == gamepad_devices[id].sdlId) {
            return gamepad_on_button_down_internal(&gamepad_devices[id], sdlButton);
        }
    }
    return INTERNAL_FAULT;
}

MmResult gamepad_on_button_up(int32_t sdlId, uint8_t sdlButton) {
    for (MmGamepadId id = 1; id <= MAX_GAMEPADS; ++id) {
        if (sdlId == gamepad_devices[id].sdlId) {
            gamepad_devices[id].buttons &= ~gamepad_map_button(sdlButton);
            gamepad_check_nunchuk(&gamepad_devices[id]);
            return kOk;
        }
    }
    return INTERNAL_FAULT;
}

MmResult gamepad_read_buttons(MmGamepadId id, int64_t *out) {
    CHECK_GAMEPAD_OPEN(id);
    *out = gamepad->buttons;
    // printf("0x%lx\n", *out);
    return kOk;
}

MmResult gamepad_read_left_x(MmGamepadId id, int64_t *out) {
    CHECK_GAMEPAD_OPEN(id);
    *out = gamepad->left_analog_x;
    return kOk;
}

MmResult gamepad_read_left_y(MmGamepadId id, int64_t *out) {
    CHECK_GAMEPAD_OPEN(id);
    *out = gamepad->left_analog_y;
    return kOk;
}

MmResult gamepad_read_right_x(MmGamepadId id, int64_t *out) {
    CHECK_GAMEPAD_OPEN(id);
    *out = gamepad->right_analog_x;
    return kOk;
}

MmResult gamepad_read_right_y(MmGamepadId id, int64_t *out) {
    CHECK_GAMEPAD_OPEN(id);
    *out = gamepad->right_analog_y;
    return kOk;
}

MmResult gamepad_read_left_analog_button(MmGamepadId id, int64_t *out) {
    CHECK_GAMEPAD_OPEN(id);
    *out = gamepad->left_analog_button;
    return kOk;
}

MmResult gamepad_read_right_analog_button(MmGamepadId id, int64_t *out) {
    CHECK_GAMEPAD_OPEN(id);
    *out = gamepad->right_analog_button;
    return kOk;
}

int gamepad_axis_to_byte(int value) {
    if (value < INT16_MIN) return 0;
    if (value > INT16_MAX) return 255;
    if (value >= -3072 && value <= 3072) return 128;  // Allow some play in joystick center.
    return 128 + value / 256;
}

int gamepad_trigger_to_byte(int value) {
    return value < 0 ? 0 : value / 128;
}

bool gamepad_is_open(MmGamepadId id) {
    return id >= 1 && id <= MAX_GAMEPADS && gamepad_devices[id].controller;
}

bool gamepad_is_nunchuk(MmGamepadId id) {
    return gamepad_is_open(id) && gamepad_devices[id].is_nunchuk;
}

/** The values of a sensor in SDL's units and axes; false if the gamepad does not have it. */
static bool gamepad_sdl_sensor(GamepadDevice *gamepad, GamepadSensor sensor, float *values) {
#if SDL_VERSION_ATLEAST(2,0,14)
    const SDL_SensorType type = sensor == kGamepadGyro ? SDL_SENSOR_GYRO : SDL_SENSOR_ACCEL;
    if (!SDL_GameControllerHasSensor(gamepad->controller, type)) return false;
    if (!SDL_GameControllerIsSensorEnabled(gamepad->controller, type)) {
        SDL_GameControllerSetSensorEnabled(gamepad->controller, type, SDL_TRUE);
    }
    return SDL_GameControllerGetSensorData(gamepad->controller, type, values, 3) == 0;
#else
    return false;
#endif
}

MmResult gamepad_open_nunchuk(MmGamepadId id, const char *z_interrupt, const char *c_interrupt,
                              bool any_button) {
    ON_FAILURE_RETURN(gamepad_open(id));
    GamepadDevice *gamepad = &gamepad_devices[id];
    float unused[3];
    (void) gamepad_sdl_sensor(gamepad, kGamepadAccelerometer, unused);  // starts it
    gamepad->is_nunchuk = true;
    gamepad->nunchuk_any = any_button;
    gamepad_check_nunchuk(gamepad);  // what is down already does not count
    interrupt_enable(kInterruptGamepad1 + id - 1, z_interrupt);
    interrupt_enable(kInterruptNunchukC1 + id - 1, c_interrupt);
    return kOk;
}

MmResult gamepad_read_nunchuk(MmGamepadId id, GamepadNunchuk *out) {
    CHECK_GAMEPAD_OPEN(id);
    const int64_t buttons = gamepad->buttons;
    out->stick_x = buttons & kButtonLeft ? 0 : buttons & kButtonRight ? 255
            : gamepad_axis_to_byte(gamepad->left_analog_x);
    out->stick_y = buttons & kButtonDown ? 0 : buttons & kButtonUp ? 255
            : gamepad_axis_to_byte(-gamepad->left_analog_y);
    out->z = buttons & NUNCHUK_Z;
    out->c = buttons & NUNCHUK_C;

    // SDL's axes are to the right, up and to the player. Without a sensor it lies still.
    float g[3] = { 0, SDL_STANDARD_GRAVITY, 0 };
    float sensor[3];
    if (gamepad_sdl_sensor(gamepad, kGamepadAccelerometer, sensor)) memcpy(g, sensor, sizeof(g));
    const float axes[3] = { -g[0], g[2], g[1] };
    for (int i = 0; i < 3; ++i) {
        const float value = NUNCHUK_ACCEL_ZERO
                + axes[i] / SDL_STANDARD_GRAVITY * NUNCHUK_ACCEL_ONE_G;
        out->accel[i] = value < 0 ? 0 : value > 1023 ? 1023 : (int) lroundf(value);
    }
    return kOk;
}

MmResult gamepad_read_hat(MmGamepadId id, int64_t *out) {
    // By up, right, down and left, a bit each.
    static const uint8_t HAT[16] = { 255, 0, 2, 1, 4, 255, 3, 255, 6, 7, 255, 255, 5, 255, 255, 255 };
    CHECK_GAMEPAD_OPEN(id);
    const int64_t buttons = gamepad->buttons;
    *out = HAT[(buttons & kButtonUp ? 1 : 0) | (buttons & kButtonRight ? 2 : 0)
            | (buttons & kButtonDown ? 4 : 0) | (buttons & kButtonLeft ? 8 : 0)];
    return kOk;
}

MmResult gamepad_read_sensor(MmGamepadId id, GamepadSensor sensor, int axis, int64_t *out) {
    CHECK_GAMEPAD_OPEN(id);
    float values[3];
    *out = 0;
    if (!gamepad_sdl_sensor(gamepad, sensor, values)) return kOk;
    // SDL's radians a second and metres a second squared; a PS4 has 16 for a degree a second and
    // 8192 for one g (SDL_hidapi_ps4.c).
    const float scale = sensor == kGamepadGyro ? 16 * 180 / (float) M_PI
                                               : 8192 / SDL_STANDARD_GRAVITY;
    const float value = values[axis] * scale;
    *out = value < INT16_MIN ? INT16_MIN : value > INT16_MAX ? INT16_MAX : lroundf(value);
    return kOk;
}

MmResult gamepad_read_type(MmGamepadId id, int64_t *out) {
    CHECK_GAMEPAD_OPEN(id);
    switch (SDL_GameControllerGetType(gamepad->controller)) {
        case SDL_CONTROLLER_TYPE_PS4:
        case SDL_CONTROLLER_TYPE_PS5:  // newer than the PicoMite's list, and has all of a PS4's
            *out = 128;
            break;
        case SDL_CONTROLLER_TYPE_PS3:
            *out = 129;
            break;
        case SDL_CONTROLLER_TYPE_XBOX360:
        case SDL_CONTROLLER_TYPE_XBOXONE:
            *out = 131;
            break;
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
            *out = 135;
            break;
        default:
            *out = 130;  // a generic gamepad
            break;
    }
    return kOk;
}

MmGamepadId gamepad_transform_wii_i2c(int32_t i2c) {
    switch (i2c) {
        case 1: // Right hand port on CMM2 G2
            return 2;
        case 2: // Middle port on CMM2 Deluxe
            return 3;
        case 3: // Only port on CMM2 G1, Left hand port on CMM2 G2
            return 1;
        default:
            return -1;
    }
}

MmResult gamepad_rumble(MmGamepadId id, uint16_t low_freq, uint16_t high_freq,
                        uint32_t duration_ms) {
    CHECK_GAMEPAD_OPEN(id);
#if SDL_VERSION_ATLEAST(2,0,18)
    if (SDL_GameControllerHasRumble(gamepad->controller)) {
        if (FAILED(SDL_GameControllerRumble(gamepad->controller, low_freq, high_freq,
                                            duration_ms))) {
            return gamepad_api_error();
        }
    }
#endif
    return kOk;
}

MmResult gamepad_rumble_triggers(MmGamepadId id, uint16_t left, uint16_t right,
                                 uint32_t duration_ms) {
    CHECK_GAMEPAD_OPEN(id);
#if SDL_VERSION_ATLEAST(2,0,18)
    if (SDL_GameControllerHasRumbleTriggers(gamepad->controller)) {
        if (FAILED(SDL_GameControllerRumbleTriggers(gamepad->controller, left, right,
                                                    duration_ms))) {
            return gamepad_api_error();
        }
    }
#endif
    return kOk;
}

MmResult gamepad_set_led(MmGamepadId id, uint8_t red, uint8_t green, uint8_t blue) {
    CHECK_GAMEPAD_OPEN(id);
#if SDL_VERSION_ATLEAST(2,0,14)
    // Does nothing if not supported.
    (void) SDL_GameControllerSetLED(gamepad->controller, red, green, blue);
#endif
    return kOk;
}
