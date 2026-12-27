# Tanmatsu PC-98

A NEC PC-9801 / PC-9821 emulator for the [Tanmatsu](https://docs.tanmatsu.cloud) (ESP32-P4, 800x480
display, QWERTY keyboard). The emulator core is [Neko Project 21/W](https://simk98.github.io/np21w/) (a
descendant of Neko Project II). The app contains two builds of that core, the *CPU engines*, and you
choose one in the settings:
- **286 engine** (default): the 80286/V30 CPU core (i286c), emulating a PC-9801VX. It is the fastest
  choice for PC-9801 software.
- **386 engine**: the IA-32 CPU core (i386c), emulating a PC-9821 with a 386, 486 or Pentium CPU. It
  adds an x87 FPU, IDE hard disks, an ATAPI CD-ROM drive, 256-colour graphics (PEGC), the 31 kHz
  display modes and up to 8 MB of extended memory. It needs more host time per instruction: a busy
  program runs in real time up to about 10 MHz, against about 15 MHz for the 286 engine.

Around the core this app adds:
- a display, sound, keyboard and storage port for the Tanmatsu, built on badge-bsp;
- a menu for disks, settings, save states and disk creation;
- a USB remote-control console for development.

## Status

Tested on a Tanmatsu (ESP32-P4 rev 1.3, 32 MB PSRAM).

**286 engine**, default settings (PC-9801VX, 80286 at 9.83 MHz, 640 KB + 3 MB, PC-9801-86 sound
board):

| Software | Speed | Frames drawn | Load of the emulator core (CPU 1) |
|---|---|---|---|
| FreeDOS(98) 2022, booted from floppy and from a hard disk image | 100 % | 56/s (all) | 0.73 at the prompt |
| ADV98 sample game (640x400, 16 of 4096 colours, kanji text) | 99-100 % | 56/s (all) | 0.15-0.30 |
| ELKS 0.9.2 for PC-98 | 100 % | 57/s (all) | 0.01 at the login prompt |
| `PC98TEST` (worst case: busy loop and a full-screen redraw every frame) | 100 % | about 32/s (auto frame skip) | 0.95 |
| `PC98TEST` at 14.7 MHz (CPU clock x6) | 92 % | 17/s | 1.00 |
| `PC98TEST` at 19.7 MHz (CPU clock x8) | 75 % | 14/s | 1.00 |

**386 engine**, default settings (PC-9821, i486DX at 7.37 MHz, 640 KB + 7 MB, PC-9801-86 sound
board) unless a CPU clock is given:

| Software | Speed | Frames drawn | Load of the emulator core (CPU 1) |
|---|---|---|---|
| FreeDOS(98), booted from floppy, with a hard disk image | 100 % | 56/s (all) | 0.77 at the prompt |
| FreeDOS(98) at 9.83 MHz (CPU clock x4) | 98 % | 56/s (all) | 1.00 at the prompt |
| ADV98 sample game at 9.83 MHz | 100 % | 56/s (all) | 0.37-0.57 |
| ELKS 0.9.2 for PC-98 | 100 % | 56/s (all) | 0.02 at the login prompt |
| `PC98TEST` (worst case) | 100 % | about 32/s (auto frame skip) | 0.94 |
| Touhou Gensoukyou ~ Lotus Land Story (Touhou 4, English patch; HDI with MS-DOS 6.20, HIMEM and EMM386, so the game runs in virtual-8086 mode): intro, title, menus | 100 % | 52-56/s | 0.72-0.92 |
| Touhou 4 at CPU clock x16 (39.3 MHz), stage 1, 90 s of play | 88 % on average (57-109 %); the game makes 46 of its 56 frames per second on average | about 21/s (every second frame while behind) | 1.00 |
| Touhou 4 at CPU clock x16, attract demo (two busy scenes of 1500 frames each) | 73 % and 59 % (67 % and 56 % with "Draw at page flip" off) | 14-18/s | 1.00 |

The FreeDOS prompt is a good worst case, because it polls the keyboard in a busy loop. The default CPU clock of the 386 engine, x3 (7.37 MHz), keeps the other tested software at full speed.

Touhou 4 needs more emulated CPU time than x3 gives it: at x3 the emulator keeps up, but the game itself drops frames. Set the CPU clock to x16 for it. The emulator then runs below real time in busy scenes (see the table), so the game and its music slow down there; menus, the intro and light scenes run at full speed.

When the emulator core is overloaded, the auto frame skip still draws every second frame. A drawn frame costs the emulator core about 4 ms; the settings "Draw 1/3" and "Draw 1/4" give a few percent more speed.

