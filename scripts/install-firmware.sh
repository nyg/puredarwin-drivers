#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo "usage: $0 <firmware-dir> <root-device> [nvram-file]" >&2
    echo "  firmware-dir is the flake's firmware output, nvram-file defaults to Linux's brcmfmac43602-pcie.txt" >&2
    exit 2
}

[ $# -eq 2 ] || [ $# -eq 3 ] || usage
firmware=$1/Library/Firmware/brcm
root=$2
nvram=${3:-/usr/lib/firmware/brcm/brcmfmac43602-pcie.txt}
[ -f "$firmware/brcmfmac43602-pcie.bin" ] || { echo "$firmware has no brcmfmac43602-pcie.bin" >&2; exit 1; }

nvram_tmp=
if [ ! -f "$nvram" ] && [ -f "$nvram.zst" ]; then
    nvram_tmp=$(mktemp)
    zstd -dqf "$nvram.zst" -o "$nvram_tmp"
    nvram=$nvram_tmp
fi
[ -f "$nvram" ] || { echo "no NVRAM file at $nvram" >&2; exit 1; }

mnt=$(mktemp -d)
cleanup() {
    sudo umount "$mnt" 2>/dev/null || true
    rmdir "$mnt"
    if [ -n "$nvram_tmp" ]; then rm -f "$nvram_tmp"; fi
}
trap cleanup EXIT

sudo mount "$root" "$mnt"
target=$mnt/Library/Firmware/brcm
sudo mkdir -p "$target"
sudo cp "$firmware"/* "$target/"
sudo cp "$nvram" "$target/brcmfmac43602-pcie.txt"
sync
sha256sum "$target"/*
