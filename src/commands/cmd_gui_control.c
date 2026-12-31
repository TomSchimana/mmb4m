/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_gui_control.c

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
#include <string.h>

#include <SDL.h>

#include "../common/error.h"
#include "../common/fonttbl.h"
#include "../common/graphics.h"
#include "../common/gui.h"
#include "../common/interrupt.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/maths.h"
#include "cmd_mouse.h"
#include "cmd_text.h"

/** The arguments of a command one after the other. */
typedef struct {
    char **argv;
    int argc;
    int next;
} Args;

/** The next argument, NULL if it is empty or there are no more. */
static char *next_arg(Args *args) {
    char *arg = args->next < args->argc ? args->argv[args->next] : NULL;
    args->next += 2;
    return arg && *arg ? arg : NULL;
}

static char *needed_arg(Args *args) {
    char *arg = next_arg(args);
    if (!arg) ERROR_ARGUMENT_COUNT;
    return arg;
}

static void next_colour(Args *args, MMINTEGER least, MmGraphicsColour *colour) {
    char *arg = next_arg(args);
    if (arg) *colour = getint(arg, least, RGB_WHITE);
}

static void next_number(Args *args, MMFLOAT *number) {
    char *arg = next_arg(args);
    if (arg) *number = getnumber(arg);
}

/** As next_number() into the control's own number; without one it gets the default. */
static void next_default(Args *args, MMFLOAT *number, MMFLOAT *standard) {
    *number = *standard;
    next_number(args, number);
    *standard = *number;
}

/** A control's number, with or without a '#'. */
static int control_number(char *arg) {
    if (*arg == '#') arg++;
    return getint(arg, 1, GUI_MAX_CONTROLS);
}

static GuiControl *existing_control(int n) {
    GuiControl *c = gui_control(n);
    if (!c) error_throw_ex(kError, "Control #% does not exist", n);
    return c;
}

/** The format of a FORMATBOX: one with a name, or a string. */
static void parse_format(char *arg, GuiControl *c) {
    static const char *const formats[][2] = {
        { "DATE1", "3dDd(/)1mMm(/)9y9y" },
        { "DATE2", "1mMm(/)3dDd(/)9y9y" },
        { "DATE3", "9y9y9y9y(/)1mMm(/)3dDd" },
        { "TIME1", "2hHh(:)5m9m" },
        { "TIME2", "2hHh(:)5m9m(:)5s9s" },
        { "TIME3", "1hMh(:)5m9m( )A" },
        { "TIME4", "1hMh(:)5m9m(:)5s9s( )A" },
        { "DATETIME1", "3dDd(/)1mMm(/)9y9y( )1hMh(:)5m9m( )A" },
        { "DATETIME2", "3dDd(/)1mMm(/)9y9y( )2hHh(:)5m9m" },
        { "DATETIME3", "1mMm(/)3dDd(/)9y9y( )1hMh(:)5m9m( )A" },
        { "DATETIME4", "1mMm(/)3dDd(/)9y9y( )2hHh(:)5m9m" },
        { "LAT1", "8d9d(` )5m9m(' )5s9s(\" )N" },
        { "LAT2", "8d9d(` )5m9m(' )5s9s(.)9s(\" )N" },
        { "LONG1", "1dLd9d(` )5m9m(' )5s9s(\" )E" },
        { "LONG2", "1dLd9d(` )5m9m(' )5s9s(.)9s(\" )E" },
        { "ANGLE1", "9d9d9d(` )5m9m(')" },
    };
    for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); ++i) {
        const char *p = checkstring(arg, formats[i][0]);
        if (p && !*p) {
            strcpy(c->format, formats[i][1]);
            return;
        }
    }
    const char *format = getCstring(arg);
    if (!*format) error_throw_ex(kError, "Invalid format");
    strcpy(c->format, format);
}

