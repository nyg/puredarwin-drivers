// SPDX-License-Identifier: MIT AND ISC
// Copyright (c) 2026 nyg
//
// This file follows OpenBSD's bwfm driver closely and keeps its notice:
//
// Copyright (c) 2010-2016 Broadcom Corporation
// Copyright (c) 2016,2017 Patrick Wildt <patrick@blueri.se>
//
// Permission to use, copy, modify, and/or distribute this software for any
// purpose with or without fee is hereby granted, provided that the above
// copyright notice and this permission notice appear in all copies.
//
// THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
// WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
// MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
// ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
// WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
// ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
// OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

#include "NygBroadcomFullMAC.h"

#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>
#include <sys/errno.h>

#include "BroadcomProtocol.h"

extern "C" {
void pd80211_lock(void);
void pd80211_unlock(void);
int tsleep_nsec(const volatile void *ident, int priority, const char *message, uint64_t nanoseconds);
void wakeup(void *channel);
}

static const UInt64 kSecond = 1000000000ULL;
static const UInt64 kMillisecond = 1000000ULL;

enum {
    kRingControlSubmit,
    kRingRxPost,
    kRingControlComplete,
    kRingTxComplete,
    kRingRxComplete,
    kIoctlRequestID = 0xfffe,
};

static inline UInt32 low32(UInt64 address)
{
    return OSSwapHostToLittleInt32((UInt32)address);
}

static inline UInt32 high32(UInt64 address)
{
    return OSSwapHostToLittleInt32((UInt32)(address >> 32));
}

static UInt64 uptimeNanoseconds(void)
{
    UInt64 now;

    absolutetime_to_nanoseconds(mach_absolute_time(), &now);
    return now;
}

bool NygBroadcomFullMAC::allocate(DmaArea *area, size_t size)
{
    area->memory = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
        kIODirectionInOut | kIOMemoryPhysicallyContiguous, size, 0x00000000fffff000ULL);
    if (area->memory == NULL)
        return false;
    if (area->memory->prepare() != kIOReturnSuccess) {
        OSSafeReleaseNULL(area->memory);
        return false;
    }
    area->bytes = (UInt8 *)area->memory->getBytesNoCopy();
    area->address = area->memory->getPhysicalAddress();
    area->size = size;
    bzero(area->bytes, size);
    return true;
}

void NygBroadcomFullMAC::release(DmaArea *area)
{
    if (area->memory != NULL) {
        area->memory->complete();
        OSSafeReleaseNULL(area->memory);
    }
    area->bytes = NULL;
    area->address = 0;
    area->size = 0;
}

UInt16 NygBroadcomFullMAC::readIndex(UInt32 address)
{
    if (fIndexInHost) {
        UInt16 value;

        __sync_synchronize();
        memcpy(&value, fIndexArea.bytes + address, sizeof(value));
        return OSSwapLittleToHostInt16(value);
    }
    return tcmRead16(address);
}

void NygBroadcomFullMAC::writeIndex(UInt32 address, UInt16 value)
{
    if (fIndexInHost) {
        if (fIndexSize == 4) {
            UInt32 wide = OSSwapHostToLittleInt32(value);
            memcpy(fIndexArea.bytes + address, &wide, sizeof(wide));
        } else {
            UInt16 narrow = OSSwapHostToLittleInt16(value);
            memcpy(fIndexArea.bytes + address, &narrow, sizeof(narrow));
        }
        __sync_synchronize();
        return;
    }
    tcmWrite16(address, value);
}

bool NygBroadcomFullMAC::setUpRing(Ring *ring, UInt16 items, UInt16 itemSize, UInt32 write, UInt32 read,
    UInt32 *ringMemory)
{
    if (!allocate(&ring->area, (size_t)items * itemSize))
        return false;
    ring->items = items;
    ring->itemSize = itemSize;
    ring->writeIndex = write;
    ring->readIndex = read;
    ring->writePointer = 0;
    ring->readPointer = 0;
    if (ringMemory != NULL) {
        tcmWrite16(*ringMemory + kBcmRingMemoryMaxItems, items);
        tcmWrite16(*ringMemory + kBcmRingMemoryItemSize, itemSize);
        tcmWrite32(*ringMemory + kBcmRingMemoryBaseLow, (UInt32)ring->area.address);
        tcmWrite32(*ringMemory + kBcmRingMemoryBaseHigh, (UInt32)(ring->area.address >> 32));
        *ringMemory += kBcmRingMemoryEntry;
    }
    return true;
}

