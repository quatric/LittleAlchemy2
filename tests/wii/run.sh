#!/bin/bash
# Runs the Wii build in dolphin-felk-riftwii (Dolphin with Python scripting) with
# tests/wii/la2_wii.py driving an emulated Wii Remote.
# usage: tests/wii/run.sh [elf=LittleAlchemy2.elf] [outdir=build/test-wii] [max_seconds=240]
# env: DOLPHIN=path to a dolphin-felk-riftwii dolphin-emu-nogui (default: the one on the PATH)
set -u
cd "$(dirname "$0")/../.."
ELF=${1:-LittleAlchemy2.elf}
OUT=$(cd "$(dirname "${2:-build/test-wii}")" 2>/dev/null && pwd)/$(basename "${2:-build/test-wii}")
T=${3:-240}
DOLPHIN=${DOLPHIN:-dolphin-emu-nogui}
NM=${DEVKITPPC:-/opt/devkitpro/devkitPPC}/bin/powerpc-eabi-nm
[ -f "$ELF" ] || { echo "no such elf: $ELF"; exit 2; }
DOLPHIN=$(command -v "$DOLPHIN") || { echo "no dolphin-emu-nogui (set DOLPHIN)"; exit 2; }
rm -rf "$OUT"; mkdir -p "$OUT/sd/apps/LittleAlchemy2" "$OUT/udir/Config"

# game state the script reads
"$NM" "$ELF" | awk '$3=="disc_"||$3=="nitems"||$3=="menuOpen"||$3=="quit"||$3=="shown"||$3=="fbi"||$3=="cursorX"||$3=="cursorY" {print $3, $1}' > "$OUT/syms.txt"
[ "$(wc -l < "$OUT/syms.txt")" -eq 8 ] || { echo "symbols missing from $ELF"; cat "$OUT/syms.txt"; exit 2; }
idx() { awk -v n="$1" '/ELEMS\[NEL\] = \{/{on=1;i=0;next} on&&/^\t\{"/{split($0,a,"\""); if(a[2]==n){print i; exit} i++}' source/elements.h; }
export LA2_OUT="$OUT" LA2_STEAM=$(idx Steam) LA2_NEL=$(awk '/#define NEL /{print $3}' source/elements.h)

# a fresh SD card (folder sync) with the icon pack, an emulated Wii Remote with no extension
cp apps/LittleAlchemy2/icons.bin "$OUT/sd/apps/LittleAlchemy2/" 2>/dev/null
cat > "$OUT/udir/Config/Dolphin.ini" <<EOF
[General]
WiiSDCardSyncFolder = $OUT/sd/
[Core]
WiiSDCard = True
WiiSDCardEnableFolderSync = True
SIDevice0 = 0
WiiKeyboard = False
[Interface]
ConfirmStop = False
[DSP]
Backend = No Audio Output
EOF
cat > "$OUT/udir/Config/WiimoteNew.ini" <<EOF
[Wiimote1]
Source = 1
Extension = None
[Wiimote2]
Source = 0
[Wiimote3]
Source = 0
[Wiimote4]
Source = 0
EOF

"$DOLPHIN" -u "$OUT/udir" -p headless -v Null --script "$(pwd)/tests/wii/la2_wii.py" -e "$ELF" > "$OUT/dolphin.log" 2>&1 &
P=$!
start=$(date +%s)
while :; do
	sleep 2
	grep -q '^DONE' "$OUT/result.txt" 2>/dev/null && break
	if ! kill -0 $P 2>/dev/null; then
		# quitting the game stops Dolphin, which can beat the script's last check
		if grep -q '^HOME' "$OUT/result.txt" 2>/dev/null; then
			grep -q 'HOME exits' "$OUT/result.txt" || echo "PASS HOME exits the game (Dolphin stopped with it)" >> "$OUT/result.txt"
		else echo "FAIL Dolphin exited early" >> "$OUT/result.txt"; fi
		break
	fi
	[ $(( $(date +%s) - start )) -ge "$T" ] && { echo "timed out after ${T}s"; break; }
done
kill $P 2>/dev/null; sleep 1; kill -9 $P 2>/dev/null
wait $P 2>/dev/null
cat "$OUT/result.txt" 2>/dev/null
# the save the game wrote to the SD card, as Dolphin synced it back
[ -f "$OUT/sd/apps/LittleAlchemy2/LittleAlchemy2.sav" ] && echo "save: $(wc -l < "$OUT/sd/apps/LittleAlchemy2/LittleAlchemy2.sav") lines"
for f in "$OUT"/*.ppm; do [ -f "$f" ] && sips -s format png "$f" --out "${f%.ppm}.png" >/dev/null 2>&1 && rm -f "$f"; done
grep -q '^SUMMARY' "$OUT/result.txt" 2>/dev/null && ! grep -q '^FAIL' "$OUT/result.txt"
