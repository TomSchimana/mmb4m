/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_option.c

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

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdbool.h>

#include "../common/interrupt.h"
#include "../common/mmb4l.h"
#include "../common/audio.h"
#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/flash.h"
#include "../common/fonttbl.h"
#include "../common/graphics.h"
#include "../common/gui.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "../common/web.h"
#include "../core/Commands.h"

#define ERROR_INVALID_OPTION_BASE  error_throw_ex(kError, "Must be before DIM or LOCAL")

void cmd_option_list(const char *p) {
    bool all = false;
    const char *p2 = p;
    if ((p2 = checkstring(p2, "ALL")))  {
        all = true;
        p = p2;
    }
    int fnbr = 0;
    p = list_redirect(p, &fnbr);
    if (!parse_is_end(p)) ERROR_SYNTAX;
    list_redirect_begin(fnbr);

    MmResult result;
    char buf[STRINGSIZE];
    size_t count = 0;

    // As on the PicoMite.
    ON_FAILURE_ERROR(get_name_and_version(buf, sizeof(buf)));
    display_puts(buf);
    display_puts("\r\n");

    for (OptionsDefinition *def = options_definitions; def->name; def++) {
        if (!all && options_has_default_value(&mmb_options, def->id)) continue;
        result = options_get_display_value(&mmb_options, def->id, buf);
        if (FAILED(result)) error_throw(result);
        display_puts("Option ");
        display_puts(def->name);
        display_puts(" ");
        display_puts(buf);
        display_puts("\r\n");
        count++;
    }

    if (count == 0) display_puts("All options at default values; try OPTION LIST ALL\r\n");

    display_puts("\r\n");
    list_redirect_end();
}

void cmd_option_load(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ON_FAILURE_ERROR(kArgumentCount);

    char *filename = GetTempStrMemory();
    ON_FAILURE_ERROR(parse_filename(argv[0], filename, STRINGSIZE));
    ON_FAILURE_ERROR(options_load(&mmb_options, filename, NULL));
}

static MmResult cmd_option_reset_all(const char *p) {
    if (!parse_is_end(p)) return kSyntax;

    MmResult result = INTERNAL_FAULT;

    for (const OptionsDefinition *def = options_definitions; def->name; def++) {
        if (!def->saved) continue;
        result = options_set_string_value(&mmb_options, def->id, def->default_value);
        if (FAILED(result)) break;
    }

    if (SUCCEEDED(result)) result = options_save(&mmb_options, options_filename);

    return result;
}

static MmResult cmd_option_reset_one(const char *p) {
    if (parse_is_end(p)) return kSyntax;

    MmResult result = kUnknownOption;
    const char *p2;

    for (const OptionsDefinition *def = options_definitions; def->name; def++) {
        if ((p2 = checkstring(p, (char *) def->name))
                || (def->id == kOptionDefaultColours && (p2 = checkstring(p, "DEFAULT COLORS")))) {
            if (parse_is_end(p2)) {
                result = def->saved
                        ? options_set_string_value(&mmb_options, def->id, def->default_value)
                        : kNotPersistent;
            } else {
                result = kSyntax;
            }
            break;
        }
    }

    if (result == kUnknownOption) {
        for (const char *const *b = options_boards; *b; b++) {
            if (checkstring(p, (char *) *b)) return kNotSupportedOnPlatform;
        }
    }

    if (SUCCEEDED(result)) result = options_save(&mmb_options, options_filename);

    return result;
}

void cmd_option_reset(const char *p) {
    MmResult result = kOk;
    const char *p2;

    if ((p2 = checkstring(p, "ALL")))  {
        result = cmd_option_reset_all(p2);
    } else {
        result = cmd_option_reset_one(p);
    }

    if (FAILED(result)) error_throw(result);
}

void cmd_option_save(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ON_FAILURE_ERROR(kArgumentCount);

    char *filename = GetTempStrMemory();
    ON_FAILURE_ERROR(parse_filename(argv[0], filename, STRINGSIZE));
    ON_FAILURE_ERROR(options_save(&mmb_options, filename));
}

static MmResult cmd_option_set_boolean(const char *p, const OptionsDefinition *def) {
    getargs(&p, 1, DELIM_COMMA);
    bool value = true; // With no arguments sets option true.
    if (argc > 1) return kSyntax;
    if (argc) value = parse_bool(argv[0]);
    return options_set_integer_value(&mmb_options, def->id, value ? 1 : 0);
}

