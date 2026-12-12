#!/usr/bin/env bash
# fetch-real.sh: what the realistic cast is built from (tools/chars/build-real-cast.sh), downloaded and checked:
#   MPFB 2.0.18, the MakeHuman plugin for Blender (GPL-3.0-or-later; a tool, nothing of it ships), installed into the
#     flatpak Blender's user extensions
#   MakeHuman's asset packs, CC0 1.0 (static.makehumancommunity.org/assets/assetpacks.html): the system assets (base
#     skins, eyes, brows, lashes, teeth, hair), skins02 (a freckled skin), suits02 (the tunic, trousers, boots and
#     robes) and faceunits01 (the ARKit face units as MakeHuman targets), unpacked into out/mh/data
#   ambientCG's PBR sets, CC0 1.0 (ambientcg.com), unpacked into out/pbr
# The licences: LICENSE-real-cast.txt beside this script. Needs curl, unzip, sha256sum, flatpak Blender (5.x).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
Z="$HERE/out/zips"
mkdir -p "$Z" "$HERE/out/mh/data" "$HERE/out/pbr"
get() { # url sha256 [name] -> the file in out/zips
  local f="$Z/${3:-$(basename "$1")}"
  [ -f "$f" ] || curl -fsSL "$1" -o "$f"
  echo "$2  $f" | sha256sum -c --quiet
  echo "$f"
}
MPFB=$(get https://extensions.blender.org/download/sha256:c075b3e9b94b8e5556a5f03f4653602d02ea306de08126e8f55ed6dee28a2dad/add-on-mpfb-v2.0.18.zip c075b3e9b94b8e5556a5f03f4653602d02ea306de08126e8f55ed6dee28a2dad)
flatpak run --filesystem=home org.blender.Blender --command extension install-file -r user_default -e "$MPFB" >/dev/null
MH=https://files.makehumancommunity.org
for p in "asset_packs/makehuman_system_assets/makehuman_system_assets_cc0.zip b542127a8e25547c7c29c19f2d1d2adb9a664c80396ecd694095dbc8028a0107" \
         "asset_packs/skins02/skins02_cc0.zip 1613f1ef3afca53094511d26620ed7cf1d2dedc29ed3d384d60bdebe250698ae" \
         "asset_packs/suits02/suits02_cc0.zip 437f4d7ab92b698c1fb1047e7d62b22c11f195b2473e936118661dc8e6b7eb7a" \
         "functional/faceunits01.zip d113107bd7eb59f3af4df6fc0ec29bfcc593f496d0b336aec14f086a80ce7146"; do
  set -- $p
  unzip -q -o "$(get "$MH/$1" "$2")" -d "$HERE/out/mh/data"
done
while read -r a h; do
  f=$(get "https://ambientcg.com/get?file=${a}_2K-PNG.zip" "$h" "$a.zip")
  mkdir -p "$HERE/out/pbr/$a"
  unzip -q -o "$f" "*_Color.png" "*_NormalGL.png" "*_Roughness.png" "*_Metalness.png" "*_Opacity.png" -d "$HERE/out/pbr/$a" 2>/dev/null || true
done <<'EOF'
Chainmail004 3dce5a490799da1432f2f5e1100188d6f3c4231bb6eb2f10c4e84f30de6736d9
Fabric019 34dbe9bdee449978dfefad42fd041d494a6ade930110d61fc68addb6cb90d317
Fabric030 1612ac26dbcb1824e749353c55c172b3d7f45a38c13deed5c1253f64877c610d
Fabric031 3d36840b36147eaef92abb1bd33b2373acaa34a93c0189b7a36712846b71119e
Leather014 62ba952b265f6680bf64b0fa85d6afdb371a2d1587e54153e16cb5da34f359f5
Leather026 0e1a6616428a19d3f68ae7072d7bcc3c387a6a854e00103533f875a51bc29a7a
Leather037 055968fef7b4f1b401f30e9fa952e1b0ade2dfb27c82f297cef8e75eb67e3dc7
Metal038 e8df5ac6b1e8609b0b179fc652fd42907aeefb0779157c42913545c775c1177b
Metal047B 53c652e233693d28a3f6df8b49f773b9751a292d98b306c6f9bf35cb1e059329
Metal048C 20a085e14a0484f92e7a0a38596a711e3fcf48d7ec4db6ea736ffeba52087af7
Metal053C bc52649a77c24c285d00319865af83741ebe43757b531ac669e907085f3ecd1a
Metal055A c2133e7e0a178d501bce2a0e235863d581a9a81336118c8deb44e85e74340ec6
EOF
rm -rf "$Z"
cp "$HERE/LICENSE-real-cast.txt" "$HERE/out/mh/LICENSE.txt"
cp "$HERE/LICENSE-real-cast.txt" "$HERE/out/pbr/LICENSE.txt"
echo "fetched: out/mh/data, out/pbr; MPFB installed"
