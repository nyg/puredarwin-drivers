# How PDIntelLPSSSPI was written

PDIntelLPSSSPI drives the Intel LPSS SPI controllers of Sunrise Point (PXA2xx-style SSP registers behind PCI). It was written in this repository as `kexts/IntelLPSSSPI`, is MIT licensed, and is in PureDarwin since 2026.12 as PDIntelLPSSSPI ([PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683)).

Sources read, for facts only (register offsets and bits, PCI IDs, the order of setup steps); the code is written from those facts and is not a copy:

- FreeBSD `sys/dev/intel/spi.c` and `spi.h` (BSD-2-Clause, Copyright (c) 2016 Oleksandr Tymoshenko): SSCR0, SSCR1, SSSR and SSDR offsets and bits, the clock divider field, polled FIFO transfers.
- FreeBSD `sys/dev/intel/spi_pci.c` (BSD-2-Clause, Copyright (c) 2021 Val Packett): the Sunrise Point PCI IDs (`a129`, `a12a`, `9d29`, `9d2a`) and the LPSS private registers at BAR0 + 0x200 (clock, resets, chip select control, capabilities).
- FreeBSD `sys/dev/intel/lpss.h` (BSD-2-Clause, Copyright (c) 2026 Abdelkader Boudih) and OpenBSD `sys/dev/pci/lpssreg.h`, `ispi_pci.c` and `sys/dev/acpi/ispi_acpi.c` (ISC, Copyright (c) 2015-2019 joshua stein): the same LPSS registers, to cross-check.
- This repository's former `patches/RavynXHCIPort-bar0-in-bridge-window.patch` (MIT), now in PureDarwin's RavynXHCIPort ([PureDarwin@f81019f1](https://github.com/PureDarwin/PureDarwin/commit/f81019f18959e813d3025f9be0c281d043a6671e)): bringing a PCI device to D0 through its power management capability.
- The MacBookPro13,3's DSDT: GSPI 1 is `\_SB.PCI0.SPI1` at PCI 0:30.3, and its `_DSM` gives a 10 ns system clock period, so the driver assumes a 100 MHz input clock. The driver logs the registers it finds at start to check this on the machine.

Not opened: Linux's `spi-pxa2xx` or `intel-lpss` (GPL).
