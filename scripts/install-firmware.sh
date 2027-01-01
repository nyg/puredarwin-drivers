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
staged=
cleanup() {
    if [ -n "$staged" ]; then sudo rm -rf "$staged"; fi
    sudo umount "$mnt" 2>/dev/null || true
    rmdir "$mnt"
    if [ -n "$nvram_tmp" ]; then rm -f "$nvram_tmp"; fi
}
trap cleanup EXIT

refuse() {
    echo "$1 on $root, nothing was changed" >&2
    exit 1
}

sudo mount "$root" "$mnt"
for dir in /Library /Library/Firmware; do
    [ ! -L "$mnt$dir" ] || refuse "$dir is a link"
done

target=$mnt/Library/Firmware/brcm
system_brcm=/run/current-system/sw/Library/Firmware/brcm
if [ -L "$target" ]; then
    # Nix store layout: this link and those in the store are absolute, from here they would lead into this machine's own /run and /nix
    [ "$(readlink "$target")" = "$system_brcm" ] || refuse "/Library/Firmware/brcm is a link to $(readlink "$target")"
    generation=$(readlink "$mnt/run/current-system" || true)
    tree=$(readlink "$mnt$generation/sw" || true)
    case $generation:$tree in
        /nix/store/*:/nix/store/*) ;;
        *) refuse "/run/current-system does not lead to a system in the Nix store" ;;
    esac
    # the link moves with every pd-update, a folder in its place is left alone
    staged=$(sudo mktemp -d "$mnt/Library/Firmware/.brcm.XXXXXX")
    sudo chmod 755 "$staged"
    for file in "$mnt$tree/Library/Firmware/brcm"/*; do
        if [ -e "$file" ] || [ -L "$file" ]; then sudo ln -s "$system_brcm/${file##*/}" "$staged/"; fi
    done
fi

folder=${staged:-$target}
sudo mkdir -p "$folder"
sudo cp --remove-destination "$firmware"/* "$folder/"
sudo cp --remove-destination "$nvram" "$folder/brcmfmac43602-pcie.txt"
if [ -n "$staged" ]; then
    sync
    sudo rm "$target"
    sudo mv -T "$staged" "$target"
    staged=
    echo "/Library/Firmware/brcm was a link into PureDarwin's Nix store, it is now a folder that pd-update leaves as it is"
fi
sync
find "$target" -type f -exec sha256sum {} +