bool NygBroadcomFullMAC::setUpRings(void)
{
    UInt32 info, ringMemory, h2dWrite, h2dRead, d2hWrite, d2hRead, stride;
    UInt16 rxPost;

    fSharedFlags = tcmRead32(fShared + kBcmSharedFlags);
    fSharedVersion = fSharedFlags & kBcmSharedVersionMask;
    if (fSharedVersion < 5 || fSharedVersion > 7) {
        IOLog("NygBroadcomFullMAC: protocol version %u is not handled\n", fSharedVersion);
        return false;
    }
    if (fSharedVersion >= 6) {
        UInt32 capabilities = fSharedVersion | kBcmHostCapNoOutOfBandWake;

        if (fSharedFlags & kBcmSharedHostReadyDoorbell)
            capabilities |= kBcmHostCapHostReady;
        if (fSharedFlags & kBcmSharedDAR)
            capabilities |= kBcmHostCapDAR;
        tcmWrite32(fShared + kBcmSharedHostCapabilities, capabilities);
        tcmWrite32(fShared + kBcmSharedHostCapabilities2, 0);
    }

    rxPost = tcmRead16(fShared + kBcmSharedMaxRxPost);
    fMaxRxPost = rxPost == 0 ? 255 : rxPost;
    if (fMaxRxPost > kRxSlots)
        fMaxRxPost = kRxSlots;
    fRxDataOffset = tcmRead32(fShared + kBcmSharedRxDataOffset);
    fDeviceMailbox = tcmRead32(fShared + kBcmSharedDeviceMailbox);
    fConsole = tcmRead32(fShared + kBcmSharedConsole);
    fConsoleRead = 0;
    if (fRxDataOffset >= 64) {
        IOLog("NygBroadcomFullMAC: data offset %u is too large\n", fRxDataOffset);
        return false;
    }

    info = tcmRead32(fShared + kBcmSharedRingInfo);
    ringMemory = tcmRead32(info + offsetof(BcmRingInfo, ringMemory));
    h2dWrite = tcmRead32(info + offsetof(BcmRingInfo, hostToDeviceWrite));
    h2dRead = tcmRead32(info + offsetof(BcmRingInfo, hostToDeviceRead));
    d2hWrite = tcmRead32(info + offsetof(BcmRingInfo, deviceToHostWrite));
    d2hRead = tcmRead32(info + offsetof(BcmRingInfo, deviceToHostRead));
    if (fSharedVersion >= 6) {
        fMaxSubmissionRings = tcmRead16(info + offsetof(BcmRingInfo, maxSubmissionRings));
        fMaxFlowRings = tcmRead16(info + offsetof(BcmRingInfo, maxFlowRings));
        fMaxCompletionRings = tcmRead16(info + offsetof(BcmRingInfo, maxCompletionRings));
    } else {
        fMaxSubmissionRings = tcmRead16(info + offsetof(BcmRingInfo, maxFlowRings));
        fMaxFlowRings = fMaxSubmissionRings - 2;
        fMaxCompletionRings = 3;
    }
    if (fMaxSubmissionRings < 2 + kFlowRings || fMaxCompletionRings < 3) {
        IOLog("NygBroadcomFullMAC: %u submission and %u completion rings are too few\n", fMaxSubmissionRings,
            fMaxCompletionRings);
        return false;
    }

    fIndexInHost = (fSharedFlags & kBcmSharedIndexInHost) != 0;
    if (fIndexInHost) {
        fIndexSize = (fSharedFlags & kBcmSharedIndex16) ? 2 : 4;
        stride = fIndexSize;
        size_t perDirection = (size_t)fIndexSize * (fMaxSubmissionRings + fMaxCompletionRings);
        if (!allocate(&fIndexArea, perDirection * 2))
            return false;
        UInt64 base = fIndexArea.address;
        UInt32 h2dWriteAt = 0;
        UInt32 h2dReadAt = h2dWriteAt + fIndexSize * fMaxSubmissionRings;
        UInt32 d2hWriteAt = h2dReadAt + fIndexSize * fMaxSubmissionRings;
        UInt32 d2hReadAt = d2hWriteAt + fIndexSize * fMaxCompletionRings;
        tcmWrite32(info + offsetof(BcmRingInfo, hostToDeviceWriteLow), (UInt32)(base + h2dWriteAt));
        tcmWrite32(info + offsetof(BcmRingInfo, hostToDeviceWriteHigh), (UInt32)((base + h2dWriteAt) >> 32));
        tcmWrite32(info + offsetof(BcmRingInfo, hostToDeviceReadLow), (UInt32)(base + h2dReadAt));
        tcmWrite32(info + offsetof(BcmRingInfo, hostToDeviceReadHigh), (UInt32)((base + h2dReadAt) >> 32));
        tcmWrite32(info + offsetof(BcmRingInfo, deviceToHostWriteLow), (UInt32)(base + d2hWriteAt));
        tcmWrite32(info + offsetof(BcmRingInfo, deviceToHostWriteHigh), (UInt32)((base + d2hWriteAt) >> 32));
        tcmWrite32(info + offsetof(BcmRingInfo, deviceToHostReadLow), (UInt32)(base + d2hReadAt));
        tcmWrite32(info + offsetof(BcmRingInfo, deviceToHostReadHigh), (UInt32)((base + d2hReadAt) >> 32));
        h2dWrite = h2dWriteAt;
        h2dRead = h2dReadAt;
        d2hWrite = d2hWriteAt;
        d2hRead = d2hReadAt;
    } else {
        fIndexSize = 4;
        stride = 4;
    }
    fIndexStride = stride;
    fFlowWriteIndex = h2dWrite;
    fFlowReadIndex = h2dRead;

    UInt16 txDoneSize = fSharedVersion >= 7 ? 24 : 16;
    UInt16 rxDoneSize = fSharedVersion >= 7 ? 40 : 32;
    if (!setUpRing(&fControlSubmit, 64, 40, h2dWrite, h2dRead, &ringMemory) ||
        !setUpRing(&fRxPostSubmit, 1024, 32, h2dWrite + stride, h2dRead + stride, &ringMemory) ||
        !setUpRing(&fControlComplete, 64, 24, d2hWrite, d2hRead, &ringMemory) ||
        !setUpRing(&fTxComplete, 1024, txDoneSize, d2hWrite + stride, d2hRead + stride, &ringMemory) ||
        !setUpRing(&fRxComplete, 1024, rxDoneSize, d2hWrite + 2 * stride, d2hRead + 2 * stride, &ringMemory)) {
        IOLog("NygBroadcomFullMAC: no memory for the rings\n");
        return false;
    }
    for (UInt32 i = 0; i < kFlowRings; i++) {
        if (!setUpRing(&fFlows[i].ring, kFlowRingItems, kFlowRingItemSize, h2dWrite + (i + 2) * stride,
                h2dRead + (i + 2) * stride, NULL))
            return false;
        fFlows[i].state = kFlowClosed;
        fFlows[i].fifo = (UInt8)i;
    }

    if (!allocate(&fScratch, 8) || !allocate(&fRingUpdate, 1024) || !allocate(&fIoctlRequest, 2048) ||
        !allocate(&fControlBuffers, (size_t)kControlSlots * kControlSlotSize) ||
        !allocate(&fRxBuffers, (size_t)kRxSlots * kPacketSlotSize) ||
        !allocate(&fTxBuffers, (size_t)kTxSlots * kPacketSlotSize)) {
        IOLog("NygBroadcomFullMAC: no memory for the buffers\n");
        return false;
    }
    tcmWrite32(fShared + kBcmSharedScratchLength, (UInt32)fScratch.size);
    tcmWrite32(fShared + kBcmSharedScratchLow, (UInt32)fScratch.address);
    tcmWrite32(fShared + kBcmSharedScratchHigh, (UInt32)(fScratch.address >> 32));
    tcmWrite32(fShared + kBcmSharedRingUpdateLength, (UInt32)fRingUpdate.size);
    tcmWrite32(fShared + kBcmSharedRingUpdateLow, (UInt32)fRingUpdate.address);
    tcmWrite32(fShared + kBcmSharedRingUpdateHigh, (UInt32)(fRingUpdate.address >> 32));

    fIoctlStage = (UInt8 *)IOMallocZero(kControlSlotSize);
    if (fIoctlStage == NULL)
        return false;
    IOLog("NygBroadcomFullMAC: flags 0x%08x, indices in %s, %u/%u rings, data offset %u, %u rx buffers\n",
        fSharedFlags, fIndexInHost ? "host memory" : "the device", fMaxSubmissionRings, fMaxCompletionRings,
        fRxDataOffset, fMaxRxPost);
    return true;
}

