# NFC Toolbox

Read, write and manage contactless (NFC) cards and tags with your Tanmatsu. Plug an
ACS ACR122U or ACR1222L USB NFC reader into the badge, lay a card on it, and look
inside it with the keyboard and display: identify the card and browse its contents,
edit data, change keys and settings, and write NFC (NDEF) messages that phones can
read.

## What you need

* An **ACS ACR122U** or **ACR1222L** USB NFC reader, plugged into the Tanmatsu's
  USB-A (host) port. On an ACR1222L the reader's own two-line display shows what the
  app is doing.
* Cards or tags you own, and their keys if they are protected.

## Getting started

1. Plug in the reader and start NFC Toolbox.
2. Put a card on the reader and choose **Read the card on the reader**. The app works
   out what kind of card it is and opens its screens.
3. Esc takes you back, F1 returns to the launcher.

If the reader is not found, press F6 on the home screen to power-cycle the USB port.
The **Reader** screen shows the reader's model and firmware.

## Supported cards

**MIFARE DESFire** (D40, EV1, EV2, EV3)

* Card information: version, production data, free memory, originality signature.
* Applications, files and keys: browse them, create and delete applications and
  files of every type (data, backup, value, record, transaction MAC).
* Edit file contents in a hex/text editor, credit and debit value files, read and
  write records, commit or abort transactions.
* Authenticate (DES, 3DES and AES, including EV2), change keys and key settings,
  format the card.
* Send your own DESFire commands or raw APDUs.

**MIFARE Classic** (Mini, 1K, 2K, 4K)

* Every sector and block, and which keys open which sector, found with your keys or
  the well-known default keys.
* Edit data blocks, store, increment, decrement and copy value blocks.
* Keys and access conditions explained in plain words, and a form to change them
  that checks your input and warns before anything becomes permanent.
* Reset a sector or the whole card to the factory (transport) configuration.
* On a "magic" card that allows it: change the card's identifier to a UID you type.

**MIFARE Ultralight and NTAG** (Ultralight, Ultralight C, Ultralight EV1, NTAG203,
NTAG210/212, NTAG213/215/216)

* Every page in a hex editor, with a map of what each page is for and which pages are
  locked or password-protected.
* Password (NTAG, Ultralight EV1) and 3DES key (Ultralight C): authenticate and change
  them.
* Protection, attempt limit, NFC counter, ASCII mirror and lock bits.
* Counters, and a check of the NXP originality signature.

**FeliCa**, with full support for the **FeliCa Lite-S**

* Every block, in a hex editor.
* Authentication with the card key, reads checked with a MAC, writes with a MAC.
* The memory configuration, the card key, the subtraction register, the ID block and
  polling disable.
* The card's write counter, and how many writes it has left.

**Other cards** (Jewel and other ISO 14443-4 cards) are recognised and get an
information screen and a console for sending commands.

## NFC messages (NDEF)

MIFARE DESFire, MIFARE Classic, Ultralight/NTAG and other NFC Forum Type 4 tags share
one NDEF screen. It shows the message's records, writes a web link (URI) or a text,
and erases the message. It can also prepare a blank card for NDEF so phones can read
it, in the way that suits the card type.

## Keys

The app keeps lists of keys and tries them for you:

* a global list, and a list for every card;
* built-in factory and default keys, so new cards work straight away;
* a key that works is remembered with that card.

In any key field, F3 picks a key from the lists. The **Key manager** lets you add,
edit and copy keys between lists.

## Saving cards

Save a card's contents and its keys to the SD card or the internal flash. Under
**Stored cards** you can view saved cards, copy or move them between the SD card and
the internal flash, and delete them.

## Safe by design

* Actions that change a card ask for confirmation. Actions that cannot be undone, such
  as formatting a card, deleting an application or setting a lock bit, also ask you to
  type a word like FORMAT, DELETE or PERMANENT.
* The app shows what a write would lock for good before it does it.
* On an Ultralight or NTAG tag with an attempt limit, the app never tries the key
  lists, because every wrong password brings the tag closer to locking itself.
* NFC Toolbox is for cards you own. It works with the keys you give it and the
  well-known default keys only. It has no key-recovery attacks and does not clone
  cards.

## Keyboard

| Key | Function |
|---|---|
| Arrows, PgUp/PgDn, Home/End | Move |
| A letter | Jump to the next menu item starting with it |
| Enter | Open or select |
| Esc | Back; in an editor, discard the changes |
| Tab | Switch between hex and text in the editor |
| Left/Right | Change a choice in a form |
| F2 | Accept a form or write the editor's changes |
| F3 | Pick a key from the key lists |
| Shift+Backspace | Clear a form field |
| F5 | Read the card again |
| F6 | Power-cycle the USB port (home screen) |
| F1 | Back to the launcher |

On the **Reader** screen, F3 switches the reader's beep on card detection on or off
(off by default), and F2 switches an ACR1222L's backlight on or off.

## Console

Everything the app does can also be scripted from a computer over the Tanmatsu's USB-C
port (a serial console with the prompt `nfc>`). Type `help` for the commands.

Note: this app was generated using Claude.

## Repository

[Source code](https://github.com/Nicolai-Electronics/tanmatsu-nfc-toolbox)

## License

MIT, Copyright 2027 Nicolai Electronics. The [LICENSE](LICENSE) file also lists the
third-party software the app contains, with its licenses.
