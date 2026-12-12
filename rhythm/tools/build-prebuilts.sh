#!/bin/sh
# Clang + LLD, without a target sysroot. Uses tools/m_pd.h only because
# a complete official SDK is unavailable in the build environment.
# For a release, prefer the official Pd headers and native/cross GCC.
set -eu
cd "$(dirname "$0")/.."
OUT=${1:-build/prebuilt}
CLANG=${CLANG:-clang}
mkdir -p "$OUT"
build() {
  target=$1; folder=$2; shift 2
  mkdir -p "$OUT/$folder/b4Lib"
  "$CLANG" --target="$target" "$@" -std=c11 -O2 -Wall -Wextra \
    -fPIC -ffreestanding -fno-stack-protector -fvisibility=hidden \
    -Itools -shared -nostdlib -fuse-ld=lld \
    -Wl,--hash-style=both -o "$OUT/$folder/b4Lib/rhythm.pd_linux" rhythm.c
  cp rhythm-help.pd "$OUT/$folder/b4Lib/"
}
build aarch64-linux-gnu linux-arm64
build armv7-linux-gnueabihf linux-armv7 -mcpu=cortex-a7 -mfloat-abi=hard
build x86_64-linux-gnu linux-amd64