/** The string array of a LISTBOX, which is read whenever the control is drawn or touched. */
static void parse_items(const char *arg, GuiList *list) {
    void *items = findvar(arg, V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
    const struct s_vartbl *var = &vartbl[VarIndex];
    if (!(var->type & T_STR) || !var->dims[0]) error_throw_ex(kError, "Expected a string array");
    if (var->dims[1]) error_throw_ex(kError, "Expected a one dimensional array");
    if (items != var->val.s) error_throw_ex(kError, "Expected a string array");
    const struct s_vartbl *global = array_global(items);
    if (!global) error_throw_ex(kError, "Must be a global variable");
    list->items = items;
    snprintf(list->name, sizeof(list->name), "%.*s", MAXVARLEN, global->name);
    list->stride = var->size + 1;
    list->count = DimUpper(var->dims[0]) - mmb_options.base + 1;
}

static void parse_alignment(char *arg, GuiControl *c) {
    if (!arg || GetJustification(arg, &c->halign, &c->valign, &c->orientation)) return;
    if (!GetJustification(getCstring(arg), &c->halign, &c->valign, &c->orientation)) {
        error_throw_ex(kSyntax, "Justification");
    }
}

/** x, y and how large: from it what can be touched. */
static void parse_place(Args *args, const MmSurface *screen, GuiControl *c) {
    c->x1 = getint(needed_arg(args), 0, screen->width);
    c->y1 = getint(needed_arg(args), 0, screen->height);
    if (c->type == kGuiCaption) {
        parse_alignment(next_arg(args), c);
        return;
    }

    char *arg = next_arg(args);
    if (arg) gui_defaults.width = getint(arg, GUI_SIDE_WIDTH, screen->width);
    const int width = gui_defaults.width;
    const int text = font_width(c->font) * (strlen(c->text) + 1);
    switch (c->type) {
        case kGuiGauge:
            c->x2 = width;  // the radius
            return;
        case kGuiCheckbox:
            c->size = width;
            c->x2 = c->x1 + width + text;
            c->y2 = c->y1 + width;
            return;
        case kGuiLed:
        case kGuiRadio:
            c->size = width;
            c->x2 = c->x1 + width + text;
            c->y2 = c->y1 + width;
            c->x1 -= width;
            c->y1 -= width;
            return;
        default:
            break;
    }
    if ((arg = next_arg(args))) gui_defaults.height = getint(arg, GUI_SIDE_WIDTH, screen->height);
    c->x2 = width;
    c->y2 = gui_defaults.height;
    if (c->type != kGuiBargauge) {
        c->x2 += c->x1;
        c->y2 += c->y1;
    }
}

static void parse_gauge(Args *args, GuiControl *c) {
    next_default(args, &c->min, &gui_defaults.min);
    next_default(args, &c->max, &gui_defaults.max);
    if (c->bcolour < 0) c->bcolour = graphics_bcolour;
    GuiGauge *g = &c->gauge;
    if (c->type == kGuiGauge) {
        next_default(args, &c->inc, &gui_defaults.inc);  // the decimals shown
        if (args->next < args->argc) {
            char *arg = next_arg(args);
            snprintf(gui_defaults.units, GUI_UNITS_SIZE, "%s", arg ? getCstring(arg) : "");
        }
        strcpy(g->units, gui_defaults.units);
    }
    g->colours[0] = -1;
    for (int i = 1; i < 4; ++i) g->colours[i] = graphics_fcolour;
    for (int i = 0; i < 3; ++i) g->thresholds[i] = c->max;
    for (int i = 0; i < 4; ++i) {
        next_colour(args, 0, &g->colours[i]);
        if (i < 3) next_number(args, &g->thresholds[i]);
    }
}

/** GUI type #ref, ... */
static void gui_create(GuiType type, const char *p) {
    MmSurface *screen = graphics_current;
    if (!screen) error_throw(kGraphicsInvalidWriteSurface);
    gui_start();
    getargs(&p, 40, DELIM_COMMA);
    if ((argc & 1) != 1) ERROR_ARGUMENT_COUNT;
    Args args = { argv, argc, 0 };
    const int n = control_number(needed_arg(&args));
    if (gui_control(n)) error_throw_ex(kError, "GUI reference number #% is in use", n);

    GuiControl *c = GetTempMemory(sizeof(GuiControl));
    const bool is_caption = type == kGuiCaption;
    c->type = type;
    c->surface = screen->id;
    c->page = gui_defaults.page;
    c->font = graphics_font;
    c->fcolour = is_caption ? graphics_fcolour : gui_defaults.fcolour;
    c->bcolour = is_caption ? graphics_bcolour : gui_defaults.bcolour;
    c->ccolour = graphics_fcolour;

    switch (type) {
        case kGuiCaption:
        case kGuiButton:
        case kGuiLed:
        case kGuiSwitch:
        case kGuiFrame:
        case kGuiRadio:
        case kGuiCheckbox:
            strcpy(c->text, getCstring(needed_arg(&args)));
            break;
        case kGuiNumberbox:
            strcpy(c->text, "0");
            break;
        case kGuiFormatbox:
            parse_format(needed_arg(&args), c);
            break;
        case kGuiListbox:
            parse_items(needed_arg(&args), &c->list);
            break;
        default:
            break;
    }
    parse_place(&args, screen, c);

    if (type != kGuiArea) {
        next_colour(&args, RGB_BLACK, &c->fcolour);
        gui_defaults.fcolour = c->fcolour;
    }
    switch (type) {
        case kGuiArea:
        case kGuiCheckbox:
        case kGuiFrame:
        case kGuiLed:
        case kGuiRadio:
            break;
        case kGuiCaption:
        case kGuiGauge:
        case kGuiBargauge:
            next_colour(&args, -1, &c->bcolour);
            gui_defaults.bcolour = c->bcolour;
            break;
        default:
            next_colour(&args, RGB_BLACK, &c->bcolour);
            gui_defaults.bcolour = c->bcolour;
            break;
    }

    if (type == kGuiSpinbox) {
        next_default(&args, &c->inc, &gui_defaults.inc);
        next_default(&args, &c->min, &gui_defaults.min);
        next_default(&args, &c->max, &gui_defaults.max);
        c->value = c->min > 0 ? c->min : c->max < 0 ? c->max : 0;
    } else if (type == kGuiListbox) {
        char *arg = next_arg(&args);
        if (arg) c->list.max_rows = getint(arg, 1, 100);
        c->list.pending = -1;
    } else if (type == kGuiSlider) {
        c->max = 100;
        next_number(&args, &c->min);
        next_number(&args, &c->max);
        next_number(&args, &c->inc);
        c->value = c->min;
    } else if (type == kGuiGauge || type == kGuiBargauge) {
        parse_gauge(&args, c);
        c->value = c->min;
    }
    if (args.next < argc) ERROR_ARGUMENT_COUNT;
    gui_start();  // again: MODE in an argument has ended the GUI
    if (gui_control(n)) error_throw_ex(kError, "GUI reference number #% is in use", n);
    ON_FAILURE_ERROR(gui_add(n, c));
    if (is_caption) gui_cursor_behind(n);
}

typedef enum {
    kGuiDelete,
    kGuiDisable,
    kGuiEnable,
    kGuiHide,
    kGuiShow,
    kGuiRestore,
    kGuiRedraw,
} GuiAction;

static void gui_act(GuiAction action, int n) {
    switch (action) {
        case kGuiDelete:  gui_delete(n); break;
        case kGuiDisable: gui_set_state(n, GUI_DISABLED); break;
        case kGuiEnable:  gui_clear_state(n, GUI_DISABLED); break;
        case kGuiHide:    gui_set_state(n, GUI_HIDDEN); break;
        case kGuiShow:    gui_clear_state(n, GUI_HIDDEN); break;
        case kGuiRestore: gui_clear_state(n, GUI_DISABLED | GUI_HIDDEN); break;
        case kGuiRedraw:  gui_redraw(n); break;
    }
}

/** GUI action ALL | #ref [, #ref] ...; ALL are those of the pages shown, but for DELETE. */
static void gui_action(GuiAction action, const char *p) {
    getargs(&p, MAX_ARG_COUNT, DELIM_COMMA);
    if (!(argc & 1)) ERROR_ARGUMENT_COUNT;
    gui_start();
    if (checkstring(argv[0], "ALL")) {
        if (action == kGuiRedraw && graphics_current) {
            ON_FAILURE_ERROR(graphics_cls(graphics_current, graphics_bcolour));
        }
        for (int n = 1; n <= GUI_MAX_CONTROLS; ++n) {
            if (action == kGuiDelete || gui_is_on_page(n)) gui_act(action, n);
        }
        return;
    }
    for (int i = 0; i < argc; i += 2) {
        const int n = control_number(argv[i]);
        if (action != kGuiRedraw) (void) existing_control(n);
        gui_act(action, n);
    }
}

/** GUI FCOLOUR | BCOLOUR colour, #ref [, #ref] ... */
static void gui_recolour(bool foreground, const char *p) {
    getargs(&p, MAX_ARG_COUNT, DELIM_COMMA);
    if (!(argc & 1) || argc < 3) ERROR_ARGUMENT_COUNT;
    gui_start();
    const MmGraphicsColour colour = graphics_get_colour(argv[0], RGB_BLACK);
    for (int i = 2; i < argc; i += 2) {
        const int n = control_number(argv[i]);
        GuiControl *c = existing_control(n);
        if (foreground) c->fcolour = colour; else c->bcolour = colour;
        gui_update(n);
    }
}

/** GUI INTERRUPT down [, up] | 0 */
static void gui_interrupt(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_ARGUMENT_COUNT;
    gui_start();
    const bool off = argc == 1 && strcmp(argv[0], "0") == 0;
    interrupt_enable(kInterruptGuiDown, off ? NULL : GetIntAddress(argv[0]));
    interrupt_enable(kInterruptGuiUp, argc == 3 ? GetIntAddress(argv[2]) : NULL);
}

/** GUI PAGE n [, n] ... */
static void gui_page(const char *p) {
    getargs(&p, MAX_ARG_COUNT, DELIM_COMMA);
    if (!(argc & 1)) ERROR_ARGUMENT_COUNT;
    gui_start();
    uint32_t pages = 0;
    for (int i = 0; i < argc; i += 2) {
        if (*argv[i] == '#') argv[i]++;
        pages |= 1u << (getint(argv[i], 1, GUI_MAX_PAGES) - 1);
    }
    gui_show_pages(pages);
}

bool cmd_gui_control(const char *cmd) {
    static const struct {
        const char *name;
        GuiType type;
    } types[] = {
        { "AREA", kGuiArea },
        { "BARGAUGE", kGuiBargauge },
        { "BUTTON", kGuiButton },
        { "CAPTION", kGuiCaption },
        { "CHECKBOX", kGuiCheckbox },
        { "DISPLAYBOX", kGuiDisplaybox },
        { "FORMATBOX", kGuiFormatbox },
        { "FRAME", kGuiFrame },
        { "GAUGE", kGuiGauge },
        { "LED", kGuiLed },
        { "LISTBOX", kGuiListbox },
        { "NUMBERBOX", kGuiNumberbox },
        { "RADIO", kGuiRadio },
        { "SLIDER", kGuiSlider },
        { "SPINBOX", kGuiSpinbox },
        { "SWITCH", kGuiSwitch },
        { "TEXTBOX", kGuiTextbox },
    };
    static const struct {
        const char *name;
        GuiAction action;
    } actions[] = {
        { "DELETE", kGuiDelete },   { "DISABLE", kGuiDisable }, { "ENABLE", kGuiEnable },
        { "HIDE", kGuiHide },       { "REDRAW", kGuiRedraw },   { "RESTORE", kGuiRestore },
        { "SHOW", kGuiShow },
    };
    const char *p;
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); ++i) {
        if (!(p = checkstring(cmd, types[i].name))) continue;
        const GuiType type = types[i].type;
        const bool opens = type == kGuiNumberbox || type == kGuiTextbox || type == kGuiFormatbox
                || type == kGuiListbox;
        if (opens && checkstring(p, "CANCEL")) {
            // As there: what is open is closed, but for a list by its own name only.
            const GuiControl *c = gui_control(gui_open_ref);
            if (c && (type == kGuiListbox) == (c->type == kGuiListbox)) gui_cancel();
        } else {
            gui_create(type, p);
        }
        return true;
    }
    for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i) {
        if (!(p = checkstring(cmd, actions[i].name))) continue;
        gui_action(actions[i].action, p);
        return true;
    }
    if ((p = checkstring(cmd, "FCOLOUR"))) {
        gui_recolour(true, p);
    } else if ((p = checkstring(cmd, "BCOLOUR"))) {
        gui_recolour(false, p);
    } else if ((p = checkstring(cmd, "INTERRUPT"))) {
        gui_interrupt(p);
    } else if ((p = checkstring(cmd, "PAGE"))) {
        gui_page(p);
    } else if ((p = checkstring(cmd, "SETUP"))) {
        gui_start();
        gui_defaults.page = getint(p, 1, GUI_MAX_PAGES) - 1;
    } else {
        return false;
    }
    return true;
}

