// SPDX-License-Identifier: MIT
// Purpose: USB host and serial-adapter implementation.
// Relation: declared in serial_port.h. main.c starts it, terminal.c consumes the
// received bytes. This file owns all USB host, CDC/FTDI/PL2303/CH34x driver calls.
#include "serial_port.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "bsp/power.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "usb/cdc_acm_host.h"
#include "usb/usb_host.h"
#include "usb/usb_types_ch9.h"
#include "usb/vcp_ch34x.h"
#include "usb/vcp_ftdi.h"

static const char *TAG = "serial";

// USB IDs of PL2303 adapters. ATEN UC232A uses 0557:2008; Prolific uses
// 067B:2303. The ATEN variant exposes its bulk endpoints on a second interface
// and its interrupt endpoint on the first, which is why the open path tries
// interface 0 and then interface 1.
#define ATEN_VID        0x0557
#define ATEN_VID_ALT    0x0547
#define ATEN_PID_UC232A 0x2008
#define PL2303_VID      0x067B
#define PL2303_PID      0x2303

// PL2303 variants differ in request numbers, baud encoding and reset sequence.
// The values mirror the Linux pl2303 driver so every variant that driver knows
// about can be initialised the same way.
typedef enum {
    PL2303_TYPE_H = 0,
    PL2303_TYPE_HX,
    PL2303_TYPE_HXD,
    PL2303_TYPE_TA,
    PL2303_TYPE_TB,
    PL2303_TYPE_HXN,
    PL2303_TYPE_UNSUPPORTED,
} pl2303_type_t;

// PL2303 control request codes.
#define PL2303_SET_LINE_REQUEST       0x20
#define PL2303_SET_LINE_REQUEST_TYPE  0x21
#define PL2303_SET_CONTROL_REQUEST    0x22
#define PL2303_VENDOR_READ_NREQUEST   0x81
#define PL2303_VENDOR_WRITE_NREQUEST  0x80
#define PL2303_VENDOR_READ_TYPE       0xC0
#define PL2303_VENDOR_WRITE_TYPE      0x40

#define PL2303_CONTROL_DTR 0x01
#define PL2303_CONTROL_RTS 0x02

// Guards the handle and status snapshot. The USB callbacks and UI tasks run in
// different FreeRTOS tasks, so every access goes through this mutex.
static SemaphoreHandle_t s_lock;

static cdc_acm_dev_hdl_t    s_handle;
static usb_host_client_handle_t s_client;
static volatile bool        s_client_ready;
static volatile bool        s_connected;
static volatile bool        s_stop;
static volatile bool        s_usb_installed;

static serial_status_t s_status;
static serial_rx_fn    s_rx_cb;
static void           *s_rx_ctx;

// Line settings requested by the application. They survive adapter unplug and
// are applied every time a device is opened.
static uint32_t s_line_baud      = 9600;
static uint8_t  s_line_data_bits = 8;
static uint8_t  s_line_parity    = 0;
static uint8_t  s_line_stop_bits = 1;

// Details of the open PL2303 adapter, needed by the control-request helpers
// after the initial setup. Written while opening, read by the settings code.
static pl2303_type_t s_pl2303_type   = PL2303_TYPE_UNSUPPORTED;
static uint8_t       s_interface_num = 0;

static TaskHandle_t s_usb_task;
static TaskHandle_t s_open_task;

// Rate-limit repeated "no supported device" logs while the user has not plugged
// an adapter in yet.
static uint32_t s_last_reported_id;
static uint32_t s_last_described_id;
static int      s_open_fail_count;

// Candidate found while scanning the USB-A port.
typedef struct {
    usb_device_desc_t desc;
    serial_driver_t   driver;
} serial_candidate_t;

// Return true when the descriptor describes an FT232R/FT231 adapter supported
// by the Espressif FTDI VCP driver.
static bool descriptor_is_ftdi(const usb_device_desc_t *desc) {
    return desc->idVendor == FTDI_VID && (desc->idProduct == FT232_PID || desc->idProduct == FT231_PID);
}

// Return true when the descriptor describes a PL2303 adapter handled by the
// vendor-request driver below. ATEN UC232A is the reference device; Prolific
// PL2303 is included because it speaks the same protocol.
static bool descriptor_is_pl2303(const usb_device_desc_t *desc) {
    if (desc->idProduct == ATEN_PID_UC232A && (desc->idVendor == ATEN_VID || desc->idVendor == ATEN_VID_ALT)) {
        return true;
    }
    return desc->idVendor == PL2303_VID && desc->idProduct == PL2303_PID;
}

// Return true when the descriptor describes a CH340/CH341 adapter handled by
// the Espressif CH34x VCP driver. The header uses the vendor's spelling.
static bool descriptor_is_ch34x(const usb_device_desc_t *desc) {
    if (desc->idVendor != NANJING_QINHENG_MICROE_VID) {
        return false;
    }
    return desc->idProduct == CH340_PID || desc->idProduct == CH340_PID_1 || desc->idProduct == CH341_PID;
}

