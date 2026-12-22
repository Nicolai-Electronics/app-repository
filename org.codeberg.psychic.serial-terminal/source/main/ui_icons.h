// SPDX-License-Identifier: MIT
// Purpose: custom PAX icon font with the command logo and colored key logos.
// Relation: implemented in ui_icons.c; main.c draws the on-screen shortcut
// hints with this font because the Saira UI font has no glyphs for these
// symbols. Glyph codepoints are U+2318, U+2715, U+25B3, U+2610, U+25EF,
// U+2601 and U+25C7.
#pragma once

#include "pax_fonts.h"

// Font containing the extra UI icon glyphs. Draw it at size 14 so the 1bpp
// bitmaps stay pixel aligned.
extern pax_font_t const terminal_icon_font;