static MmResult cmd_option_set_integer(const char *p, const OptionsDefinition *def) {
    const MMINTEGER value = getinteger(p);  // first: a FUNCTION in it can DIM an array
    if (def->id == kOptionBase && DimUsed) ERROR_INVALID_OPTION_BASE;
    return options_set_integer_value(&mmb_options, def->id, value);
}

static MmResult cmd_option_set_string(const char *p, const OptionsDefinition *def) {
    getargs(&p, 1, DELIM_COMMA);

    // Some hacked behaviour.
    switch (def->id) {
        case kOptionExplicitType:
            mmb_options.explicit_type = (argc == 1 ? parse_bool(argv[0]) : true);
            return kOk;

        default:
            break;
    }

    if (argc != 1) return kSyntax;

    // First try looking up unquoted token in the options enum map.
    const char *svalue = NULL;
    if (def->enum_map) {
        const char *p2;
        for (const NameOrdinalPair *entry = def->enum_map; entry->name; ++entry) {
            if ((p2 = checkstring(argv[0], (char *) entry->name))) {
                svalue = entry->name;
                break;
            }
        }
    }

    // If that fails expect a string literal or variable.
    if (!svalue) svalue = getCstring(argv[0]);

    return options_set_string_value(&mmb_options, def->id, svalue);
}

static void cmd_option_set(const char *p) {
    const OptionsDefinition *def = NULL;
    const char *p2 = NULL;
    for (def = options_definitions; def->name; ++def) {
        if ((p2 = checkstring(p, (char *) def->name))) break;
    }
    if (!def->name) ERROR_UNKNOWN_OPTION;

    MmResult result = kOk;

    switch (def->type) {
        case kOptionTypeBoolean:
            result = cmd_option_set_boolean(p2, def);
            break;
        case kOptionTypeFloat:
            result = kUnimplemented;
            break;
        case kOptionTypeInteger:
            result = cmd_option_set_integer(p2, def);
            break;
        case kOptionTypeString:
            result = cmd_option_set_string(p2, def);
            break;
        default:
            result = INTERNAL_FAULT_EX("invalid OptionType: %d", def->type);
            break;
    }

    ON_FAILURE_ERROR(result);

    if (def->saved) {
        result = options_save(&mmb_options, options_filename);
        if (FAILED(result)) {
            display_puts("Warning: failed to save options: ");
            display_puts(mmresult_to_string(result));
            display_puts("\r\n");
        }
    }

    switch (def->id) {
        case kOptionAudio:
            ON_FAILURE_ERROR(audio_term());
            break;

        case kOptionSimulate:
            ON_FAILURE_ERROR(SwitchPlatform(mmb_options.simulate));
            break;

        default:
            break;
    }
}

// OPTION DEFAULT COLOURS fc [, bc], as on the PicoMite and the CMM2 V8: one of
// the PicoMite's 16 colours by name each, bc BLACK when it is left out. Saved,
// in effect at once (the screen, if there is one, cleared in them) and at the
// start of every program and mode, in place of the device's colours.
static void cmd_option_default_colours(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_SYNTAX;
    int c[2] = { 15, 0 };
    for (int a = 0; a < argc; a += 2) {
        const NameOrdinalPair *entry = options_colour_map;
        while (entry->name && !checkstring(argv[a], (char *) entry->name)) entry++;
        if (!entry->name) error_throw_ex(kError, "Invalid colour: $", argv[a]);
        c[a / 2] = entry->ordinal;
    }
    if (c[0] == c[1]) error_throw_ex(kError, "Foreground and Background colours are the same");

    char svalue[32];
    sprintf(svalue, "%s, %s", options_colour_map[c[0]].name, options_colour_map[c[1]].name);
    ON_FAILURE_ERROR(options_set_string_value(&mmb_options, kOptionDefaultColours, svalue));
    MmResult result = options_save(&mmb_options, options_filename);
    if (FAILED(result)) {
        display_puts("Warning: failed to save options: ");
        display_puts(mmresult_to_string(result));
        display_puts("\r\n");
    }

    graphics_fcolour = mmb_features.foreground = options_colour_rgb(c[0]);
    graphics_bcolour = mmb_features.background = options_colour_rgb(c[1]);
    if (graphics_current) ON_FAILURE_ERROR(graphics_cls(graphics_current, graphics_bcolour));
}

