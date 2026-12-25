/*-*****************************************************************************

MMBasic for Linux (MMB4L)

screen_keyboard.c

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

#include <stddef.h>
#include <string.h>

#include "fonttbl.h"
#include "gui.h"
#include "keybuf.h"
#include "keycodes.h"
#include "mmb4l.h"
#include "mouse.h"
#include "screen_keyboard.h"

// The keys, their places and what they do are the PicoMite's (graphics/GUI.c, the CMM2 V8's Src/OSK.c).

#define COLUMNS  12
#define ROWS     4
#define KEYS     (COLUMNS * ROWS)
#define RADIUS   10

// Values of keys that type nothing.
#define NOTHING    0  // a part of the space bar
#define KEY_SHIFT  0x100
#define KEY_CTRL   0x101
#define KEY_SYM    0x102
#define KEY_FN     0x103

typedef struct {
    const char *caption;
    int value;
} Key;

#define ROW_BOTTOM \
    { "Sym", KEY_SYM }, { "Fn", KEY_FN }, { "Ctl", KEY_CTRL }, { "Esc", ESC }, { "Tab", TAB }, \
    { "Space", ' ' }, { "", NOTHING }, { "", NOTHING }, \
    { "<-", LEFT }, { "v", DOWN }, { "^", UP }, { "->", RIGHT }
#define SHIFT      { "Sh", KEY_SHIFT }
#define DELETE     { "Del", DEL }
#define ENTER_KEY  { "Ent", '\r' }
#define BACKSPACE  { "Bsp", BKSP }

// Each from the bottom left to the right and up.
static const Key LETTERS[2][KEYS] = {
    {
        ROW_BOTTOM,
        SHIFT, { "z", 'z' }, { "x", 'x' }, { "c", 'c' }, { "v", 'v' }, { "b", 'b' }, { "n", 'n' },
        { "m", 'm' }, { ",", ',' }, { ".", '.' }, { "/", '/' }, DELETE,
        { "a", 'a' }, { "s", 's' }, { "d", 'd' }, { "f", 'f' }, { "g", 'g' }, { "h", 'h' },
        { "j", 'j' }, { "k", 'k' }, { "l", 'l' }, { ";", ';' }, { "'", '\'' }, ENTER_KEY,
        { "q", 'q' }, { "w", 'w' }, { "e", 'e' }, { "r", 'r' }, { "t", 't' }, { "y", 'y' },
        { "u", 'u' }, { "i", 'i' }, { "o", 'o' }, { "p", 'p' }, { "\"", '"' }, BACKSPACE,
    }, {
        ROW_BOTTOM,
        SHIFT, { "Z", 'Z' }, { "X", 'X' }, { "C", 'C' }, { "V", 'V' }, { "B", 'B' }, { "N", 'N' },
        { "M", 'M' }, { "<", '<' }, { ">", '>' }, { "?", '?' }, DELETE,
        { "A", 'A' }, { "S", 'S' }, { "D", 'D' }, { "F", 'F' }, { "G", 'G' }, { "H", 'H' },
        { "J", 'J' }, { "K", 'K' }, { "L", 'L' }, { ":", ':' }, { "'", '\'' }, ENTER_KEY,
        { "Q", 'Q' }, { "W", 'W' }, { "E", 'E' }, { "R", 'R' }, { "T", 'T' }, { "Y", 'Y' },
        { "U", 'U' }, { "I", 'I' }, { "O", 'O' }, { "P", 'P' }, { "\"", '"' }, BACKSPACE,
    },
};

static const Key SYMBOLS[2][KEYS] = {
    {
        ROW_BOTTOM,
        SHIFT, { "!", '!' }, { "@", '@' }, { "#", '#' }, { "$", '$' }, { "%", '%' }, { "^", '^' },
        { "&", '&' }, { "*", '*' }, { "(", '(' }, { ")", ')' }, DELETE,
        { "`", '`' }, { "=", '=' }, { "[", '[' }, { "]", ']' }, { "\\", '\\' }, { "\"", '"' },
        { "'", '\'' }, { ",", ',' }, { ".", '.' }, { "/", '/' }, { "+", '+' }, ENTER_KEY,
        { "1", '1' }, { "2", '2' }, { "3", '3' }, { "4", '4' }, { "5", '5' }, { "6", '6' },
        { "7", '7' }, { "8", '8' }, { "9", '9' }, { "0", '0' }, { "-", '-' }, BACKSPACE,
    }, {
        ROW_BOTTOM,
        SHIFT, { "!", '!' }, { "@", '@' }, { "#", '#' }, { "$", '$' }, { "%", '%' }, { "^", '^' },
        { "&", '&' }, { "*", '*' }, { "(", '(' }, { ")", ')' }, DELETE,
        { "~", '~' }, { "+", '+' }, { "{", '{' }, { "}", '}' }, { "|", '|' }, { ":", ':' },
        { "\"", '"' }, { "<", '<' }, { ">", '>' }, { "?", '?' }, { "=", '=' }, ENTER_KEY,
        { "!", '!' }, { "@", '@' }, { "#", '#' }, { "$", '$' }, { "%", '%' }, { "^", '^' },
        { "&", '&' }, { "*", '*' }, { "(", '(' }, { ")", ')' }, { "_", '_' }, BACKSPACE,
    },
};

static const Key FUNCTIONS[KEYS] = {
    ROW_BOTTOM,
    SHIFT, { "<", '<' }, { ">", '>' }, { "|", '|' }, { ":", ':' }, { ";", ';' }, { "'", '\'' },
    { ",", ',' }, { ".", '.' }, { "/", '/' }, { "+", '+' }, DELETE,
    { "F12", F12 }, { "Hm", HOME }, { "End", END }, { "PU", PUP }, { "PD", PDOWN }, { "Ins", INSERT },
    DELETE, { "\"", '"' }, { "`", '`' }, { "~", '~' }, { "\\", '\\' }, ENTER_KEY,
    { "F1", F1 }, { "F2", F2 }, { "F3", F3 }, { "F4", F4 }, { "F5", F5 }, { "F6", F6 },
    { "F7", F7 }, { "F8", F8 }, { "F9", F9 }, { "F10", F10 }, { "F11", F11 }, BACKSPACE,
};

static struct {
    enum { kOff, kPrompt, kProgram } state;
    enum { kByOption, kByCommand, kNever } at_prompt;  // KEYBOARD ON and OFF typed at the prompt
    MmSurfaceId surface;
    int width, height;  // of the surface, which may be resized
    int top;      // the first row of pixels that is its own
    bool shift;
    bool ctrl;
    bool symbols;
    bool functions;
    int pressed;  // the key shown so, -1 for none
    int second;   // that of the second finger
    bool second_down;
} self = { .surface = GRAPHICS_NONE, .pressed = -1, .second = -1 };

static MmSurface *keyboard_surface(void) {
    if (self.state == kOff || !graphics_surface_exists(self.surface)) return NULL;
    MmSurface *s = &graphics_surfaces[self.surface];
    return s->width == self.width && s->height == self.height ? s : NULL;
}

static const Key *keyboard_keys(void) {
    return self.functions ? FUNCTIONS : self.symbols ? SYMBOLS[self.shift] : LETTERS[self.shift];
}

static bool is_modifier(int value) {
    return value >= KEY_SHIFT;
}

static bool *modifier(int value) {
    return value == KEY_SHIFT ? &self.shift : value == KEY_CTRL ? &self.ctrl
            : value == KEY_SYM ? &self.symbols : &self.functions;
}

static void release_modifiers(void) {
    self.shift = self.ctrl = self.symbols = self.functions = false;
    self.pressed = self.second = -1;
    self.second_down = false;
}

typedef struct {
    int x1, y1, x2, y2;
} KeyBox;

static KeyBox key_box(const MmSurface *s, int key) {
    const int gap = s->width >= 480 ? 3 : 2;
    const int width = (s->width - gap * (COLUMNS + 1)) / COLUMNS;
    const int height = (s->height - self.top - gap * (ROWS + 1)) / ROWS;
    KeyBox box;
    box.x1 = s->width - gap - (COLUMNS - key % COLUMNS) * (width + gap);
    box.y1 = s->height - gap - (key / COLUMNS + 1) * (height + gap);
    box.x2 = box.x1 + width;
    box.y2 = box.y1 + height;
    return box;
}

static void draw_key(MmSurface *s, int key) {
    const Key *keys = keyboard_keys();
    const int value = keys[key].value;
    if (value == NOTHING) return;
    KeyBox box = key_box(s, key);
    for (int k = key + 1; k % COLUMNS && keys[k].value == NOTHING; ++k) box.x2 = key_box(s, k).x2;
    MmGraphicsColour ink = RGB_WHITE, paper = RGB_BLACK;
    if (key == self.pressed || key == self.second) {
        ink = RGB_BLACK;
        paper = RGB_WHITE;
    } else if (is_modifier(value) && *modifier(value)) {
        ink = RGB_BLACK;
        paper = RGB_GREEN;
    }
    const bool y_up = graphics_y_up;
    graphics_y_up = false;
    (void) graphics_draw_rbox(s, box.x1, box.y1, box.x2, box.y2, RADIUS, ink, paper);
    (void) graphics_draw_string(s, box.x1 + (box.x2 - box.x1) / 2, box.y1 + (box.y2 - box.y1) / 2,
                                graphics_font, kAlignCenter, kAlignMiddle, kOrientNormal, ink, paper,
                                keys[key].caption);
    graphics_y_up = y_up;
}

static void erase(MmSurface *s, int from) {
    const bool y_up = graphics_y_up;
    graphics_y_up = false;
    (void) graphics_draw_box(s, 0, from, s->width - 1, s->height - 1, 0, RGB_BLACK, RGB_BLACK);
    graphics_y_up = y_up;
}

static void draw_all(MmSurface *s) {
    erase(s, screen_keyboard_text_height(s));  // with what is left below the last row of text
    for (int key = 0; key < KEYS; ++key) draw_key(s, key);
}

/** Shows it on what is drawn to, which scrolls up to make room. */
static void show(int state) {
    MmSurface *s = graphics_current;
    self.state = state;
    self.surface = s->id;
    self.width = s->width;
    self.height = s->height;
    self.top = s->height - s->height * mmb_options.screen_keyboard / 100;
    release_modifiers();
    const int row = font_height(graphics_font);
    const int up = min(s->height, (s->height - self.top + row - 1) / row * row);
    (void) graphics_scroll(s, 0, up, graphics_bcolour);
    s->cursor_y = max(0, s->cursor_y - up);
    draw_all(s);
}

