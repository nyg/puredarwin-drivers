#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo "usage: $0 <kc-dir> <disk-image | esp-device root-device>" >&2
    exit 2
}

[ $# -eq 2 ] || [ $# -eq 3 ] || usage
kc=$1
[ -f "$kc/kernel" ] && [ -f "$kc/aux.kc" ] || { echo "$kc has no kernel and aux.kc" >&2; exit 1; }

loop=
if [ $# -eq 2 ]; then
    loop=$(sudo losetup -Pf --show "$2")
    esp=${loop}p1
    root=${loop}p2
else
    esp=$2
    root=$3
fi

mnt=$(mktemp -d)
cleanup() {
    sudo umount "$mnt/esp" "$mnt/root" 2>/dev/null || true
    [ -n "$loop" ] && sudo losetup -d "$loop"
    rm -rf "$mnt"
}
trap cleanup EXIT

mkdir "$mnt/esp" "$mnt/root"
sudo mount "$esp" "$mnt/esp"
sudo mount "$root" "$mnt/root"

kernel=$mnt/esp/EFI/BOOT/kernel
aux=$mnt/root/Library/KernelCollections/AuxiliaryKernelExtensions.kc
backup=$HOME/pd-backup/$(date +%Y%m%d-%H%M%S)
mkdir -p "$backup"
cp "$kernel" "$backup/kernel"
cp "$aux" "$backup/AuxiliaryKernelExtensions.kc"
echo "backup in $backup"

sudo cp "$kc/kernel" "$kernel"
sudo cp "$kc/aux.kc" "$aux"
sync

cmp "$kc/kernel" "$kernel"
cmp "$kc/aux.kc" "$aux"
sha256sum "$kernel" "$aux"
