# Commodore 64 emulator

This application is a functional C64 emulator that run on Tanmatsu.

## Usage

### Accessing the menu 

Press the 'purple diamond' button or the power button at any time to open or close the menu.

### Navigation

The following keys are used:

| Key            | Description                 |
| -------------- | --------------------------- |
| Purple diamond | Show or hide menu           |
| Up/Down        | Move up and down the menus. Hold to go on, faster after a second. |
| Left/Right     | One screen up or down       |
| A-Z, 0-9       | In a list: to the next name that starts with it |
| Enter          | Activate a menu item        |
| ESC            | Go back one menu up         |
| Fn+F2          | Press the KCS Power Cartridge's button |


Since the menu structure is still being developed, I'm going to not document more details at this time.

## Games / Sofware

### Supported file formats

| Format   | Support                                                        |
| -------- | -------------------------------------------------------------- |
| **.PRG** | Loaded straight into memory.                                   |
| **.T64** | Pick a program from the tape container.                        |
| **.D64** | Mounted as drive 8, or on an emulated real 1541.               |
| **.TAP** | Played on an emulated datasette, with ROM and turbo loaders.   |
| **.CRT** | Most game cartridges (normal, Ocean, Magic Desk, EasyFlash...) |

### Loading files

- Put your files in a directory named 'c64prg' on the SD card.

- Open the menu, select 'Load file', and pick a file. A USB drive works the same
  way through 'Load file from USB disk'.

- A BASIC program starts by itself after loading. A .tap is played with LOAD
  typed for you; the menu shows the tape position and has PLAY, STOP and rewind.

- A .crt goes in the expansion port and the C64 resets into it.

- With a KCS Power Cartridge in the port, 'Freeze' in the menu or Fn+F2 stops the
  running program and shows the cartridge's menu. CONTINUE goes on with it.
  Backups to disk or tape do not work.

### Joystick emulation

The original commodore 64 had two joystick ports namely '1' and '2'.
Because some games use port one and others two, switching the joystick between ports is needed.

In order to enable the Joystick, the 'keyboard joystick' option in the main menu needs to be set to 'yes'.

Selecting the joystick port is done using the 'F5' or 'blue tri-lobe' key.

Indicators of joystick status and port will be added to the software in the future.

#### Joystick key bindings

| key               | Joystick function                |
| ----------------- | -------------------------------- |
| Arrow up          | UP                               |
| Arrow down        | DOWN                             |
| Arrow left        | LEFT                             |
| Arrow right       | RIGHT                            |
| Left SHIFT        | FIRE button                      |
| F5 / Blue diamond | Switch joystick between port 1/2 |


# Source code

Repository: https://github.com/Nicolai-Electronics/tanmatsu-c64

# Copyright statements & license

Copyright (C) 2026 Nicolai Electronics
Copyright (C) 2025 Ranzbak Badge.Team
Copyright (C) 2024 retroelec retroelec42@gmail.com

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later version.

The Commodore name and logo are registered trademarks of Commodore International Corporation.

All organization names, logos, trademarks and artwork including but not limited to the Nicolai Electronics, Commodore, C= and Tanmatsu branding are all rights reserved for their respective owners and may not be reproduced on derrivative works.
