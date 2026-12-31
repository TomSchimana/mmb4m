/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_mminfo.c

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

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>

#include "../common/mmb4l.h"
#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/file.h"
#include "../common/flash.h"
#include "../common/fonttbl.h"
#include "../common/gamepad.h"
#include "../common/gpio.h"
#include "../common/graphics.h"
#include "../common/screen_colours.h"
#include "../common/keyboard.h"
#include "../common/audio.h"
#include "../common/memory.h"
#include "../common/mmtime.h"
#include "../common/parse.h"
#include "../common/path.h"
#include "../common/program.h"
#include "../common/screen_keyboard.h"
#include "../common/screen_memory.h"
#include "../common/system.h"
#include "../common/utility.h"
#include "../common/watchdog.h"
#include "../common/web.h"

#include "../commands/cmd_git.h"
#include "../core/compile.h"
#include "../core/thread.h"

extern char cmd_run_args[STRINGSIZE];

static void mminfo_architecture(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    g_rtn_type = T_STR;
    strcpy(g_string_rtn, MM_ARCH);
    CtoM(g_string_rtn);
}

/** MM.INFO(AUTORUN): On or Off, as the PicoMite answers it. */
static void mminfo_autorun(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    strcpy(g_string_rtn, mmb_options.autorun ? "On" : "Off");
    CtoM(g_string_rtn);
    g_rtn_type = T_STR;
}

static void mminfo_bcolour(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = graphics_bcolour;
    g_rtn_type = T_INT;
}

static void mminfo_calldepth(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = LocalIndex % LEVELS_PER_THREAD;
    g_rtn_type = T_INT;
}

static void mminfo_cmdline(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    g_rtn_type = T_STR;
    strcpy(g_string_rtn, cmd_run_args);
    CtoM(g_string_rtn);
}

// What OPTION COMPILE did since the last RUN, much as on the PicoMite: OFF,
// NONE without a program, or COMPILED and how many statements were translated
// and run.
static void mminfo_compile(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    g_rtn_type = T_STR;
    compile_report(g_string_rtn, STRINGSIZE);
    CtoM(g_string_rtn);
}

static void mminfo_cpuspeed(const char *p) {
    if (!mmb_features.has_mminfo_cpuspeed) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);

    if (*p == '$') ++p;  // the PicoMite takes MM.INFO$(CPUSPEED$)
    if (!parse_is_end(p)) ERROR_SYNTAX;
    if (mmb_features.graphics_type == kGraphicsTypeCmm2) {
        g_rtn_type = T_INT;
        g_integer_rtn = 480000000;  // of the generation 2
        return;
    }
    g_rtn_type = T_STR;
    g_string_rtn = GetTempStrMemory();
    strcpy(g_string_rtn, "378000000");
    CtoM(g_string_rtn);
}

static void mminfo_cputime(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_rtn_type = T_INT;
    g_integer_rtn = mmtime_get_cputime_ns();
}

static void mminfo_current(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    g_rtn_type = T_STR;
    strcpy(g_string_rtn, CurrentFile[0] == '\0' ? "NONE" : CurrentFile);
    CtoM(g_string_rtn);
}

MmResult get_mmdevice(char *device) {
    strcpy(device, mmb_features.device);
    return kOk;
}

static void mminfo_device(const char *p) {
    const char *p2;
    g_rtn_type = T_STR;
    if ((p2 = checkstring(p, "X"))) {
        // With the 'X' flag we always return the real device: the name it has
        // without a board's -s.
        if (!parse_is_end(p2)) error_throw(kUnexpectedText);
        g_string_rtn = GetTempStrMemory();
        const OptionsSimulate host = simulate_is_host(mmb_options.simulate) ? mmb_options.simulate
                                                                            : program_host_device();
        strcpy(g_string_rtn, host == kSimulateMmb4m ? "MMB4M" : "MMB4L");
    } else {
        // Without the 'X' flag we can return a value set using OPTION SIMULATE.
        if (!parse_is_end(p)) error_throw(kUnexpectedText);
        g_string_rtn = GetTempStrMemory();
        MmResult result = get_mmdevice(g_string_rtn);
        if (FAILED(result)) {
            error_throw(result);
            return;
        }
    }
    CtoM(g_string_rtn);
}

static void mminfo_drive(const char *p) {
    if (!mmb_features.has_mminfo_drive) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);

    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_rtn_type = T_STR;
    g_string_rtn = GetTempStrMemory();
    strcpy(g_string_rtn, "A:");
    CtoM(g_string_rtn);
}

static void mminfo_directory(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;

    g_rtn_type = T_STR;
    g_string_rtn = GetTempStrMemory();
    ON_FAILURE_ERROR(file_getcwd(g_string_rtn, STRINGSIZE));
    if (mmb_features.has_mminfo_drive) path_as_on_drive(g_string_rtn, STRINGSIZE);

    // Add a trailing '/' if one is not already present.
    size_t len = strlen(g_string_rtn);
    if (g_string_rtn[len - 1] != '/' && FAILED(cstring_cat(g_string_rtn, "/", STRINGSIZE))) {
        ON_FAILURE_ERROR(kStringTooLong);
    }

    CtoM(g_string_rtn);
}

static void mminfo_envvar(const char *p) {
    const char *name = getCstring(p);
    const char *value = getenv(name);
    if (!value) value = "";
    if (strlen(value) >= STRINGSIZE) ERROR_ENV_VAR_TOO_LONG;
    g_string_rtn = GetTempStrMemory();
    g_rtn_type = T_STR;
    strcpy(g_string_rtn, value);
    CtoM(g_string_rtn);
}

static void mminfo_errmsg(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc > 1) ERROR_ARGUMENT_COUNT;

    // Before the results are set: the argument's evaluation sets them too.
    const char *text = argc == 0 ? error_message_text() : mmresult_to_default_string((MmResult) getinteger(argv[0]));

    g_string_rtn = GetTempStrMemory();
    g_rtn_type = T_STR;
    strcpy(g_string_rtn, text);
    CtoM(g_string_rtn);
}

static void mminfo_errno(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = mmb_error_state_ptr->code;
    g_rtn_type = T_INT;
}

static char *get_path(const char *p) {
    char *path = GetTempStrMemory();
    ON_FAILURE_ERROR_EX(parse_filename(p, path, STRINGSIZE), NULL);
    return path;
}

