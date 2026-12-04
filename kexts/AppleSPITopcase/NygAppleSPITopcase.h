// SPDX-License-Identifier: MIT
// Copyright (c) 2026 nyg

#ifndef NYG_APPLE_SPI_TOPCASE_H
#define NYG_APPLE_SPI_TOPCASE_H

#include <IOKit/IOService.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>

#include "NygSPIController.h"

class NygAppleSPITopcase : public IOService {
    OSDeclareDefaultStructors(NygAppleSPITopcase);

public:
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn message(UInt32 type, IOService *provider, void *argument) APPLE_KEXT_OVERRIDE;

private:
    enum { kPacketSize = 256, kPacketDataSize = 246, kMessageSize = 2 * kPacketDataSize };
    enum Read { kReadNothing, kReadPacket, kReadError };

    static void timerFired(OSObject *owner, IOTimerEventSource *sender);
    bool evaluate(const char *method, const UInt64 *argument, UInt64 *result);
    void bringUp(void);
    bool request(UInt16 type, UInt8 argument);
    Read readPacket(void);
    void handlePacket(void);
    void handleMessage(UInt8 device, UInt8 direction, const UInt8 *message, UInt32 length);
    void problem(const char *what);
    void logHex(const char *what, const UInt8 *bytes, UInt32 length);
    void logString(const char *what, const UInt8 *payload, UInt32 size, UInt16 offset, UInt16 length);

    NygSPIController *fController;
    IOWorkLoop *fWorkLoop;
    IOTimerEventSource *fTimer;
    UInt8 fChipSelect;
    UInt8 fSequence;
    bool fUp;
    bool fBooted;
    bool fReplied;
    UInt32 fNotifies;
    UInt32 fProblems;
    UInt32 fTrackpadMessages;
    UInt32 fMessageLength;
    UInt8 fMessage[kMessageSize];
    UInt8 fTx[kPacketSize];
    UInt8 fRx[kPacketSize];
};

#endif
