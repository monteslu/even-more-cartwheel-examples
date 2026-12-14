#!/usr/bin/env bash
set -euo pipefail

# Only query the Ubuntu archives for these packages. Unrelated runner
# feeds can fail apt-get update before the build even starts.
list=/etc/apt/sources.list.d/ubuntu.sources
if [[ ! -s "$list" ]]; then list=/etc/apt/sources.list; fi
sources=(-o Dir::Etc::sourcelist="$list" -o Dir::Etc::sourceparts=-)
sudo apt-get "${sources[@]}" update
sudo apt-get "${sources[@]}" install -y --no-install-recommends \
  cmake ninja-build libgles2 libegl1 libegl-mesa0 libgl1-mesa-dri "$@"
