/*-*****************************************************************************

MMBasic for Linux (MMB4L)

termgfx.c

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
#include <stdlib.h>
#include <string.h>

#include "error.h"
#include "features.h"
#include "fonttbl.h"
#include "graphics.h"
#include "logger.h"
#include "mmtime.h"
#include "screen_keyboard.h"
#include "termgfx.h"

extern Features mmb_features;

#define ASSERT_GFX() \
    assert(graphics_current != NULL); \
    assert(mmb_options.console & kScreen)

#define CURSOR_PERIOD  SECONDS_TO_NANOSECONDS(1) / 2

typedef struct {
    bool cursor_visible;
    bool inverse;
    int print_mode;
    bool show_cursor;
    bool underline;
} TermGfxState;

TermGfxState self = {
    .cursor_visible = false,
    .inverse = false,
    .show_cursor = false,
    .underline = false
};

/** The terminal counts its rows from the top, whatever OPTION Y_AXIS says. */
static MmResult termgfx_erase(int x1, int y1, int x2, int y2) {
    const bool y_up = graphics_y_up;
    graphics_y_up = false;
    const MmResult result =
            graphics_draw_box(graphics_current, x1, y1, x2, y2, 0, 0, graphics_bcolour);
    graphics_y_up = y_up;
    return result;
}

MmResult termgfx_bell() {
    ASSERT_GFX();
    return kOk; // Currently a no-op.
}

MmResult termgfx_clear_to_end_of_line() {
    ASSERT_GFX();

    const int x1 = graphics_current->cursor_x;
    const int y1 = graphics_current->cursor_y;
    const int x2 = graphics_current->width - 1;
    const int y2 = y1 + font_height(graphics_font) - 1;
    return termgfx_erase(x1, y1, x2, y2);
}

MmResult termgfx_clear_to_end_of_screen() {
    ON_FAILURE_RETURN(termgfx_clear_to_end_of_line());

    const int x1 = 0;
    const int y1 = graphics_current->cursor_y + font_height(graphics_font);
    const int x2 = graphics_current->width - 1;
    const int y2 = screen_keyboard_text_height(graphics_current) - 1;
    return termgfx_erase(x1, y1, x2, y2);
}

MmResult termgfx_cls() {
    ASSERT_GFX();
    ON_FAILURE_RETURN(graphics_cls(graphics_current, graphics_bcolour));
    screen_keyboard_cleared(graphics_current);
    return kOk;
}

MmResult termgfx_colour(MmGraphicsColour fg, MmGraphicsColour bg) {
    ASSERT_GFX();
    graphics_fcolour = (fg == RGB_ANSI_DEFAULT) ? RGB_ANSI_WHITE : fg;
    graphics_bcolour = (bg == RGB_ANSI_DEFAULT) ? RGB_ANSI_BLACK : bg;
    return kOk;
}

MmResult termgfx_colour_bg(MmGraphicsColour argb) {
    ASSERT_GFX();
    graphics_bcolour = (argb == RGB_ANSI_DEFAULT) ? RGB_ANSI_BLACK : argb;
    return kOk;
}

MmResult termgfx_colour_fg(MmGraphicsColour argb) {
    ASSERT_GFX();
    graphics_fcolour = (argb == RGB_ANSI_DEFAULT) ? RGB_ANSI_WHITE : argb;
    return kOk;
}

MmResult termgfx_cursor_left(int count, bool wrap) {
    ASSERT_GFX();
    MmSurface *s = graphics_current;
    const int fh = (int)font_height(graphics_font);
    const int fw = (int)font_width(graphics_font);
    for (; count > 0; count--) {
        s->cursor_x -= fw;
        if (s->cursor_x < 0) {
            if (wrap) {
                const int width = s->width / fw;
                s->cursor_x = (width - 1) * fw;
                s->cursor_y -= fh ;
                if (s->cursor_y < 0) s->cursor_y = 0;
            } else {
                s->cursor_x = 0;
            }
        }
    }
    return kOk;
}

MmResult termgfx_cursor_up(int count) {
    ASSERT_GFX();
    assert(count > 0);
    graphics_current->cursor_y -= font_height(graphics_font);
    if (graphics_current->cursor_y < 0) graphics_current->cursor_y = 0;
    return kOk;
}

MmResult termgfx_flush() {
    // Currently all graphical terminal output is "flushed".
    return kOk;
}

