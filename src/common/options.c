/*-*****************************************************************************

MMBasic for Linux (MMB4L)

options.c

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

#include <assert.h>
#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "codepage.h"
#include "cstring.h"
#include "logger.h"
#include "mmcolour.h"
#include "mmb4l.h"
#include "path.h"
#include "utility.h"

#define INVALID_VALUE  "???"

// To match defaults in "logger.h"
#if defined(NDEBUG)
#define LOG_DEFAULT_VALUE  "None"
#else
#define LOG_DEFAULT_VALUE  "Info"
#endif

OptionsEditor options_editors[] = {
    { "Atom",    "atom ${file}:${line}",             false },
    { "Geany",   "geany --line=${line} ${file} &",   false },
    { "Gedit",   "gedit ${file} +${line} &",         false },
    { "Leafpad", "leafpad --jump=${line} ${file} &", false },
    { "Nano",    "nano +${line} ${file}",            true  },
    { "Internal", "*unused placeholder*",            true  },
    { "Sublime", "subl ${file}:${line}",             false },
    { "Vi",      "vi +${line} ${file}",              true  },
    { "Vim",     "vim +${line} ${file}",             true  },
    { "VSCode",  "code -g ${file}:${line}",          false },
    { "Xed",     "xed +${line} ${file} &",           false },
    { NULL, NULL, false }
};

static const NameOrdinalPair options_angle_map[] = {
    { "Radians", kRadians },
    { "Degrees", kDegrees },
    { NULL,      -1 }
};

static const NameOrdinalPair options_console_map[] = {
    { "None",    kConsoleNone },
    { "Serial",  kSerial },
    { "Screen",  kScreen },
    { "Both" ,   kBoth },
    { NULL,      -1 }
};

static const NameOrdinalPair options_default_type_map[] = {
    { "None",    T_NOTYPE },
    { "Float",   T_NBR },
    { "String",  T_STR },
    { "Integer", T_INT },
    { NULL,      -1 }
};

// Note that at the moment the ordinal is unused in this map.
static const NameOrdinalPair options_editor_map[] = {
    { "Atom",     0 },
    { "Code",     0 },
    { "Default",  0 },
    { "Geany",    0 },
    { "Gedit",    0 },
    { "Internal", 0 },
    { "Leafpad",  0 },
    { "Nano",     0 },
    { "Sublime",  0 },
    { "Vi",       0 },
    { "Vim",      0 },
    { "VSCode",   0 },
    { "Xed",      0 },
    { NULL,      -1 }
};

/** The fonts the CMM2 V8 has for its editor, by their numbers. */
static const NameOrdinalPair options_edit_font_map[] = {
    { "Normal", 1 }, { "Large", 2 }, { "Very Large", 3 }, { "Medium", 4 }, { "Small", 7 }, { NULL, -1 }
};

static const NameOrdinalPair options_printscreen_map[] = {
    { "Default", kPrintScreenDefault },
    { "Bmp",     kPrintScreenBmp },
    { "Png",     kPrintScreenPng },
    { NULL,      -1 }
};

static const NameOrdinalPair options_compile_map[] = {
    { "Off",    kCompileOff },
    { "On",     kCompileOn },
    { "Shadow", kCompileShadow },
    { NULL,     -1 }
};

// In the PicoMite's order (its RGB121 codes); BROWN and MAGENTA are its own.
const NameOrdinalPair options_colour_map[] = {
    { "Black",    0 },
    { "Blue",     1 },
    { "Myrtle",   2 },
    { "Cobalt",   3 },
    { "Midgreen", 4 },
    { "Cerulean", 5 },
    { "Green",    6 },
    { "Cyan",     7 },
    { "Red",      8 },
    { "Magenta",  9 },
    { "Rust",     10 },
    { "Fuchsia",  11 },
    { "Brown",    12 },
    { "Lilac",    13 },
    { "Yellow",   14 },
    { "White",    15 },
    { NULL,       -1 }
};

static const uint32_t options_colour_rgbs[16] = {
    RGB_BLACK, RGB_BLUE, RGB_MYRTLE, RGB_COBALT, RGB_MIDGREEN, RGB_CERULEAN, RGB_GREEN, RGB_CYAN,
    RGB_RED, RGB_MAGENTA_4BIT, RGB_RUST, RGB_FUCHSIA, RGB_BROWN_4BIT, RGB_LILAC, RGB_YELLOW, RGB_WHITE
};

uint32_t options_colour_rgb(int n) {
    assert(n >= 0 && n < 16);
    return options_colour_rgbs[n];
}

static const NameOrdinalPair options_list_case_map[] = {
    { "Title", kTitle },
    { "Lower", kLower },
    { "Upper", kUpper },
    { NULL,    -1 }
};

static const NameOrdinalPair options_log_map[] = {
    { "None",  kLoggerLevelNone },
    { "Debug", kLoggerLevelDebug },
    { "Info",  kLoggerLevelInfo },
    { "Warning", kLoggerLevelWarning },
    { "Error", kLoggerLevelError },
    { NULL,    -1 }
};

const NameOrdinalPair options_simulate_map[] = {
    { "Unspecified",       kSimulateUnspecified },
    { "MMB4L",             kSimulateMmb4l },
    { "MMB4M",             kSimulateMmb4m },
    { "MMBasic for Windows", kSimulateMmb4w },
    { "MMB4W",             kSimulateMmb4w },
    { "Colour Maximite 2", kSimulateCmm2 },
    { "CMM2",              kSimulateCmm2 },
    { "PicoCalc",          kSimulatePicocalc },
    { "PicoMiteVGA",       kSimulatePicomiteVga },
    { "PicoMiteHDMI",      kSimulatePicomiteHdmi },
    { "PicoMiteVGAUSB",    kSimulatePicomiteVgaUsb },
    { "Game*Mite",         kSimulateGamemite },
    { "GameMite",          kSimulateGamemite },
    { NULL,    -1 }
};

// The PicoMite's options (077febf core/MM_Misc.c cmd_option) and the CMM2
// V8's for their hardware, and those of OPTION settings that only a board
// keeps: RESOLUTION, PIN and STATUS. A word covers the longer forms that
// start with it (RTC AUTO, VGA PINS ...).
const char *const options_hardware[] = {
    "AUTOREFRESH", "BACKLIGHT", "BASELINE", "BAUDRATE", "BLUETOOTH",
    "CDC POLL RATE", "CONSOLE PORT", "COUNT", "CPUSPEED", "CYW43 PINS",
    "DS3231", "DVI", "FLASH", "GPS", "HDMI PINS", "HEARTBEAT",
    "HORIZONTAL", "KEYBOARD PINS", "KEYBOARD REPEAT", "LCD SPI", "LCD320",
    "LCDPANEL", "LOCAL KEYBOARD", "MODBUFF", "MOUSE", "OVERCLOCK", "PICO", "PIN",
    "POWER", "PS2 PINS", "PSRAM PIN", "RADIO", "RAM", "RESOLUTION", "RTC", "SD",
    "SDCARD", "SERIAL", "SLEEP", "STATUS", "SYSTEM I2C", "SYSTEM SPI",
    "TELNET CONSOLE", "TFTP", "TOUCH", "USB", "USBKEYBOARD", "VCC", "VGA", "WIFI",
    NULL
};

