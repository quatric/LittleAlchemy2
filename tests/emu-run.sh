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
	BIN=${AZAHAR:-/Applications/Azahar.app/Contents/MacOS/azahar}
	DATA=$OUT/azahar-user
	RES=$DATA/sdmc/3ds/LittleAlchemy2/autotest
	ARGS=("$FILE")
	;;
nds)
	BIN=${MELONDS:-/Applications/melonDS.app/Contents/MacOS/melonDS}
	DATA=$OUT/melonds
	RES=$DATA/sd/data/LittleAlchemy2/autotest
	ARGS=("$FILE")
	;;
switch)
	BIN=$EMU_DIR/Ryujinx.app/Contents/MacOS/Ryujinx
	DATA=$OUT/ryujinx
	RES=$DATA/sdcard/switch/LittleAlchemy2/autotest
	ARGS=(--root-data-dir "$DATA" "$FILE")
	;;
*) echo "unknown console $CONSOLE"; exit 2 ;;
esac
[ -x "$BIN" ] || { echo "no emulator at $BIN"; exit 2; }
# the app starts a new result.txt itself; an old one must not count as this run's
rm -f "$RES/result.txt"

"$BIN" "${ARGS[@]}" > "$OUT/emulator.log" 2>&1 &
P=$!
start=$(date +%s)
why="timed out after ${T}s"
while :; do
	sleep 2
	grep -q '^DONE' "$RES/result.txt" 2>/dev/null && { why=done; sleep 2; break; }
	kill -0 $P 2>/dev/null || { why="emulator exited"; break; }
	[ $(( $(date +%s) - start )) -ge "$T" ] && break
done
kill $P 2>/dev/null; sleep 1; kill -9 $P 2>/dev/null; wait $P 2>/dev/null
echo "$CONSOLE: $why after $(( $(date +%s) - start ))s"
if [ -d "$RES" ]; then
	cp -R "$RES"/. "$OUT"/
	for f in "$OUT"/*.ppm; do [ -f "$f" ] && sips -s format png "$f" --out "${f%.ppm}.png" >/dev/null 2>&1 && rm -f "$f"; done
fi
cat "$OUT/result.txt" 2>/dev/null || echo "no result.txt (see $OUT/emulator.log)"
grep -q '^SUMMARY' "$OUT/result.txt" 2>/dev/null && ! grep -q '^FAIL' "$OUT/result.txt"