static void hide(void) {
    MmSurface *s = keyboard_surface();
    if (s) erase(s, self.top);
    screen_keyboard_forget();
}

/** The CMM2's MODE n,1 has none. */
static bool is_one_bit_mode(void) {
    return mmb_features.has_cmd_page && graphics_cmm2_get_bits() == 1;
}

MmResult screen_keyboard_on(void) {
    if (is_one_bit_mode()) return mmresult_ex(kError, "Invalid for this screen mode");
    if (!mmb_options.screen_keyboard) return mmresult_ex(kError, "Set OPTION SCREEN KEYBOARD first");
    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    if (!CurrentLinePtr) self.at_prompt = kByCommand;
    if (!keyboard_surface()) show(CurrentLinePtr ? kProgram : kPrompt);
    return kOk;
}

void screen_keyboard_off(void) {
    if (!CurrentLinePtr) self.at_prompt = kNever;
    hide();
}

bool screen_keyboard_is_programs(void) {
    return self.state == kProgram && keyboard_surface();
}

void screen_keyboard_run_start(void) {
    hide();
}

void screen_keyboard_prompt(void) {
    const bool on_screen = (mmb_options.console & kScreen) || self.at_prompt == kByCommand;
    const int percent = mmb_options.screen_keyboard;
    if (!graphics_current || !percent || !on_screen || is_one_bit_mode() || self.at_prompt == kNever) {
        hide();
        return;
    }
    MmSurface *s = keyboard_surface();
    if (s == graphics_current && self.top == s->height - s->height * percent / 100) {
        self.state = kPrompt;
        return;
    }
    hide();
    show(kPrompt);
}