/** Control n after an expression, in which a function of the program can have deleted it. */
static GuiControl *still_there(int n, GuiType type) {
    GuiControl *c = existing_control(n);
    if (c->type != type) error_throw_ex(kError, "Control #% does not exist", n);
    return c;
}

/** CTRLVAL(#ref) = value */
void cmd_ctrlval(void) {
    getargs(&cmdline, 1, DELIM_COMMA);
    if (argc != 1) ERROR_ARGUMENT_COUNT;
    const int n = control_number(argv[0]);
    GuiControl *c = existing_control(n);
    cmdline = GetAssignedValue(cmdline);
    skipspace(cmdline);
    gui_start();

    const GuiType type = c->type;
    MMFLOAT value = c->value;
    switch (type) {
        case kGuiButton:
        case kGuiSwitch:
        case kGuiCheckbox:
        case kGuiRadio:
            value = getnumber(cmdline) != 0;
            c = still_there(n, type);
            if (value == c->value) return;
            break;
        case kGuiLed:
            // Above 1 it is on for so many milliseconds.
            value = getnumber(cmdline);
            c = still_there(n, type);
            c->flashing = value > 1;
            if (c->flashing) {
                c->off_ms = SDL_GetTicks() + (uint32_t) (value < 1e9 ? value : 1e9);
                value = 1;
            }
            if (value == c->value) return;
            break;
        case kGuiSpinbox:
        case kGuiGauge:
        case kGuiBargauge:
        case kGuiSlider:
            value = getnumber(cmdline);
            c = still_there(n, type);
            if (value < c->min) value = c->min;
            if (value > c->max) value = c->max;
            if (value == c->value) return;
            break;
        case kGuiListbox:
            value = getinteger(cmdline);
            c = still_there(n, type);
            gui_find_items(&c->list);
            if (value > c->list.count - 1) value = c->list.count - 1;
            if (value < 0) value = 0;
            if (value == c->value) return;
            break;
        case kGuiNumberbox: {
            MMFLOAT f;
            MMINTEGER i;
            char *s;
            int value_type = T_NOTYPE;
            evaluate(cmdline, &f, &i, &s, &value_type, false);
            c = still_there(n, type);
            char *text = n == gui_open_ref ? gui_open_text : c->text;
            if (value_type & T_STR) {
                // "##..." is shown dim until there is a number.
                if ((uint8_t) *s < 2 || strncmp(s + 1, "##", 2) != 0) {
                    error_throw_ex(kError, "Expected a number");
                }
                value = 0;
                Mstrcpy(text, s);  // not in place, 's' can be a variable's own string
                MtoC(text);
            } else {
                value = value_type & T_INT ? (MMFLOAT) i : f;
                memset(text, 0, STRINGSIZE);
                FloatToStr(text, value, 0, STR_AUTO_PRECISION, ' ');
            }
            break;
        }
        case kGuiFrame:
        case kGuiCaption: {
            // The old text goes first, it may be the longer one.
            const char *text = getCstring(cmdline);
            c = still_there(n, type);
            strcpy(c->format, text);
            // fixed in CMM2 8.00.00RC7 76a3e1c: the line splits stay, so every line goes
            int lines = 1;
            for (char *t = c->text; *t; ++t) {
                if (*t != '~' || ++lines > GUI_CAPTION_LINES) *t = ' ';
            }
            gui_update(n);
            strcpy(c->text, c->format);
            break;
        }
        case kGuiDisplaybox:
        case kGuiTextbox:
        case kGuiFormatbox: {
            const char *text = getCstring(cmdline);
            c = still_there(n, type);
            strcpy(n == gui_open_ref ? gui_open_text : c->text, text);
            break;
        }
        case kGuiArea:
        case kGuiNone:
            break;
    }
    c->value = value;
    // Under a keypad it is drawn when that has gone.
    if (n != gui_open_ref && !(c->state & GUI_COVERED)) gui_update(n);
}