static void mminfo_exists_dir(const char *p) {
    const char *path = get_path(p);
    FileInfo info;
    ON_FAILURE_ERROR(file_info(path, &info));
    g_rtn_type = T_INT;
    g_integer_rtn = info.exists && (info.type == kFileTypeDirectory);
}

static void mminfo_exists_file(const char *p) {
    const char *path = get_path(p);
    FileInfo info;
    ON_FAILURE_ERROR(file_info(path, &info));
    g_rtn_type = T_INT;
    // Version 8 says -1 for a directory; Thomas Hugo Williams' sptools add this
    // to MM.INFO(EXISTS DIR), which would then find no directory at all.
    g_integer_rtn = info.exists && (info.type == kFileTypeRegularFile);
}

static void mminfo_exists_symlink(const char *p) {
    const char *path = get_path(p);
    g_rtn_type = T_INT;
    g_integer_rtn = file_exists_symlink(path);
}

/** checkstring(), but the variable file$ is not the keyword FILE. */
static const char *exists_keyword(const char *p, const char *keyword) {
    skipspace(p);
    return p[strlen(keyword)] == '$' ? NULL : checkstring(p, keyword);
}

static void mminfo_exists(const char *p) {
    const char *p2;
    if ((p2 = exists_keyword(p, "DIR"))) {
        mminfo_exists_dir(p2);
    } else if ((p2 = exists_keyword(p, "FILE"))) {
        mminfo_exists_file(p2);
    } else if ((p2 = exists_keyword(p, "SYMLINK"))) {
        mminfo_exists_symlink(p2);
    } else {
        const char *path = get_path(p);
        FileInfo info;
        ON_FAILURE_ERROR(file_info(path, &info));
        g_rtn_type = T_INT;
        g_integer_rtn = info.exists ? 1 : 0;
    }
}

static void mminfo_exitcode(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_rtn_type = T_INT;
    g_integer_rtn = mmb_state.exit_code;
}

static void mminfo_fcolour(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = graphics_fcolour;
    g_rtn_type = T_INT;
}

static void mminfo_filesize(const char *p) {
    const char *path = get_path(p);
    FileInfo info;
    ON_FAILURE_ERROR(file_info(path, &info));
    g_rtn_type = T_INT;
    if (info.exists) {
        if (info.type == kFileTypeDirectory) {
            g_integer_rtn = -2; // TODO: this matches the Colour Maximite 2,
                                // but possibly it should return info.size.
        } else {
            g_integer_rtn = info.size;
        }
    } else {
        g_integer_rtn = -1;
    }
}

static void mminfo_flash_address(const char *p) {
    if (!mmb_features.has_cmd_flash) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);

    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ERROR_ARGUMENT_COUNT;
    const int flash_index = getint(argv[0], 1, FLASH_NUM_IMAGE_SLOTS) - 1;
    g_rtn_type = T_INT;
    ON_FAILURE_ERROR(flash_get_addr(flash_index, (char **) &g_integer_rtn));
}

static void mminfo_font(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = graphics_font >> 4;
    g_rtn_type = T_INT;
}

static void mminfo_fontheight(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = font_height(graphics_font);
    g_rtn_type = T_INT;
}

static void mminfo_fontwidth(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = font_width(graphics_font);
    g_rtn_type = T_INT;
}

static void mminfo_gamepad(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ERROR_ARGUMENT_COUNT;
    MMINTEGER id = getint(argv[0], 1, 4);
    g_string_rtn = GetTempStrMemory();
    MmResult result = gamepad_info(id, g_string_rtn);
    if (result == kGamepadNotFound) {
        strcpy(g_string_rtn, "");
    } else if (FAILED(result)) {
        error_throw(result);
    }
    g_rtn_type = T_STR;
    CtoM(g_string_rtn);
}

/** Whether a CMM2 writes to a video page or its framebuffer, not to a buffer of GRAPHICS. */
static bool cmm2_writes_a_page(void) {
    return mmb_features.graphics_type == kGraphicsTypeCmm2 && graphics_current
            && (graphics_current->id < graphics_page_count()
                || graphics_current->id == GRAPHICS_SURFACE_WORLD);
}

void mminfo_hres(const char *p, bool check_feature) {
    if (check_feature && !mmb_features.has_mminfo_res) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);

    bool pixel = true;
    const char *p2;
    if ((p2 = checkstring(p, "C")) || (p2 = checkstring(p, "CHAR"))) {
        pixel = false;
    } else if (!parse_is_end(p)) {
        ERROR_SYNTAX;
    }

    int width = 0;
    if (mmb_features.graphics_type == kGraphicsTypeMmb4l) {
        if (graphics_current) {
            width = graphics_current->width;
        } else {
            int height = 0;
            ON_FAILURE_ERROR(display_get_size(true, &width, &height));
        }
    } else if (cmm2_writes_a_page()) {
        // Which PAGE RESIZE and the framebuffer give a size of its own.
        width = graphics_current->width;
    } else {
        width = graphics_surfaces[0].width;
    }

    if (!pixel) {
        width /= font_width(graphics_font);
    }

    g_rtn_type = T_INT;
    g_integer_rtn = width;
}

static void mminfo_hpos(const char *p) {
    bool pixel = true;
    const char *p2;
    if ((p2 = checkstring(p, "C")) || (p2 = checkstring(p, "CHAR"))) {
        pixel = false;
    } else if (!parse_is_end(p)) {
        ERROR_SYNTAX;
    }

    int hpos = 0;
    if (graphics_current) {
        hpos = graphics_current->cursor_x;
    } else if (mmb_features.graphics_type == kGraphicsTypeMmb4l) {
        int vpos = 0;
        display_get_cursor_pos(true, &hpos, &vpos);
    } else {
        hpos = graphics_surfaces[0].cursor_x;
    }

    if (!pixel) {
        hpos /= font_width(graphics_font);
    }

    g_rtn_type = T_INT;
    g_integer_rtn = hpos;
}

