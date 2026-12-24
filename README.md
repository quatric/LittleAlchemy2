# Little Alchemy 2 for Wii, Wii U, 3DS, DS and Switch

**Version:** 2.5.0 · **Coder:** quatric

An element-combining puzzle game for homebrew on the Wii, Wii U, 3DS, DS and Switch. It uses the
same elements and recipes as [Little Alchemy 2](https://littlealchemy2.com/): start with water,
fire, earth and air and combine your way to all 720 elements.

Every release zip includes the icon pack (`icons.bin`), so the game shows Little Alchemy 2's own
icons. You can rebuild it with `python3 tools/fetch_icons.py` (needs Google Chrome and
ImageMagick). Without it the game draws its own icons.

All but the DS zip also include the audio pack (`audio/`), so the game plays Little Alchemy 2's
own music and sound effects, with the music picking calm or busy tracks from how fast you are
discovering, like the original. Rebuild it with `python3 tools/fetch_audio.py`. Without it (and
always on the DS) the game plays simple built-in sound effects and no music. Music and sound
effects can each be turned off in the menu (+); the choice is saved with your progress.

Like Little Alchemy 2, a few elements are unlocked by progress instead of being made:
metal (50 discoveries), time (100), big, science and philosophy (150), container (300),
and light, motion and small once you have found 5 related elements.

## Download

Grab the latest build from the [latest release](../../releases/latest). Every push to the main
branch refreshes it, and tagged versions get their own entry on the [releases page](../../releases).
Pick the zip for your console and extract it to the root of its SD card:

| Console | Zip | Start it from | Saves |
|---|---|---|---|
| Wii | `LittleAlchemy2-hbc.zip` | the Homebrew Channel | `sd:/apps/LittleAlchemy2/` |
| Wii U | `LittleAlchemy2-wiiu.zip` | the Wii U Menu (Aroma) | `sd:/wiiu/apps/LittleAlchemy2/` |
| 3DS | `LittleAlchemy2-3ds.zip` | the Homebrew Launcher | `sd:/3ds/LittleAlchemy2/` |
| DS / DSi | `LittleAlchemy2-nds.zip` | your flashcart's menu or TWiLight Menu++ | `sd:/data/LittleAlchemy2/` |
| Switch | `LittleAlchemy2-switch.zip` | the Homebrew Menu | `sd:/switch/LittleAlchemy2/` |

The Wii, Wii U, 3DS and Switch versions check GitHub for a newer release when they start and
offer to install it. On the Wii, saves from `sd:/apps/alchemii/` are picked up. The 3DS needs
`sd:/3ds/dspfirm.cdc` (dumped with DSP1) for sound.

## Controls
### Wii
| Wii Remote | Classic / Wii U Pro / GamePad | GameCube | DualShock 3 | Action |
|---|---|---|---|---|
| Pointer | Left stick | Control stick | Left stick | Move the cursor |
| A (hold) | A | A | Cross | Drag an element; drop it on another to combine |
| A A | A A | A A | Cross Cross | Double-press to copy an element |
| B | B | B | Circle | Remove the element under the pointer |
| D-pad | D-pad | D-pad | D-pad | Scroll (↑↓) / page (←→) the element list |
| − | − / L / ZL | X / L | Select / L1 / L2 | Clear the table |
| 1 | Y | Z | Square | Hint |
| 2 | X | Y | Triangle | Hide elements with nothing left to make |
| + | + / R / ZR | Start / R | Start / R1 / R2 | Menu (music, sound effects, reset progress, exit) |
| HOME | HOME | — | PS | Exit |

A Nunchuk's stick also moves the cursor (Z = A, C = B).

**USB mouse:** move to point, left button = A, right button = B, middle button = menu,
wheel scrolls the element list.
**USB keyboard:** arrows = D-pad, Enter / Space = A, Backspace / Delete = B, H or X = hint,
Y = hide finished, + or M = menu, − or C = clear, Esc = exit.

Drag an element back onto the list to remove it. Clean up, hide done, hints and settings
are also on the tool strip down the left edge — point at one and press A.

The Wii U GamePad works under Wii U vWii with a patched fw.img; the Wii U Pro Controller
pairs over Bluetooth like a Wii Remote; the DualShock 3 works over USB.


### Wii U
GamePad touch screen: touch and drag. The GamePad's and Pro Controller's sticks, buttons and
D-pad work as in the table above (Classic column), as do Wii Remotes pointed at the TV, a USB mouse
and keyboard, and GameCube controllers through the adapter. HOME leaves the game, as on the Wii.

### 3DS
The bottom screen shows the whole table and is where you drag with the stylus; the top screen
shows the part around the cursor at full size. Circle Pad / C-Stick move the cursor, A drags,
D-pad scrolls (↑↓) or pages (←→) the list, B removes, Y hint, X hide finished, START / R / ZR menu,
SELECT / L / ZL clear.

### DS
As on the 3DS: the touch screen shows the whole table, the top screen the part around the cursor.
The D-pad moves the cursor (and picks in the menu), A drags, L / R scroll the list, B removes,
Y hint, X hide finished, START menu, SELECT clear.

### Switch
Touch and drag on the screen, or move the cursor with either stick and drag with A. D-pad
scrolls (↑↓) or pages (←→) the list, B removes, Y hint, X hide finished, + / R / ZR menu,
− / L / ZL clear, a stick click exits. A USB mouse and keyboard work as on the Wii.

## Build
Needs [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the toolchain for each console
and Python 3:

| Console | devkitPro packages | Command | Output |
|---|---|---|---|
| Wii | [libogc2](https://github.com/extremscorner/libogc2), `ppc-libvorbisidec ppc-libogg` | `make package` | `apps/LittleAlchemy2/boot.dol` |
| Wii U | `wiiu-dev wut-tools ppc-libvorbisidec ppc-libogg` | `make wiiu` | `platform/wiiu/LittleAlchemy2.wuhb` |
| 3DS | `3ds-dev 3ds-libvorbisidec 3ds-libogg` | `make 3ds` | `platform/3ds/LittleAlchemy2.3dsx` |
| DS | `nds-dev` | `make nds` | `platform/nds/LittleAlchemy2.nds` |
| Switch | `switch-dev switch-libvorbisidec switch-libogg` | `make switch` | `platform/switch/LittleAlchemy2.nro` |

`make dist` builds every console's release zip in `dist/` (`scripts/dist.sh`). Clone with
`--recursive`: the controller and update libraries are submodules.

The game itself is shared (`source/`: game logic, a software renderer and the mixer); each console
has a small frontend in `platform/<console>/` for its screen, input, sound, saves and updates.
The 640 x 480 layout is drawn at each console's own scale: 640 x 480 on the Wii, 960 x 720 on the
Switch, 384 x 288 on the DS.

**Wii extras:**
```
./scripts/build_controller_portlibs.sh   # optional: Wii U GamePad, Wii U Pro, DualShock 3
make -C platform/wii run                 # sends it to a Wii with wiiload
```
`make` also writes `LittleAlchemy2-xz.dol`, the same program packed into a self-extracting `.dol` a fraction of the size; `make package` uses it as `boot.dol`. The first build downloads and builds [dolxz](https://github.com/FIX94/dolxz), which needs a host C compiler and liblzma (Debian/Ubuntu: `apt-get install liblzma-dev pkg-config`; macOS: `brew install xz`). `make NO_DOLXZ=1` skips this and uses the plain `.dol`.

Elements, recipes and unlock rules live in `tools/elements.txt`; `tools/gen_elements.py`
validates that every element is reachable and regenerates `source/elements.h`.

## Tests
Every console has the same in-app test (`source/autotest.c`), run in an emulator: it plays a short
scripted session (combinations, the menu, removing and clearing, saving, sound, the console's own
input code, exit) and writes `result.txt` and screenshots. See [tests/README.md](tests/README.md).
`make host && build/host/host out` runs the game on the desktop with scripted input.

---

## Contact

- Email: quatricsoftware@gmail.com
- Discord: https://discord.gg/GDsUqK498S
