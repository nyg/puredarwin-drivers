# How PDSPIFamily was written

PDSPIFamily is a small IOKit library kext: an abstract controller class with `configure` and `transfer`, a lock and per chip select settings. It was written in this repository as `kexts/SPIFamily`, with the class `NygSPIController`, is MIT licensed, and is in PureDarwin since 2026.12 as PDSPIFamily ([PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683)).

Sources read:

- PureDarwin's PDI2CFamily (MPL-2.0): how a PureDarwin family kext exports header targets to the drivers that include it, and the shape of a controller class that a device driver looks up by property. No code was copied.
- FreeBSD's `spibus` interface, as used by `sys/dev/intel/spi.c` (BSD-2-Clause, Copyright (c) 2016 Oleksandr Tymoshenko): the idea of a transfer that keeps chip select asserted between two calls.

Not opened: Linux's SPI core (GPL).
