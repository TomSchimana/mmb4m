/*-*****************************************************************************

MMBasic for Linux (MMB4L)

gui.h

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

#if !defined(MMBASIC_GUI_H)
#define MMBASIC_GUI_H

#include <stdbool.h>
#include <stdint.h>

#include "graphics.h"
#include "mmresult.h"
#include "../Configuration.h"

/** The GUI controls of the PicoMite and the CMM2: what cmd_gui.c, CTRLVAL and MSGBOX share. */

/** As many as the CMM2 can reserve; here they are always there, whatever OPTION MAXCTRLS says. */
#define GUI_MAX_CONTROLS  2000
#define GUI_MAX_PAGES  32
#define GUI_SIDE_WIDTH  4  // of a button, and the smallest control
#define GUI_UNITS_SIZE  32
#define GUI_CAPTION_LINES  10  // the last one holds the rest

typedef enum {
    kGuiNone = 0,
    kGuiButton,
    kGuiSwitch,
    kGuiRadio,
    kGuiCheckbox,
    kGuiLed,
    kGuiSpinbox,
    kGuiFrame,
    kGuiNumberbox,
    kGuiTextbox,
    kGuiFormatbox,
    kGuiDisplaybox,
    kGuiCaption,
    kGuiArea,
    kGuiGauge,
    kGuiBargauge,
    kGuiListbox,
    kGuiSlider,
} GuiType;

// The states of a control, GuiControl.state.
#define GUI_DISABLED        0x01
#define GUI_COVERED         0x02  // disabled while a keypad, a list or MSGBOX is open
#define GUI_HIDDEN          0x04
#define GUI_SPIN_UP         0x10
#define GUI_SPIN_DOWN       0x20
#define GUI_SELECTED        0x40

typedef struct {
    int64_t colours[4];     // the first is -1 for the control's own
    MMFLOAT thresholds[3];  // where the second, third and fourth begin
    char units[GUI_UNITS_SIZE];
    // What is shown, for drawing only what has changed.
    bool drawn;
    int state;
    int angle;
    size_t length;
    int64_t fcolour;
    int64_t bcolour;
} GuiGauge;

typedef struct {
    const char *items;  // of a global string array, each a length and the characters; NULL once it is gone
    char name[MAXVARLEN + 1];
    int stride;
    int count;
    int max_rows;       // 0 for as many as fit
    // The list while it is open.
    int top;
    int rows;
    int x1, y1, x2, y2;
    bool arrows;
    int pending;        // the item touched, or GUI_LIST_...
} GuiList;

typedef struct {
    GuiType type;
    MmSurfaceId surface;  // where it was made
    int page;
    int state;
    uint32_t font;
    int x1, y1, x2, y2;   // what can be touched; the width and height of a gauge
    int size;             // the box of a check box, the radius of a radio button or a LED
    TextHAlign halign;    // of a caption
    TextVAlign valign;
    TextOrientation orientation;
    MmGraphicsColour fcolour;
    MmGraphicsColour bcolour;
    MmGraphicsColour ccolour;  // of the text beside a check box, a radio button or a LED
    MMFLOAT value;
    MMFLOAT min;
    MMFLOAT max;
    MMFLOAT inc;
    uint32_t off_ms;      // when a LED goes off, if 'flashing'
    bool flashing;
    char text[2 * STRINGSIZE + 2];  // twice for a format box, which adds the rest of its format
    char format[STRINGSIZE];
    GuiGauge gauge;
    GuiList list;
} GuiControl;

/** What a control that is made without them has: those of the one before. */
typedef struct {
    int width;
    int height;
    MmGraphicsColour fcolour;
    MmGraphicsColour bcolour;
    MMFLOAT inc;
    MMFLOAT min;
    MMFLOAT max;
    char units[GUI_UNITS_SIZE];
    int page;
} GuiDefaults;

extern GuiDefaults gui_defaults;

/** The control touched now and the last one, 0 for none: CLICK(REF) and CLICK(LASTREF). */
extern int gui_ref;
extern int gui_last_ref;

/** For a new program: no controls. */
void gui_reset(void);

/** The first command of a program for the GUI: from now on it takes the presses. */
void gui_start(void);

/** Control n, NULL if there is none. */
GuiControl *gui_control(int n);

/** Makes control n, which must not be there yet, and shows it. */
MmResult gui_add(int n, const GuiControl *control);
void gui_delete(int n);

/** Draws a control again if it can be seen. */
void gui_update(int n);

/** Adds 'state' to a control's, and shows it so. Nothing without a control. */
void gui_set_state(int n, int state);

/** Takes 'state' from a control's. */
void gui_clear_state(int n, int state);

/** A control's number as the text shown. */
void gui_number_to_text(GuiControl *control);

/** The keypad or the list that is open is closed, and its control has the value it had. */
void gui_cancel(void);

/** A LISTBOX whose array this is is empty until there is an array of that name again. */
void gui_forget_array(const char *memory, size_t bytes);
void gui_find_items(GuiList *list);

/** The control whose keypad or list is open, 0 for none, and the text it had before. */
extern int gui_open_ref;
extern char gui_open_text[STRINGSIZE];

/** GUI PAGE: the pages shown, bit 0 for page 1. */
void gui_show_pages(uint32_t pages);
bool gui_is_on_page(int n);

/** GUI REDRAW: all of a gauge too. */
void gui_redraw(int n);

/**
 * Puts the text cursor behind a caption, on its last line: programs place what comes next with
 * MM.INFO(HPOS) and MM.INFO(VPOS).
 */
void gui_cursor_behind(int n);

/** CLS on the PicoMite: those on the pages shown and on what is cleared are hidden, until GUI SHOW. */
void gui_hide_all(void);

/** All others show as disabled while something lies over them. */
void gui_cover_all(bool covered);

/** MSGBOX: draws the box and its buttons, the pressed one down; or takes it away. */
typedef struct {
    int x1, y1, x2, y2;
    int num_lines;
    char lines[10][STRINGSIZE];
    int num_buttons;
    char buttons[4][STRINGSIZE];
    int button_width;
    int button_x[4];
    int button_y1, button_y2;
} GuiMessage;

/** Whether the mouse is in the window that is drawn on; only MMB4L has more than one. */
bool gui_is_mouse_on(const MmSurface *surface);

MmResult gui_message_draw(GuiMessage *message);
void gui_message_press(const GuiMessage *message, int button);
void gui_message_erase(const GuiMessage *message);

#endif