void screen_keyboard_cleared(const MmSurface *surface) {
    MmSurface *s = keyboard_surface();
    if (!s || s != surface) return;
    if (self.state == kProgram) {
        screen_keyboard_forget();
    } else {
        draw_all(s);
    }
}

void screen_keyboard_forget(void) {
    self.state = kOff;
    self.surface = GRAPHICS_NONE;
    release_modifiers();
}

void screen_keyboard_destroyed(const MmSurface *surface) {
    if (surface->id == self.surface) screen_keyboard_forget();
}

int screen_keyboard_text_height(const MmSurface *surface) {
    if (keyboard_surface() != surface) return surface->height;
    const int row = font_height(graphics_font);
    return max(row, self.top / row * row);
}

static void type(int value) {
    if (self.ctrl && value >= 'a' && value <= 'z') value -= 'a' - 1;
    if (self.ctrl && value >= 'A' && value <= 'Z') value -= 'A' - 1;
    if (value == DEL) {
        // What keybuf_get() makes of the key of that name.
        for (const char *p = "\x1b[3~"; *p; ++p) keybuf_put(*p);
    } else {
        keybuf_put((char) value);
    }
}

/** The key at a point, -1 for none. */
static int find_key(const MmSurface *s, int x, int y) {
    const Key *keys = keyboard_keys();
    for (int key = 0; key < KEYS; ++key) {
        const KeyBox box = key_box(s, key);
        if (x < box.x1 || x > box.x2 || y < box.y1 || y > box.y2) continue;
        while (keys[key].value == NOTHING) key--;
        return key;
    }
    return -1;
}

