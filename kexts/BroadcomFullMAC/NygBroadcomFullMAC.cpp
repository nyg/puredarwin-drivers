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
#include <IOKit/IOTimerEventSource.h>
#include <kern/debug.h>
#include <libkern/OSByteOrder.h>
#include <pexpert/pexpert.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/vnode.h>

#include "BroadcomProtocol.h"

extern "C" {
void pd80211_lock(void);
void pd80211_unlock(void);
vnode_t vfs_rootvnode(void);
thread_t current_thread(void);
}

#define super IO80211Controller
OSDefineMetaClassAndStructors(NygBroadcomFullMAC, IO80211Controller);

static const char *const kFirmwarePath = "/Library/Firmware/brcm/brcmfmac43602-pcie.bin";
static const char *const kNvramPath = "/Library/Firmware/brcm/brcmfmac43602-pcie.txt";
static const int kRootWaitSeconds = 90;
static const size_t kMaxFileSize = 4 * 1024 * 1024;
static const UInt64 kNanosecondsPerMillisecond = 1000000ULL;

static UInt64 uptimeNanoseconds(void)
{
    UInt64 now;

    absolutetime_to_nanoseconds(mach_absolute_time(), &now);
    return now;
}

bool NygBroadcomFullMAC::start(IOService *provider)
{
    int enabled = 1;

    if (!PE_parse_boot_argn("nygbcmdebug", &fDebug, sizeof(fDebug)))
        fDebug = 0;
    if (PE_parse_boot_argn("nygbcm", &enabled, sizeof(enabled)) && enabled == 0) {
        IOLog("NygBroadcomFullMAC: off by boot-arg\n");
        return false;
    }
    fPCI = OSDynamicCast(IOPCIDevice, provider);
    if (fPCI == NULL || !super::start(provider))
        return false;
    if (!fPCI->open(this)) {
        IOLog("NygBroadcomFullMAC: cannot open the PCI device\n");
        super::stop(provider);
        return false;
    }
    fPCI->setMemoryEnable(true);
    fPCI->setBusMasterEnable(true);

    fRegisterMap = fPCI->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0, kIOMapInhibitCache);
    fTCMMap = fPCI->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress2, kIOMapInhibitCache);
    if (fRegisterMap == NULL || fTCMMap == NULL || fRegisterMap->getLength() < 0x3000) {
        IOLog("NygBroadcomFullMAC: cannot map the BARs\n");
        tearDown();
        super::stop(provider);
        return false;
    }
    fRegisters = (volatile UInt8 *)fRegisterMap->getVirtualAddress();
    fTCM = (volatile UInt8 *)fTCMMap->getVirtualAddress();
    fTCMSize = (size_t)fTCMMap->getLength();
    IOLog("NygBroadcomFullMAC: pci %04x:%04x, registers %llu bytes, TCM %llu bytes\n",
        fPCI->configRead16(kIOPCIConfigVendorID), fPCI->configRead16(kIOPCIConfigDeviceID),
        (unsigned long long)fRegisterMap->getLength(), (unsigned long long)fTCMSize);

    if (!waitForRoot()) {
        IOLog("NygBroadcomFullMAC: no root file system for the firmware\n");
        tearDown();
        super::stop(provider);
        return false;
    }
    if (!bringUp()) {
        tearDown();
        super::stop(provider);
        return false;
    }

    fWifi = bcm_wifi_attach(this);
    if (fWifi == NULL) {
        IOLog("NygBroadcomFullMAC: the 802.11 side did not attach\n");
        tearDown();
        super::stop(provider);
        return false;
    }
    if (!attach80211(bcm_wifi_ic(fWifi))) {
        IOLog("NygBroadcomFullMAC: no network interface\n");
        detachWifi();
        tearDown();
        super::stop(provider);
        return false;
    }
    if (fDebug != 0 && !setUpWatchdog())
        IOLog("NygBroadcomFullMAC: no stall watchdog\n");
    registerService();
    return true;
}

void NygBroadcomFullMAC::stop(IOService *provider)
{
    detach80211();
    detachWifi();
    tearDown();
    super::stop(provider);
}

void NygBroadcomFullMAC::detachWifi(void)
{
    struct bcm_wifi *wifi = fWifi;

    if (wifi == NULL)
        return;
    bcm_wifi_stop(wifi);
    pd80211_lock();
    fWifi = NULL;
    pd80211_unlock();
    bcm_wifi_detach(wifi);
}

void NygBroadcomFullMAC::free()
{
    OSSafeReleaseNULL(fControlLoop);
    super::free();
}

