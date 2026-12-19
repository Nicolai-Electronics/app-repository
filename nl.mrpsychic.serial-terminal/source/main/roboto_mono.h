// SPDX-License-Identifier: MIT
// Purpose: expose the Roboto Mono bitmap fonts for the terminal.
// Relation: implemented in roboto_mono.c; terminal_font.c selects one of these
// fonts for the configured font family and size.
#pragma once

#include <stdint.h>

#include "pax_fonts.h"

// Return the Roboto Mono font rendered for a supported pixel size (8, 12, 14,
// 20 or 24). Input: requested pixel size. Output: PAX font pointer.
pax_font_t const *roboto_mono_font_for_size(uint8_t size);