// OPTION PLATFORM name$, as on the PicoMite: the name MM.INFO(PLATFORM) gives,
// at most 31 characters, "" for the device's own. Saved for the -s device it
// is set on and holding there only, as the name of one board.
static void cmd_option_platform(const char *p) {
    char name[STRINGSIZE];
    cstring_cpy(name, getCstring(p), sizeof(name));
    if (strlen(name) >= sizeof(mmb_options.platform)) error_throw_legacy("Maximum 31 characters");
    if (checkstring(name, "GAMEMITE")) strcpy(name, "Game*Mite");
    else if (cstring_casecmp(name, "PicoCalc") == 0) strcpy(name, "PicoCalc");
    char svalue[STRINGSIZE + 32];
    if (name[0]) {
        const char *device = options_simulate_to_string(mmb_options.simulate);
        snprintf(svalue, sizeof(svalue), "%s for %s", name, device ? device : SIMULATE_HOST_NAME);
    } else {
        svalue[0] = '\0';
    }
    ON_FAILURE_ERROR(options_set_string_value(&mmb_options, kOptionPlatform, svalue));
    MmResult result = options_save(&mmb_options, options_filename);
    if (FAILED(result)) {
        display_puts("Warning: failed to save options: ");
        display_puts(mmresult_to_string(result));
        display_puts("\r\n");
    }
}

// OPTION KEYBOARD layout [, capslock] [, numlock] [, repeatstart] [, repeatrate],
// as on the PicoMite and the CMM2 V8: the layout is saved and MM.INFO(OPTION
// KEYBOARD) names it; the Mac's keyboard keeps its own layout, so the rest is
// checked and has no effect. DISABLE is kept; I2C and PICOCALC configure a
// board's keyboard.
static void cmd_option_keyboard(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc < 1 || argc % 2 == 0) ERROR_SYNTAX;
    const char *svalue;
    if (checkstring(argv[0], "DISABLE")) {
        if (argc != 1) ERROR_SYNTAX;
        svalue = "None";
    } else if (checkstring(argv[0], "I2C") || checkstring(argv[0], "PICOCALC")) {
        ERROR_NOT_SUPPORTED_ON_PLATFORM;
        return;
    } else if (checkstring(argv[0], "DE")) {
        svalue = "GR";  // the CMM2 V8 answers GR for it, as the PicoMite names it
    } else {
        static const char *const layouts[] = { "US", "UK", "FR", "GR", "IT", "BE", "ES", "BR", NULL };
        const char *const *l = layouts;
        while (*l && !checkstring(argv[0], (char *) *l)) l++;
        if (!*l) ERROR_SYNTAX;
        svalue = *l;
    }
    // capslock, numlock, repeat start, repeat rate: the PicoMite's PS/2 keyboard
    // takes codes, a USB keyboard (the CMM2 V8, the PicoMiteVGAUSB) milliseconds;
    // without a board's -s either.
    const bool usb = mmb_options.simulate == kSimulateCmm2 || mmb_options.simulate == kSimulatePicomiteVgaUsb;
    const bool ps2 = !usb && mmb_options.simulate != kSimulateUnspecified
                     && !simulate_is_host(mmb_options.simulate) && mmb_options.simulate != kSimulateMmb4w;
    const int min[4] = { 0, 0, usb ? 100 : 0, usb ? 25 : 0 };
    const int max[4] = { 1, 1, ps2 ? 3 : 2000, ps2 ? 31 : 2000 };
    for (int a = 2; a < argc; a += 2) {
        if (*argv[a]) (void) getint(argv[a], min[a / 2 - 1], max[a / 2 - 1]);
    }
    ON_FAILURE_ERROR(options_set_string_value(&mmb_options, kOptionKeyboard, svalue));
    MmResult result = options_save(&mmb_options, options_filename);
    if (FAILED(result)) {
        display_puts("Warning: failed to save options: ");
        display_puts(mmresult_to_string(result));
        display_puts("\r\n");
    }
}

// OPTION AUTORUN ON | OFF | n [, NORESET], as on the CMM2 V8: ON runs
// AUTORUN.BAS from MMBasic's own directory when MMBasic starts without a
// program, as a board does at power-up; n, a flash slot's program, needs the
// slots MMB4M does not have yet; NORESET is kept and listed. Saved.
static void cmd_option_autorun(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_ARGUMENT_COUNT;
    const char *svalue = NULL;
    if (checkstring(argv[0], "ON")) {
        svalue = "On";
    } else if (checkstring(argv[0], "OFF")) {
        svalue = "Off";
    } else if (getint(argv[0], 0, 3) == 0) {  // the boards' three flash slots
        svalue = "Off";
    } else {
        ERROR_NOT_SUPPORTED_ON_PLATFORM;
    }
    if (argc == 3) {
        if (!checkstring(argv[2], "NORESET")) ERROR_SYNTAX;
        if (strcmp(svalue, "On") == 0) svalue = "On, NoReset";
    }
    ON_FAILURE_ERROR(options_set_string_value(&mmb_options, kOptionAutorun, svalue));
    MmResult result = options_save(&mmb_options, options_filename);
    if (FAILED(result)) {
        display_puts("Warning: failed to save options: ");
        display_puts(mmresult_to_string(result));
        display_puts("\r\n");
    }
}

