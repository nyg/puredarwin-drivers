// SPDX-License-Identifier: MIT
// Copyright (c) 2026 nyg

#ifndef NYG_SPI_H
#define NYG_SPI_H

#include <IOKit/IOMessage.h>

#define kNygACPIEvaluate            "NygACPIEvaluate"
#define kNygACPINotifyMessage       iokit_vendor_specific_msg(0x5350)

#define kNygSPIControllerADR        "spi-controller-adr"
#define kNygSPIChipSelect           "spi-chip-select"
#define kNygSPIFrequency            "spi-frequency"
#define kNygSPIMode                 "spi-mode"
#define kNygSPIWordSize             "spi-word-size"

#endif
