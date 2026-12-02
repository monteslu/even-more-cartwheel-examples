#!/usr/bin/env bash
# make-rocks.sh [name ...]: the boulders (rock: the hollow's boulders and the scattered stones; rock_tall: the canyon's,
# the heights' and the wood's standing rocks) from CC0 photo-scanned Poly Haven models (see CREDITS). Fetches each
# model's 1k glTF (mesh, colour, normal and roughness maps) once into out/rock-src (not committed), then Blender
# (flatpak org.blender.Blender, headless) runs ai-props/convert_ai_props.py on them as on the generated props:
# decimate to the budget, size to the old prop's footprint, base on y = 0, write assets/models/<name>.glb.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
SRC="$ROOT/out/rock-src"
OUT="$HERE/../assets/models"
for id in boulder_01 namaqualand_boulder_03; do
  d="$SRC/ph/$id"; mkdir -p "$d/textures"
  [ -s "$d/${id}_1k.gltf" ] && continue
  curl -sf "https://api.polyhaven.com/files/$id" | node -e '
    let s = ""; process.stdin.on("data", (d) => (s += d)).on("end", () => {
      const g = JSON.parse(s).gltf["1k"].gltf;
      console.log(g.url + " " + process.argv[1] + "/" + g.url.split("/").pop());
      for (const [k, v] of Object.entries(g.include)) console.log(v.url + " " + process.argv[1] + "/" + k);
    });' "$d" | while read -r url file; do curl -sfL -o "$file" "$url"; done
done
NAMES=("$@"); [ ${#NAMES[@]} -gt 0 ] || NAMES=(rock rock_tall)
flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
  --python "$HERE/ai-props/convert_ai_props.py" -- "$SRC" "$OUT" "${NAMES[@]}" 2>&1 | grep -E '^\[aiprops\]|Error|Traceback|line [0-9]+' || true
for m in "${NAMES[@]}"; do [ -s "$OUT/$m.glb" ] || { echo "no $OUT/$m.glb" >&2; exit 1; }; done
