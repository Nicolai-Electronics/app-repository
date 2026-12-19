// SPDX-License-Identifier: MIT
// Purpose: font family and size tables for the serial terminal.
// Relation: implemented in terminal_font.c; main.c uses it for menu values and
// terminal rendering, settings.c validates stored font values, ui_icons.c is
// unrelated (UI hint icon font).
#pragma once

#include <stdint.h>

#include "pax_fonts.h"

// Font families stored in settings.font_family.
#define TERMINAL_FONT_SKY_MONO    0
#define TERMINAL_FONT_ROBOTO_MONO 1
#define TERMINAL_FONT_COUNT       2

// Display name for the settings menu.
const char *terminal_font_name(uint8_t family);

// Number of pixel sizes offered for a family.
uint8_t terminal_font_size_count(uint8_t family);

// Pixel size at a menu index; returns 0 when out of range.
uint8_t terminal_font_size_at(uint8_t family, uint8_t index);

// Index of the supported size nearest to the given value.
uint8_t terminal_font_size_index(uint8_t family, uint8_t size);

// Supported size nearest to the given value.
uint8_t terminal_font_nearest_size(uint8_t family, uint8_t size);

// PAX font for the family and nearest supported size.
pax_font_t const *terminal_font_get(uint8_t family, uint8_t size);

// Line height in pixels used as the terminal cell height for the family and
// nearest supported size.
uint8_t terminal_font_line_height(uint8_t family, uint8_t size);