// Log the device descriptor and its interface/endpoint layout once per USB ID.
// Inputs: open USB device handle and its device descriptor. Output: console
// log lines that make adapter problems diagnosable from the USB-C console.
static void log_device_summary(usb_device_handle_t handle, const usb_device_desc_t *desc) {
    uint32_t id = ((uint32_t)desc->idVendor << 16) | desc->idProduct;
    if (id == s_last_described_id) {
        return;
    }
    s_last_described_id = id;

    ESP_LOGI(TAG, "Device %04" PRIX16 ":%04" PRIX16 " class=%02X subclass=%02X bcdUSB=%04" PRIX16
                  " bcdDevice=%04" PRIX16 " maxpkt0=%02X",
             desc->idVendor, desc->idProduct, desc->bDeviceClass, desc->bDeviceSubClass, desc->bcdUSB,
             desc->bcdDevice, desc->bMaxPacketSize0);

    const usb_config_desc_t *config = NULL;
    if (usb_host_get_active_config_descriptor(handle, &config) != ESP_OK || config == NULL) {
        return;
    }

    const uint8_t *raw    = (const uint8_t *)config;
    size_t         offset = 0;
    while (offset + sizeof(usb_standard_desc_t) <= config->wTotalLength) {
        const usb_standard_desc_t *item = (const usb_standard_desc_t *)(raw + offset);
        if (item->bLength == 0) {
            break;
        }
        if (item->bDescriptorType == USB_B_DESCRIPTOR_TYPE_INTERFACE) {
            const usb_intf_desc_t *intf = (const usb_intf_desc_t *)item;
            ESP_LOGI(TAG, "  interface %u alt %u class=%02X subclass=%02X protocol=%02X endpoints=%u",
                     intf->bInterfaceNumber, intf->bAlternateSetting, intf->bInterfaceClass,
                     intf->bInterfaceSubClass, intf->bInterfaceProtocol, intf->bNumEndpoints);
        } else if (item->bDescriptorType == USB_B_DESCRIPTOR_TYPE_ENDPOINT) {
            const usb_ep_desc_t *ep = (const usb_ep_desc_t *)item;
            ESP_LOGI(TAG, "    endpoint 0x%02X attributes=0x%02X maxpacket=%u interval=%u", ep->bEndpointAddress,
                     ep->bmAttributes, ep->wMaxPacketSize, ep->bInterval);
        }
        offset += item->bLength;
    }
}

// USB host client event callback. Device discovery is polled, so the callback
// only exists to satisfy the client registration requirement.
static void usb_client_event_callback(const usb_host_client_event_msg_t *event_msg, void *arg) {
    (void)event_msg;
    (void)arg;
}

// Look for a serial adapter on the USB-A port. Explicitly supported chips
// (FTDI, PL2303, CH34x) win over a CDC-class device (device class 0x02 or IAD
// 0xEF), which in turn wins over the first non-hub device tried with the
// generic CDC-ACM driver. Inputs: output candidate. Output: true when one exists.
static bool select_serial_device(serial_candidate_t *out) {
    uint8_t addr_list[8];
    int     device_count = 0;

    if (!s_client_ready) {
        return false;
    }

    esp_err_t err = usb_host_device_addr_list_fill((int)sizeof(addr_list), addr_list, &device_count);
    if (err != ESP_OK || device_count <= 0) {
        return false;
    }

    serial_candidate_t best          = {0};
    int                best_priority = -1;

    for (int i = 0; i < device_count; i++) {
        usb_device_handle_t handle = NULL;
        if (usb_host_device_open(s_client, addr_list[i], &handle) != ESP_OK || handle == NULL) {
            continue;
        }

        const usb_device_desc_t *desc = NULL;
        if (usb_host_get_device_descriptor(handle, &desc) == ESP_OK && desc != NULL) {
            // Hubs are never serial adapters.
            if (desc->bDeviceClass != 0x09) {
                serial_driver_t driver   = SERIAL_DRIVER_CDC_ACM;
                int             priority = 0;  // generic fallback for unknown devices
                if (descriptor_is_ftdi(desc)) {
                    driver   = SERIAL_DRIVER_FTDI;
                    priority = 4;
                } else if (descriptor_is_pl2303(desc)) {
                    driver   = SERIAL_DRIVER_PL2303;
                    priority = 3;
                } else if (descriptor_is_ch34x(desc)) {
                    driver   = SERIAL_DRIVER_CH34X;
                    priority = 2;
                } else if (desc->bDeviceClass == 0x02 || desc->bDeviceClass == 0xEF) {
                    driver   = SERIAL_DRIVER_CDC_ACM;
                    priority = 1;
                }
                if (priority > best_priority) {
                    best.desc     = *desc;
                    best.driver   = driver;
                    best_priority = priority;
                    log_device_summary(handle, desc);
                }
            }
        }
        usb_host_device_close(s_client, handle);
    }

    if (best_priority >= 0) {
        *out = best;
        return true;
    }
    return false;
}

