#!/bin/sh
# Installs what the build and the tests need (idempotent):
#   - Chilly Willy's Sega devkit (viciious/32XDK 20220418) in /opt/toolchains/sega
#   - a PicoDrive libretro core with two test hooks, in tests/emu/
#   - the headless harness, tests/harness
set -e
cd "$(dirname "$0")"
if [ ! -x /opt/toolchains/sega/sh-elf/bin/sh-elf-gcc ]; then
    curl -LO https://github.com/viciious/32XDK/releases/download/20220418/chillys-sega-devkit-20220418-opt.tar.zst
    zstdcat chillys-sega-devkit-20220418-opt.tar.zst | sudo tar -C / -x
    rm chillys-sega-devkit-20220418-opt.tar.zst
fi
if [ ! -f tests/emu/picodrive_libretro.so ]; then
    rm -rf /tmp/picodrive
    git clone --depth 1 --recurse-submodules https://github.com/libretro/picodrive.git /tmp/picodrive
    (cd /tmp/picodrive && git apply "$OLDPWD/tests/picodrive_hooks.patch" && \
     make -f Makefile.libretro platform=unix -j"$(nproc)")
    mkdir -p tests/emu
    cp /tmp/picodrive/picodrive_libretro.so tests/emu/
fi
gcc -O2 -o tests/harness tests/harness.c -Itests -ldl
echo "setup done: make && make test"