// The PicoMite's configure() (077febf core/MM_Misc.c).
const char *const options_boards[] = {
    "CMM1.5", "GAMEMITE", "HDMIBASIC", "HDMIUSB", "HDMIUSBI2S", "LIST", "OLIMEX",
    "OLIMEXUSB", "PALM PICO", "PICO BACKPACK", "PICOCALC", "PICO COMPUTER",
    "PICO COMPUTER 3", "PICOMITEVGA V1.0", "PICOMITEVGA V1.1", "PICO PALM",
    "PICORESTOUCHLCD2.8", "PICORESTOUCHLCD3.5", "RP2040LCD1.28", "RP2350PC",
    "SWEETIEPI", "VGA BASIC", "VGA DESIGN 1", "VGA DESIGN 2",
    NULL
};

OptionsDefinition options_definitions[] = {
    { "Angle",       kOptionAngle,        kOptionTypeString,  false, "Radians",                 options_angle_map },
    { "Audio",       kOptionAudio,        kOptionTypeBoolean, true,  "On",                      NULL },
    { "Autorun",     kOptionAutorun,      kOptionTypeString,  true,  "Off",                     NULL },
    { "AutoScale",   kOptionAutoScale,    kOptionTypeBoolean, true,  "On",                      NULL },
    { "Base",        kOptionBase,         kOptionTypeInteger, false, "0",                       NULL },
    { "Break",       kOptionBreakKey,     kOptionTypeInteger, false, "3" /* Ctrl-C */,          NULL },
    { "Case",        kOptionListCase,     kOptionTypeString,  true,  "Title",                   options_list_case_map },
    { "CodePage",    kOptionCodePage,     kOptionTypeString,  false, "None",                    codepage_name_to_ordinal_map },
    { "Compile",     kOptionCompile,      kOptionTypeString,  true,  "Off",                     options_compile_map },
    { "Console",     kOptionConsole,      kOptionTypeString,  false, "Serial",                  options_console_map },
    { "Continuation Lines", kOptionContinuationLines, kOptionTypeBoolean, true, "Off",            NULL },
    { "Default Colours", kOptionDefaultColours, kOptionTypeString, true, "",                    NULL },
    { "Default Mode", kOptionDefaultMode, kOptionTypeString,  true,  "",                        NULL },
    { "Default",     kOptionDefaultType,  kOptionTypeString,  false, "Float",                   options_default_type_map },
    { "Edit Font",   kOptionEditFont,     kOptionTypeString,  true,  "Normal",                  options_edit_font_map },
    { "Editor",      kOptionEditor,       kOptionTypeString,  true,  "Internal",                options_editor_map },
    { "Explicit",    kOptionExplicitType, kOptionTypeString,  false, "Off",                     NULL },
    { "F1",          kOptionF1,           kOptionTypeString,  true,  "FILES\r\n",               NULL },
    { "F2",          kOptionF2,           kOptionTypeString,  true,  "RUN\r\n",                 NULL },
    { "F3",          kOptionF3,           kOptionTypeString,  true,  "LIST\r\n",                NULL },
    { "F4",          kOptionF4,           kOptionTypeString,  true,  "EDIT\r\n",                NULL },
    { "F5",          kOptionF5,           kOptionTypeString,  true,  "AUTOSAVE \"\"\202",       NULL },
    { "F6",          kOptionF6,           kOptionTypeString,  true,  "XMODEM RECEIVE \"\"\202", NULL },
    { "F7",          kOptionF7,           kOptionTypeString,  true,  "XMODEM SEND \"\"\202",    NULL },
    { "F8",          kOptionF8,           kOptionTypeString,  true,  "EDIT \"\"\202",           NULL },
    { "F9",          kOptionF9,           kOptionTypeString,  true,  "LIST \"\"\202",           NULL },
    { "F10",         kOptionF10,          kOptionTypeString,  true,  "RUN \"\"\202",            NULL },
    { "F11",         kOptionF11,          kOptionTypeString,  true,  "",                        NULL },
    { "F12",         kOptionF12,          kOptionTypeString,  true,  "",                        NULL },
    { "Keyboard",    kOptionKeyboard,     kOptionTypeString,  true,  "",                        NULL },
    { "Log",         kOptionLog,          kOptionTypeString,  false, LOG_DEFAULT_VALUE,         options_log_map },
    { "Platform",    kOptionPlatform,     kOptionTypeString,  true,  "",                        NULL },
    { "PrintScreen Format", kOptionPrintScreenFormat, kOptionTypeString, true, "Default",     options_printscreen_map },
    { "Screen Keyboard", kOptionScreenKeyboard, kOptionTypeString, true, "0",                   NULL },
    { "Search Path", kOptionSearchPath,   kOptionTypeString,  true,  "",                        NULL },
    { "Simulate",    kOptionSimulate,     kOptionTypeString,  false, SIMULATE_HOST_NAME,        options_simulate_map },
    { "Syntax Highlight", kOptionSyntaxHighlight, kOptionTypeBoolean, true, "On",               NULL },
    { "Tab",         kOptionTab,          kOptionTypeInteger, true,  "4",                       NULL },
    { "TCP Server Port", kOptionTcpServerPort, kOptionTypeString, true, "0",                    NULL },
    { "Timezone",    kOptionTimezone,     kOptionTypeString,  true,  "0",                       NULL },
    { "UDP Server Port", kOptionUdpServerPort, kOptionTypeString, true, "0",                    NULL },
#if defined(OPTION_TESTS)
    { "ZBoolean",    kOptionZBoolean,     kOptionTypeBoolean, true,  "On",                      NULL },
    { "ZFloat",      kOptionZFloat,       kOptionTypeFloat,   true,  "2.71828",                 NULL },
    { "ZInteger",    kOptionZInteger,     kOptionTypeInteger, true,  "1945",                    NULL },
    { "ZString",     kOptionZString,      kOptionTypeString,  true,  "wombat",                  NULL },
#endif
    { NULL, -1, -1, false, "", NULL }
};

char options_filename[PATH_MAX];

void options_init(Options *options) {
    memset(options, 0, sizeof(Options));

    // TODO: Does this even belong in options ?
    options->autorun = 0;

    for (const OptionsDefinition *def = options_definitions; def->name; def++) {
        MmResult result = options_set_string_value(options, def->id, def->default_value);
        if (FAILED(result)) {
            fprintf(stderr, "%s\n", mmresult_to_string(result));
            exit(EXIT_FAILURE);
        }
    }
}

/**
 * @brief Parses a single line expecting "name = value" format.
 *
 * If the line is empty, or whitespace only then returns kOk and an empty name.
 *
 * @param[in]  line   line to parse.
 * @param[out] name   buffer to output the name in.
 * @param[out] value  buffer to output the value in.
 */
