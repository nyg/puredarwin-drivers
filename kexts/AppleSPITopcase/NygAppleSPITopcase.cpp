// SPDX-License-Identifier: MIT
// Copyright (c) 2026 nyg

#include "NygAppleSPITopcase.h"

#include <IOKit/IOLib.h>

OSDefineMetaClassAndStructors(NygAppleSPITopcase, IOService);

enum {
    kDirectionFromDevice = 0x20,
    kDirectionFromHost = 0x40,
    kDirectionNothing = 0x80,
    kDeviceKeyboard = 0x01,
    kDeviceTrackpad = 0x02,
    kDeviceInfo = 0xd0,
    kInfoDevice = 0x01,
    kInfoInterface = 0x02,
    kInfoDescriptor = 0x10,
};

struct __attribute__((packed)) TopcasePacket {
    UInt8 direction;
    UInt8 device;
    UInt16 offset;
    UInt16 remaining;
    UInt16 length;
    UInt8 data[246];
    UInt16 crc;
};

struct __attribute__((packed)) TopcaseHeader {
    UInt16 type;
    UInt8 argument;
    UInt8 sequence;
    UInt16 responseLength;
    UInt16 length;
};

struct __attribute__((packed)) TopcaseDeviceInfo {
    UInt16 unknown[2];
    UInt16 devices;
    UInt16 vendor;
    UInt16 product;
    UInt16 version;
    UInt16 vendorOffset;
    UInt16 vendorLength;
    UInt16 productOffset;
    UInt16 productLength;
    UInt16 serialOffset;
    UInt16 serialLength;
};

struct __attribute__((packed)) TopcaseInterfaceInfo {
    UInt8 unknown0;
    UInt8 interface;
    UInt8 unknown1[3];
    UInt8 country;
    UInt16 maxInput;
    UInt16 maxOutput;
    UInt16 maxControl;
    UInt16 nameOffset;
    UInt16 nameLength;
};

static_assert(sizeof(TopcasePacket) == 256, "a topcase packet is 256 bytes");

static const UInt8 kBooted[4] = { 0xa0, 0x80, 0x00, 0x00 };
static const UInt8 kWriteAccepted[4] = { 0xac, 0x27, 0x68, 0xd5 };
static const UInt32 kTransferPauseUs = 100;
static const UInt32 kSelectDelayUs = 10;
static const UInt32 kTrackpadMessagesLogged = 40;
static const UInt32 kIdlePollMs = 100;
static const UInt32 kBusyPollMs = 8;

static UInt16
infoType(UInt8 info)
{
    return (UInt16)((info << 8) | 0x20);
}

static UInt16
reportType(UInt8 device)
{
    return (UInt16)((device << 8) | 0x10);
}

static UInt16
crc16(const UInt8 *bytes, UInt32 length)
{
    UInt16 crc = 0;

    while (length--) {
        crc ^= *bytes++;
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 1) ? (UInt16)((crc >> 1) ^ 0xa001) : (UInt16)(crc >> 1);
        }
    }
    return crc;
}

static bool
readNumber(IOService *service, const char *key, UInt32 *out)
{
    OSNumber *number = OSDynamicCast(OSNumber, service->getProperty(key));

    if (number == NULL) {
        return false;
    }
    *out = number->unsigned32BitValue();
    return true;
}