// Called by the CDC-ACM/FTDI driver when the adapter is unplugged or reports an
// error. Closing the handle here lets the open task look for a new adapter.
static void cdc_event_callback(const cdc_acm_host_dev_event_data_t *event, void *user_ctx) {
    switch (event->type) {
        case CDC_ACM_HOST_DEVICE_DISCONNECTED: {
            bool ours = false;
            xSemaphoreTake(s_lock, portMAX_DELAY);
            if (s_handle == event->data.cdc_hdl) {
                s_handle           = NULL;
                s_connected        = false;
                s_status.connected = false;
                s_status.driver    = SERIAL_DRIVER_NONE;
                ours               = true;
            }
            xSemaphoreGive(s_lock);

            cdc_acm_host_close(event->data.cdc_hdl);
            if (ours) {
                ESP_LOGW(TAG, "Serial adapter disconnected");
            }
            break;
        }
        case CDC_ACM_HOST_ERROR:
            ESP_LOGE(TAG, "USB serial error: %d", event->data.error);
            break;
        case CDC_ACM_HOST_SERIAL_STATE:
            // Modem-line changes are informational; keep the log short.
            ESP_LOGD(TAG, "Serial state: CTS=%d DSR=%d DCD=%d", event->data.serial_state.bClearToSend,
                     event->data.serial_state.bTxCarrier, event->data.serial_state.bRxCarrier);
            break;
        default:
            break;
    }
}