// OPTION DEFAULT MODE n [, depth], the mode every program starts in, saved
// for the -s device it is set on (each board keeps its own): on the CMM2 V8
// one of its start modes, depth 8 or 16, at the prompt only; on the PicoMite
// VGA and HDMI one of their modes. In effect at once.
static void cmd_option_default_mode(const char *p) {
    if (!mmb_features.has_cmd_mode) {
        // Name the devices that have MODE instead of only refusing, as MODE does.
        error_throw_ex(kError, "Unsupported on current device/platform. OPTION DEFAULT MODE "
                       "needs mmbasic -s CMM2, MMB4W, PicoMiteVGA, PicoMiteVGAUSB or PicoMiteHDMI");
    }
    getargs(&p, 3, DELIM_COMMA);
    int mode = 1, depth = 8;
    if (mmb_features.has_cmd_page) {
        if (argc != 1 && argc != 3) ERROR_SYNTAX;
        if (CurrentLinePtr) error_throw_legacy("Invalid in a program");
        if (argc == 3) depth = getinteger(argv[2]);
        if (depth != 8 && depth != 16) error_throw_legacy("Colour depth must be 8 or 16");
        mode = getinteger(argv[0]);
        if (!default_mode_valid(mode)) error_throw_legacy("Invalid mode");
        if (depth == 16 && (mode == 15 || mode == 16)) {
            error_throw_ex(kError, "Mode % has 8-bit colour only", mode);
        }
    } else {
        if (argc != 1) ERROR_SYNTAX;
        mode = getint(argv[0], 1, mmb_features.graphics_type == kGraphicsTypePicomiteHdmi
                ? MAX_PICOMITE_HDMI_MODE : MAX_PICOMITE_VGA_MODE);
        if (!default_mode_valid(mode)) error_throw_ex(kError, "Mode not available in this resolution");
    }

    char svalue[64];
    sprintf(svalue, depth == 16 ? "%d, 16 for %s" : "%d for %s", mode,
            options_simulate_to_string(mmb_options.simulate));
    ON_FAILURE_ERROR(options_set_string_value(&mmb_options, kOptionDefaultMode, svalue));
    MmResult result = options_save(&mmb_options, options_filename);
    if (FAILED(result)) {
        display_puts("Warning: failed to save options: ");
        display_puts(mmresult_to_string(result));
        display_puts("\r\n");
    }
    ON_FAILURE_ERROR(graphics_set_mode_cmm2_bits(mode, depth, RGB_BLACK));
}

/** OPTION SCREEN KEYBOARD percent [, M], saved. */
static void cmd_option_screen_keyboard(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ON_FAILURE_ERROR(kArgumentCount);
    char svalue[32];
    sprintf(svalue, argc == 3 && toupper((unsigned char) *argv[2]) == 'M' ? "%d, M" : "%d",
            (int) getint(argv[0], 0, 50));
    ON_FAILURE_ERROR(options_set_string_value(&mmb_options, kOptionScreenKeyboard, svalue));
    MmResult result = options_save(&mmb_options, options_filename);
    if (FAILED(result)) {
        display_puts("Warning: failed to save options: ");
        display_puts(mmresult_to_string(result));
        display_puts("\r\n");
    }
}