void *NygBroadcomFullMAC::reserve(Ring *ring)
{
    UInt32 available;
    UInt8 *item;

    ring->readPointer = readIndex(ring->readIndex);
    if (ring->readPointer >= ring->items)
        return NULL;
    if (ring->readPointer > ring->writePointer)
        available = ring->readPointer - ring->writePointer;
    else
        available = ring->items - ring->writePointer + ring->readPointer;
    if (available <= 1)
        return NULL;
    item = ring->area.bytes + (size_t)ring->writePointer * ring->itemSize;
    bzero(item, ring->itemSize);
    ring->writePointer = (UInt16)((ring->writePointer + 1) % ring->items);
    return item;
}

void NygBroadcomFullMAC::cancel(Ring *ring)
{
    ring->writePointer = (UInt16)((ring->writePointer + ring->items - 1) % ring->items);
}

void NygBroadcomFullMAC::commit(Ring *ring)
{
    __sync_synchronize();
    writeIndex(ring->writeIndex, ring->writePointer);
    ringDoorbell();
}

void NygBroadcomFullMAC::ringDoorbell(void)
{
    pcieWrite((fSharedFlags & kBcmSharedDAR) ? kBcmPCIe64HostToDevice0 : kBcmPCIe2HostToDevice0, 1);
}