static void mminfo_line(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_rtn_type = T_STR;
    // As in version 8: the number of the line, "LIBRARY" for one of the
    // library's, "UNKNOWN" at the prompt.
    g_string_rtn = GetTempStrMemory();
    int line;
    char file[STRINGSIZE];
    error_get_line_and_file(&line, file);
    if (line == -1) {
        strcpy(g_string_rtn, "UNKNOWN");
    } else if (program_library_start && CurrentLinePtr >= program_library_start) {
        strcpy(g_string_rtn, "LIBRARY");
    } else {
        sprintf(g_string_rtn, "%d", line);
    }
    CtoM(sret);
}

static void mminfo_option(const char *p) {
    const char *q;
    // OPTION PROFILING has no entry in the options table: On or Off, as on the CMM2 V8.
    if ((q = checkstring(p, "PROFILING"))) {
        if (!parse_is_end(q)) ERROR_SYNTAX;
        g_rtn_type = T_STR;
        g_string_rtn = GetTempStrMemory();
        strcpy(g_string_rtn, mmb_profiling ? "On" : "Off");
        CtoM(g_string_rtn);
        return;
    }

    if (mmb_features.graphics_type == kGraphicsTypeCmm2 && checkstring(p, "MOUSE")) {
        g_integer_rtn = -1;  // as on a CMM2 where OPTION MOUSE was never given; programs ask first
        g_rtn_type = T_INT;
        return;
    }
    // The PicoMite's and the CMM2's hardware, and the PicoMite's WiFi network.
    for (const char *const *h = options_hardware; *h; h++) {
        if (checkstring(p, (char *) *h)) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    }
    if (checkstring(p, "SSID")) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    // Version 8's console size, in characters: the terminal's, or the window's that PRINT goes to.
    const bool want_height = checkstring(p, "HEIGHT") != NULL;
    if (want_height || checkstring(p, "WIDTH")) {
        int width = 0, height = 0;
        ON_FAILURE_ERROR(display_get_size(false, &width, &height));
        g_integer_rtn = want_height ? height : width;
        g_rtn_type = T_INT;
        return;
    }
    if (checkstring(p, "LEGACY")) {
        g_rtn_type = T_STR;
        g_string_rtn = GetTempStrMemory();
        strcpy(g_string_rtn, graphics_legacy ? "On" : "Off");
        CtoM(g_string_rtn);
        return;
    }

    if (checkstring(p, "Y_AXIS")) {
        g_rtn_type = T_STR;
        g_string_rtn = GetTempStrMemory();
        strcpy(g_string_rtn, graphics_y_up ? "UP" : "DOWN");
        CtoM(g_string_rtn);
        return;
    }

    OptionsDefinition *def = NULL;
    for (def = options_definitions; def->name; def++) {
        if (checkstring(p, (char *) def->name)) break;
    }

    if (!def->name) ERROR_UNKNOWN_OPTION;

    switch (def->type) {
        case kOptionTypeFloat:
            g_rtn_type = T_NBR;
            ON_FAILURE_ERROR(options_get_float_value(&mmb_options, def->id, &g_float_rtn));
            break;

        case kOptionTypeInteger:
        case kOptionTypeBoolean:
            if (def->id == kOptionAudio && mmb_options.simulate != kSimulateUnspecified
                    && !simulate_is_host(mmb_options.simulate) && mmb_options.simulate != kSimulateMmb4w) {
                // As the boards answer it, how the audio is wired: the CMM2 V8's
                // DAC, the PicoMite's PWM; NONE with OPTION AUDIO OFF. MMB4M and
                // MMB4L keep their 0 or 1.
                g_rtn_type = T_STR;
                g_string_rtn = GetTempStrMemory();
                strcpy(g_string_rtn, !mmb_options.audio ? "NONE"
                                     : mmb_options.simulate == kSimulateCmm2 ? "DAC" : "PWM");
                CtoM(g_string_rtn);
                break;
            }
            g_rtn_type = T_INT;
            ON_FAILURE_ERROR(options_get_integer_value(&mmb_options, def->id, &g_integer_rtn));
            break;

        case kOptionTypeString:
            g_rtn_type = T_STR;
            g_string_rtn = GetTempStrMemory();
            if (def->id == kOptionKeyboard) {
                // As the boards answer it: unset, the device's own (the CMM2's
                // UK, the PicoMite's US); "" after DISABLE.
                strcpy(g_string_rtn, !mmb_options.keyboard[0] ? (mmb_options.simulate == kSimulateCmm2 ? "UK" : "US")
                                     : strcmp(mmb_options.keyboard, "None") == 0 ? "" : mmb_options.keyboard);
            } else if (def->id == kOptionAutorun) {
                // As the CMM2 V8 answers it; OPTION LIST adds NoReset.
                strcpy(g_string_rtn, mmb_options.autorun ? "On" : "Off");
            } else if (def->id == kOptionAngle) {
                // As the PicoMite and the CMM2 V8 answer it; OPTION LIST keeps its own case.
                strcpy(g_string_rtn, mmb_options.angle == kDegrees ? "DEGREES" : "RADIANS");
            } else {
                ON_FAILURE_ERROR(options_get_string_value(&mmb_options, def->id, g_string_rtn));
            }
            CtoM(g_string_rtn);
            break;

        default:
            ON_FAILURE_ERROR(INTERNAL_FAULT_EX("invalid OptionType: %d", def->type));
            break;
    }
}

static void mminfo_path(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    g_rtn_type = T_STR;

    if (CurrentFile[0] == '\0') {
        strcpy(g_string_rtn, "NONE");
    } else {
        if (FAILED(path_get_parent(CurrentFile, g_string_rtn, STRINGSIZE))) {
            ERROR_COULD_NOT("determine path");
        }
        if (FAILED(cstring_cat(g_string_rtn, "/", STRINGSIZE))) ON_FAILURE_ERROR(kStringTooLong);
    }

    CtoM(g_string_rtn);
}

static void mminfo_pid(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_rtn_type = T_INT;
    g_integer_rtn = system_getpid();
}

