#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/kernel"
CXX="${CXX:-clang++}"
LD="${LD:-ld.lld}"
mkdir -p "$BUILD_DIR"
"$CXX" --target=x86_64-unknown-none-elf -std=c++20 -O2 \
  -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector \
  -fno-pic -fno-pie -mno-red-zone -mcmodel=kernel -Wall -Wextra -Werror \
  -c "$ROOT_DIR/kernel/src/kernel.cpp" -o "$BUILD_DIR/kernel.o"
"$LD" -nostdlib -static -z max-page-size=0x1000 \
  -T "$ROOT_DIR/kernel/linker.ld" -o "$BUILD_DIR/kernel.elf" "$BUILD_DIR/kernel.o"
readelf -h "$BUILD_DIR/kernel.elf" | grep -q 'ELF64'
readelf -h "$BUILD_DIR/kernel.elf" | grep -q 'Advanced Micro Devices X86-64'
readelf -S "$BUILD_DIR/kernel.elf" | grep -q '.limine_requests'
echo "Kernel ELF created: $BUILD_DIR/kernel.elf"
