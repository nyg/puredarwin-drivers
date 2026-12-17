# How PDACPISPI was written

`PDACPISPI.cpp` in PureDarwin's PDACPIPlatform and PDSPIFamily's `PDSPI.h` were written in this repository, as `kexts/ACPISPI/ACPISPI.cpp` and `kexts/SPIFamily/include/NygSPI.h`, and are MIT licensed. PureDarwin took them in 2026.12 ([PureDarwin@5001acf5](https://github.com/PureDarwin/PureDarwin/commit/5001acf501832e07bf9fbe436354c5eb54357683)), with the hook in PDACPIPlatform's `CMakeLists.txt` and `PDACPIPower.cpp` that calls it; the hook changes PureDarwin files and stays under their license.

Sources read:

- PureDarwin's PDACPIPlatform (`PDACPII2C.cpp`, `PDACPIPlatformExpert.cpp`, `PDACPIGlue.cpp`, `PDACPIPower.cpp`, MPL-2.0 or BSD-2-Clause) and the uACPI headers it ships (MIT): which uACPI calls find devices, walk `_CRS` and evaluate methods, where in PDACPIPlatform's start the devices can be published, and that `PDACPIPlatformExpert::setNubInterruptVector` gives a nub a GSI with level, polarity and sharing flags, as `PDACPIPower.cpp` does for the SCI. No code was copied; the file uses the same public uACPI and PDACPIPlatform API.
- The DSDT of a MacBookPro13,3, dumped from Linux's `/sys/firmware/acpi/tables/`: the `APP000D` device, its `_CRS` (SPI connection and GSI 14), `SIEN`, `SIST` and `CLRB` methods, and the controller's `_ADR`.

Not opened: Linux's `applespi` (GPL) or any other Linux ACPI SPI code.
