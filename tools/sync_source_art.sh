#!/usr/bin/env bash
# Copy the reusable art from the browser game into SourceArt/ (stored in Git LFS, local store).
# Usage: tools/sync_source_art.sh [path-to-browser-game-repo]
# Preview renders, backups and build output are skipped.
set -euo pipefail

SRC="${1:-C:/Users/Admin/.t3/scratch/2026-12-11-4-18-2026-glb-t3-e9825c86}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DST="$ROOT/SourceArt/BrowserGame"

copy_dir() { # $1 = source subdir, $2 = dest subdir
  mkdir -p "$DST/$2"
  (cd "$SRC/$1" && find . -type f \
      ! -path '*/previews/*' ! -name '*.bak' ! -name '*.blend1' \
      \( -iname '*.glb' -o -iname '*.jpg' -o -iname '*.png' -o -iname '*.json' -o -iname '*.mp3' -o -iname '*.txt' \) \
      -print0) | while IFS= read -r -d '' f; do
    mkdir -p "$DST/$2/$(dirname "$f")"
    cp -u "$SRC/$1/$f" "$DST/$2/$f"
  done
}

copy_dir assets/viewmodels  Viewmodels
copy_dir assets/characters  Characters
copy_dir assets/blender     Props
copy_dir assets/materials   Materials
copy_dir assets/vegetation  Vegetation
copy_dir assets/forge       Forge
copy_dir body               PlayerBody
copy_dir arms               ArmsLegacy
copy_dir scan               Scan
copy_dir sounds             Sounds
cp -u "$SRC/assets/gallery-packed.glb" "$DST/Props/gallery.glb"
cp -u "$SRC/src/site.json" "$SRC/src/layout.json" "$DST/"

( cd "$SRC" && git rev-parse HEAD ) > "$DST/SOURCE_COMMIT.txt"
echo "Synced into $DST from $(cat "$DST/SOURCE_COMMIT.txt")"
du -sh "$DST"