bool
NygAppleSPITopcase::start(IOService *provider)
{
    UInt32 adr, chipSelect, frequency, mode, wordSize;

    if (!IOService::start(provider)) {
        return false;
    }
    if (!readNumber(provider, kNygSPIControllerADR, &adr) || !readNumber(provider, kNygSPIChipSelect, &chipSelect) ||
        !readNumber(provider, kNygSPIFrequency, &frequency) || !readNumber(provider, kNygSPIMode, &mode) ||
        !readNumber(provider, kNygSPIWordSize, &wordSize)) {
        IOLog("AppleSPITopcase: %s has no SPI connection\n", provider->getName());
        return false;
    }

    OSDictionary *matching = serviceMatching("NygSPIController");
    const OSSymbol *key = OSSymbol::withCString(kNygSPIControllerADR);
    OSNumber *value = OSNumber::withNumber(adr, 32);
    IOService *service = NULL;
    if (matching != NULL && key != NULL && value != NULL) {
        propertyMatching(key, value, matching);
        service = waitForMatchingService(matching, 10ULL * kSecondScale);
    }
    OSSafeReleaseNULL(matching);
    OSSafeReleaseNULL(key);
    OSSafeReleaseNULL(value);
    fController = OSDynamicCast(NygSPIController, service);
    if (fController == NULL) {
        OSSafeReleaseNULL(service);
        IOLog("AppleSPITopcase: no SPI controller with _ADR 0x%x\n", adr);
        return false;
    }

    fChipSelect = (UInt8)chipSelect;
    if (fController->configure(fChipSelect, frequency, (UInt8)mode, (UInt8)wordSize, kSelectDelayUs) != kIOReturnSuccess) {
        IOLog("AppleSPITopcase: controller refused %u Hz, mode %u, %u-bit\n", frequency, mode, wordSize);
        return false;
    }
    IOLog("AppleSPITopcase: %s on controller _ADR 0x%x, chip select %u, %u Hz, mode %u, %u-bit\n",
          provider->getName(), adr, chipSelect, frequency, mode, wordSize);

    fWorkLoop = IOWorkLoop::workLoop();
    fTimer = IOTimerEventSource::timerEventSource(this, &NygAppleSPITopcase::timerFired);
    if (fWorkLoop == NULL || fTimer == NULL || fWorkLoop->addEventSource(fTimer) != kIOReturnSuccess) {
        return false;
    }
    fTimer->setTimeoutMS(1);
    return true;
}

void
NygAppleSPITopcase::stop(IOService *provider)
{
    if (fTimer != NULL) {
        fTimer->cancelTimeout();
        if (fWorkLoop != NULL) {
            fWorkLoop->removeEventSource(fTimer);
        }
    }
    IOService::stop(provider);
}

void
NygAppleSPITopcase::free(void)
{
    OSSafeReleaseNULL(fTimer);
    OSSafeReleaseNULL(fWorkLoop);
    OSSafeReleaseNULL(fController);
    IOService::free();
}

IOReturn
NygAppleSPITopcase::message(UInt32 type, IOService *provider, void *argument)
{
    if (type != kNygACPINotifyMessage) {
        return IOService::message(type, provider, argument);
    }
    fNotifies++;
    if (fNotifies <= 5 || fNotifies % 1000 == 0) {
        IOLog("AppleSPITopcase: notify 0x%lx, %u so far\n", (unsigned long)(uintptr_t)argument, fNotifies);
    }
    if (fUp && fTimer != NULL) {
        fTimer->setTimeoutUS(1);
    }
    return kIOReturnSuccess;
}

void
NygAppleSPITopcase::timerFired(OSObject *owner, IOTimerEventSource *sender)
{
    NygAppleSPITopcase *self = OSDynamicCast(NygAppleSPITopcase, owner);
    UInt32 packets = 0;

    if (self == NULL) {
        return;
    }
    if (!self->fUp) {
        self->bringUp();
        self->fUp = true;
    }
    while (packets < 16 && self->readPacket() == kReadPacket) {
        packets++;
    }
    sender->setTimeoutMS(packets > 0 ? kBusyPollMs : kIdlePollMs);
}

bool
NygAppleSPITopcase::evaluate(const char *method, const UInt64 *argument, UInt64 *result)
{
    return getProvider()->callPlatformFunction(kNygACPIEvaluate, false, (void *)method,
                                               (void *)const_cast<UInt64 *>(argument), result, NULL) == kIOReturnSuccess;
}

void
NygAppleSPITopcase::bringUp(void)
{
    UInt64 linkOn = 0;
    const UInt64 off = 0;
    const UInt64 on = 1;

    if (evaluate("SIST", NULL, &linkOn)) {
        IOLog("AppleSPITopcase: SIST %llu\n", linkOn);
    }
    if (linkOn != 0) {
        evaluate("SIEN", &off, NULL);
        IOSleep(1);
    }
    evaluate("SIEN", &on, NULL);
    IOSleep(1);
    for (int tries = 0; tries < 100 && !fBooted; tries++) {
        if (readPacket() != kReadPacket) {
            IOSleep(10);
        }
    }
    IOLog("AppleSPITopcase: %s\n", fBooted ? "boot packet received" : "no boot packet in 1 s");

    IOSleep(2);
    for (int packets = 0; packets < 16 && readPacket() == kReadPacket; packets++) {
    }
    request(infoType(kInfoDevice), kInfoDevice);
    for (UInt8 device = kDeviceKeyboard; device <= kDeviceTrackpad; device++) {
        request(infoType(kInfoInterface), device);
        request(infoType(kInfoDescriptor), device);
    }
}