void NygBroadcomFullMAC::drain(Ring *ring)
{
    for (int pass = 0; pass < 4; pass++) {
        UInt16 write = readIndex(ring->writeIndex);

        if (write >= ring->items || write == ring->readPointer)
            return;
        UInt16 end = write > ring->readPointer ? write : ring->items;
        while (ring->readPointer < end) {
            const UInt8 *item = ring->area.bytes + (size_t)ring->readPointer * ring->itemSize;

            if (fRxDataOffset < ring->itemSize)
                handleMessage(item + fRxDataOffset);
            ring->readPointer++;
        }
        if (ring->readPointer >= ring->items)
            ring->readPointer = 0;
        writeIndex(ring->readIndex, ring->readPointer);
    }
}

void NygBroadcomFullMAC::enableInterrupts(bool enable)
{
    UInt32 mask = fRegisters64 ? kBcmMailbox64Doorbells : (kBcmMailboxFunction0 | kBcmMailboxDoorbells);

    pcieWrite(fRegisters64 ? kBcmPCIe64MailboxMask : kBcmPCIe2MailboxMask, enable ? mask : 0);
}

void NygBroadcomFullMAC::handleInterrupt(void)
{
    UInt32 statusRegister = fRegisters64 ? kBcmPCIe64MailboxInt : kBcmPCIe2MailboxInt;
    UInt32 status;

    mark(BCM_SITE_INTERRUPT, BCM_WAITING);
    pd80211_lock();
    mark(BCM_SITE_INTERRUPT, BCM_BUSY);
    if (!fRingsUp) {
        mark(BCM_SITE_INTERRUPT, BCM_IDLE);
        pd80211_unlock();
        return;
    }
    status = pcieRead(statusRegister);
    if (status == 0xffffffff) {
        mark(BCM_SITE_INTERRUPT, BCM_IDLE);
        pd80211_unlock();
        return;
    }
    if (status != 0) {
        enableInterrupts(false);
        pcieWrite(statusRegister, status);
        if (!fRegisters64 && (status & kBcmMailboxFunction0))
            handleDeviceMailbox();
    }
    drain(&fControlComplete);
    drain(&fRxComplete);
    drain(&fTxComplete);
    repostBuffers();
    if (status != 0 && fRingsUp)
        enableInterrupts(true);
    mark(BCM_SITE_INTERRUPT, BCM_IDLE);
    pd80211_unlock();
}

void NygBroadcomFullMAC::handleMailboxData(UInt32 data)
{
    if (data & kBcmDeviceFirmwareHalted) {
        IOLog("NygBroadcomFullMAC: the firmware halted\n");
        fFirmwareHalted = true;
        dumpConsole();
        fIoctlDone = true;
        fIoctlStatus = -1;
        wakeup(&fIoctlDone);
    }
}

void NygBroadcomFullMAC::handleDeviceMailbox(void)
{
    if (fDeviceMailbox == 0)
        return;
    UInt32 data = tcmRead32(fDeviceMailbox);
    if (data == 0 || data == 0xffffffff)
        return;
    tcmWrite32(fDeviceMailbox, 0);
    handleMailboxData(data);
}

mbuf_t NygBroadcomFullMAC::copyPacket(const UInt8 *bytes, size_t length)
{
    mbuf_t m = NULL;
    unsigned int chunks = 1;

    if (length == 0 || mbuf_allocpacket(MBUF_DONTWAIT, length, &chunks, &m) != 0)
        return NULL;
    if (mbuf_next(m) != NULL || mbuf_trailingspace(m) < length) {
        mbuf_freem(m);
        return NULL;
    }
    memcpy(mbuf_data(m), bytes, length);
    mbuf_setlen(m, length);
    mbuf_pkthdr_setlen(m, length);
    return m;
}

