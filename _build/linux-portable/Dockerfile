# The container build_linux_portable.sh builds RB4 and its launcher in: Ubuntu 22.04, whose C library
# (glibc 2.35) is what the result needs at the least (Ubuntu 22.04, Debian 12, Fedora 36, SteamOS 3
# and later), with a newer compiler (clang 21) and C++ library (GCC 14's, linked in) than it has.
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates gnupg wget software-properties-common git pkg-config python3 python3-pip \
    && add-apt-repository -y ppa:ubuntu-toolchain-r/test \
    && wget -qO- https://apt.llvm.org/llvm-snapshot.gpg.key | gpg --dearmor > /etc/apt/trusted.gpg.d/llvm.gpg \
    && echo "deb http://apt.llvm.org/jammy/ llvm-toolchain-jammy-21 main" > /etc/apt/sources.list.d/llvm.list \
    && apt-get update && apt-get install -y --no-install-recommends \
        clang-21 lld-21 g++-14 libstdc++-14-dev \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev \
        libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl-dev \
        libasound2-dev libpulse-dev libudev-dev libdbus-1-dev \
        dotnet-sdk-8.0 libpangoxft-1.0-0 libpangocairo-1.0-0 libgl1 libgmp10 \
    && rm -rf /var/lib/apt/lists/* \
    && ln -s /usr/bin/clang-21 /usr/local/bin/clang && ln -s /usr/bin/clang++-21 /usr/local/bin/clang++ \
    && ln -s /usr/bin/ld.lld-21 /usr/local/bin/ld.lld \
    && pip3 install --no-cache-dir "cmake>=3.28,<4" ninja
