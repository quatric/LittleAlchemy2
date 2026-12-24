#!/bin/bash
# Runs an AUTOTEST build in an emulator and collects what the in-app harness (source/autotest.c) wrote:
# result.txt and the screenshots, as PNG. Waits for DONE, the emulator exiting or a timeout, and always
# stops the emulator it started (by PID).
# usage: tests/emu-run.sh <console> <build file> [outdir=build/test-<console>] [max_seconds=300]
#   console: wiiu (Cemu), 3ds (Azahar), nds (melonDS), switch (Ryujinx)
# env: EMU_DIR (default ~/emulators) holds Cemu.app and Ryujinx.app;
#      Azahar.app and melonDS.app are looked for in /Applications.
set -u
cd "$(dirname "$0")/.."
CONSOLE=$1
FILE=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
OUT=${3:-build/test-$CONSOLE}
T=${4:-300}
EMU_DIR=${EMU_DIR:-$HOME/emulators}
[ -f "$FILE" ] || { echo "no such file: $FILE"; exit 2; }
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
# only this script's own files are cleared out of the output folder
rm -f "$OUT"/result.txt "$OUT"/emulator.log "$OUT"/*.png "$OUT"/*.ppm

case $CONSOLE in
wiiu)
	# Cemu keeps its data (and the emulated SD card) in ~/Library/Application Support/Cemu; on this machine
	# that folder links to $EMU_DIR/cemu-data/app-support, with a settings.xml that skips the first-run
	# wizard and the macOS preview notice (<macos_disclaimer>true</macos_disclaimer>)
	BIN=$EMU_DIR/Cemu.app/Contents/MacOS/Cemu
	DATA=${CEMU_DATA:-$HOME/Library/Application Support/Cemu}
	RES=$DATA/sdcard/wiiu/apps/LittleAlchemy2/autotest
	ARGS=(-g "$FILE")
	;;
3ds)
	# Azahar with a private HOME: its config, log and emulated SD card stay in $OUT/home and away from the
	# everyday ~/Library/Application Support/Azahar. sdmc/3ds/dspfirm.cdc only has to exist for NDSP
	# under Azahar's HLE DSP.
	BIN=${AZAHAR:-/Applications/Azahar.app/Contents/MacOS/azahar}
	FAKEHOME=$OUT/home
	DATA="$FAKEHOME/Library/Application Support/Azahar"
	APP=$DATA/sdmc/3ds/LittleAlchemy2
	RES=$APP/autotest
	mkdir -p "$DATA/sdmc/3ds"
	[ -f "$DATA/sdmc/3ds/dspfirm.cdc" ] || head -c 4096 /dev/zero > "$DATA/sdmc/3ds/dspfirm.cdc"
	# Detached under nohup with the bundle id set: started straight from a shell, Azahar stops at a
	# "run me through the .app bundle" dialog before it loads anything.
	DETACH=1
	ENVV=(HOME="$FAKEHOME" CFFIXED_USER_HOME="$FAKEHOME" __CFBundleIdentifier=org.azahar-emu.azahar)
	ARGS=("$FILE")
	;;
nds)
	# melonDS with a private HOME (its melonDS.toml in $OUT/home, away from the everyday one) and DLDI on
	# a FAT image made fresh for every run with mtools: the icon pack goes in, result.txt and the
	# screenshots are read back out of it.
	BIN=${MELONDS:-/Applications/melonDS.app/Contents/MacOS/melonDS}
	FAKEHOME=$OUT/home
	SDIMG=$OUT/sd.img
	IMGDIR=::/data/LittleAlchemy2
	RES=$OUT/sd-autotest
	rm -f "$RES"/*.ppm "$RES"/result.txt
	command -v mformat >/dev/null || { echo "nds needs mtools (brew install mtools)"; exit 2; }
	rm -f "$SDIMG"
	mformat -C -F -T 262144 -i "$SDIMG" :: || exit 2
	mmd -i "$SDIMG" ::/data "$IMGDIR"
	mcopy -i "$SDIMG" apps/LittleAlchemy2/icons.bin "$IMGDIR/" || exit 2
	mkdir -p "$FAKEHOME/Library/Preferences/melonDS"
	cat > "$FAKEHOME/Library/Preferences/melonDS/melonDS.toml" <<EOT
[DLDI]
Enable = true
ImagePath = "$SDIMG"
ImageSize = 0
FolderSync = false
FolderPath = ""
ReadOnly = false
EOT
	ENVV=(HOME="$FAKEHOME" CFFIXED_USER_HOME="$FAKEHOME")
	ARGS=("$FILE")
	;;
switch)
	# Ryujinx with its data folder in $EMU_DIR/ryujinx-data (outside the repository: it holds a link to
	# the console keys, $SWITCH_KEYS, default ~/.switch/prod.keys)
	BIN=$EMU_DIR/Ryujinx.app/Contents/MacOS/Ryujinx
	DATA=$EMU_DIR/ryujinx-data
	APP=$DATA/sdcard/switch/LittleAlchemy2
	RES=$APP/autotest
	KEYS=${SWITCH_KEYS:-}
	[ -n "$KEYS" ] || KEYS=$HOME/.switch/prod.keys
	[ -f "$KEYS" ] || KEYS=
	[ -n "$KEYS" ] || { echo "switch needs prod.keys (set SWITCH_KEYS)"; exit 2; }
	mkdir -p "$DATA/system"
	ln -sf "$KEYS" "$DATA/system/prod.keys"
	ARGS=(--root-data-dir "$DATA" "$FILE")
	;;
*) echo "unknown console $CONSOLE"; exit 2 ;;
esac
[ -x "$BIN" ] || { echo "no emulator at $BIN"; exit 2; }
# the icon pack and the audio pack on the emulated SD card, as the release zip puts them
if [ -n "${APP:-}" ]; then
	mkdir -p "$APP"
	[ -f "$APP/icons.bin" ] || cp apps/LittleAlchemy2/icons.bin "$APP/" 2>/dev/null
	[ -d "$APP/audio" ] || cp -R apps/LittleAlchemy2/audio "$APP/" 2>/dev/null
fi
# the app starts a new result.txt itself; an old one must not count as this run's
rm -f "$RES/result.txt"

if [ -n "${DETACH:-}" ]; then
	# exec: Azahar must end up a child of launchd (its parent shell gone), as when started by `open`
	(cd "$OUT" && exec env "${ENVV[@]}" nohup "$BIN" "${ARGS[@]}" > "$OUT/emulator.log" 2>&1 &)
	sleep 3
	P=$(ps -axo pid=,args= | grep -F "$BIN $FILE" | grep -v grep | awk '{print $1}' | tail -1)
	[ -n "$P" ] || { echo "$CONSOLE: emulator did not start"; exit 1; }
else
	env ${ENVV[@]+"${ENVV[@]}"} "$BIN" "${ARGS[@]}" > "$OUT/emulator.log" 2>&1 &
	P=$!
fi
start=$(date +%s)
why="timed out after ${T}s"
while :; do
	sleep 2
	if [ -n "${SDIMG:-}" ]; then
		mtype -i "$SDIMG" "$IMGDIR/autotest/result.txt" 2>/dev/null | grep -q '^DONE' && { why=done; sleep 2; break; }
	else
		grep -q '^DONE' "$RES/result.txt" 2>/dev/null && { why=done; sleep 2; break; }
	fi
	kill -0 $P 2>/dev/null || { why="emulator exited"; break; }
	[ $(( $(date +%s) - start )) -ge "$T" ] && break
done
kill $P 2>/dev/null; sleep 1; kill -9 $P 2>/dev/null; wait $P 2>/dev/null
sleep 1; kill -0 $P 2>/dev/null && echo "warning: emulator pid $P is still running"
echo "$CONSOLE: $why after $(( $(date +%s) - start ))s"
if [ -n "${SDIMG:-}" ]; then
	mkdir -p "$RES"
	# mtype, not mcopy: mcopy renames short (8.3) names on the way out
	mdir -b -i "$SDIMG" "$IMGDIR/autotest" 2>/dev/null | while read -r f; do
		n=$(basename "$f")
		[ "$n" = flush.bin ] || mtype -i "$SDIMG" "$f" > "$RES/$n"
	done
fi
if [ -d "$RES" ]; then
	cp -R "$RES"/. "$OUT"/
	for f in "$OUT"/*.ppm; do [ -f "$f" ] && sips -s format png "$f" --out "${f%.ppm}.png" >/dev/null 2>&1 && rm -f "$f"; done
fi
cat "$OUT/result.txt" 2>/dev/null || echo "no result.txt (see $OUT/emulator.log)"
grep -q '^SUMMARY' "$OUT/result.txt" 2>/dev/null && ! grep -q '^FAIL' "$OUT/result.txt"
