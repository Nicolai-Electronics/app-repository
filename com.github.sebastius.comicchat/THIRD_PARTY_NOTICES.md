# Third-party notices

This project's own code is MIT licensed (see `LICENSE`). It includes or is
derived from the following works, each under its own licence.

## Microsoft Comic Chat

- Source: <https://github.com/microsoft/comic-chat>
- Licence: MIT, Copyright (c) Microsoft Corporation (full text below).
- Used here:
  - **Character and background art** (`main/comic/art_data.cpp`; at run time `art.bin`, split off by `tools/split_art.py`), converted from
    the `.avb`/`.bgb` files in `v2.5-beta-1/comicart` and `v2.5-beta-1/artpack1`.
    Characters © 1996–1998 Microsoft Corporation. The original set credits Jim Woodring
    as artist; its folders keep the file's copyright line as `COPYRIGHT.txt`. The Art
    Pack 1 characters (kevin, kwensa, maynard, rebecca, sage, scotty) carry no credit line.
  - **File format reader**: `tools/avb2png.py` is a Python port of
    `artifacts/avtools/avbfile.cpp`, with the compositing of `v2.5-beta-1/bodycam.cpp`.
  - **Behaviour** reimplemented from the client source: the emotion rules
    (`textpose.cpp`, `chat.rc` `ID_RULE_*`), panel and balloon layout
    (`panel.cpp`, `balloon.cpp`), the `# Appears as` protocol (`protsupp.cpp`).

"Microsoft" and "Comic Chat" are trademarks of Microsoft Corporation. This is an
independent fan project, not affiliated with or endorsed by Microsoft.

```
MIT License

Copyright (c) Microsoft Corporation.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED *AS IS*, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

## Comic Relief font

- Source: <https://github.com/loudifier/Comic-Relief> (also on Google Fonts)
- Licence: SIL Open Font License 1.1, Copyright 2013 The Comic Relief Project Authors.
- Used here: `fonts/ComicRelief-*.ttf` and the bitmap glyphs generated from them
  in `src/font_data.cpp` (`tools/make_font.py`). These stay under the OFL; full text
  in `fonts/OFL.txt`. Comic Relief is a metric-compatible replacement for Comic Sans MS,
  the font Comic Chat used.

## Hyphenation patterns

- Source: <https://github.com/hyphenation/tex-hyphen> (`hyph-utf8`)
- **Dutch** (`hyph/hyph-nl.*`): Copyright (C) 1996 Piet Tutelaers, MIT licence.
- **US English** (`hyph/hyph-en-us.*`): Copyright (C) 1990, 2004, 2005 Gerard D.C. Kuiken,
  based on Frank Liang's patterns. "Copying and distribution of this file, with or
  without modification, are permitted in any medium without royalty provided the
  copyright notice and this notice are preserved."
- The original file headers with the full notices are kept as
  `hyph/hyph-*.header.txt`; the packed form is `main/comic/hyph_data.cpp` (`tools/make_hyph.py`).

## Fonts of the menus and the text view

- **Spleen** by Frederic Cambus (BSD-2-Clause, `main/LICENSE.spleen`): `main/fonts_data.c`.
- **X11 misc-fixed** fonts ("Fixed" 6x13 to 10x20): public domain, `main/fonts_extra.c`.
- **DejaVu Sans Mono** (Bitstream Vera licence with the DejaVu changes in the public
  domain): `main/fonts_extra.c`, rendered 1 bit per pixel by `tools/mkfonts.py`.

## Libraries (downloaded by the ESP-IDF component manager, not included)

- [badge-bsp](https://github.com/badgeteam/esp32-component-badge-bsp) and the Tanmatsu WiFi
  components by Nicolai Electronics / Badge.Team (MIT)
- [esp_websocket_client](https://components.espressif.com/components/espressif/esp_websocket_client),
  [cJSON](https://github.com/DaveGamble/cJSON) and esp_jpeg by Espressif / Dave Gamble (Apache-2.0 / MIT)
- ESP-IDF by Espressif (Apache-2.0), with its certificate bundle for TLS
