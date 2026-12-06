/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_setpin.c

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

#include <ctype.h>
#include <strings.h>

#include "../common/error.h"
#include "../common/gpio.h"
#include "../common/mmresult.h"
#include "../common/options.h"
#include "../common/parse.h"
#include "../common/utility.h"

/** SETPIN pin, { DIN | DOUT | OFF } [, PULLUP] */
void cmd_setpin(void) {
    getargs(&cmdline, 7, DELIM_COMMA);
    // The PicoMite's pin modes that need its hardware: analogue, counting,
    // interrupts, PWM, PIO, open collector, a pull-down, the serial ports and
    // buses (SETPIN rx, tx, COM1 and the like).
    static const char *const hardware[] = {
        "AIN", "ARAW", "CIN", "COM1", "COM2", "FFIN", "FIN", "HEARTBEAT", "I2C", "I2C2",
        "INT", "INTB", "INTH", "INTL", "IR", "OC", "OOUT", "PIO0", "PIO1", "PIO2",
        "PULLDOWN", "PWM", "SPI", "SPI2", NULL };
    for (int i = 2; i < argc; i += 2) {
        for (const char *const *h = hardware; *h; h++) {
            const char *q = parse_check_string(argv[i], *h);
            if (q && parse_is_end(q)) ERROR_NOT_SUPPORTED_ON_PLATFORM;
        }
        // PWM0A to PWM11B: a PWM slice's channel.
        if (strncasecmp(argv[i], "PWM", 3) == 0 && isdigit((unsigned char) argv[i][3])) {
            ERROR_NOT_SUPPORTED_ON_PLATFORM;
        }
    }

    if (mmb_features.gamepad_type != kGamepadTypePicomiteSnes
            && mmb_features.gamepad_type != kGamepadTypeGamemite) {
        ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);
    }

    if (argc != 3 && argc != 5) ON_FAILURE_ERROR(kArgumentCount);

    uint8_t pin_num = 0;
    bool is_gp = false;
    const char *p = argv[0];
    ON_FAILURE_ERROR(parse_pin_num(&p, &pin_num, &is_gp));

    MmResult result = kOk;
    if ((p = parse_check_string(argv[2], "DIN"))) {
        result = gpio_configure_pin(pin_num, kGpioPinDIn);
    } else if ((p = parse_check_string(argv[2], "DOUT"))) {
        result = gpio_configure_pin(pin_num, kGpioPinDOut);
    } else if ((p = parse_check_string(argv[2], "OFF"))) {
        result = gpio_configure_pin(pin_num, kGpioPinOff);
    } else {
        result = kSyntax;
    }

    if (argc == 5 && SUCCEEDED(result)) {
        if ((p = parse_check_string(argv[4], "PULLUP"))) {
            // Ignored for now.
        } else {
            result = kSyntax;
        }
    }

    ON_FAILURE_ERROR(result);
}