/** OPTION PICOMITE VGA | HDMI | a PicoMite's MM.DEVICE$ | NONE [, resolution]: the CMM2 V8's way to run its programs. */
static void cmd_option_picomite(const char *p) {
    static const struct {
        const char *name;
        OptionsSimulate device;
    } names[] = {
        { "VGA", kSimulatePicomiteVgaUsb },
        { "HDMI", kSimulatePicomiteHdmi },
        { "PicoMiteVGAUSB", kSimulatePicomiteVgaUsb },
        { "PicoMiteVGA", kSimulatePicomiteVga },
        { "PicoMiteHDMIUSB", kSimulatePicomiteHdmi },
        { "PicoMiteHDMI", kSimulatePicomiteHdmi },
        { "NONE", kSimulateUnspecified },
    };
    static OptionsSimulate before = kSimulateUnspecified;  // where NONE goes back to

    getargs(&p, 5, DELIM_COMMA);
    if (argc != 1 && argc != 3 && argc != 5) ERROR_SYNTAX;
    const char *rest = NULL;
    size_t n = 0;
    for (; n < sizeof(names) / sizeof(names[0]); ++n) {
        if ((rest = checkstring(argv[0], names[n].name))) break;
    }
    if (!rest) error_throw_legacy("Invalid device");
    const char *board;
    if (n > 1 && ((board = checkstring(rest, "RP2350A")) || (board = checkstring(rest, "RP2350B")))) rest = board;
    if (!parse_is_end(rest)) ERROR_SYNTAX;

    OptionsSimulate device = names[n].device;
    int resolution = -1;
    if (device == kSimulateUnspecified) {
        if (argc != 1) ERROR_SYNTAX;
    } else if (argc > 1) {
        // The other resolutions only with HDMI; at 640x480 the speed changes nothing.
        resolution = graphics_hdmi_find_resolution(argv[2]);
        if (resolution < 0) error_throw_legacy("Invalid resolution");
        if (resolution != 0 && device != kSimulatePicomiteHdmi) ERROR_NOT_SUPPORTED_ON_PLATFORM;
        if (argc == 5) {
            if (resolution != 0) ERROR_SYNTAX;
            (void) getint(argv[4], 252000, 378000);
        }
    }
    // Now: a FUNCTION in an argument can have changed the device.
    const bool is_picomite = mmb_options.simulate == kSimulatePicomiteVga
            || mmb_options.simulate == kSimulatePicomiteVgaUsb || mmb_options.simulate == kSimulatePicomiteHdmi;
    if (device == kSimulateUnspecified) device = is_picomite ? before : mmb_options.simulate;
    if (device == kSimulateUnspecified) return;
    if (device != mmb_options.simulate) {
        if (!is_picomite) before = mmb_options.simulate;
        ON_FAILURE_ERROR(SwitchPlatform(device));
    }
    // Without a resolution it is 640x480; the one there already leaves the picture alone.
    if (device == kSimulatePicomiteHdmi && max(resolution, 0) != graphics_hdmi_get_resolution()) {
        ON_FAILURE_ERROR(graphics_hdmi_set_resolution(max(resolution, 0)));
        mode_changed();
    }
}

// OPTION TCP SERVER PORT port [, timeout] and OPTION UDP SERVER PORT port [, timeout], as on the PicoMite and the
// CMM2 V8, where they need a restart: here a program may set them too. The UDP timeout has no effect there either.
static void cmd_option_server_port(const char *p, OptionsId id) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_SYNTAX;
    const int port = getint(argv[0], 0, 65535);
    const int timeout_ms = argc == 3 ? getint(argv[2], 1000, 20000) : OPTIONS_TCP_TIMEOUT;
    char before[STRINGSIZE], after[STRINGSIZE], svalue[32];
    if (id == kOptionTcpServerPort) sprintf(svalue, "%d,%d", port, timeout_ms); else sprintf(svalue, "%d", port);
    ON_FAILURE_ERROR(options_get_string_value(&mmb_options, id, before));
    ON_FAILURE_ERROR(options_set_string_value(&mmb_options, id, svalue));
    ON_FAILURE_ERROR(options_get_string_value(&mmb_options, id, after));
    if (strcmp(before, after) == 0) return;
    web_stop_listening();
    MmResult result = options_save(&mmb_options, options_filename);
    if (FAILED(result)) {
        display_puts("Warning: failed to save options: ");
        display_puts(mmresult_to_string(result));
        display_puts("\r\n");
    }
}

