# Tanmatsu logic analyzer

An 8-channel logic analyzer app for the [Tanmatsu](https://docs.tanmatsu.cloud). It samples the eight data pins
of the CATT expansion connector with the ESP32-P4 Parallel IO (PARLIO) peripheral at up to 160 MHz, shows the
result in a zoomable waveform viewer, decodes UART, I2C and SPI, and saves captures as sigrok session files
that open in [PulseView](https://sigrok.org/wiki/PulseView).

* Sample rates from 160 kHz to 160 MHz, up to 24 M samples per capture (in PSRAM)
* Trigger on one pin: rising, falling or any edge, high or low level, with 0–90 % pre-trigger
* Live low-resolution view while capturing (up to 80 MHz), detailed view afterwards
* Cursors, edge jumping and pulse/frequency/duty-cycle measurement
* Up to 4 protocol decoders (UART, I2C, SPI) with freely assigned pins
* Save and load `.sr` files on the SD card or the internal FAT partition; files saved by PulseView load too
* Status LED A shows the capture state at a glance
* Built-in signal generator for a self-test without external hardware (a debug function, FN+F6)

## Connecting

| Channel | D0 | D1 | D2 | D3 | D4 | D5 | D6 | D7 |
|---------|----|----|----|----|----|----|----|----|
| GPIO    | 13 | 34 | 5  | 3  | 12 | 15 | 4  | 2  |

The inputs are ESP32-P4 GPIOs: use 3.3 V logic signals, the pins are not 5 V tolerant. Connect the ground of the
circuit under test to the Tanmatsu ground. D0 and D4 are also the CATT I2C bus; the app switches that bus off and
uses all eight pins as plain inputs. Pull-ups or pull-downs on all inputs can be enabled in the capture settings
(F3, "Input bias"), which keeps unconnected pins at a defined level.

## Using it

The bar at the bottom shows the function keys by the symbols printed on them: F1 cross, F2 triangle, F3 square,
F4 circle, F5 clover, F6 diamond. The symbols are the launcher's icons in `/int/icons`; if they are missing, the
key names are shown instead.

| Key | Action |
|-----|--------|
| F2 / Space | start a capture, or stop the running one (Esc also stops) |
| F3 | capture settings: sample rate, number of samples, trigger, pre-trigger, input bias |
| F4 | protocol decoders |
| F5 | files: save, load and delete `.sr` files |
| F6 | tools: system information, reset settings (FN+F6 adds the signal generator) |
| H or ? | list of all keys |
| F1 | back to the launcher |

In the waveform view:

| Key | Action |
|-----|--------|
| Left / Right | pan (with Shift: one screen) |
| Up / Down | select a channel or a decoder row |
| + / - | zoom in / out around the centre line; `0` fits the whole capture |
| Home / End, t | go to the start / end, go to the trigger |
| , / . | previous / next edge of the selected channel, or annotation of the selected decoder row |
| a / b, z / x | put cursor A / B at the centre line, zoom to the cursors / clear them |
| m (or Enter on a channel) | measure pulse width, frequency and duty cycle at the centre line |
| l (or Enter on a decoder row) | list the annotations of a decoder row; Enter goes to one |

**Capturing.** Without a trigger the capture starts at once and stops when the buffer is full. With a trigger
the app first fills the pre-trigger part, then waits for the trigger condition on the chosen pin (ARMED) and
stops after the post-trigger part. The trigger position is the first sample that matches the condition and is
marked in the view. Stopping a capture early keeps the samples taken so far.

**Status LED.** LED A next to the screen follows the capture:

| LED A | Meaning |
|-------|---------|
| off | no capture yet, or a file is loaded |
| orange | waiting for the trigger (also while the pre-trigger part fills) |
| green | capturing |
| red | the capture has stopped and is on the screen (also after an error) |

It also follows captures started from the debug console. LED B is not used.

**Live view.** Up to 80 MHz the screen shows the newest samples while capturing. At 160 MHz the capture needs
the whole memory bus, so the display pauses until the capture ends (the settings dialog says so when 160 MHz is
selected). If samples are lost anyway, the app shows a warning; choose a lower rate in that case.

**Decoders.** F4 lists four decoder slots. Enter edits a slot: the type, the pins and the options.
* UART: RX pin, baud rate (presets or typed in), 5–9 data bits, parity, 1/1.5/2 stop bits, bit order and
  inverted (idle low) signals. Parity and framing errors are marked.
* I2C: SCL and SDA. Start, repeated start, stop, address with read/write, data, ACK/NACK.
* SPI: CLK and optional MOSI, MISO and CS, mode 0–3, CS polarity, 4–16 bit words, bit order.

Each decoder shows its data as hex, ASCII, decimal or binary.

The decoders run after every capture or load and whenever their settings change. Their results are shown as
rows below the channels, and the pin names (e.g. "D5 SCL") are shown next to the channels.

**Files.** F5 selects the location (SD card or internal storage; Left/Right switches) and shows the files in
`/sd/logic` or `/int/logic`. "Save capture" writes the current data under the name shown (`capture_NNNN.sr` by
default; Enter edits it). Enter on a file loads it, Backspace deletes it. The internal partition is only a few
MB, so large captures belong on the SD card.

The files are sigrok session files (srzip version 2), so they open in PulseView and sigrok-cli. Channel names
include the decoder pin names. Files saved by PulseView (compressed) load as well. Files with more than 8
channels keep the first 8, and files larger than the capture buffer are cut off with a warning. Channel names
from a loaded file are shown for channels that no decoder uses.

**Signal generator.** A debug function: hold FN and press F6 to open the tools with the generator, which drives
D1–D7 with test signals so the analyzer can be tried without any wiring: UART 115200 8N1 on D1 ("Hello Tanmatsu! #n"), SPI mode 0 at 1 MHz on D2 (CLK), D3 (MOSI)
and D6 (CS), I2C at about 100 kHz on D5 (SCL) and D4 (SDA), and a square wave of 1 kHz to 10 MHz on D7. D0 is
never driven, so an external signal can stay connected there. Disconnect anything that drives D1–D7 before
starting the generator. While it runs, "GEN" shows in the top bar and plain F6 lists it as well, so it can always
be stopped.

## Building

The app uses ESP-IDF v6.0.2. The Makefile takes it from `~/.espressif/v6.0.2` (as the Espressif installer puts
it) or from `esp-idf/` in the project directory, which `make prepare` creates.

```sh
make build        # build for the Tanmatsu
make flash        # build and flash over USB (/dev/ttyACM0, or PORT=...)
make monitor      # serial monitor
```

`make format` formats the sources with clang-format. Settings changed with `make menuconfig` only end up in the
local `sdkconfig_tanmatsu`, which is ignored by git; copy lasting changes to `sdkconfigs/tanmatsu`.

## Releasing

Every push builds the launcher package: `metadata/` (`metadata.json` and the icons), `application.bin`, the
README, `LICENSE` and the licenses of the components in `LICENSES/`. Pushing a tag `vX.Y.Z` and making a release
for it sets the version in the packaged `metadata.json` to X.Y.Z, adds `tanmatsu.zip` to the release and opens
(or updates) a pull request on [the app repository](https://github.com/Nicolai-Electronics/app-repository) that
puts the package in `nl.nicolaielectronics.logicanalyzer/`. This needs the repository secret
`APP_REPOSITORY_TOKEN`: a token that may push branches to the app repository and open pull requests there.

## Development

`PLAN.md` describes the design: the capture engine, the trigger, memory bandwidth limits and the file format.

**Debug console.** The app has a line-based console on its USB serial port. `tools/la_remote.py` (Python 3 with
pyserial, plus Pillow for screenshots) drives it from a PC:

```sh
tools/la_remote.py monitor 10                    # show the log for 10 seconds
tools/la_remote.py keys f2 --shot screen.png     # press F2, then save a screenshot
tools/la_remote.py keys f6+fn                    # FN+F6: tools with the signal generator
tools/la_remote.py cmd "cap 80000000 1048576" "check" --wait 3   # capture from the console and analyse it
tools/la_remote.py fget /sd/logic/capture_0001.sr capture.sr     # download a file
tools/la_remote.py fput session.sr /sd/logic/session.sr          # upload a file, e.g. one saved by PulseView
```

`help` on the console lists all commands. `la_remote.py` opens the port without resetting the chip, so the
current capture and screen stay as they are.

**Host tests.** `tools/host_test/run.sh` compiles the decoders and the `.sr` reader/writer for the PC. It checks
them against libsigrok and libsigrokdecode on synthetic UART, I2C and SPI signals, including files written by
libsigrok's own srzip output (as PulseView writes them). It needs gcc, pkg-config, Python 3 and the development
files of libsigrok, libsigrokdecode, glib and zlib. Extra files, such as captures fetched from the device, can be
checked as well: `tools/host_test/run.sh capture.sr uart 0 115200 8 n 1 lsb`.

## License

Copyright 2027 Nicolai Electronics. This repository is licensed under the terms of the [MIT license](LICENSE).
The ESP-IDF components that the component manager downloads into `managed_components` keep their own licenses.