static void mminfo_pin_no(const char *p) {
    if (!mmb_features.has_mminfo_pin) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);

    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ERROR_ARGUMENT_COUNT;

    uint8_t pin_gp = 0;
    const char *tp = argv[0];
    // First try parsing arg as literal GPnn.
    MmResult result = parse_gp_pin(&tp, &pin_gp);
    if (result == kNotParsed) {
        // If that fails treat it as a string expression instead.
        const char *s = getCstring(tp);
        result = parse_gp_pin(&s, &pin_gp);
        if (SUCCEEDED(result)) tp = skipexpression(tp);
    }

    if (FAILED(result)) {
        error_throw(result);
        return;
    }

    if (!parse_is_end(tp)) {
        error_throw(kUnexpectedText);
        return;
    }

    uint8_t pin_num = 0;
    result = gpio_translate_from_pin_gp(pin_gp, &pin_num);
    if (FAILED(result)) {
        error_throw(result);
        return;
    }

    g_rtn_type = T_INT;
    g_integer_rtn = pin_num;
}

static void mminfo_platform(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    g_rtn_type = T_STR;
    // OPTION PLATFORM's name on the device it was set for, else the device's own.
    const bool same = mmb_options.platform_device == mmb_options.simulate
            || (simulate_is_host(mmb_options.platform_device) && simulate_is_host(mmb_options.simulate));
    strcpy(g_string_rtn, mmb_options.platform[0] && same
                         ? mmb_options.platform : mmb_features.platform);
    CtoM(g_string_rtn);
}

static void mminfo_ps2(const char *p) {
    if (!mmb_features.has_mminfo_ps2) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);

    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_rtn_type = T_INT;
    g_integer_rtn = keyboard_get_last_ps2_scancode();
}

static void mminfo_sdcard(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_rtn_type = T_STR;
    g_string_rtn = GetTempStrMemory();
    strcpy(g_string_rtn, "Ready");  // the PicoMite's and the CMM2's word
    CtoM(g_string_rtn);
}

static void mminfo_usb(const char *p) {
    if (!mmb_features.has_mminfo_usb) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);

    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ERROR_ARGUMENT_COUNT;
    const MMINTEGER channel = getint(argv[0], 1, 4);

    g_rtn_type = T_INT;
    g_integer_rtn = 0;
    switch (channel) {
        case 1:
            g_integer_rtn = 1; // Keyboard
            break;
        case 2:
            g_integer_rtn = 2; // Mouse
            break;
        case 3:
        case 4: {
            char *tmp = GetTempMemory(512);
            const MmResult result = gamepad_info(channel - 2, tmp);
            if (SUCCEEDED(result)) {
                if (strstr(tmp, "rightstick") != NULL && strstr(tmp, "leftstick") != NULL) {
                    g_integer_rtn = 129; // Simulate a PS3 Controller
                } else {
                    g_integer_rtn = 130; // Simulate a NEXT SNES Controller
                }
            }
            ClearSpecificTempMemory(tmp);
            break;
        }
        default:
            ON_FAILURE_ERROR(INTERNAL_FAULT_EX("Invalid USB channel: %d", channel));
    }
}

static void mminfo_usb_pid(const char *p) {
    mminfo_usb(p);
    switch (g_integer_rtn) {
        case 1:
            g_integer_rtn = 0x0001;
            break;
        case 2:
            g_integer_rtn = 0x0002;
            break;
        case 129:
            g_integer_rtn = 0x0268; // Simulate a PS3 Controller
            break;
        case 130:
            g_integer_rtn = 0xE501; // Simulate a NEXT SNES Controller
            break;
        default:
            g_integer_rtn = 0;
            break;
    }
}

static void mminfo_usb_vid(const char *p) {
    mminfo_usb(p);
    switch (g_integer_rtn) {
        case 1:
            g_integer_rtn = 0xABCD;
            break;
        case 2:
            g_integer_rtn = 0xABCD;
            break;
        case 129:
            g_integer_rtn = 0x054C; // Simulate a PS3 Controller
            break;
        case 130:
            g_integer_rtn = 0x0810; // Simulate a NEXT SNES Controller
            break;
        default:
            g_integer_rtn = 0;
            break;
    }
}

static void mminfo_version(const char *p) {
    const char *p2;
    g_rtn_type = T_INT;
    if ((p2 = checkstring(p, "MAJOR"))) {
        if (!parse_is_end(p2)) ERROR_SYNTAX;
        g_integer_rtn = MM_MAJOR;
    } else if ((p2 = checkstring(p, "MINOR"))) {
        if (!parse_is_end(p2)) ERROR_SYNTAX;
        g_integer_rtn = MM_MINOR;
    } else if ((p2 = checkstring(p, "MICRO"))) {
        if (!parse_is_end(p2)) ERROR_SYNTAX;
        g_integer_rtn = MM_MICRO;
    } else if ((p2 = checkstring(p, "BUILD"))) {
        if (!parse_is_end(p2)) ERROR_SYNTAX;
        g_integer_rtn = BUILD_NUMBER;
    } else if (!parse_is_end(p)) {
        ERROR_SYNTAX;
    } else {
        g_integer_rtn = MM_VERSION;
    }
}

void mminfo_vres(const char *p, bool check_feature) {
    if (check_feature && !mmb_features.has_mminfo_res) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);

    bool pixel = true;
    const char *p2;
    if ((p2 = checkstring(p, "C")) || (p2 = checkstring(p, "CHAR"))) {
        pixel = false;
    } else if (!parse_is_end(p)) {
        ERROR_SYNTAX;
    }

    int height = 0;
    if (mmb_features.graphics_type == kGraphicsTypeMmb4l) {
        if (graphics_current) {
            height = graphics_current->height;
        } else {
            int width = 0;
            ON_FAILURE_ERROR(display_get_size(true, &width, &height));
        }
    } else if (cmm2_writes_a_page()) {
        // Which PAGE RESIZE and the framebuffer give a size of its own.
        height = graphics_current->height;
    } else {
        height = graphics_surfaces[0].height;
    }

    if (!pixel) {
        height /= font_height(graphics_font);
    }

    g_rtn_type = T_INT;
    g_integer_rtn = height;
}

static void mminfo_vpos(const char *p) {
    bool pixel = true;
    const char *p2;
    if ((p2 = checkstring(p, "C")) || (p2 = checkstring(p, "CHAR"))) {
        pixel = false;
    } else if (!parse_is_end(p)) {
        ERROR_SYNTAX;
    }

    int vpos = 0;
    if (graphics_current) {
        vpos = graphics_row(graphics_current, graphics_current->cursor_y);
    } else if (mmb_features.graphics_type == kGraphicsTypeMmb4l) {
        int hpos = 0;
        display_get_cursor_pos(true, &hpos, &vpos);
    } else {
        vpos = graphics_row(&graphics_surfaces[0], graphics_surfaces[0].cursor_y);
    }

    if (!pixel) {
        vpos /= font_height(graphics_font);
    }

    g_rtn_type = T_INT;
    g_integer_rtn = vpos;
}