void NygBroadcomFullMAC::handleMessage(const UInt8 *message)
{
    const BcmMsgHeader *header = (const BcmMsgHeader *)message;
    UInt32 request = OSSwapLittleToHostInt32(header->requestID);

    switch (header->type) {
    case kBcmMsgIoctlDone: {
        const BcmIoctlDone *done = (const BcmIoctlDone *)message;
        UInt32 slot = request - kControlIDBase;
        bool valid = request >= kControlIDBase && slot < kControlSlots;
        size_t length = OSSwapLittleToHostInt16(done->responseLength);

        if (fIoctlBusy && !fIoctlDone && OSSwapLittleToHostInt16(done->transaction) == fTransaction) {
            if (length > kControlSlotSize || !valid)
                length = valid ? kControlSlotSize : 0;
            if (length != 0)
                memcpy(fIoctlStage, fControlBuffers.bytes + (size_t)slot * kControlSlotSize, length);
            fIoctlLength = (UInt16)length;
            fIoctlStatus = (SInt16)OSSwapLittleToHostInt16(done->completion.status);
            fIoctlDone = true;
            wakeup(&fIoctlDone);
        }
        if (valid)
            postControlBuffer(slot);
        break;
    }
    case kBcmMsgEvent: {
        const BcmEventDone *event = (const BcmEventDone *)message;
        UInt32 slot = request - kControlIDBase;
        size_t length = OSSwapLittleToHostInt16(event->length);

        if (request < kControlIDBase || slot >= kControlSlots)
            break;
        if (fWifi != NULL && length != 0 && fRxDataOffset + length <= kControlSlotSize) {
            mbuf_t m = copyPacket(fControlBuffers.bytes + (size_t)slot * kControlSlotSize + fRxDataOffset, length);
            fStatEvents++;
            if (m != NULL)
                bcm_wifi_event(fWifi, m);
        }
        postControlBuffer(slot);
        break;
    }
    case kBcmMsgRxDone: {
        const BcmRxDone *rx = (const BcmRxDone *)message;
        size_t offset = OSSwapLittleToHostInt16(rx->dataOffset);
        size_t length = OSSwapLittleToHostInt16(rx->dataLength);

        UInt32 slot = request - 1;

        if (request == 0 || slot >= kRxSlots)
            break;
        if (offset == 0)
            offset = fRxDataOffset;
        if (fWifi != NULL && length != 0 && offset + length <= kPacketSlotSize) {
            mbuf_t m = copyPacket(fRxBuffers.bytes + (size_t)slot * kPacketSlotSize + offset, length);
            fStatRx++;
            if (m != NULL)
                bcm_wifi_frame(fWifi, m);
        }
        postRxBuffer(slot);
        break;
    }
    case kBcmMsgTxStatus:
        fStatTxDone++;
        if (request >= 1 && request <= kTxSlots)
            finishTransmit(request - 1);
        break;
    case kBcmMsgFlowCreateDone: {
        const BcmCompletion *done = (const BcmCompletion *)message;
        flowCreated(OSSwapLittleToHostInt16(done->flowRing), OSSwapLittleToHostInt16(done->status));
        break;
    }
    case kBcmMsgFlowDeleteDone: {
        const BcmCompletion *done = (const BcmCompletion *)message;
        flowDeleted(OSSwapLittleToHostInt16(done->flowRing), OSSwapLittleToHostInt16(done->status));
        break;
    }
    case kBcmMsgDeviceMailbox: {
        const BcmDeviceMailbox *mailbox = (const BcmDeviceMailbox *)message;
        handleMailboxData(OSSwapLittleToHostInt32(mailbox->data));
        break;
    }
    case kBcmMsgGeneralStatus:
    case kBcmMsgRingStatus: {
        const BcmCompletion *done = (const BcmCompletion *)message;
        IOLog("NygBroadcomFullMAC: status message %u, status %u, ring %u\n", header->type,
            OSSwapLittleToHostInt16(done->status), OSSwapLittleToHostInt16(done->flowRing));
        break;
    }
    case kBcmMsgIoctlAck:
        break;
    default:
        IOLog("NygBroadcomFullMAC: unexpected message %u\n", header->type);
        break;
    }
}

bool NygBroadcomFullMAC::postControlBuffer(UInt32 slot)
{
    BcmControlBufferPost *post = (BcmControlBufferPost *)reserve(&fControlSubmit);

    if (post == NULL) {
        fControlUnposted[slot] = true;
        return false;
    }
    UInt64 address = fControlBuffers.address + (UInt64)slot * kControlSlotSize;
    post->header.type = fControlType[slot];
    post->header.requestID = OSSwapHostToLittleInt32(kControlIDBase + slot);
    post->length = OSSwapHostToLittleInt16(kControlSlotSize);
    post->buffer.low = low32(address);
    post->buffer.high = high32(address);
    commit(&fControlSubmit);
    fControlUnposted[slot] = false;
    return true;
}

