// SPDX-License-Identifier: MIT
// Purpose: entry point and user interface of the Tanmatsu serial terminal.
// Relation: creates the PAX framebuffer, terminal (terminal.c), USB serial layer
// (serial_port.c) and console command channel (host_console.c). Keyboard events
// are translated to serial bytes here; received bytes are rendered by terminal.c.
//
// Controls (⌘ is the SUPER key, followed by the matching colored key logo):
//   ⌘+ESC (quit to launcher, deliberate, avoids accidental quit)
//   ⌘+✕ (F1) clear screen          ⌘+△ (F2) reset terminal
//   ⌘+☐ (F3) open/close settings   ⌘+◯ (F4) page up
//   ⌘+☁ (F5) page down             ⌘+◇ (F6) follow output on/off
// F1-F6 only act together with ⌘; SUPER alone has no action.
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "host_console.h"
#include "nvs_flash.h"
#include "pax_fonts.h"
#include "pax_gfx.h"
#include "pax_text.h"
#include "serial_port.h"
#include "settings.h"
#include "terminal.h"
#include "terminal_font.h"
#include "ui_icons.h"

static const char *TAG = "terminal";

#define COLOR_BG        0xFF0B0F14u
#define COLOR_BAR       0xFF11161Fu
#define COLOR_BAR_LINE  0xFF2A313Cu
#define COLOR_TEXT      0xFFE6E6E6u
#define COLOR_MUTED     0xFF8A93A3u
#define COLOR_GOOD      0xFF36D399u
#define COLOR_BAD       0xFFE5493Fu
#define COLOR_WARN      0xFFE0A030u
#define COLOR_HINT      0xFFD6DEE8u
#define COLOR_KEY_RED   0xFFE5484Du
#define COLOR_KEY_ORANGE 0xFFF0883Eu
#define COLOR_KEY_YELLOW 0xFFF2C94Cu
#define COLOR_KEY_GREEN 0xFF4CC38Au
#define COLOR_KEY_BLUE  0xFF4EA8F5u
#define COLOR_KEY_MAGENTA 0xFFD65DB1u
#define COLOR_ACCENT    0xFF3FA7F5u

#define TOP_BAR_HEIGHT    30
#define BOTTOM_BAR_HEIGHT 46

// Settings menu rows, in display order.
#define SETTINGS_ROW_COUNT 8

// Baud rates offered by the settings menu. The adapter accepts any value in
// range, but a fixed list keeps the menu simple to operate with arrow keys.
static const uint32_t baud_presets[] = {300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400};
#define BAUD_PRESET_COUNT (sizeof(baud_presets) / sizeof(baud_presets[0]))

static pax_buf_t fb;
static bool      fb_ready;

static size_t                     display_h_res;
static size_t                     display_v_res;
static bsp_display_color_format_t display_color_format;
static bsp_display_endianness_t   display_data_endian;

static QueueHandle_t input_event_queue;
static terminal_t   *term;
// Protects the terminal pointer while the USB receive callback uses it and
// while the UI task swaps in a rebuilt terminal.
static SemaphoreHandle_t term_lock;

static float cell_w;
static float cell_h;
static float font_size;
static float term_x = 4;
static float term_y = TOP_BAR_HEIGHT + 2;
static float term_width;
static float term_height;

static app_settings_t settings;

static bool          settings_open;
static int           settings_row;
static volatile bool ui_dirty;
// Set while the terminal object is being rebuilt after a font change, so the
// UI task and the USB receive callback leave the old object alone.
static volatile bool term_busy;
// Set by the input or console task to ask the UI task to rebuild the terminal.
static volatile bool font_rebuild_requested;

// Forward declarations for helpers used by the input handlers further below.
static void exit_to_launcher(void);
static void open_settings(void);
static void close_settings(void);
static void adjust_setting(int delta);
static void choose_terminal_metrics(uint16_t *out_cols, uint16_t *out_rows);
static void rebuild_terminal_for_font(void);
static void perform_terminal_rebuild(void);

// Draw one line of text right-aligned at the given baseline.
// Inputs: framebuffer, colour, font, size, right edge and text.
static void draw_text_right(pax_buf_t *buffer, pax_col_t color, pax_font_t const *font, float size, float right,
                            float y, const char *text) {
    pax_vec2f extent = pax_text_size(font, size, text);
    pax_draw_text(buffer, color, font, size, right - extent.x, y, text);
}

// Append one run of normal 14 px hint text at the cursor and advance it.
// Inputs: framebuffer, cursor x position, y position, colour and text.
// Output: x is advanced by the rendered text width.
static void draw_hint_text(pax_buf_t *fb, float *x, float y, pax_col_t color, const char *text) {
    pax_draw_text(fb, color, pax_font_saira_regular, 14, *x, y, text);
    *x += pax_text_size(pax_font_saira_regular, 14, text).x;
}

// Append one icon glyph from the custom icon font at the hint cursor.
// Inputs: framebuffer, cursor x position, y position, colour and UTF-8 symbol.
// Output: x is advanced by the icon's measured width.
static void draw_hint_icon(pax_buf_t *fb, float *x, float y, pax_col_t color, const char *symbol) {
    pax_draw_text(fb, color, &terminal_icon_font, 14, *x, y, symbol);
    *x += pax_text_size(&terminal_icon_font, 14, symbol).x;
}