static MmResult options_parse(const char *line, char *name, char *value) {
    // Clear name and value to avoid erroneous result being reported on error.
    name[0] = '\0';
    value[0] = '\0';

    // Check for empty or whitespace only line.
    const char *src = line;
    while (isspace(*src)) src++;
    if (!*src || *src == '#' || *src == ';') {
        *name = '\0';
        return 0;
    }

    const char *equals = strchr(line, '=');
    if (!equals) return kInvalidFormat;

    // Extract name.
    {
        char *dst = name;
        src = line;
        while (isspace(*src)) src++; // Ignore leading whitespace.
        for (; src < equals; ++src) {
            *dst++ = (*src == '-' ? ' ' : *src);
        }
        *dst = '\0';
        while (isspace(*--dst)) *dst = '\0'; // Trim trailing whitespace.
    }

    // Extract value.
    {
        char *dst = value;
        src = equals + 1;
        while (isspace(*src)) src++; // Ignore leading whitespace.
        if (*src == '"') {
            // A quoted value runs to its closing quote: a # or ; inside it is
            // text, not a comment. options_encode_string() wrote a " in it as \".
            *dst++ = *src++;
            while (*src && *src != '"') {
                if (*src == '\\' && src[1]) *dst++ = *src++;
                *dst++ = *src++;
            }
            if (*src == '"') *dst++ = *src++;
        }
        while (*src && *src != '#' && *src != ';') *dst++ = *src++;
        *dst = '\0';
        while (isspace(*--dst)) *dst = '\0'; // Trim trailing whitespace.
        cstring_unquote(value);
        char unencoded[STRINGSIZE];
        MmResult result = options_decode_string(value, unencoded);
        if (FAILED(result)) return result;
        strcpy(value, unencoded);
    }

    return kOk;
}

static MmResult options_parse_boolean(const char *value, bool *out) {
    if (cstring_casecmp(value, "0") == 0
            || cstring_casecmp(value, "false") == 0
            || cstring_casecmp(value, "off") == 0) {
        *out = false;
        return kOk;
    } else if (cstring_casecmp(value, "1") == 0
            || cstring_casecmp(value, "true") == 0
            || cstring_casecmp(value, "on") == 0) {
        *out = true;
        return kOk;
    } else {
        return kInvalidValue;
    }
}

static MmResult options_parse_integer(const char *value, int *out) {
    char *endptr;
    int i = strtol(value, &endptr, 10);
    if (*endptr) {
        return kInvalidValue;
    } else {
        *out = i;
        return kOk;
    }
}

static MmResult options_parse_float(const char *value, MMFLOAT *out) {
    char *endptr;
    MMFLOAT f = strtod(value, &endptr);
    if (*endptr) {
        return kInvalidValue;
    } else {
        *out = f;
        return kOk;
    }
}

static void options_report_warning(int line_num, char *name, MmResult result, OPTIONS_WARNING_CB warning_cb) {
    char buf[256] = { 0 };
    if (name[0] == '\0') {
        snprintf_nowarn(buf, 256, "line %d: %s for option.",
                line_num, mmresult_to_string(result));
    } else if (result == kUnknownOption) {
        snprintf_nowarn(buf, 256, "line %d: %s '%s'.",
                line_num, mmresult_to_string(result), name);
    } else {
        snprintf_nowarn(buf, 256, "line %d: %s for option '%s'.",
                line_num, mmresult_to_string(result), name);
    }
    warning_cb(buf);
}

MmResult options_get_definition(const char *name, OptionsDefinition **definition) {
    for (OptionsDefinition *def = options_definitions; def->name; def++) {
        if (cstring_casecmp(def->name, name) == 0) {
            *definition = def;
            return kOk;
        }
    }
    *definition = NULL;
    return kUnknownOption;
}

MmResult options_load(Options *options, const char *filename, OPTIONS_WARNING_CB warning_cb) {
    // LOG_FN_ENTRY("options=%p, filename=\"%s\", warning_cb=%p", options, filename, warning_cb);

    char path[STRINGSIZE];
    ON_FAILURE_RETURN(path_munge(filename, path, STRINGSIZE));
    if (path_is_directory(path)) RETURN_RESULT(kIsADirectory);

    errno = 0;
    FILE *f = fopen(path, "r");
    if (!f) RETURN_RESULT(errno);

    char line[STRINGSIZE * 2];
    char name[STRINGSIZE];
    char value[STRINGSIZE];
    int line_num = 0;
    MmResult result = kOk;
    while (!feof(f) && fgets(line, STRINGSIZE * 2, f)) {
        line_num++;
        result = options_parse(line, name, value);
        if (SUCCEEDED(result)) {
            if (!*name) continue; // Skip empty lines.
            OptionsDefinition *def = NULL;
            result = options_get_definition(name, &def);
            if (SUCCEEDED(result)) result = options_set_string_value(options, def->id, value);
        }
        if (FAILED(result)) {
            if (!warning_cb) break;
            options_report_warning(line_num, name, result, warning_cb);
            result = kOk;
        }
    }

    fclose(f);

    RETURN_RESULT(result);
}

static void options_get_save_name(const OptionsDefinition *def, char *svalue) {
    const char *src = def->name;
    char *dst = svalue;
    while (*src) {
        if (*src == ' ') {
            *dst++ = '-';
        } else {
            *dst++ = tolower(*src);
        }
        src++;
    }
    *dst = '\0';
}

static MmResult options_get_save_value(const Options *options, OptionsId id, char *svalue) {
    if (options_definitions[id].type == kOptionTypeBoolean) {
        MMINTEGER ivalue = 0;
        MmResult result = options_get_integer_value(options, id, &ivalue);
        if (SUCCEEDED(result)) strcpy(svalue, ivalue ? "true" : "false");
        return result;
    }

    char tmp[STRINGSIZE];
    MmResult result = options_get_string_value(options, id, tmp);
    if (FAILED(result)) return result;
    result = options_encode_string(tmp, svalue);
    if (FAILED(result)) return result;
    if (options_definitions[id].type == kOptionTypeString) {
        result = SUCCEEDED(cstring_enquote(svalue, STRINGSIZE)) ? kOk : kStringTooLong;
    }
    return result;
}

bool options_has_default_value(const Options *options, OptionsId id) {
    char buf[STRINGSIZE];
    MmResult result = options_get_string_value(options, id, buf);
    if (FAILED(result)) return false;
    return strcmp(buf, options_definitions[id].default_value) == 0;
}