/** MM.INFO$(BOOT), why the PicoMite started: here MMBasic is always started afresh. */
static void mminfo_boot(const char *p) {
    if (!parse_is_end(p)) ON_FAILURE_ERROR(kUnexpectedText);
    g_string_rtn = GetTempStrMemory();
    static const char *const causes[] = { "Power On", "Restart", "S/W Watchdog" };
    strcpy(g_string_rtn, causes[watchdog_start_cause()]);
    CtoM(g_string_rtn);
    g_rtn_type = T_STR;
}

/** MM.INFO(RESET): the CMM2's words for what started it. It can be read once. */
static void mminfo_reset(const char *p) {
    if (!parse_is_end(p)) ON_FAILURE_ERROR(kUnexpectedText);
    g_string_rtn = GetTempStrMemory();
    strcpy(g_string_rtn, watchdog_read_reset());
    CtoM(g_string_rtn);
    g_rtn_type = T_STR;
}

/** MM.INFO(HARDWARE): not 0 on a CMM2 of the first generation, the one MM.DEVICE$ names under -s CMM2. */
static void mminfo_hardware(const char *p) {
    if (mmb_options.simulate != kSimulateCmm2) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = 1;
    g_rtn_type = T_INT;
}

/** MM.INFO(IP ADDRESS), (TCP REQUEST n) and the others of WEB. Is it one of them? */
static bool mminfo_web(const char *ep) {
    const char *p;
    if ((p = checkstring(ep, "TCP REQUEST"))) {
        const int number = getint(p, 1, WEB_CONNECTIONS);
        web_listen();
        g_integer_rtn = web_request_waits(number);
    } else if (checkstring(ep, "TCP PORT")) {
        g_integer_rtn = mmb_options.tcp_port;
    } else if (checkstring(ep, "UDP PORT")) {
        g_integer_rtn = mmb_options.udp_port;
    } else if (checkstring(ep, "MAX CONNECTIONS")) {
        g_integer_rtn = WEB_CONNECTIONS;
    } else if (checkstring(ep, "WIFI STATUS") || checkstring(ep, "TCPIP STATUS")) {
        // The devices' numbers: 3 for connected, 0 for not.
        const bool wifi = checkstring(ep, "WIFI STATUS") != NULL;
        g_integer_rtn = strcmp(net_own_address(), "0.0.0.0") == 0 ? 0 : wifi ? 1 : 3;
    } else if (checkstring(ep, "IP ADDRESS")) {
        g_string_rtn = GetTempStrMemory();
        strcpy(g_string_rtn, net_own_address());
        CtoM(g_string_rtn);
        g_rtn_type = T_STR;
        return true;
    } else {
        return false;
    }
    g_rtn_type = T_INT;
    return true;
}

// The PicoMite's and the CMM2's hardware and firmware memory: their
// MM.INFO selectors stop with "Not supported on this platform".
static bool mminfo_is_hardware(const char *p) {
    static const char *const hardware[] = {
        "ADC DMA", "ADC", "BATTERY", "BIOS", "BLUETOOTH", "BOOT COUNT",
        "CALLTABLE", "CHARGING", "CHEAPMAX", "CHEAPTOTAL", "DEBUG", "FLASHTOP",
        "HEAPEND", "I2C", "ID", "ID48", "INTERRUPTS", "LCD320",
        "MAX GP", "MODBUFF ADDRESS", "ONEWIRE",
        "OVERRUN", "PIN", "PIO RX DMA", "PIO TX DMA", "PSRAM",
        "PWM COUNT", "PWM DUTY", "PWM SLICE", "RTC", "SCREENBUFF", "SCROLL",
        "SERIAL", "SPEAKER", "SPI SPEED", "STACK", "STACKPEAK", "SYSTEM HEAP",
        "SYSTICK", "TELNET",
        "TLSHEAP", "TLSHEAPERR", "TLSHEAPMAX", "TOUCH", "USBDRIVE",
        "VALID CPUSPEED", NULL };
    for (const char *const *h = hardware; *h; h++) {
        if (checkstring(p, (char *) *h)) return true;
    }
    return false;
}

int64_t mmb_persistent = 0;

void fun_mmwatchdog(void) {
    g_integer_rtn = watchdog_fired();
    g_rtn_type = T_INT;
}

void fun_mmpersistent(void) {
    g_integer_rtn = mmb_persistent;
    g_rtn_type = T_INT;
}

// As on the CMM2 V8, which always has a screen: 1. A window opens on the first drawing.
void fun_mmdisplay(void) {
    g_integer_rtn = 1;
    g_rtn_type = T_INT;
}

void fun_mmfontheight(void) {
    mminfo_fontheight("");
}

void fun_mmfontwidth(void) {
    mminfo_fontwidth("");
}

void fun_mmheight(void) {
    mminfo_vres("C", false);
}

void fun_mmhpos(void) {
    mminfo_hpos("");
}

void fun_mmvpos(void) {
    mminfo_vpos("");
}

void fun_mmwidth(void) {
    mminfo_hres("C", false);
}


// ---- As on the PicoMite, the Colour Maximite 2 and MMBasic for Windows ----

/** MM.INFO(UPTIME): seconds since MMBasic started, as a float. */
static void mminfo_uptime(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_float_rtn = (MMFLOAT) mmtime_get_uptime_ns() / 1e9;
    g_rtn_type = T_NBR;
}

/** MM.INFO(VARCNT): variables in use, globals and locals. */
static void mminfo_varcnt(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    int count = 0;
    for (int i = 0; i < varcnt; i++) {
        if (vartbl[i].type != T_NOTYPE) count++;
    }
    g_integer_rtn = count;
    g_rtn_type = T_INT;
}

/** MM.INFO(MAX VARS) */
static void mminfo_max_vars(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = MAXVARS;
    g_rtn_type = T_INT;
}

