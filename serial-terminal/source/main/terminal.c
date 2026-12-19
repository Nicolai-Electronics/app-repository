// SPDX-License-Identifier: MIT
// Purpose: implementation of the ANSI/VT100-style terminal used by the app.
// Relation: declared in terminal.h; called by serial_port.c (RX bytes) and
// main.c (rendering, keyboard echo, scrolling). All shared state is protected by
// a mutex because serial RX runs in the USB driver task while drawing and input
// run in application tasks.
#include "terminal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// Default palette. These are ordinary 0xAARRGGBB colours understood by PAX.
#define TERM_COLOR_DEFAULT_FG 0xFFE6E6E6u
#define TERM_COLOR_DEFAULT_BG 0xFF0B0F14u

#define TERM_MAX_PARAMS 24
#define TERM_REPLY_MAX  32

// One character cell. Colours are stored per cell so SGR background colours and
// reverse video survive scrolling without re-parsing.
typedef struct {
    uint8_t   ch;  // Printable ASCII character, space for empty cells
    pax_col_t fg;  // Foreground colour
    pax_col_t bg;  // Background colour
} term_cell_t;

typedef enum {
    PARSER_GROUND = 0,
    PARSER_ESC,
    PARSER_CSI,
    PARSER_OSC,
    PARSER_OSC_ESC,
    PARSER_CHARSET,
} parser_state_t;

struct terminal {
    uint16_t cols;
    uint16_t rows;

    term_cell_t *screen;    // rows * cols cells, live screen
    term_cell_t *history;   // TERM_SCROLLBACK_LINES * cols cells, ring buffer
    term_cell_t *snapshot;  // rows * cols cells, used to draw without holding lock

    uint16_t hist_next;   // Ring index where the next history row is written
    uint16_t hist_count;  // Number of valid history rows (max TERM_SCROLLBACK_LINES)

    uint16_t cursor_row;
    uint16_t cursor_col;
    uint16_t saved_row;
    uint16_t saved_col;
    bool     wrap_pending;
    bool     cursor_visible;

    uint16_t scroll_top;
    uint16_t scroll_bottom;

    // Current SGR attributes.
    pax_col_t attr_fg;
    pax_col_t attr_bg;
    bool      attr_bold;
    bool      attr_reverse;

    // Escape sequence parser state.
    parser_state_t parser;
    int            params[TERM_MAX_PARAMS];
    int            param_count;
    int            param_value;
    bool           param_active;
    char           private_char;
    uint8_t        utf8_remaining;

    uint32_t view_offset;  // 0 = live screen, >0 = scrolled back
    bool     follow;       // Keep the view at the newest output

    volatile bool dirty;
    char          reply[TERM_REPLY_MAX];
    size_t        reply_len;

    terminal_respond_fn respond;
    void               *respond_ctx;

    SemaphoreHandle_t lock;
};

