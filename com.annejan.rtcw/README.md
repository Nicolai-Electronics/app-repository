# Return to Castle Wolfenstein for the Tanmatsu

The single-player game of 2001. You need your own copy, from Steam (https://store.steampowered.com/app/9010/) or GOG
(https://www.gog.com/en/game/return_to_castle_wolfenstein). The app has no file of the game's data.

The game's files are converted once on a PC with Python 3 (about a minute, 735 MB with the film at the start):

```
python3 -m pip install numpy pillow
git clone https://github.com/annejan/tanmatsu-rtcw
python3 tanmatsu-rtcw/tools/convert.py "/path/to/Return to Castle Wolfenstein" /path/to/the/SD/card
```

It writes these files, best straight to the SD card in a card reader:

```
/sd/rtcw/main/pak0.pk3
/sd/rtcw/main/textures.bin
/sd/rtcw/main/sounds.bin
/sd/rtcw/main/sounds1.bin
/sd/rtcw/main/video/wolfintro.roq
```

The last one is the film at the start; the game runs without it. From 0.1.0 to 0.2.0 only the film is new, and your saved games stay. To make it
alone, add `--parts film` to the last command.

Esc, the power button or Start on a gamepad opens the menu. F2 (orange triangle) saves, F3 (yellow square) loads. Space, A or a click skips a scene and the film.
The menu switches the fog off ("Sound and picture"). Controls, measurements and the source: https://github.com/annejan/tanmatsu-rtcw

Licence: GPL-3.0-or-later with id Software's additional terms, see `LICENSE`. Return to Castle Wolfenstein is a trademark of its owner. This port is not
made or approved by id Software, ZeniMax Media or Activision.
