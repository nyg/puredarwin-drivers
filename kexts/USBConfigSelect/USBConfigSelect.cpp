// SPDX-License-Identifier: MIT
// Copyright (c) 2026 nyg

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/usb/IOUSBDevice.h>

class NygUSBConfigSelect : public IOService {
    OSDeclareDefaultStructors(NygUSBConfigSelect);

public:
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(NygUSBConfigSelect, IOService);

bool
NygUSBConfigSelect::start(IOService *provider)
{
    IOUSBDevice *device = OSDynamicCast(IOUSBDevice, provider);
    OSNumber *value = OSDynamicCast(OSNumber, getProperty("ConfigurationValue"));

    if (device == NULL || value == NULL || !IOService::start(provider))
        return false;
    if (!device->open(this))
        return false;
    IOReturn result = device->SetConfiguration(this, value->unsigned8BitValue(), true);
    device->close(this);
    IOLog("NygUSBConfigSelect: %04x:%04x configuration %u: 0x%x\n", device->GetVendorID(), device->GetProductID(),
          value->unsigned8BitValue(), result);
    return result == kIOReturnSuccess;
}
