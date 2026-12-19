# SPDX-License-Identifier: MIT
# Purpose: register the serial terminal sources and their component requirements.
# Relation: main.c is the entry point; terminal.c renders ANSI output; serial_port.c
# owns the USB host/serial adapter; host_console.c is the debug command channel.
idf_component_register(
    SRCS
        "main.c"
        "terminal.c"
        "serial_port.c"
        "host_console.c"
        "settings.c"
        "ui_icons.c"
        "terminal_font.c"
        "roboto_mono.c"
    INCLUDE_DIRS
        "."
    PRIV_REQUIRES
        badge-bsp
        esp_lcd
        nvs_flash
        usb_host_cdc_acm
        usb_host_ftdi_vcp
        usb_host_ch34x_vcp
)

# Keep the build resilient to minor warnings in third-party BSP headers.
idf_build_set_property(COMPILE_OPTIONS "-Wno-error=unused-variable" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-Wno-error=unused-const-variable" APPEND)
