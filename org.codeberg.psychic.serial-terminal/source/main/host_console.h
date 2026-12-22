// SPDX-License-Identifier: MIT
// Purpose: host-side validation channel over the USB-C USB-Serial/JTAG console.
// Relation: main.c installs hooks; serial_port.c/monitor callbacks feed mirror
// functions. It lets the host send bytes to the USB-A serial device and records
// RX/TX traffic in the console log without needing the Tanmatsu screen.
//
// Commands accepted on the USB-C console (one per line):
//   TX:<text>   send <text> plus CR to the serial device
//   HEX:<hex>   send raw bytes, for example HEX:0d0a
//   STATUS      print the current adapter status
//   LINE:<baud> <bits> <parity> <stop>  change line settings live
//   FONT:<family 0-1> <size>  change terminal font and rebuild the grid
//   MENU        open or close the settings overlay
//   QUIT        exit to the launcher
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct {
    // Write bytes to the USB-A serial adapter.
    void (*send_bytes)(const uint8_t *data, size_t len);
    // Print a status line to the console (used by the STATUS command).
    void (*print_status)(void);
    // Apply line settings (used by the LINE command). Parity is 0 none,
    // 1 odd, 2 even; stop bits is 1 or 2.
    void (*set_line_settings)(uint32_t baud, uint8_t data_bits, uint8_t parity, uint8_t stop_bits);
    // Change terminal font family (0 Sky Mono, 1 Roboto Mono) and size.
    void (*set_font)(uint8_t family, uint8_t size);
    // Open or close the settings overlay (used by the MENU command).
    void (*toggle_menu)(void);
    // Leave the app for the launcher (used by the QUIT command).
    void (*quit)(void);
} host_console_hooks_t;

// Start the console task. Returns ESP_OK even when the console driver was
// already installed by ESP-IDF.
esp_err_t host_console_start(const host_console_hooks_t *hooks);

// Queue received serial bytes for printing in the console log.
void host_console_mirror_rx(const uint8_t *data, size_t len);

// Queue transmitted serial bytes for printing in the console log.
void host_console_mirror_tx(const uint8_t *data, size_t len);