// Called by the driver with newly received payload bytes. Counters are updated
// under the lock, then the terminal callback runs without blocking the driver.
static bool cdc_data_callback(const uint8_t *data, size_t data_len, void *user_arg) {
    if (data == NULL || data_len == 0) {
        return true;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_status.rx_bytes += (uint32_t)data_len;
    xSemaphoreGive(s_lock);

    if (s_rx_cb != NULL) {
        s_rx_cb(data, data_len, s_rx_ctx);
    }
    return true;
}

// Build the CDC/FTDI line coding structure from the stored line settings.
static cdc_acm_line_coding_t build_line_coding(void) {
    cdc_acm_line_coding_t coding = {
        .dwDTERate   = s_line_baud,
        .bCharFormat = s_line_stop_bits == 2 ? 2 : 0,  // 0 = 1 stop bit, 2 = 2 stop bits
        .bParityType = s_line_parity,                  // 0 none, 1 odd, 2 even
        .bDataBits   = s_line_data_bits,
    };
    return coding;
}

// Fill the driver configuration used for both FTDI and generic CDC devices.
// in_buffer_size stays 0 because the FTDI driver requires the endpoint MPS size.
static void build_device_config(cdc_acm_host_device_config_t *config) {
    memset(config, 0, sizeof(*config));
    config->connection_timeout_ms = 1000;
    config->out_buffer_size       = 64;
    config->in_buffer_size        = 0;
    config->event_cb              = cdc_event_callback;
    config->data_cb               = cdc_data_callback;
    config->user_arg              = NULL;
}

// Return the PL2303 variant name used in log lines.
static const char *pl2303_type_name(pl2303_type_t type) {
    switch (type) {
        case PL2303_TYPE_H:
            return "H";
        case PL2303_TYPE_HX:
            return "HX";
        case PL2303_TYPE_HXD:
            return "HXD";
        case PL2303_TYPE_TA:
            return "TA";
        case PL2303_TYPE_TB:
            return "TB";
        case PL2303_TYPE_HXN:
            return "HXN";
        default:
            return "unknown";
    }
}

// Send one PL2303 vendor read request for a single register byte.
// Inputs: CDC handle, chip variant, register selector and output byte.
// Output: ESP-IDF status from the control transfer.
static esp_err_t pl2303_vendor_read(cdc_acm_dev_hdl_t handle, pl2303_type_t type, uint16_t value, uint8_t *out) {
    uint8_t   request = type == PL2303_TYPE_HXN ? PL2303_VENDOR_READ_NREQUEST : 0x01;
    uint8_t   data    = 0;
    esp_err_t err = cdc_acm_host_send_custom_request(handle, PL2303_VENDOR_READ_TYPE, request, value, 0, 1, &data);
    if (err == ESP_OK && out != NULL) {
        *out = data;
    }
    return err;
}

// Send one PL2303 vendor write request. Inputs: CDC handle, chip variant,
// register selector (wValue) and register value (wIndex). Output: ESP-IDF
// status from the control transfer.
static esp_err_t pl2303_vendor_write(cdc_acm_dev_hdl_t handle, pl2303_type_t type, uint16_t value, uint16_t index) {
    uint8_t request = type == PL2303_TYPE_HXN ? PL2303_VENDOR_WRITE_NREQUEST : 0x01;
    return cdc_acm_host_send_custom_request(handle, PL2303_VENDOR_WRITE_TYPE, request, value, index, 0, NULL);
}

// Probe the HX status register. Used to tell the TA/TB variants from HXN
// chips that report the same bcdDevice. Output: true when the read succeeds.
static bool pl2303_has_hx_status(cdc_acm_dev_hdl_t handle) {
    uint8_t data = 0;
    return cdc_acm_host_send_custom_request(handle, PL2303_VENDOR_READ_TYPE, 0x01, 0x8080, 0, 1, &data) == ESP_OK;
}

// Classify the PL2303 variant from the device descriptor, mirroring the Linux
// pl2303 driver. Inputs: CDC handle (for the HX status probe) and descriptor.
// Output: variant enum, or PL2303_TYPE_UNSUPPORTED for unknown devices.
static pl2303_type_t pl2303_detect_type(cdc_acm_dev_hdl_t handle, const usb_device_desc_t *desc) {
    if (desc->bDeviceClass == 0x02) {
        return PL2303_TYPE_H;
    }
    if (desc->bMaxPacketSize0 != 0x40) {
        return PL2303_TYPE_H;
    }

    if (desc->bcdUSB == 0x0101 || desc->bcdUSB == 0x0110) {
        return desc->bcdDevice == 0x0400 ? PL2303_TYPE_HXD : PL2303_TYPE_HX;
    }

    if (desc->bcdUSB == 0x0200) {
        switch (desc->bcdDevice) {
            case 0x0100:
            case 0x0105:
                return PL2303_TYPE_HXN;
            case 0x0300:
                return pl2303_has_hx_status(handle) ? PL2303_TYPE_TA : PL2303_TYPE_HXN;
            case 0x0305:
            case 0x0400:
            case 0x0405:
                return PL2303_TYPE_HXN;
            case 0x0500:
                return pl2303_has_hx_status(handle) ? PL2303_TYPE_TB : PL2303_TYPE_HXN;
            case 0x0505:
            case 0x0600:
            case 0x0605:
            case 0x0700:
            case 0x0705:
            case 0x0905:
            case 0x1005:
                return PL2303_TYPE_HXN;
            default:
                return PL2303_TYPE_UNSUPPORTED;
        }
    }
    return PL2303_TYPE_UNSUPPORTED;
}

// Run the PL2303 startup register sequence. HXN chips skip it. Older chips
// need the writes even when the read probes fail, so reads are best-effort and
// only write errors are returned. Inputs: handle and variant. Output: last
// write error, or ESP_OK.
static esp_err_t pl2303_startup(cdc_acm_dev_hdl_t handle, pl2303_type_t type) {
    if (type == PL2303_TYPE_HXN) {
        return ESP_OK;
    }

    uint8_t   scratch = 0;
    esp_err_t err     = ESP_OK;
    esp_err_t tmp;

    pl2303_vendor_read(handle, type, 0x8484, &scratch);
    tmp = pl2303_vendor_write(handle, type, 0x0404, 0);
    if (tmp != ESP_OK) err = tmp;
    pl2303_vendor_read(handle, type, 0x8484, &scratch);
    pl2303_vendor_read(handle, type, 0x8383, &scratch);
    pl2303_vendor_read(handle, type, 0x8484, &scratch);
    tmp = pl2303_vendor_write(handle, type, 0x0404, 1);
    if (tmp != ESP_OK) err = tmp;
    pl2303_vendor_read(handle, type, 0x8484, &scratch);
    pl2303_vendor_read(handle, type, 0x8383, &scratch);
    tmp = pl2303_vendor_write(handle, type, 0x0000, 1);
    if (tmp != ESP_OK) err = tmp;
    tmp = pl2303_vendor_write(handle, type, 0x0001, 0);
    if (tmp != ESP_OK) err = tmp;
    tmp = pl2303_vendor_write(handle, type, 0x0002, type == PL2303_TYPE_H ? 0x0024 : 0x0044);
    if (tmp != ESP_OK) err = tmp;
    return err;
}

// Return true for baud rates that PL2303 chips accept as a direct little
// endian value in the line coding request. Mirrors the Linux driver's list.
static bool pl2303_direct_baud(uint32_t baud) {
    static const uint32_t rates[] = {75,     150,    300,    600,    1200,   1800,   2400,    3600,
                                     4800,   7200,   9600,   14400,  19200,  28800,  38400,   57600,
                                     115200, 230400, 460800, 614400, 921600, 1228800, 2457600, 3000000,
                                     6000000};
    for (size_t i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
        if (rates[i] == baud) {
            return true;
        }
    }
    return false;
}

// Encode a baud rate into the four PL2303 line-coding bytes. Direct encoding
// covers the standard menu values and HXN chips; other rates use the divisor
// formula (TA/TB use the alternate divisor layout). Inputs: chip variant, baud
// rate and output buffer of four bytes. Output: none.
static void pl2303_encode_baud(pl2303_type_t type, uint32_t baud, uint8_t out[4]) {
    if (pl2303_direct_baud(baud) || type == PL2303_TYPE_HXN) {
        out[0] = (uint8_t)(baud & 0xFF);
        out[1] = (uint8_t)((baud >> 8) & 0xFF);
        out[2] = (uint8_t)((baud >> 16) & 0xFF);
        out[3] = (uint8_t)((baud >> 24) & 0xFF);
        return;
    }

    const uint32_t baseline = 12000000u * 32u;
    uint32_t       mantissa = baseline / baud;
    if (mantissa == 0) {
        mantissa = 1;
    }
    uint32_t exponent = 0;

    if (type == PL2303_TYPE_TA || type == PL2303_TYPE_TB) {
        while (mantissa >= 2048) {
            if (exponent < 15) {
                mantissa >>= 1;
                exponent++;
            } else {
                mantissa = 2047;
                break;
            }
        }
        out[3] = 0x80;
        out[2] = (uint8_t)(exponent & 0x01);
        out[1] = (uint8_t)((((exponent & ~0x01u) << 4) | (mantissa >> 8)) & 0xFF);
        out[0] = (uint8_t)(mantissa & 0xFF);
    } else {
        while (mantissa >= 512) {
            if (exponent < 7) {
                mantissa >>= 2;
                exponent++;
            } else {
                mantissa = 511;
                break;
            }
        }
        out[3] = 0x80;
        out[2] = 0x00;
        out[1] = (uint8_t)(((exponent << 1) | (mantissa >> 8)) & 0xFF);
        out[0] = (uint8_t)(mantissa & 0xFF);
    }
}

// Reset the PL2303 data pipes while opening. Inputs: handle and variant.
// Output: status from the vendor write, or ESP_OK.
static esp_err_t pl2303_reset_pipes(cdc_acm_dev_hdl_t handle, pl2303_type_t type) {
    if (type == PL2303_TYPE_HXN) {
        return pl2303_vendor_write(handle, type, 0x0007, 0x0003);  // reset both pipes
    }
    if (type == PL2303_TYPE_H) {
        return ESP_OK;  // legacy H uses bulk clear-halt, handled by USB host recovery
    }
    esp_err_t err = pl2303_vendor_write(handle, type, 0x0008, 0x0000);
    if (err == ESP_OK) {
        err = pl2303_vendor_write(handle, type, 0x0009, 0x0000);
    }
    return err;
}

// Disable hardware and software flow control through the PL2303 flow-control
// register. Inputs: handle and variant. Output: control transfer status.
static esp_err_t pl2303_set_flow_none(cdc_acm_dev_hdl_t handle, pl2303_type_t type) {
    uint8_t   value = 0;
    esp_err_t err;
    if (type == PL2303_TYPE_HXN) {
        err = pl2303_vendor_read(handle, type, 0x000A, &value);
        if (err != ESP_OK) {
            return err;
        }
        value = (uint8_t)((value & ~0x1Cu) | 0x1Cu);  // HXN none = 0x1C
        return pl2303_vendor_write(handle, type, 0x000A, value);
    }
    err = pl2303_vendor_read(handle, type, 0x0080, &value);
    if (err != ESP_OK) {
        return err;
    }
    value &= (uint8_t)~0xF0u;  // older chips none = high nibble cleared
    return pl2303_vendor_write(handle, type, 0x0000, value);
}

// Send the seven-byte PL2303 SET_LINE_REQUEST for the requested settings.
// Inputs: handle, variant, interface number (wIndex), baud, data bits, parity
// (0 none, 1 odd, 2 even) and stop bits (1 or 2). Output: transfer status.
static esp_err_t pl2303_set_line_coding(cdc_acm_dev_hdl_t handle, pl2303_type_t type, uint8_t interface_num,
                                         uint32_t baud, uint8_t data_bits, uint8_t parity, uint8_t stop_bits) {
    uint8_t data[7] = {0};
    pl2303_encode_baud(type, baud, data);
    data[4] = stop_bits == 2 ? 2 : 0;  // 0 = 1 stop bit, 2 = 2 stop bits
    data[5] = parity;                  // 0 none, 1 odd, 2 even
    data[6] = data_bits;               // 7 or 8
    return cdc_acm_host_send_custom_request(handle, PL2303_SET_LINE_REQUEST_TYPE, PL2303_SET_LINE_REQUEST, 0,
                                            interface_num, sizeof(data), data);
}

// Send the PL2303 SET_CONTROL_REQUEST with the DTR and RTS bits. Inputs:
// handle, interface number (wIndex), desired DTR and RTS state. Output:
// transfer status.
static esp_err_t pl2303_set_control_lines(cdc_acm_dev_hdl_t handle, uint8_t interface_num, bool dtr, bool rts) {
    uint16_t value = 0;
    if (dtr) {
        value |= PL2303_CONTROL_DTR;
    }
    if (rts) {
        value |= PL2303_CONTROL_RTS;
    }
    return cdc_acm_host_send_custom_request(handle, PL2303_SET_LINE_REQUEST_TYPE, PL2303_SET_CONTROL_REQUEST, value,
                                            interface_num, 0, NULL);
}

// Initialise an opened PL2303 adapter and store the variant and interface
// number for later settings changes. Inputs: open handle, device descriptor
// and the interface number that was opened. Output: ESP_OK or the detect error.
static esp_err_t pl2303_prepare(cdc_acm_dev_hdl_t handle, const usb_device_desc_t *desc, uint8_t interface_num) {
    pl2303_type_t type = pl2303_detect_type(handle, desc);
    if (type == PL2303_TYPE_UNSUPPORTED) {
        ESP_LOGW(TAG, "Unsupported PL2303 variant bcdUSB=%04" PRIX16 " bcdDevice=%04" PRIX16, desc->bcdUSB,
                 desc->bcdDevice);
        return ESP_ERR_NOT_SUPPORTED;
    }

    s_pl2303_type   = type;
    s_interface_num = interface_num;
    ESP_LOGI(TAG, "PL2303 variant %s on interface %u", pl2303_type_name(type), interface_num);

    esp_err_t err = pl2303_startup(handle, type);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "PL2303 startup sequence failed: %s", esp_err_to_name(err));
    }
    err = pl2303_reset_pipes(handle, type);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "PL2303 pipe reset failed: %s", esp_err_to_name(err));
    }
    return ESP_OK;
}