bool NygBroadcomFullMAC::createWorkLoop()
{
    if (fControlLoop == NULL)
        fControlLoop = IOWorkLoop::workLoop();
    return fControlLoop != NULL;
}

IOWorkLoop *NygBroadcomFullMAC::getWorkLoop() const
{
    return fControlLoop != NULL ? fControlLoop : super::getWorkLoop();
}

IOReturn NygBroadcomFullMAC::enable(IONetworkInterface *interface)
{
    UInt64 start = uptimeNanoseconds();
    IOReturn result;

    mark(BCM_SITE_ENABLE, BCM_BUSY);
    result = super::enable(interface);
    mark(BCM_SITE_ENABLE, BCM_IDLE);
    if (fDebug != 0)
        IOLog("NygBroadcomFullMAC: enable took %llu ms: 0x%x\n",
            (uptimeNanoseconds() - start) / kNanosecondsPerMillisecond, result);
    return result;
}

IOReturn NygBroadcomFullMAC::disable(IONetworkInterface *interface)
{
    UInt64 start = uptimeNanoseconds();
    IOReturn result;

    mark(BCM_SITE_ENABLE, BCM_BUSY);
    result = super::disable(interface);
    mark(BCM_SITE_ENABLE, BCM_IDLE);
    if (fDebug != 0)
        IOLog("NygBroadcomFullMAC: disable took %llu ms: 0x%x\n",
            (uptimeNanoseconds() - start) / kNanosecondsPerMillisecond, result);
    return result;
}

UInt32 NygBroadcomFullMAC::outputPacket(mbuf_t m, void *param)
{
    UInt32 result;

    mark(BCM_SITE_OUTPUT, BCM_WAITING);
    result = super::outputPacket(m, param);
    mark(BCM_SITE_OUTPUT, BCM_IDLE);
    return result;
}

bool NygBroadcomFullMAC::setLinkStatus(UInt32 status, const IONetworkMedium *activeMedium, UInt64 speed, OSData *data)
{
    UInt64 start = uptimeNanoseconds();
    bool result;

    mark(BCM_SITE_LINK, BCM_BUSY);
    result = super::setLinkStatus(status, activeMedium, speed, data);
    mark(BCM_SITE_LINK, BCM_IDLE);
    if (fDebug != 0)
        IOLog("NygBroadcomFullMAC: link status 0x%x took %llu ms\n", status,
            (uptimeNanoseconds() - start) / kNanosecondsPerMillisecond);
    return result;
}

SInt32 NygBroadcomFullMAC::apple80211Request(bool set, int type, int value, void *data, uint32_t *len)
{
    UInt64 start = uptimeNanoseconds();
    UInt64 elapsed;
    SInt32 result;

    mark(BCM_SITE_REQUEST, BCM_BUSY);
    result = super::apple80211Request(set, type, value, data, len);
    mark(BCM_SITE_REQUEST, BCM_IDLE);
    elapsed = (uptimeNanoseconds() - start) / kNanosecondsPerMillisecond;
    if (fDebug != 0 && (set || elapsed >= 100))
        IOLog("NygBroadcomFullMAC: apple80211 %s %d took %llu ms: %d\n", set ? "set" : "get", type, elapsed, result);
    return result;
}

void NygBroadcomFullMAC::mark(int site, int phase)
{
    Site *entry;

    if (fDebug == 0 || site < 0 || site >= BCM_SITE_COUNT)
        return;
    entry = &fSites[site];
    entry->phase = BCM_IDLE;
    entry->reported = false;
    entry->thread = phase != BCM_IDLE ? (void *)current_thread() : NULL;
    entry->since = phase != BCM_IDLE ? uptimeNanoseconds() : 0;
    entry->phase = phase;
}

bool NygBroadcomFullMAC::setUpWatchdog(void)
{
    fWatchLoop = IOWorkLoop::workLoop();
    if (fWatchLoop == NULL)
        return false;
    fWatchTimer = IOTimerEventSource::timerEventSource(this, watchTimerFired);
    if (fWatchTimer == NULL || fWatchLoop->addEventSource(fWatchTimer) != kIOReturnSuccess) {
        OSSafeReleaseNULL(fWatchTimer);
        OSSafeReleaseNULL(fWatchLoop);
        return false;
    }
    fWatchTimer->setTimeoutMS(kWatchMilliseconds);
    IOLog("NygBroadcomFullMAC: stall watchdog on, level %d\n", fDebug);
    return true;
}

void NygBroadcomFullMAC::watchTimerFired(OSObject *owner, IOTimerEventSource *sender)
{
    ((NygBroadcomFullMAC *)owner)->checkStalls();
    sender->setTimeoutMS(kWatchMilliseconds);
}

