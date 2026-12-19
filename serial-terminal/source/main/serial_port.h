// SPDX-License-Identifier: MIT
// Purpose: USB host and serial-adapter plumbing for the serial terminal.
// Relation: main.c starts this module and supplies a receive callback; terminal.c
// receives the bytes. FT232R adapters are handled by the Espressif FTDI VCP
// driver, CH340/CH341 adapters by the Espressif CH34x VCP driver, PL2303 adapters
// (ATEN UC232A and Prolific) use vendor control requests over the CDC-ACM host
// transport, and other CDC-ACM/dual-bulk adapters use the generic CDC-ACM host
// driver.
//
// Data flow:
//   USB-A port -> usb_host -> cdc_acm/ftdi driver -> serial_rx callback -> terminal
//   keyboard -> main.c -> serial_port_write() -> FTDI/CDC/PL2303 bulk OUT -> adapter TX
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef enum {
    SERIAL_DRIVER_NONE = 0,
    SERIAL_DRIVER_FTDI,
    SERIAL_DRIVER_CDC_ACM,
    SERIAL_DRIVER_PL2303,
    SERIAL_DRIVER_CH34X,
} serial_driver_t;

typedef struct {
    bool            connected;
    serial_driver_t driver;
    uint16_t        vid;
    uint16_t        pid;
    uint16_t        bcd_device;
    uint32_t        rx_bytes;
    uint32_t        tx_bytes;
    uint32_t        baud;
    uint8_t         data_bits;
    uint8_t         stop_bits;
    uint8_t         parity;
    esp_err_t       last_error;
} serial_status_t;

// Receive callback: called from the USB driver task with newly received bytes.
typedef void (*serial_rx_fn)(const uint8_t *data, size_t len, void *user_ctx);

// Start USB host, install the CDC-ACM/FTDI drivers and begin looking for an
// adapter on the USB-A port. Returns ESP_OK when the host stack started.
// Inputs: receive callback and its context. Output: ESP-IDF error code.
esp_err_t serial_port_start(serial_rx_fn rx_cb, void *user_ctx);

// Stop looking for devices and release the open adapter. Safe to call twice.
void serial_port_stop(void);

// Write bytes to the adapter. Blocks until the transfer completes or times out.
// Returns ESP_ERR_INVALID_STATE when no adapter is connected.
esp_err_t serial_port_write(const uint8_t *data, size_t len, uint32_t timeout_ms);

// Control the DTR and RTS modem lines of the open adapter.
esp_err_t serial_port_set_control(bool dtr, bool rts);

// Change the line settings at runtime. When an adapter is open the new coding
// is applied immediately; otherwise it is used for the next open.
// Inputs: baud rate, data bits (7/8), parity (0 none, 1 odd, 2 even) and stop
// bits (1/2). Output: ESP-IDF error code from the adapter when open.
esp_err_t serial_port_set_line_settings(uint32_t baud, uint8_t data_bits, uint8_t parity, uint8_t stop_bits);

// Read the configured line settings. Output pointers may be NULL.
void serial_port_get_line_settings(uint32_t *out_baud, uint8_t *out_data_bits, uint8_t *out_parity,
                                   uint8_t *out_stop_bits);

// Snapshot the current connection state and counters.
void serial_port_get_status(serial_status_t *out_status);

// Convenience wrapper around serial_port_get_status().connected.
bool serial_port_is_connected(void);
