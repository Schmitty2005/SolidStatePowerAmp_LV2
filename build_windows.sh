#!/usr/bin/env bash
# build_windows.sh
#
# Cross-compiles SolidStatePowerAmp for Windows 64-bit using MinGW-w64.
# Run this script on a Linux host with mingw-w64 installed.
#
# Ubuntu/Debian:  sudo apt install gcc-mingw-w64-x86-64
# Fedora/RHEL:    sudo dnf install mingw64-gcc
# Arch:           sudo pacman -S mingw-w64-gcc

set -e

CC=x86_64-w64-mingw32-gcc

if ! command -v "$CC" &>/dev/null; then
    echo "ERROR: $CC not found."
    echo "Install with: sudo apt install gcc-mingw-w64-x86-64"
    exit 1
fi

echo "=== Building SolidStatePowerAmp for Windows 64-bit ==="
echo "Compiler: $($CC --version | head -1)"

mkdir -p windows_build/SolidStatePowerAmp.lv2

$CC -std=c99 -Wall -Wextra -Wno-unused-parameter \
    -O2 -ffast-math \
    -I. \
    -shared \
    -lm -static-libgcc \
    -Wl,--kill-at \
    -o windows_build/SolidStatePowerAmp.lv2/solid_state_power_amp.dll \
    src/solid_state_power_amp.c

echo "Built: windows_build/SolidStatePowerAmp.lv2/solid_state_power_amp.dll"

# Copy TTL files with Windows-appropriate manifest
cp ttl/solid_state_power_amp.ttl windows_build/SolidStatePowerAmp.lv2/

cat > windows_build/SolidStatePowerAmp.lv2/manifest.ttl << 'EOF'
@prefix lv2:  <http://lv2plug.in/ns/lv2core#> .
@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .

<https://github.com/solidstate/SolidStatePowerAmp>
    a lv2:Plugin ;
    lv2:binary <solid_state_power_amp.dll> ;
    rdfs:seeAlso <solid_state_power_amp.ttl> .
EOF

echo ""
echo "=== Windows LV2 bundle ready ==="
echo "windows_build/SolidStatePowerAmp.lv2/"
echo "  manifest.ttl"
echo "  solid_state_power_amp.ttl"
echo "  solid_state_power_amp.dll"
echo ""
echo "Install: copy the SolidStatePowerAmp.lv2 folder to:"
echo "  C:\\Users\\<username>\\AppData\\Roaming\\LV2\\"
echo "  or any path in your LV2_PATH environment variable."