void NygBroadcomFullMAC::checkStalls(void)
{
    static const char *const names[BCM_SITE_COUNT] = {
        "interrupt", "command", "flow rings", "output", "enable", "link status", "apple80211 request", "ioctl", "events",
    };
    char summary[384];
    size_t used = 0;
    UInt64 now = uptimeNanoseconds(), worst = 0;

    summary[0] = '\0';
    for (int i = 0; i < BCM_SITE_COUNT; i++) {
        Site *entry = &fSites[i];
        int phase = entry->phase;
        UInt64 since = entry->since;

        if (phase == BCM_IDLE || since == 0 || now <= since)
            continue;
        UInt64 elapsed = (now - since) / kNanosecondsPerMillisecond;
        const char *what = phase == BCM_WAITING ? "waiting" : "busy";

        if (elapsed < kStallReportMilliseconds)
            continue;
        if (!entry->reported) {
            entry->reported = true;
            IOLog("NygBroadcomFullMAC: %s %s for %llu ms on thread %p\n", names[i], what, elapsed, entry->thread);
        }
        if (used + 1 < sizeof(summary)) {
            int n = snprintf(summary + used, sizeof(summary) - used, "%s%s %s %llu ms on %p", used != 0 ? ", " : "",
                names[i], what, elapsed, entry->thread);
            if (n > 0)
                used = used + (size_t)n < sizeof(summary) ? used + (size_t)n : sizeof(summary) - 1;
        }
        if (elapsed > worst)
            worst = elapsed;
    }
    if (fDebug >= 2 && worst >= kStallPanicMilliseconds)
        panic("NygBroadcomFullMAC: stalled: %s", summary);
    if (++fWatchTicks % (1000 / kWatchMilliseconds) == 0)
        IOLog("NygBroadcomFullMAC: tick %u: %llu interrupts, tx %llu posted %llu done %u in flight, rx %llu, events %llu\n",
            fWatchTicks, fStatInterrupts, fStatTxPosted, fStatTxDone, fTxInFlight, fStatRx, fStatEvents);
}

const OSString *NygBroadcomFullMAC::newVendorString() const
{
    return OSString::withCString("Broadcom");
}

const OSString *NygBroadcomFullMAC::newModelString() const
{
    return OSString::withCString("BCM43602 802.11ac");
}

static bool rootMounted(void)
{
    vnode_t root = vfs_rootvnode();

    if (root == NULLVP)
        return false;
    vnode_put(root);
    return true;
}

bool NygBroadcomFullMAC::waitForRoot(void)
{
    for (int i = 0; i < kRootWaitSeconds * 10 && !rootMounted(); i++)
        IOSleep(100);
    return rootMounted();
}

bool NygBroadcomFullMAC::loadFile(const char *path, UInt8 **bytes, size_t *size)
{
    vfs_context_t context = vfs_context_create(NULL);
    vnode_t vnode = NULLVP;
    struct vnode_attr attributes;
    UInt8 *buffer = NULL;
    size_t length = 0;
    int residual = 0;
    int error = vnode_open(path, FREAD, 0, 0, &vnode, context);

    if (error == 0) {
        VATTR_INIT(&attributes);
        VATTR_WANTED(&attributes, va_data_size);
        error = vnode_getattr(vnode, &attributes, context);
        if (error == 0 && (attributes.va_data_size == 0 || attributes.va_data_size > kMaxFileSize))
            error = EFBIG;
        if (error == 0) {
            length = (size_t)attributes.va_data_size;
            buffer = (UInt8 *)IOMalloc(length);
            if (buffer == NULL)
                error = ENOMEM;
        }
        if (error == 0) {
            error = vn_rdwr(UIO_READ, vnode, (caddr_t)buffer, (int)length, 0, UIO_SYSSPACE, 0,
                vfs_context_ucred(context), &residual, vfs_context_proc(context));
            if (error == 0 && residual != 0)
                error = EIO;
        }
        vnode_close(vnode, FREAD, context);
    }
    vfs_context_rele(context);
    if (error != 0) {
        if (buffer != NULL)
            IOFree(buffer, length);
        IOLog("NygBroadcomFullMAC: cannot read %s: %d\n", path, error);
        return false;
    }
    *bytes = buffer;
    *size = length;
    return true;
}

