// SPDX-License-Identifier: MIT
// Purpose: implementation of the USB-C console command channel and traffic log.
// Relation: declared in host_console.h; used by main.c and serial_port.c through
// the hooks and mirror functions. No USB-A access happens here.
#include "host_console.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "console";

#define CONSOLE_LINE_MAX 256
#define MIRROR_ITEM_MAX  192
#define MIRROR_QUEUE_LEN 24

typedef struct {
    char text[MIRROR_ITEM_MAX];
} mirror_item_t;

static host_console_hooks_t s_hooks;
static QueueHandle_t        s_mirror_queue;
static TaskHandle_t         s_console_task;
static bool                 s_started;

// Format one chunk of serial traffic as "RX 12: 48 65 ... |Hello|" and queue it
// for the console task. Inputs: direction label and payload. Output: none.
static void queue_traffic(const char *direction, const uint8_t *data, size_t len) {
    if (!s_started || s_mirror_queue == NULL || data == NULL || len == 0) {
        return;
    }

    size_t offset = 0;
    while (offset < len) {
        size_t chunk = len - offset;
        if (chunk > 32) {
            chunk = 32;
        }

        mirror_item_t item;
        int           pos = snprintf(item.text, sizeof(item.text), "%s %u:", direction, (unsigned)chunk);
        for (size_t i = 0; i < chunk && pos < (int)sizeof(item.text) - 4; i++) {
            pos += snprintf(&item.text[pos], sizeof(item.text) - (size_t)pos, " %02X", data[offset + i]);
        }
        if (pos < (int)sizeof(item.text) - 2) {
            item.text[pos++] = ' ';
            item.text[pos++] = '|';
        }
        for (size_t i = 0; i < chunk && pos < (int)sizeof(item.text) - 2; i++) {
            uint8_t byte     = data[offset + i];
            item.text[pos++] = (byte >= 0x20 && byte < 0x7F) ? (char)byte : '.';
        }
        if (pos < (int)sizeof(item.text) - 1) {
            item.text[pos++] = '|';
        }
        item.text[pos] = '\0';

        // Drop lines when the host is not reading fast enough; traffic itself
        // continues unaffected.
        xQueueSend(s_mirror_queue, &item, 0);
        offset += chunk;
    }
}

// Public wrapper for received traffic.
void host_console_mirror_rx(const uint8_t *data, size_t len) {
    queue_traffic("RX", data, len);
}

// Public wrapper for transmitted traffic.
void host_console_mirror_tx(const uint8_t *data, size_t len) {
    queue_traffic("TX", data, len);
}

// Parse a HEX: command payload ("0d0a" or "0d 0a"). Returns the number of bytes
// written to out, or 0 when the input is invalid.
static size_t parse_hex(const char *text, uint8_t *out, size_t out_size) {
    size_t count = 0;
    int    high  = -1;

    for (const char *p = text; *p != '\0' && count < out_size; p++) {
        if (*p == ' ' || *p == '\t') {
            continue;
        }
        int value;
        if (*p >= '0' && *p <= '9') {
            value = *p - '0';
        } else if (*p >= 'a' && *p <= 'f') {
            value = *p - 'a' + 10;
        } else if (*p >= 'A' && *p <= 'F') {
            value = *p - 'A' + 10;
        } else {
            return 0;
        }
        if (high < 0) {
            high = value;
        } else {
            out[count++] = (uint8_t)((high << 4) | value);
            high         = -1;
        }
    }
    return high < 0 ? count : 0;
}