// Return a short driver name for log lines.
static const char *driver_name(serial_driver_t driver) {
    switch (driver) {
        case SERIAL_DRIVER_FTDI:
            return "FTDI";
        case SERIAL_DRIVER_PL2303:
            return "PL2303";
        case SERIAL_DRIVER_CH34X:
            return "CH34x";
        case SERIAL_DRIVER_CDC_ACM:
            return "CDC";
        default:
            return "none";
    }
}

// Try to open the adapter currently attached to the USB-A port, apply the
// configured line settings and assert DTR/RTS. Called periodically by the open
// task while no adapter is connected.
static void serial_try_open(void) {
    serial_candidate_t candidate;
    memset(&candidate, 0, sizeof(candidate));

    if (!select_serial_device(&candidate)) {
        s_open_fail_count = 0;
        return;
    }
    const usb_device_desc_t *desc = &candidate.desc;

    cdc_acm_host_device_config_t config;
    build_device_config(&config);

    cdc_acm_dev_hdl_t handle        = NULL;
    esp_err_t         err           = ESP_OK;
    uint8_t           interface_num = 0;

    if (candidate.driver == SERIAL_DRIVER_FTDI) {
        err = ftdi_vcp_open(desc->idProduct, 0, &config, &handle);
    } else if (candidate.driver == SERIAL_DRIVER_CH34X) {
        err = ch34x_vcp_open(desc->idProduct, 0, &config, &handle);
    } else {
        err = cdc_acm_host_open(desc->idVendor, desc->idProduct, 0, &config, &handle);
        if (err == ESP_ERR_NOT_FOUND) {
            // Some adapters, including the ATEN UC232A, expose their bulk
            // endpoints on interface 1 and the interrupt endpoint on interface 0.
            interface_num = 1;
            err = cdc_acm_host_open(desc->idVendor, desc->idProduct, 1, &config, &handle);
        }
    }

    if (err != ESP_OK || handle == NULL) {
        uint32_t id = ((uint32_t)desc->idVendor << 16) | desc->idProduct;
        if (id != s_last_reported_id || (s_open_fail_count % 20) == 0) {
            ESP_LOGW(TAG, "Could not open serial device %04X:%04X (driver %s): %s", (unsigned)desc->idVendor,
                     (unsigned)desc->idProduct, driver_name(candidate.driver), esp_err_to_name(err));
            s_last_reported_id = id;
        }
        s_open_fail_count++;
        return;
    }

    // The FTDI driver overrides the CDC class requests with its vendor-specific
    // commands, the generic CDC driver uses standard CDC class requests and
    // PL2303 uses its own vendor request sequence. The coding comes from the
    // settings loaded at boot or changed in the settings menu.
    esp_err_t coding_err = ESP_OK;
    esp_err_t modem_err  = ESP_OK;

    if (candidate.driver == SERIAL_DRIVER_PL2303) {
        coding_err = pl2303_prepare(handle, desc, interface_num);
        if (coding_err == ESP_OK) {
            coding_err = pl2303_set_line_coding(handle, s_pl2303_type, interface_num, s_line_baud, s_line_data_bits,
                                                s_line_parity, s_line_stop_bits);
            if (coding_err == ESP_OK) {
                esp_err_t flow_err = pl2303_set_flow_none(handle, s_pl2303_type);
                if (flow_err != ESP_OK) {
                    ESP_LOGW(TAG, "PL2303 flow control setup failed: %s", esp_err_to_name(flow_err));
                }
            }
        }
        modem_err = pl2303_set_control_lines(handle, interface_num, true, true);
    } else {
        cdc_acm_line_coding_t line_coding = build_line_coding();
        coding_err = cdc_acm_host_line_coding_set(handle, &line_coding);
        modem_err  = cdc_acm_host_set_control_line_state(handle, true, true);
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_handle              = handle;
    s_interface_num       = interface_num;
    s_connected           = true;
    s_status.connected    = true;
    s_status.driver       = candidate.driver;
    s_status.vid          = desc->idVendor;
    s_status.pid          = desc->idProduct;
    s_status.bcd_device   = desc->bcdDevice;
    s_status.rx_bytes     = 0;
    s_status.tx_bytes     = 0;
    s_status.baud         = s_line_baud;
    s_status.data_bits    = s_line_data_bits;
    s_status.stop_bits    = s_line_stop_bits;
    s_status.parity       = s_line_parity;
    s_status.last_error   = coding_err != ESP_OK ? coding_err : modem_err;
    xSemaphoreGive(s_lock);

    s_open_fail_count  = 0;
    s_last_reported_id = 0;

    ESP_LOGI(TAG, "Opened %04X:%04X as %s, %" PRIu32 " %u%c%u, DTR/RTS asserted", (unsigned)desc->idVendor,
             (unsigned)desc->idProduct, driver_name(candidate.driver), s_line_baud, (unsigned)s_line_data_bits,
             s_line_parity == 1 ? 'O' : s_line_parity == 2 ? 'E' : 'N', (unsigned)s_line_stop_bits);
    if (coding_err != ESP_OK) {
        ESP_LOGE(TAG, "Setting line coding failed: %s", esp_err_to_name(coding_err));
    }
    if (modem_err != ESP_OK) {
        ESP_LOGE(TAG, "Setting DTR/RTS failed: %s", esp_err_to_name(modem_err));
    }
}


// USB host library event task: installs the host stack and keeps its event loop
// running for the whole app lifetime.
static void usb_lib_task(void *arg) {
    const usb_host_config_t host_config = {
        .skip_phy_setup = false,
        .intr_flags     = ESP_INTR_FLAG_LOWMED,
    };

    esp_err_t err = usb_host_install(&host_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "usb_host_install failed: %s", esp_err_to_name(err));
        s_usb_installed = false;
        vTaskDelete(NULL);
        return;
    }
    s_usb_installed = true;
    ESP_LOGI(TAG, "USB host installed");

    // A USB host client is required by the IDF 6 device-open API. Discovery is
    // polled, so the client has no work beyond keeping its event queue empty.
    const usb_host_client_config_t client_config = {
        .is_synchronous    = false,
        .max_num_event_msg = 5,
        .async =
            {
                .client_event_callback = usb_client_event_callback,
                .callback_arg          = NULL,
            },
    };
    err = usb_host_client_register(&client_config, &s_client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "usb_host_client_register failed: %s", esp_err_to_name(err));
        s_client_ready = false;
    } else {
        s_client_ready = true;
    }

    while (!s_stop) {
        uint32_t event_flags = 0;
        usb_host_lib_handle_events(pdMS_TO_TICKS(100), &event_flags);
        if (s_client_ready) {
            usb_host_client_handle_events(s_client, 0);
        }
    }

    if (s_client_ready) {
        usb_host_client_deregister(s_client);
        s_client_ready = false;
    }
    usb_host_uninstall();
    s_usb_installed = false;
    vTaskDelete(NULL);
}