// Draw the "⌘+" prefix used by every colored-key shortcut hint.
// Inputs: framebuffer, cursor x position, y position and text colour.
// Output: x is advanced past the command logo and plus sign.
static void draw_hint_command(pax_buf_t *fb, float *x, float y, pax_col_t color) {
    draw_hint_icon(fb, x, y, color, "⌘");
    draw_hint_text(fb, x, y, color, "+");
}

// Print the current serial status to the USB-C console. Used by the STATUS
// command and by the on-screen status bar.
static void print_serial_status(void) {
    serial_status_t status;
    serial_port_get_status(&status);
    const char *driver = status.driver == SERIAL_DRIVER_FTDI      ? "ftdi"
                         : status.driver == SERIAL_DRIVER_PL2303    ? "pl2303"
                         : status.driver == SERIAL_DRIVER_CH34X    ? "ch34x"
                         : status.driver == SERIAL_DRIVER_CDC_ACM ? "cdc-acm"
                                                                   : "none";
    printf("[status] connected=%d driver=%s vidpid=%04" PRIX16 ":%04" PRIX16 " bcd=%04" PRIX16
           " baud=%" PRIu32 " %u-%c-%u rx=%" PRIu32 " tx=%" PRIu32 " last_error=%s\n",
           status.connected, driver, status.vid, status.pid, status.bcd_device, status.baud,
           (unsigned)status.data_bits,
           status.parity == 1 ? 'O' : status.parity == 2 ? 'E' : 'N', (unsigned)status.stop_bits, status.rx_bytes,
           status.tx_bytes, esp_err_to_name(status.last_error));
}

// Send bytes to the USB-A adapter and mirror them into the console log.
static void serial_send(const uint8_t *data, size_t len) {
    host_console_mirror_tx(data, len);
    esp_err_t err = serial_port_write(data, len, 1000);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "Serial write failed: %s", esp_err_to_name(err));
    }
}

// Receive callback installed in serial_port.c: update the terminal and the
// console traffic log. term_lock keeps the terminal alive while the callback
// feeds bytes and prevents the UI task from destroying it mid-feed.
static void on_serial_rx(const uint8_t *data, size_t len, void *user_ctx) {
    if (term_lock != NULL) {
        xSemaphoreTake(term_lock, portMAX_DELAY);
    }
    terminal_t *current = term;
    if (current != NULL && !term_busy) {
        terminal_feed(current, data, len);
    }
    if (term_lock != NULL) {
        xSemaphoreGive(term_lock);
    }
    host_console_mirror_rx(data, len);
}

// Terminal reply callback (cursor position reports, etc.).
static void on_terminal_respond(const char *data, size_t len, void *user_ctx) {
    serial_send((const uint8_t *)data, len);
}

// Return the parity letter shown in status text and console output.
static char parity_letter(uint8_t parity) {
    if (parity == 1) {
        return 'O';
    }
    if (parity == 2) {
        return 'E';
    }
    return 'N';
}

// Draw the top and bottom status bars. Uses oriented framebuffer dimensions so
// the bars follow the BSP rotation instead of the raw panel size.
static void draw_status_bars(const serial_status_t *status) {
    if (!fb_ready) {
        return;
    }

    float width  = pax_buf_get_widthf(&fb);
    float height = pax_buf_get_heightf(&fb);

    pax_simple_rect(&fb, COLOR_BAR, 0, 0, width, TOP_BAR_HEIGHT);
    pax_simple_rect(&fb, COLOR_BAR_LINE, 0, TOP_BAR_HEIGHT - 1, width, 1);
    pax_simple_rect(&fb, COLOR_BAR, 0, height - BOTTOM_BAR_HEIGHT, width, BOTTOM_BAR_HEIGHT);
    pax_simple_rect(&fb, COLOR_BAR_LINE, 0, height - BOTTOM_BAR_HEIGHT, width, 1);

    pax_draw_text(&fb, COLOR_TEXT, pax_font_saira_condensed, 18, 10, 5, "Serial terminal");

    char info[96];
    if (status->connected) {
        const char *driver = status->driver == SERIAL_DRIVER_FTDI    ? "FT232R"
                             : status->driver == SERIAL_DRIVER_PL2303 ? "PL2303"
                             : status->driver == SERIAL_DRIVER_CH34X  ? "CH34x"
                                                                      : "CDC-ACM";
        snprintf(info, sizeof(info), "%s %04" PRIX16 ":%04" PRIX16 "   %" PRIu32 " %u%c%u   DTR RTS", driver,
                 status->vid, status->pid, status->baud, (unsigned)status->data_bits, parity_letter(status->parity),
                 (unsigned)status->stop_bits);
        pax_draw_text(&fb, COLOR_GOOD, pax_font_saira_regular, 14, 160, 9, info);
    } else {
        snprintf(info, sizeof(info), "No adapter - %" PRIu32 " %u%c%u", settings.baud, (unsigned)settings.data_bits,
                 parity_letter(settings.parity), (unsigned)settings.stop_bits);
        pax_draw_text(&fb, COLOR_WARN, pax_font_saira_regular, 14, 160, 9, info);
    }

    char counters[64];
    snprintf(counters, sizeof(counters), "RX %" PRIu32 "  TX %" PRIu32, status->rx_bytes, status->tx_bytes);
    draw_text_right(&fb, 0xFFC9D1DC, pax_font_saira_regular, 13, width - 10, 10, counters);

    // Single 14 px hint line in keyboard order: ESC first, then F1-F6 logos.
    float hints_y = height - BOTTOM_BAR_HEIGHT + (BOTTOM_BAR_HEIGHT - 14.0f) * 0.5f;
    float x       = 10;

    draw_hint_command(&fb, &x, hints_y, COLOR_HINT);
    draw_hint_text(&fb, &x, hints_y, COLOR_HINT, "ESC quit   ");

    draw_hint_command(&fb, &x, hints_y, COLOR_HINT);
    draw_hint_icon(&fb, &x, hints_y, COLOR_KEY_RED, "✕");
    draw_hint_text(&fb, &x, hints_y, COLOR_HINT, " clear   ");

    draw_hint_command(&fb, &x, hints_y, COLOR_HINT);
    draw_hint_icon(&fb, &x, hints_y, COLOR_KEY_ORANGE, "△");
    draw_hint_text(&fb, &x, hints_y, COLOR_HINT, " reset   ");

    draw_hint_command(&fb, &x, hints_y, COLOR_HINT);
    draw_hint_icon(&fb, &x, hints_y, COLOR_KEY_YELLOW, "☐");
    draw_hint_text(&fb, &x, hints_y, COLOR_HINT, " settings   ");

    draw_hint_command(&fb, &x, hints_y, COLOR_HINT);
    draw_hint_icon(&fb, &x, hints_y, COLOR_KEY_GREEN, "◯");
    draw_hint_text(&fb, &x, hints_y, COLOR_HINT, "/");
    draw_hint_icon(&fb, &x, hints_y, COLOR_KEY_BLUE, "☁");
    draw_hint_text(&fb, &x, hints_y, COLOR_HINT, " scroll   ");

    draw_hint_command(&fb, &x, hints_y, COLOR_HINT);
    draw_hint_icon(&fb, &x, hints_y, COLOR_KEY_MAGENTA, "◇");
    char follow_hint[32];
    snprintf(follow_hint, sizeof(follow_hint), " follow:%s",
             (!term_busy && term != NULL && terminal_get_follow(term)) ? "on" : "off");
    draw_hint_text(&fb, &x, hints_y, COLOR_HINT, follow_hint);

    uint32_t view = (!term_busy && term != NULL) ? terminal_get_view_offset(term) : 0;
    if (view > 0) {
        char scroll[48];
        snprintf(scroll, sizeof(scroll), "SCROLL -%" PRIu32, view);
        draw_text_right(&fb, COLOR_ACCENT, pax_font_saira_regular, 14, width - 10, hints_y, scroll);
    }
}

