#!/usr/bin/env bash
set -euo pipefail

[ $# -ge 1 ] || { echo "usage: $0 <disk-image> [qemu-args...]" >&2; exit 2; }
image=$(realpath "$1")
shift

export PUREDARWIN_IMAGE=$image
export PUREDARWIN_VM_DISPLAY=${PUREDARWIN_VM_DISPLAY:-none}
export PUREDARWIN_VM_STATE_DIR=${PUREDARWIN_VM_STATE_DIR:-$(dirname "$image")/state}
exec nix run "$(dirname "$(realpath "$0")")/..#kvm" -- "$@"