// OPTION TIMEZONE hours [, rule] | OFF, as in version 8: the offset of standard
// time from UTC, -12 to 14 hours in whole quarters, and a daylight saving rule,
// saved. The boards' clock holds UTC and is shown in it; the clock here is the
// host's, already in the host's own zone, so it is kept only.
static void cmd_option_timezone(const char *p) {
    char svalue[STRINGSIZE];
    if (checkstring(p, "OFF")) {
        strcpy(svalue, "Off");
    } else {
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 1 && argc != 3) ERROR_SYNTAX;
        const MMFLOAT h = getnumber(argv[0]);
        if (h < -12.0 || h > 14.0) error_throw_legacy("Invalid Time Offset");
        if (h * 4 != floor(h * 4)) error_throw_legacy("Time offset must be in quarter hours");
        const char *rule = NULL;
        if (argc == 3) {
            rule = checkstring(argv[2], "EU") ? "EU" : checkstring(argv[2], "US") ? "US"
                    : checkstring(argv[2], "AU") ? "AU" : checkstring(argv[2], "NZ") ? "NZ"
                    : getCstring(argv[2]);
        }
        snprintf(svalue, sizeof(svalue), "%g%s%s", (double) h, rule ? "," : "", rule ? rule : "");
    }

    char before[STRINGSIZE], after[STRINGSIZE];
    ON_FAILURE_ERROR(options_get_string_value(&mmb_options, kOptionTimezone, before));
    if (FAILED(options_set_string_value(&mmb_options, kOptionTimezone, svalue))) {
        error_throw_legacy("Invalid daylight saving rule");
    }
    ON_FAILURE_ERROR(options_get_string_value(&mmb_options, kOptionTimezone, after));
    if (strcmp(before, after) == 0) return;  // A program may set it at every start.

    MmResult result = options_save(&mmb_options, options_filename);
    if (FAILED(result)) {
        display_puts("Warning: failed to save options: ");
        display_puts(mmresult_to_string(result));
        display_puts("\r\n");
    }
}

/** OPTION PRINTSCREEN ON | OFF for the program running, OPTION PRINTSCREEN FORMAT PNG | BMP saved. */
static void cmd_option_printscreen(const char *p) {
    const char *q;
    if ((q = checkstring(p, "FORMAT"))) {
        const char *png = checkstring(q, "PNG");
        const char *end = png ? png : checkstring(q, "BMP");
        if (!end || !parse_is_end(end)) ERROR_SYNTAX;
        ON_FAILURE_ERROR(options_set_string_value(&mmb_options, kOptionPrintScreenFormat,
                                                  png ? "Png" : "Bmp"));
        MmResult result = options_save(&mmb_options, options_filename);
        if (FAILED(result)) {
            display_puts("Warning: failed to save options: ");
            display_puts(mmresult_to_string(result));
            display_puts("\r\n");
        }
    } else if ((q = checkstring(p, "ON")) && parse_is_end(q)) {
        interrupt_set_printscreen(true);
    } else if ((q = checkstring(p, "OFF")) && parse_is_end(q)) {
        interrupt_set_printscreen(false);
    } else {
        ERROR_SYNTAX;
    }
}

