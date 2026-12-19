// SPDX-License-Identifier: MIT
// Purpose: font family and pixel-size tables for the serial terminal.
// Relation: declared in terminal_font.h; selects the built-in Sky Mono font or
// the generated Roboto Mono fonts in roboto_mono.c.
#include "terminal_font.h"

#include <stddef.h>
#include <stdlib.h>

#include "roboto_mono.h"

// Sky Mono is a 7x9 bitmap font scaled by PAX to these line heights.
static const uint8_t sky_mono_sizes[] = {9, 12, 15, 18, 21, 24, 27};

// Roboto Mono is rasterised at these exact pixel sizes.
static const uint8_t roboto_mono_sizes[] = {8, 12, 14, 20, 24};

// Return the family's size table and count. Inputs: family. Output: table
// pointer and element count.
static const uint8_t *family_sizes(uint8_t family, uint8_t *count) {
    if (family == TERMINAL_FONT_ROBOTO_MONO) {
        *count = (uint8_t)(sizeof(roboto_mono_sizes) / sizeof(roboto_mono_sizes[0]));
        return roboto_mono_sizes;
    }
    *count = (uint8_t)(sizeof(sky_mono_sizes) / sizeof(sky_mono_sizes[0]));
    return sky_mono_sizes;
}

// Return the display name of a font family for the settings menu.
const char *terminal_font_name(uint8_t family) {
    return family == TERMINAL_FONT_ROBOTO_MONO ? "Roboto Mono" : "Sky Mono";
}

// Return how many pixel sizes the family offers.
uint8_t terminal_font_size_count(uint8_t family) {
    uint8_t count = 0;
    family_sizes(family, &count);
    return count;
}

// Return the pixel size at a menu index, or 0 when out of range.
uint8_t terminal_font_size_at(uint8_t family, uint8_t index) {
    uint8_t        count = 0;
    const uint8_t *sizes = family_sizes(family, &count);
    return index < count ? sizes[index] : 0;
}

// Find the index of the supported size nearest to size.
uint8_t terminal_font_size_index(uint8_t family, uint8_t size) {
    uint8_t        count = 0;
    const uint8_t *sizes = family_sizes(family, &count);
    uint8_t        best  = 0;
    int            best_diff = abs((int)sizes[0] - (int)size);
    for (uint8_t i = 1; i < count; i++) {
        int diff = abs((int)sizes[i] - (int)size);
        if (diff < best_diff) {
            best      = i;
            best_diff = diff;
        }
    }
    return best;
}

// Return the supported size nearest to size.
uint8_t terminal_font_nearest_size(uint8_t family, uint8_t size) {
    uint8_t        count = 0;
    const uint8_t *sizes = family_sizes(family, &count);
    if (count == 0) {
        return size;
    }
    return sizes[terminal_font_size_index(family, size)];
}

// Return the PAX font pointer for a family and size.
pax_font_t const *terminal_font_get(uint8_t family, uint8_t size) {
    if (family == TERMINAL_FONT_ROBOTO_MONO) {
        return roboto_mono_font_for_size(terminal_font_nearest_size(family, size));
    }
    return pax_font_sky_mono;
}

// Return the line height in pixels used as the terminal cell height.
uint8_t terminal_font_line_height(uint8_t family, uint8_t size) {
    uint8_t           actual = terminal_font_nearest_size(family, size);
    pax_font_t const *font   = terminal_font_get(family, actual);
    if (font == NULL || font->n_ranges == 0 || font->default_size == 0) {
        return actual;
    }
    pax_font_range_t const *range = &font->ranges[0];
    uint8_t                 base  = range->type == PAX_FONT_TYPE_BITMAP_MONO ? range->bitmap_mono.height
                                                                              : range->bitmap_var.height;
    float                   scale = (float)actual / (float)font->default_size;
    int                     px    = (int)((float)base * scale + 0.5f);
    return px > 0 ? (uint8_t)px : actual;
}
