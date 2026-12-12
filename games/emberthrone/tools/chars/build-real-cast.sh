#!/usr/bin/env bash
# build-real-cast.sh [name ...]: the realistic cast. Headless Blender with MPFB 2 (tools/chars/fetch-real.sh installs it
# and fetches the MakeHuman and ambientCG assets into out/) builds each figure (blender/real_cast.py) into out/real/,
# then make-real-cast.mjs writes its glb and .cwimport into assets/models/. CPU only; one Blender per figure.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
NAMES=("$@")
[ ${#NAMES[@]} -gt 0 ] || NAMES=(wayfarer warden guide raider brute lancer thornwarden tidecaller emberking)
for n in "${NAMES[@]}"; do
  flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
    --python "$HERE/blender/real_cast.py" -- "$HERE/out/mh/data" "$HERE/out" "$HERE/out/pbr" "$n" 2>&1 | grep -E '^\[real\]|^\[chars\]|Error|Traceback|line [0-9]+' || true
  [ -f "$HERE/out/real/$n.json" ] || { echo "build-real-cast: $n failed" >&2; exit 1; }
done
node "$HERE/make-real-cast.mjs" "${NAMES[@]}"