// Handle one complete console line. Unknown lines are ignored so boot logs or
// stray keystrokes do not trigger serial traffic.
static void handle_line(const char *line) {
    if (strncmp(line, "TX:", 3) == 0) {
        const char *payload = line + 3;
        size_t      len     = strlen(payload);
        uint8_t     buffer[CONSOLE_LINE_MAX + 1];
        if (len > CONSOLE_LINE_MAX - 1) {
            len = CONSOLE_LINE_MAX - 1;
        }
        memcpy(buffer, payload, len);
        buffer[len++] = '\r';  // Consoles expect carriage return
        if (s_hooks.send_bytes != NULL) {
            s_hooks.send_bytes(buffer, len);
            printf("[console] TX:%s\n", payload);
        }
    } else if (strncmp(line, "HEX:", 4) == 0) {
        uint8_t buffer[CONSOLE_LINE_MAX / 2];
        size_t  len = parse_hex(line + 4, buffer, sizeof(buffer));
        if (len > 0 && s_hooks.send_bytes != NULL) {
            s_hooks.send_bytes(buffer, len);
            printf("[console] HEX sent %u bytes\n", (unsigned)len);
        } else {
            printf("[console] invalid HEX payload\n");
        }
    } else if (strcmp(line, "STATUS") == 0) {
        if (s_hooks.print_status != NULL) {
            s_hooks.print_status();
        }
    } else if (strncmp(line, "LINE:", 5) == 0) {
        unsigned baud = 0, data_bits = 0, parity = 0, stop_bits = 0;
        if (sscanf(line + 5, "%u %u %u %u", &baud, &data_bits, &parity, &stop_bits) == 4 &&
            s_hooks.set_line_settings != NULL) {
            s_hooks.set_line_settings(baud, (uint8_t)data_bits, (uint8_t)parity, (uint8_t)stop_bits);
        } else {
            printf("[console] usage: LINE:<baud> <bits> <parity 0-2> <stop 1-2>\n");
        }
    } else if (strncmp(line, "FONT:", 5) == 0) {
        unsigned family = 0, size = 0;
        if (sscanf(line + 5, "%u %u", &family, &size) == 2 && s_hooks.set_font != NULL) {
            s_hooks.set_font((uint8_t)family, (uint8_t)size);
        } else {
            printf("[console] usage: FONT:<family 0-1> <size>\n");
        }
    } else if (strcmp(line, "MENU") == 0) {
        if (s_hooks.toggle_menu != NULL) {
            s_hooks.toggle_menu();
        }
    } else if (strcmp(line, "QUIT") == 0) {
        if (s_hooks.quit != NULL) {
            s_hooks.quit();
        }
    }
}

// Console task: drains queued traffic lines and reads commands from the USB-C
// USB-Serial/JTAG console.
static void console_task(void *arg) {
    uint8_t buffer[64];
    char    line[CONSOLE_LINE_MAX];
    size_t  line_len = 0;

    printf("[console] ready: TX:<text>, HEX:<hex>, STATUS\n");

    while (true) {
        // Print up to eight queued traffic lines per loop to keep output fresh
        // without starving the command reader.
        mirror_item_t item;
        for (int i = 0; i < 8; i++) {
            if (xQueueReceive(s_mirror_queue, &item, 0) != pdTRUE) {
                break;
            }
            printf("%s\n", item.text);
        }

        int read = usb_serial_jtag_read_bytes(buffer, sizeof(buffer), pdMS_TO_TICKS(50));
        for (int i = 0; i < read; i++) {
            char c = (char)buffer[i];
            if (c == '\r') {
                continue;
            }
            if (c == '\n') {
                line[line_len] = '\0';
                if (line_len > 0) {
                    handle_line(line);
                }
                line_len = 0;
            } else if (line_len < sizeof(line) - 1) {
                line[line_len++] = c;
            } else {
                line_len = 0;  // Drop overlong lines and resync on newline
            }
        }
    }
}

// Start the console channel. The ESP-IDF console usually owns the USB-Serial/
// JTAG peripheral already; an ESP_ERR_INVALID_STATE from the driver install is
// therefore treated as success.
esp_err_t host_console_start(const host_console_hooks_t *hooks) {
    if (s_started) {
        return ESP_OK;
    }
    if (hooks == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    s_hooks        = *hooks;
    s_mirror_queue = xQueueCreate(MIRROR_QUEUE_LEN, sizeof(mirror_item_t));
    if (s_mirror_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }

    usb_serial_jtag_driver_config_t config = {
        .rx_buffer_size = 1024,
        .tx_buffer_size = 1024,
    };
    esp_err_t err = usb_serial_jtag_driver_install(&config);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "USB-Serial/JTAG driver install: %s", esp_err_to_name(err));
    }

    if (xTaskCreatePinnedToCore(console_task, "host_console", 4096, NULL, 2, &s_console_task, 0) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    s_started = true;
    return ESP_OK;
}