bool
NygAppleSPITopcase::request(UInt16 type, UInt8 argument)
{
    TopcasePacket *packet = (TopcasePacket *)fTx;
    TopcaseHeader *header = (TopcaseHeader *)packet->data;
    UInt8 status[4] = { 0 };
    IOReturn ret;

    bzero(fTx, sizeof(fTx));
    packet->direction = kDirectionFromHost;
    packet->device = kDeviceInfo;
    packet->length = sizeof(*header) + 2;
    header->type = type;
    header->argument = argument;
    header->sequence = fSequence++;
    header->responseLength = 0x200;
    header->length = 0;
    UInt16 crc = crc16(packet->data, sizeof(*header));
    memcpy(packet->data + sizeof(*header), &crc, sizeof(crc));
    packet->crc = crc16(fTx, kPacketSize - 2);

    ret = fController->transfer(fChipSelect, fTx, NULL, kPacketSize, kNygSPIKeepSelected);
    IODelay(kTransferPauseUs);
    if (ret == kIOReturnSuccess) {
        ret = fController->transfer(fChipSelect, NULL, status, sizeof(status));
        IODelay(kTransferPauseUs);
    }
    if (ret != kIOReturnSuccess || memcmp(status, kWriteAccepted, sizeof(status)) != 0) {
        IOLog("AppleSPITopcase: request 0x%04x/%u not accepted (0x%x), status %02x %02x %02x %02x\n",
              type, argument, ret, status[0], status[1], status[2], status[3]);
        return false;
    }

    fReplied = false;
    for (int tries = 0; tries < 50 && !fReplied; tries++) {
        if (readPacket() != kReadPacket) {
            IOSleep(1);
        }
    }
    if (!fReplied) {
        IOLog("AppleSPITopcase: no reply to request 0x%04x/%u\n", type, argument);
    }
    return fReplied;
}

NygAppleSPITopcase::Read
NygAppleSPITopcase::readPacket(void)
{
    const TopcasePacket *packet = (const TopcasePacket *)fRx;
    IOReturn ret = fController->transfer(fChipSelect, NULL, fRx, kPacketSize);

    IODelay(kTransferPauseUs);
    if (ret != kIOReturnSuccess) {
        problem("SPI transfer failed");
        return kReadError;
    }
    if (packet->crc != crc16(fRx, kPacketSize - 2)) {
        problem("packet with a bad checksum");
        return kReadError;
    }
    if (packet->direction == kDirectionNothing) {
        return kReadNothing;
    }
    handlePacket();
    return kReadPacket;
}

void
NygAppleSPITopcase::handlePacket(void)
{
    const TopcasePacket *packet = (const TopcasePacket *)fRx;
    const UInt8 *message = packet->data;
    UInt32 length = packet->length;

    if (packet->direction != kDirectionFromDevice && packet->direction != kDirectionFromHost) {
        problem("packet with an unknown direction");
        return;
    }
    if (length > sizeof(packet->data)) {
        problem("packet longer than its data");
        return;
    }
    if (packet->direction == kDirectionFromDevice && packet->device == kDeviceInfo && length == sizeof(kBooted) &&
        memcmp(packet->data, kBooted, sizeof(kBooted)) == 0) {
        fBooted = true;
        IOLog("AppleSPITopcase: boot packet\n");
        return;
    }
    if (packet->offset != 0 || packet->remaining != 0) {
        if (packet->offset != fMessageLength || (UInt32)packet->offset + packet->remaining + length > sizeof(fMessage)) {
            fMessageLength = 0;
            problem("message part out of order");
            return;
        }
        memcpy(fMessage + packet->offset, packet->data, length);
        fMessageLength += length;
        if (packet->remaining != 0) {
            return;
        }
        message = fMessage;
        length = fMessageLength;
    }
    fMessageLength = 0;
    handleMessage(packet->device, packet->direction, message, length);
}