/** The pages of symbols and of function keys go for each other. */
static void switch_modifier(int value, bool on) {
    *modifier(value) = on;
    if (on && value == KEY_SYM) self.functions = false;
    if (on && value == KEY_FN) self.symbols = false;
}

bool screen_keyboard_touch(bool down, int x, int y) {
    MmSurface *s = keyboard_surface();
    if (!s) return false;
    if (down) {
        if (y < self.top || !gui_is_mouse_on(s)) return false;
        self.pressed = find_key(s, x, y);
        if (self.pressed < 0) return true;
        const int value = keyboard_keys()[self.pressed].value;
        if (is_modifier(value) && mmb_options.screen_keyboard_hold) {
            switch_modifier(value, true);
            draw_all(s);
        } else {
            draw_key(s, self.pressed);
        }
        return true;
    }

    if (self.pressed < 0) return false;
    const int key = self.pressed;
    const int value = keyboard_keys()[key].value;
    self.pressed = -1;
    if (is_modifier(value)) {
        switch_modifier(value, !mmb_options.screen_keyboard_hold && !*modifier(value));
        draw_all(s);
        return true;
    }
    type(value);
    const bool latched = self.shift || self.ctrl;
    if (!mmb_options.screen_keyboard_hold) self.shift = self.ctrl = false;
    if (latched) {
        draw_all(s);
    } else {
        draw_key(s, key);
    }
    return true;
}

void screen_keyboard_poll(void) {
    MmSurface *s = keyboard_surface();
    if (!s || !mmb_options.screen_keyboard_hold) return;
    const MouseFinger *finger = &mouse_fingers[1];
    if (finger->down == self.second_down) return;
    self.second_down = finger->down;
    if (finger->down) {
        const int key = finger->y >= self.top && gui_is_mouse_on(s) ? find_key(s, finger->x, finger->y) : -1;
        if (key < 0 || is_modifier(keyboard_keys()[key].value)) return;
        self.second = key;
        type(keyboard_keys()[key].value);
        draw_key(s, key);
    } else if (self.second >= 0) {
        const int key = self.second;
        self.second = -1;
        draw_key(s, key);
    }
}
