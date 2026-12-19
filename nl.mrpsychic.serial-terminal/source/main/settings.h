// SPDX-License-Identifier: MIT
// Purpose: persistent user settings for the serial terminal app.
// Relation: main.c loads settings at boot, edits them in the settings menu and
// passes the line settings to serial_port.c. Values are stored in NVS so the
// adapter configuration survives restarts and app updates.
#pragma once

#include <stdbool.h>
#include <stdint.h>

// Line and keyboard behaviour selected by the user.
typedef struct {
    uint32_t baud;       // Symbol rate, for example 9600
    uint8_t  data_bits;  // 7 or 8
    uint8_t  parity;     // 0 = none, 1 = odd, 2 = even
    uint8_t  stop_bits;  // 1 or 2
    uint8_t  font_family; // 0 = Sky Mono, 1 = Roboto Mono
    uint8_t  font_size;   // Font size in pixels for the selected family
    bool     local_echo;  // Mirror typed bytes on screen
    bool     send_crlf;  // Send LF after CR when Enter is pressed
    bool     follow_output; // Keep the view at the newest output
} app_settings_t;

// Fill the output structure with the factory defaults (9600-8-N-1, echo off,
// CR only). Input: output pointer. Output: none.
void app_settings_defaults(app_settings_t *out);

// Load settings from NVS. Missing or invalid values fall back to defaults.
// Input: output pointer. Output: true when stored values were found.
bool app_settings_load(app_settings_t *out);

// Store settings in NVS. Input: settings pointer. Output: none.
void app_settings_save(const app_settings_t *settings);
