#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo "usage: $0 [--neuswc <neuswc-dir>] [--neuswc-env] [--wifi-service] [--dns] <kc-dir> <disk-image | esp-device root-device>" >&2
    exit 2
}

neuswc=
write_env=
wifi_service=
dns=
while [ $# -gt 0 ]; do
    case $1 in
        --neuswc)
            [ $# -ge 2 ] || usage
            neuswc=$2
            shift 2
            ;;
        --neuswc-env)
            write_env=1
            shift
            ;;
        --wifi-service)
            wifi_service=1
            shift
            ;;
        --dns)
            dns=1
            shift
            ;;
        *)
            break
            ;;
    esac
done
[ -z "$neuswc" ] || [ -f "$neuswc/bin/neuswc" ] || { echo "$neuswc has no bin/neuswc" >&2; exit 1; }
python=
[ -z "$wifi_service" ] || python=$(command -v python3) || { echo "--wifi-service needs python3" >&2; exit 1; }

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
sudo mount -o ro "$root" "$mnt/root"
if [ -L "$mnt/root/run/current-system" ]; then
    echo "$root keeps PureDarwin's system in its Nix store, where only pd-update can replace the kernel collection and neuswc. Nothing was changed, see Install in README.md" >&2
    exit 1
fi
sudo mount -o remount,rw "$mnt/root"
sudo mount "$esp" "$mnt/esp"

kernel=$mnt/esp/EFI/BOOT/kernel
aux=$mnt/root/Library/KernelCollections/AuxiliaryKernelExtensions.kc
compositor=$mnt/root/bin/neuswc
[ -z "$neuswc" ] || [ -f "$compositor" ] || { echo "$root has no /bin/neuswc" >&2; exit 1; }

backup=$HOME/pd-backup/$(date +%Y%m%d-%H%M%S)
mkdir -p "$backup"
cp "$kernel" "$backup/kernel"
cp "$aux" "$backup/AuxiliaryKernelExtensions.kc"
[ -z "$neuswc" ] || cp "$compositor" "$backup/neuswc"
echo "backup in $backup"

sudo cp "$kc/kernel" "$kernel"
sudo cp "$kc/aux.kc" "$aux"
sync

cmp "$kc/kernel" "$kernel"
cmp "$kc/aux.kc" "$aux"
sha256sum "$kernel" "$aux"

if [ -n "$neuswc" ]; then
    sudo cp "$neuswc/bin/neuswc" "$compositor"
    sync
    cmp "$neuswc/bin/neuswc" "$compositor"
    sha256sum "$compositor"
fi

env=$mnt/root/etc/neuswc.env
if [ -e "$env" ]; then
    [ -z "$write_env" ] || echo "/etc/neuswc.env exists, left as it is"
    for var in SWC_WAIT_HW_FB SWC_DISPLAY_MODE; do
        grep -Eq "^[^#]*$var=" "$env" || echo "/etc/neuswc.env does not set $var: see Display in README.md" >&2
    done
elif [ -n "$write_env" ]; then
    printf '%s\n' 'NEUSWC_ENV="SWC_WAIT_HW_FB=60 SWC_DISPLAY_MODE=1680x1050"' 'NEUSWC_LOG=/var/log/neuswc.log' | sudo tee "$env" >/dev/null
    touch "$backup/neuswc.env.created"
    echo "wrote /etc/neuswc.env, which did not exist: delete it to undo"
else
    echo "no /etc/neuswc.env: --neuswc-env writes one, see Display in README.md" >&2
fi

if [ -n "$wifi_service" ]; then
    sudo "$python" "$(dirname "$0")/wifi-service.py" "$mnt/root/Library/Preferences/SystemConfiguration" "$backup"
fi

if [ -n "$dns" ]; then
    resolv=$mnt/root/etc/resolv.conf
    if [ -L "$resolv" ] && [ "$(readlink "$resolv")" = /var/run/resolv.conf ]; then
        echo "/etc/resolv.conf already links to /var/run/resolv.conf"
    else
        [ ! -e "$resolv" ] && [ ! -L "$resolv" ] || cp -P "$resolv" "$backup/resolv.conf"
        sudo ln -sfn /var/run/resolv.conf "$resolv"
        echo "linked /etc/resolv.conf to /var/run/resolv.conf"
    fi
    job=$mnt/root/System/Library/LaunchDaemons/io.github.nyg.mdnsd-dns-reload.plist
    if [ -e "$job" ]; then
        cp "$job" "$backup/"
    else
        touch "$backup/io.github.nyg.mdnsd-dns-reload.plist.created"
    fi
    sudo install -m 644 -o 0 -g 0 "$(dirname "$0")/mdnsd-dns-reload.plist" "$job"
    cmp "$(dirname "$0")/mdnsd-dns-reload.plist" "$job"
fi
