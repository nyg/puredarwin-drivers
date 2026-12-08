// SPDX-License-Identifier: MIT
// Copyright (c) 2026 nyg

#ifndef NYG_BROADCOM_FULLMAC_H
#define NYG_BROADCOM_FULLMAC_H

#include "IO80211Controller.h"

#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <sys/kpi_mbuf.h>

#include "BroadcomWiFi.h"

class NygBroadcomFullMAC : public IO80211Controller {
    OSDeclareDefaultStructors(NygBroadcomFullMAC);

public:
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual const OSString *newVendorString() const APPLE_KEXT_OVERRIDE;
    virtual const OSString *newModelString() const APPLE_KEXT_OVERRIDE;
    virtual void free() APPLE_KEXT_OVERRIDE;
    virtual bool createWorkLoop() APPLE_KEXT_OVERRIDE;
    virtual IOWorkLoop *getWorkLoop() const APPLE_KEXT_OVERRIDE;
    virtual IOReturn enable(IONetworkInterface *interface) APPLE_KEXT_OVERRIDE;
    virtual IOReturn disable(IONetworkInterface *interface) APPLE_KEXT_OVERRIDE;
    virtual UInt32 outputPacket(mbuf_t m, void *param) APPLE_KEXT_OVERRIDE;
    virtual bool setLinkStatus(UInt32 status, const IONetworkMedium *activeMedium = 0, UInt64 speed = 0,
        OSData *data = 0) APPLE_KEXT_OVERRIDE;
    virtual SInt32 apple80211Request(bool set, int type, int value, void *data, uint32_t *len) APPLE_KEXT_OVERRIDE;

    void mark(int site, int phase);
    int command(UInt32 command, void *buffer, size_t length, bool set);
    bool transmitReady(void);
    int transmit(mbuf_t m, int priority);
    void closeFlowRings(void);
    void waitForEapol(void);

private:
    enum {
        kMaxCores = 32,
        kFlowRings = 4,
        kFlowRingItems = 512,
        kFlowRingItemSize = 48,
        kRxSlots = 256,
        kTxSlots = 256,
        kPacketSlotSize = 2048,
        kControlSlots = 16,
        kIoctlSlots = 8,
        kControlSlotSize = 8192,
        kIoctlRequestSize = 1518,
        kControlIDBase = 0x10000,
        kPollMilliseconds = 100,
        kIoctlTimeoutSeconds = 5,
        kEapolWaitMilliseconds = 1000,
        kWatchMilliseconds = 500,
        kStallReportMilliseconds = 3000,
        kStallPanicMilliseconds = 20000,
    };

    enum FlowState { kFlowClosed, kFlowOpening, kFlowOpen, kFlowClosing };

    struct Core {
        UInt16 id;
        UInt16 revision;
        UInt32 base;
        UInt32 wrapper;
    };

    struct Site {
        volatile UInt64 since;
        void *volatile thread;
        volatile int phase;
        volatile bool reported;
    };

    struct DmaArea {
        IOBufferMemoryDescriptor *memory;
        UInt8 *bytes;
        UInt64 address;
        size_t size;
    };

    struct Ring {
        DmaArea area;
        UInt32 writeIndex;
        UInt32 readIndex;
        UInt16 writePointer;
        UInt16 readPointer;
        UInt16 items;
        UInt16 itemSize;
    };

    struct FlowRing {
        Ring ring;
        FlowState state;
        UInt8 fifo;
        mbuf_t pending;
        int pendingPriority;
    };

    bool bringUp(void);
    void tearDown(void);
    void detachWifi(void);
    bool waitForRoot(void);
    bool loadFile(const char *path, UInt8 **bytes, size_t *size);
    static UInt8 *convertNvram(const UInt8 *text, size_t size, size_t *length, size_t *capacity);

    UInt32 config32(UInt32 offset);
    void setConfig32(UInt32 offset, UInt32 value);
    void setWindow(UInt32 base);
    UInt32 backplaneRead(UInt32 address);
    void backplaneWrite(UInt32 address, UInt32 value);
    UInt32 pcieRead(UInt32 offset);
    void pcieWrite(UInt32 offset, UInt32 value);
    UInt32 tcmRead32(UInt32 offset);
    UInt16 tcmRead16(UInt32 offset);
    void tcmWrite32(UInt32 offset, UInt32 value);
    void tcmWrite16(UInt32 offset, UInt16 value);
    void tcmWriteBytes(UInt32 offset, const UInt8 *bytes, size_t length);

    bool scanCores(void);
    bool coreAddresses(UInt32 *erom, UInt32 *base, UInt32 *wrapper);
    const Core *findCore(UInt16 id, int index = 0) const;
    void disableCore(const Core *core, UInt32 preReset, UInt32 reset);
    void resetCore(const Core *core, UInt32 preReset, UInt32 reset, UInt32 postReset);
    void haltProcessor(void);
    void resetBus(void);
    bool attachChip(void);
    bool downloadFirmware(const UInt8 *firmware, size_t firmwareSize, const UInt8 *nvram, size_t nvramLength);
    void dumpConsole(void);

