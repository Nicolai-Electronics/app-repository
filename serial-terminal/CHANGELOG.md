---
title: Changelog
---

# Changelog

### Version 2.0.0  
2026-12-18T22:55:07+01:00  
Prepares the first Tanmatsu application gallery release for the app under author `PsychiC` with revision 13.  
The release package adds 16, 32 and 64 px application icons and a `license_file` entry pointing at [./release/LICENSE](<./release/LICENSE>).  

### Version 1.9.0  
2026-12-18T22:46:19+01:00  
Hardens font switching by moving the terminal rebuild into the UI task and protecting the terminal pointer with a mutex, so font changes cannot race with rendering or USB receive callbacks.  
The USB-C console also accepts `FONT:<family 0-1> <size>` and `MENU` for validation and diagnostics.  

### Version 1.8.1  
2026-12-18T22:31:57+01:00  
Fixes double input on Backspace and Tab: the Tanmatsu BSP delivers both a KEYBOARD event (ASCII `\b` / `\t`) and a NAVIGATION event for those keys, and the app sent 0x7F / 0x09 from both handlers, so one key press erased two characters on the remote console.  
The navigation copies are now ignored; the keyboard handler keeps sending 0x7F / 0x09 once, including key repeat and local echo.  
After installing the build as AppFS version 10, `STATUS` on the USB-C console reported `connected=1 driver=ftdi vidpid=0403:6001 bcd=0600 baud=9600 8-N-1 rx=0 tx=0 last_error=ESP_OK` (`serial-terminal-status-2026-12-18-3.log`).  

### Version 1.8.0  
2026-12-18T22:14:55+01:00  
Adds a `Font` settings row to switch between `Sky Mono` and `Roboto Mono`.  
Roboto Mono is embedded as exact-size PAX bitmap fonts for 8, 12, 14, 20 and 24 px, derived from RobotoMono-Regular.ttf under the SIL Open Font License 1.1 ([./source/LICENSE-RobotoMono.txt](<./source/LICENSE-RobotoMono.txt>)).  
Changing the font snaps the current size to the nearest size supported by the selected font and rebuilds the terminal grid.  
On device, `Roboto Mono 14 px` reported `Terminal grid 88x23, Roboto Mono 14 px, cell 9.0x17.0`, `Roboto Mono 8 px` reported `Terminal grid 128x39, Roboto Mono 8 px, cell 5.0x10.0`, and `Sky Mono 15 px` reported `Terminal grid 67x26, Sky Mono 15 px, cell 11.7x15.0`.  

### Version 1.7.0  
2026-12-18T22:00:34+01:00  
Adds font sizes 12, 15, 21 and 24 px, so the settings menu offers 9, 12, 15, 18, 21, 24 and 27 as plain numbers.  
The old three-step `fscale` NVS value is migrated to the matching pixel size in the new `fsize` key.  
On device the old `fscale=3` migrated to `Terminal grid 37x14, font 27 px, cell 21.0x27.0`, and `fsize=12` produced `Terminal grid 84x33, font 12 px, cell 9.3x12.0` with the FTDI adapter open.  

### Version 1.6.0  
2026-12-18T21:50:55+01:00  
Orders the shortcut hints with ⌘+ESC first, followed by the colored keys in keyboard order: ⌘+✕ clear, ⌘+△ reset, ⌘+☐ settings, ⌘+◯/☁ scroll and ⌘+◇ follow.  
The bare F1-F6 hotkeys, the ⌘ tap action, and the numeric shortcuts ⌘+2 through ⌘+0 were removed; echo and line ending remain in the settings menu.  
The status-bar hints and settings footer draw the ⌘ logo and the colored key logos with a small built-in PAX bitmap font in [./source/main/ui_icons.c](<./source/main/ui_icons.c>).  
The colored key logos are alpha masks derived from the launcher's `f1.png` to `f6.png` artwork, including the launcher's blue cloud for F5.  
The yellow square is U+2610 and the green circle is U+25EF, matching the glyph ranges in the icon font.  

### Version 1.4.0  
2026-12-18T20:51:00+01:00  
Adds CH340/CH341 support through the Espressif CH34x VCP driver and `LINE`/`QUIT` console commands.  
Before this change a CH340 USB-to-TTL adapter opened as generic CDC-ACM with `last_error=ESP_ERR_NOT_SUPPORTED`, so its line coding was never applied and the terminal showed garbage.  
With a CH340 adapter (`1A86:7523`, bcdDevice 0254) the app reported `connected=1 driver=ch34x vidpid=1A86:7523 bcd=0254 baud=115200 8-N-1 rx=10523 tx=2 last_error=ESP_OK`.  
The received stream became readable console text (`U-Boot 2018.01`, `DRAM: 512 MiB`, `NAND: 256 MiB`, `bcm4908_eth-0`) and `TX:`/`HEX:0d` sent two CR bytes.  
`LINE:9600 8 0 1` then `LINE:115200 8 0 1` changed the reported baud each time with `last_error=ESP_OK` and left 115200-8-N-1 stored in NVS.  

### Version 1.3.0  
2026-12-18T17:05:45+01:00  
Adds PL2303 support for the ATEN UC232A (`0557:2008`, bcdDevice 0300).  
The app opens the bulk interface, runs the PL2303 vendor startup sequence, sends `SET_LINE_REQUEST` for the configured line settings and asserts DTR/RTS with `SET_CONTROL_REQUEST`.  
With the ATEN adapter connected to a console port, `STATUS` reported `connected=1 driver=pl2303 vidpid=0557:2008 bcd=0300 baud=9600 8-N-1 rx=17 tx=2 last_error=ESP_OK`.  
Sending `TX:` and `HEX:0d` produced two CR bytes on the adapter and the console port replied with `ap630 login: `.  

### Version 1.2.0  
2026-12-07T01:23:39+01:00  
Uses integer font scales (9, 18 and 27 px) so the bitmap mono font stays crisp, adds F1-F6 shortcuts, a ⌘+ESC quit, a follow-output toggle and a font-size row in the settings menu.  
The 800x480 rotated panel gives a 56x22 grid at the default 18 px size.  
`STATUS` on the USB-C console reports `connected=1 driver=ftdi baud=9600 8-N-1 last_error=ESP_OK`, and line, font and follow settings are stored in NVS.  