// Blit the PAX framebuffer to the display.
static void blit(void) {
    if (!fb_ready) {
        return;
    }
    esp_err_t err = bsp_display_blit(0, 0, display_h_res, display_v_res, pax_buf_get_pixels(&fb));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Display blit failed: %s", esp_err_to_name(err));
    }
}

// Human-readable labels for the settings rows, in display order.
static const char *const settings_labels[SETTINGS_ROW_COUNT] = {"Baud rate", "Data bits", "Parity", "Stop bits",
                                                                "Font", "Font size", "Local echo", "Line ending"};

// Format the value of one settings row into out.
static void format_settings_value(int row, char *out, size_t len) {
    switch (row) {
        case 0:
            snprintf(out, len, "%" PRIu32, settings.baud);
            break;
        case 1:
            snprintf(out, len, "%u", (unsigned)settings.data_bits);
            break;
        case 2:
            snprintf(out, len, "%s", settings.parity == 1 ? "Odd" : settings.parity == 2 ? "Even" : "None");
            break;
        case 3:
            snprintf(out, len, "%u", (unsigned)settings.stop_bits);
            break;
        case 4:
            snprintf(out, len, "%s", terminal_font_name(settings.font_family));
            break;
        case 5:
            snprintf(out, len, "%u", (unsigned)settings.font_size);
            break;
        case 6:
            snprintf(out, len, "%s", settings.local_echo ? "On" : "Off");
            break;
        case 7:
            snprintf(out, len, "%s", settings.send_crlf ? "CRLF" : "CR");
            break;
        default:
            out[0] = '\0';
            break;
    }
}

// Push the selected line settings to the USB serial layer.
static void apply_line_settings(void) {
    esp_err_t err = serial_port_set_line_settings(settings.baud, settings.data_bits, settings.parity, settings.stop_bits);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "Applying line settings failed: %s", esp_err_to_name(err));
    }
}

// Apply line settings entered on the USB-C console (LINE command), persist them
// and refresh the status bars. Inputs: baud, data bits, parity (0 none, 1 odd,
// 2 even) and stop bits (1 or 2). Output: none, prints the result to console.
static void console_set_line_settings(uint32_t baud, uint8_t data_bits, uint8_t parity, uint8_t stop_bits) {
    esp_err_t err = serial_port_set_line_settings(baud, data_bits, parity, stop_bits);
    if (err != ESP_OK) {
        printf("[console] invalid line settings: %s\n", esp_err_to_name(err));
        return;
    }
    settings.baud      = baud;
    settings.data_bits = data_bits;
    settings.parity    = parity;
    settings.stop_bits = stop_bits;
    app_settings_save(&settings);
    ui_dirty = true;
    printf("[console] line %" PRIu32 " %u %u %u\n", baud, (unsigned)data_bits, (unsigned)parity,
           (unsigned)stop_bits);
}

