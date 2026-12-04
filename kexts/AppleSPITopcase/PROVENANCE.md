# How AppleSPITopcase was written

AppleSPITopcase talks to the keyboard and trackpad of SPI MacBooks (ACPI `APP000D`). This first version only logs what the device sends. It was written for this repository and is MIT licensed.

Sources read, for facts only; the code is written from those facts and is not a copy:

- FreeBSD `sys/dev/atopcase/atopcase.c`, `atopcase_acpi.c`, `atopcase_reg.h` and `atopcase_var.h` (BSD-2-Clause, Copyright (c) 2021-2023 Val Packett, Copyright (c) 2023 Vladimir Kondratyev): the 256-byte packet and message layouts, the direction and device numbers, the boot packet, the write status bytes, the info and report message types, the pause between transfers and the `SIEN`/`SIST` start sequence.
- FreeBSD `sys/libkern/crc16.c` (BSD-2-Clause, Copyright (c) 2017 Fedor Uporov): that the checksum is CRC-16/ARC (reflected polynomial 0xA001, initial value 0). The driver computes it bit by bit instead of with FreeBSD's table.
- mbp16's DSDT: the topcase's SPI settings (8 MHz, 8-bit, mode 0, chip select 0), its 10 µs chip select delay in `_DSM`, GPE `0x17` and `\_GPE._L17` notifying it, and the `SIEN` and `SIST` methods.
- Linux's sysfs and kernel log on mbp16 (facts about the running machine, not source code): which controller the topcase uses and that the trackpad is switched into another mode at start.

Not opened: Linux's `applespi` (GPL), FreeBSD's `bcm5974.c` and OpenBSD's `ubcmtp.c` beyond their headers (they say they copy Linux GPL material), and Apple's kexts.
