# How BroadcomFullMAC was written

BroadcomFullMAC drives the Broadcom BCM43602 802.11ac card (PCI `14e4:43ba`) of the MacBookPro13,3 over PCIe with Broadcom's "msgbuf" protocol, and puts it on PureDarwin's IO80211Family so that `wifiutil` and Settings can scan and join networks. It was written for this repository and is MIT licensed.

Sources read, for facts only; the code is written from those facts and is not a copy or a line-by-line translation:

- OpenBSD `sys/dev/ic/bwfm.c` (1.118), `bwfmreg.h` (1.28) and `bwfmvar.h` (1.32), and `sys/dev/pci/if_bwfm_pci.c` (1.79) and `if_bwfm_pci.h` (1.9), all ISC, Copyright (c) 2010-2016 Broadcom Corporation and Copyright (c) 2016, 2017 Patrick Wildt: register and window offsets, the core table (EROM) layout, the core reset sequences, RAM sizing, the firmware and NVRAM download layout and the NVRAM text format, the shared area and ring information layout, ring sizes, message types and layouts, the firmware command numbers and variables, the event and scan result formats, chanspec encoding, the join and key structures, and the order of the bring-up, join and stop steps.
- PureDarwin's `IO80211Family` (`IO80211Controller`, `pd80211_glue.c`, the `compat` layer; MPL-2.0 OR BSD-2-Clause) and the OpenBSD net80211 it carries (ISC and BSD): the API the driver plugs into, used as it is.
- xnu's `bsd/kern/kpi_mbuf.c` and `uipc_mbuf.c` (APSL-2.0): how `mbuf_allocpacket` splits a packet into mbufs, which decides how received frames are copied into one buffer.
- PureDarwin's `PDQwx` glue (`PDQwx.cpp`, MIT): how a driver on IO80211Family maps its PCI device, takes interrupts on its own work loop under the 802.11 lock and reads firmware from the root file system once it is mounted.

Not opened: Linux's `brcmfmac` (its files are ISC, but none were needed) and Apple's Wi-Fi kexts (`AirPortBrcmNIC` and the like).

## Firmware

The card runs Broadcom's firmware, which is not in this repository:

- `brcmfmac43602-pcie.bin` (7.35.177.61) comes from `linux-firmware` under Broadcom's redistribution licence; the flake's `firmware` output extracts it with its licence file.
- The NVRAM file `brcmfmac43602-pcie.txt` holds the board's calibration. The one used on the MacBook was published for the MacBookPro13,3 by a third party (the `04-wifi-5ghz` folder of `saqibmahmood/macbookpro13-3-arch-linux-fixes`, based on community attachment 285753 to kernel bug 193121), with the Mac's Wi-Fi MAC address put in. It is not redistributed here; `scripts/install-firmware.sh` copies it from a Linux install of the same machine.
