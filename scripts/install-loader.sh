#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo "usage: $0 <loader-dir> <esp-device> [WxH | -]" >&2
    echo "  WxH sets gop-mode=WxH in boot-args.txt, - removes it, nothing leaves it as it is" >&2
    exit 2
}

[ $# -eq 2 ] || [ $# -eq 3 ] || usage
loader=$1/xnu-loader.efi
esp=$2
mode=${3:-}
[ -f "$loader" ] || { echo "$1 has no xnu-loader.efi" >&2; exit 1; }
case $mode in
    ''|-|[0-9]*x[0-9]*) ;;
    *) usage ;;
esac

mnt=$(mktemp -d)
cleanup() {
    sudo umount "$mnt" 2>/dev/null || true
    rmdir "$mnt"
}
trap cleanup EXIT

sudo mount "$esp" "$mnt"

efi=$mnt/EFI/BOOT/BOOTX64.EFI
args=$mnt/EFI/BOOT/boot-args.txt
backup=$HOME/pd-backup/$(date +%Y%m%d-%H%M%S)
mkdir -p "$backup"
cp "$efi" "$backup/BOOTX64.EFI"
cp "$args" "$backup/boot-args.txt"
echo "backup in $backup"

sudo cp "$loader" "$efi"
if [ -n "$mode" ]; then
    line=$(sed -E 's/(^| )gop-mode=[^ ]*//g; s/^ //' "$args" | tr -d '\n')
    [ "$mode" != - ] && line="$line gop-mode=$mode"
    printf '%s' "$line" | sudo tee "$args" >/dev/null
fi
sync

cmp "$loader" "$efi"
sha256sum "$efi"
cat "$args"
echo