/** MM.INFO(HEAP): free bytes of the heap that holds arrays and strings. */
// The address of the program in memory, as on the PicoMite and the CMM2; PEEK reads it.
static void mminfo_program(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = (MMINTEGER) (uintptr_t) ProgMemory;
    g_rtn_type = T_INT;
}

// The bytes of the program in memory, to the two zeros that end it, as on the CMM2 V8.
static void mminfo_code_size(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    int i = 0;
    while (i + 1 < PROG_FLASH_SIZE && !(ProgMemory[i] == 0 && ProgMemory[i + 1] == 0)) i++;
    g_integer_rtn = i + 1;
    g_rtn_type = T_INT;
}

// The source lines the program was loaded from, as on the CMM2 V8.
static void mminfo_lines(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = program_line_count;
    g_rtn_type = T_INT;
}

// FONT ADDRESS n: where font n's data lies; FONT POINTER n: where its entry in
// the font table lies. As on the PicoMite and the CMM2; PEEK reads both.
static void mminfo_font_address(const char *p, bool pointer) {
    const int n = getint(p, 1, FONT_TABLE_SIZE);
    if (!parse_is_end(skipexpression(p))) ERROR_SYNTAX;
    g_integer_rtn = pointer
            ? (MMINTEGER) (uintptr_t) &FontTable[n]
            : (MMINTEGER) (uintptr_t) FontTable[n];  // here FontTable[n] is font n
    g_rtn_type = T_INT;
}

static void mminfo_persistent(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = mmb_persistent;
    g_rtn_type = T_INT;
}

static void mminfo_heap(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = FreeSpaceOnHeap();
    g_rtn_type = T_INT;
}

/** MM.INFO(KEYBOARD): the PicoMite's on-screen keyboard, Off, as on a board
    without one; elsewhere the CMM2 V8's answer for its keyboard, Connected. */
static void mminfo_keyboard(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    bool picomite = false;
    switch (mmb_options.simulate) {
        case kSimulateGamemite:
        case kSimulatePicocalc:
        case kSimulatePicomiteHdmi:
        case kSimulatePicomiteVga:
        case kSimulatePicomiteVgaUsb: picomite = true; break;
        default: break;
    }
    g_string_rtn = GetTempStrMemory();
    strcpy(g_string_rtn, !picomite ? "Connected" : screen_keyboard_is_programs() ? "On" : "Off");
    CtoM(g_string_rtn);
    g_rtn_type = T_STR;
}

/** MM.INFO(MINHEAP): the least heap free since RUN or NEW. The CMM2 V8 gives the
    lowest address its heap reached; MMB4M's heap has no fixed address, so the
    bytes left at that point. */
static void mminfo_minheap(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = (MMINTEGER) memory_min_free_heap();
    g_rtn_type = T_INT;
}

/** MM.INFO(FREE SPACE) and MM.INFO(DISK SIZE): bytes of the volume holding the current directory. */
static void mminfo_volume(const char *p, bool free_space) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    struct statvfs st;
    if (statvfs(".", &st) != 0) ON_FAILURE_ERROR(errno);
    g_integer_rtn = (MMINTEGER) (free_space ? st.f_bavail : st.f_blocks) * (MMINTEGER) st.f_frsize;
    g_rtn_type = T_INT;
}

/** MM.INFO(MODIFIED file$): "YYYY-MM-DD HH:MM:SS" in local time, or "" if there is no such file. */
static void mminfo_modified(const char *p) {
    const char *path = get_path(p);
    FileInfo info;
    ON_FAILURE_ERROR(file_info(path, &info));
    g_string_rtn = GetTempStrMemory();
    g_rtn_type = T_STR;
    if (info.exists) {
        struct tm tm;
        localtime_r(&info.mtime, &tm);
        strftime(g_string_rtn, STRINGSIZE, "%Y-%m-%d %H:%M:%S", &tm);
    }
    CtoM(g_string_rtn);
}

/** MM.INFO(SOUND): what is playing, "OFF" if nothing. */
static void mminfo_sound(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    cstring_cpy(g_string_rtn, audio_state_name(), STRINGSIZE);
    CtoM(g_string_rtn);
    g_rtn_type = T_STR;
}

/** MM.INFO(SAMPLE PLAYING n): whether PLAY MODSAMPLE is still heard on channel n. */
static void mminfo_sample_playing(const char *p) {
    g_integer_rtn = audio_is_modsample_playing((uint8_t) getint(p, 1, 4));
    g_rtn_type = T_INT;
}

/** MM.INFO(BBC BUFFER [n]): free places in the queue of a PLAY BBC SOUND channel, or of the fullest. */
static void mminfo_bbc_buffer(const char *p) {
    g_integer_rtn = audio_get_bbc_free(parse_is_end(p) ? -1 : (int) getint(p, 0, 3));
    g_rtn_type = T_INT;
}

/** MM.INFO(TRACK): the file playing, "OFF" if none. */
static void mminfo_track(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    cstring_cpy(g_string_rtn, audio_track_name(), STRINGSIZE);
    CtoM(g_string_rtn);
    g_rtn_type = T_STR;
}

/** MM.INFO(MODE): the screen mode with its colour depth after the point, 1.8 for MODE 1,8, as on the CMM2. */
static void mminfo_mode(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    const unsigned bits = mmb_features.has_cmd_page ? graphics_cmm2_get_bits() : 32;
    g_float_rtn = graphics_mode_number() + (MMFLOAT) bits / (bits < 10 ? 10 : 100);
    g_rtn_type = T_NBR;
}

/** MM.INFO(DISPLAY): the screen mode's number, 0 without modes. */
static void mminfo_display(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = graphics_mode_number();
    g_rtn_type = T_INT;
}

/** MM.INFO(LCDPANEL): "MODE1" and so on, by which programs tell a screen with modes from a panel. */
static void mminfo_lcdpanel(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    if (!mmb_features.has_cmd_mode) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    g_string_rtn = GetTempStrMemory();
    snprintf(g_string_rtn, STRINGSIZE, "MODE%d", graphics_mode_number());
    CtoM(g_string_rtn);
    g_rtn_type = T_STR;
}

/** MM.INFO(SEARCH PATH), "" without one, and MM.INFO(SYSTEM I2C), of which there is none. */
static void mminfo_text(const char *p, const char *text) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_string_rtn = GetTempStrMemory();
    strcpy(g_string_rtn, text);
    CtoM(g_string_rtn);
    g_rtn_type = T_STR;
}