// Change the terminal font from the USB-C console (FONT command) and rebuild
// the terminal grid. Inputs: family (0 Sky Mono, 1 Roboto Mono) and requested
// size. Output: none, prints the applied font to the console.
static void console_set_font(uint8_t family, uint8_t size) {
    if (family >= TERMINAL_FONT_COUNT) {
        printf("[console] invalid font family %u\n", (unsigned)family);
        return;
    }
    settings.font_family = family;
    settings.font_size   = terminal_font_nearest_size(family, size);
    app_settings_save(&settings);
    rebuild_terminal_for_font();
    ui_dirty = true;
    printf("[console] font %s %u\n", terminal_font_name(settings.font_family), (unsigned)settings.font_size);
}

// Open or close the settings overlay from the USB-C console (MENU command).
// Inputs: none. Output: none, updates the overlay state and requests a redraw.
static void console_toggle_menu(void) {
    if (settings_open) {
        close_settings();
    } else {
        open_settings();
    }
}

// Exit to the launcher from the USB-C console QUIT command. Inputs: none.
// Output: none; the device restarts to the launcher and this function does not
// return.
static void console_quit(void) {
    exit_to_launcher();
}

// Open the settings overlay.
static void open_settings(void) {
    settings_open = true;
    settings_row  = 0;
    ui_dirty      = true;
}

// Close the overlay and persist the values changed in it.
static void close_settings(void) {
    if (!settings_open) {
        return;
    }
    settings_open = false;
    apply_line_settings();
    app_settings_save(&settings);
    ui_dirty = true;
}

// Find the preset index closest to the current baud rate.
static int baud_preset_index(uint32_t baud) {
    int best = 0;
    for (size_t i = 1; i < BAUD_PRESET_COUNT; i++) {
        uint32_t best_diff = baud > baud_presets[best] ? baud - baud_presets[best] : baud_presets[best] - baud;
        uint32_t diff      = baud > baud_presets[i] ? baud - baud_presets[i] : baud_presets[i] - baud;
        if (diff < best_diff) {
            best = (int)i;
        }
    }
    return best;
}

// Change the selected row by one step. Positive delta moves forward; toggles
// ignore the direction. Changes apply immediately and are stored in NVS.
static void adjust_setting(int delta) {
    bool font_changed = false;

    switch (settings_row) {
        case 0: {
            int index = baud_preset_index(settings.baud) + (delta > 0 ? 1 : -1);
            if (index < 0) {
                index = 0;
            }
            if (index >= (int)BAUD_PRESET_COUNT) {
                index = (int)BAUD_PRESET_COUNT - 1;
            }
            settings.baud = baud_presets[index];
            break;
        }
        case 1:
            settings.data_bits = settings.data_bits == 8 ? 7 : 8;
            break;
        case 2: {
            int parity = (int)settings.parity + (delta > 0 ? 1 : -1);
            if (parity < 0) {
                parity = 2;
            }
            if (parity > 2) {
                parity = 0;
            }
            settings.parity = (uint8_t)parity;
            break;
        }
        case 3:
            settings.stop_bits = settings.stop_bits == 2 ? 1 : 2;
            break;
        case 4:
            settings.font_family = settings.font_family == TERMINAL_FONT_SKY_MONO ? TERMINAL_FONT_ROBOTO_MONO
                                                                                  : TERMINAL_FONT_SKY_MONO;
            settings.font_size   = terminal_font_nearest_size(settings.font_family, settings.font_size);
            font_changed         = true;
            break;
        case 5: {
            int     index = (int)terminal_font_size_index(settings.font_family, settings.font_size) + (delta > 0 ? 1 : -1);
            uint8_t count = terminal_font_size_count(settings.font_family);
            if (index < 0) {
                index = 0;
            }
            if (index >= (int)count) {
                index = (int)count - 1;
            }
            settings.font_size = terminal_font_size_at(settings.font_family, (uint8_t)index);
            font_changed       = true;
            break;
        }
        case 6:
            settings.local_echo = !settings.local_echo;
            break;
        case 7:
            settings.send_crlf = !settings.send_crlf;
            break;
        default:
            break;
    }

    if (font_changed) {
        rebuild_terminal_for_font();
    }
    apply_line_settings();
    app_settings_save(&settings);
    ui_dirty = true;
}

// Draw the settings overlay on top of the terminal.
static void draw_settings_menu(void) {
    if (!fb_ready) {
        return;
    }

    float        width   = pax_buf_get_widthf(&fb);
    float        height  = pax_buf_get_heightf(&fb);
    const float  row_h   = 34;
    float        panel_w = 520;
    if (panel_w > width - 40) {
        panel_w = width - 40;
    }
    float panel_h = 64 + SETTINGS_ROW_COUNT * row_h + 42;
    float x       = (width - panel_w) * 0.5f;
    float y       = (height - panel_h) * 0.5f;

    pax_simple_rect(&fb, 0xFF0D1218, x, y, panel_w, panel_h);
    pax_simple_rect(&fb, COLOR_ACCENT, x, y, panel_w, 3);
    pax_draw_text(&fb, 0xFFF2F6FB, pax_font_saira_condensed, 26, x + 18, y + 12, "Serial settings");

    for (int i = 0; i < SETTINGS_ROW_COUNT; i++) {
        float row_y    = y + 58 + (float)i * row_h;
        bool  selected = i == settings_row;
        if (selected) {
            pax_simple_rect(&fb, 0xFF1F4E79, x + 10, row_y - 2, panel_w - 20, row_h - 4);
        }
        pax_draw_text(&fb, selected ? 0xFFFFFFFF : 0xFFD3DBE6, pax_font_saira_regular, 16, x + 20, row_y + 4,
                      settings_labels[i]);

        char value[16];
        format_settings_value(i, value, sizeof(value));
        draw_text_right(&fb, selected ? 0xFFFFFFFF : 0xFFB8E6C9, pax_font_saira_regular, 16, x + panel_w - 20,
                        row_y + 4, value);
    }

    float footer_x = x + 18;
    float footer_y = y + panel_h - 28;
    draw_hint_text(&fb, &footer_x, footer_y, 0xFFC9D1DC, "UP/DOWN select   LEFT/RIGHT change   ESC or ");
    draw_hint_command(&fb, &footer_x, footer_y, 0xFFC9D1DC);
    draw_hint_icon(&fb, &footer_x, footer_y, COLOR_KEY_YELLOW, "☐");
    draw_hint_text(&fb, &footer_x, footer_y, 0xFFC9D1DC, " closes");
}

