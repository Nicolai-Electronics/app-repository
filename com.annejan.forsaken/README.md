# Forsaken for the Tanmatsu

Forsaken (Probe Entertainment and Acclaim, 1998), the shooter on hoverbikes that fly in every direction, on the
[Tanmatsu](https://tanmatsu.cloud) badge (ESP32-P4, 32 MB PSRAM, 800x480, no graphics chip). The engine is
[ForsakenX](https://github.com/ForsakenX/forsaken), which a community has kept since 2007, with a renderer and a sound mixer of
this port. Both cores draw every picture in software, at 400x240, shown twice as large.

You need your own copy of the game, *Forsaken Remastered* from
[GOG](https://www.gog.com/en/game/forsaken). No file of it is in this repository or in the app.

## State

Version 0.1.1: single player, all 32 missions of Forsaken Remastered, with sound, music and saved games. What was tested, and how:

- **Nobody has played this version by hand.** It is 0.1.0 with one repair, in the load of a mission. On a PC, 20 seconds of each mission without a player ended
  in the same state with both. The tests on the badge below are of 0.1.0. Builds before 0.1.0 were played by hand, by the badge's owner on 28 December 2026: the menus with keys and gamepad,
  about two minutes in Volcano and, with build 9032019, 71 seconds in Bio-Lab, with a USB gamepad and with sound: "very playable".
- **By script on the badge, 29 December 2026** (build 4ba67e5, the same game with a log): 30 of the 32 missions. All 30 started, saved, loaded that save,
  showed all their rooms and left. No crash, no late refresh of the panel in 46,121, no gap in the music, never less than 6.6 MB of memory free.
- **By script on the badge, 29 December 2026, the release build** (commit 68bcdc5): nine missions with the same steps, among them the two that are not in those 30, Volcano and
  Tloloc Catacombs. All nine passed: no late refresh in 13,957, no gap in the music. So every mission has started, saved, loaded and shown its rooms on the badge.
- **By script on a PC**: all 32 missions start, save, load that save, show all their rooms and leave, also with address checks.
- **Nobody has played a mission to its end by hand yet.** That each mission can be ended was computed from the triggers, doors and
  enemies in its files. In the nine missions that this port had to repair for it, a test on the PC that kills the enemies
  one by one reached the end.
- **The boss of Ramqan's Lair and the Ghosts and shield turrets were only met by scripts.** How hard they are for a player is not known.

Pictures a second on the badge, by script (the middle one / the slowest tenth), in the first mission and in the five that are slowest in their rooms:

| Mission | Start place | All rooms |
|---|---|---|
| Volcano | 42 / 40 | 52 / 40 |
| Tube 64 | 34 / 32 | 35 / 21 |
| Bio-Lab | 23 / 22 | 26 / 21 |
| Fishy | 32 / 32 | 29 / 22 |
| Tloloc Temple | 33 / 32 | 30 / 23 |
| Abandoned Mines | 34 / 33 | 37 / 29 |

Volcano is from build 9032019, the others are from 4ba67e5. In the rooms the 30 missions run at 26 to 62, in the slowest tenth at 21 to 47. `NOTES.md` has the table of all 32.

## What is missing, and known faults

- **Five kinds of enemy.** Remastered took missions and enemies from the Nintendo 64 game, which this engine does not know. Three kinds
  were made for this port with the game's own models: the Ghost, the shield turret and the boss Ramqan. These five are still not there:

  | Enemy | Mission | How many |
  |---|---|---|
  | Manmech (boss) | Star Ship | 1 |
  | Cargo drone | Abandoned Mines | 1 |
  | Maldroid (boss) | Tloloc Catacombs | 1 |
  | Dreadnaught (boss) | Munitions Facility | 1 |
  | Enforcer | Bio-Lab, Power Core Station, Nuke 64 | 12, 6 and 4 |

  By computation these missions have an end without them.
- **The boss Ramqan** shoots from its own room into the arena and does not come down. In Remastered it jumps along a path; here it flies.
  Its strength is Remastered's, almost four times that of the strongest boss of the engine.
- The four missions with "64" in their names end three seconds after the last enemy. That rule was inferred from the files.
- No multiplayer, no bots, no films.
- The game was played with one kind of USB gamepad (Google Stadia). A USB mouse was tried on the PC only, with made-up input.
- **Loading a saved game takes 1.6 to 5.7 seconds**, with a picture that stands still. In 0.1.0 it was 13 seconds in Ramqan's Lair, 10.5 in Old Power Station and
  8.5 in Tolchok Foundry. 0.1.1 repairs the cause: 2.5, 3.1 and 2.2 seconds.
- The gamma setting shows from the next mission on.
- A saved game of another version of the engine is refused; its line says "too old to load".

## The game's files

`tools/mkcard.py` makes the folder for the SD card from your copy. It needs Python 3 with [Pillow](https://pypi.org/project/pillow/),
the font DejaVu Sans Mono Bold (for the letters of the menus) and, for the music, [ffmpeg](https://ffmpeg.org/). It needs about 1.2 GB of
disk space while it works. It does not change your copy.

1. Get this repository: `git clone https://github.com/annejan/tanmatsu-forsaken`, or "Download ZIP" on its page.
2. Get the parts:
   - Debian, Ubuntu: `sudo apt install python3-pil fonts-dejavu-core ffmpeg`
   - macOS with Homebrew: `brew install python ffmpeg`, `python3 -m pip install Pillow`
   - Windows: Python from [python.org](https://www.python.org/), then `py -m pip install Pillow`; ffmpeg must be in the `PATH`
   - On macOS and Windows the font is not there: take `DejaVuSansMono-Bold.ttf` from [dejavu-fonts.github.io](https://dejavu-fonts.github.io/) and put
     it in the folder where you type the next command.
3. Run the tool:
   - Linux: `python3 tanmatsu-forsaken/tools/mkcard.py forsaken_en_1_4_1_22929.sh`. GOG's installer for Linux need not be run.
   - Windows, macOS: install the game first, then give the tool its folder:
     `py tanmatsu-forsaken\tools\mkcard.py "C:\GOG Games\Forsaken"`, or `python3 tanmatsu-forsaken/tools/mkcard.py <folder>`
4. Copy the folder `card/forsaken` to the SD card, so that this is there:

```
/sd/forsaken/data.fpk     144 MB, needed
/sd/forsaken/music/       27.5 MB, 16 tracks; without it the game has no music
```

Use a card reader: over USB this takes most of an hour. The tool was tried on Linux with GOG's installer 1.4.1 (22929), from an empty folder
to a card's folder that runs on the PC. **The Windows and macOS editions and systems were not tried.** The tool looks for
`ForsakenEX.kpf` and the `.ogg` files of the music in any folder below the one that you give; if it does not find them in yours, please say so
in an issue. The 1998 CD is not supported.

The app makes the folders `configs`, `pilots` (your settings), `savegame`, `scripts` and `logs` beside these files. When the game's files are not
there it says what is missing.

## Controls

All of them can be changed in the game: Set Up Biker, or F1 in flight. Menus work with the keys alone and with the gamepad alone.

| | Badge or USB keyboard | USB gamepad | USB mouse |
|---|---|---|---|
| Turn, pitch | arrows | right stick | move |
| Forward, back | W, S | left stick up, down | |
| Slide left, right | A, D | left stick, d-pad | |
| Slide up, down | C, X | d-pad | |
| Roll | Q, E | shoulders | |
| First weapon | left part of the space bar, Ctrl | A or right trigger | left |
| Second weapon | middle and right part of the space bar | B or left trigger | right |
| Mine | F | Y | middle |
| Turbo | left Shift | X | |
| Next first, second weapon | comma, period | press left, right stick | wheel up, down |
| Choose a weapon | 1 to 6; 7 to 0, -, =, Y, U, I | | |
| Rear view, headlight | R, H | Select, - | |
| Menu | Esc | Start | |
| Controls, options, load, save | F1, F2, F3, F4 | | |
| In menus: move, choose, back | arrows, Enter, Esc | d-pad, A, B | |
| Volume | volume keys, for this run | | |
| Back to the launcher | power button; it does not save | | |

"Show Frame Rate" is in the options. **Music is off at first:** Options, Sound FX and Music, then "music": Enter, left and right, Enter.

**Saving:** Esc, Save Game, or F4, in one of 16 places. The files are in `/sd/forsaken/savegame`, 0.25 to 1.3 MB each. Saving
took 0.3 to 1.3 seconds.

## Build

You need ESP-IDF 6.0.2 (its path in `.IDF_PATH`).

```
git clone --recurse-submodules https://github.com/annejan/tanmatsu-forsaken
cd tanmatsu-forsaken
tools/get_engine.sh          # ForsakenX at the commit that patches/engine.patch is for, to work/engine
make build                   # build/tanmatsu/application.bin, writes /sd/forsaken/forsaken-log.txt
make build RELEASE=1         # build/tanmatsu-release/application.bin, no log
make build TEST=1            # build/tanmatsu-test/application.bin, for scripts: writes only in /sd/forsaken/test
make badgelink install run   # over badgelink; never over a serial port
```

`host/port/build.sh` builds the same game as a 32-bit PC program without a window. `run.txt` in the game's folder starts missions with nobody at the
keys, also in a release build; `components/forsaken/port/run.c` lists its words. `NOTES.md` has the measurements and what was repaired, `SCOUT.md` the
study from before the port.

## Licence

**The engine's licence is only partly clear.** ForsakenX is published with the text of the GNU General Public License, version 2, and this notice
before it (its file `LICENSE`):

> The original source code is considered Abandonware.
>
> The code has been heavily modified and extended from its original state, many parts are complete works of our own, however some sections
> of original code remain.
>
> Therefore, if you wish to reuse any part of this project you should check the commit log information to determine whether a specific code
> segment is definitely covered by the GPL.

So the community's own work is under the GPL. For the code of 1998 that is still in it, no release under a free licence by its owners is
known. The app is published under the engine's terms, GPL-2.0-only as a whole, as far as they reach.

This port's own files are under the MIT licence or the GPL, as their first lines say. `LICENSE` lists every part with its licence, `LICENSES/` has the
texts, and `metadata/LICENSE` is both together, for the package. `tools/reuse-check.sh` checks it.

The app links ForsakenX, which is GPL-2.0-only, with ESP-IDF, most of which is under the Apache License 2.0;
the Free Software Foundation and the Apache Software Foundation both describe these two licences as not
compatible with each other.

The icon is drawn by `tools/mkicon.py`, without any picture of the game. This port is not made or endorsed by the ForsakenX project, by Nightdive
Studios or by the owners of Forsaken, to whom the name belongs.