UInt8 *NygBroadcomFullMAC::convertNvram(const UInt8 *text, size_t size, size_t *length, size_t *capacity)
{
    UInt8 *out;

    *capacity = size + 16;
    out = (UInt8 *)IOMallocZero(*capacity);
    size_t used = 0;

    if (out == NULL)
        return NULL;
    for (size_t start = 0; start < size;) {
        size_t end = start;
        while (end < size && text[end] != '\n')
            end++;
        size_t first = start, last = end;
        while (first < last && (text[first] == ' ' || text[first] == '\t'))
            first++;
        while (last > first && (text[last - 1] == '\r' || text[last - 1] == ' ' || text[last - 1] == '\t'))
            last--;
        if (last > first && text[first] != '#') {
            memcpy(out + used, text + first, last - first);
            used += last - first;
            out[used++] = '\0';
        }
        start = end + 1;
    }
    used = (used + 1 + 3) & ~(size_t)3;
    UInt32 words = (UInt32)(used / 4) & 0xffff;
    UInt32 token = OSSwapHostToLittleInt32(words | (~words << 16));
    memcpy(out + used, &token, sizeof(token));
    used += sizeof(token);
    *length = used;
    return out;
}

bool NygBroadcomFullMAC::bringUp(void)
{
    UInt8 *firmware = NULL, *nvramText = NULL, *nvram = NULL;
    size_t firmwareSize = 0, nvramTextSize = 0, nvramLength = 0, nvramCapacity = 0;
    bool ok = false;

    if (!attachChip())
        return false;
    if (!loadFile(kFirmwarePath, &firmware, &firmwareSize))
        return false;
    if (loadFile(kNvramPath, &nvramText, &nvramTextSize)) {
        nvram = convertNvram(nvramText, nvramTextSize, &nvramLength, &nvramCapacity);
        IOFree(nvramText, nvramTextSize);
    } else {
        IOLog("NygBroadcomFullMAC: no NVRAM file, the firmware runs on its defaults\n");
    }

    if (firmwareSize >= kBcmFirmwareRamSizeOffset + 8) {
        UInt32 magic, size;
        memcpy(&magic, firmware + kBcmFirmwareRamSizeOffset, 4);
        memcpy(&size, firmware + kBcmFirmwareRamSizeOffset + 4, 4);
        if (OSSwapLittleToHostInt32(magic) == kBcmFirmwareRamSizeMagic) {
            fRamSize = OSSwapLittleToHostInt32(size);
            IOLog("NygBroadcomFullMAC: firmware sets the RAM size to %u\n", fRamSize);
        }
    }

    ok = downloadFirmware(firmware, firmwareSize, nvram, nvramLength);
    IOFree(firmware, firmwareSize);
    if (nvram != NULL)
        IOFree(nvram, nvramCapacity);
    if (!ok)
        return false;

    if (!setUpRings() || !setUpInterrupt())
        return false;

    pd80211_lock();
    fRingsUp = true;
    enableInterrupts(true);
    if (fSharedFlags & kBcmSharedHostReadyDoorbell)
        pcieWrite((fSharedFlags & kBcmSharedDAR) ? kBcmPCIe64HostToDevice1 : kBcmPCIe2HostToDevice1, 1);
    for (UInt32 slot = 0; slot < kControlSlots; slot++) {
        fControlType[slot] = slot < kIoctlSlots ? kBcmMsgIoctlBufferPost : kBcmMsgEventBufferPost;
        postControlBuffer(slot);
    }
    postRxBuffers();
    pd80211_unlock();
    IOLog("NygBroadcomFullMAC: firmware up, protocol version %u, %u flow rings\n", fSharedVersion, fMaxFlowRings);
    dumpConsole();
    return true;
}

void NygBroadcomFullMAC::tearDown(void)
{
    if (fRingsUp) {
        pd80211_lock();
        enableInterrupts(false);
        fRingsUp = false;
        pd80211_unlock();
    }
    if (fInterruptSource != NULL) {
        fInterruptSource->disable();
        fInterruptLoop->removeEventSource(fInterruptSource);
        OSSafeReleaseNULL(fInterruptSource);
    }
    if (fPollTimer != NULL) {
        fPollTimer->cancelTimeout();
        fInterruptLoop->removeEventSource(fPollTimer);
        OSSafeReleaseNULL(fPollTimer);
    }
    OSSafeReleaseNULL(fInterruptLoop);
    if (fWatchTimer != NULL) {
        fWatchTimer->cancelTimeout();
        fWatchLoop->removeEventSource(fWatchTimer);
        OSSafeReleaseNULL(fWatchTimer);
    }
    OSSafeReleaseNULL(fWatchLoop);
    if (fRegisters != NULL && fCoreCount != 0)
        haltProcessor();

    for (UInt32 i = 0; i < kFlowRings; i++) {
        if (fFlows[i].pending != NULL)
            mbuf_freem(fFlows[i].pending);
        fFlows[i].pending = NULL;
        release(&fFlows[i].ring.area);
    }
    release(&fControlSubmit.area);
    release(&fRxPostSubmit.area);
    release(&fControlComplete.area);
    release(&fTxComplete.area);
    release(&fRxComplete.area);
    release(&fIndexArea);
    release(&fScratch);
    release(&fRingUpdate);
    release(&fIoctlRequest);
    release(&fControlBuffers);
    release(&fRxBuffers);
    release(&fTxBuffers);
    if (fIoctlStage != NULL)
        IOFree(fIoctlStage, kControlSlotSize);
    fIoctlStage = NULL;

    fRegisters = NULL;
    fTCM = NULL;
    OSSafeReleaseNULL(fRegisterMap);
    OSSafeReleaseNULL(fTCMMap);
    if (fPCI != NULL && fPCI->isOpen(this))
        fPCI->close(this);
}

