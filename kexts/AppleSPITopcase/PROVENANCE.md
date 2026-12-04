# How AppleSPITopcase was written

AppleSPITopcase talks to the keyboard and trackpad of SPI MacBooks (ACPI `APP000D`) and publishes each as an `IOHIDDevice` with the report descriptor the device sends. It was written for this repository and is MIT licensed.

Sources read, for facts only; the code is written from those facts and is not a copy:

- FreeBSD `sys/dev/atopcase/atopcase.c`, `atopcase_acpi.c`, `atopcase_reg.h` and `atopcase_var.h` (BSD-2-Clause, Copyright (c) 2021-2023 Val Packett, Copyright (c) 2023 Vladimir Kondratyev): the 256-byte packet and message layouts, the direction and device numbers, the boot packet, the write status bytes, the info, report and set report message types, the pause between transfers, the `SIEN`/`SIST` start sequence, and their note that the level interrupt can storm when reads alone do not acknowledge it, with polling as the fallback.
- FreeBSD `sys/libkern/crc16.c` (BSD-2-Clause, Copyright (c) 2017 Fedor Uporov): that the checksum is CRC-16/ARC (reflected polynomial 0xA001, initial value 0). The driver computes it bit by bit instead of with FreeBSD's table.
- mbp16's DSDT: the topcase's SPI settings (8 MHz, 8-bit, mode 0, chip select 0), its 10 µs chip select delay in `_DSM`, the `SIEN` and `SIST` methods, and, for an OS that is not Darwin, `\_SB._INI` routing the data-ready pad to GSI 14 with `SPIT.CLRB` clearing its interrupt status, which is how the driver acknowledges the interrupt.
- PureDarwin's `PDSerialHID`, `PDI2CHID` and IOHIDFamily (MPL-2.0 and APSL): how a PureDarwin driver subclasses `IOHIDDevice` (`handleStart`, `newReportDescriptor`, `HIDDefaultBehavior`), and the `PDHIDEventQueue.h` calls that publish `/dev/usb_hid_kbd` and `/dev/usb_hid_mouse` and register a keyboard's lock LEDs. No code was copied.
- Linux's sysfs and kernel log on mbp16 (facts about the running machine, not source code): which controller the topcase uses and that the trackpad is switched into another mode at start.

Not opened: Linux's `applespi` (GPL), FreeBSD's `bcm5974.c` and OpenBSD's `ubcmtp.c` beyond their headers (they say they copy Linux GPL material), and Apple's kexts.