MmResult termgfx_get_cursor_pos(bool pixel, int *x, int *y) {
    ASSERT_GFX();
    *x = graphics_current->cursor_x;
    *y = graphics_current->cursor_y;
    if (!pixel) {
        *x /= font_width(graphics_font);
        *y /= font_height(graphics_font);
    }
    return kOk;
}

MmResult termgfx_get_size(bool pixel, int *width, int *height) {
    ASSERT_GFX();
    *width = graphics_current->width;
    *height = graphics_current->height;
    if (!pixel) {
        *width /= font_width(graphics_font);
        *height = screen_keyboard_text_height(graphics_current) / font_height(graphics_font);
    }
    return kOk;
}

MmResult termgfx_inverse(bool inverse) {
    ASSERT_GFX();
    self.inverse = inverse;
    return kOk;
}

void termgfx_print_mode(int mode) {
    self.print_mode = mode;
}

MmResult termgfx_putc(char c) {
    ASSERT_GFX();

    MmSurface *s = graphics_current;
    const uint32_t font = graphics_font;
    const int fh = (int) font_height(graphics_font);
    const int fw = (int) font_width(graphics_font);

    // Ensure printable characters are actully printed on visible terminal.
    if (c >= font_first_char(font) && c <= font_last_char(font)) {

        // If char is going to be printed off the right hand side of the
        // terminal then print a CRLF.
        if (s->cursor_x + fw > s->width) {
            ON_FAILURE_RETURN(termgfx_putc('\r'));
            ON_FAILURE_RETURN(termgfx_putc('\n'));
        }

        // If char is going to be printed off the bottom of the terminal then
        // scroll up. Below the last row there is only a text drawn there by TEXT, and
        // the PicoMite leaves the picture alone until the next line.
        const bool stays = mmb_features.graphics_type != kGraphicsTypeMmb4l
                && mmb_features.graphics_type != kGraphicsTypeCmm2;
        while (!stays && s->cursor_y + fh > screen_keyboard_text_height(s)) {
            ON_FAILURE_RETURN(termgfx_scroll_up());
            s->cursor_y -= fh;
        }
    }

    // Handle the standard control chars.
    switch(c) {
        case '\b':
            s->cursor_x -= fw;
            // Note that putting the backspace character in the first column
            // DOES NOT move the cursor up and to the end of the next line.
            if (s->cursor_x < 0) s->cursor_x = 0;
            break;

        case '\r':
            s->cursor_x = 0;
            break;

        case '\n':
            if (s->cursor_y + 2 * fh > screen_keyboard_text_height(s)) {
                ON_FAILURE_RETURN(termgfx_scroll_up());
            } else {
                s->cursor_y += fh;
            }
            break;

        case '\t':
            do {
                ON_FAILURE_RETURN(termgfx_putc(' '));
            } while ((s->cursor_x / fw) % mmb_options.tab);
            break;

        default: {
            const bool inverse = self.inverse != (self.print_mode == 2 || self.print_mode == 5);
            const MmGraphicsColour fg = inverse ? graphics_bcolour : graphics_fcolour;
            const MmGraphicsColour bg = self.print_mode == 1 || self.print_mode == 5
                    ? -1 : inverse ? graphics_fcolour : graphics_bcolour;
            const bool y_up = graphics_y_up;
            graphics_y_up = false;  // See termgfx_erase().
            MmResult result = graphics_draw_char(s, &s->cursor_x, &s->cursor_y, graphics_font,
                                                 fg, bg, c, kOrientNormal);
            if (self.underline && SUCCEEDED(result)) {
                const int x = s->cursor_x - font_width(graphics_font);
                const int y = s->cursor_y + font_height(graphics_font) - 2;
                result = graphics_draw_line(s, x, y, s->cursor_x, y, 1, fg);
            }
            graphics_y_up = y_up;
            ON_FAILURE_RETURN(result);
        }
    }

    return kOk;
}

MmResult termgfx_puts(const char *s) {
    CHECK_PARAM(s != NULL);
    ASSERT_GFX();

    // TODO: This special non-breaking space handling is to workaround an issue documented in
    //       editor.c#editor_draw_line() where Alacritty does not render underlines for normal
    //       spaces.
    //       However as a consequence we cannot sequentially print the MMBasic graphical characters
    //       0xC2 (box drawing: down and horizontal) and 0xA0 (pause symbol in circle).
    //       Perhaps this should have been handled at the higher-level in editor_draw_line() only.

    while (*s) {
        // Check for UTF-8 non-breaking space (0xC2 0xA0)
        if (*s == 0xC2 && s[1] == 0xA0) {
            // Replace non-breaking space with regular space
            ON_FAILURE_RETURN(termgfx_putc(' '));
            s += 2; // Skip both bytes of the UTF-8 sequence
        } else {
            // Regular character, output as-is
            ON_FAILURE_RETURN(termgfx_putc(*s++));
        }
    }
    return kOk;
}

