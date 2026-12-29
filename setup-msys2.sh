#!/usr/bin/env bash
# Windows: run inside the MSYS2 UCRT64 terminal
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
P=mingw-w64-ucrt-x86_64
pacman -Syu --needed $P-gcc $P-cmake $P-ninja $P-qt6-base $P-qtkeychain-qt6 $P-mariadb lftp
cmake -S . -B build -G Ninja
cmake --build build
echo "Run from this terminal: ./build/qbeam.exe"