/**
 * The CMM2's MM.INFO(PAGE ADDRESS n), (WRITE PAGE) and (FRAMEBUFFER) and the PicoMite's
 * MM.INFO(WRITEBUFF): where the pixels are, 0 for a page that is not there.
 */
static void mminfo_pixels(const char *p, int id) {
    if (!mmb_features.has_cmd_page) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = screen_memory_address(id);
    g_rtn_type = T_INT;
}

static void mminfo_writebuff(const char *p) {
    // A window of this computer's own has no memory that a program could know the layout of.
    if (mmb_features.graphics_type == kGraphicsTypeMmb4l) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = graphics_current ? screen_memory_address(graphics_current->id) : 0;
    g_rtn_type = T_INT;
}

/** The CMM2's MM.INFO(FRAMEH) and (FRAMEV): the size of its framebuffer, 0 without one. */
static void mminfo_frame_size(const char *p, bool vertical) {
    if (!mmb_features.has_cmd_page) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);
    if (!parse_is_end(p)) ERROR_SYNTAX;
    const MmSurface *world = &graphics_surfaces[GRAPHICS_SURFACE_WORLD];
    g_integer_rtn = !graphics_surface_exists(GRAPHICS_SURFACE_WORLD) ? 0
            : vertical ? world->height : world->width;
    g_rtn_type = T_INT;
}

/** MM.INFO(TIMEZONE): the hours from UTC in force now, daylight saving included; the host's. */
static void mminfo_timezone(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    const time_t t = NANOSECONDS_TO_SECONDS(mmtime_clock_ns());
    struct tm local;
    localtime_r(&t, &local);
    g_float_rtn = (MMFLOAT) local.tm_gmtoff / 3600.0;
    g_rtn_type = T_NBR;
}

/** MM.INFO(FAST TIME): a high-resolution clock in nanoseconds; on Windows the performance counter. */
static void mminfo_fast_time(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    g_integer_rtn = mmtime_now_ns();
    g_rtn_type = T_INT;
}

/** MM.INFO(FONTCOUNT): the number of characters in the current font. */
static void mminfo_fontcount(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    const uint32_t font_id = graphics_font >> 4;
    g_integer_rtn = (font_id < FONT_TABLE_SIZE && FontTable[font_id]) ? FontTable[font_id][3] : 0;
    g_rtn_type = T_INT;
}