bool NygBroadcomFullMAC::postRxBuffer(UInt32 slot)
{
    BcmRxBufferPost *post = (BcmRxBufferPost *)reserve(&fRxPostSubmit);

    if (post == NULL) {
        fRxUnposted[slot] = true;
        return false;
    }
    UInt64 address = fRxBuffers.address + (UInt64)slot * kPacketSlotSize;
    post->header.type = kBcmMsgRxBufferPost;
    post->header.requestID = OSSwapHostToLittleInt32(slot + 1);
    post->dataLength = OSSwapHostToLittleInt16(kPacketSlotSize);
    post->data.low = low32(address);
    post->data.high = high32(address);
    commit(&fRxPostSubmit);
    fRxUnposted[slot] = false;
    return true;
}

void NygBroadcomFullMAC::postRxBuffers(void)
{
    for (UInt32 slot = 0; slot < fMaxRxPost; slot++)
        postRxBuffer(slot);
}

void NygBroadcomFullMAC::repostBuffers(void)
{
    for (UInt32 slot = 0; slot < kControlSlots; slot++) {
        if (fControlUnposted[slot] && !postControlBuffer(slot))
            return;
    }
    for (UInt32 slot = 0; slot < fMaxRxPost; slot++) {
        if (fRxUnposted[slot] && !postRxBuffer(slot))
            return;
    }
}

int NygBroadcomFullMAC::command(UInt32 command, void *buffer, size_t length, bool set)
{
    BcmIoctlRequest *request;
    size_t input = length < kIoctlRequestSize ? length : kIoctlRequestSize;
    size_t output = length < kControlSlotSize ? length : kControlSlotSize;
    UInt64 deadline;
    int error = 0;

    if (fInterruptLoop != NULL && fInterruptLoop->onThread())
        return EDEADLK;
    pd80211_lock();
    while (fIoctlBusy)
        tsleep_nsec(&fIoctlBusy, 0, "bcmioctl", 0xffffffffffffffffULL);
    if (!fRingsUp || fFirmwareHalted) {
        pd80211_unlock();
        return ENXIO;
    }
    request = (BcmIoctlRequest *)reserve(&fControlSubmit);
    if (request == NULL) {
        pd80211_unlock();
        return EBUSY;
    }
    fIoctlBusy = true;
    bzero(fIoctlRequest.bytes, fIoctlRequest.size);
    if (buffer != NULL && input != 0)
        memcpy(fIoctlRequest.bytes, buffer, input);
    fTransaction++;
    fIoctlDone = false;
    fIoctlLength = 0;
    fIoctlStatus = 0;
    request->header.type = kBcmMsgIoctl;
    request->header.requestID = OSSwapHostToLittleInt32(kIoctlRequestID);
    request->command = OSSwapHostToLittleInt32(command);
    request->transaction = OSSwapHostToLittleInt16(fTransaction);
    request->inputLength = OSSwapHostToLittleInt16((UInt16)input);
    request->outputLength = OSSwapHostToLittleInt16((UInt16)output);
    request->buffer.low = low32(fIoctlRequest.address);
    request->buffer.high = high32(fIoctlRequest.address);
    commit(&fControlSubmit);

    deadline = uptimeNanoseconds() + kIoctlTimeoutSeconds * kSecond;
    while (!fIoctlDone) {
        UInt64 now = uptimeNanoseconds();

        if (now >= deadline)
            break;
        tsleep_nsec(&fIoctlDone, 0, "bcmioctl", deadline - now);
    }
    if (!fIoctlDone) {
        IOLog("NygBroadcomFullMAC: command %u timed out\n", command);
        dumpConsole();
        fTransaction++;
        error = ETIMEDOUT;
    } else if (fFirmwareHalted) {
        error = ENXIO;
    } else if (fIoctlStatus < 0) {
        error = EIO;
    } else if (!set && buffer != NULL) {
        size_t copied = fIoctlLength < length ? fIoctlLength : length;
        memcpy(buffer, fIoctlStage, copied);
    }
    fIoctlBusy = false;
    wakeup(&fIoctlBusy);
    pd80211_unlock();
    return error;
}

bool NygBroadcomFullMAC::transmitReady(void)
{
    if (!fRingsUp || fFirmwareHalted)
        return false;
    if (fTxInFlight < kTxSlots - 1 && (fFlows[0].state == kFlowOpen || fFlows[0].state == kFlowClosed))
        return true;
    fTxBlocked = true;
    return false;
}

