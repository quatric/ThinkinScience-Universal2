#!/bin/zsh
# Builds the Thinkin' Science Universal 2 disk image from MacKiev's Thinkin_Science.dmg.
#   scripts/make_dmg.sh <Thinkin_Science.dmg> <Thinkin' Science.app> [version]
# Keeps the template's volume name, background, window layout, volume icon and
# user guide. MacKiev's PowerPC/Intel installer and registration apps are left
# out; the Universal 2 app and an Applications link take their place.
# Writes dist/Thinkin_Science_<version>.dmg. Needs a Python with ds_store (PY=...).
set -e
cd "${0:A:h:h}"
TEMPLATE="${1:?usage: make_dmg.sh <Thinkin_Science.dmg> <app> [version]}"
APP="${2:?usage: make_dmg.sh <Thinkin_Science.dmg> <app> [version]}"
VER="${3:-1.0-U2B}"
PY="${PY:-python3}"
VOL="Thinkin' Science CD"
$PY -c "import ds_store" 2>/dev/null || { echo "$PY needs ds_store" >&2; exit 1; }
W="$PWD/dist/dmg-work"
OUT="$PWD/dist/Thinkin_Science_${VER}.dmg"
rm -rf "$W" "$OUT"
mkdir -p "$W/tmpl" "$W/stage" "$W/rw"
hdiutil attach -nobrowse -noautoopen -readonly -mountpoint "$W/tmpl" "$TEMPLATE" >/dev/null
trap 'hdiutil detach "$W/tmpl" -quiet 2>/dev/null || true; hdiutil detach "$W/rw" -quiet 2>/dev/null || true' EXIT
# Finder info and resource forks come along with ditto.
for f in .DS_Store .VolumeIcon.icns background.png "Thinkin' Science User Guide.pdf"; do
  ditto "$W/tmpl/$f" "$W/stage/$f"
done
hdiutil detach "$W/tmpl" -quiet
ditto "$APP" "$W/stage/Thinkin' Science.app"
ln -s /Applications "$W/stage/Applications"
$PY scripts/dmg_layout.py "$W/stage/.DS_Store" \
  "Thinkin' Science.app=140,300" \
  "Applications=418,300" \
  "Thinkin' Science User Guide.pdf=279,372"
# hdiutil -srcfolder drops the root folder's Finder flags: build read-write,
# set the custom-icon flag on the mounted volume, then compress.
hdiutil create -srcfolder "$W/stage" -volname "$VOL" -fs HFS+ -format UDRW -o "$W/rw.dmg"
hdiutil attach -nobrowse -noautoopen -mountpoint "$W/rw" "$W/rw.dmg" >/dev/null
SetFile -a C "$W/rw"
GetFileInfo -aC "$W/rw" | grep -qx 1
hdiutil detach "$W/rw" -quiet
trap - EXIT
hdiutil convert "$W/rw.dmg" -format UDZO -o "$OUT"
rm -rf "$W"
hdiutil verify "$OUT" >/dev/null
echo "built $OUT"
