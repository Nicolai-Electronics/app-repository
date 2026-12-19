// SPDX-License-Identifier: MIT
// Purpose: ANSI/VT100-style terminal buffer and renderer used by the serial app.
// Relation: serial_port.c feeds received bytes into terminal_feed(); main.c reads
// keyboard events and calls the input helpers; terminal_render() draws the grid
// into the PAX framebuffer created in main.c.
//
// Data flow:
//   USB serial RX -> serial_port data callback -> terminal_feed()
//   terminal_feed() parses control sequences and updates the character grid
//   main.c/UI task -> terminal_render() -> PAX framebuffer -> display
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pax_gfx.h"

// Largest grid the app will allocate. Actual size is chosen from display metrics.
#define TERM_MAX_COLS 128
#define TERM_MAX_ROWS 48

// Number of off-screen lines kept for PageUp/PageDown scrolling.
#define TERM_SCROLLBACK_LINES 300

// Renderer callback used to answer terminal queries (for example cursor position
// reports) by writing bytes back to the serial device.
typedef void (*terminal_respond_fn)(const char *data, size_t len, void *user_ctx);

typedef struct terminal terminal_t;

// Create a terminal with the given grid size. Returns NULL when memory is low.
terminal_t *terminal_create(uint16_t cols, uint16_t rows);

// Release all terminal memory.
void terminal_destroy(terminal_t *term);

// Reset parser, attributes and screen contents (scrollback is cleared too).
void terminal_reset(terminal_t *term);

// Clear the visible screen with the current colours, keeping scrollback and
// current text attributes.
void terminal_clear_screen(terminal_t *term);

// Feed raw bytes received from the serial device into the parser.
void terminal_feed(terminal_t *term, const uint8_t *data, size_t len);

// Feed a single byte (used for local echo of keyboard input).
void terminal_feed_byte(terminal_t *term, uint8_t byte);

// Returns true once after the visible content changed; clears the dirty flag.
bool terminal_take_dirty(terminal_t *term);

// Scroll the view backwards (positive delta) or forwards (negative delta).
// The live view is restored with terminal_scroll_bottom().
void terminal_scroll_view(terminal_t *term, int delta_lines);
void terminal_scroll_bottom(terminal_t *term);

// Enable or disable following the newest output. While enabled, incoming lines
// keep the view at the live screen. While disabled, the view stays anchored on
// the content the user is reading.
void terminal_set_follow(terminal_t *term, bool follow);

// Return true when the view follows new output.
bool terminal_get_follow(const terminal_t *term);

// Current scrollback offset: 0 means the live screen.
uint32_t terminal_get_view_offset(const terminal_t *term);

// Grid dimensions chosen at creation time.
uint16_t terminal_get_cols(const terminal_t *term);
uint16_t terminal_get_rows(const terminal_t *term);

// Install the callback used for terminal-generated replies.
void terminal_set_responder(terminal_t *term, terminal_respond_fn respond, void *user_ctx);

// Draw the visible grid into the framebuffer.
// x/y/width/height describe the terminal area in pixels; cell_w/cell_h are the
// monospace character cell; font/font_size must match those metrics.
void terminal_render(terminal_t *term, pax_buf_t *fb, float x, float y, float width, float height, float cell_w,
                     float cell_h, pax_font_t const *font, float font_size);