static bool isEapol(mbuf_t m)
{
    UInt8 header[14];

    if (mbuf_copydata(m, 0, sizeof(header), header) != 0)
        return false;
    return header[12] == 0x88 && header[13] == 0x8e;
}

void NygBroadcomFullMAC::dropEapol(bool eapol)
{
    if (eapol && fEapolPending > 0 && --fEapolPending == 0)
        wakeup(&fEapolPending);
}

int NygBroadcomFullMAC::transmit(mbuf_t m, int priority)
{
    static const UInt8 fifoForPriority[8] = { 0, 1, 1, 0, 2, 2, 3, 3 };
    FlowRing *flow = &fFlows[fifoForPriority[priority & 7]];
    size_t length = mbuf_pkthdr_len(m);
    bool eapol;

    if (length < 14 || length - 14 > kPacketSlotSize || !fRingsUp) {
        mbuf_freem(m);
        return EINVAL;
    }
    eapol = isEapol(m);
    if (eapol)
        fEapolPending++;
    switch (flow->state) {
    case kFlowOpen:
        return postTransmit(flow, m, priority, eapol);
    case kFlowClosed:
        openFlowRing(flow->fifo, m, priority, eapol);
        return 0;
    default:
        mbuf_freem(m);
        dropEapol(eapol);
        return EBUSY;
    }
}

int NygBroadcomFullMAC::postTransmit(FlowRing *flow, mbuf_t m, int priority, bool eapol)
{
    size_t length = mbuf_pkthdr_len(m);
    UInt32 slot = kTxSlots;
    BcmTxPost *post;

    for (UInt32 i = 0; i < kTxSlots; i++) {
        UInt32 candidate = (fTxNext + i) % kTxSlots;
        if (!fTxBusy[candidate]) {
            slot = candidate;
            break;
        }
    }
    post = slot < kTxSlots ? (BcmTxPost *)reserve(&flow->ring) : NULL;
    if (post == NULL) {
        fTxBlocked = true;
        mbuf_freem(m);
        dropEapol(eapol);
        return ENOBUFS;
    }
    UInt64 address = fTxBuffers.address + (UInt64)slot * kPacketSlotSize;
    mbuf_copydata(m, 0, sizeof(post->ethernetHeader), post->ethernetHeader);
    mbuf_copydata(m, sizeof(post->ethernetHeader), length - sizeof(post->ethernetHeader),
        fTxBuffers.bytes + (size_t)slot * kPacketSlotSize);
    mbuf_freem(m);
    post->header.type = kBcmMsgTxPost;
    post->header.requestID = OSSwapHostToLittleInt32(slot + 1);
    post->flags = (UInt8)(kBcmTxFlag8023 | ((priority & 7) << kBcmTxPriorityShift));
    post->segments = 1;
    post->data.low = low32(address);
    post->data.high = high32(address);
    post->dataLength = OSSwapHostToLittleInt16((UInt16)(length - sizeof(post->ethernetHeader)));
    fTxBusy[slot] = true;
    fTxEapol[slot] = eapol;
    fTxInFlight++;
    fTxNext = (slot + 1) % kTxSlots;
    fStatTxPosted++;
    commit(&flow->ring);
    return 0;
}

void NygBroadcomFullMAC::finishTransmit(UInt32 slot)
{
    if (!fTxBusy[slot])
        return;
    fTxBusy[slot] = false;
    fTxInFlight--;
    dropEapol(fTxEapol[slot]);
    fTxEapol[slot] = false;
    if (fTxBlocked) {
        fTxBlocked = false;
        if (fWifi != NULL)
            bcm_wifi_tx_restart(fWifi);
    }
}

