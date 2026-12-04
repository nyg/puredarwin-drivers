# How SPIFamily was written

SPIFamily is a small IOKit library kext: an abstract controller class with `configure` and `transfer`, a lock and per chip select settings. It was written for this repository and is MIT licensed.

Sources read:

- PureDarwin's PDI2CFamily (MPL-2.0): how a PureDarwin family kext exports header targets to the drivers that include it, and the shape of a controller class that a device driver looks up by property. No code was copied.
- FreeBSD's `spibus` interface, as used by `sys/dev/intel/spi.c` (BSD-2-Clause, Copyright (c) 2016 Oleksandr Tymoshenko): the idea of a transfer that keeps chip select asserted between two calls.

Not opened: Linux's SPI core (GPL).
