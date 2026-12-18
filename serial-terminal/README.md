---
title: Serial terminal
---

# Serial terminal

AppFS application for Tanmatsu that turns the USB-A host port into a serial console.  
It targets USB-to-serial adapters and network-device console ports with configurable line settings (9600-8-N-1 by default).  

## Supported adapters

- FTDI FT232R and FT231 through the Espressif FTDI VCP driver.
- CH340 and CH341 adapters through the Espressif CH34x VCP driver (`1A86:7523`, `1A86:7522`, `1A86:5523`).
- PL2303 adapters through vendor control requests on the CDC-ACM bulk transport: ATEN UC232A (`0557:2008`) and Prolific PL2303 (`067B:2303`).
- CDC-ACM devices and vendor devices exposing a bulk IN/OUT pair through the generic CDC-ACM host driver.
- The adapter is detected automatically; FTDI VID:PID 0403:6001 is preferred, then PL2303, then CH34x, then CDC-ACM.
- ATEN UC232A puts its interrupt endpoint on interface 0 and its bulk pair on interface 1; the app tries interface 0 and falls back to interface 1, then sends the PL2303 startup, line-coding and DTR/RTS requests on the opened interface.

## Build

The source lives in [./source/](<./source/>).  
Run the commands below from this folder.  
Use the Docker wrapper so the host only needs Docker:  

```bash
./scripts/build-serial-terminal.sh
```

The build produces `source/build/tanmatsu/application.bin`.  
A local ESP-IDF v6.0.2 installation can also run `make build` in the source directory.  
The packaged binary from the validated build is kept in [./release/application.bin](<./release/application.bin>), with its metadata in [./release/metadata.json](<./release/metadata.json>).  

## Install

1. Put the launcher in BadgeLink mode: press F6 on the launcher home screen, or send `BADGELINK` on the USB-C console.
2. Run the installer with the BadgeLink CLI path:

```bash
BADGELINK=/path/to/badgelink/tools/badgelink.sh ./scripts/install-serial-terminal.sh
```

The app is uploaded as AppFS slug `serialterminal` and started immediately.  
It appears in the launcher app list afterwards.  

## Controls

| Key                          | Action                                      |
| ---------------------------- | ------------------------------------------- |
| ⌘ + ESC                      | exit to launcher (deliberate quit)          |
| ⌘ + ✕ (red, F1)              | clear the screen                            |
| ⌘ + △ (orange, F2)           | reset the terminal                          |
| ⌘ + ☐ (yellow, F3)           | open or close the settings menu             |
| ⌘ + ◯ (green, F4)            | page up                                     |
| ⌘ + ☁ (blue, F5)             | page down                                   |
| ⌘ + ◇ (magenta, F6)          | follow output on/off                        |
| Ctrl+key                     | sends the matching control character        |
| Arrows                       | send ANSI cursor sequences                  |

The colored icon keys along the top row are the F1-F6 keys; their functions only run in combination with the ⌘ key, shown as the ⌘ logo on screen.  
F1-F6 without ⌘ do nothing, and tapping ⌘ alone has no action.  
⌘+ESC is the only quit shortcut, so a stray key press cannot leave the app.  

The status bar shows adapter, VID:PID, line settings and RX/TX byte counters.  
Received output is rendered as an 80-column-or-wider ANSI terminal with 300 lines of scrollback.  
ANSI cursor movement, erase, colour and cursor-position queries are implemented; non-ASCII glyphs display as `?`.  

## Settings menu

Press ⌘+☐ (yellow square) to open the settings menu.  
The menu edits the live line settings; changes are applied to an open adapter immediately and stored in NVS, so they survive restarts and app updates.  

| Row         | Values                                              |
| ----------- | --------------------------------------------------- |
| Baud rate   | 300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400 |
| Data bits   | 7 or 8                                              |
| Parity      | None, Odd, Even                                     |
| Stop bits   | 1 or 2                                              |
| Font        | Sky Mono or Roboto Mono                             |
| Font size   | Sky Mono: 9, 12, 15, 18, 21, 24, 27; Roboto Mono: 8, 12, 14, 20, 24 |
| Local echo  | On or Off                                           |
| Line ending | CR or CRLF                                          |

UP/DOWN selects a row, LEFT/RIGHT changes the value, RETURN advances it, and ESC or ⌘+☐ closes the menu.  
Local echo and line ending are changed in the settings menu; the former numeric shortcuts were removed.  
The terminal can use the built-in PAX mono font (`Sky Mono`) or the embedded `Roboto Mono` bitmap fonts.  
Sky Mono offers font sizes 9, 12, 15, 18, 21, 24 and 27 px; Roboto Mono offers 8, 12, 14, 20 and 24 px, each rasterised at the exact size.  
The menu displays font sizes as plain numbers, and switching font snaps the size to the nearest supported value for that font.  
At the default 18px Sky Mono size the 800x480 rotated panel gives a 56x22 grid; other font and size combinations choose their grid from the measured cell metrics.  
The app uses the same 24-bit framebuffer mode as the launcher.  

## Host validation channel

The USB-C USB-Serial/JTAG console stays available while the app runs.  
It accepts one command per line:  

- `TX:<text>` sends `<text>` plus CR to the USB-A adapter.
- `HEX:<hex>` sends raw bytes, for example `HEX:0d0a`.
- `STATUS` prints connection state, driver, VID:PID, line settings and counters.
- `LINE:<baud> <bits> <parity> <stop>` applies and stores line settings, for example `LINE:115200 8 0 1`.
- `FONT:<family 0-1> <size>` changes terminal font family (0 Sky Mono, 1 Roboto Mono) and size live.
- `MENU` opens or closes the settings overlay.
- `QUIT` exits to the launcher.

Received and transmitted bytes are mirrored as `RX`/`TX` lines with hex and ASCII.  
This makes it possible to validate the link without looking at the screen.  

```bash
./scripts/validate-serial-terminal.py --port /dev/ttyACM0 --seconds 10 \
  --send STATUS --send "TX:" --send HEX:0d
```

See [./CHANGELOG.md](<./CHANGELOG.md>) for version history and validation notes.  
The release package is under [./release/LICENSE](<./release/LICENSE>); the embedded Roboto Mono fonts use [./source/LICENSE-RobotoMono.txt](<./source/LICENSE-RobotoMono.txt>).  