// UI task: redraw the terminal and status bars when something changed.
static void ui_task(void *arg) {
    bool     last_connected = false;
    uint32_t last_rx        = 0;
    uint32_t last_tx        = 0;

    while (true) {
        // Rebuild the terminal here, in the task that also renders it, so a
        // font change never swaps the terminal while a frame is being drawn.
        if (font_rebuild_requested) {
            font_rebuild_requested = false;
            perform_terminal_rebuild();
        }

        serial_status_t status;
        serial_port_get_status(&status);

        bool changed;
        if (term_busy || settings_open) {
            // The terminal is not drawn while the menu is open; only the
            // overlay needs a redraw.
            changed = ui_dirty;
        } else {
            changed = terminal_take_dirty(term) || ui_dirty || status.connected != last_connected ||
                      status.rx_bytes != last_rx || status.tx_bytes != last_tx;
        }
        ui_dirty = false;

        if (changed) {
            last_connected = status.connected;
            last_rx        = status.rx_bytes;
            last_tx        = status.tx_bytes;

            if (fb_ready) {
                pax_background(&fb, COLOR_BG);

                if (!settings_open && !term_busy && term != NULL) {
                    // Restrict the terminal grid to its own rectangle, so a rounding
                    // error in the cell metrics can never paint over the status bars.
                    pax_clip(&fb, (int)term_x, (int)term_y, (int)term_width + 1, (int)term_height + 1);
                    terminal_render(term, &fb, term_x, term_y, term_width, term_height, cell_w, cell_h,
                                    terminal_font_get(settings.font_family, settings.font_size), font_size);
                    pax_clip(&fb, 0, 0, (int)pax_buf_get_widthf(&fb), (int)pax_buf_get_heightf(&fb));
                }

                draw_status_bars(&status);
                if (settings_open) {
                    draw_settings_menu();
                }
                blit();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}


// Send a single byte to the adapter.
static void send_byte(uint8_t byte) {
    serial_send(&byte, 1);
}

// Send a three-byte ANSI escape sequence such as ESC [ A.
static void send_escape(char final_byte) {
    uint8_t sequence[3] = {0x1B, '[', (uint8_t)final_byte};
    serial_send(sequence, sizeof(sequence));
}

// Send the character currently typed, applying Ctrl-letter translation.
// ⌘ combinations are consumed and never reach the remote.
static void handle_keyboard_event(const bsp_input_event_args_keyboard_t *event) {
    if (settings_open) {
        return;  // The settings overlay owns the keyboard while it is open.
    }

    char     ascii     = event->ascii;
    uint32_t modifiers = event->modifiers;

    if (modifiers & BSP_INPUT_MODIFIER_SUPER) {
        if (ascii == 0x1B) {
            exit_to_launcher();  // ⌘+ESC: deliberate quit
        }
        return;
    }

    uint8_t bytes[4];
    size_t  count = 0;

    if (ascii == '\b') {
        bytes[count++] = 0x7F;  // DEL is the usual terminal backspace
    } else if (ascii == '\r' || ascii == '\n') {
        bytes[count++] = 0x0D;
        if (settings.send_crlf) {
            bytes[count++] = 0x0A;
        }
    } else if (ascii == '\t') {
        bytes[count++] = 0x09;
    } else if (modifiers & BSP_INPUT_MODIFIER_CTRL) {
        int control = -1;
        if (ascii >= 'a' && ascii <= 'z') {
            control = ascii - 'a' + 1;
        } else if (ascii >= 'A' && ascii <= 'Z') {
            control = ascii - 'A' + 1;
        } else if (ascii == '[') {
            control = 0x1B;
        } else if (ascii == '\\') {
            control = 0x1C;
        } else if (ascii == ']') {
            control = 0x1D;
        } else if (ascii == '^') {
            control = 0x1E;
        } else if (ascii == '_') {
            control = 0x1F;
        } else if (ascii == '@') {
            control = 0x00;
        }
        if (control >= 0) {
            bytes[count++] = (uint8_t)control;
        }
    } else if ((unsigned char)ascii >= 0x20 && (unsigned char)ascii < 0x7F) {
        bytes[count++] = (uint8_t)ascii;
    }

    if (count == 0) {
        return;
    }

    serial_send(bytes, count);

    // Local echo is off by default, matching minicom: the remote console usually
    // echoes input already. When enabled, mirror printable input on screen.
    if (settings.local_echo && term != NULL) {
        if (bytes[0] == 0x7F) {
            const uint8_t erase[3] = {'\b', ' ', '\b'};
            terminal_feed(term, erase, sizeof(erase));
        } else if (bytes[0] == 0x0D) {
            terminal_feed(term, (const uint8_t *)"\r\n", 2);
        } else if (bytes[0] >= 0x20 || bytes[0] == 0x09) {
            terminal_feed(term, bytes, count);
        }
    }
}

// Return to the launcher after releasing the adapter. The device restarts, so
// this function does not return.
static void exit_to_launcher(void) {
    app_settings_save(&settings);
    serial_port_set_control(false, false);
    serial_port_stop();
    bsp_device_restart_to_launcher();
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// Handle navigation keys. While the settings overlay is open the arrows edit
// settings; otherwise they operate the terminal.
static void handle_navigation_event(const bsp_input_event_args_navigation_t *event) {
    if (!event->state) {
        return;
    }

    if (settings_open) {
        switch (event->key) {
            case BSP_INPUT_NAVIGATION_KEY_UP:
                settings_row = (settings_row + SETTINGS_ROW_COUNT - 1) % SETTINGS_ROW_COUNT;
                ui_dirty     = true;
                break;
            case BSP_INPUT_NAVIGATION_KEY_DOWN:
                settings_row = (settings_row + 1) % SETTINGS_ROW_COUNT;
                ui_dirty     = true;
                break;
            case BSP_INPUT_NAVIGATION_KEY_LEFT:
                adjust_setting(-1);
                break;
            case BSP_INPUT_NAVIGATION_KEY_RIGHT:
            case BSP_INPUT_NAVIGATION_KEY_RETURN:
                adjust_setting(1);
                break;
            case BSP_INPUT_NAVIGATION_KEY_ESC:
                if (event->modifiers & BSP_INPUT_MODIFIER_SUPER) {
                    exit_to_launcher();  // ⌘+ESC quits from the menu too
                } else {
                    close_settings();
                }
                break;
            case BSP_INPUT_NAVIGATION_KEY_F3:
                if (event->modifiers & BSP_INPUT_MODIFIER_SUPER) {
                    close_settings();  // ⌘+☐ toggles the settings overlay
                }
                break;
            default:
                break;
        }
        return;
    }

    uint16_t rows  = terminal_get_rows(term);
    bool     super = (event->modifiers & BSP_INPUT_MODIFIER_SUPER) != 0;

    switch (event->key) {
        case BSP_INPUT_NAVIGATION_KEY_F1:
            if (super) {
                terminal_clear_screen(term);
                terminal_scroll_bottom(term);
                ui_dirty = true;
            }
            break;
        case BSP_INPUT_NAVIGATION_KEY_F2:
            if (super) {
                terminal_reset(term);
                terminal_scroll_bottom(term);
                ui_dirty = true;
            }
            break;
        case BSP_INPUT_NAVIGATION_KEY_F3:
            if (super) {
                open_settings();
            }
            break;
        case BSP_INPUT_NAVIGATION_KEY_F4:
            if (super) {
                terminal_scroll_view(term, rows > 1 ? (int)rows - 1 : 1);
                ui_dirty = true;
            }
            break;
        case BSP_INPUT_NAVIGATION_KEY_F5:
            if (super) {
                terminal_scroll_view(term, rows > 1 ? -((int)rows - 1) : -1);
                ui_dirty = true;
            }
            break;
        case BSP_INPUT_NAVIGATION_KEY_F6:
            if (super) {
                settings.follow_output = !settings.follow_output;
                terminal_set_follow(term, settings.follow_output);
                if (settings.follow_output) {
                    terminal_scroll_bottom(term);
                }
                app_settings_save(&settings);
                ui_dirty = true;
            }
            break;
        case BSP_INPUT_NAVIGATION_KEY_PGUP:
            terminal_scroll_view(term, rows > 1 ? (int)rows - 1 : 1);
            break;
        case BSP_INPUT_NAVIGATION_KEY_PGDN:
            terminal_scroll_view(term, rows > 1 ? -((int)rows - 1) : -1);
            break;
        case BSP_INPUT_NAVIGATION_KEY_RETURN:
            if (settings.send_crlf) {
                const uint8_t crlf[2] = {0x0D, 0x0A};
                serial_send(crlf, sizeof(crlf));
            } else {
                send_byte(0x0D);
            }
            if (settings.local_echo && term != NULL) {
                terminal_feed(term, (const uint8_t *)"\r\n", 2);
            }
            break;
        // Backspace and Tab also arrive as KEYBOARD events (ASCII '\b' and '\t');
        // handle_keyboard_event sends them once, so these navigation copies are
        // ignored here (otherwise one key press erases/tabs twice).
        case BSP_INPUT_NAVIGATION_KEY_ESC:
            if (event->modifiers & BSP_INPUT_MODIFIER_SUPER) {
                exit_to_launcher();  // ⌘+ESC: deliberate quit
            } else {
                send_byte(0x1B);
            }
            break;
        case BSP_INPUT_NAVIGATION_KEY_UP:
            send_escape('A');
            break;
        case BSP_INPUT_NAVIGATION_KEY_DOWN:
            send_escape('B');
            break;
        case BSP_INPUT_NAVIGATION_KEY_RIGHT:
            send_escape('C');
            break;
        case BSP_INPUT_NAVIGATION_KEY_LEFT:
            send_escape('D');
            break;
        case BSP_INPUT_NAVIGATION_KEY_HOME:
            send_escape('H');
            break;
        case BSP_INPUT_NAVIGATION_KEY_END:
            send_escape('F');
            break;
        default:
            break;
    }
}

// Route one BSP input event to the keyboard or navigation handler.
static void handle_input_event(const bsp_input_event_t *event) {
    if (event->type == INPUT_EVENT_TYPE_KEYBOARD) {
        handle_keyboard_event(&event->args_keyboard);
    } else if (event->type == INPUT_EVENT_TYPE_NAVIGATION) {
        handle_navigation_event(&event->args_navigation);
    }
}


// Convert a BSP colour format to the matching PAX buffer type.
static pax_buf_type_t pax_format_from_bsp(bsp_display_color_format_t format) {
    switch (format) {
        case BSP_DISPLAY_COLOR_FORMAT_1_PAL:
            return PAX_BUF_1_PAL;
        case BSP_DISPLAY_COLOR_FORMAT_2_PAL:
            return PAX_BUF_2_PAL;
        case BSP_DISPLAY_COLOR_FORMAT_4_PAL:
            return PAX_BUF_4_PAL;
        case BSP_DISPLAY_COLOR_FORMAT_8_PAL:
            return PAX_BUF_8_PAL;
        case BSP_DISPLAY_COLOR_FORMAT_16_PAL:
            return PAX_BUF_16_PAL;
        case BSP_DISPLAY_COLOR_FORMAT_1_GREY:
            return PAX_BUF_1_GREY;
        case BSP_DISPLAY_COLOR_FORMAT_2_GREY:
            return PAX_BUF_2_GREY;
        case BSP_DISPLAY_COLOR_FORMAT_4_GREY:
            return PAX_BUF_4_GREY;
        case BSP_DISPLAY_COLOR_FORMAT_8_GREY:
            return PAX_BUF_8_GREY;
        case BSP_DISPLAY_COLOR_FORMAT_8_332RGB:
            return PAX_BUF_8_332RGB;
        case BSP_DISPLAY_COLOR_FORMAT_16_565RGB:
            return PAX_BUF_16_565RGB;
        case BSP_DISPLAY_COLOR_FORMAT_4_1111ARGB:
            return PAX_BUF_4_1111ARGB;
        case BSP_DISPLAY_COLOR_FORMAT_8_2222ARGB:
            return PAX_BUF_8_2222ARGB;
        case BSP_DISPLAY_COLOR_FORMAT_16_4444ARGB:
            return PAX_BUF_16_4444ARGB;
        case BSP_DISPLAY_COLOR_FORMAT_24_888RGB:
            return PAX_BUF_24_888RGB;
        case BSP_DISPLAY_COLOR_FORMAT_32_8888ARGB:
            return PAX_BUF_32_8888ARGB;
        default:
            return PAX_BUF_24_888RGB;
    }
}

// Convert the BSP display rotation into the PAX orientation used when drawing.
static pax_orientation_t pax_orientation_from_bsp(bsp_display_rotation_t rotation) {
    switch (rotation) {
        case BSP_DISPLAY_ROTATION_90:
            return PAX_O_ROT_CCW;
        case BSP_DISPLAY_ROTATION_180:
            return PAX_O_ROT_HALF;
        case BSP_DISPLAY_ROTATION_270:
            return PAX_O_ROT_CW;
        default:
            return PAX_O_UPRIGHT;
    }
}

// Initialise the display framebuffer through the BSP and PAX.
// Output: true when a framebuffer is available.
static bool init_display(void) {
    if (bsp_display_get_parameters(&display_h_res, &display_v_res, &display_color_format, &display_data_endian) !=
        ESP_OK) {
        ESP_LOGW(TAG, "No display available; running headless");
        return false;
    }

    pax_buf_type_t format = pax_format_from_bsp(display_color_format);
    pax_buf_init(&fb, NULL, display_h_res, display_v_res, format);
    pax_buf_reversed(&fb, display_data_endian == BSP_DISPLAY_ENDIAN_BIG);
    pax_buf_set_orientation(&fb, pax_orientation_from_bsp(bsp_display_get_default_rotation()));
    fb_ready = true;
    return true;
}

// Measure the cell metrics and grid size for one font and pixel size.
// Inputs: selected font, pixel size, line height and available terminal area.
// Outputs: cell width/height and the number of columns/rows that fit.
static bool measure_grid(pax_font_t const *font, int size, float line_height, float area_width, float area_height,
                         float *out_cell_w, float *out_cell_h, int *out_cols, int *out_rows) {
    pax_vec2f mono = pax_text_size(font, (float)size, "M");
    if (mono.x <= 0 || line_height <= 0) {
        return false;
    }
    *out_cell_w = mono.x;
    *out_cell_h = line_height;
    *out_cols   = (int)(area_width / mono.x);
    *out_rows   = (int)(area_height / line_height);
    return true;
}

// Pick the cell metrics for the configured font family and size. Sky Mono is a
// 7x9 bitmap font; Roboto Mono uses exact-size bitmaps rasterised at 8, 12,
// 14, 20 and 24 px. Uses the oriented framebuffer size, so the grid follows
// the BSP rotation. Outputs the chosen grid dimensions and fills
// cell_w/cell_h/font_size.
static void choose_terminal_metrics(uint16_t *out_cols, uint16_t *out_rows) {
    uint8_t           size        = terminal_font_nearest_size(settings.font_family, settings.font_size);
    pax_font_t const *font        = terminal_font_get(settings.font_family, size);
    float             line_height = (float)terminal_font_line_height(settings.font_family, size);

    float area_width  = pax_buf_get_widthf(&fb) - 8.0f;
    float area_height = pax_buf_get_heightf(&fb) - TOP_BAR_HEIGHT - BOTTOM_BAR_HEIGHT - 6.0f;

    float cw, ch;
    int   cols, rows;
    if (!measure_grid(font, size, line_height, area_width, area_height, &cw, &ch, &cols, &rows)) {
        cw   = 7.0f * (float)size / 9.0f;
        ch   = line_height;
        cols = (int)(area_width / cw);
        rows = (int)(area_height / ch);
    }

    font_size = (float)size;
    cell_w    = cw;
    cell_h    = ch;

    if (cols > TERM_MAX_COLS) cols = TERM_MAX_COLS;
    if (rows > TERM_MAX_ROWS) rows = TERM_MAX_ROWS;
    if (cols < 24) cols = 24;
    if (rows < 8) rows = 8;
    while (cols > 24 && (float)cols * cell_w > area_width) {
        cols--;
    }
    while (rows > 8 && (float)rows * cell_h > area_height) {
        rows--;
    }

    term_x      = 4;
    term_y      = TOP_BAR_HEIGHT + 4;
    term_width  = (float)cols * cell_w;
    term_height = (float)rows * cell_h;

    *out_cols = (uint16_t)cols;
    *out_rows = (uint16_t)rows;
    ESP_LOGI(TAG, "Terminal grid %dx%d, %s %u px, cell %.1fx%.1f", cols, rows,
             terminal_font_name(settings.font_family), (unsigned)size, cell_w, cell_h);
}

// Request a terminal rebuild after a font family or size change. The UI task
// performs the swap at the top of its loop, so it never races with rendering.
static void rebuild_terminal_for_font(void) {
    if (!fb_ready) {
        perform_terminal_rebuild();
        return;
    }
    font_rebuild_requested = true;
    ui_dirty               = true;
}

// Rebuild the terminal for the current font and metrics. Runs from the UI task
// (or directly when headless); the USB receive callback is excluded through
// term_lock while the terminal pointer is exchanged.
static void perform_terminal_rebuild(void) {
    uint16_t cols = 80;
    uint16_t rows = 24;
    choose_terminal_metrics(&cols, &rows);

    terminal_t *new_term = terminal_create(cols, rows);
    if (new_term == NULL) {
        ESP_LOGE(TAG, "Failed to rebuild terminal for font size %u", (unsigned)settings.font_size);
        return;
    }
    terminal_set_responder(new_term, on_terminal_respond, NULL);
    terminal_reset(new_term);
    terminal_set_follow(new_term, settings.follow_output);

    term_busy = true;
    if (term_lock != NULL) {
        xSemaphoreTake(term_lock, portMAX_DELAY);
    }
    terminal_t *old = term;
    term            = new_term;
    if (term_lock != NULL) {
        xSemaphoreGive(term_lock);
    }
    if (old != NULL) {
        terminal_destroy(old);
    }
    term_busy = false;
    ui_dirty  = true;
}


// Application entry point: initialise NVS, BSP, display, terminal and USB host,
// then process keyboard events until the user exits.
void app_main(void) {
    gpio_install_isr_service(0);

    esp_err_t res = nvs_flash_init();
    if (res == ESP_ERR_NVS_NO_FREE_PAGES || res == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        res = nvs_flash_erase();
        if (res == ESP_OK) {
            res = nvs_flash_init();
        }
    }
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(res));
        return;
    }

    // Load the saved adapter settings before the USB serial layer starts.
    app_settings_load(&settings);

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_24_888RGB,
                .num_fbs                = 1,
            },
    };
    res = bsp_device_initialize(&bsp_configuration);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "BSP init failed: %s", esp_err_to_name(res));
        bsp_device_restart_to_launcher();
        return;
    }

    bool     have_display = init_display();
    uint16_t cols         = 80;
    uint16_t rows         = 24;
    if (have_display) {
        choose_terminal_metrics(&cols, &rows);
    }

    term = terminal_create(cols, rows);
    if (term == NULL) {
        ESP_LOGE(TAG, "Failed to allocate terminal buffer");
        bsp_device_restart_to_launcher();
        return;
    }
    terminal_set_responder(term, on_terminal_respond, NULL);
    terminal_reset(term);
    terminal_set_follow(term, settings.follow_output);

    term_lock = xSemaphoreCreateMutex();
    if (term_lock == NULL) {
        ESP_LOGE(TAG, "Failed to create terminal lock");
        bsp_device_restart_to_launcher();
        return;
    }

    // Apply the persisted line settings before the adapter discovery starts.
    apply_line_settings();

    res = serial_port_start(on_serial_rx, NULL);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "USB serial start failed: %s", esp_err_to_name(res));
    }

    host_console_hooks_t hooks = {
        .send_bytes        = serial_send,
        .print_status      = print_serial_status,
        .set_line_settings = console_set_line_settings,
        .set_font          = console_set_font,
        .toggle_menu       = console_toggle_menu,
        .quit              = console_quit,
    };
    host_console_start(&hooks);

    if (have_display) {
        xTaskCreatePinnedToCore(ui_task, "ui", 4096, NULL, 3, NULL, 0);
    }

    res = bsp_input_get_queue(&input_event_queue);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get input queue: %s", esp_err_to_name(res));
        return;
    }

    ESP_LOGI(TAG, "Serial terminal ready; SUPER+colored keys are shortcuts, SUPER+ESC exits");
    while (true) {
        bsp_input_event_t event;
        if (xQueueReceive(input_event_queue, &event, portMAX_DELAY) == pdTRUE) {
            handle_input_event(&event);
        }
    }
}