void
NygAppleSPITopcase::handleMessage(UInt8 device, UInt8 direction, const UInt8 *message, UInt32 length)
{
    const TopcaseHeader *header = (const TopcaseHeader *)message;
    char what[64];
    UInt16 crc;

    if (length < sizeof(*header) + sizeof(crc) || header->length + sizeof(*header) + sizeof(crc) != length) {
        problem("message with a wrong length");
        return;
    }
    memcpy(&crc, message + length - sizeof(crc), sizeof(crc));
    if (crc != crc16(message, length - sizeof(crc))) {
        problem("message with a bad checksum");
        return;
    }
    if (direction == kDirectionFromHost) {
        fReplied = true;
    }

    const UInt8 *payload = message + sizeof(*header);
    UInt32 size = header->length;
    if ((device == kDeviceKeyboard || device == kDeviceTrackpad) && header->type == reportType(device)) {
        if (device == kDeviceKeyboard) {
            logHex("keyboard", payload, size);
        } else if (++fTrackpadMessages <= kTrackpadMessagesLogged || fTrackpadMessages % 100 == 0) {
            snprintf(what, sizeof(what), "trackpad %u", fTrackpadMessages);
            logHex(what, payload, size);
        }
    } else if (device == kDeviceInfo && header->type == infoType(kInfoDevice) && size >= sizeof(TopcaseDeviceInfo)) {
        const TopcaseDeviceInfo *info = (const TopcaseDeviceInfo *)payload;
        IOLog("AppleSPITopcase: %u devices, vendor 0x%04x, product 0x%04x, version 0x%04x\n",
              info->devices, info->vendor, info->product, info->version);
        logString("vendor", payload, size, info->vendorOffset, info->vendorLength);
        logString("product", payload, size, info->productOffset, info->productLength);
        logString("serial", payload, size, info->serialOffset, info->serialLength);
    } else if (device == kDeviceInfo && header->type == infoType(kInfoInterface) &&
               size >= sizeof(TopcaseInterfaceInfo)) {
        const TopcaseInterfaceInfo *info = (const TopcaseInterfaceInfo *)payload;
        IOLog("AppleSPITopcase: device %u is interface %u, country %u, reports in %u out %u control %u\n",
              header->argument, info->interface, info->country, info->maxInput, info->maxOutput, info->maxControl);
        snprintf(what, sizeof(what), "device %u name", header->argument);
        logString(what, payload, size, info->nameOffset, info->nameLength);
    } else if (device == kDeviceInfo && header->type == infoType(kInfoDescriptor)) {
        snprintf(what, sizeof(what), "device %u report descriptor", header->argument);
        logHex(what, payload, size);
    } else {
        snprintf(what, sizeof(what), "device 0x%02x type 0x%04x argument 0x%02x", device, header->type,
                 header->argument);
        logHex(what, payload, size);
    }
}

void
NygAppleSPITopcase::problem(const char *what)
{
    fProblems++;
    if (fProblems <= 10 || fProblems % 100 == 0) {
        IOLog("AppleSPITopcase: %s, %u problems so far\n", what, fProblems);
        logHex("raw packet", fRx, 16);
    }
}

void
NygAppleSPITopcase::logHex(const char *what, const UInt8 *bytes, UInt32 length)
{
    char line[3 * 32 + 1];

    if (length == 0) {
        IOLog("AppleSPITopcase: %s: empty\n", what);
        return;
    }
    for (UInt32 at = 0; at < length; at += 32) {
        UInt32 count = length - at < 32 ? length - at : 32;
        for (UInt32 i = 0; i < count; i++) {
            snprintf(line + 3 * i, 4, "%02x ", bytes[at + i]);
        }
        line[3 * count - 1] = '\0';
        IOLog("AppleSPITopcase: %s +%u: %s\n", what, at, line);
    }
}

void
NygAppleSPITopcase::logString(const char *what, const UInt8 *payload, UInt32 size, UInt16 offset, UInt16 length)
{
    if ((UInt32)offset + length > size) {
        IOLog("AppleSPITopcase: %s at %u+%u is outside the %u-byte payload\n", what, offset, length, size);
        return;
    }
    IOLog("AppleSPITopcase: %s \"%.*s\"\n", what, (int)length, (const char *)payload + offset);
}
