# How ACPISPI was written

`ACPISPI.cpp` (copied into PureDarwin's PDACPIPlatform at build time) and `../SPIFamily/include/NygSPI.h` were written for this repository and are MIT licensed. The hook that calls it, `patches/PDACPIPlatform-publish-spi-devices.patch`, changes two PureDarwin files and stays under their license.

Sources read:

- PureDarwin's PDACPIPlatform (`PDACPII2C.cpp`, `PDACPIPlatformExpert.cpp`, `PDACPIGlue.cpp`, `PDACPIPower.cpp`, MPL-2.0 or BSD-2-Clause) and the uACPI headers it ships (MIT): which uACPI calls find devices, walk `_CRS`, evaluate methods and install notify handlers, and where in PDACPIPlatform's start the devices can be published. No code was copied; the file uses the same public uACPI API.
- mbp16's own DSDT, dumped from Linux's `/sys/firmware/acpi/tables/` (see `~/workspace/lan/mbp16/access.md`): the `APP000D` device, its `_CRS`, `_GPE`, `SIEN` and `SIST` methods, and the controller's `_ADR`.

Not opened: Linux's `applespi` (GPL) or any other Linux ACPI SPI code.
