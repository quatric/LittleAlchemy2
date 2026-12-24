#!/bin/sh
# Builds the release zips in dist/, one per console, each laid out like the SD card it goes on and
# holding the icon pack (and, but for the DS, the music and sound effects):
#   LittleAlchemy2-hbc.zip     Wii      apps/LittleAlchemy2/boot.dol      (Homebrew Channel)
#   LittleAlchemy2-wiiu.zip    Wii U    wiiu/apps/LittleAlchemy2/LittleAlchemy2.wuhb (packs inside)
#   LittleAlchemy2-3ds.zip     3DS      3ds/LittleAlchemy2/LittleAlchemy2.3dsx
#   LittleAlchemy2-nds.zip     DS       LittleAlchemy2.nds, data/LittleAlchemy2/icons.bin
#   LittleAlchemy2-switch.zip  Switch   switch/LittleAlchemy2/LittleAlchemy2.nro
# The names are what each console's update library looks for: "hbc" for libwiiupdate, "wiiu" for
# libwiiuupdate, "3ds" for lib3dsupdate, "switch" for libswitchupdate; "nds" is none of those.
# usage: scripts/dist.sh [console ...]   (default: all five; builds what is missing)
set -e
cd "$(dirname "$0")/.."
CONSOLES=${*:-wii wiiu 3ds nds switch}
APPS=apps/LittleAlchemy2
[ -f "$APPS/icons.bin" ] && [ -d "$APPS/audio" ] || { echo "missing $APPS/icons.bin or $APPS/audio"; exit 1; }
mkdir -p dist
STAGE=dist/stage
rm -rf dist/stage

stage_packs() {   # $1: the app's folder in the stage; $2: "noaudio" for the DS
	mkdir -p "$1"
	cp "$APPS/icons.bin" "$1/"
	[ "${2:-}" = noaudio ] || cp -R "$APPS/audio" "$1/"
}
zip_stage() {     # $1: zip name
	rm -f "dist/$1"
	(cd "$STAGE" && zip -q -r -X "../$1" .)
	rm -rf dist/stage
	echo "dist/$1: $(du -h "dist/$1" | cut -f1)"
}

for c in $CONSOLES; do
	case $c in
	wii)
		make --no-print-directory package
		mkdir -p "$STAGE/apps"
		cp -R "$APPS" "$STAGE/apps/"
		zip_stage LittleAlchemy2-hbc.zip
		;;
	wiiu)
		make --no-print-directory wiiu
		mkdir -p "$STAGE/wiiu/apps/LittleAlchemy2"
		cp platform/wiiu/LittleAlchemy2.wuhb "$STAGE/wiiu/apps/LittleAlchemy2/"
		zip_stage LittleAlchemy2-wiiu.zip
		;;
	3ds)
		make --no-print-directory 3ds
		stage_packs "$STAGE/3ds/LittleAlchemy2"
		cp platform/3ds/LittleAlchemy2.3dsx "$STAGE/3ds/LittleAlchemy2/"
		zip_stage LittleAlchemy2-3ds.zip
		;;
	nds)
		make --no-print-directory nds
		stage_packs "$STAGE/data/LittleAlchemy2" noaudio
		cp platform/nds/LittleAlchemy2.nds "$STAGE/"
		zip_stage LittleAlchemy2-nds.zip
		;;
	switch)
		make --no-print-directory switch
		stage_packs "$STAGE/switch/LittleAlchemy2"
		cp platform/switch/LittleAlchemy2.nro "$STAGE/switch/LittleAlchemy2/"
		zip_stage LittleAlchemy2-switch.zip
		;;
	*) echo "unknown console: $c"; exit 1 ;;
	esac
done
