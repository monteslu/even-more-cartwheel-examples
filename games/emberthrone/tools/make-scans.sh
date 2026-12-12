#!/usr/bin/env bash
# make-scans.sh [name ...]: the world's rock and plants from CC0 photo-scanned Poly Haven models (see CREDITS): the
# boulders and scattered stones (rock), the standing rocks (rock_tall), the cliff pieces world.c heaps over every steep
# face (cliffs.glb: cliff_a..c grey, crag_a..c warm sandstone), the mossy rock clusters and the big outcrops that break
# up the open ground (rock_moss_a, rock_moss_b, outcrop_a, outcrop_b), and the plants the terrain scatters (fern, bush,
# bush_flowers, flowers_a, flowers_b, grass_tall, grass_wispy, plant). Fetches each model's 1k glTF once into
# out/scan-src (not committed; a plant's alpha map is put into its colour map, which Poly Haven's glTF names as a JPEG
# with no alpha), then headless Blender (flatpak org.blender.Blender) runs real/convert_scans.py: joined, decimated to
# a budget, sized, base on y = 0, textures resized, written to assets/models/<name>.glb.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
SRC="$ROOT/out/scan-src"
OUT="$HERE/../assets/models"
PLANTS="fern_02 shrub_02 celandine_01 dandelion_01 grass_medium_02 nettle_plant"
fetch() { # <id> <dir>: the 1k glTF and what it includes (and, for a plant, its alpha map as textures/alpha.png)
  curl -sf "https://api.polyhaven.com/files/$1" | node -e '
    let s = ""; process.stdin.on("data", (d) => (s += d)).on("end", () => {
      const j = JSON.parse(s), g = j.gltf["1k"].gltf, d = process.argv[1];
      console.log(g.url + " " + d + "/" + g.url.split("/").pop());
      for (const [k, v] of Object.entries(g.include)) console.log(v.url + " " + d + "/" + k);
      if (process.argv[2] === "plant") console.log(j.Alpha["1k"].png.url + " " + d + "/textures/alpha.png");
    });' "$2" "${3:-}" | while read -r url file; do mkdir -p "$(dirname "$file")"; curl -sfL -o "$file" "$url"; done
}
for id in boulder_01 namaqualand_boulder_03 rock_face_01 rock_face_02 mountainside namaqualand_cliff_01 namaqualand_cliff_02 namaqualand_boulders_01 rock_moss_set_01 rock_moss_set_02; do
  d="$SRC/$id"; mkdir -p "$d"
  [ -s "$d/${id}_1k.gltf" ] || fetch "$id" "$d"
done
for id in $PLANTS; do
  d="$SRC/$id"; mkdir -p "$d"
  [ -s "$d/${id}_1k.gltf" ] && [ -s "$d/textures/alpha.png" ] || fetch "$id" "$d" plant
  [ -s "$d/textures/${id}_diff_1k.png" ] && continue
  magick "$d/textures/${id}_diff_1k.jpg" \( "$d/textures/alpha.png" -colorspace gray -alpha off \) -compose copy-opacity -composite -depth 8 "$d/textures/${id}_diff_1k.png"
  node -e 'const fs = require("fs"), f = process.argv[1], j = JSON.parse(fs.readFileSync(f, "utf8"));
    for (const im of j.images) if (im.uri.endsWith("_diff_1k.jpg")) im.uri = im.uri.replace(/jpg$/, "png"), im.mimeType = "image/png";
    fs.writeFileSync(f, JSON.stringify(j));' "$d/${id}_1k.gltf"
done
flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
  --python "$HERE/real/convert_scans.py" -- "$SRC" "$OUT" "$@" 2>&1 | grep -E '^\[scans\]|Error|Traceback|line [0-9]+' || true
for m in fern bush bush_flowers flowers_a flowers_b grass_tall grass_wispy plant; do
  [ -s "$OUT/$m.glb" ] && node "$HERE/real/glb-mask.mjs" "$OUT/$m.glb"
done