What has been checked on the device, with both engines unless noted:
- Text mode with kanji (using the free `FONT.BMP`, see below).
- 16-colour analog graphics.
- FM, SSG and beep sound at 11/22/44 kHz, with no underruns. The FM, SSG and rhythm synthesis runs on CPU 0: Touhou 4's music (PMD on the 86 board, 22 kHz) takes about 10 % of that core, and nothing of the emulator core. Recordings made with both settings of `dbg snddefer` (synthesis on CPU 0 or on CPU 1) are the same, sample for sample, apart from where they start.
- Floppy and SASI hard disk images.
- Creating new disk images from the menu, then partitioning, formatting and booting them under FreeDOS(98). Tested with a 40 MB HDI and an 80 MB NHD.
- Save states, quick save/load, auto-save across a restart, screenshots.
- Keeping the settings and disk selection across restarts.
- Leaving the app back to the launcher.
- Switching the CPU engine in the settings. The app restarts, and the settings and disks of both engines are kept.
- The sound boards Sound Blaster 16, 86 + SB16, 118 + SB16, 86 + 118 and Mate-X PCM boot and are detected by the core; their sound output was not tested with software.
- 386 engine:
  - Booting FreeDOS(98), ELKS, ADV98 and PC98TEST.
  - A SASI-format HDI image from the 286 engine (256-byte sectors), used as IDE disk 1: FreeDOS(98) finds the partition.
  - Creating a 512 MB VHD from the menu. The BIOS reports it as a 510 MB disk with 512-byte sectors (seen in `BTNPART`). Partitioning it was not tested.
  - Inserting an ISO image into the CD-ROM drive, then reading its volume descriptor with ATAPI commands from DEBUG. A DOS CD-ROM driver was not tested: the usual one, NEC's `NECCDD.SYS`, is not free.
  - The 256-colour packed-pixel mode (PEGC, 640x400), set up by hand with port writes.
  - Save states and reset.
  - Touhou 4 from an HDI with MS-DOS 6.20, HIMEM and EMM386 (virtual-8086 mode): the PMD music driver with the 86 board, the intro, title, character select, the attract demo and stage 1, played with both characters. Music and sound effects recorded with `arec`: no dropouts.

Limitations:
- **Speed:** the 286 engine runs the worst-case `PC98TEST` at 92 % at 14.7 MHz (CPU clock x6) and in real time at the default 9.83 MHz. The 386 engine manages about 7-10 MHz, which is slow for PC-9821 software written for a 25-100 MHz 486 or Pentium. Programs that wait with `HLT` or that redraw little can run faster. Touhou 4 runs its menus at full speed but its stages at 55-100 % (82 % on average in stage 1) at CPU clock x16. At CPU clock x2 (4.92 MHz) Touhou 4 stops after loading its music driver (older builds did the same).
- **386 engine:** Windows 3.1/95, protected-mode programs that use paging, and x87 FPU software were not tested; expect them to be slow. 640x480 (31 kHz) modes are shown 1:1 and hide the status bar; they were not tested with software. There is no PC-9821 BIOS ROM support for CD-ROM booting; DOS needs a CD-ROM driver (`NECCDD.SYS` + `MSCDEX`).
- **Not emulated:** network, the window accelerator boards (WAB, Cirrus Logic) and PCI devices. There is no host-file sharing either. The serial port, the printer port and the MIDI interface (MPU-PC98II) are present but not connected to anything: output to them is discarded.
- **Clock:** the emulated clock follows the Tanmatsu's clock (set by the launcher).

## What you need on the SD card

The app uses the SD card in the Tanmatsu (FAT/FAT32, mounted at `/sd`). It uses two folders:
- `/sd/apps/nl.nicolaielectronics.pc98/`, the app folder. The launcher fills and updates it when it installs
  the app: `FONT.BMP` and the PC98TEST disk (`PC98TEST.HDM`, `PC98TEST.D88`). The app only reads from it.
- `/sd/pc98/`, your own files. The app creates these folders on the first start:

```
/sd/pc98/                 settings (np2.cfg), optional ROM/font/sample files (below)
/sd/pc98/fdd/             floppy disk images
/sd/pc98/hdd/             hard disk images
/sd/pc98/cd/              CD-ROM images (386 engine)
/sd/pc98/states/          save states: state0.np2 ... state3.np2, state4.np2 = auto-save (286 engine),
                          state0-9821.np2 ... state4-9821.np2 (386 engine)
/sd/pc98/screenshots/     screenshots (shot0001.bmp, ...)
```

Each engine has its own save states: a state saved by one engine cannot be loaded by the other.