MmResult options_save(const Options *options, const char *filename) {
    char path[STRINGSIZE];
    ON_FAILURE_RETURN(path_munge(filename, path, STRINGSIZE));
    if (path_is_directory(path)) RETURN_RESULT(kIsADirectory);

    errno = 0;
    FILE *f = fopen(path, "w");
    if (!f) RETURN_RESULT(errno);

    MmResult result = kOk;
    char tmp[STRINGSIZE];
    for (OptionsDefinition *def = options_definitions; def->name; def++) {
        if (!def->saved) continue;
        if (options_has_default_value(options, def->id)) continue;
        options_get_save_name(def, tmp);
        fprintf(f, "%s = ", tmp);
        result = options_get_save_value(options, def->id, tmp);
        if (FAILED(result)) break;
        fprintf(f, "%s\n", tmp);
    }

    fclose(f);

    RETURN_RESULT(result);
}

MmResult options_decode_string(const char *encoded, char *decoded) {
    const char *src = encoded;
    char *dst = decoded;
    while (*src) {
        if (dst - decoded >= STRINGSIZE - 1) return kStringTooLong;
        if (*src == '\\') {
            switch (*(src + 1)) {
                case '\\':
                    *dst++ = '\\';
                    break;
                case '\"':
                    *dst++ = '\"';
                    break;
                case 'r':
                    *dst++ = '\r';
                    break;
                case 'n':
                    *dst++ = '\n';
                    break;
                case '0':
                case '1':
                case '2':
                case '3':
                case '4':
                case '5':
                case '6':
                case '7':
                case '8':
                case '9': {
                    if (!isdigit(*(src + 2)) || !isdigit(*(src + 3))) return kInvalidString;
                    *dst++ = 64 * (*(src + 1) - '0') + 8 * (*(src + 2) - '0') + (*(src + 3) - '0');
                    src += 2;
                    break;
                }
                default:
                    return kInvalidString;
            }
            src += 2;
        } else {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
    return kOk;
}

MmResult options_encode_string(const char *unencoded, char *encoded) {
    const char *src = unencoded;
    char *dst = encoded;
    char append[8];
    while (*src) {
        switch (*src) {
            case '\\':
                strcpy(append, "\\\\");
                break;
            case '"':
                strcpy(append, "\\\"");
                break;
            case '\r':
                strcpy(append, "\\r");
                break;
            case '\n':
                strcpy(append, "\\n");
                break;
            default:
                if (*src < 32 || *src > 126) {
                    sprintf(append, "\\%03o", *src);
                } else {
                    sprintf(append, "%c", *src);
                }
                break;
        }
        src++;

        // If the string will be too long then truncate it rather than reporting an error.
        if (dst - encoded + strlen(append) >= STRINGSIZE) return kStringTooLong;

        strcpy(dst, append);
        dst += strlen(append);
    }
    *dst = '\0';
    return kOk;
}

MmResult options_get_display_value(const Options *options, OptionsId id, char *svalue) {
    char tmp[STRINGSIZE];
    MmResult result = options_get_string_value(options, id, tmp);
    if (FAILED(result)) return result;

    // 'end' points at the last non-space character.
    const char *end = tmp + strlen(tmp) - 1;
    while (end > tmp && *end == ' ') end--;

    const char *src = tmp;
    char *dst = svalue;
    char append[8];
    while (*src) {
        switch (*src) {
            case ' ':
               if (src > end) {
                    sprintf(append, "<%02x>", *src);
               } else {
                    sprintf(append, "%c", *src);
               }
               break;
            case '\n':
                strcpy(append, "<lf>");
                break;
            case '\r':
                if (*(src + 1) == '\n') {
                    strcpy(append, "<crlf>");
                    src++;
                } else {
                    strcpy(append, "<cr>");
                }
                break;
            case 0x82:
                strcpy(append, "<left>");
                break;
            default:
                if (*src < 32 || *src > 126) {
                    sprintf(append, "<%02x>", *src);
                } else {
                    sprintf(append, "%c", *src);
                }
                break;
        }
        src++;

        // If the string will be too long then truncate it rather than reporting an error.
        if (dst - svalue + strlen(append) >= STRINGSIZE) break;

        strcpy(dst, append);
        dst += strlen(append);
    }
    *dst = '\0';

    if (svalue[0] == '\0') strcpy(svalue, "<unset>");

    return result;
}

MmResult options_get_float_value(const Options *options, OptionsId id, MMFLOAT *fvalue) {
    MmResult result = kOk;
    switch (id) {
#if defined(OPTION_TESTS)
        case kOptionZFloat:
            *fvalue = options->zfloat;
            break;
#endif
        default:
            result = INTERNAL_FAULT;
            break;
    }
    return result;
}

MmResult options_get_integer_value(const Options *options, OptionsId id, MMINTEGER *ivalue) {
    MmResult result = kOk;
    switch (id) {
        case kOptionAudio:
            *ivalue = options->audio;
            break;
        case kOptionAutoScale:
            *ivalue = options->auto_scale;
            break;
        case kOptionBase:
            *ivalue = options->base;
            break;
        case kOptionBreakKey: {
            *ivalue = SDL_AtomicGet(&((Options *) options)->break_key);
            break;
        }
        case kOptionSyntaxHighlight:
            *ivalue = options->syntax_highlight;
            break;
        case kOptionContinuationLines:
            *ivalue = options->continuation_lines;
            break;
        case kOptionTab:
            *ivalue = options->tab;
            break;
#if defined(OPTION_TESTS)
        case kOptionZBoolean:
            *ivalue = options->zboolean;
            break;
        case kOptionZInteger:
            *ivalue = options->zinteger;
            break;
#endif
        default:
            result = INTERNAL_FAULT;
            break;
    }
    return result;
}

/**
 * @brief Gets the {@param name} corresponding to an {@param ordinal}
 *        by lookup in a NameOrdinalPair array/map.
 */
static void options_ordinal_to_name(const NameOrdinalPair *map, int ordinal, char *name) {
    // Not map[ordinal] first: the log levels' numbers go past the end of their table.
    for (const NameOrdinalPair *entry = map; entry->name; entry++) {
        if (entry->ordinal == ordinal) {
            strcpy(name, entry->name);
            return;
        }
    }
    strcpy(name, INVALID_VALUE);
}

static MmResult options_get_codepage(const Options *options, char *page_name) {
    for (const NameOrdinalPair *entry = codepage_data_to_ordinal_map;
            entry->ordinal != -1;
            ++entry) {
        if (entry->name == options->codepage) {
            strcpy(page_name, codepage_name_to_ordinal_map[entry->ordinal].name);
            return kOk;
        }
    }

    return INTERNAL_FAULT;
}

MmResult options_get_string_value(const Options *options, OptionsId id, char *svalue) {
    MmResult result = kOk;

    // Note there is no protection for overrunning 'svalue';
    // it is assumed to be STRINGSIZE and all the stored string values are
    // assumed to have already been validated that size or less.

    switch (options_definitions[id].type) {
        case kOptionTypeBoolean: {
            MMINTEGER ivalue = 0;
            result = options_get_integer_value(options, id, &ivalue);
            if (SUCCEEDED(result)) sprintf(svalue, "%s", ivalue ? "On" : "Off");
            return result;
        }

        case kOptionTypeInteger: {
            MMINTEGER ivalue = 0;
            result = options_get_integer_value(options, id, &ivalue);
            if (SUCCEEDED(result)) sprintf(svalue, "%" PRId64, ivalue);
            return result;
        }

        case kOptionTypeFloat: {
            MMFLOAT fvalue = 0.0;
            result = options_get_float_value(options, id, &fvalue);
            if (SUCCEEDED(result)) sprintf(svalue, "%g", fvalue);
            return result;
        }

        default:
            // Include default clause to keep clang happy.
            break;
    }

    switch (id) {

        case kOptionAngle:
            assert(options->angle >= kRadians && options->angle <= kDegrees);
            options_ordinal_to_name(
                    options_definitions[kOptionAngle].enum_map,
                    options->angle,
                    svalue);
            break;

        case kOptionAutorun:
            strcpy(svalue, !options->autorun ? "Off" : options->autorun_noreset ? "On, NoReset" : "On");
            break;

        case kOptionAudio:
        case kOptionAutoScale: {
            MMINTEGER ivalue;
            result = options_get_integer_value(options, id, &ivalue);
            if (SUCCEEDED(result)) sprintf(svalue, "%s", ivalue ? "On" : "Off");
            return result;
        }

        case kOptionCodePage:
            if (FAILED(options_get_codepage(options, svalue))) {
                strcpy(svalue, INVALID_VALUE);
            }
            break;

        case kOptionPrintScreenFormat:
            options_ordinal_to_name(
                    options_definitions[kOptionPrintScreenFormat].enum_map,
                    options->printscreen_format,
                    svalue);
            break;

        case kOptionCompile:
            assert(options->compile >= kCompileOff && options->compile <= kCompileShadow);
            options_ordinal_to_name(
                    options_definitions[kOptionCompile].enum_map,
                    options->compile,
                    svalue);
            break;

        case kOptionConsole:
            assert(options->console >= kConsoleNone && options->console <= kBoth);
            options_ordinal_to_name(
                    options_definitions[kOptionConsole].enum_map,
                    options->console,
                    svalue);
            break;

        case kOptionDefaultColours:
            if (options->default_colours) {
                int fc = 0, bc = 0;
                while (fc < 15 && options_colour_rgbs[fc] != options->default_fc) fc++;
                while (bc < 15 && options_colour_rgbs[bc] != options->default_bc) bc++;
                sprintf(svalue, "%s, %s", options_colour_map[fc].name, options_colour_map[bc].name);
            } else {
                svalue[0] = '\0';
            }
            break;

        case kOptionDefaultMode:
            if (options->default_mode) {
                sprintf(svalue, options->default_depth == 16 ? "%d, 16 for %s" : "%d for %s",
                        options->default_mode,
                        options_simulate_to_string(options->default_mode_device));
            } else {
                svalue[0] = '\0';
            }
            break;

        case kOptionDefaultType:
            assert(options->default_type == T_INT
                    || options->default_type == T_NBR
                    || options->default_type == T_STR
                    || options->default_type == T_NOTYPE);
            options_ordinal_to_name(
                    options_definitions[kOptionDefaultType].enum_map,
                    options->default_type,
                    svalue);
            break;

        case kOptionEditor:
            strcpy(svalue, options->editor);
            break;

        case kOptionExplicitType:
            strcpy(svalue, options->explicit_type ? "On" : "Off");
            break;

        case kOptionF1:
        case kOptionF2:
        case kOptionF3:
        case kOptionF4:
        case kOptionF5:
        case kOptionF6:
        case kOptionF7:
        case kOptionF8:
        case kOptionF9:
        case kOptionF10:
        case kOptionF11:
        case kOptionF12:
            strcpy(svalue, options->fn_keys[id - kOptionF1]);
            break;

        case kOptionListCase:
            assert(options->list_case >= kTitle && options->list_case <= kUpper);
            options_ordinal_to_name(
                    options_definitions[kOptionListCase].enum_map,
                    options->list_case,
                    svalue);
            break;

        case kOptionLog:
            assert(options->log >= kLoggerLevelDebug && options->log <= kLoggerLevelNone);
            options_ordinal_to_name(
                options_definitions[kOptionLog].enum_map,
                options->log,
                svalue);
            break;

        case kOptionEditFont:
            for (const NameOrdinalPair *entry = options_edit_font_map; entry->name; ++entry) {
                if (entry->ordinal == options->edit_font) strcpy(svalue, entry->name);
            }
            break;

        case kOptionScreenKeyboard:
            sprintf(svalue, options->screen_keyboard_hold ? "%d, M" : "%d", options->screen_keyboard);
            break;

        case kOptionSearchPath:
            strcpy(svalue, options->search_path);
            break;

        case kOptionKeyboard:
            strcpy(svalue, options->keyboard);
            break;

        case kOptionPlatform:
            if (options->platform[0]) {
                sprintf(svalue, "%s for %s", options->platform,
                        options_simulate_to_string(options->platform_device));
            } else {
                svalue[0] = '\0';
            }
            break;

        case kOptionTcpServerPort:
            if (options->tcp_timeout == OPTIONS_TCP_TIMEOUT) sprintf(svalue, "%d", options->tcp_port);
            else sprintf(svalue, "%d, %d", options->tcp_port, options->tcp_timeout);
            break;

        case kOptionUdpServerPort:
            sprintf(svalue, "%d", options->udp_port);
            break;

        case kOptionTimezone:
            // As the PicoMite lists it: -5.75, 5.5, 1 or Off.
            if (options->timezone == OPTIONS_TIMEZONE_OFF) {
                strcpy(svalue, "Off");
            } else {
                static const char *const quarter[4] = { "", ".25", ".5", ".75" };
                const int q = options->timezone < 0 ? -options->timezone : options->timezone;
                sprintf(svalue, "%s%d%s%s%s", options->timezone < 0 ? "-" : "", q / 4, quarter[q % 4],
                        options->timezone_rule[0] ? ", " : "", options->timezone_rule);
            }
            break;

        case kOptionSimulate:
            assert(options->simulate >= kSimulateMmb4l &&
                   options->simulate < kSimulateCount);
            options_ordinal_to_name(
                    options_definitions[kOptionSimulate].enum_map,
                    options->simulate,
                    svalue);
            break;

#if defined(OPTION_TESTS)
        case kOptionZString:
            strcpy(svalue, options->zstring);
            break;
#endif

        default:
            result = INTERNAL_FAULT;
    }
    return result;
}

static MmResult options_set_angle(Options *options, const char *svalue) {
    for (const NameOrdinalPair *entry = options_angle_map; entry->name; ++entry) {
        if (cstring_casecmp(svalue, entry->name) == 0) {
            options->angle = entry->ordinal;
            return kOk;
        }
    }
    return kInvalidValue;
}

static MmResult options_set_printscreen_format(Options *options, const char *svalue) {
    for (const NameOrdinalPair *entry = options_printscreen_map; entry->name; ++entry) {
        if (cstring_casecmp(svalue, entry->name) == 0) {
            options->printscreen_format = entry->ordinal;
            return kOk;
        }
    }
    return kInvalidValue;
}

static MmResult options_set_compile(Options *options, const char *svalue) {
    for (const NameOrdinalPair *entry = options_compile_map; entry->name; ++entry) {
        if (cstring_casecmp(svalue, entry->name) == 0) {
            options->compile = entry->ordinal;
            return kOk;
        }
    }
    return kInvalidValue;
}

static MmResult options_set_audio(Options *options, int ivalue) {
    if (ivalue == 0 || ivalue == 1) {
        options->audio = ivalue;
        return kOk;
    } else {
        return kInvalidValue;
    }
}

static MmResult options_set_auto_scale(Options *options, int ivalue) {
    if (ivalue == 0 || ivalue == 1) {
        options->auto_scale = ivalue;
        return kOk;
    } else {
        return kInvalidValue;
    }
}

static MmResult options_set_base(Options *options, int ivalue) {
    if (ivalue == 0 || ivalue == 1) {
        options->base = ivalue;
        return kOk;
    } else {
        return kInvalidValue;
    }
}

static MmResult options_set_break_key(Options *options, int ivalue) {
    if (ivalue >= 0 && ivalue < 256) {  // 0: no key stops a program
        SDL_AtomicSet(&options->break_key, ivalue);
        return kOk;
    } else {
        return kInvalidValue;
    }
}

static MmResult options_set_codepage(Options *options, const char *page_name) {
    for (const NameOrdinalPair *entry = codepage_name_to_ordinal_map; entry->name; ++entry) {
        if (cstring_casecmp(page_name, entry->name) == 0) {
            options->codepage = codepage_data_to_ordinal_map[entry->ordinal].name;
            return kOk;
        }
    }
    return kInvalidValue;
}

static MmResult options_set_console(Options *options, const char *svalue) {
    for (const NameOrdinalPair *entry = options_console_map; entry->name; ++entry) {
        if (cstring_casecmp(svalue, entry->name) == 0) {
            options->console = entry->ordinal;
            return kOk;
        }
    }
    return kInvalidValue;
}

static MmResult options_colour_index(const char *name, size_t len, int *index) {
    while (len > 0 && name[0] == ' ') { name++; len--; }
    while (len > 0 && name[len - 1] == ' ') len--;
    char buf[16];
    if (len >= sizeof(buf)) return kInvalidValue;
    memcpy(buf, name, len);
    buf[len] = '\0';
    for (const NameOrdinalPair *entry = options_colour_map; entry->name; ++entry) {
        if (cstring_casecmp(buf, entry->name) == 0) {
            *index = entry->ordinal;
            return kOk;
        }
    }
    return kInvalidValue;
}

// "" for the device's colours, or "fc[, bc]" by name; bc is Black when it is left out.
static MmResult options_set_default_colours(Options *options, const char *svalue) {
    const char *p = svalue;
    while (*p == ' ') p++;
    if (!*p) {
        options->default_colours = false;
        return kOk;
    }
    int fc = 0, bc = 0;
    const char *comma = strchr(svalue, ',');
    MmResult result = options_colour_index(svalue, comma ? (size_t) (comma - svalue) : strlen(svalue), &fc);
    if (SUCCEEDED(result) && comma) result = options_colour_index(comma + 1, strlen(comma + 1), &bc);
    if (FAILED(result)) return result;
    if (fc == bc) return kInvalidValue;
    options->default_colours = true;
    options->default_fc = options_colour_rgbs[fc];
    options->default_bc = options_colour_rgbs[bc];
    return kOk;
}

// "Off", "On" or "On, NoReset", as OPTION AUTORUN takes it.
static MmResult options_set_autorun(Options *options, const char *svalue) {
    if (cstring_casecmp(svalue, "Off") == 0) {
        options->autorun = 0;
        options->autorun_noreset = false;
    } else if (cstring_casecmp(svalue, "On") == 0) {
        options->autorun = 1;
        options->autorun_noreset = false;
    } else if (cstring_casecmp(svalue, "On, NoReset") == 0) {
        options->autorun = 1;
        options->autorun_noreset = true;
    } else {
        return kInvalidValue;
    }
    return kOk;
}

// "" for mode 1, or "mode[, depth] for device", depth 8 or 16, device a name
// -s takes: each board keeps its own, so the mode holds for that device only.
// Which modes a device has is checked where the mode is set and where it is
// used.
static MmResult options_set_default_mode(Options *options, const char *svalue) {
    const char *p = svalue;
    while (*p == ' ') p++;
    if (!*p) {
        options->default_mode = 0;
        options->default_depth = 8;
        return kOk;
    }
    char *end = NULL;
    const long mode = strtol(p, &end, 10);
    if (end == p || mode < 1 || mode > 99) return kInvalidValue;
    long depth = 8;
    while (*end == ' ') end++;
    if (*end == ',') {
        p = end + 1;
        depth = strtol(p, &end, 10);
        if (end == p || (depth != 8 && depth != 16)) return kInvalidValue;
        while (*end == ' ') end++;
    }
    if (tolower((unsigned char) end[0]) != 'f' || tolower((unsigned char) end[1]) != 'o'
            || tolower((unsigned char) end[2]) != 'r' || end[3] != ' ') {
        return kInvalidValue;
    }
    end += 4;
    while (*end == ' ') end++;
    const int device = options_simulate_from_string(end);
    if (device <= kSimulateUnspecified) return kInvalidValue;
    options->default_mode = (int) mode;
    options->default_depth = (int) depth;
    options->default_mode_device = (OptionsSimulate) device;
    return kOk;
}

static MmResult options_set_default_type(Options *options, const char *svalue) {
    for (const NameOrdinalPair *entry = options_default_type_map; entry->name; ++entry) {
        if (cstring_casecmp(svalue, entry->name) == 0) {
            options->default_type = entry->ordinal;
            return kOk;
        }
    }
    return kInvalidValue;
}

static MmResult options_set_editor(Options *options, const char *svalue) {
    if (svalue[0] == '\0') return kInvalidValue;
    if (strlen(svalue) >= STRINGSIZE) return kStringTooLong;

    if (cstring_casecmp(svalue, "code") == 0) {
        strcpy(options->editor, "VSCode");
    } else if (cstring_casecmp(svalue, "default") == 0) {
        strcpy(options->editor, "Internal");
    } else {
        // Convert to standard capitalisation for standard editor names.
        options->editor[0] = '\0';
        for (const OptionsEditor *editor = options_editors; editor->name; ++editor) {
            if (cstring_casecmp(svalue, editor->name) == 0) {
                strcpy(options->editor, editor->name);
            }
        }
        if (options->editor[0] == '\0') strcpy(options->editor, svalue);
    }
    return kOk;
}

static MmResult options_set_explicit_type(Options *options, const char *svalue) {
    bool zvalue = false;
    MmResult result = options_parse_boolean(svalue, &zvalue);
    if (FAILED(result)) return result;
    options->explicit_type = zvalue;
    return kOk;
}

static MmResult options_set_fn_key(Options *options, OptionsId id, const char *svalue) {
    CHECK_PARAM(id >= kOptionF1 && id <= kOptionF12);
    // fixed in PicoMite 6aa8870
    // The key's slot holds OPTIONS_MAX_FN_KEY_LEN characters, not STRINGSIZE.
    if (strlen(svalue) > OPTIONS_MAX_FN_KEY_LEN) return kStringTooLong;
    strcpy(options->fn_keys[id - kOptionF1], svalue);
    return kOk;
}

static MmResult options_set_list_case(Options *options, const char *svalue) {
    for (const NameOrdinalPair *entry = options_list_case_map; entry->name; ++entry) {
        if (cstring_casecmp(svalue, entry->name) == 0) {
            options->list_case = entry->ordinal;
            return kOk;
        }
    }
    return kInvalidValue;
}

static MmResult options_set_log(Options *options, const char *svalue) {
    for (const NameOrdinalPair *entry = options_log_map; entry->name; ++entry) {
        if (cstring_casecmp(svalue, entry->name) == 0) {
            options->log = entry->ordinal;
            switch (options->log) {
                case kLoggerLevelNone:
                case kLoggerLevelDebug:
                case kLoggerLevelInfo:
                case kLoggerLevelWarning:
                case kLoggerLevelError:
                    return logger_set_min_level(options->log);
                default:
                    return kInvalidValue;
            }
            return kOk;
        }
    }
    return kInvalidValue;
}

static MmResult options_set_edit_font(Options *options, const char *svalue) {
    for (const NameOrdinalPair *entry = options_edit_font_map; entry->name; ++entry) {
        if (cstring_casecmp(svalue, entry->name) == 0) {
            options->edit_font = entry->ordinal;
            return kOk;
        }
    }
    return kInvalidValue;
}

/** "30" or "30, M". */
static MmResult options_set_screen_keyboard(Options *options, const char *svalue) {
    char *end = NULL;
    const long percent = strtol(svalue, &end, 10);
    if (end == svalue || percent < 0 || percent > 50) return kInvalidValue;
    while (*end == ' ' || *end == ',') end++;
    if (*end && (toupper((unsigned char) *end) != 'M' || end[1])) return kInvalidValue;
    options->screen_keyboard = (int) percent;
    options->screen_keyboard_hold = *end != '\0';
    return kOk;
}

static MmResult options_set_search_path(Options *options, const char *svalue) {
    // LOG_FN_ENTRY("options=%p, svalue=\"%s\"", options, svalue);

    if (svalue[0] == '\0') {
        strcpy(options->search_path, "");
        RETURN_RESULT(kOk);
    }

    char canonical_path[STRINGSIZE];
    ON_FAILURE_RETURN(path_get_canonical(svalue, canonical_path, STRINGSIZE));
    if (!path_exists(canonical_path)) RETURN_RESULT(kFileNotFound);
    if (!path_is_directory(canonical_path)) RETURN_RESULT(kNotADirectory);

    strcpy(options->search_path, canonical_path);
    RETURN_RESULT(kOk);
}

static MmResult options_set_simulate(Options *options, const char *svalue) {
    int match = options_simulate_from_string(svalue);
    if (match == -1) return kInvalidValue;
    options->simulate = (OptionsSimulate) match;
    return kOk;
}

// A layout the PicoMite and the CMM2 V8 name (the CMM2's DE is the
// PicoMite's GR), "None" after OPTION KEYBOARD DISABLE, or "" for the device's.
static MmResult options_set_keyboard(Options *options, const char *svalue) {
    static const char *const layouts[] = { "", "None", "US", "UK", "FR", "GR", "IT", "BE", "ES", "BR", NULL };
    for (const char *const *l = layouts; *l; l++) {
        if (cstring_casecmp(svalue, *l) == 0) {
            strcpy(options->keyboard, *l);
            return kOk;
        }
    }
    return kInvalidValue;
}

// "" unset, or "name for DEVICE": the name OPTION PLATFORM gave on that -s device.
static MmResult options_set_platform(Options *options, const char *svalue) {
    if (!*svalue) {
        options->platform[0] = '\0';
        return kOk;
    }
    // The rightmost " for " followed by a device's name: the name may hold
    // " for " itself, and so may a device's ("MMBasic for Windows").
    const char *sep = NULL;
    int device = -1;
    for (const char *p = svalue; (p = strstr(p, " for ")); p++) {
        const int d = options_simulate_from_string(p + 5);
        if (d > kSimulateUnspecified) {
            sep = p;
            device = d;
        }
    }
    if (!sep || sep == svalue || (size_t) (sep - svalue) >= sizeof(options->platform)) return kInvalidValue;
    memcpy(options->platform, svalue, (size_t) (sep - svalue));
    options->platform[sep - svalue] = '\0';
    options->platform_device = (OptionsSimulate) device;
    return kOk;
}

// Checks one half of a daylight saving rule, Mm.w.d[/h]: month, week of it (5
// the last), day of the week (0 Sunday), hour. Returns what follows, or NULL.
static const char *options_timezone_rule_part(const char *p) {
    int m = 0, w = 0, d = 0, h = 2, n = 0;
    while (*p == ' ') p++;
    if (toupper(*p) != 'M' || sscanf(p + 1, "%2d.%1d.%1d%n", &m, &w, &d, &n) != 3) return NULL;
    p += n + 1;
    if (*p == '/') {
        if (sscanf(p + 1, "%2d%n", &h, &n) != 1) return NULL;
        p += n + 1;
    }
    while (*p == ' ') p++;
    return (m < 1 || m > 12 || w < 1 || w > 5 || d < 0 || d > 6 || h < 0 || h > 31) ? NULL : p;
}

// Off, or hours from UTC, -12 to 14, in whole quarters, and a daylight saving
// rule: EU, US, AU, NZ or one written out, M3.5.0,M10.5.0.
/** "port" or "port, timeout"; the timeout only with a place for it. */
static MmResult options_set_port(const char *svalue, int *port, int *timeout) {
    int p = 0, t = OPTIONS_TCP_TIMEOUT, end = 0;
    if (sscanf(svalue, "%d%n", &p, &end) != 1) return kInvalidValue;
    if (svalue[end]) {
        int more = 0;
        if (!timeout || sscanf(svalue + end, " , %d%n", &t, &more) != 1 || svalue[end + more]) return kInvalidValue;
    }
    if (p < 0 || p > 65535 || t < 1000 || t > 20000) return kInvalidValue;
    *port = p;
    if (timeout) *timeout = t;
    return kOk;
}

static MmResult options_set_timezone(Options *options, const char *svalue) {
    if (cstring_casecmp(svalue, "Off") == 0) {
        options->timezone = OPTIONS_TIMEZONE_OFF;
        options->timezone_rule[0] = '\0';
        return kOk;
    }
    char *end = NULL;
    const double h = strtod(svalue, &end);
    if (end == svalue || (*end != '\0' && *end != ',')) return kInvalidValue;
    if (h < -12.0 || h > 14.0 || h * 4 != (double) (int) (h * 4)) return kInvalidValue;

    char rule[sizeof(options->timezone_rule)] = { 0 };
    if (*end == ',') {
        static const char *const names[] = { "EU", "US", "AU", "NZ" };
        const char *p = end + 1;
        while (*p == ' ') p++;
        for (int i = 0; i < 4; i++) {
            if (cstring_casecmp(p, names[i]) == 0) strcpy(rule, names[i]);
        }
        if (!rule[0]) {
            if (strlen(p) >= sizeof(rule)) return kInvalidValue;
            const char *q = options_timezone_rule_part(p);
            if (!q || *q != ',' || !(q = options_timezone_rule_part(q + 1)) || *q) return kInvalidValue;
            strcpy(rule, p);
        }
    }
    options->timezone = (int) (h * 4);
    strcpy(options->timezone_rule, rule);
    return kOk;
}

static MmResult options_set_tab(Options *options, int ivalue) {
    if (ivalue == 2 || ivalue == 4 || ivalue == 8) {
        options->tab = (char) ivalue;
        return kOk;
    } else {
        return kInvalidValue;
    }
}

static MmResult options_set_continuation_lines(Options *options, int ivalue) {
    if (ivalue == 0 || ivalue == 1) {
        options->continuation_lines = ivalue;
        return kOk;
    } else {
        return kInvalidValue;
    }
}

static MmResult options_set_syntax_highlight(Options *options, int ivalue) {
    if (ivalue == 0 || ivalue == 1) {
        options->syntax_highlight = ivalue;
        return kOk;
    } else {
        return kInvalidValue;
    }
}

MmResult options_set_float_value(Options *options, OptionsId id, MMFLOAT fvalue) {
    switch (id) {

#if defined(OPTION_TESTS)
        case kOptionZFloat:
            options->zfloat = fvalue;
            return kOk;
#endif

        default:
            return INTERNAL_FAULT;
    }
}

MmResult options_set_integer_value(Options *options, OptionsId id, MMINTEGER ivalue) {
    switch (id) {
        case kOptionAudio:     return options_set_audio(options, ivalue);
        case kOptionAutoScale: return options_set_auto_scale(options, ivalue);
        case kOptionBase:      return options_set_base(options, ivalue);
        case kOptionBreakKey:  return options_set_break_key(options, ivalue);
        case kOptionTab:       return options_set_tab(options, ivalue);
        case kOptionSyntaxHighlight:  return options_set_syntax_highlight(options, ivalue);
        case kOptionContinuationLines:  return options_set_continuation_lines(options, ivalue);

#if defined(OPTION_TESTS)
        case kOptionZBoolean:
            if (ivalue == 0 || ivalue == 1) {
                options->zboolean = ivalue;
                return kOk;
            } else {
                return kInvalidValue;
            }
        case kOptionZInteger:
            options->zinteger = ivalue;
            return kOk;
#endif

        default:
            return INTERNAL_FAULT;
    }
}

MmResult options_set_string_value(Options *options, OptionsId id, const char *svalue) {

    switch (options_definitions[id].type) {
        case kOptionTypeBoolean: {
            bool zvalue = false;
            MmResult result = options_parse_boolean(svalue, &zvalue);
            if (FAILED(result)) return result;
            return options_set_integer_value(options, id, (MMINTEGER) zvalue);
        }

        case kOptionTypeFloat: {
            MMFLOAT fvalue = 0.0;
            MmResult result = options_parse_float(svalue, &fvalue);
            if (FAILED(result)) return result;
            return options_set_float_value(options, id, fvalue);
        }

        case kOptionTypeInteger: {
            int ivalue = 0;
            MmResult result = options_parse_integer(svalue, &ivalue);
            if (FAILED(result)) return result;
            return options_set_integer_value(options, id, ivalue);
        }

        case kOptionTypeString:
            // Nothing to do, svalue is already initialised.
            break;

        default:
            return INTERNAL_FAULT_EX("invalid OptionType: %d", options_definitions[id].type);
    }

    switch (id) {
        case kOptionAngle:        return options_set_angle(options, svalue);
        case kOptionCodePage:     return options_set_codepage(options, svalue);
        case kOptionPrintScreenFormat: return options_set_printscreen_format(options, svalue);
        case kOptionCompile:      return options_set_compile(options, svalue);
        case kOptionConsole:      return options_set_console(options, svalue);
        case kOptionDefaultColours: return options_set_default_colours(options, svalue);
        case kOptionDefaultMode:  return options_set_default_mode(options, svalue);
        case kOptionAutorun:      return options_set_autorun(options, svalue);
        case kOptionDefaultType:  return options_set_default_type(options, svalue);
        case kOptionEditFont:     return options_set_edit_font(options, svalue);
        case kOptionEditor:       return options_set_editor(options, svalue);
        case kOptionExplicitType: return options_set_explicit_type(options, svalue);
        case kOptionF1:
        case kOptionF2:
        case kOptionF3:
        case kOptionF4:
        case kOptionF5:
        case kOptionF6:
        case kOptionF7:
        case kOptionF8:
        case kOptionF9:
        case kOptionF10:
        case kOptionF11:
        case kOptionF12:          return options_set_fn_key(options, id, svalue);
        case kOptionListCase:     return options_set_list_case(options, svalue);
        case kOptionLog:          return options_set_log(options, svalue);
        case kOptionScreenKeyboard: return options_set_screen_keyboard(options, svalue);
        case kOptionSearchPath:   return options_set_search_path(options, svalue);
        case kOptionSimulate:     return options_set_simulate(options, svalue);
        case kOptionKeyboard:     return options_set_keyboard(options, svalue);
        case kOptionPlatform:     return options_set_platform(options, svalue);
        case kOptionTcpServerPort: return options_set_port(svalue, &options->tcp_port, &options->tcp_timeout);
        case kOptionTimezone:     return options_set_timezone(options, svalue);
        case kOptionUdpServerPort: return options_set_port(svalue, &options->udp_port, NULL);

#if defined(OPTION_TESTS)
        case kOptionZString:
            if (strlen(svalue) >= STRINGSIZE) return kStringTooLong;
            strcpy(options->zstring, svalue);
            return kOk;
#endif

        default: return kUnknownOption;
    }
}

int options_simulate_from_string(const char *s) {
    if (!s) return -1;
    for (const NameOrdinalPair *entry = options_simulate_map; entry->name; ++entry) {
        if (cstring_casecmp(s, entry->name) == 0) {
            return entry->ordinal;
        }
    }
    return -1;
}

const char *options_simulate_to_string(OptionsSimulate simulate) {
    for (const NameOrdinalPair *entry = options_simulate_map; entry->name; entry++) {
        if (entry->ordinal == (int) simulate) return entry->name;
    }
    return NULL;
}