    bool allocate(DmaArea *area, size_t size);
    void release(DmaArea *area);
    bool setUpRings(void);
    bool setUpRing(Ring *ring, UInt16 items, UInt16 itemSize, UInt32 writeIndex, UInt32 readIndex, UInt32 *ringMemory);
    UInt16 readIndex(UInt32 address);
    void writeIndex(UInt32 address, UInt16 value);
    void *reserve(Ring *ring);
    void cancel(Ring *ring);
    void commit(Ring *ring);
    void drain(Ring *ring);
    void ringDoorbell(void);
    void enableInterrupts(bool enable);
    bool setUpInterrupt(void);
    static void interruptOccurred(OSObject *owner, IOInterruptEventSource *source, int count);
    static void pollTimerFired(OSObject *owner, IOTimerEventSource *sender);
    bool setUpWatchdog(void);
    static void watchTimerFired(OSObject *owner, IOTimerEventSource *sender);
    void checkStalls(void);
    void handleInterrupt(void);
    void handleDeviceMailbox(void);
    void handleMailboxData(UInt32 data);
    void handleMessage(const UInt8 *message);
    bool postControlBuffer(UInt32 slot);
    bool postRxBuffer(UInt32 slot);
    void postRxBuffers(void);
    void repostBuffers(void);
    mbuf_t copyPacket(const UInt8 *bytes, size_t length);
    int postTransmit(FlowRing *flow, mbuf_t m, int priority, bool eapol);
    void finishTransmit(UInt32 slot);
    void dropEapol(bool eapol);
    void openFlowRing(UInt32 index, mbuf_t m, int priority, bool eapol);
    void flowCreated(UInt16 id, UInt16 status);
    void flowDeleted(UInt16 id, UInt16 status);

    IOPCIDevice *fPCI;
    IOWorkLoop *fControlLoop;
    IOWorkLoop *fWatchLoop;
    IOTimerEventSource *fWatchTimer;
    int fDebug;
    Site fSites[BCM_SITE_COUNT];
    UInt32 fWatchTicks;
    UInt64 fStatInterrupts;
    UInt64 fStatTxPosted;
    UInt64 fStatTxDone;
    UInt64 fStatRx;
    UInt64 fStatEvents;
    IOWorkLoop *fInterruptLoop;
    IOInterruptEventSource *fInterruptSource;
    IOTimerEventSource *fPollTimer;
    UInt64 fInterrupts;
    bool fPollReported;
    IOMemoryMap *fRegisterMap;
    IOMemoryMap *fTCMMap;
    volatile UInt8 *fRegisters;
    volatile UInt8 *fTCM;
    size_t fTCMSize;
    UInt32 fWindow;
    UInt32 fPCIe2Base;

    Core fCores[kMaxCores];
    UInt32 fCoreCount;
    UInt32 fChip;
    UInt32 fChipRevision;
    UInt32 fRamBase;
    UInt32 fRamSize;
    bool fRegisters64;

    UInt32 fShared;
    UInt32 fSharedFlags;
    UInt32 fSharedVersion;
    UInt32 fRxDataOffset;
    UInt32 fMaxRxPost;
    UInt32 fDeviceMailbox;
    UInt32 fConsole;
    UInt32 fConsoleRead;
    UInt16 fMaxFlowRings;
    UInt16 fMaxSubmissionRings;
    UInt16 fMaxCompletionRings;
    bool fIndexInHost;
    UInt32 fIndexSize;
    UInt32 fFlowWriteIndex;
    UInt32 fFlowReadIndex;
    UInt32 fIndexStride;

    DmaArea fIndexArea;
    DmaArea fScratch;
    DmaArea fRingUpdate;
    DmaArea fIoctlRequest;
    DmaArea fControlBuffers;
    DmaArea fRxBuffers;
    DmaArea fTxBuffers;
    Ring fControlSubmit;
    Ring fRxPostSubmit;
    Ring fControlComplete;
    Ring fTxComplete;
    Ring fRxComplete;
    FlowRing fFlows[kFlowRings];
    UInt32 fFlowCount;

    UInt8 fControlType[kControlSlots];
    bool fControlUnposted[kControlSlots];
    bool fRxUnposted[kRxSlots];
    bool fTxBusy[kTxSlots];
    bool fTxEapol[kTxSlots];
    bool fPendingEapol[kFlowRings];
    UInt32 fTxNext;
    UInt32 fTxInFlight;
    bool fTxBlocked;
    UInt32 fEapolPending;

    UInt8 *fIoctlStage;
    UInt16 fTransaction;
    bool fIoctlBusy;
    bool fIoctlDone;
    UInt16 fIoctlLength;
    SInt16 fIoctlStatus;

    bool fRingsUp;
    bool fFirmwareHalted;
    struct bcm_wifi *fWifi;
};

#endif
