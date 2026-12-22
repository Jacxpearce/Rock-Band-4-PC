#!/usr/bin/env bash
# Builds RB4 and its launcher for most Linux distributions: build_linux.sh in a container of
# Ubuntu 22.04 (linux-portable/Dockerfile), the C++ runtime linked in, so they need glibc 2.35 or
# later and nothing newer than what any desktop has. Needs Docker (or Podman as docker).
# Output: build-linux-portable/ (RB4, "Rock Band 4 Launcher", fonts/, native_shaders/).
# Log: build-linux-portable.log.
#
# No part of Rock Band 4 is built into anything here.

set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$root/.." && pwd)"
image=rb4-linux-build

echo "Preparing the build container (the first time only takes a few minutes)..."
docker build -q -t "$image" "$root/linux-portable" > /dev/null

docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp \
    -e RB4_BUILD_DIR=/repo/_build/build-linux-portable \
    -e RB4_LAUNCHER_BUILD_DIR=/repo/_build/launcher/launcher_build_linux_portable \
    -e RB4_BUILD_LOG=/repo/_build/build-linux-portable.log \
    -e RB4_PORTABLE=1 \
    -v "$repo:/repo" -w /repo/_build "$image" ./build_linux.sh

# What the result needs of the C library, its newest symbol version.
for file in "$root/build-linux-portable/RB4" "$root/build-linux-portable/Rock Band 4 Launcher"; do
    need=$(objdump -T "$file" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
    echo "$(basename "$file"): needs $need"
done