// Periodically look for a serial adapter while none is connected. The task also
// runs the first open attempt after the host stack is ready.
static void serial_open_task(void *arg) {
    while (!s_stop) {
        if (s_usb_installed && !s_connected) {
            serial_try_open();
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    vTaskDelete(NULL);
}

// Start the USB host stack and the adapter discovery task.
esp_err_t serial_port_start(serial_rx_fn rx_cb, void *user_ctx) {
    if (s_usb_task != NULL) {
        return ESP_OK;  // Already started
    }

    s_rx_cb  = rx_cb;
    s_rx_ctx = user_ctx;
    s_stop   = false;

    if (s_lock == NULL) {
        s_lock = xSemaphoreCreateMutex();
        if (s_lock == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    memset(&s_status, 0, sizeof(s_status));
    s_status.baud       = s_line_baud;
    s_status.data_bits  = s_line_data_bits;
    s_status.parity     = s_line_parity;
    s_status.stop_bits  = s_line_stop_bits;
    s_status.last_error = ESP_OK;

    // The USB-A port has a current-limited boost converter that must be enabled
    // before the host stack starts.
    esp_err_t err = bsp_power_set_usb_host_boost_enabled(true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Enabling USB host boost failed: %s", esp_err_to_name(err));
    }

    BaseType_t created = xTaskCreatePinnedToCore(usb_lib_task, "usb_host", 4096, NULL, 3, &s_usb_task, 0);
    if (created != pdPASS) {
        ESP_LOGE(TAG, "Failed to create USB host task");
        return ESP_ERR_NO_MEM;
    }

    // Wait for usb_host_install() and the client registration to complete.
    for (int i = 0; i < 30 && (!s_usb_installed || !s_client_ready); i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!s_usb_installed || !s_client_ready) {
        return ESP_ERR_TIMEOUT;
    }

    err = cdc_acm_host_install(NULL);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "cdc_acm_host_install failed: %s", esp_err_to_name(err));
        return err;
    }

    created = xTaskCreatePinnedToCore(serial_open_task, "serial_open", 4096, NULL, 3, &s_open_task, 0);
    if (created != pdPASS) {
        ESP_LOGE(TAG, "Failed to create serial open task");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Waiting for a USB serial adapter on the USB-A port");
    return ESP_OK;
}

// Stop the adapter discovery loop and release the open device.
void serial_port_stop(void) {
    s_stop = true;

    cdc_acm_dev_hdl_t handle = NULL;
    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        handle             = s_handle;
        s_handle           = NULL;
        s_connected        = false;
        s_status.connected = false;
        xSemaphoreGive(s_lock);
    }
    if (handle != NULL) {
        cdc_acm_host_close(handle);
    }

    if (s_usb_task != NULL) {
        usb_host_lib_unblock();
    }

    bsp_power_set_usb_host_boost_enabled(false);
}

// Send bytes to the adapter.
esp_err_t serial_port_write(const uint8_t *data, size_t len, uint32_t timeout_ms) {
    if (data == NULL || len == 0) {
        return ESP_OK;
    }
    if (s_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    cdc_acm_dev_hdl_t handle = s_handle;
    xSemaphoreGive(s_lock);

    if (handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    // cdc_acm_host_data_tx_blocking takes a non-const pointer but does not modify
    // the payload.
    esp_err_t err = cdc_acm_host_data_tx_blocking(handle, (uint8_t *)(uintptr_t)data, len, timeout_ms);
    if (err == ESP_OK) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.tx_bytes += (uint32_t)len;
        xSemaphoreGive(s_lock);
    } else {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.last_error = err;
        xSemaphoreGive(s_lock);
    }
    return err;
}

// Set DTR and RTS on the open adapter. PL2303 adapters use their vendor
// control request; FTDI and CDC-ACM adapters use the CDC-ACM driver call.
esp_err_t serial_port_set_control(bool dtr, bool rts) {
    if (s_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cdc_acm_dev_hdl_t handle        = s_handle;
    serial_driver_t   driver        = s_status.driver;
    uint8_t           interface_num = s_interface_num;
    xSemaphoreGive(s_lock);
    if (handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (driver == SERIAL_DRIVER_PL2303) {
        return pl2303_set_control_lines(handle, interface_num, dtr, rts);
    }
    return cdc_acm_host_set_control_line_state(handle, dtr, rts);
}

// Change the configured line settings and apply them immediately when a device
// is currently open. Invalid values are rejected before anything is stored.
esp_err_t serial_port_set_line_settings(uint32_t baud, uint8_t data_bits, uint8_t parity, uint8_t stop_bits) {
    if (baud < 300 || baud > 921600 || data_bits < 7 || data_bits > 8 || parity > 2 || stop_bits < 1 ||
        stop_bits > 2) {
        return ESP_ERR_INVALID_ARG;
    }

    s_line_baud      = baud;
    s_line_data_bits = data_bits;
    s_line_parity    = parity;
    s_line_stop_bits = stop_bits;

    cdc_acm_dev_hdl_t handle        = NULL;
    serial_driver_t   driver        = SERIAL_DRIVER_NONE;
    uint8_t           interface_num = 0;
    pl2303_type_t     pl2303_type   = PL2303_TYPE_UNSUPPORTED;
    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.baud      = baud;
        s_status.data_bits = data_bits;
        s_status.parity    = parity;
        s_status.stop_bits = stop_bits;
        handle             = s_handle;
        driver             = s_status.driver;
        interface_num      = s_interface_num;
        pl2303_type        = s_pl2303_type;
        xSemaphoreGive(s_lock);
    }

    if (handle == NULL) {
        return ESP_OK;
    }

    esp_err_t err;
    if (driver == SERIAL_DRIVER_PL2303) {
        err = pl2303_set_line_coding(handle, pl2303_type, interface_num, baud, data_bits, parity, stop_bits);
    } else {
        cdc_acm_line_coding_t coding = build_line_coding();
        err                         = cdc_acm_host_line_coding_set(handle, &coding);
    }
    if (err != ESP_OK) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.last_error = err;
        xSemaphoreGive(s_lock);
        ESP_LOGW(TAG, "Applying line settings failed: %s", esp_err_to_name(err));
    }
    return err;
}

// Copy the configured line settings to the caller.
void serial_port_get_line_settings(uint32_t *out_baud, uint8_t *out_data_bits, uint8_t *out_parity,
                                   uint8_t *out_stop_bits) {
    if (out_baud != NULL) {
        *out_baud = s_line_baud;
    }
    if (out_data_bits != NULL) {
        *out_data_bits = s_line_data_bits;
    }
    if (out_parity != NULL) {
        *out_parity = s_line_parity;
    }
    if (out_stop_bits != NULL) {
        *out_stop_bits = s_line_stop_bits;
    }
}

// Copy the current status snapshot.
void serial_port_get_status(serial_status_t *out_status) {
    if (out_status == NULL) {
        return;
    }
    if (s_lock == NULL) {
        memset(out_status, 0, sizeof(*out_status));
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out_status = s_status;
    xSemaphoreGive(s_lock);
}

// Convenience connection check.
bool serial_port_is_connected(void) {
    return s_connected;
}

