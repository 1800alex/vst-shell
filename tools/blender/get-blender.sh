#!/usr/bin/env bash
# Download the pinned official Blender into .tools/blender (1.2 GB unpacked, gitignored). Does nothing if it is there.
# Not the distribution's package: that one is built without the denoiser.
set -euo pipefail
cd "$(dirname "$0")/../.."
VERSION=5.2.6
SHA=cb46b4a3f2cb033e4a1813d024ca5b184bd8738194e5aca8e6d313cd8a4cde4e
[[ -x .tools/blender/blender ]] && exit 0
tar=.tools/blender-$VERSION.tar.xz
mkdir -p .tools/blender
curl -fL -o "$tar" "https://download.blender.org/release/Blender${VERSION%.*}/blender-$VERSION-linux-x64.tar.xz"
echo "$SHA  $tar" | sha256sum -c
tar -xJf "$tar" -C .tools/blender --strip-components=1
rm "$tar"
