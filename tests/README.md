# Tests

Every console runs the same in-app test, `source/autotest.c`, built in with `AUTOTEST=1`. It plays a
scripted session through the console's own input code: drag water onto fire (steam), a second
combination, open and close the menu, scroll the list, remove an element with B, clear the table
with −, check that progress was saved and read back, that sound is playing, that every frame of
scripted input reached the game unchanged, and that HOME ends the game. It writes `result.txt`
(`PASS` / `FAIL` / `INFO` lines, `SUMMARY n/m passed`, `DONE`) and screenshots to an `autotest`
folder next to the save. The autotest builds start from a new game every time.

## Wii: Dolphin (felk's scripting fork)

```sh
make                                              # platform/wii/LittleAlchemy2.elf
tests/wii/run.sh platform/wii/LittleAlchemy2.elf build/test-wii 300
```

`tests/wii/run.sh` runs headless `dolphin-emu-nogui` (`DOLPHIN=`, default `dolphin-emu-nogui` on the PATH: a dolphin-felk-riftwii
build) with `tests/wii/la2_wii.py`, which drives the Wii Remote (IR pointer and buttons) through
Dolphin's scripting API, reads the game's state from memory and saves screenshots. The Wii build
is the normal one: no `AUTOTEST` needed.

The dolphin-felk-riftwii fork is based on an older Dolphin whose EXI emulation libogc2 does not get
past: a libogc2 build stops in `SYS_Init` (`EXI_ProbeReset` waiting on `EXI_GetID`) before the game
starts. When the game has not started after the boot frames, `la2_wii.py` logs the stack's return
addresses (resolve them with `powerpc-eabi-addr2line -f -e <elf>`). Current Dolphin runs libogc2
builds normally (`Dolphin -b -e platform/wii/LittleAlchemy2.elf`), so the scripted test needs the
fork brought up to a newer Dolphin, or a libogc build.

## Wii U, 3DS, DS, Switch: `tests/emu-run.sh`

```sh
make -C platform/wiiu AUTOTEST=1     # LittleAlchemy2-autotest.wuhb
make -C platform/3ds AUTOTEST=1      # LittleAlchemy2-autotest.3dsx
make -C platform/nds AUTOTEST=1      # LittleAlchemy2-autotest.nds
make -C platform/switch AUTOTEST=1   # LittleAlchemy2-autotest.nro
tests/emu-run.sh <wiiu|3ds|nds|switch> <file> [outdir=build/test-<console>] [max_seconds=300]
```

It starts the emulator, waits for `DONE` (or a timeout, or the emulator exiting), stops the emulator
it started by its PID, copies `result.txt` and the screenshots (as PNG) to the output folder and
exits 0 only if every check passed.

| Console | Emulator | Where its data goes |
|---|---|---|
| Wii U | Cemu (`$EMU_DIR/Cemu.app`) | Cemu's own data folder; the packs are inside the `.wuhb` |
| 3DS | Azahar (`/Applications/Azahar.app`) | a private home in `<outdir>/home`; started under `nohup` so it skips its "run me through the bundle" dialog |
| DS | melonDS (`/Applications/melonDS.app`) | a private home in `<outdir>/home`; DLDI on a FAT image (`<outdir>/sd.img`) made with mtools for each run |
| Switch | Ryujinx (`$EMU_DIR/Ryujinx.app`) | `$EMU_DIR/ryujinx-data`, with a link to your `prod.keys` (`SWITCH_KEYS=`) |

`EMU_DIR` defaults to `~/emulators`. The DS test needs `mtools`
(`brew install mtools`).

The 3DS and DS builds also log their frame rate and, on the DS, where the drawing time goes.

## Desktop

```sh
make host
build/host/host out             # a scripted session with screenshots
build/host/host out autotest    # the in-app test
build/host/host out icons       # every element's icon
```