void cmd_option(void) {
    const char *p;
    // OPTION RESOLUTION PIXEL, which programs run for an older MMBasic for
    // Linux: coordinates are pixels here anyway. CHARACTER is not.
    if ((p = checkstring(cmdline, "RESOLUTION PIXEL")) && parse_is_end(p)) return;
    for (const char *const *h = options_hardware; *h; h++) {
        if (checkstring(cmdline, (char *) *h)) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    }
    // The memory a board keeps for GUI controls: here there is always enough.
    if ((p = checkstring(cmdline, "MAXCTRLS")) || (p = checkstring(cmdline, "GUI CONTROLS"))) {
        (void) getint(p, 0, GUI_MAX_CONTROLS);
        return;
    }
    // OPTION AUDIO with a board's pins, or its VS1053, SPI, I2S or Bluetooth
    // audio; ON and OFF stay MMB4M's.
    if ((p = checkstring(cmdline, "AUDIO"))) {
        if (checkstring(p, "VS1053") || checkstring(p, "SPI") || checkstring(p, "I2S")
                || checkstring(p, "BLUETOOTH")) {
            ERROR_NOT_SUPPORTED_ON_PLATFORM;
        }
        getargs(&p, 3, DELIM_COMMA);
        if (argc > 1) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    }
    if ((p = checkstring(cmdline, "PRINTSCREEN"))) {
        cmd_option_printscreen(p);
    } else if ((p = checkstring(cmdline, "KEYBOARD"))) {
        cmd_option_keyboard(p);
    } else if ((p = checkstring(cmdline, "SCREEN KEYBOARD"))) {
        cmd_option_screen_keyboard(p);
    } else if ((p = checkstring(cmdline, "PICOMITE"))) {
        cmd_option_picomite(p);
    } else if ((p = checkstring(cmdline, "PLATFORM"))) {
        cmd_option_platform(p);
    } else if ((p = checkstring(cmdline, "ESCAPE"))) {
        // As on the PicoMite: string constants take escape sequences until the program ends, or OFF.
        const char *off = checkstring(p, "OFF");
        if (!parse_is_end(off ? off : p)) ERROR_SYNTAX;
        mmb_option_escape = !off;
    } else if ((p = checkstring(cmdline, "CONTINUATION LINES"))) {
        // As on the PicoMite: LIST shows long lines split, each piece ending
        // with " _", and loading a program joins them again. Saved like the
        // other options; ENABLE and DISABLE as well as ON and OFF. The
        // PicoMite's editor splits lines too; this one does not.
        const char *q;
        int value = 0;
        if ((q = checkstring(p, "ON")) || (q = checkstring(p, "ENABLE"))) {
            value = 1;
        } else if ((q = checkstring(p, "OFF")) || (q = checkstring(p, "DISABLE"))) {
            value = 0;
        } else {
            ERROR_SYNTAX;
        }
        if (!parse_is_end(q)) ERROR_SYNTAX;
        ON_FAILURE_ERROR(options_set_integer_value(&mmb_options, kOptionContinuationLines, value));
        MmResult result = options_save(&mmb_options, options_filename);
        if (FAILED(result)) {
            display_puts("Warning: failed to save options: ");
            display_puts(mmresult_to_string(result));
            display_puts("\r\n");
        }
    } else if ((p = checkstring(cmdline, "DEFAULT COLOURS")) || (p = checkstring(cmdline, "DEFAULT COLORS"))) {
        cmd_option_default_colours(p);
    } else if ((p = checkstring(cmdline, "DEFAULT MODE"))) {
        cmd_option_default_mode(p);
    } else if ((p = checkstring(cmdline, "AUTORUN"))) {
        cmd_option_autorun(p);
    } else if ((p = checkstring(cmdline, "TIMEZONE"))) {
        cmd_option_timezone(p);
    } else if ((p = checkstring(cmdline, "TCP SERVER PORT"))) {
        cmd_option_server_port(p, kOptionTcpServerPort);
    } else if ((p = checkstring(cmdline, "UDP SERVER PORT"))) {
        cmd_option_server_port(p, kOptionUdpServerPort);
    } else if ((p = checkstring(cmdline, "WEB MESSAGES"))) {
        // As on the PicoMite: until the program ends.
        const char *q;
        if ((q = checkstring(p, "OFF"))) {
            web_quiet = true;
        } else if ((q = checkstring(p, "ON"))) {
            web_quiet = false;
        } else {
            ERROR_SYNTAX;
        }
        if (!parse_is_end(q)) ERROR_SYNTAX;
    } else if ((p = checkstring(cmdline, "LOCAL VARIABLES"))) {
        // As on the CMM2 V8: the PicoMite's size of its region for local
        // variables; MMB4M's table is not split, so it has no effect.
        (void) getint(p, 1, 100000);
    } else if ((p = checkstring(cmdline, "LOGGING"))) {
        // As on the PicoMite and the CMM2 V8: until the program ends, each
        // error message is added to log.txt, here in the current directory.
        const char *q;
        if ((q = checkstring(p, "ON"))) {
            mmb_option_logging = true;
        } else if ((q = checkstring(p, "OFF"))) {
            mmb_option_logging = false;
        } else {
            ERROR_SYNTAX;
        }
        if (!parse_is_end(q)) ERROR_SYNTAX;
    } else if ((p = checkstring(cmdline, "CRLF"))) {
        // As on the CMM2: what Enter gives a program that reads INKEY$, until
        // the program ends.
        const char *q;
        if (!CurrentLinePtr) error_throw_legacy("Only valid in a program");
        if ((q = checkstring(p, "CRLF"))) {
            mmb_option_crlf = 3;
        } else if ((q = checkstring(p, "CR"))) {
            mmb_option_crlf = 2;
        } else if ((q = checkstring(p, "LF"))) {
            mmb_option_crlf = 1;
        } else {
            ERROR_SYNTAX;
        }
        if (!parse_is_end(q)) ERROR_SYNTAX;
    } else if ((p = checkstring(cmdline, "Y_AXIS"))) {
        // As on the CMM2 and in MMBasic for Windows: UP counts y from the
        // bottom of a page, until the program ends.
        const char *q;
        if (!CurrentLinePtr) error_throw_legacy("Only valid in a program");
        const bool up = (q = checkstring(p, "UP")) != NULL;
        if (!up && !(q = checkstring(p, "DOWN"))) ERROR_SYNTAX;
        if (!parse_is_end(q)) ERROR_SYNTAX;
        graphics_y_up = up;
    } else if ((p = checkstring(cmdline, "LEGACY"))) {
        // The commands and colours of the first Colour Maximite, until the program ends.
        const char *q;
        const bool cmm2 = mmb_options.simulate == kSimulateCmm2;
        if (cmm2 && !CurrentLinePtr) error_throw_legacy("Only valid in a program");
        if (cmm2 && !graphics_cmm2_is_8_bit()) error_throw_legacy("Display must be in 8-bit mode for legacy use");
        const bool on = (q = checkstring(p, "ON")) != NULL;
        if (!on && !(q = checkstring(p, "OFF"))) ERROR_SYNTAX;
        if (!parse_is_end(q)) ERROR_SYNTAX;
        graphics_legacy = on;
        if (cmm2) font_set_legacy(on);
    } else if ((p = checkstring(cmdline, "NOCHECK"))) {
        // As on the CMM2 V8: the PicoMite's switch for skipping the Ctrl-C and
        // interrupt checks between statements, accepted and without effect;
        // those checks here cost little (patch 164), and Ctrl-C still stops.
        const char *q;
        if (!(q = checkstring(p, "ON")) && !(q = checkstring(p, "OFF"))) ERROR_SYNTAX;
        if (!parse_is_end(q)) ERROR_SYNTAX;
    } else if ((p = checkstring(cmdline, "SYMBOLS"))) {
        // As on the PicoMite and the CMM2 V8: OPTION SYMBOLS OFF in a program
        // turns off its symbol names, which MMB4M does not have; accepted.
        const char *q;
        if (!(q = checkstring(p, "OFF")) || !parse_is_end(q)) ERROR_SYNTAX;
        if (!CurrentLinePtr) error_throw_legacy("Invalid at command prompt");
    } else if ((p = checkstring(cmdline, "MILLISECONDS"))) {
        // As on the PicoMite and the CMM2: TIME$ gives HH:MM:SS.mmm until the program ends.
        const char *q;
        if ((q = checkstring(p, "ON"))) {
            if (!parse_is_end(q)) ERROR_SYNTAX;
            mmb_option_milliseconds = true;
        } else if ((q = checkstring(p, "OFF"))) {
            if (!parse_is_end(q)) ERROR_SYNTAX;
            mmb_option_milliseconds = false;
        } else {
            ERROR_SYNTAX;
        }
    } else if ((p = checkstring(cmdline, "ERROR"))) {
        // The CMM2's: ABORT, as at the start of a program, stops at a file error, CONTINUE does not.
        const char *go_on = checkstring(p, "CONTINUE");
        const char *end = go_on ? go_on : checkstring(p, "ABORT");
        if (!end || !parse_is_end(end)) ERROR_SYNTAX;
        mmb_option_error_continue = go_on;
    } else if ((p = checkstring(cmdline, "PROFILING"))) {
        // As on the PicoMite: counts commands, SUBs and lines; END prints the report.
        const char *q;
        if ((q = checkstring(p, "ON"))) {
            // The PicoMite's ", SAMPLE [, entries]" adds where its processor was: left out here.
            if (*q == ',') {
                q = checkstring(q + 1, "SAMPLE");
                if (q && *q == ',') {
                    (void) getint(q + 1, 256, 65536);
                    q = "";
                }
            }
            if (!q || !parse_is_end(q)) ERROR_SYNTAX;
            ON_FAILURE_ERROR(profile_enable(true));
        } else if ((q = checkstring(p, "OFF"))) {
            if (!parse_is_end(q)) ERROR_SYNTAX;
            ON_FAILURE_ERROR(profile_enable(false));
        } else {
            ERROR_SYNTAX;
        }
    } else if (checkstring(cmdline, "TRACECACHE") || checkstring(cmdline, "CACHE SUB")
            || checkstring(cmdline, "CACHE DEBUG")) {
        // The PicoMite's statement cache of old, which programs still switch on (Elite). As on the CMM2: nothing.
    } else if ((p = checkstring(cmdline, "LIST"))) {
        cmd_option_list(p);
    } else if ((p = checkstring(cmdline, "LOAD"))) {
        cmd_option_load(p);
    } else if ((p = checkstring(cmdline, "RESET"))) {
        cmd_option_reset(p);
    } else if ((p = checkstring(cmdline, "SAVE"))) {
        cmd_option_save(p);
    } else {
        cmd_option_set(cmdline);
    }
}
