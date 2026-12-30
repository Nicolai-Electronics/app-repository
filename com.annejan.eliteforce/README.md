# Elite Force for the Tanmatsu

The single-player campaign of Star Trek: Voyager - Elite Force. You need your own copy of the full game, for example from GOG:
https://www.gog.com/en/game/star_trek_voyager_elite_force. The app has no file of the game's data, and it does not start without the full game.

The game's files are converted once, on a Linux PC (about 5 minutes):

```
sudo apt install git patch python3 gcc-multilib g++-multilib
git clone --recurse-submodules https://github.com/annejan/tanmatsu-eliteforce
cd tanmatsu-eliteforce
tools/make-data.sh "/path/to/Elite Force/BaseEF" out
```

Copy the folder `out/BaseEF` to the folder `eliteforce` on the SD card, best with a card reader (about 660 MB):

```
/sd/eliteforce/BaseEF/pak0.pk3
/sd/eliteforce/BaseEF/pak1.pk3
/sd/eliteforce/BaseEF/pak2.pk3
```

`efgame.plg` (the game), `efui.plg` (the menus) and `efgame-efui-LICENSE.txt` come with the app and stay in the app's folder.

F, down on a gamepad's cross, or two clicks of a mouse skip a scene. Controls, measurements and the source:
https://github.com/annejan/tanmatsu-eliteforce

Two licences: the app is GPL-3.0-or-later. The game code in the two `.plg` files is under Raven Software's own agreement
(`efgame-efui-LICENSE.txt`): free of charge, not for any commercial purpose, only for use with the full game.

Star Trek, Voyager and Elite Force are trademarks of their owners. This port is not made or approved by them.