bool NygBroadcomFullMAC::setUpInterrupt(void)
{
    int index = -1;

    fInterruptLoop = IOWorkLoop::workLoop();
    if (fInterruptLoop == NULL)
        return false;
    for (int i = 0; index < 0; i++) {
        int type = 0;

        if (fPCI->getInterruptType(i, &type) != kIOReturnSuccess)
            break;
        if (type & kIOInterruptTypePCIMessaged)
            index = i;
    }
    IOLog("NygBroadcomFullMAC: %s interrupt\n", index >= 0 ? "MSI" : "legacy");
    if (index < 0)
        index = 0;
    fInterruptSource = IOInterruptEventSource::interruptEventSource(this, interruptOccurred, fPCI, index);
    if (fInterruptSource == NULL || fInterruptLoop->addEventSource(fInterruptSource) != kIOReturnSuccess) {
        OSSafeReleaseNULL(fInterruptSource);
        return false;
    }
    fPollTimer = IOTimerEventSource::timerEventSource(this, pollTimerFired);
    if (fPollTimer == NULL || fInterruptLoop->addEventSource(fPollTimer) != kIOReturnSuccess) {
        OSSafeReleaseNULL(fPollTimer);
        return false;
    }
    fInterruptSource->enable();
    fPollTimer->setTimeoutMS(kPollMilliseconds);
    return true;
}

void NygBroadcomFullMAC::interruptOccurred(OSObject *owner, IOInterruptEventSource *source, int count)
{
    NygBroadcomFullMAC *self = (NygBroadcomFullMAC *)owner;

    self->fInterrupts++;
    self->fStatInterrupts++;
    self->handleInterrupt();
}

void NygBroadcomFullMAC::pollTimerFired(OSObject *owner, IOTimerEventSource *sender)
{
    NygBroadcomFullMAC *self = (NygBroadcomFullMAC *)owner;

    self->handleInterrupt();
    if (self->fInterrupts != 0)
        return;
    if (!self->fPollReported && self->fRingsUp && self->fTransaction > 2) {
        self->fPollReported = true;
        IOLog("NygBroadcomFullMAC: no interrupt seen, the poll timer carries the rings\n");
    }
    sender->setTimeoutMS(kPollMilliseconds);
}

extern "C" {

int bcm_bus_command(void *bus, uint32_t command, void *buffer, size_t length, int set)
{
    NygBroadcomFullMAC *self = (NygBroadcomFullMAC *)bus;
    int error;

    self->mark(BCM_SITE_COMMAND, BCM_BUSY);
    error = self->command(command, buffer, length, set != 0);
    self->mark(BCM_SITE_COMMAND, BCM_IDLE);
    return error;
}

int bcm_bus_tx_ready(void *bus)
{
    return ((NygBroadcomFullMAC *)bus)->transmitReady();
}

int bcm_bus_transmit(void *bus, mbuf_t m, int priority)
{
    return ((NygBroadcomFullMAC *)bus)->transmit(m, priority);
}

void bcm_bus_close_flows(void *bus)
{
    NygBroadcomFullMAC *self = (NygBroadcomFullMAC *)bus;

    self->mark(BCM_SITE_FLOWS, BCM_BUSY);
    self->closeFlowRings();
    self->mark(BCM_SITE_FLOWS, BCM_IDLE);
}

void bcm_bus_wait_eapol(void *bus)
{
    ((NygBroadcomFullMAC *)bus)->waitForEapol();
}

void bcm_bus_mark(void *bus, int site, int phase)
{
    ((NygBroadcomFullMAC *)bus)->mark(site, phase);
}

}
