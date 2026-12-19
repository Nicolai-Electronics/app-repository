// SPDX-License-Identifier: MIT
// Purpose: glyph bitmaps and PAX font definition for the terminal icon logos.
// Relation: declared in ui_icons.h; main.c uses terminal_icon_font to draw the
// command logo and the six colored key logos in the status-bar hints.
// Bitmap rows are packed LSB-first, the order PAX reads in sample_glyph().
#include "ui_icons.h"

// Command logo (⌘), U+2318, 12x11 pixels.
static const uint8_t icon_cmd_glyphs[] = {
    0x04, 0x02, 0x9A, 0x05, 0x92, 0x04, 0x92, 0x04, 0xFC, 0x03, 0x90, 0x00,
    0x90, 0x00, 0xFE, 0x07, 0x92, 0x04, 0x92, 0x04, 0x0C, 0x03,
};
static const pax_bmpv_t icon_cmd_dims[] = {{
    .draw_x = 0, .draw_y = 2, .draw_w = 12, .draw_h = 11, .index = 0, .measured_width = 15,
}};

// Key logos below are 13 px alpha masks derived from the launcher's
// fat/tanmatsu/icons/f1.png..f6.png artwork so the hints match the launcher.

// Red cross logo (✕), U+2715, launcher f1, 13x13 pixels.
static const uint8_t icon_x_glyphs[] = {
    0x03, 0x18, 0x07, 0x1C, 0x0E, 0x0E, 0x1C, 0x07, 0xB8, 0x03, 0xF0, 0x01,
    0xE0, 0x00, 0xF0, 0x01, 0xB8, 0x03, 0x1C, 0x07, 0x0E, 0x0E, 0x07, 0x1C,
    0x03, 0x18,
};
static const pax_bmpv_t icon_x_dims[] = {{
    .draw_x = 0, .draw_y = 1, .draw_w = 13, .draw_h = 13, .index = 0, .measured_width = 15,
}};

// Orange triangle logo (△), U+25B3, launcher f2, 13x12 pixels.
static const uint8_t icon_tri_glyphs[] = {
    0x40, 0x00, 0xE0, 0x00, 0xE0, 0x00, 0xB0, 0x01, 0x10, 0x01, 0x18, 0x03,
    0x08, 0x02, 0x0C, 0x06, 0x06, 0x0C, 0x06, 0x0C, 0xFF, 0x1F, 0xFF, 0x1F,
};
static const pax_bmpv_t icon_tri_dims[] = {{
    .draw_x = 0, .draw_y = 1, .draw_w = 13, .draw_h = 12, .index = 0, .measured_width = 15,
}};

// Yellow square logo (☐), U+2610, launcher f3, 13x13 pixels.
static const uint8_t icon_sq_glyphs[] = {
    0xFF, 0x1F, 0xFF, 0x1F, 0x03, 0x18, 0x03, 0x18, 0x03, 0x18, 0x03, 0x18,
    0x03, 0x18, 0x03, 0x18, 0x03, 0x18, 0x03, 0x18, 0x03, 0x18, 0xFF, 0x1F,
    0xFF, 0x1F,
};
static const pax_bmpv_t icon_sq_dims[] = {{
    .draw_x = 0, .draw_y = 1, .draw_w = 13, .draw_h = 13, .index = 0, .measured_width = 15,
}};

// Green circle logo (◯), U+25EF, launcher f4, 13x13 pixels.
static const uint8_t icon_circ_glyphs[] = {
    0xF8, 0x03, 0xFC, 0x07, 0x0E, 0x0E, 0x07, 0x1C, 0x03, 0x18, 0x03, 0x18,
    0x03, 0x18, 0x03, 0x18, 0x03, 0x18, 0x07, 0x1C, 0x0E, 0x0E, 0xFC, 0x07,
    0xF8, 0x03,
};
static const pax_bmpv_t icon_circ_dims[] = {{
    .draw_x = 0, .draw_y = 1, .draw_w = 13, .draw_h = 13, .index = 0, .measured_width = 15,
}};

