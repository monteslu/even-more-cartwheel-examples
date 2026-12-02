#!/usr/bin/env bash
# make-ai-props.sh <source dir> [name ...]: the generated props (barrel, crate, sacks, brazier, pillar) from their
# image-to-3D sources into assets/models/<name>.glb. The sources (TRELLIS.2 and Step1X-3D output, about 100k faces and
# 6 to 15 MB each, listed with their sha256 in ai-props/sources.txt) are not kept in the repository; the directory
# holding them is the argument. Blender (flatpak org.blender.Blender, 5.x, headless, CPU) runs
# ai-props/convert_ai_props.py: weld, cut the brazier's baked flame, decimate (or remesh and bake the colour, for the
# sacks), orient, size to the old prop's footprint, pivot at the base on y = 0, scale the textures, write the glb.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC="$(cd "${1:?usage: make-ai-props.sh <source dir> [name ...]}" && pwd)"; shift
OUT="$HERE/../assets/models"
while read -r path sum _; do
  [[ -z "$path" || "$path" == \#* ]] && continue
  echo "$sum  $SRC/$path" | sha256sum -c --quiet - || { echo "source $path does not match ai-props/sources.txt" >&2; exit 1; }
done < "$HERE/ai-props/sources.txt"
flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
  --python "$HERE/ai-props/convert_ai_props.py" -- "$SRC" "$OUT" "$@" 2>&1 | grep -E '^\[aiprops\]|Error|Traceback|line [0-9]+' || true
NAMES=("$@"); [ ${#NAMES[@]} -gt 0 ] || NAMES=(barrel crate sacks brazier pillar)
for m in "${NAMES[@]}"; do [ -s "$OUT/$m.glb" ] || { echo "no $OUT/$m.glb" >&2; exit 1; }; done