**Disk images.** Put them in `fdd/` or `hdd/`; the file browser can also open other folders.
- **Floppy images:** D88/88D/D98/98D, FDI, DCP/DCU, NFD, FDD (Virtual98), and raw sector images. Raw images are recognised by their size; the usual extensions are HDM, XDF, DUP, 2HD, TFD, HD4/HD5/HD9, H01, HDB, DDB, DD6/DD9, DIP, FIM, FLP, IMG and IMA. 2HD (1.25 MB), 2DD (640 KB) and 1.44 MB disks are supported.
- **Hard disk images:** HDI (Anex86), THD (T98), NHD (T98-Next), SLH (SL9821) and VHD (Virtual PC, fixed or dynamic; not differencing). The 286 engine attaches them as SASI drives, the 386 engine as IDE drives (primary master and slave). Images with 256-byte sectors (as made by the 286 engine's 20/40 MB SASI HDI choices) and with 512-byte sectors work with both engines.
- **CD-ROM images** (386 engine): ISO (`.iso`, `.img`), CUE/BIN (`.cue`, with its `.bin` file in the same folder), CloneCD (`.ccd`), `.cdm`, Alcohol (`.mds`) and Nero (`.nrg`). The CD-ROM drive is the IDE secondary master. DOS needs a CD-ROM driver for it: `NECCDD.SYS` (from a PC-9821 DOS or Windows installation) with `MSCDEX`.

**Files in `/sd/pc98/`** (all optional). A file that is not in `/sd/pc98/` is looked for in the app
folder, so your own copy of a file is used before the app's:

| File | What it is | Without it |
|---|---|---|
| `FONT.BMP` | 8x16 ANK and 16x16 kanji font. The app folder has one, built with `tools/mkfont.py` from public-domain fonts (see `tools/README-fonts.md`) | Kanji and other full-width characters are blank. ASCII and half-width kana show in the built-in 8x8 font, stretched to 16 lines |
| `FONT.ROM` | A dump of a real PC-98 font ROM (Virtual98 format), used for whatever `FONT.BMP` does not provide | — |
| `BIOS.ROM` | A dump of a real PC-98 BIOS (96 KB, E8000h-FFFFFh) | The built-in compatible BIOS of Neko Project is used. It boots DOS and most software. With the 386 engine the built-in BIOS also serves the IDE disks, so no IDE BIOS ROM is needed |
| `SOUND86.ROM` (-86, 26K + 86, 86 + Chibi-oto), `SOUND26.ROM` (-26K), `SOUND14.ROM` (-14), `SOUNDSPB.ROM` (Speak/Spark board), or `SOUND.ROM` as the fallback | Sound board BIOS dumps (16 KB) | Only an empty stub: programs that call the sound BIOS (INT D2h) get no sound. Programs that drive the sound chips directly, which is most games, are not affected. The PC-9801-118 and AMD-98 never load a sound BIOS |
| `2608_BD.WAV`, `2608_SD.WAV`, `2608_TOP.WAV`, `2608_HH.WAV`, `2608_TOM.WAV`, `2608_RIM.WAV` | YM2608 (OPNA) rhythm samples | The OPNA rhythm (drum) channel is silent; FM, SSG and ADPCM still play |

ROM dumps are copyrighted: use dumps of your own machine. The font is read once when the app
starts; restart the app after copying a font. An `ITF.ROM` dump is not used: this build always uses
Neko Project's built-in initial test firmware.

### Free test material

These were used for the tests above and can be downloaded freely:
- **FreeDOS(98)** ([project page](http://bauxite.sakura.ne.jp/software/dos/freedos.htm); the tested image is `fd98_2hd.img` from `fd98_2hd144_20220123.zip` in the [lpproj/fdkernel releases](https://github.com/lpproj/fdkernel/releases), GPL). A bootable 2HD DOS for the PC-98, with `BTNPART` (partitions a hard disk), `SYS`, `FORMAT` and `EDLIN`.
- **ELKS** for PC-98 ([ELKS project](https://github.com/ghaerr/elks), GPL). A small Unix-like OS; use `fd1232-pc98.img` from the [releases](https://github.com/ghaerr/elks/releases) for 1.25 MB 2HD.
- **ADV98** (`ADV98.zip` from the [yarufu/pc98 releases](https://github.com/yarufu/pc98/releases), documentation on [pokug.net](https://pokug.net), MIT). A sample adventure game engine with 16-colour graphics. Copy it to a DOS hard disk and run `ADV98.EXE`.
- **PC98TEST**, built by `tools/mktestdisk.py build` from `tools/testdisk/*.asm` (needs `yasm`); it is in the app folder. A bootable test floppy that shows the text attributes, half-width kana, colour bars and moving graphics, and has keys for beep, FM, SSG and a CPU benchmark.

## Quick start

1. Insert an SD card and install the app with the launcher. The launcher also puts `FONT.BMP` and the
   PC98TEST disk in the app folder. (An app installed with `make install`, see *Building*, comes
   without them: copy `FONT.BMP` to `/sd/pc98/` for Japanese text.)
2. Copy bootable disk images to `/sd/pc98/fdd/`.
3. Start the app. On the first start no disk is configured, so the menu opens with
   *Floppy drive 1* selected. Press **Enter** and pick the image in the file browser. While no disk
   is inserted and `/sd/pc98/fdd/` is empty, the browser opens the app folder with the PC98TEST disk.
4. Choose *Resume*, or press **Esc** or tap **Meta**. The PC-98 boots from the floppy.

To use the 386 engine (PC-9821), open *Settings* → *Machine*, set *CPU engine* to *IA-32 (PC-9821)*,
leave the settings with **Esc** and choose *Restart now*.

Setting up a hard disk with FreeDOS(98):
1. Choose *Create disk image* → *Hard disk 40 MB* (386 engine: *Hard disk 128 MB*), keep or change the name, and choose *Use as hard disk 1* → *Reset now*.
2. Boot the FreeDOS(98) floppy and run `BTNPART`. Enter `80` (the first SASI disk) and confirm with `y`.
3. Reset, then run `SYS A: C:` and `COPY A:*.* C:\`.
4. Eject the floppy (menu → *Floppy drive 1* → *Eject*) and reset. The PC-98 boots from the hard disk, which is then drive A:.

## Using the emulator

### Menu

Tap the **Meta** key (on its own) to open or close the menu; the emulation pauses while it is
open. Use **Up/Down** to select, **Enter** to open or confirm, **Left/Right** to change a value,
**Fn+Up/Down** to page, and **Esc** to go back. The menu items:

- **Resume** returns to the emulation.
- **Floppy drive 1 / 2:** insert (file browser), eject or swap a disk. Floppies change immediately, as on the real machine.
- **Hard disk 1 / 2:** choose or remove a hard disk image. This takes effect after a reset; the menu offers to reset.
- **CD-ROM drive** (386 engine only): insert or eject a CD-ROM image. This takes effect immediately.
- **Save state / Load state:** four slots in `/sd/pc98/states/`. Slot 1 is also the quick save slot.
- **Settings** has five pages, listed below. Settings marked *(reset)* apply after a reset of the emulated machine; the menu asks when you leave it. *CPU engine* is marked *(restart)*: the app restarts to switch the engine, and the menu asks for that when you leave the settings.
- **Reset machine** is like pressing the reset button of the PC-98. When a different CPU engine is selected it offers the restart instead.
- **Create disk image** makes a blank 2HD or 2DD floppy (D88) or a hard disk. With the 286 engine: a 20/40 MB SASI hard disk (HDI) or an 80/128/256 MB hard disk (NHD). With the 386 engine: a 128 MB NHD, or a 256 MB / 512 MB / 1 GB / 2 GB VHD. A VHD is sparse, so it is created at once and takes only the space that has been written. The menu can then insert or attach the new image directly.
- **Help / key mapping** shows the current keyboard mapping.
- **About & licenses** shows the version, the emulated machine, the last measured speed and the licenses.
- **Exit to launcher**, with auto-save on, saves the machine state first.

In the file browser, type a letter to jump to the next file starting with it. **Backspace** goes
to the parent folder, and **Tab** shows all files instead of only disk images.

All settings and the disk selection are kept in `/sd/pc98/np2.cfg`. Floppy changes and settings
are saved when the menu closes; volume changes are saved a few seconds after the last key press.

### Settings

| Page | Setting | Values (default **bold**) | Applies |
|---|---|---|---|
| Machine | CPU engine | **80286 / V30 (PC-9801, fast)**, IA-32 (PC-9821) | restart |
| | Model (286 engine) | **PC-9801VX**, PC-9801VM, EPSON PC-286 | reset |
| | CPU type (386 engine) | Intel 80386 (no FPU), i486SX (no FPU), **i486DX**, Pentium, Pentium MMX, Pentium II | reset |
| | Base clock | **2.4576 MHz**, 1.9968 MHz | reset |
| | CPU clock (286 engine) | x1, x2, **x4 (9.83 MHz)**, x5, x6, x8, x10, x12, x16, x20 | reset |
| | CPU clock (386 engine) | x1, x2, **x3 (7.37 MHz)**, x4, x5, x6, x8, x10, x12, x16 | reset |
| | Extended memory (286 engine) | None, 1, 2, **3**, 4, 6, 8, 13 MB | reset |
| | Extended memory (386 engine) | None, 1, 2, 3, 4, 6, **7**, 8 MB | reset |
| | Real floppy seek timing | **Off**, On | live |
| Sound | Sound board | None, PC-9801-14, PC-9801-26K, **PC-9801-86**, 26K + 86, 86 + Chibi-oto, PC-9801-118, Speak board, Spark board, AMD-98, Sound Blaster 16, 86 + SB16, 118 + SB16, 86 + 118, Mate-X PCM | reset |
| | Sample rate | 11025, **22050**, 44100 Hz | reset |
| | Audio buffer | 40, 60, **80**, 100, 150, 200, 250 ms | reset |
| | Volume | 0-100 % (**60**) | live |
| | FM / SSG / ADPCM / PCM / Rhythm volume | 0-128 (**64**, rhythm **128**) | live |
| | Beep volume | Off, Low, Medium, **High** | live |
| Display | Scaling | 1:1, **Fit (keep aspect)**, Full screen (stretch) | live |
| | Status bar | Off, **On** | live |
| | Frame skip | **Auto**, every frame, 1/2, 1/3, 1/4 | live |
| | Draw at page flip | **On**, off | live |
| Input | Keyboard layout | **US (as printed)**, PC-98 JIS (positional) | live |
| | Arrow keys | **Cursor keys**, Numpad 8/4/6/2, Joystick, Mouse | live |
| | Space bar | **All Space**, NFER / Space / XFER | live |
| | Mouse speed | 1-10 (**4**) | live |
| System | Auto save/resume | **Off**, On | live |

*Restore defaults* resets all settings except the CPU engine; the disk selection is kept.

Notes:
- **CPU engine:** the Machine page shows the settings of the running engine. Each engine keeps its own machine settings and its own hard disk and CD-ROM selection in `np2.cfg` (the floppy drives are shared); the settings of the other engine are kept at the end of the file.
- **CPU type** (386 engine) sets what the CPU reports to software (CPUID, the 486 and Pentium instructions, the FPU). The speed depends only on the CPU clock.
- **Extended memory** (386 engine) is taken from the free PSRAM at every reset. If there is not enough, the core gets less; the header of the Settings screen shows the size in use. A larger size chosen during a session can stop short (for example 7 MB instead of 8 MB) because the free PSRAM is split into pieces by then; the chosen size is used from the next start of the application.
- **Frame skip, Auto:** emulation speed comes first. The picture is drawn as often as the CPU time left over allows: every frame for most software, fewer frames when the CPU is busy, but at least every third frame (18.8 per second). Drawing costs the emulator core little, because the picture is built on the other core, so skipping more frames would gain little speed and make the motion jerky. The status bar shows the speed and the frames drawn per second.
- **Draw at page flip:** a program that shows one graphics page while it draws on the other, and swaps them at least every third frame (most action games), gets its picture made at the moment of the swap, straight from the video memory without a copy. That is faster (about 5-8 % with Touhou 4 at x16) and shows each picture up to a frame earlier. Everything else (a single page swap, programs that draw on the visible page, BIOS graphics calls, mode changes) is drawn at the start of the vertical blanking exactly as Neko Project does. Text written between two swaps appears with the next swap, at most a few frames later. Turn the setting off if a program shows a wrong or late picture.
- **Status bar:** shows the floppies (with a `*` during access), HDD activity, the speed and the frames drawn. In *Fit* mode the picture is made a little smaller so that the bar fits below it. In *Full screen (stretch)* the picture fills the screen and the status bar is not shown; only short messages appear there.
- **Auto save/resume:** *Exit to launcher* saves the machine state, and the next start continues from it. The auto-save is used once; after that, the app boots normally. When a different CPU engine is selected for the next start, no auto-save is made (a state only works with the engine that saved it), and an auto-save left by the other engine is deleted.

### Keyboard

The Tanmatsu keyboard is mapped onto the PC-98 keyboard. *Help / key mapping* in the menu shows
the mapping for the current settings.

| Tanmatsu | PC-98 |
|---|---|
| Letters, digits, Esc, Tab, Return, Shift, Ctrl | same keys |
| Backspace | BS |
| F1-F6 | F1-F6 |
| Alt (left) | GRPH |
| Alt (right) | KANA (lock) |
| Space bar | Space. With *Space bar = NFER / Space / XFER*: left segment NFER, middle Space, right segment XFER |
| Arrows | cursor keys, or numpad 8/4/6/2, joystick or mouse (setting *Arrow keys*). In joystick and mouse mode Z and X are trigger 1/2 or the left/right button; Fn+Z / Fn+X type the letters |

With **Keyboard layout = US**, symbols type what is printed on the key, and `\` types the PC-98
Yen key (the DOS path separator). With KANA on or GRPH held, keys act as the PC-98 key in the same
position. With **PC-98 JIS**, every key acts as the PC-98 key in the same place: `=` is `^`,
`[` is `@`, `]` is `[`, `'` is `:`, `\` is `]`, and `` ` `` is Yen.

**Fn layer** (hold Fn):

| Keys | PC-98 | Keys | PC-98 |
|---|---|---|---|
| Fn+1 … Fn+0 | F1-F10 | Fn+F1 … Fn+F5 | VF1-VF5 |
| Fn+F6 | COPY | Fn+Esc | STOP |
| Fn+Tab | CAPS | Fn+- | _ |
| Fn+= | INS | Fn+Backspace | DEL |
| Fn+Up | ROLL DOWN (page up) | Fn+Down | ROLL UP (page down) |
| Fn+Left | HOME/CLR | Fn+Right | HELP |
| Fn+Space | left NFER, middle Space, right XFER | | |
| Fn+U I O P | numpad 7 8 9 * | Fn+J K L ; | numpad 4 5 6 + |
| Fn+M , . / | numpad 1 2 3 = | Fn+N | numpad 0 |
| Fn+[ ] | numpad - / | Fn+' \ | numpad , . |

**Emulator keys:**

| Keys | Action |
|---|---|
| Meta (tap alone) | open / close the menu |
| Meta+F1 / Meta+F2 | quick save / quick load (slot 1) |
| Meta+S | screenshot to `/sd/pc98/screenshots/` (BMP) |
| Meta+B | status bar on/off |
| Volume keys | output volume (5 % steps) |

Held keys repeat; CAPS and KANA are locks. Opening the menu releases all keys, so nothing stays
pressed in the emulated machine.

## Building and installing

Requirements: Linux or macOS, `make`, `git`, Python 3 and ESP-IDF v6.0.2. `make build` looks for
ESP-IDF in `./esp-idf`, then in `~/.espressif/v6.0.2/esp-idf`, or at the path in `IDF_PATH` /
`.IDF_PATH`; if none is found it stops with a hint. Install ESP-IDF with one of these:
- `make prepare` clones it into `./esp-idf` in this folder; its tools go to `~/.espressif/tools`.
- `make eim-sdk` installs it into `~/.espressif` with Espressif's `eim` installer, which must be installed first.

```sh
make build            # build build/tanmatsu/application.bin
make flash            # flash over USB (default port /dev/ttyACM0, override with PORT=...)
make install          # upload to the launcher's app storage with BadgeLink (run `make badgelink` once)
make run              # start the installed app through BadgeLink
make monitor          # serial log
```

`make flash` writes this project's bootloader and partition table, resets the OTA boot selection
and writes the app into the first OTA slot (0x20000). The Tanmatsu launcher normally lives in that
slot, so it is overwritten. Use `make install` to keep the launcher and start the emulator from its
app list.

The ESP-IDF settings are in `sdkconfigs/general` and `sdkconfigs/tanmatsu`. `sdkconfig_tanmatsu`
is generated from them on the first build. After changing `sdkconfigs/tanmatsu`, delete
`sdkconfig_tanmatsu` (or run `make clean`) so that the change takes effect. The app needs about
1.9 MB of flash (the OTA slot holds 2 MB). While it runs, about 4 MB of PSRAM is left free with the
386 engine and 7 MB of extended memory.

## Development tools

All tools are Python 3 scripts in `tools/`:
- `pc98ctl.py` needs `pyserial` (the ESP-IDF Python environment has it).
- `prof.py` needs the ESP-IDF RISC-V toolchain in `~/.espressif/tools` (the `nm` path is hard-coded) and `build/tanmatsu/application.elf`.
- `cc-check.py` needs one `make build` first.
- `mktestdisk.py build` needs `yasm`.

- **`pc98ctl.py`** controls the running emulator over the USB-Serial-JTAG port, without resetting the board. Examples:
  ```sh
  tools/pc98ctl.py stats                  # speed, frames drawn, core load, audio level, memory
  tools/pc98ctl.py text                   # text screen as ASCII
  tools/pc98ctl.py shot screen.png        # screenshot of the 800x480 screen
  tools/pc98ctl.py put game.hdi pc98/hdd/ # upload a file to the SD card (~480 KB/s)
  tools/pc98ctl.py fdd 0 pc98/fdd/disk.hdm && tools/pc98ctl.py reset
  tools/pc98ctl.py type 'dir\n'           # type on the PC-98 keyboard
  tools/pc98ctl.py nav meta               # press Tanmatsu keys (drives the menu)
  tools/pc98ctl.py cfg set multiple 6     # change a setting (keys as in np2.cfg; 386 engine: ia32_multiple)
  tools/pc98ctl.py raw "cd /sd/pc98/cd/game.iso"  # insert a CD-ROM image (386 engine)
  ```
  Run `tools/pc98ctl.py --help` for all commands. The protocol is described in `main/console.c`.
- **`pc98ctl.py raw "prof 5000 5000"`** samples the program counter of the emulator core for 5 s at 5 kHz into `/sd/pc98/prof.bin`. Download it with `get`, then `tools/prof.py prof.bin --top 30` prints the hottest functions. A third argument picks the core: `prof 5000 5000 0` samples CPU 0 (screen conversion, sound, menu).
- **`pc98ctl.py raw "arec 8000"`** records 8 s of the audio output, as the codec gets it, into `/sd/pc98/arec.wav` (at most 30 s).
- **`pc98ctl.py raw "dbg snddefer 0"`** renders all sound on CPU 1 again, as the original core does, from the next reset (`1` switches back). For comparing the two.
- **`mkfont.py`** builds `FONT.BMP` from the public-domain BDF fonts in `tools/fonts/`; `fontverify.py` checks it. See `tools/README-fonts.md`.
- **`mktestdisk.py`** builds the PC98TEST floppy, checks disk images and makes FAT12 data disks (`data-disk`) to copy files into the emulated PC-98.
- **`cc-check.py`** runs a quick syntax check of single source files using the compile database.
- **`tools/hostsim/`** builds the 386 engine for the PC (`make -C tools/hostsim NP2=$PWD/components/np2 O=/tmp/hostsim`) and runs it without a display: `hostsim --hdd game.hdi --frames 6000 --multiple 16 --hash-every 1` prints a checksum of the machine state and of the screen for every frame. Every speed-up below was accepted only if these lines stayed the same as those of the unmodified core. `ref/` holds the lines of four Touhou 4 runs. Useful switches: `--no-draw`, `--keys <script>`, `--no-idiom`, `--no-idleskip`, `--no-fastdraw` (generic screen conversion), `--drawmix <K>` (change the screen conversion every K frames), `--fastfuzz` (random instruction tests of the fast interpreter against the original one). See `tools/hostsim/README.md`.
- **Display tests on the PC:** `hostsim --drawlog FILE` writes a checksum of every picture made; `--lazydraw` holds each conversion job back until the core waits for it (the worst case of the worker on the other CPU core: the pictures must stay the same); `--flipdraw` turns the "Draw at page flip" path on (off by default in the tool so that the reference screen checksums stay valid; the machine state checksums are the same either way); `--drawsnap` and `--drawlive` force a plane copy for every picture or none.
- **`pc98ctl.py raw "dbg flipdraw <0|1>"`** switches "Draw at page flip" without saving it and prints its counters (pictures made at a flip, frames drawn again because the palette or scroll position changed right after it, flips that could not be drawn, frames that waited for a flip in vain).
- **`pc98ctl.py raw "dbg sdraw <n>"`** selects the screen conversion (0 normal, 3 the generic np2 functions, 4 without direct frames, 5 direct frames always from a copy of the planes) and **`dbg band 0`** writes the surface with the CPU instead of the DMA, for comparing speeds. `cache` and `l1test` print cache statistics.

## How it works

- **Two engines:** the core is compiled twice, once with the i286c CPU core and once with the IA-32 core and the PC-9821 features (`CPUCORE_IA32`, `SUPPORT_PC9821`, `SUPPORT_PEGC`, `SUPPORT_IDEIO`, ...). Each build is linked into one relocatable object in which only its engine table (`np2_engine_286` / `np2_engine_386`, `components/np2/port/np2engine.h`) stays global, so the two copies of the core do not clash. The port layer that does not depend on the core (display, sound, keyboard, file I/O) is compiled once. `port/dispatch.c` reads the `cpu` setting at start-up and forwards the public API (`include/np2emu.h`) to the selected engine. The memory of both engines stays reserved; only the selected one runs.
- **CPU 1** runs only the emulator: the CPU core and the chipset. The time is paced against the emulated 56.4 Hz vsync.
- **CPU 0** runs everything else:
  - building the picture of a frame in parallel with the next emulated frame. In the usual 8/16-colour modes CPU 1 only copies the planes of the lines to draw and builds the text layer; CPU 0 converts each line straight from the four planes to RGB565 (text is mixed in only where a character cell has any) into a small buffer in internal RAM, and the DMA copies that to the picture in PSRAM. Nothing of this goes through the L2 cache, which both cores share: written with the CPU, the picture took 31 ms per frame and cost the emulator core about 15 ms of its own time. In the monochrome and 256-colour modes CPU 1 converts the planes itself; with palette raster effects it does both steps;
  - synthesising the FM, SSG and rhythm sound. CPU 1 does not render these chips when the guest writes a register: it queues the write with its time stamp (a sample position), and the audio task applies the writes at those positions while it renders. The sound is the same as when it is rendered on CPU 1 (checked by recording both). ADPCM, PCM and beep are rendered as before;
  - scaling and rotating that picture into the portrait-mounted panel's framebuffers with the PPA (double buffered);
  - the audio stream to the ES8156 codec over I2S;
  - the menu, the keyboard and the USB console.
- **Memory:** the PC-98 memory, VRAM and the core's large tables live in PSRAM. For the 286 engine, the i286c CPU core, its memory accessors (`cpumem`), the event scheduler (`nevent`) and the interrupt controller (`pic`) are linked into internal RAM, together with the CPU registers and the event queue. For the 386 engine, only the CPU registers and the core's small hot variables are in internal RAM: its code runs from flash (mapped through PSRAM), because internal RAM has no room for it. The placement is set with the `HOT_TEXT` / `HOT_BSS` lists of `np2_add_engine()` in `components/np2/CMakeLists.txt`.
- **Port code:** the display, sound, input, file I/O, settings and timing for the core are in `components/np2/port/`. The menu and console are in `main/`.
- **Changes to the core:** the few changes to the Neko Project sources are marked `NP2_ASYNC_SDRAW`, `NP2_INLINE_MEMFAST` or "Tanmatsu" in comments. They cover the asynchronous screen conversion, the inlined memory fast path, integer beep mixing and profiling hooks. In addition:
  - `vram/makegrph.c` (graphics planes to pixels) was rewritten. It copies a line of the four planes to a local buffer before converting it: the planes lie a multiple of 32 KB apart, so reading them byte by byte evicted each other from the 2-way data cache. It converts only the changed bytes of a line and only the displayed width (80 bytes, not the 128 of the VRAM pitch). Under `NP2_ASYNC_SDRAW` it runs on CPU 0 in the screen job (`makegrph_defer`, `vram/scrndraw.c`). Together this took a full-screen conversion from about 17.5 ms to under 8 ms, off the emulator core;
  - for the speed of the 386 engine in real and virtual-8086 mode (`i386c/ia32/`), each checked on the PC harness to leave every frame's state unchanged: a second interpreter for the common instructions that works on a window of the code page without the per-instruction checks of the original (`fastexec.c`, with a 256-entry TLB); skipping of loops that only wait for an interrupt (`idleskip.c`); native versions of the game library's hottest loops, recognised by their bytes: sprite blit, tile scan, masked columns, VRAM word copy (`idiom.c`); and a direct 16x16 tile copy through the EGC (`mem/memegc.c`);
  - deferred sound register writes (`SOUND_DEFER` in `port/compiler.h`; `sound/sound.c`, `opngenc.c`, `psggenc.c`, `rhythmc.c`, `opna.c`), see above;
  - `sound/beep.h` lets the port set a smaller beep buffer (`BEEPDATACOUNT` in `port/compiler.h`);
  - two files got lower-case `#include` paths for case-sensitive file systems;
  - all sources were converted from Shift-JIS to UTF-8;
  - for the 386 engine: a direct-access table for plain memory between A4000h and the end of the HMA, and a one-page instruction fetch cache for real, virtual-8086 and protected mode (`i386c/cpumem.c`, `i386c/ia32/cpu_mem.c`), which together made the IA-32 core about a third faster on the device; the common case of the segment limit check inline (`CHECK_LIMIT_FAST`); empty SSE2 stubs so that the build works without SSE; `msgbox` goes to the log; GCC types in `wab/cirrus_vga_extern.h`; and the disk image creator uses a 1 MB buffer instead of 8 MB.

## License

This project is released under the **BSD 3-Clause License** (`LICENSE`), the license of the Neko
Project II / Neko Project 21/W emulator core it is built on. The porting work (`main/`,
`components/np2/port/`, `components/np2/include/`, `tools/`) is © 2027 Nicolai Electronics.

The firmware also contains the following components, all under permissive licenses:
- the IA-32 CPU core of Neko Project 21/W (BSD 2-Clause: NONAKA Kimihiro, SimK, Gocaine Project)
- Berkeley SoftFloat 3e, the x87 FPU of the 386 engine (BSD 3-Clause)
- one header of QEMU's Cirrus VGA emulation (MIT)
- ymfm (BSD 3-Clause)
- zlib (zlib license)
- parts of LIO (MIT)
- ESP-IDF and the Espressif LCD, touch and LED components (Apache 2.0)
- the FreeRTOS kernel (MIT), the picolibc C library (BSD), FatFs (BSD-style) and Mbed TLS (Apache 2.0), all part of ESP-IDF
- badge-bsp and the Tanmatsu drivers (MIT)
- the Bosch BMI270 API (BSD 3-Clause)
- pax-gfx (MIT) and the Saira fonts it contains (SIL Open Font License 1.1, `LICENSES/OFL-1.1-Saira.txt`)
- the GCC runtime libraries (GPL 3 with the GCC Runtime Library Exception, which allows this use)

`THIRD_PARTY_LICENSES.md` lists each one, with where to find its license text. Parts of Neko
Project 21/W under other licenses are not compiled in: the GPL MAME sound cores, the
non-commercial fmgen, and the GPL DOSBox-derived FPU emulators of the i386c core. The 386 engine
uses the BSD-licensed SoftFloat 3e FPU of Neko Project 21/W instead, which computes with the full
80-bit precision of the x87. The DOSBox versions calculate with the host's `double` type, which the
ESP32-P4 can only emulate in software, so they would not be faster here. So, apart from the GCC
runtime under its library exception, the firmware contains no GPL code and stays under the BSD
license. The CC0 license of the Tanmatsu template app this project started from does not apply to
this project.

FreeDOS(98) and ELKS (GPL) and ADV98 (MIT) are under their own licenses and are not part of this
repository. The PC98TEST disk is built from `tools/testdisk/` and falls under this project's
license. A `FONT.BMP` made with `tools/mkfont.py` carries the licenses of the fonts it was made from
(public domain, see `tools/README-fonts.md`; the fonts and their license texts are in `tools/fonts/`). It also carries the BSD license of the Neko Project
glyph tables (`font/fontdata.res`) that it copies.
