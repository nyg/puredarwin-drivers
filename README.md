# puredarwin-drivers

Out-of-tree drivers and patches for [PureDarwin](https://github.com/PureDarwin/PureDarwin), written for a MacBook Pro (15-inch, 2016), model `MacBookPro13,3`. Everything is MIT licensed when possible; the patches keep the licence of the PureDarwin files they change.

The code is AI-assisted (written with Claude), in a controlled way: the drivers were written only from BSD and MIT licensed code, PureDarwin's own source, the MacBook's ACPI tables and what the hardware shows, never from GPL code or Apple's drivers. Each driver's provenance note, in [`provenance/`](provenance/), lists what was read.

## Contents

- [Already upstreamed](#already-upstreamed)
  - [Drivers](#drivers)
  - [Patches](#patches)
- [Not (yet) upstreamed](#not-yet-upstreamed)
- [Build](#build)
- [Install](#install)
  - [On a Nix store system](#on-a-nix-store-system)
- [Wi-Fi](#wi-fi)
- [Keyboard backlight](#keyboard-backlight)
- [Display](#display)

## Already upstreamed

PureDarwin has these now, or its own replacement, and they are no longer in this repository. The names are the ones they had here.

### Drivers

The keyboard and trackpad are Apple's SPI "topcase", behind the SPI controller of Intel's LPSS. Four drivers handle them:

- `kexts/ACPISPI`: finds SPI devices in ACPI (their SPI connection and interrupt resources) and publishes them for drivers to match. It is compiled into PureDarwin's `PDACPIPlatform`, hooked in by `patches/PDACPIPlatform-publish-spi-devices.patch`. In PureDarwin 2026.12 as `PDACPISPI.cpp` in `PDACPIPlatform`: [PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683). Provenance: [`provenance/PDACPISPI.md`](provenance/PDACPISPI.md).
- `kexts/SPIFamily`: a small library kext with the SPI controller class the other two use. In PureDarwin 2026.12 as `PDSPIFamily`: [PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683). Provenance: [`provenance/PDSPIFamily.md`](provenance/PDSPIFamily.md).
- `kexts/IntelLPSSSPI`: the SPI controller driver for Sunrise Point (100-series PCH), PCI IDs `8086:a129`, `8086:a12a`, `8086:9d29` and `8086:9d2a`. In PureDarwin 2026.12 as `PDIntelLPSSSPI`: [PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683). Provenance: [`provenance/PDIntelLPSSSPI.md`](provenance/PDIntelLPSSSPI.md).
- `kexts/AppleSPITopcase`: talks to the topcase (ACPI `APP000D`), publishes the keyboard and trackpad as HID devices, switches the trackpad to multitouch and turns its frames into pointer, scroll and button reports. In PureDarwin 2026.12 as `PDAppleSPITopcase`: [PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683). Provenance: [`provenance/PDAppleSPITopcase.md`](provenance/PDAppleSPITopcase.md).

The Wi-Fi card is a Broadcom BCM43602 (PCI `14e4:43ba`) that runs its own firmware ("FullMAC"):

- `kexts/BroadcomFullMAC`: loads the firmware and its NVRAM file, talks to the card over PCIe with Broadcom's "msgbuf" rings, and plugs into PureDarwin's `IO80211Family`, so `wifiutil` scans and joins networks through net80211 and frames reach the network stack as Ethernet. Replaced by PureDarwin's `PDBwfm`, OpenBSD's `bwfm(4)` on `IO80211Family`: [PureDarwin#362](https://github.com/PureDarwin/PureDarwin/pull/362).

### Patches

The patches changed PureDarwin's own drivers and its compositor:

- `RavynXHCIPort-bar0-in-bridge-window.patch` and `RavynXHCIPort-leave-generic-devices-unconfigured.patch`: the Thunderbolt 3 USB controllers (xHCI) work, and USB devices other than hubs and disks are left for their own driver to configure. In PureDarwin 2026.12: [PureDarwin@f81019f1](https://github.com/PureDarwin/PureDarwin/commit/f81019f18959e813d3025f9be0c281d043a6671e).
- `PDUSBNCM-ntb-layout-and-output-queue.patch` and `PDUSBNCM-match-ax88179a.patch`: the CDC-NCM Ethernet driver lays out its transfer blocks as the device asks, queues packets instead of failing `send()` when its buffers are busy, and matches the AX88179A. In PureDarwin 2026.12: [PureDarwin@abd25438](https://github.com/PureDarwin/PureDarwin/commit/abd2543809272e07ed86a29d2c38e5467e9b49f8).
- `PDDRMDevice-polaris-has-no-psp.patch`: PureDarwin's AMD GPU glue no longer rejects Polaris GPUs, which have no PSP, before amdgpu runs. Merged upstream in [PureDarwin#249](https://github.com/PureDarwin/PureDarwin/pull/249).
- `fbsdkpi-acpi-tables-in-shared-library.patch`: drivers that share PureDarwin's FreeBSD/Linux compatibility layer can read ACPI tables, so amdgpu finds the Radeon Pro 450's VBIOS in the firmware's VFCT table instead of stopping with "Unable to locate a BIOS ROM". amdgpu then loads its firmware and starts the display code. Merged upstream in [PureDarwin#249](https://github.com/PureDarwin/PureDarwin/pull/249).
- `PDDRMamdgpu-optimize-dce-calcs.patch`: PureDarwin builds without optimisation, and then amdgpu's bandwidth check for DCE 11 GPUs (`calculate_bandwidth` in `dce_calcs.c`) takes 17 KB of stack, so the Mac panicked with a kernel stack overflow when PureDarwin's framebuffer first asked amdgpu for the panel's modes. The patch compiles that file with `-O2`, which brought the frame under 400 bytes, and with `-mno-implicit-float`, so the optimiser does not move data through SSE registers, which kernel code must leave alone outside `kernel_fpu_begin`. Merged upstream in [PureDarwin#249](https://github.com/PureDarwin/PureDarwin/pull/249).
- `IO80211Controller-drops-are-not-errors.patch`: when a Wi-Fi driver's send queue is full, the frame is dropped silently instead of failing `send()` with "Operation not permitted", which closed TCP connections under load. Merged upstream in [PureDarwin#250](https://github.com/PureDarwin/PureDarwin/pull/250).
- `neuswc-cursor-damage-only.patch`: PureDarwin's compositor, `neuswc`, redrew the whole screen whenever the pointer moved. It now redraws only where the cursor was and where it is, which its present step already handles; a dragged window then redraws only its old and new place, and the drag keeps up with the display's 60 Hz. Merged upstream in [PureDarwin#268](https://github.com/PureDarwin/PureDarwin/pull/268).
- `neuwld-free-orphaned-render-targets.patch` and `neuswc-flip-pair-on-mode-switch.patch`: after the display mode changed twice while the desktop ran, `neuswc` gave up compositing on the GPU and stayed on the CPU until it restarted. Its GL renderer, neuwld, which is linked into `neuswc`, has four slots for the buffers it draws into and never freed one; each mode takes two, so the buffers of a third mode found no slot and the next frame failed. The renderer now frees a slot, with its texture and buffer, once the compositor has dropped that buffer. And the compositor now imports the new mode's pair of scanout buffers as soon as the mode changes, where it used to wait for the first frame to fail. Merged upstream in [PureDarwin#268](https://github.com/PureDarwin/PureDarwin/pull/268).
- `IOGOPFramebuffer-write-combine-and-half-size-mode.patch`: PureDarwin's firmware framebuffer driver maps the framebuffer write-combined; it was mapped uncached, at about 13 MB/s. It also offers a second mode at half the size each way, 1680×1050: in it the compositor draws into two buffers in memory and flips them, and the driver doubles each changed row onto the screen. In PureDarwin 2026.12: [PureDarwin@eb1784b7](https://github.com/PureDarwin/PureDarwin/commit/eb1784b713acab29ba930f8f286c6034a714292d).

## Not (yet) upstreamed

- [`patches/neuswc-screensaver.patch`](patches/neuswc-screensaver.patch): a screensaver in `neuswc`. After five minutes without input it turns every screen black, with the time in large grey digits drifting slowly across it, and after thirty minutes it stops drawing at all. The first key, click, motion or scroll ends it and reaches no application. This patch is not in the kernel collection: the flake's `neuswc` output builds the compositor with it (see [Display](#display)).
- `scripts/install-firmware.sh`: adds the Wi-Fi card's NVRAM file, which is specific to this Mac and which PureDarwin's images do not have (see [Wi-Fi](#wi-fi)).
- `scripts/install.sh --wifi-service`: gives the Wi-Fi interface the network service that PureDarwin's `configd` does not add to an existing configuration (see [Wi-Fi](#wi-fi)).

## Build

This builds PureDarwin's kernel and its drivers, amdgpu included, as the two files that `scripts/install.sh` installs.

On `x86_64-linux` with Nix flakes enabled:

```bash
nix build .#kc
```

`result/` then holds `kernel` and `aux.kc`. The flake pins PureDarwin at commit `d475298d`, and `kc` is PureDarwin's own GPU kernel collection (`kc.gpu`), with nothing added. Other outputs: `firmware` is the BCM43602's firmware from `linux-firmware` with its licence (see [Wi-Fi](#wi-fi)), `neuswc` PureDarwin's compositor with the screensaver patch (see [Display](#display)), and `system` a whole PureDarwin system with that compositor (see [On a Nix store system](#on-a-nix-store-system)).

## Install

`scripts/install.sh` copies a build onto an existing PureDarwin installation, either on a disk image or on the partitions of a real disk. It saves the files it replaces in `~/pd-backup/<date-time>/` first.

```bash
scripts/install.sh result /dev/nvme0n1p3 /dev/nvme0n1p4
```

The arguments after the build are the EFI system partition PureDarwin boots from and its root partition; those device names are an example. The script mounts and writes to them with `sudo`, so check them with `lsblk` first. With a single argument after the build, it takes a disk image instead. It works on an installation whose system files are in the root partition itself, as in PureDarwin's image of `9db4ab68`.

PureDarwin's images now keep their system files in a Nix store by default. There the kernel, `aux.kc` and `/bin/neuswc` belong to one system, which PureDarwin's `pd-update` replaces as a whole, so `scripts/install.sh` stops with a message before it changes anything, whatever its options. Such an installation gets a newer kernel collection with `pd-update switch`, run in PureDarwin, and this repository's compositor with the flake's `system` output (see [On a Nix store system](#on-a-nix-store-system)). `/etc/neuswc.env` is an ordinary file there too: edit it in PureDarwin (see [Display](#display)), and `pd-update` keeps your version. `scripts/install-firmware.sh` works on both kinds of installation (see [Wi-Fi](#wi-fi)).

Three options go before the other arguments. `--neuswc` with a build of the flake's `neuswc` output also puts that compositor in `/bin/neuswc`, saving the old one with the other files. `--neuswc-env` writes `/etc/neuswc.env` where the root partition has none, with the two lines from [Display](#display) that make the desktop wait for amdgpu's framebuffer and draw at 1680×1050. It is meant for the MacBook Pro, not for a disk image run in QEMU, where no amdgpu framebuffer appears. When it writes the file, the backup folder gets an empty `neuswc.env.created`, a reminder to delete `/etc/neuswc.env` to undo the install. Without the option the script only says that the file is missing. Where the file exists, the script leaves it as it is and says which of those two settings it does not set. `--wifi-service` gives the Wi-Fi interface a network service in PureDarwin's network configuration, so that Wi-Fi comes up by itself at each boot (see [Wi-Fi](#wi-fi)). It needs `python3` on the machine that runs the script.

```bash
nix build .#neuswc -o result-neuswc
scripts/install.sh --neuswc result-neuswc --neuswc-env result /dev/nvme0n1p3 /dev/nvme0n1p4
```

`scripts/vm.sh <disk-image>` boots an image in QEMU with PureDarwin's own `kvm` app. The keyboard, trackpad and Thunderbolt parts do nothing in a VM.

### On a Nix store system

The flake's `system` output is the system of PureDarwin's `image-wayland` at the pinned commit, with the screensaver patch in its `neuswc`. That `neuswc` is the variant that runs X11 programs, which the separate `neuswc` output is not. The system contains everything `pd-update` replaces, the kernel and its drivers included, so switching to it also moves those to the pinned commit, which may be older than what the Mac runs. This has not been tried on the MacBook Pro, whose installation still has the older layout, without `/nix/store` and `pd-update`, so none of this section works there as it is.

`pd-update` refuses a system that is not signed by a key the Mac trusts, and with `--from` it accepts the key of PureDarwin's stream and those in `/etc/nix/nix.conf`. So make a key of your own, once, on the machine that builds:

```bash
(umask 077; nix key generate-secret --key-name puredarwin-drivers-1 > ~/puredarwin-drivers.key)
nix key convert-secret-to-public < ~/puredarwin-drivers.key
```

Add the public key that the second command prints to the Mac's configuration, in PureDarwin. Root there then accepts any package signed with this key, so keep the secret one to yourself. `pd-update` keeps an edited `nix.conf`.

```bash
sudo sh -c 'echo "extra-trusted-public-keys = <public-key>" >> /etc/nix/nix.conf'
```

Build the system, copy it with all it needs into a signed store in the folder `~/puredarwin-store`, print its store path and serve the folder on the local network:

```bash
nix build .#system -o result-system
nix copy --to "file://$HOME/puredarwin-store?secret-key=$HOME/puredarwin-drivers.key" ./result-system
readlink -f result-system
python3 -m http.server --directory ~/puredarwin-store 8000
```

PureDarwin's binary cache, `https://hydra.lab004.dev`, has most of the parts for the pinned commit, but not its kernel collection, so that is built here. The cache's public key is in PureDarwin's [`pd-update.conf`](https://github.com/PureDarwin/PureDarwin/blob/d475298d49e98a2bcded2588d2fbe5bfbfacdb0a/nix/pkgs/base/pd-update/pd-update.conf). Then, in PureDarwin, with the store path printed above:

```bash
sudo pd-update check --from http://<build-machine>:8000 <store-path>
sudo pd-update switch --from http://<build-machine>:8000 <store-path>
```

`check` only says whether the system is there with good signatures, and how large it is. `switch` downloads the system, about 1 GB that unpacks to 3.4 GB, puts the new kernel on the EFI partition and makes the system the current one. Restart to get its kernel and its `neuswc`: the running desktop is left alone. Where the firmware has boot variables, PureDarwin tries a new system once and starts the previous one again if its kernel panics.

Before that restart, see to the boot arguments, and after it to the boot order. The following is for a firmware with boot variables and comes from PureDarwin's [`install-boot.sh`](https://github.com/PureDarwin/PureDarwin/blob/d475298d49e98a2bcded2588d2fbe5bfbfacdb0a/nix/image/install-boot.sh); like the switch itself, it has not been tried on the MacBook Pro. The boot files go to the first EFI system partition of PureDarwin's disk, which may not be the one PureDarwin was started from: the new system's into `EFI/PureDarwin` and those of the system that was booted into `EFI/PureDarwin/previous`. `EFI/BOOT` keeps the system the disk was installed with.

**A Mac's built-in disk.** On the 2016 MacBook Pro's built-in disk, the first EFI system partition is Apple's own. It holds the firmware of the T1 chip, in `EFI/APPLE/EMBEDDEDOS`, and OpenCore where OpenCore Legacy Patcher is installed. When PureDarwin's root is on that disk, each switch or rollback writes up to two sets of boot files of about 40 MB each to Apple's partition, whichever partition PureDarwin was started from. Unless Apple's partition is mounted somewhere other than `/Volumes/PDBootESP`, `fsck_msdos -y` runs on it first and repairs what it takes for an error. This has not been tried either. Use `system` on an external disk instead, where the first EFI system partition is the disk's own, or copy Apple's whole partition to another disk from Linux before the switch. PureDarwin's [`pdupgrade`](https://github.com/PureDarwin/PureDarwin/blob/d475298d49e98a2bcded2588d2fbe5bfbfacdb0a/src/Userspace/CLI/Disk/pdupgrade/pdupgrade.sh), which gives an installation with the older layout a Nix store, looks for PureDarwin on that same partition and stops if it is not there.

**Boot arguments.** Each switch or rollback writes a new `boot-args.txt` in both folders, from the defaults of each system and what was added or changed on the Mac. A default that was removed comes back. The workaround for the Radeon Pro 450 in [#25](https://github.com/nyg/puredarwin-drivers/issues/25) removes `-v` and sets `gopconsole=0`; afterwards `gopconsole=0` is still there and `-v` is back. The Radeon has not been tried with that pair, and with `-v` and `gopconsole=1` it did not start in five boots of five. So remove `-v` again before you restart, in PureDarwin. The first command prints one line with the disk, the partition's number, its device and the folder it is mounted on, or `-` when it is not mounted, for example `disk0 1 /dev/disk0s1 -`. The third field is the `<device>` for `mount`. If the fourth is a folder, the partition is mounted there already: edit the two files under that folder and leave out the `mkdir`, `mount` and `unmount` commands. Leave the other arguments as they are, `pd_system` and `pd_trial` above all.

```bash
sudo /usr/libexec/pdupdatehelper esp
sudo mkdir -p /Volumes/ESP
sudo /usr/libexec/pdupdatehelper mount <device> /Volumes/ESP
sudo nano /Volumes/ESP/EFI/PureDarwin/boot-args.txt /Volumes/ESP/EFI/PureDarwin/previous/boot-args.txt
sudo /usr/libexec/pdupdatehelper unmount /Volumes/ESP
```

**Boot order.** Each switch or rollback also puts two entries, "PureDarwin" and "PureDarwin previous", first in the firmware's boot order, adding them where they are missing, and makes the next restart start the new system. From then on the firmware starts PureDarwin ahead of a boot manager that chooses between Linux, macOS and PureDarwin. Keep a copy of the output of `efibootmgr -v` from Linux before the switch, as in [#33](https://github.com/nyg/puredarwin-drivers/issues/33). Once the new system has started, put the boot manager first again, in PureDarwin:

```bash
sudo pdbless list
sudo pdbless order <entry>,<entry>,<entry>
```

`list` shows the entries in their present order, as `Boot0001` and so on. `order` takes their numbers, such as `0001`, and replaces the whole order, so name every entry to keep. In Linux, `sudo efibootmgr -o` does the same. Then start PureDarwin from the boot manager: each time the firmware itself starts the "PureDarwin" entry, PureDarwin puts that entry first again. The boot manager has to start `EFI/PureDarwin/BOOTX64.EFI`, because `EFI/BOOT/BOOTX64.EFI` still starts the system the disk was installed with.

To go back to the system the Mac had before, run `sudo pd-update rollback` and restart. `pd-update list` shows the systems on the disk, and `sudo pd-update rollback <number>` goes to one of them. `sudo pd-update gc` removes all but the newest three and those still in use.

The system still follows PureDarwin's `unstable` stream, as its `wayland` image does. Nothing updates by itself, but a later `sudo pd-update switch` with no path moves to the stream's latest system, which has PureDarwin's own `neuswc` and no screensaver. It stops with a message if that system is already on the Mac as an older one; `sudo pd-update switch <store-path>` with its path, or the rollback, then goes back to it. To have the screensaver on a newer PureDarwin, move the commit in `flake.nix`, build `system` again and switch to the result.

## Wi-Fi

The card needs Broadcom's firmware and a board-specific NVRAM file in `/Library/Firmware/brcm/` on PureDarwin's root partition; neither is in this repository. PureDarwin's images with Wi-Fi firmware have the first since [PureDarwin#362](https://github.com/PureDarwin/PureDarwin/pull/362), but not the second. Without the NVRAM file the card still joins networks, but only on 2.4 GHz, with a weaker signal and the firmware's default MAC address. `scripts/install-firmware.sh` copies the firmware from the flake's `firmware` output and the NVRAM file from a Linux installation on the same Mac (by default `/usr/lib/firmware/brcm/brcmfmac43602-pcie.txt`, or the path given as a third argument):

```bash
nix build .#firmware -o result-firmware
scripts/install-firmware.sh result-firmware /dev/nvme0n1p4
```

On an installation that keeps its system in a Nix store, `/Library/Firmware/brcm` is a link into the store. The script puts a folder in its place, with the firmware, the NVRAM file and a link to each other file the image has there. `pd-update` says that this folder "is not the system's" and leaves it as it is, so the NVRAM file survives updates, and the firmware stays at the version the script copied. To go back to the image's folder, run in PureDarwin:

```bash
sudo rm -r /Library/Firmware/brcm
sudo ln -s /run/current-system/sw/Library/Firmware/brcm /Library/Firmware/brcm
```

The NVRAM file used on the MacBook was published for the MacBookPro13,3 by a third party (the `04-wifi-5ghz` folder of `saqibmahmood/macbookpro13-3-arch-linux-fixes`, based on community attachment 285753 to kernel bug 193121), with the Mac's Wi-Fi MAC address put in. Then, in PureDarwin:

```bash
wifiutil on
wifiutil scan
wifiutil join <network> <passphrase>
ipconfig set en1 DHCP
```

`wifiutil join` saves the network, and later `wifiutil join <network>` alone uses the saved passphrase. The Wi-Fi menu in the desktop's menu bar can turn Wi-Fi on and join a network too.

PureDarwin's `configd` gives a network service only to the interfaces it finds when it first writes its network configuration, `/Library/Preferences/SystemConfiguration/preferences.plist`. An installation that already had one before the Wi-Fi driver came leaves the Wi-Fi interface (`en1` here) without a service, so it gets no address by itself, and `ipconfig set en1 DHCP` starts DHCP on it only until the next boot. `scripts/install.sh --wifi-service` adds the service that `configd` would have made: DHCP and automatic IPv6, last in the service order, so a wired interface stays the primary one when both are up. It takes the interface's name from `NetworkInterfaces.plist`, where PureDarwin records it at the first boot with the driver, so boot once with the driver before using the option. It leaves an interface that has a service already as it is, and saves the previous `preferences.plist` with the other backups; put that file back to undo it.

With the service, Wi-Fi comes up at each boot with no command:

- `configd` brings the interface up as soon as the driver has published it, however late in the boot, and that turns the radio on.
- PureDarwin's own `org.puredarwin.wifi-autojoin` job, which runs `wifiutil autojoin` every 30 seconds, joins the strongest saved network in range, and keeps scanning every 30 seconds while none is.
- `configd` runs DHCP each time the link comes up.

`wifiutil off` turns the radio off until the next boot, and `wifiutil leave` stops the autojoin job from rejoining until the next join or boot.

## Keyboard backlight

The backlight starts at 50 % at each boot. Change it in percent, from 0 (off) to 100:

```bash
sysctl -w machdep.keyboard_backlight=30
```

## Display

PureDarwin's AMD driver, amdgpu, runs the Radeon Pro 450. During the boot it takes over from the firmware's framebuffer, and PureDarwin's `PDDRMFramebuffer` offers the panel's modes, twelve of them from 2880×1800 down; the GPU scales a smaller mode to the panel, and the compositor flips its buffers at vblank. The compositor, `neuswc`, composites on the GPU unless PureDarwin's `/etc/neuswc.env` sets `ARGON_GFX=cpu`, with Mesa's radeonsi drawing straight into those buffers: a dragged window keeps up with the display's 60 Hz, against about 10 frames per second with `ARGON_GFX=cpu`. The display mode can also change while the desktop runs, from Settings or from any client of the wlr-output-management protocol, and the compositor stays on the GPU.

To draw at 1680×1050, half the panel each way, add `SWC_DISPLAY_MODE=1680x1050` to the `NEUSWC_ENV` line of `/etc/neuswc.env` and keep what is already there, `SWC_WAIT_HW_FB` above all: it makes the compositor wait that many seconds for amdgpu's framebuffer, which appears late in the boot, instead of taking the firmware's. Where the image has no `/etc/neuswc.env`, as the wayland image, `scripts/install.sh --neuswc-env` creates it with these two lines, or create it yourself. Then restart.

```bash
NEUSWC_ENV="SWC_WAIT_HW_FB=60 SWC_DISPLAY_MODE=1680x1050"
NEUSWC_LOG=/var/log/neuswc.log
```

The flake's `neuswc` output is PureDarwin's compositor with a screensaver. To use it, build it into `result-neuswc`, so that `result` keeps the kernel collection, and install it with `scripts/install.sh --neuswc result-neuswc` (see [Install](#install)), or copy `result-neuswc/bin/neuswc` over PureDarwin's `/bin/neuswc` yourself, keeping the old one, then restart the desktop or reboot. On an installation that keeps its system in a Nix store neither works: switch to the flake's `system` output instead, which has the same screensaver (see [On a Nix store system](#on-a-nix-store-system)). The compositor starts the screensaver after `SWC_SCREENSAVER` seconds without a key, click, pointer motion or scroll, 300 when the variable is not set: every screen turns black and the time drifts slowly across it in large grey digits. It redraws 10 times a second, and only where the clock moves: on the MacBook that is about 3 % of one CPU core. After `SWC_SCREENSAVER_BLANK` seconds without input, 1800 when not set, the clock goes too and the compositor draws nothing more. The first input ends the screensaver and goes no further, so the key or click that wakes the screen reaches no application. `SWC_SCREENSAVER=0` turns it off, `SWC_SCREENSAVER_BLANK=0` keeps the clock until input, and a blank delay no longer than the first one gives a black screen with no clock. Both go in the `NEUSWC_ENV` line, for example `NEUSWC_ENV="SWC_WAIT_HW_FB=60 SWC_DISPLAY_MODE=1680x1050 SWC_SCREENSAVER=600"`. The screensaver leaves the backlight on. Applications waiting to draw their next frame wait until the screensaver ends, as a hidden window does. The screensaver hides the cursor neuswc draws itself, as on the MacBook Pro; where the display driver shows a hardware cursor, which PureDarwin's amdgpu does not, the cursor stays above it.

To turn amdgpu off, add `pdamdgpu=0` to `EFI/BOOT/boot-args.txt` on PureDarwin's EFI partition. Once `pd-update` has switched the system on a firmware with boot variables, the file is `EFI/PureDarwin/boot-args.txt`. Later switches keep an argument that was added or changed there, such as this one, but bring back a default that was removed (see [On a Nix store system](#on-a-nix-store-system)). The desktop then stays on the firmware's framebuffer. Its full mode, 3360×2100, is scaled down to the panel, so everything is tiny; the same `SWC_DISPLAY_MODE=1680x1050` picks its second mode, half the size each way.
