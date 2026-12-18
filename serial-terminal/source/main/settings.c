// SPDX-License-Identifier: MIT
// Purpose: NVS persistence for the serial terminal user settings.
// Relation: declared in settings.h; main.c calls load/save, serial_port.c gets
// the line settings through main.c. NVS access happens only from app_main and
// the input handling task, so no extra locking is needed.
#include "settings.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "terminal_font.h"

static const char *TAG = "settings";

#define SETTINGS_NAMESPACE "serialterm"

// Fill the output structure with the factory defaults.
void app_settings_defaults(app_settings_t *out) {
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->baud        = 9600;
    out->data_bits   = 8;
    out->parity      = 0;
    out->stop_bits   = 1;
    out->font_family = TERMINAL_FONT_SKY_MONO;
    out->font_size   = 18;
    out->local_echo  = false;
    out->send_crlf   = false;
    out->follow_output = true;
}

// Validate a loaded value and fall back to the default when it is out of range.
static uint8_t valid_u8(uint8_t value, uint8_t fallback, uint8_t min, uint8_t max) {
    return (value >= min && value <= max) ? value : fallback;
}

// Return true when the value is one of the font sizes offered by either font.
static bool valid_font_size(uint8_t value) {
    return value == 8 || value == 9 || value == 12 || value == 14 || value == 15 || value == 18 || value == 20 ||
           value == 21 || value == 24 || value == 27;
}

// Load settings from NVS, ignoring missing keys.
bool app_settings_load(app_settings_t *out) {
    if (out == NULL) {
        return false;
    }
    app_settings_defaults(out);

    nvs_handle_t handle;
    esp_err_t    err = nvs_open(SETTINGS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No stored settings (%s), using defaults", esp_err_to_name(err));
        return false;
    }

    uint32_t baud = out->baud;
    nvs_get_u32(handle, "baud", &baud);
    if (baud >= 300 && baud <= 921600) {
        out->baud = baud;
    }

    uint8_t value = out->data_bits;
    nvs_get_u8(handle, "dbits", &value);
    out->data_bits = valid_u8(value, 8, 7, 8);

    value = out->parity;
    nvs_get_u8(handle, "parity", &value);
    out->parity = valid_u8(value, 0, 0, 2);

    value = out->stop_bits;
    nvs_get_u8(handle, "sbits", &value);
    out->stop_bits = valid_u8(value, 1, 1, 2);

    value = out->font_family;
    nvs_get_u8(handle, "font", &value);
    out->font_family = value < TERMINAL_FONT_COUNT ? value : TERMINAL_FONT_SKY_MONO;

    uint8_t font_size = 0;
    if (nvs_get_u8(handle, "fsize", &font_size) == ESP_OK && valid_font_size(font_size)) {
        out->font_size = font_size;
    } else {
        // Migrate the old three-step font_scale value (1 = 9px, 2 = 18px, 3 = 27px).
        uint8_t legacy_scale = 0;
        if (nvs_get_u8(handle, "fscale", &legacy_scale) == ESP_OK) {
            if (legacy_scale == 1) {
                out->font_size = 9;
            } else if (legacy_scale == 2) {
                out->font_size = 18;
            } else if (legacy_scale == 3) {
                out->font_size = 27;
            }
        }
    }
    out->font_size = terminal_font_nearest_size(out->font_family, out->font_size);

    value = out->local_echo ? 1 : 0;
    nvs_get_u8(handle, "echo", &value);
    out->local_echo = value != 0;

    value = out->send_crlf ? 1 : 0;
    nvs_get_u8(handle, "crlf", &value);
    out->send_crlf = value != 0;

    value = out->follow_output ? 1 : 0;
    nvs_get_u8(handle, "follow", &value);
    out->follow_output = value != 0;

    uint8_t stored_bits = 0;
    nvs_get_u8(handle, "dbits", &stored_bits);
    bool found = nvs_get_u32(handle, "baud", &baud) == ESP_OK || stored_bits != 0;
    nvs_close(handle);
    return found;
}

// Store the current settings; failures are logged because the app can continue
// with the values already applied at runtime.
void app_settings_save(const app_settings_t *settings) {
    if (settings == NULL) {
        return;
    }

    nvs_handle_t handle;
    esp_err_t    err = nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Opening NVS failed: %s", esp_err_to_name(err));
        return;
    }

    nvs_set_u32(handle, "baud", settings->baud);
    nvs_set_u8(handle, "dbits", settings->data_bits);
    nvs_set_u8(handle, "parity", settings->parity);
    nvs_set_u8(handle, "sbits", settings->stop_bits);
    nvs_set_u8(handle, "font", settings->font_family);
    nvs_set_u8(handle, "fsize", settings->font_size);
    nvs_set_u8(handle, "echo", settings->local_echo ? 1 : 0);
    nvs_set_u8(handle, "crlf", settings->send_crlf ? 1 : 0);
    nvs_set_u8(handle, "follow", settings->follow_output ? 1 : 0);

    err = nvs_commit(handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Saving settings failed: %s", esp_err_to_name(err));
    }
    nvs_close(handle);
}
