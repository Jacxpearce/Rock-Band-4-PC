#!/usr/bin/env bash
# Builds RB4 (the game's executable) on Linux: the fork at its release commit, this project's
# patches (patches/*.patch), then the RB4Native target with clang. The Linux side of
# build_all.ps1's steps 2 and 3; the launcher and the package are not built here yet.
#
# Needs: git, cmake, ninja, clang/clang++, and the development packages of X11, Wayland, ALSA,
# PulseAudio and udev (Ubuntu: libx11-dev libxrandr-dev libxcursor-dev libxi-dev libxext-dev
# libwayland-dev libxkbcommon-dev libasound2-dev libpulse-dev libudev-dev).
# Output: build-linux/RB4. Log: build-linux.log.
#
# No part of Rock Band 4 is built into anything here.

set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
src="$root/src"
build="$root/build-linux"
log="$root/build-linux.log"
: > "$log"

say() { echo "$*" | tee -a "$log"; }
run() { "$@" >> "$log" 2>&1 || { say "FAILED: $* (see build-linux.log)"; exit 1; }; }

for tool in git cmake ninja clang clang++; do
    command -v "$tool" > /dev/null || { say "$tool was not found"; exit 1; }
done

export GIT_COMMITTER_NAME=RB4Recomp GIT_COMMITTER_EMAIL=rb4@local
if [ ! -d "$src/.git" ]; then
    say "Downloading the source (first build only)..."
    run git clone --branch rb4dx https://github.com/mothership-q/shadPS4-rb4.git "$src"
fi
cd "$src"
git am --abort > /dev/null 2>&1 || true
run git checkout -q -f -B rb4-work 39e61201
run git reset -q --hard
run git clean -fdq
patches=("$root"/patches/*.patch)
i=0
for patch in "${patches[@]}"; do
    i=$((i + 1))
    printf '  %3d/%d  %s\n' "$i" "${#patches[@]}" "$(basename "$patch")" | tee -a "$log"
    git am -q "$patch" >> "$log" 2>&1 || { git am --abort; say "$(basename "$patch") did not apply"; exit 1; }
done
say "Updating the submodules..."
run git submodule update --init --recursive --depth 1

# libusb's udev backend (USB hotplug) needs libudev's headers; without them it is left out.
udev=ON
pkg-config --exists libudev 2> /dev/null || { udev=OFF; say "no libudev headers: USB hotplug left out"; }

say "Compiling RB4 (20-60 minutes the first time, less after)..."
run cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DENABLE_DISCORD_RPC=OFF \
    -DLIBUSB_ENABLE_UDEV=$udev
run cmake --build "$build" --parallel --target RB4Native
[ -x "$build/RB4" ] || { say "RB4 was not produced (see build-linux.log)"; exit 1; }
say "RB4 built: $build/RB4"