MmResult termgfx_reset() {
    ASSERT_GFX();
    self.inverse = false;
    self.underline = false;
    // TODO: Reset colours
    return kOk;
}

/** Up, or down with a negative number of rows of pixels: what is above the keyboard on the screen. */
static MmResult termgfx_scroll(int rows) {
    MmSurface *s = graphics_current;
    const int height = screen_keyboard_text_height(s);
    if (height == s->height) return graphics_scroll(s, 0, rows, graphics_bcolour);
    const int kept = height - abs(rows);
    if (kept > 0) {
        uint32_t *upper = s->pixels, *lower = s->pixels + (size_t) abs(rows) * s->width;
        memmove(rows > 0 ? upper : lower, rows > 0 ? lower : upper, (size_t) kept * s->width * sizeof(uint32_t));
    }
    s->dirty = true;
    return rows > 0 ? termgfx_erase(0, max(0, kept), s->width - 1, height - 1)
                    : termgfx_erase(0, 0, s->width - 1, min(height, -rows) - 1);
}

MmResult termgfx_scroll_down() {
    ASSERT_GFX();
    const int fh = font_height(graphics_font);
    return termgfx_scroll(-fh);
}

MmResult termgfx_scroll_up() {
    ASSERT_GFX();
    const int fh = font_height(graphics_font);
    return termgfx_scroll(fh);
}


MmResult termgfx_set_cursor_pos(bool pixel, int x, int y) {
    ASSERT_GFX();

    // Keep cursor within display bounds
    int width = 0;
    int height = 0;
    ON_FAILURE_RETURN(termgfx_get_size(pixel, &width, &height));
    if (x < 0 || x >= width || y < 0 || y >= height) {
        LOG_WARN("out of bounds %s cursor position: x = %d, y = %d",
                 pixel ? "pixel" : "char", x, y);
    }
    x = min(max(0, x), width - 1);
    y = min(max(0, y), height - 1);

    if (!pixel) {
        x *= font_width(graphics_font);
        y *= font_height(graphics_font);
    }

    graphics_current->cursor_x = x;
    graphics_current->cursor_y = y;

    return kOk;
}

MmResult termgfx_show_cursor(bool show) {
    ASSERT_GFX();
    self.show_cursor = show;
    return termgfx_update_cursor();
}

MmResult termgfx_update_cursor() {
    ASSERT_GFX();
    static int64_t t = 0;

    if (!self.show_cursor) {
        if (self.cursor_visible) goto draw_cursor; // Which will actually clear the cursor
        return kOk;
    }

    const int64_t now = mmtime_now_ns();

    if (now < t + CURSOR_PERIOD) {
        return kOk;
    }

    t = now;

draw_cursor:

    self.cursor_visible = !self.cursor_visible;

    const int fh = (int) font_height(graphics_font);
    const int fw = (int) font_width(graphics_font);
    MmSurface *s = graphics_current;
    const int y = graphics_top_row(s, s->cursor_y, fh);
    return graphics_blit(s->cursor_x, y, s->cursor_x, y, fw, fh, s, s, kBlitInvert, -1);
}

MmResult termgfx_underline(bool underline) {
    ASSERT_GFX();
    self.underline = underline;
    return kOk;
}

MmResult termgfx_wrapline() {
    ASSERT_GFX();
    MmSurface *s = graphics_current;
    const int fw = (int) font_width(graphics_font);
    if (s->cursor_x + fw > s->width) {
        ON_FAILURE_RETURN(termgfx_puts("\r\n"));
    }
    return kOk;
}

MmResult termgfx_write(const char *buf, size_t *sz) {
    // LOG_DEBUG("graphics_current=%p, mmb_options.console=%d", graphics_current, mmb_options.console);
    ASSERT_GFX();
    for (size_t idx = 0; idx < *sz; ++idx) {
        ON_FAILURE_RETURN(termgfx_putc(buf[idx]));
    }
    return kOk;
}
