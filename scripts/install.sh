#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo "usage: $0 [--neuswc <neuswc-dir>] <kc-dir> <disk-image | esp-device root-device>" >&2
    exit 2
}

neuswc=
if [ "${1:-}" = --neuswc ]; then
    [ $# -ge 2 ] || usage
    neuswc=$2
    shift 2
    [ -f "$neuswc/bin/neuswc" ] || { echo "$neuswc has no bin/neuswc" >&2; exit 1; }
fi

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

if [ -n "$neuswc" ]; then
    cp "$mnt/root/bin/neuswc" "$backup/neuswc"
    sudo cp "$neuswc/bin/neuswc" "$mnt/root/bin/neuswc"
    sync
    cmp "$neuswc/bin/neuswc" "$mnt/root/bin/neuswc"
    sha256sum "$mnt/root/bin/neuswc"
fi

env=$mnt/root/etc/neuswc.env
if [ -e "$env" ]; then
    for var in SWC_WAIT_HW_FB SWC_DISPLAY_MODE; do
        grep -q "$var=" "$env" || echo "/etc/neuswc.env has no $var: see Display in README.md" >&2
    done
else
    printf '%s\n' 'NEUSWC_ENV="SWC_WAIT_HW_FB=60 SWC_DISPLAY_MODE=1680x1050"' 'NEUSWC_LOG=/var/log/neuswc.log' | sudo tee "$env" >/dev/null
    echo "wrote /etc/neuswc.env"
fi
