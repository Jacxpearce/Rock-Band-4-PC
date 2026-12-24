#!/usr/bin/env bash
# The song converters the launcher's DLC tab runs on Linux, put next to it (build_linux.sh runs this at its end):
#   build_convert_tools_linux.sh <folder>    <folder>/forgetool and <folder>/onyx
#
#   ForgeTool  the LibForge fork's command line (LGPL), a .NET Framework program on Windows: its sources, at the commit
#              below, built for .NET 8 by forgetool-linux/, the .NET runtime inside it. Needs the .NET 8 SDK (Ubuntu:
#              dotnet-sdk-8.0) and nuget.org.
#   Onyx       (GPL v3) the AppImage of the release build_all.ps1 takes, extracted.
#
# Downloads are kept in cache/. No part of Rock Band 4 is in them.

set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
out="$(mkdir -p "${1:?usage: $(basename "$0") <folder>}" && cd "$1" && pwd)"
cache="$root/cache"
mkdir -p "$cache"

libforge_commit=a794520f4ff42ba51cdb8c184b250ea841b21290
onyx_tag=20261016
onyx_sha256=dc9f8615489b69bbde2a318e17507760877b345897e41822d998e82f0669c193

# --- ForgeTool ---
libforge="$cache/LibForge"
if [ "$(git -C "$libforge" rev-parse HEAD 2> /dev/null)" != "$libforge_commit" ]; then
    echo "Downloading ForgeTool's source..."
    rm -rf "$libforge"
    git init -q "$libforge"
    git -C "$libforge" fetch -q --depth 1 https://github.com/Jacxpearce/LibForge "$libforge_commit"
    git -C "$libforge" checkout -q FETCH_HEAD
fi
echo "Compiling ForgeTool..."
rm -rf "$out/forgetool"
NUGET_PACKAGES="$cache/nuget" DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 \
    dotnet publish "$root/forgetool-linux/ForgeTool/ForgeTool.csproj" \
    -c Release -p:LibForge="$libforge" --artifacts-path "$cache/forgetool-linux" -o "$out/forgetool"
[ -x "$out/forgetool/ForgeTool" ] || { echo "ForgeTool was not produced"; exit 1; }
cp "$libforge/LICENSE.txt" "$out/forgetool/"
cat > "$out/forgetool/SOURCE.txt" << TEXT
ForgeTool (GNU LGPL): source at https://github.com/Jacxpearce/LibForge/tree/$libforge_commit
Built for Linux by the projects in _build/forgetool-linux of https://github.com/carlallen/Rock-Band-4-PC.
In it also: the .NET 8 runtime and System.Drawing.Common (MIT, https://github.com/dotnet), NVorbis, NLayer and
OggVorbisEncoder (MIT), Concentus (BSD 3-clause); their licenses are on their pages on https://www.nuget.org.
TEXT

# --- Onyx ---
appimage="$cache/onyx-$onyx_tag-linux-x64.AppImage"
if [ ! -f "$appimage" ]; then
    echo "Downloading Onyx $onyx_tag..."
    wget -q -O "$appimage.part" "https://github.com/mtolly/onyx/releases/download/$onyx_tag/$(basename "$appimage")"
    mv "$appimage.part" "$appimage"
fi
echo "$onyx_sha256  $appimage" | sha256sum -c --quiet \
    || { echo "$appimage is not Onyx $onyx_tag: delete it and build again"; exit 1; }
chmod +x "$appimage"
unpacked="$cache/onyx-unpacked"
rm -rf "$unpacked" "$out/onyx"
mkdir -p "$unpacked"
(cd "$unpacked" && "$appimage" --appimage-extract > /dev/null)
mkdir -p "$out/onyx/usr"
mv "$unpacked/squashfs-root/usr/bin" "$unpacked/squashfs-root/usr/lib" "$out/onyx/usr/"
rm -rf "$unpacked"
# What only other games, its previews and its manual use, as build_all.ps1 leaves out; and Magma, a Windows program the
# launcher does without on Linux (launcher/recomp_launcher/venue.h).
for part in rb3-updates magma-v1 magma-v2 magma-common makefsb4 xma2encode.exe power-gig player readme-images \
    README.html models textures shaders fonts sfx pkg-contents raps packed_codebooks_aoTuV_603.bin 3d-config.yml \
    reaper-preview.py reaper-preview.eel; do
    rm -r "$out/onyx/usr/bin/onyx-resources/$part"
done
echo "Onyx $onyx_tag (GNU GPL v3), without the resources of other games: source at https://github.com/mtolly/onyx/tree/$onyx_tag" \
    > "$out/onyx/SOURCE.txt"
echo "converters built: $out/forgetool, $out/onyx"