// Allocate zeroed memory, preferring PSRAM so the scrollback does not consume
// the ESP32-P4's limited internal RAM.
// Inputs: element count and size. Output: pointer or NULL.
static void *term_calloc(size_t count, size_t size) {
    void *ptr = heap_caps_calloc(count, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (ptr == NULL) {
        ptr = calloc(count, size);
    }
    return ptr;
}

// Convert the current attributes into the colours used to paint one cell.
// Bold brightens the foreground; reverse swaps foreground and background.
static void current_colors(const terminal_t *term, pax_col_t *out_fg, pax_col_t *out_bg) {
    pax_col_t fg = term->attr_fg;
    pax_col_t bg = term->attr_bg;

    if (term->attr_bold) {
        // Add a fixed amount to each colour channel, clamping at 255.
        uint32_t r = (fg >> 16) & 0xFF;
        uint32_t g = (fg >> 8) & 0xFF;
        uint32_t b = fg & 0xFF;
        r = r > 0xBF ? 0xFF : r + 0x40;
        g = g > 0xBF ? 0xFF : g + 0x40;
        b = b > 0xBF ? 0xFF : b + 0x40;
        fg = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    if (term->attr_reverse) {
        pax_col_t tmp = fg;
        fg            = bg;
        bg            = tmp;
    }

    *out_fg = fg;
    *out_bg = bg;
}

// Fill a range of cells with spaces in the current colours.
static void fill_cells(terminal_t *term, term_cell_t *cells, size_t count) {
    pax_col_t fg;
    pax_col_t bg;
    current_colors(term, &fg, &bg);
    for (size_t i = 0; i < count; i++) {
        cells[i].ch = ' ';
        cells[i].fg = fg;
        cells[i].bg = bg;
    }
}

// Return the cell at a screen coordinate. Caller must hold the lock.
static term_cell_t *screen_cell(terminal_t *term, uint16_t row, uint16_t col) {
    return &term->screen[(size_t)row * term->cols + col];
}

// Copy one screen row into the scrollback ring, dropping the oldest row when
// the ring is full. Caller must hold the lock.
static void history_push_row(terminal_t *term, uint16_t row) {
    term_cell_t *dst = &term->history[(size_t)term->hist_next * term->cols];
    memcpy(dst, &term->screen[(size_t)row * term->cols], (size_t)term->cols * sizeof(term_cell_t));
    term->hist_next = (uint16_t)((term->hist_next + 1) % TERM_SCROLLBACK_LINES);
    if (term->hist_count < TERM_SCROLLBACK_LINES) {
        term->hist_count++;
    }
    // Keep a scrolled-back view anchored on the same content when new lines
    // arrive; when following, stay on the live screen instead.
    if (!term->follow) {
        term->view_offset++;
        if (term->view_offset > term->hist_count) {
            term->view_offset = term->hist_count;
        }
    } else {
        term->view_offset = 0;
    }
}

// Scroll a region up by one line. Full-screen scrolls also feed the scrollback.
// Caller must hold the lock.
static void scroll_region_up(terminal_t *term, uint16_t top, uint16_t bottom) {
    if (top > bottom || bottom >= term->rows) {
        return;
    }
    if (top == 0 && bottom == term->rows - 1) {
        history_push_row(term, 0);
    }
    for (uint16_t row = top; row < bottom; row++) {
        memcpy(screen_cell(term, row, 0), screen_cell(term, row + 1, 0), (size_t)term->cols * sizeof(term_cell_t));
    }
    fill_cells(term, screen_cell(term, bottom, 0), term->cols);
    term->dirty = true;
}

// Scroll a region down by one blank line. Caller must hold the lock.
static void scroll_region_down(terminal_t *term, uint16_t top, uint16_t bottom) {
    if (top > bottom || bottom >= term->rows) {
        return;
    }
    for (int row = bottom; row > top; row--) {
        memcpy(screen_cell(term, row, 0), screen_cell(term, row - 1, 0), (size_t)term->cols * sizeof(term_cell_t));
    }
    fill_cells(term, screen_cell(term, top, 0), term->cols);
    term->dirty = true;
}

// Move the cursor down one line, scrolling at the bottom margin.
// Caller must hold the lock.
static void line_feed(terminal_t *term) {
    if (term->cursor_row == term->scroll_bottom) {
        scroll_region_up(term, term->scroll_top, term->scroll_bottom);
    } else if (term->cursor_row + 1 < term->rows) {
        term->cursor_row++;
    }
    term->wrap_pending = false;
    term->dirty        = true;
}

// Move the cursor up one line, scrolling down at the top margin.
// Caller must hold the lock.
static void reverse_index(terminal_t *term) {
    if (term->cursor_row == term->scroll_top) {
        scroll_region_down(term, term->scroll_top, term->scroll_bottom);
    } else if (term->cursor_row > 0) {
        term->cursor_row--;
    }
    term->wrap_pending = false;
    term->dirty        = true;
}

// Advance the cursor to the next tab stop (every 8 columns).
// Caller must hold the lock.
static void tab_forward(terminal_t *term) {
    uint16_t next = (uint16_t)((term->cursor_col / 8 + 1) * 8);
    term->cursor_col   = next < term->cols ? next : (uint16_t)(term->cols - 1);
    term->wrap_pending = false;
    term->dirty        = true;
}

// Write one printable ASCII character at the cursor, handling deferred wrap.
// Caller must hold the lock.
static void put_char(terminal_t *term, uint8_t ch) {
    if (term->wrap_pending) {
        line_feed(term);
        term->cursor_col = 0;
    }

    pax_col_t fg;
    pax_col_t bg;
    current_colors(term, &fg, &bg);

    term_cell_t *cell = screen_cell(term, term->cursor_row, term->cursor_col);
    cell->ch          = ch;
    cell->fg          = fg;
    cell->bg          = bg;

    if (term->cursor_col + 1 >= term->cols) {
        term->wrap_pending = true;
    } else {
        term->cursor_col++;
    }
    term->dirty = true;
}


// Erase part of a line using the current background colour.
// mode 0: cursor to end, 1: start to cursor, 2: whole line.
static void erase_line(terminal_t *term, uint16_t row, uint16_t col, int mode) {
    uint16_t first = 0;
    uint16_t last  = (uint16_t)(term->cols - 1);
    if (mode == 0) {
        first = col;
    } else if (mode == 1) {
        last = col;
    }
    if (first > last) {
        return;
    }
    fill_cells(term, screen_cell(term, row, first), (size_t)(last - first + 1));
    term->dirty = true;
}

// Erase the display. mode 0: cursor to end, 1: start to cursor, 2/3: everything.
static void erase_display(terminal_t *term, int mode) {
    if (mode == 2 || mode == 3) {
        fill_cells(term, term->screen, (size_t)term->cols * term->rows);
    } else if (mode == 0) {
        erase_line(term, term->cursor_row, term->cursor_col, 0);
        for (uint16_t row = term->cursor_row + 1; row < term->rows; row++) {
            fill_cells(term, screen_cell(term, row, 0), term->cols);
        }
    } else if (mode == 1) {
        for (uint16_t row = 0; row < term->cursor_row; row++) {
            fill_cells(term, screen_cell(term, row, 0), term->cols);
        }
        erase_line(term, term->cursor_row, term->cursor_col, 1);
    }
    term->dirty = true;
}

// Create a terminal instance.
terminal_t *terminal_create(uint16_t cols, uint16_t rows) {
    if (cols < 1 || cols > TERM_MAX_COLS || rows < 1 || rows > TERM_MAX_ROWS) {
        return NULL;
    }

    terminal_t *term = calloc(1, sizeof(terminal_t));
    if (term == NULL) {
        return NULL;
    }

    term->cols   = cols;
    term->rows   = rows;
    term->follow = true;
    term->screen   = term_calloc((size_t)cols * rows, sizeof(term_cell_t));
    term->history  = term_calloc((size_t)TERM_SCROLLBACK_LINES * cols, sizeof(term_cell_t));
    term->snapshot = term_calloc((size_t)cols * rows, sizeof(term_cell_t));
    term->lock     = xSemaphoreCreateMutex();

    if (term->screen == NULL || term->history == NULL || term->snapshot == NULL || term->lock == NULL) {
        terminal_destroy(term);
        return NULL;
    }

    terminal_reset(term);
    return term;
}

// Free all terminal memory.
void terminal_destroy(terminal_t *term) {
    if (term == NULL) {
        return;
    }
    free(term->screen);
    free(term->history);
    free(term->snapshot);
    if (term->lock != NULL) {
        vSemaphoreDelete(term->lock);
    }
    free(term);
}

// Restore the terminal to a blank, default-attributed state.
void terminal_reset(terminal_t *term) {
    if (term == NULL) {
        return;
    }
    xSemaphoreTake(term->lock, portMAX_DELAY);

    term->cursor_row     = 0;
    term->cursor_col     = 0;
    term->saved_row      = 0;
    term->saved_col      = 0;
    term->wrap_pending   = false;
    term->cursor_visible = true;
    term->scroll_top     = 0;
    term->scroll_bottom  = (uint16_t)(term->rows - 1);
    term->attr_fg        = TERM_COLOR_DEFAULT_FG;
    term->attr_bg        = TERM_COLOR_DEFAULT_BG;
    term->attr_bold      = false;
    term->attr_reverse   = false;
    term->parser         = PARSER_GROUND;
    term->param_count    = 0;
    term->param_value    = 0;
    term->param_active   = false;
    term->private_char   = 0;
    term->utf8_remaining = 0;
    term->view_offset    = 0;
    term->hist_next      = 0;
    term->hist_count     = 0;
    term->reply_len      = 0;

    fill_cells(term, term->screen, (size_t)term->cols * term->rows);
    fill_cells(term, term->history, (size_t)TERM_SCROLLBACK_LINES * term->cols);
    term->dirty = true;

    xSemaphoreGive(term->lock);
}

// Clear the visible screen without touching scrollback or the current colours.
void terminal_clear_screen(terminal_t *term) {
    if (term == NULL) {
        return;
    }
    xSemaphoreTake(term->lock, portMAX_DELAY);
    fill_cells(term, term->screen, (size_t)term->cols * term->rows);
    term->dirty = true;
    xSemaphoreGive(term->lock);
}

// Return the requested CSI parameter or a caller-supplied default when the
// parameter is absent or empty. Caller must hold the lock.
static int csi_param(const terminal_t *term, int index, int fallback) {
    if (index < 0 || index >= term->param_count) {
        return fallback;
    }
    int value = term->params[index];
    return value < 0 ? fallback : value;
}

// Store the parameter currently being parsed. Caller must hold the lock.
static void csi_push_param(terminal_t *term, bool empty) {
    if (term->param_count < TERM_MAX_PARAMS) {
        term->params[term->param_count++] = empty ? -1 : term->param_value;
    }
    term->param_value  = 0;
    term->param_active = false;
}


// Standard 16-colour ANSI palette used for SGR 30-37/40-47 and bright variants.
static const pax_col_t ansi_palette[16] = {
    0xFF0C0C0C, 0xFFE05561, 0xFF8CC265, 0xFFD18F52, 0xFF4AA5F0, 0xFFC162DE, 0xFF42B3C2, 0xFFD0D0D0,
    0xFF6B6B6B, 0xFFFF6B6B, 0xFFA6E22E, 0xFFFFD866, 0xFF6CB6FF, 0xFFE48BFF, 0xFF67E8F9, 0xFFFFFFFF,
};

// Apply a Select Graphic Rendition sequence (CSI ... m).
// Caller must hold the lock.
static void handle_sgr(terminal_t *term) {
    if (term->param_count == 0) {
        term->attr_fg      = TERM_COLOR_DEFAULT_FG;
        term->attr_bg      = TERM_COLOR_DEFAULT_BG;
        term->attr_bold    = false;
        term->attr_reverse = false;
        return;
    }

    for (int i = 0; i < term->param_count; i++) {
        int p = term->params[i] < 0 ? 0 : term->params[i];

        if (p == 0) {
            term->attr_fg      = TERM_COLOR_DEFAULT_FG;
            term->attr_bg      = TERM_COLOR_DEFAULT_BG;
            term->attr_bold    = false;
            term->attr_reverse = false;
        } else if (p == 1) {
            term->attr_bold = true;
        } else if (p == 22) {
            term->attr_bold = false;
        } else if (p == 7) {
            term->attr_reverse = true;
        } else if (p == 27) {
            term->attr_reverse = false;
        } else if (p >= 30 && p <= 37) {
            term->attr_fg = ansi_palette[p - 30];
        } else if (p == 39) {
            term->attr_fg = TERM_COLOR_DEFAULT_FG;
        } else if (p >= 90 && p <= 97) {
            term->attr_fg = ansi_palette[p - 90 + 8];
        } else if (p >= 40 && p <= 47) {
            term->attr_bg = ansi_palette[p - 40];
        } else if (p == 49) {
            term->attr_bg = TERM_COLOR_DEFAULT_BG;
        } else if (p >= 100 && p <= 107) {
            term->attr_bg = ansi_palette[p - 100 + 8];
        } else if (p == 38 || p == 48) {
            // Extended colour: 38;5;n (256-colour) or 38;2;r;g;b (true colour).
            // 256-colour values are ignored, true colour is used directly.
            if (i + 1 < term->param_count && term->params[i + 1] == 5) {
                i += 2;  // Skip mode and palette index
            } else if (i + 1 < term->param_count && term->params[i + 1] == 2 && i + 4 < term->param_count) {
                uint32_t r = (uint32_t)(term->params[i + 2] < 0 ? 0 : term->params[i + 2]);
                uint32_t g = (uint32_t)(term->params[i + 3] < 0 ? 0 : term->params[i + 3]);
                uint32_t b = (uint32_t)(term->params[i + 4] < 0 ? 0 : term->params[i + 4]);
                pax_col_t color = 0xFF000000u | ((r & 0xFF) << 16) | ((g & 0xFF) << 8) | (b & 0xFF);
                if (p == 38) {
                    term->attr_fg = color;
                } else {
                    term->attr_bg = color;
                }
                i += 4;
            }
        }
    }
}

// Insert blank characters at the cursor, shifting the rest of the line right.
// Caller must hold the lock.
static void insert_chars(terminal_t *term, int count) {
    if (count < 1) {
        return;
    }
    if (count > term->cols - term->cursor_col) {
        count = term->cols - term->cursor_col;
    }
    term_cell_t *row = screen_cell(term, term->cursor_row, 0);
    memmove(&row[term->cursor_col + count], &row[term->cursor_col],
            (size_t)(term->cols - term->cursor_col - count) * sizeof(term_cell_t));
    fill_cells(term, &row[term->cursor_col], (size_t)count);
    term->dirty = true;
}

// Delete characters at the cursor, shifting the rest of the line left.
// Caller must hold the lock.
static void delete_chars(terminal_t *term, int count) {
    if (count < 1) {
        return;
    }
    if (count > term->cols - term->cursor_col) {
        count = term->cols - term->cursor_col;
    }
    term_cell_t *row = screen_cell(term, term->cursor_row, 0);
    memmove(&row[term->cursor_col], &row[term->cursor_col + count],
            (size_t)(term->cols - term->cursor_col - count) * sizeof(term_cell_t));
    fill_cells(term, &row[term->cols - count], (size_t)count);
    term->dirty = true;
}


// Execute a completed CSI sequence. Caller must hold the lock.
static void handle_csi(terminal_t *term, uint8_t final_byte) {
    int n;
    switch (final_byte) {
        case 'A':  // Cursor up
            n = csi_param(term, 0, 1);
            if (n < 1) n = 1;
            term->cursor_row = (uint16_t)(term->cursor_row > term->scroll_top + n ? term->cursor_row - n : term->scroll_top);
            term->wrap_pending = false;
            term->dirty = true;
            break;
        case 'B':  // Cursor down
            n = csi_param(term, 0, 1);
            if (n < 1) n = 1;
            term->cursor_row = (uint16_t)(term->cursor_row + n < term->scroll_bottom ? term->cursor_row + n
                                                                                    : term->scroll_bottom);
            term->wrap_pending = false;
            term->dirty = true;
            break;
        case 'C':  // Cursor right
            n = csi_param(term, 0, 1);
            if (n < 1) n = 1;
            term->cursor_col = (uint16_t)(term->cursor_col + n < term->cols ? term->cursor_col + n : term->cols - 1);
            term->wrap_pending = false;
            term->dirty = true;
            break;
        case 'D':  // Cursor left
            n = csi_param(term, 0, 1);
            if (n < 1) n = 1;
            term->cursor_col = (uint16_t)(term->cursor_col > n ? term->cursor_col - n : 0);
            term->wrap_pending = false;
            term->dirty = true;
            break;
        case 'E':  // Next line
            n = csi_param(term, 0, 1);
            term->cursor_col = 0;
            term->cursor_row = (uint16_t)(term->cursor_row + n < term->scroll_bottom ? term->cursor_row + n
                                                                                    : term->scroll_bottom);
            term->wrap_pending = false;
            term->dirty = true;
            break;
        case 'F':  // Previous line
            n = csi_param(term, 0, 1);
            term->cursor_col = 0;
            term->cursor_row = (uint16_t)(term->cursor_row > term->scroll_top + n ? term->cursor_row - n : term->scroll_top);
            term->wrap_pending = false;
            term->dirty = true;
            break;
        case 'G':
        case '`':  // Cursor horizontal absolute
            n = csi_param(term, 0, 1);
            term->cursor_col   = (uint16_t)(n < 1 ? 0 : (n > term->cols ? term->cols - 1 : n - 1));
            term->wrap_pending = false;
            term->dirty        = true;
            break;
        case 'd':  // Cursor vertical absolute
            n = csi_param(term, 0, 1);
            term->cursor_row   = (uint16_t)(n < 1 ? 0 : (n > term->rows ? term->rows - 1 : n - 1));
            term->wrap_pending = false;
            term->dirty        = true;
            break;
        case 'H':
        case 'f':  // Cursor position
            n = csi_param(term, 0, 1);
            term->cursor_row = (uint16_t)(n < 1 ? 0 : (n > term->rows ? term->rows - 1 : n - 1));
            n                = csi_param(term, 1, 1);
            term->cursor_col = (uint16_t)(n < 1 ? 0 : (n > term->cols ? term->cols - 1 : n - 1));
            term->wrap_pending = false;
            term->dirty        = true;
            break;
        case 'J':
            erase_display(term, csi_param(term, 0, 0));
            break;
        case 'K':
            erase_line(term, term->cursor_row, term->cursor_col, csi_param(term, 0, 0));
            break;
        case 'L':  // Insert lines
            n = csi_param(term, 0, 1);
            for (int i = 0; i < n; i++) {
                scroll_region_down(term, term->cursor_row, term->scroll_bottom);
            }
            break;
        case 'M':  // Delete lines
            n = csi_param(term, 0, 1);
            for (int i = 0; i < n; i++) {
                scroll_region_up(term, term->cursor_row, term->scroll_bottom);
            }
            break;
        case '@':
            insert_chars(term, csi_param(term, 0, 1));
            break;
        case 'P':
            delete_chars(term, csi_param(term, 0, 1));
            break;
        case 'X':  // Erase characters
            n = csi_param(term, 0, 1);
            if (n > term->cols - term->cursor_col) {
                n = term->cols - term->cursor_col;
            }
            if (n > 0) {
                fill_cells(term, screen_cell(term, term->cursor_row, term->cursor_col), (size_t)n);
                term->dirty = true;
            }
            break;
        case 'S':  // Scroll up
            n = csi_param(term, 0, 1);
            for (int i = 0; i < n; i++) {
                scroll_region_up(term, term->scroll_top, term->scroll_bottom);
            }
            break;
        case 'T':  // Scroll down
            n = csi_param(term, 0, 1);
            for (int i = 0; i < n; i++) {
                scroll_region_down(term, term->scroll_top, term->scroll_bottom);
            }
            break;
        case 'm':
            handle_sgr(term);
            break;
        case 'h':
        case 'l':
            // Only cursor visibility is implemented; other modes are ignored.
            if (term->private_char == '?' && csi_param(term, 0, 0) == 25) {
                term->cursor_visible = final_byte == 'h';
                term->dirty          = true;
            }
            break;
        case 'n':
            // Device status report: answer cursor position queries.
            if (csi_param(term, 0, 0) == 6 && term->reply_len + 16 < TERM_REPLY_MAX) {
                int written = snprintf(&term->reply[term->reply_len], TERM_REPLY_MAX - term->reply_len,
                                       "\x1b[%u;%uR", (unsigned)(term->cursor_row + 1),
                                       (unsigned)(term->cursor_col + 1));
                if (written > 0) {
                    term->reply_len += (size_t)written;
                }
            }
            break;
        case 'r': {
            int top    = csi_param(term, 0, 1) - 1;
            int bottom = csi_param(term, 1, term->rows) - 1;
            if (top >= 0 && bottom < term->rows && top < bottom) {
                term->scroll_top    = (uint16_t)top;
                term->scroll_bottom = (uint16_t)bottom;
                term->cursor_row    = 0;
                term->cursor_col    = 0;
                term->wrap_pending  = false;
                term->dirty         = true;
            }
            break;
        }
        case 's':
            term->saved_row = term->cursor_row;
            term->saved_col = term->cursor_col;
            break;
        case 'u':
            term->cursor_row = term->saved_row < term->rows ? term->saved_row : (uint16_t)(term->rows - 1);
            term->cursor_col = term->saved_col < term->cols ? term->saved_col : (uint16_t)(term->cols - 1);
            term->dirty      = true;
            break;
        default:
            break;
    }
}


// Handle the byte following ESC. Caller must hold the lock.
static void handle_esc(terminal_t *term, uint8_t byte) {
    switch (byte) {
        case '[':  // Control sequence introducer
            term->parser       = PARSER_CSI;
            term->param_count  = 0;
            term->param_value  = 0;
            term->param_active = false;
            term->private_char = 0;
            break;
        case ']':  // Operating system command, ignored
        case 'P':  // Device control string, ignored
        case '^':  // Privacy message, ignored
        case '_':  // Application program command, ignored
            term->parser = PARSER_OSC;
            break;
        case '(':
        case ')':
        case '*':
        case '+':
        case '#':  // Character set / line attribute selection, consume one byte
            term->parser = PARSER_CHARSET;
            break;
        case '7':  // Save cursor
            term->saved_row = term->cursor_row;
            term->saved_col = term->cursor_col;
            term->parser    = PARSER_GROUND;
            break;
        case '8':  // Restore cursor
            term->cursor_row = term->saved_row < term->rows ? term->saved_row : (uint16_t)(term->rows - 1);
            term->cursor_col = term->saved_col < term->cols ? term->saved_col : (uint16_t)(term->cols - 1);
            term->dirty      = true;
            term->parser     = PARSER_GROUND;
            break;
        case 'D':  // Index (line feed without carriage return)
            line_feed(term);
            term->parser = PARSER_GROUND;
            break;
        case 'E':  // Next line
            term->cursor_col = 0;
            line_feed(term);
            term->parser = PARSER_GROUND;
            break;
        case 'M':  // Reverse index
            reverse_index(term);
            term->parser = PARSER_GROUND;
            break;
        case 'c':  // Full reset
            fill_cells(term, term->screen, (size_t)term->cols * term->rows);
            term->cursor_row     = 0;
            term->cursor_col     = 0;
            term->wrap_pending   = false;
            term->cursor_visible = true;
            term->scroll_top     = 0;
            term->scroll_bottom  = (uint16_t)(term->rows - 1);
            term->attr_fg        = TERM_COLOR_DEFAULT_FG;
            term->attr_bg        = TERM_COLOR_DEFAULT_BG;
            term->attr_bold      = false;
            term->attr_reverse   = false;
            term->dirty          = true;
            term->parser         = PARSER_GROUND;
            break;
        default:
            term->parser = PARSER_GROUND;
            break;
    }
}


// Parse one received byte. Caller must hold the lock.
static void parse_byte(terminal_t *term, uint8_t byte) {
    // A CAN (0x18) or SUB (0x1A) aborts any escape sequence in progress.
    if (byte == 0x18 || byte == 0x1A) {
        term->parser = PARSER_GROUND;
        return;
    }

    switch (term->parser) {
        case PARSER_GROUND:
            if (byte == 0x1B) {
                term->parser = PARSER_ESC;
            } else if (byte < 0x20) {
                switch (byte) {
                    case 0x08:  // Backspace
                        if (term->cursor_col > 0) {
                            term->cursor_col--;
                        }
                        term->wrap_pending = false;
                        term->dirty        = true;
                        break;
                    case 0x09:  // Horizontal tab
                        tab_forward(term);
                        break;
                    case 0x0A:  // Line feed
                    case 0x0B:  // Vertical tab
                        line_feed(term);
                        break;
                    case 0x0C:  // Form feed: clear screen and home
                        fill_cells(term, term->screen, (size_t)term->cols * term->rows);
                        term->cursor_row   = 0;
                        term->cursor_col   = 0;
                        term->wrap_pending = false;
                        term->dirty        = true;
                        break;
                    case 0x0D:  // Carriage return
                        term->cursor_col   = 0;
                        term->wrap_pending = false;
                        term->dirty        = true;
                        break;
                    default:
                        break;
                }
            } else if (byte == 0x7F) {
                // DEL is ignored
            } else if (byte < 0x80) {
                put_char(term, byte);
            } else {
                // UTF-8 input is accepted but non-ASCII glyphs are shown as '?'.
                // Continuation bytes are consumed so they do not produce garbage.
                if ((byte & 0xC0) == 0x80) {
                    if (term->utf8_remaining > 0) {
                        term->utf8_remaining--;
                    }
                    return;
                }
                term->utf8_remaining = 0;
                if (byte >= 0xF0) {
                    term->utf8_remaining = 3;
                } else if (byte >= 0xE0) {
                    term->utf8_remaining = 2;
                } else if (byte >= 0xC0) {
                    term->utf8_remaining = 1;
                }
                put_char(term, '?');
            }
            break;

        case PARSER_ESC:
            handle_esc(term, byte);
            break;

        case PARSER_CSI:
            if (byte >= '0' && byte <= '9') {
                if (term->param_value < 10000) {
                    term->param_value = term->param_value * 10 + (byte - '0');
                }
                term->param_active = true;
            } else if (byte == ';' || byte == ':') {
                csi_push_param(term, !term->param_active);
            } else if (byte == '?' || byte == '>' || byte == '!' || byte == '=') {
                if (term->param_count == 0 && !term->param_active) {
                    term->private_char = (char)byte;
                }
            } else if (byte >= 0x40 && byte <= 0x7E) {
                csi_push_param(term, !term->param_active);
                handle_csi(term, byte);
                term->parser       = PARSER_GROUND;
                term->private_char = 0;
            } else if (byte >= 0x20 && byte <= 0x2F) {
                // Intermediate bytes are ignored
            }
            break;

        case PARSER_OSC:
            if (byte == 0x07) {
                term->parser = PARSER_GROUND;
            } else if (byte == 0x1B) {
                term->parser = PARSER_OSC_ESC;
            }
            break;

        case PARSER_OSC_ESC:
            term->parser = byte == '\\' ? PARSER_GROUND : PARSER_OSC;
            break;

        case PARSER_CHARSET:
            term->parser = PARSER_GROUND;
            break;
    }
}


// Feed a block of received bytes through the parser and dispatch any terminal
// reply (for example a cursor position report) after releasing the lock.
void terminal_feed(terminal_t *term, const uint8_t *data, size_t len) {
    if (term == NULL || data == NULL || len == 0) {
        return;
    }

    xSemaphoreTake(term->lock, portMAX_DELAY);
    term->reply_len = 0;
    for (size_t i = 0; i < len; i++) {
        parse_byte(term, data[i]);
    }

    char reply[TERM_REPLY_MAX];
    size_t reply_len = term->reply_len;
    if (reply_len > 0) {
        memcpy(reply, term->reply, reply_len);
    }
    terminal_respond_fn respond  = term->respond;
    void               *ctx      = term->respond_ctx;
    term->reply_len              = 0;
    xSemaphoreGive(term->lock);

    if (reply_len > 0 && respond != NULL) {
        respond(reply, reply_len, ctx);
    }
}

// Feed a single byte; used for local echo of keyboard input.
void terminal_feed_byte(terminal_t *term, uint8_t byte) {
    terminal_feed(term, &byte, 1);
}

// Return and clear the dirty flag. The UI task uses this to avoid redrawing an
// unchanged screen.
bool terminal_take_dirty(terminal_t *term) {
    if (term == NULL) {
        return false;
    }
    bool dirty  = term->dirty;
    term->dirty = false;
    return dirty;
}

// Move the scrollback view. Positive delta moves further back in history.
void terminal_scroll_view(terminal_t *term, int delta_lines) {
    if (term == NULL) {
        return;
    }
    xSemaphoreTake(term->lock, portMAX_DELAY);
    int offset = (int)term->view_offset + delta_lines;
    if (offset < 0) {
        offset = 0;
    }
    if (offset > term->hist_count) {
        offset = term->hist_count;
    }
    term->view_offset = (uint32_t)offset;
    term->follow      = offset == 0;  // Scrolling back pauses follow mode
    term->dirty       = true;
    xSemaphoreGive(term->lock);
}

// Jump back to the live screen.
void terminal_scroll_bottom(terminal_t *term) {
    if (term == NULL) {
        return;
    }
    xSemaphoreTake(term->lock, portMAX_DELAY);
    term->view_offset = 0;
    term->follow      = true;
    term->dirty       = true;
    xSemaphoreGive(term->lock);
}

// Enable or disable following new output.
void terminal_set_follow(terminal_t *term, bool follow) {
    if (term == NULL) {
        return;
    }
    xSemaphoreTake(term->lock, portMAX_DELAY);
    term->follow = follow;
    if (follow) {
        term->view_offset = 0;
    }
    term->dirty = true;
    xSemaphoreGive(term->lock);
}

// Return true when the view follows new output.
bool terminal_get_follow(const terminal_t *term) {
    return term == NULL ? false : term->follow;
}

// Return the current scrollback offset (0 = live).
uint32_t terminal_get_view_offset(const terminal_t *term) {
    return term == NULL ? 0 : term->view_offset;
}

// Return the configured grid width.
uint16_t terminal_get_cols(const terminal_t *term) {
    return term == NULL ? 0 : term->cols;
}

// Return the configured grid height.
uint16_t terminal_get_rows(const terminal_t *term) {
    return term == NULL ? 0 : term->rows;
}

// Install the callback used to answer device queries.
void terminal_set_responder(terminal_t *term, terminal_respond_fn respond, void *user_ctx) {
    if (term == NULL) {
        return;
    }
    xSemaphoreTake(term->lock, portMAX_DELAY);
    term->respond     = respond;
    term->respond_ctx = user_ctx;
    xSemaphoreGive(term->lock);
}


// Draw the visible terminal area. The grid is copied into a snapshot first so
// PAX drawing does not block the USB receive callback for long. The caller sets
// the clip rectangle, so the grid can never paint over the status bars.
void terminal_render(terminal_t *term, pax_buf_t *fb, float x, float y, float width, float height, float cell_w,
                     float cell_h, pax_font_t const *font, float font_size) {
    if (term == NULL || fb == NULL || font == NULL || cell_w <= 0 || cell_h <= 0) {
        return;
    }

    // The grid dimensions are authoritative: the cell metrics in main.c were
    // chosen from these exact values, so deriving rows from pixel division here
    // would only introduce off-by-one clipping and a misplaced cursor.
    int vis_cols = term->cols;
    int vis_rows = term->rows;
    if (vis_cols <= 0 || vis_rows <= 0) {
        return;
    }

    int      cursor_row = -1;
    int      cursor_col = -1;
    bool     show_cursor = false;
    pax_col_t blank_fg = TERM_COLOR_DEFAULT_FG;
    pax_col_t blank_bg = TERM_COLOR_DEFAULT_BG;

    xSemaphoreTake(term->lock, portMAX_DELAY);

    // Map the top visible row onto the virtual line space: history rows first,
    // then the live screen rows.
    int top_line = (int)term->hist_count - (int)term->view_offset;
    if (top_line < 0) {
        top_line = 0;
    }

    for (int row = 0; row < vis_rows; row++) {
        term_cell_t *dst = &term->snapshot[(size_t)row * term->cols];
        int          line = top_line + row;

        if (line < term->hist_count) {
            int index = (int)term->hist_next - (int)term->hist_count + line;
            index     = (index % TERM_SCROLLBACK_LINES + TERM_SCROLLBACK_LINES) % TERM_SCROLLBACK_LINES;
            memcpy(dst, &term->history[(size_t)index * term->cols], (size_t)term->cols * sizeof(term_cell_t));
        } else if (line - term->hist_count < term->rows) {
            int screen_row = line - term->hist_count;
            memcpy(dst, &term->screen[(size_t)screen_row * term->cols], (size_t)term->cols * sizeof(term_cell_t));
        } else {
            for (int col = 0; col < term->cols; col++) {
                dst[col].ch = ' ';
                dst[col].fg = blank_fg;
                dst[col].bg = blank_bg;
            }
        }
    }

    if (term->view_offset == 0 && term->cursor_visible && term->cursor_row < vis_rows && term->cursor_col < vis_cols) {
        cursor_row  = term->cursor_row;
        cursor_col  = term->cursor_col;
        show_cursor = true;
    }

    xSemaphoreGive(term->lock);

    // Fill the terminal area with the default background first.
    pax_simple_rect(fb, TERM_COLOR_DEFAULT_BG, x, y, width, height);

    char text[TERM_MAX_COLS + 1];
    for (int row = 0; row < vis_rows; row++) {
        term_cell_t *src   = &term->snapshot[(size_t)row * term->cols];
        float        row_y = y + (float)row * cell_h;

        int col = 0;
        while (col < vis_cols) {
            pax_col_t fg  = src[col].fg;
            pax_col_t bg  = src[col].bg;
            int       end = col + 1;
            while (end < vis_cols && src[end].fg == fg && src[end].bg == bg) {
                end++;
            }

            if (bg != TERM_COLOR_DEFAULT_BG) {
                pax_simple_rect(fb, bg, x + (float)col * cell_w, row_y, (float)(end - col) * cell_w, cell_h);
            }

            int len = 0;
            for (int i = col; i < end; i++) {
                uint8_t ch = src[i].ch;
                text[len++] = (ch >= 0x20 && ch < 0x7F) ? (char)ch : ' ';
            }
            text[len] = '\0';
            pax_draw_text(fb, fg, font, font_size, x + (float)col * cell_w, row_y, text);

            col = end;
        }
    }

    if (show_cursor) {
        term_cell_t *cell = &term->snapshot[(size_t)cursor_row * term->cols + cursor_col];
        float        cx   = x + (float)cursor_col * cell_w;
        float        cy   = y + (float)cursor_row * cell_h;
        char         ch   = (cell->ch >= 0x20 && cell->ch < 0x7F) ? (char)cell->ch : ' ';
        char         str[2] = {ch, '\0'};

        // Invert the cell by painting it in the foreground colour and drawing
        // the character in the background colour.
        pax_simple_rect(fb, cell->fg, cx, cy, cell_w, cell_h);
        pax_draw_text(fb, cell->bg, font, font_size, cx, cy, str);
    }
}

