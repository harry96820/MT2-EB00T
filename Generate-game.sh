#!/usr/bin/env bash
set -euo pipefail
SRC="${1:-}"
if [[ -z "$SRC" ]]; then
  read -r -p "Path to your extracted WMMT1 / assets folder: " SRC
fi
if [[ ! -d "$SRC" ]]; then
  echo "[ERROR] Folder not found: $SRC" >&2
  exit 1
fi

mkdir -p output/PSP/GAME/OpenWMMT/data/cars output/PSP/GAME/OpenWMMT/data/tracks
python3 tools/inspect_chihiro.py "$SRC" --out output/manifest.json

convert_if_present() {
  local name="$1" color="$2"
  for ext in glb obj; do
    if [[ -f "$SRC/${name}.${ext}" ]]; then
      python3 tools/bzm_format.py "$SRC/${name}.${ext}" "output/PSP/GAME/OpenWMMT/data/cars/${name}.bzm" --color "$color"
      break
    fi
  done
}

convert_if_present s30     "45,118,225"
convert_if_present fd3s    "220,54,54"
convert_if_present bnr32   "62,68,82"
convert_if_present z33     "24,28,36"
convert_if_present traffic "185,190,200"

echo "Done! Place EBOOT.PBP inside output/PSP/GAME/OpenWMMT/ and copy to your PSP/PPSSPP."