void NygBroadcomFullMAC::openFlowRing(UInt32 index, mbuf_t m, int priority, bool eapol)
{
    FlowRing *flow = &fFlows[index];
    BcmFlowCreate *create = (BcmFlowCreate *)reserve(&fControlSubmit);
    UInt8 header[14];

    if (create == NULL || mbuf_copydata(m, 0, sizeof(header), header) != 0) {
        if (create != NULL)
            cancel(&fControlSubmit);
        mbuf_freem(m);
        dropEapol(eapol);
        return;
    }
    bzero(flow->ring.area.bytes, flow->ring.area.size);
    flow->ring.writePointer = 0;
    flow->ring.readPointer = 0;
    writeIndex(flow->ring.writeIndex, 0);
    if (fIndexInHost)
        writeIndex(flow->ring.readIndex, 0);

    create->header.type = kBcmMsgFlowCreate;
    create->header.requestID = OSSwapHostToLittleInt32(index);
    memcpy(create->destination, header, 6);
    memcpy(create->source, header + 6, 6);
    create->tid = (UInt8)index;
    create->flowRing = OSSwapHostToLittleInt16((UInt16)(index + 2));
    create->maxItems = OSSwapHostToLittleInt16(kFlowRingItems);
    create->itemSize = OSSwapHostToLittleInt16(kFlowRingItemSize);
    create->ring.low = low32(flow->ring.area.address);
    create->ring.high = high32(flow->ring.area.address);
    flow->state = kFlowOpening;
    flow->pending = m;
    flow->pendingPriority = priority;
    fPendingEapol[index] = eapol;
    commit(&fControlSubmit);
}

void NygBroadcomFullMAC::flowCreated(UInt16 id, UInt16 status)
{
    UInt32 index = id - 2u;
    FlowRing *flow;
    mbuf_t m;

    if (id < 2 || index >= kFlowRings || fFlows[index].state != kFlowOpening)
        return;
    flow = &fFlows[index];
    m = flow->pending;
    flow->pending = NULL;
    if (status != 0) {
        IOLog("NygBroadcomFullMAC: flow ring %u not created: %u\n", id, status);
        flow->state = kFlowClosed;
        if (m != NULL) {
            mbuf_freem(m);
            dropEapol(fPendingEapol[index]);
        }
    } else {
        flow->state = kFlowOpen;
        if (m != NULL)
            postTransmit(flow, m, flow->pendingPriority, fPendingEapol[index]);
    }
    fPendingEapol[index] = false;
    if (fWifi != NULL)
        bcm_wifi_tx_restart(fWifi);
}

void NygBroadcomFullMAC::flowDeleted(UInt16 id, UInt16 status)
{
    UInt32 index = id - 2u;

    if (id < 2 || index >= kFlowRings || fFlows[index].state != kFlowClosing)
        return;
    fFlows[index].state = kFlowClosed;
    wakeup(&fFlows[index].state);
    if (fTxBlocked && fWifi != NULL) {
        fTxBlocked = false;
        bcm_wifi_tx_restart(fWifi);
    }
}

void NygBroadcomFullMAC::closeFlowRings(void)
{
    UInt64 deadline;

    pd80211_lock();
    for (UInt32 i = 0; i < kFlowRings; i++) {
        FlowRing *flow = &fFlows[i];

        if (flow->state != kFlowOpen || !fRingsUp)
            continue;
        BcmFlowDelete *remove = (BcmFlowDelete *)reserve(&fControlSubmit);
        if (remove == NULL)
            continue;
        remove->header.type = kBcmMsgFlowDelete;
        remove->header.requestID = OSSwapHostToLittleInt32(i);
        remove->flowRing = OSSwapHostToLittleInt16((UInt16)(i + 2));
        flow->state = kFlowClosing;
        commit(&fControlSubmit);
    }
    deadline = uptimeNanoseconds() + kSecond;
    for (UInt32 i = 0; i < kFlowRings; i++) {
        FlowRing *flow = &fFlows[i];

        while (flow->state == kFlowClosing && !(fInterruptLoop != NULL && fInterruptLoop->onThread())) {
            UInt64 now = uptimeNanoseconds();
            if (now >= deadline)
                break;
            tsleep_nsec(&flow->state, 0, "bcmflow", deadline - now);
        }
        if (flow->pending != NULL) {
            mbuf_freem(flow->pending);
            flow->pending = NULL;
        }
        fPendingEapol[i] = false;
        flow->state = kFlowClosed;
    }
    for (UInt32 slot = 0; slot < kTxSlots; slot++) {
        fTxBusy[slot] = false;
        fTxEapol[slot] = false;
    }
    fTxInFlight = 0;
    fTxBlocked = false;
    fEapolPending = 0;
    wakeup(&fEapolPending);
    pd80211_unlock();
}

void NygBroadcomFullMAC::waitForEapol(void)
{
    UInt64 deadline;

    pd80211_lock();
    deadline = uptimeNanoseconds() + kEapolWaitMilliseconds * kMillisecond;
    while (fEapolPending > 0) {
        UInt64 now = uptimeNanoseconds();
        if (now >= deadline) {
            IOLog("NygBroadcomFullMAC: %u handshake frames still unsent\n", fEapolPending);
            break;
        }
        tsleep_nsec(&fEapolPending, 0, "bcmeapol", deadline - now);
    }
    pd80211_unlock();
}
