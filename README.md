# puredarwin-drivers

Out-of-tree drivers and patches for [PureDarwin](https://github.com/PureDarwin/PureDarwin), written for a MacBook Pro (15-inch, 2016), model `MacBookPro13,3`. PureDarwin now has all of the drivers, and this repository keeps a compositor patch, install scripts and the drivers' provenance notes. Everything is MIT licensed when possible; the patches keep the licence of the PureDarwin files they change.

The code is AI-assisted (written with Claude), in a controlled way: the drivers were written only from BSD and MIT licensed code, PureDarwin's own source, the MacBook's ACPI tables and what the hardware shows, never from GPL code or Apple's drivers. Each driver's provenance note lists what was read, and the work was tested step by step on the MacBook.

## What works

On that MacBook Pro, under PureDarwin:

- The built-in keyboard, with the caps lock LED and the keyboard backlight. The Fn key does nothing.
- The built-in trackpad: pointer, click, two-finger scroll, tap to click, and right click with a two-finger tap or click.
- Wired Ethernet through an ASIX AX88179A adapter (for example the one built into a USB-C hub) on the Thunderbolt 3 ports, using PureDarwin's USB CDC-NCM driver.
- Wi-Fi on the Broadcom BCM43602, with PureDarwin's `PDBwfm` driver: scan, join WPA2-PSK networks with `wifiutil`, and an Ethernet-style link with DHCP, which can come up by itself at each boot on a saved network (see [Wi-Fi](#wi-fi)).
- The Radeon Pro 450, driven by PureDarwin's amdgpu, and a readable desktop on the Retina display in a mode such as 1680×1050 that the GPU scales to the panel (see [Display](#display)). The compositor draws on the GPU, so a dragged window keeps up with the display's 60 Hz instead of moving at about 10 frames per second, and this repository's `neuswc` build adds a screensaver.
- The screen's brightness, through the kernel's ACPI panel driver. The desktop image it was tested with has no control for it yet.
- The battery level, and the internal SSD.

## What does not work

Checked on 2027-01-01 on that MacBook Pro, with PureDarwin's kernel at `d475298d` and its desktop image of `9db4ab68`.

| Part | What happens | Why, as far as known |
| --- | --- | --- |
| Touch Bar, with Esc and the function keys | Stays dark | PureDarwin has no driver for it (see [TODO.md](TODO.md)) |
| Speakers and headphone jack | Silent, although the sound plays without an error | `RavynHDAudio` drives the Cirrus CS8409 as a plain HD Audio codec. PureDarwin has no code for that chip or for the codec and amplifiers behind it |
| Microphone | No sound input exists | `RavynHDAudio` finds an input on the chip, but nothing calls its `setupInputStream`, so it publishes only an output |
| Sound over HDMI and DisplayPort | No sound output exists | `RavynHDAudio` skips digital outputs, and the Radeon has no other |
| Camera | No camera exists | It is on USB, as a standard video device, but `PDUSBVideo`, PureDarwin's driver for those, is missing from `nix/lib/kc-kexts.nix`, the list of drivers in the kernel collection. Whether it can drive this camera is not tested |
| Bluetooth | `pdbluetoothd` waits for a controller | PureDarwin's only Bluetooth driver is for USB, and this Mac's controller is not on USB |
| Radeon Pro 450, when text is shown during the boot | amdgpu fails to start, and the desktop draws in software or the kernel panics | See [below](#the-radeon-and-the-boot-text) |
| Hardware cursor | `neuswc` draws the pointer itself | Not investigated |
| Ethernet on a USB-C hub, after unplugging the hub | Does not come back until a restart | `PDUSBNCM` stays stuck while it is removed. Seen with an older version, not tried again |
| Fn key | Does nothing | `PDAppleSPITopcase` does not handle it |

Smaller problems:

- PureDarwin mounts the volumes of a macOS on the same disk at each boot, with write access. See [below](#macos-volumes) to prevent it.
- `diskutil unmount` fails on those volumes with `hdiutil: detach failed - no such image`. `umount` works.
- `/var/log/argon.log` says `Bootstrap failed: 5: Input/output error` and that the session's LaunchAgents may not have loaded. They have: launchd had already loaded the only one, and `launchctl` reports the second attempt as an error.
- Once, after a restart from PureDarwin, the Mac's firmware settings were reset, which removed the boot entries of the other systems. The cause is unknown.

Not tested: sleep and closing the lid, turning the screen off (the GPU driver offers it), Touch ID, an external display, Thunderbolt devices, a card in the hub's card reader, and the Intel GPU.

### The Radeon and the boot text

With `-v`, `gopconsole=1` and `debug=0x218` in `EFI/BOOT/boot-args.txt`, as in PureDarwin's image, amdgpu failed to start in 5 boots out of 5 on 2027-01-01, although it had started with the same settings before, so it depends on timing. Without the first two, so with no text on the screen, it started in 2 out of 2. With the text but `debug=0x210`, which prints much less of it, it started in the only boot tried. To turn the text off, remove `-v` and set `gopconsole=0`. The kernel log still goes to `/var/log/dmesg-boot.0.txt`.

The likely cause is that the text overwrites the GPU's page table. amdgpu reserves the memory of the firmware's framebuffer as if it began at the start of the video memory, but on this Mac it begins 3 MB later. amdgpu then puts its page table right after the part it reserved, which is still under rows 1872 to 1911 of the 2100 on the screen, and PureDarwin keeps drawing text there until amdgpu has started. The overwriting itself has not been observed.

After such a failure the kernel can also panic in `smu7_powergate_vce`: amdgpu leaves the idle timer of its video encoder running, which then uses memory that the failed start has freed.

### macOS volumes

PureDarwin's `diskarbitrationd` reads `/etc/fstab`, so a line there for each volume keeps it unmounted:

```
UUID=<volume UUID> none apfs ro,noauto
```

`ioreg -l -w0 -r -c AppleAPFSVolume` shows the `FullName` and `UUID` of each volume.

## What is in the repository

### Drivers

The keyboard and trackpad are Apple's SPI "topcase", behind the SPI controller of Intel's LPSS. Four drivers handle them:

- ~~`kexts/ACPISPI`: finds SPI devices in ACPI (their SPI connection and interrupt resources) and publishes them for drivers to match. It is compiled into PureDarwin's `PDACPIPlatform`, hooked in by `patches/PDACPIPlatform-publish-spi-devices.patch`.~~ In PureDarwin 2026.12 as `PDACPISPI.cpp` in `PDACPIPlatform`: [PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683). Provenance: [`provenance/PDACPISPI.md`](provenance/PDACPISPI.md).
- ~~`kexts/SPIFamily`: a small library kext with the SPI controller class the other two use.~~ In PureDarwin 2026.12 as `PDSPIFamily`: [PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683). Provenance: [`provenance/PDSPIFamily.md`](provenance/PDSPIFamily.md).
- ~~`kexts/IntelLPSSSPI`: the SPI controller driver for Sunrise Point (100-series PCH), PCI IDs `8086:a129`, `8086:a12a`, `8086:9d29` and `8086:9d2a`.~~ In PureDarwin 2026.12 as `PDIntelLPSSSPI`: [PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683). Provenance: [`provenance/PDIntelLPSSSPI.md`](provenance/PDIntelLPSSSPI.md).
- ~~`kexts/AppleSPITopcase`: talks to the topcase (ACPI `APP000D`), publishes the keyboard and trackpad as HID devices, switches the trackpad to multitouch and turns its frames into pointer, scroll and button reports.~~ In PureDarwin 2026.12 as `PDAppleSPITopcase`: [PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683). Provenance: [`provenance/PDAppleSPITopcase.md`](provenance/PDAppleSPITopcase.md).

The Wi-Fi card is a Broadcom BCM43602 (PCI `14e4:43ba`) that runs its own firmware ("FullMAC"):

- ~~`kexts/BroadcomFullMAC`: loads the firmware and its NVRAM file, talks to the card over PCIe with Broadcom's "msgbuf" rings, and plugs into PureDarwin's `IO80211Family`, so `wifiutil` scans and joins networks through net80211 and frames reach the network stack as Ethernet.~~ Replaced by PureDarwin's `PDBwfm`, OpenBSD's `bwfm(4)` on `IO80211Family`: [PureDarwin#362](https://github.com/PureDarwin/PureDarwin/pull/362).

`provenance/` says, for each of the four keyboard and trackpad drivers, which sources were read and how it was written without GPL code.

### Patches

The patches change PureDarwin's own drivers and its compositor:

- ~~`RavynXHCIPort-bar0-in-bridge-window.patch` and `RavynXHCIPort-leave-generic-devices-unconfigured.patch`: the Thunderbolt 3 USB controllers (xHCI) work, and USB devices other than hubs and disks are left for their own driver to configure.~~ In PureDarwin 2026.12: [PureDarwin@f81019f1](https://github.com/PureDarwin/PureDarwin/commit/f81019f18959e813d3025f9be0c281d043a6671e).
- ~~`PDUSBNCM-ntb-layout-and-output-queue.patch` and `PDUSBNCM-match-ax88179a.patch`: the CDC-NCM Ethernet driver lays out its transfer blocks as the device asks, queues packets instead of failing `send()` when its buffers are busy, and matches the AX88179A.~~ In PureDarwin 2026.12: [PureDarwin@abd25438](https://github.com/PureDarwin/PureDarwin/commit/abd2543809272e07ed86a29d2c38e5467e9b49f8).
- ~~`PDDRMDevice-polaris-has-no-psp.patch`: PureDarwin's AMD GPU glue no longer rejects Polaris GPUs, which have no PSP, before amdgpu runs.~~ Merged upstream in [PureDarwin#249](https://github.com/PureDarwin/PureDarwin/pull/249).
- ~~`fbsdkpi-acpi-tables-in-shared-library.patch`: drivers that share PureDarwin's FreeBSD/Linux compatibility layer can read ACPI tables, so amdgpu finds the Radeon Pro 450's VBIOS in the firmware's VFCT table instead of stopping with "Unable to locate a BIOS ROM". amdgpu then loads its firmware and starts the display code.~~ Merged upstream in [PureDarwin#249](https://github.com/PureDarwin/PureDarwin/pull/249).
- ~~`PDDRMamdgpu-optimize-dce-calcs.patch`: PureDarwin builds without optimisation, and then amdgpu's bandwidth check for DCE 11 GPUs (`calculate_bandwidth` in `dce_calcs.c`) takes 17 KB of stack, so the Mac panicked with a kernel stack overflow when PureDarwin's framebuffer first asked amdgpu for the panel's modes. The patch compiles that file with `-O2`, which brought the frame under 400 bytes, and with `-mno-implicit-float`, so the optimiser does not move data through SSE registers, which kernel code must leave alone outside `kernel_fpu_begin`.~~ Merged upstream in [PureDarwin#249](https://github.com/PureDarwin/PureDarwin/pull/249).
- ~~`IO80211Controller-drops-are-not-errors.patch`: when a Wi-Fi driver's send queue is full, the frame is dropped silently instead of failing `send()` with "Operation not permitted", which closed TCP connections under load.~~ Merged upstream in [PureDarwin#250](https://github.com/PureDarwin/PureDarwin/pull/250).
- ~~`neuswc-cursor-damage-only.patch`: PureDarwin's compositor, `neuswc`, redrew the whole screen whenever the pointer moved. It now redraws only where the cursor was and where it is, which its present step already handles; a dragged window then redraws only its old and new place, and the drag keeps up with the display's 60 Hz.~~ Merged upstream in [PureDarwin#268](https://github.com/PureDarwin/PureDarwin/pull/268).
- ~~`neuwld-free-orphaned-render-targets.patch` and `neuswc-flip-pair-on-mode-switch.patch`: after the display mode changed twice while the desktop ran, `neuswc` gave up compositing on the GPU and stayed on the CPU until it restarted. Its GL renderer, neuwld, which is linked into `neuswc`, has four slots for the buffers it draws into and never freed one; each mode takes two, so the buffers of a third mode found no slot and the next frame failed. The renderer now frees a slot, with its texture and buffer, once the compositor has dropped that buffer. And the compositor now imports the new mode's pair of scanout buffers as soon as the mode changes, where it used to wait for the first frame to fail.~~ Merged upstream in [PureDarwin#268](https://github.com/PureDarwin/PureDarwin/pull/268).
- `neuswc-screensaver.patch`: a screensaver in `neuswc`. After five minutes without input it turns every screen black, with the time in large grey digits drifting slowly across it, and after thirty minutes it stops drawing at all. The first key, click, motion or scroll ends it and reaches no application. This patch is not in the kernel collection: the flake's `neuswc` output builds the compositor with it (see [Display](#display)).

## Build

On `x86_64-linux` with Nix flakes enabled:

```bash
nix build .#kc
```

`result/` then holds `kernel` and `aux.kc`. The flake pins PureDarwin at commit `d475298d`, and `kc` is PureDarwin's own GPU kernel collection (`kc.gpu`), with nothing added. Other outputs: `firmware` is the BCM43602's firmware from `linux-firmware` with its licence (see [Wi-Fi](#wi-fi)) and `neuswc` PureDarwin's compositor with the screensaver patch (see [Display](#display)).

## Install

`scripts/install.sh` copies a build onto an existing PureDarwin installation, either on a disk image or on the partitions of a real disk. It saves the files it replaces in `~/pd-backup/<date-time>/` first.

```bash
scripts/install.sh result /dev/nvme0n1p3 /dev/nvme0n1p4
```

The arguments after the build are the EFI system partition PureDarwin boots from and its root partition; those device names are an example. The script mounts and writes to them with `sudo`, so check them with `lsblk` first. With a single argument after the build, it takes a disk image instead. It works on an installation whose system files are in the root partition itself, as in PureDarwin's image of `9db4ab68`.

PureDarwin's images now keep their system files in a Nix store by default. There the kernel, `aux.kc` and `/bin/neuswc` belong to one system, which PureDarwin's `pd-update` replaces as a whole, so `scripts/install.sh` stops with a message before it changes anything, whatever its options. Such an installation gets a newer kernel collection with `pd-update switch`, run in PureDarwin; it cannot take this repository's `neuswc` build yet. `/etc/neuswc.env` is an ordinary file there too: edit it in PureDarwin (see [Display](#display)), and `pd-update` keeps your version. `scripts/install-firmware.sh` works on both kinds of installation (see [Wi-Fi](#wi-fi)).

Four options go before the other arguments. `--neuswc` with a build of the flake's `neuswc` output also puts that compositor in `/bin/neuswc`, saving the old one with the other files. `--neuswc-env` writes `/etc/neuswc.env` where the root partition has none, with the two lines from [Display](#display) that make the desktop wait for amdgpu's framebuffer and draw at 1680×1050. It is meant for the MacBook Pro, not for a disk image run in QEMU, where no amdgpu framebuffer appears. When it writes the file, the backup folder gets an empty `neuswc.env.created`, a reminder to delete `/etc/neuswc.env` to undo the install. Without the option the script only says that the file is missing. Where the file exists, the script leaves it as it is and says which of those two settings it does not set. `--wifi-service` gives the Wi-Fi interface a network service in PureDarwin's network configuration, so that Wi-Fi comes up by itself at each boot (see [Wi-Fi](#wi-fi)). It needs `python3` on the machine that runs the script. `--dns` makes name lookups use the DNS servers that DHCP hands out (see [DNS](#dns)).

```bash
nix build .#neuswc -o result-neuswc
scripts/install.sh --neuswc result-neuswc --neuswc-env result /dev/nvme0n1p3 /dev/nvme0n1p4
```

`scripts/vm.sh <disk-image>` boots an image in QEMU with PureDarwin's own `kvm` app. The keyboard, trackpad and Thunderbolt parts do nothing in a VM.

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

`wifiutil join` saves the network, and later `wifiutil join <network>` alone uses the saved passphrase.

PureDarwin's `configd` gives a network service only to the interfaces it finds when it first writes its network configuration, `/Library/Preferences/SystemConfiguration/preferences.plist`. An installation that already had one before the Wi-Fi driver came leaves the Wi-Fi interface (`en1` here) without a service, so it gets no address by itself, and `ipconfig set en1 DHCP` starts DHCP on it only until the next boot. `scripts/install.sh --wifi-service` adds the service that `configd` would have made: DHCP and automatic IPv6, last in the service order, so a wired interface stays the primary one when both are up. It takes the interface's name from `NetworkInterfaces.plist`, where PureDarwin records it at the first boot with the driver, so boot once with the driver before using the option. It leaves an interface that has a service already as it is, and saves the previous `preferences.plist` with the other backups; put that file back to undo it.

With the service, Wi-Fi comes up at each boot with no command:

- `configd` brings the interface up as soon as the driver has published it, however late in the boot, and that turns the radio on.
- PureDarwin's own `org.puredarwin.wifi-autojoin` job, which runs `wifiutil autojoin` every 30 seconds, joins the strongest saved network in range, and keeps scanning every 30 seconds while none is.
- `configd` runs DHCP each time the link comes up.

`wifiutil off` turns the radio off until the next boot, and `wifiutil leave` stops the autojoin job from rejoining until the next join or boot.

## DNS

PureDarwin's image writes `/etc/resolv.conf` once, with QEMU's `nameserver 10.0.2.3`, and `mdnsd`, which answers every name lookup, reads its DNS servers only from that file, when it starts and on SIGHUP. On any other network no lookup gets an answer, so no web page loads by name. `configd` writes the servers that DHCP hands out to `/var/run/resolv.conf`, which nothing reads. `scripts/install.sh --dns` makes `/etc/resolv.conf` a link to `/var/run/resolv.conf`, as on macOS, and adds a launchd job, `io.github.nyg.mdnsd-dns-reload`, that sends `mdnsd` a SIGHUP whenever `/var/run/resolv.conf` differs from the copy it kept at its last SIGHUP, or `mdnsd` has started since then. It compares contents rather than times because PureDarwin keeps file times in whole seconds. The job checks every 10 seconds, because PureDarwin's launchd does not start jobs on `WatchPaths`. `mdnsd` reads only IPv4 servers from the file, and on SIGHUP adds the servers it reads without dropping those it had, so a server that DHCP no longer hands out stays until `mdnsd` restarts. The script saves the old `/etc/resolv.conf` with the other backups; to undo, put it back and delete `/System/Library/LaunchDaemons/io.github.nyg.mdnsd-dns-reload.plist`.

## Keyboard backlight

The backlight starts at 50 % at each boot. Change it in percent, from 0 (off) to 100:

```bash
sysctl -w machdep.keyboard_backlight=30
```

## Display

PureDarwin's AMD driver, amdgpu, runs the Radeon Pro 450. During the boot it takes over from the firmware's framebuffer, and PureDarwin's `PDDRMFramebuffer` offers the panel's modes, twelve of them from 2880×1800 down; the GPU scales a smaller mode to the panel, and the compositor flips its buffers at vblank. The compositor, `neuswc`, composites on the GPU unless PureDarwin's `/etc/neuswc.env` sets `ARGON_GFX=cpu`, with Mesa's radeonsi drawing straight into those buffers: a dragged window keeps up with the display's 60 Hz, against about 10 frames per second with `ARGON_GFX=cpu`. The display mode can also change while the desktop runs, from Settings or from any client of the wlr-output-management protocol, and the compositor stays on the GPU.

~~PureDarwin's `neuswc` redraws the whole screen each time the pointer moves, so every frame of a drag costs a full-screen composite, about 9 ms of GPU time on the Radeon Pro 450, and about one frame in thirty misses its vblank. The flake's `neuswc` output redraws only around the cursor and the moved window; a drag then runs at 60 frames per second.~~ In PureDarwin since [PureDarwin#268](https://github.com/PureDarwin/PureDarwin/pull/268).

~~The display mode can also change while the desktop runs, from Settings or from any client of the wlr-output-management protocol. PureDarwin's `neuswc` survives one change on the GPU, but after the second it writes `GL compositing failed (flip), back to the CPU` to its log and draws at about 10 frames per second until the desktop restarts. The flake's `neuswc` output stays on the GPU through any number of changes.~~ In PureDarwin since [PureDarwin#268](https://github.com/PureDarwin/PureDarwin/pull/268).

To draw at 1680×1050, half the panel each way, add `SWC_DISPLAY_MODE=1680x1050` to the `NEUSWC_ENV` line of `/etc/neuswc.env` and keep what is already there, `SWC_WAIT_HW_FB` above all: it makes the compositor wait that many seconds for amdgpu's framebuffer, which appears late in the boot, instead of taking the firmware's. Where the image has no `/etc/neuswc.env`, as the wayland image, `scripts/install.sh --neuswc-env` creates it with these two lines, or create it yourself. Then restart.

```bash
NEUSWC_ENV="SWC_WAIT_HW_FB=60 SWC_DISPLAY_MODE=1680x1050"
NEUSWC_LOG=/var/log/neuswc.log
```

The flake's `neuswc` output is PureDarwin's compositor with a screensaver. To use it, build it into `result-neuswc`, so that `result` keeps the kernel collection, and install it with `scripts/install.sh --neuswc result-neuswc` (see [Install](#install)), or copy `result-neuswc/bin/neuswc` over PureDarwin's `/bin/neuswc` yourself, keeping the old one, then restart the desktop or reboot. It starts the screensaver after `SWC_SCREENSAVER` seconds without a key, click, pointer motion or scroll, 300 when the variable is not set: every screen turns black and the time drifts slowly across it in large grey digits. It redraws 10 times a second, and only where the clock moves: on the MacBook that is about 3 % of one CPU core. After `SWC_SCREENSAVER_BLANK` seconds without input, 1800 when not set, the clock goes too and the compositor draws nothing more. The first input ends the screensaver and goes no further, so the key or click that wakes the screen reaches no application. `SWC_SCREENSAVER=0` turns it off, `SWC_SCREENSAVER_BLANK=0` keeps the clock until input, and a blank delay no longer than the first one gives a black screen with no clock. Both go in the `NEUSWC_ENV` line, for example `NEUSWC_ENV="SWC_WAIT_HW_FB=60 SWC_DISPLAY_MODE=1680x1050 SWC_SCREENSAVER=600"`. The screensaver leaves the backlight on. Applications waiting to draw their next frame wait until the screensaver ends, as a hidden window does. The screensaver hides the cursor neuswc draws itself, as on the MacBook Pro; where the display driver shows a hardware cursor, which PureDarwin's amdgpu does not, the cursor stays above it.

To turn amdgpu off, add `pdamdgpu=0` to `EFI/BOOT/boot-args.txt` on PureDarwin's EFI partition. The desktop then stays on the firmware's framebuffer, whose only mode is 3360×2100, which the GPU scales down to the panel, so everything is tiny.

~~`patches/IOGOPFramebuffer-write-combine-and-half-size-mode.patch` changes PureDarwin's firmware framebuffer driver in two ways. The compositor now gets the framebuffer mapped write-combined; it was mapped uncached, at about 13 MB/s. And the driver offers a second mode at half the size each way, 1680×1050: in it the compositor draws into two buffers in memory and flips them, and the driver doubles each changed row onto the screen. The same `neuswc.env` line picks that mode when amdgpu is off.~~ In PureDarwin 2026.12: [PureDarwin@eb1784b7](https://github.com/PureDarwin/PureDarwin/commit/eb1784b713acab29ba930f8f286c6034a714292d).

## Licence

MIT, except the patches: each changes a PureDarwin file and keeps that file's licence, named on the patch's first line. See `LICENSE`.