// Blue cloud logo (☁), U+2601, launcher f5, 13x12 pixels.
static const uint8_t icon_cloud_glyphs[] = {
    0xE0, 0x00, 0xB8, 0x03, 0x08, 0x02, 0x08, 0x02, 0x0C, 0x06, 0x1E, 0x0F,
    0x02, 0x08, 0x03, 0x18, 0x01, 0x10, 0x43, 0x18, 0xE6, 0x0C, 0xBC, 0x07,
};
static const pax_bmpv_t icon_cloud_dims[] = {{
    .draw_x = 0, .draw_y = 1, .draw_w = 13, .draw_h = 12, .index = 0, .measured_width = 15,
}};

// Magenta diamond logo (◇), U+25C7, launcher f6, 13x13 pixels.
static const uint8_t icon_diam_glyphs[] = {
    0x40, 0x00, 0xE0, 0x00, 0xB0, 0x01, 0x18, 0x03, 0x0C, 0x06, 0x06, 0x0C,
    0x03, 0x18, 0x06, 0x0C, 0x0C, 0x06, 0x18, 0x03, 0xB0, 0x01, 0xE0, 0x00,
    0x40, 0x00,
};
static const pax_bmpv_t icon_diam_dims[] = {{
    .draw_x = 0, .draw_y = 1, .draw_w = 13, .draw_h = 13, .index = 0, .measured_width = 15,
}};

// Font ranges: one single-codepoint bitmap range per icon glyph.
static const pax_font_range_t terminal_icon_ranges[] = {
    {
        .type  = PAX_FONT_TYPE_BITMAP_VAR,
        .start = 0x2318,
        .end   = 0x2318,
        .bitmap_var =
            {
                .glyphs = icon_cmd_glyphs,
                .dims   = icon_cmd_dims,
                .height = 14,
                .bpp    = 1,
            },
    },
    {
        .type  = PAX_FONT_TYPE_BITMAP_VAR,
        .start = 0x2715,
        .end   = 0x2715,
        .bitmap_var =
            {
                .glyphs = icon_x_glyphs,
                .dims   = icon_x_dims,
                .height = 14,
                .bpp    = 1,
            },
    },
    {
        .type  = PAX_FONT_TYPE_BITMAP_VAR,
        .start = 0x25B3,
        .end   = 0x25B3,
        .bitmap_var =
            {
                .glyphs = icon_tri_glyphs,
                .dims   = icon_tri_dims,
                .height = 14,
                .bpp    = 1,
            },
    },
    {
        .type  = PAX_FONT_TYPE_BITMAP_VAR,
        .start = 0x2610,
        .end   = 0x2610,
        .bitmap_var =
            {
                .glyphs = icon_sq_glyphs,
                .dims   = icon_sq_dims,
                .height = 14,
                .bpp    = 1,
            },
    },
    {
        .type  = PAX_FONT_TYPE_BITMAP_VAR,
        .start = 0x25EF,
        .end   = 0x25EF,
        .bitmap_var =
            {
                .glyphs = icon_circ_glyphs,
                .dims   = icon_circ_dims,
                .height = 14,
                .bpp    = 1,
            },
    },
    {
        .type  = PAX_FONT_TYPE_BITMAP_VAR,
        .start = 0x2601,
        .end   = 0x2601,
        .bitmap_var =
            {
                .glyphs = icon_cloud_glyphs,
                .dims   = icon_cloud_dims,
                .height = 14,
                .bpp    = 1,
            },
    },
    {
        .type  = PAX_FONT_TYPE_BITMAP_VAR,
        .start = 0x25C7,
        .end   = 0x25C7,
        .bitmap_var =
            {
                .glyphs = icon_diam_glyphs,
                .dims   = icon_diam_dims,
                .height = 14,
                .bpp    = 1,
            },
    },
};

// Public font instance used by main.c for the hint logos.
pax_font_t const terminal_icon_font = {
    .name         = "Terminal icons",
    .n_ranges     = sizeof(terminal_icon_ranges) / sizeof(terminal_icon_ranges[0]),
    .ranges       = terminal_icon_ranges,
    .default_size = 14,
    .recommend_aa = false,
};