void fun_mminfo(void) {
    const char *p;
    if ((p = checkstring(ep, "ARCH"))) {
        mminfo_architecture(p);
    } else if ((p = checkstring(ep, "AUTORUN"))) {
        mminfo_autorun(p);
    } else if ((p = checkstring(ep, "BCOLOUR"))) {
        mminfo_bcolour(p);
    } else if ((p = checkstring(ep, "BCOLOR"))) {
        mminfo_bcolour(p);
    } else if ((p = checkstring(ep, "CALLDEPTH"))) {
        mminfo_calldepth(p);
    } else if ((p = checkstring(ep, "CMDLINE"))) {
        mminfo_cmdline(p);
    } else if ((p = checkstring(ep, "COMPILE"))) {
        mminfo_compile(p);
    } else if ((p = checkstring(ep, "CODE SIZE"))) {
        mminfo_code_size(p);
    } else if ((p = checkstring(ep, "CPUSPEED"))) {
        mminfo_cpuspeed(p);
    } else if ((p = checkstring(ep, "CPUTIME"))) {
        mminfo_cputime(p);
    } else if ((p = checkstring(ep, "CURRENT"))) {
        mminfo_current(p);
    } else if ((p = checkstring(ep, "DEVICE"))) {
        mminfo_device(p);
    } else if ((p = checkstring(ep, "DRIVE"))) {
        mminfo_drive(p);
    } else if ((p = checkstring(ep, "DIRECTORY"))) {
        mminfo_directory(p);
    } else if ((p = checkstring(ep, "ENVVAR"))) {
        mminfo_envvar(p);
    } else if ((p = checkstring(ep, "ERRMSG"))) {
        mminfo_errmsg(p);
    } else if ((p = checkstring(ep, "ERRNO"))) {
        mminfo_errno(p);
    } else if ((p = checkstring(ep, "EXISTS"))) {
        mminfo_exists(p);
    } else if ((p = checkstring(ep, "EXITCODE"))) {
        mminfo_exitcode(p);
    } else if ((p = checkstring(ep, "FCOLOUR"))) {
        mminfo_fcolour(p);
    } else if ((p = checkstring(ep, "FCOLOR"))) {
        mminfo_fcolour(p);
    } else if ((p = checkstring(ep, "FILESIZE"))) {
        mminfo_filesize(p);
    } else if ((p = checkstring(ep, "FLASH ADDRESS"))) {
        mminfo_flash_address(p);
    } else if ((p = checkstring(ep, "FLASH"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        g_integer_rtn = cmd_flash_running_slot();
        g_rtn_type = T_INT;
    } else if ((p = checkstring(ep, "FONT ADDRESS"))) {
        mminfo_font_address(p, false);
    } else if ((p = checkstring(ep, "FONT POINTER"))) {
        mminfo_font_address(p, true);
    } else if ((p = checkstring(ep, "FONT"))) {
        mminfo_font(p);
    } else if ((p = checkstring(ep, "FONTHEIGHT"))) {
        mminfo_fontheight(p);
    } else if ((p = checkstring(ep, "FONTWIDTH"))) {
        mminfo_fontwidth(p);
    } else if ((p = checkstring(ep, "GAMEPAD"))) {
        mminfo_gamepad(p);
    } else if ((p = checkstring(ep, "GIT"))) {
        cmd_git_info(p);
    } else if ((p = checkstring(ep, "HRES"))) {
        mminfo_hres(p, true);
    } else if ((p = checkstring(ep, "HPOS"))) {
        mminfo_hpos(p);
    } else if ((p = checkstring(ep, "LINES"))) {
        mminfo_lines(p);
    } else if ((p = checkstring(ep, "LINE"))) {
        mminfo_line(p);
    } else if ((p = checkstring(ep, "OPTION"))) {
        mminfo_option(p);
    } else if ((p = checkstring(ep, "PATH"))) {
        mminfo_path(p);
    } else if ((p = checkstring(ep, "PERSISTENT"))) {
        mminfo_persistent(p);
    } else if ((p = checkstring(ep, "PROGRAM"))) {
        mminfo_program(p);
    } else if ((p = checkstring(ep, "PID"))) {
        mminfo_pid(p);
    } else if ((p = checkstring(ep, "PINNO"))) {
        mminfo_pin_no(p);
    } else if ((p = checkstring(ep, "PLATFORM"))) {
        mminfo_platform(p);
    } else if ((p = checkstring(ep, "PS2"))) {
        mminfo_ps2(p);
    } else if ((p = checkstring(ep, "SDCARD"))) {
        mminfo_sdcard(p);
    } else if ((p = checkstring(ep, "USB PID"))) {
        mminfo_usb_pid(p);
    } else if ((p = checkstring(ep, "USB VID"))) {
        mminfo_usb_vid(p);
    } else if ((p = checkstring(ep, "USB"))) {
        mminfo_usb(p);
    } else if ((p = checkstring(ep, "PSRAM SIZE"))) {
        // As on a board without the extra memory: programs ask before they use it.
        if (!parse_is_end(p)) ERROR_SYNTAX;
        g_integer_rtn = 0;
        g_rtn_type = T_INT;
    } else if ((p = checkstring(ep, "TIMEZONE"))) {
        mminfo_timezone(p);
    } else if ((p = checkstring(ep, "VERSION"))) {
        mminfo_version(p);
    } else if ((p = checkstring(ep, "VRES"))) {
        mminfo_vres(p, true);
    } else if ((p = checkstring(ep, "VPOS"))) {
        mminfo_vpos(p);
    } else if (!checkstring(ep, "BOOT COUNT") && (p = checkstring(ep, "BOOT"))) {
        mminfo_boot(p);
    } else if ((p = checkstring(ep, "RESET"))) {
        mminfo_reset(p);
    } else if ((p = checkstring(ep, "UPTIME"))) {
        mminfo_uptime(p);
    } else if ((p = checkstring(ep, "VARCNT"))) {
        mminfo_varcnt(p);
    } else if ((p = checkstring(ep, "MAX VARS"))) {
        mminfo_max_vars(p);
    } else if ((p = checkstring(ep, "HEAP"))) {
        mminfo_heap(p);
    } else if ((p = checkstring(ep, "HEAPI")) || (p = checkstring(ep, "IHEAP"))) {
        mminfo_heap(p);  // the CMM2 V8's on-chip heap: MMB4M has one heap, all of it
    } else if ((p = checkstring(ep, "HEAPS")) || (p = checkstring(ep, "SHEAP"))) {
        mminfo_heap(p);  // the CMM2 V8's SDRAM heap: the same one heap
    } else if ((p = checkstring(ep, "KEYBOARD"))) {
        mminfo_keyboard(p);
    } else if ((p = checkstring(ep, "MINHEAP"))) {
        mminfo_minheap(p);
    } else if ((p = checkstring(ep, "FREE SPACE"))) {
        mminfo_volume(p, true);
    } else if ((p = checkstring(ep, "DISK SIZE"))) {
        mminfo_volume(p, false);
    } else if ((p = checkstring(ep, "MODIFIED"))) {
        mminfo_modified(p);
    } else if ((p = checkstring(ep, "SOUND"))) {
        mminfo_sound(p);
    } else if ((p = checkstring(ep, "TRACK"))) {
        mminfo_track(p);
    } else if ((p = checkstring(ep, "TILE HEIGHT"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        targ = T_INT;
        iret = screen_colours_get_tile_height();
    } else if ((p = checkstring(ep, "MAX PAGES"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        if (!mmb_features.has_cmd_page) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);
        targ = T_INT;
        iret = graphics_page_count() > 0 ? graphics_page_count() - 1 : 0;
    } else if ((p = checkstring(ep, "MODE"))) {
        mminfo_mode(p);
    } else if ((p = checkstring(ep, "DISPLAY"))) {
        mminfo_display(p);
    } else if ((p = checkstring(ep, "LCDPANEL"))) {
        mminfo_lcdpanel(p);
    } else if ((p = checkstring(ep, "SEARCH PATH"))) {
        mminfo_text(p, mmb_options.search_path);
    } else if ((p = checkstring(ep, "SYSTEM I2C"))) {
        mminfo_text(p, "");
    } else if ((p = checkstring(ep, "PAGE ADDRESS"))) {
        const int last = graphics_page_count() > 0 ? graphics_page_count() - 1 : 0;
        mminfo_pixels("", graphics_page_surface(getint(p, 0, last)));
    } else if ((p = checkstring(ep, "WRITEBUFF"))) {
        mminfo_writebuff(p);
    } else if ((p = checkstring(ep, "WRITE PAGE"))) {
        mminfo_pixels(p, graphics_current ? graphics_current->id : GRAPHICS_NONE);
    } else if ((p = checkstring(ep, "FRAMEBUFFER"))) {
        mminfo_pixels(p, GRAPHICS_SURFACE_WORLD);
    } else if ((p = checkstring(ep, "FRAMEH"))) {
        mminfo_frame_size(p, false);
    } else if ((p = checkstring(ep, "FRAMEV"))) {
        mminfo_frame_size(p, true);
    } else if ((p = checkstring(ep, "FAST TIME"))) {
        mminfo_fast_time(p);
    } else if ((p = checkstring(ep, "FONTCOUNT"))) {
        mminfo_fontcount(p);
    } else if ((p = checkstring(ep, "BBC BUFFER"))) {
        mminfo_bbc_buffer(p);
    } else if ((p = checkstring(ep, "SAMPLE PLAYING"))) {
        mminfo_sample_playing(p);
    } else if (thread_mminfo(ep)) {
        // THREAD ..., STACK FREE
    } else if ((p = checkstring(ep, "HARDWARE"))) {
        mminfo_hardware(p);
    } else if (mminfo_web(ep)) {
        return;
    } else if (mminfo_is_hardware(ep)) {
        ERROR_NOT_SUPPORTED_ON_PLATFORM;
    } else {
        ERROR_UNKNOWN_SUBFUNCTION("MM.INFO");
    }
}
