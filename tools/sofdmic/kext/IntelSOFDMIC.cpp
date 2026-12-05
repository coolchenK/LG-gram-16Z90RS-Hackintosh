// SPDX-License-Identifier: BSD-3-Clause
// IntelSOFDMIC.cpp — Pure-integer IOKit PCI/MMIO/DMA, IOAudioDevice, IOAudioEngine,
// Siri 'imic' selector, 500ms stall-recovery watchdog, and S0ix PM (v0.3.0).
//
// Compiled with -mno-sse -mno-sse2 -mno-mmx: ZERO floating-point/SSE instructions!

#include "IntelSOFDMIC.hpp"
#include <IOKit/pwr_mgt/RootDomain.h>
#include <pexpert/pexpert.h>

#define LOG(fmt, ...) IOLog("IntelSOFDMIC: " fmt "\n", ##__VA_ARGS__)

static uint64_t uptimeNowNs() {
    AbsoluteTime nowAbs{};
    uint64_t ns = 0;
    clock_get_uptime(&nowAbs);
    absolutetime_to_nanoseconds(nowAbs, &ns);
    return ns;
}

// ============================================================================
// DmaRing: Scatter-gather 4KB-aligned HDA DMA buffer + 128B-aligned BDL
// ============================================================================
bool DmaRing::alloc(uint32_t bytes, IODirection dir) {
    release();
    if (bytes == 0) return false;

    // Allocate 4KB physically contiguous BDL page below 4 GiB (guaranteed 128B aligned)
    bdlDesc = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task,
        kIODirectionInOut | kIOMemoryPhysicallyContiguous,
        4096u,
        0x00000000FFFFF000ULL);
    if (!bdlDesc) return false;
    if (bdlDesc->prepare(kIODirectionInOut) != kIOReturnSuccess) {
        release();
        return false;
    }
    bdlVirt = static_cast<IntelSOF::HdaBdle *>(bdlDesc->getBytesNoCopy());
    memset(bdlVirt, 0, 4096u);
    IOByteCount bdlSegLen = 0;
    bdlPhys = bdlDesc->getPhysicalSegment(0, &bdlSegLen, kIOMemoryMapperNone);
    if (!bdlPhys || bdlSegLen < 4096u) {
        release();
        return false;
    }

    // Allocate data buffer (page-aligned; scatter-gather works even for 705 KB FW!)
    const uint32_t allocBytes = (bytes + 4095u) & ~4095u;
    dataDesc = IOBufferMemoryDescriptor::withOptions(dir, allocBytes, 4096u);
    if (!dataDesc) {
        release();
        return false;
    }
    if (dataDesc->prepare(dir) != kIOReturnSuccess) {
        release();
        return false;
    }
    dataVirt = dataDesc->getBytesNoCopy();
    memset(dataVirt, 0, allocBytes);

    // Build BDL via IODMACommand (max segment = 4096B -> never crosses 4KB page boundary!)
    dataCmd = IODMACommand::withSpecification(
        kIODMACommandOutputHost64,
        64u,
        4096u,
        IODMACommand::kMapped,
        0u,
        1u);
    if (!dataCmd) {
        release();
        return false;
    }
    if (dataCmd->setMemoryDescriptor(dataDesc, true) != kIOReturnSuccess) {
        release();
        return false;
    }

    UInt64 offset = 0;
    uint32_t frag = 0;
    while (offset < bytes) {
        if (frag >= IntelSOF::kHdaBdlMaxEntries) {
            LOG("DmaRing: exceeded %u BDL entries for %u bytes", IntelSOF::kHdaBdlMaxEntries, bytes);
            release();
            return false;
        }
        IODMACommand::Segment64 seg{};
        UInt32 numSegs = 1;
        IOReturn kr = dataCmd->gen64IOVMSegments(&offset, &seg, &numSegs);
        if (kr != kIOReturnSuccess || numSegs != 1 || seg.fLength == 0) {
            LOG("DmaRing: gen64IOVMSegments failed kr=0x%x offset=%llu", kr, offset);
            release();
            return false;
        }
        // Clamp final segment to exact requested byte length (not padded page size)
        uint64_t segLen = seg.fLength;
        if (offset > bytes) {
            const uint64_t over = offset - bytes;
            if (over >= segLen) break;
            segLen -= over;
        }
        bdlVirt[frag].addrLow  = static_cast<uint32_t>(seg.fIOVMAddr & 0xFFFFFFFFULL);
        bdlVirt[frag].addrHigh = static_cast<uint32_t>(seg.fIOVMAddr >> 32);
        bdlVirt[frag].length   = static_cast<uint32_t>(segLen);
        bdlVirt[frag].ioc      = 0u; // ZERO interrupts!
        ++frag;
    }
    if (frag == 0) {
        release();
        return false;
    }

    // Intel HDA 1.0a spec requires at least 2 BDL entries (LVI >= 1)
    if (frag == 1 && bdlVirt[0].length >= 256u) {
        const uint32_t half = (bdlVirt[0].length / 2u) & ~127u;
        const uint32_t rem  = bdlVirt[0].length - half;
        const uint64_t addr1 = (static_cast<uint64_t>(bdlVirt[0].addrHigh) << 32) | bdlVirt[0].addrLow;
        const uint64_t addr2 = addr1 + half;
        bdlVirt[0].length   = half;
        bdlVirt[1].addrLow  = static_cast<uint32_t>(addr2 & 0xFFFFFFFFULL);
        bdlVirt[1].addrHigh = static_cast<uint32_t>(addr2 >> 32);
        bdlVirt[1].length   = rem;
        bdlVirt[1].ioc      = 0u;
        frag = 2;
    }

    numFrags = frag;
    byteSize = bytes;
    return true;
}

void DmaRing::release() {
    if (dataCmd) {
        dataCmd->clearMemoryDescriptor(true);
        dataCmd->release();
        dataCmd = nullptr;
    }
    if (dataDesc) {
        dataDesc->complete();
        dataDesc->release();
        dataDesc = nullptr;
    }
    if (bdlDesc) {
        bdlDesc->complete();
        bdlDesc->release();
        bdlDesc = nullptr;
    }
    dataVirt = nullptr;
    bdlVirt  = nullptr;
    bdlPhys  = 0;
    numFrags = 0;
    byteSize = 0;
}

// ============================================================================
// IntelSOFDMICEngine (IOAudioEngine: 48 kHz, 2ch, 32-bit, 'imic', RNNoise DSP)
// ============================================================================
OSDefineMetaClassAndStructors(IntelSOFDMICEngine, IOAudioEngine)

bool IntelSOFDMICEngine::init(OSDictionary *properties) {
    return super::init(properties);
}

void IntelSOFDMICEngine::free() {
    if (pollTimer_) {
        pollTimer_->cancelTimeout();
        if (auto *wl = getWorkLoop()) {
            wl->removeEventSource(pollTimer_);
        }
        pollTimer_->release();
        pollTimer_ = nullptr;
    }
    if (inputStream_) {
        inputStream_->release();
        inputStream_ = nullptr;
    }
    if (rnnoiseBuf_) {
        IOFree(rnnoiseBuf_, kRnnoiseDspBytes);
        rnnoiseBuf_ = nullptr;
    }
    if (nrLock_) {
        IOLockFree(nrLock_);
        nrLock_ = nullptr;
    }
    super::free();
}

bool IntelSOFDMICEngine::initHardware(IOService *provider) {
    if (!super::initHardware(provider)) return false;

    dev_ = OSDynamicCast(IntelSOFDMICDevice, provider);
    if (!dev_ || !dev_->captureBufferVirt() || dev_->captureBufferBytes() != kCaptureBufBytes) {
        LOG("Engine: invalid parent device or capture buffer");
        return false;
    }

    nrLock_     = IOLockAlloc();
    rnnoiseBuf_ = IOMalloc(kRnnoiseDspBytes);
    if (!nrLock_ || !rnnoiseBuf_) {
        LOG("Engine: failed to allocate RNNoise lock/state (%zu B)", kRnnoiseDspBytes);
        return false;
    }
    // Zero-initialized only; actual RNNoise float init runs lazily in convertInputSamples()
    // on coreaudiod's FPU-enabled thread!
    memset(rnnoiseBuf_, 0, kRnnoiseDspBytes);
    telemetry_.speechDbTenths  = -990;
    telemetry_.blocksProcessed = 0;
    telemetry_.skipCount       = 0;
    telemetry_.limHits         = 0;
    telemetry_.gateCuts        = 0;

    setDescription("DevShortNameIMic");

    if (OSDictionary *descDict = OSDictionary::withCapacity(2)) {
        if (OSNumber *numMics = OSNumber::withNumber(1ULL, 32)) {
            descDict->setObject("num-internal-mics", numMics);
            numMics->release();
        }
        setProperty("IOAudioEngineDeviceDescription", descDict);
        descDict->release();
    }

    IOAudioSampleRate initialRate{};
    initialRate.whole    = kSampleRate;
    initialRate.fraction = 0;
    setSampleRate(&initialRate);

    setNumSampleFramesPerBuffer(kNumFrames);
    setSampleOffset(kSampleOffset);
    setInputSampleOffset(kSampleOffset);
    setInputSampleLatency(kInputLatency);
    setProperty(kIOAudioEngineDisableClockBoundsCheck, kOSBooleanTrue);

    inputStream_ = new IOAudioStream;
    if (!inputStream_ || !inputStream_->initWithAudioEngine(this, kIOAudioStreamDirectionInput, 1, "DMIC Input")) {
        LOG("Engine: failed to create IOAudioStream");
        return false;
    }

    inputStream_->setTerminalType(INPUT_MICROPHONE);
    // Point IOAudioStream directly at the 128 KiB DMA ring; convertInputSamples()
    // runs RNNoise into its own deduplicated output ring on coreaudiod's thread.
    inputStream_->setSampleBuffer(dev_->captureBufferVirt(), kCaptureBufBytes);

    IOAudioStreamFormat fmt{};
    fmt.fNumChannels           = kNumChannels;
    fmt.fSampleFormat          = kIOAudioStreamSampleFormatLinearPCM;
    fmt.fNumericRepresentation = kIOAudioStreamNumericRepresentationSignedInt;
    fmt.fBitDepth              = kBitDepth;
    fmt.fBitWidth              = kBitDepth;
    fmt.fAlignment             = kIOAudioStreamAlignmentHighByte;
    fmt.fByteOrder             = kIOAudioStreamByteOrderLittleEndian;
    fmt.fIsMixable             = true;
    fmt.fDriverTag             = 0;

    inputStream_->addAvailableFormat(&fmt, &initialRate, &initialRate);
    inputStream_->setFormat(&fmt, false);
    addAudioStream(inputStream_);

    // Input volume control (0..36 -> +6 dB .. +42 dB effective gain; default step 24 = +30 dB)
    IOAudioLevelControl *volCtrl = IOAudioLevelControl::createVolumeControl(
        24, 0, 36,
        static_cast<IOFixed>(static_cast<uint32_t>(-6) << 16),
        static_cast<IOFixed>(30u << 16),
        kIOAudioControlChannelIDAll,
        kIOAudioControlChannelNameAll,
        0,
        kIOAudioControlUsageInput);
    if (volCtrl) {
        volCtrl->setValueChangeHandler(gainChanged, this);
        addDefaultAudioControl(volCtrl);
        volCtrl->release();
    }

    IOAudioToggleControl *muteCtrl = IOAudioToggleControl::createMuteControl(
        false,
        kIOAudioControlChannelIDAll,
        kIOAudioControlChannelNameAll,
        0,
        kIOAudioControlUsageInput);
    if (muteCtrl) {
        muteCtrl->setValueChangeHandler(muteChanged, this);
        addDefaultAudioControl(muteCtrl);
        muteCtrl->release();
    }

    // Native Apple 'imic' input selector control — required by macOS CoreSpeech / AVFAudio
    // so Siri and Dictation recognize a built-in ('bltn') transport microphone!
    IOAudioSelectorControl *srcCtrl = IOAudioSelectorControl::createInputSelector(
        kIOAudioSelectorControlSelectionValueInternalMicrophone,
        kIOAudioControlChannelIDAll);
    if (srcCtrl) {
        srcCtrl->addAvailableSelection(
            kIOAudioSelectorControlSelectionValueInternalMicrophone,
            "InternalMic");
        addDefaultAudioControl(srcCtrl);
        srcCtrl->release();
    }

    gainStep_ = 24u;
    muted_    = false;

    pollTimer_ = IOTimerEventSource::timerEventSource(this, pollTimerFired);
    if (!pollTimer_ || !getWorkLoop() || getWorkLoop()->addEventSource(pollTimer_) != kIOReturnSuccess) {
        LOG("Engine: failed to register poll timer");
        return false;
    }

    return true;
}

void IntelSOFDMICEngine::stop(IOService *provider) {
    if (running_) {
        performAudioEngineStop();
    }
    super::stop(provider);
}

IOReturn IntelSOFDMICEngine::gainChanged(OSObject *target, IOAudioControl *, SInt32, SInt32 newVal) {
    auto *self = OSDynamicCast(IntelSOFDMICEngine, target);
    if (self) {
        if (newVal < 0) newVal = 0;
        if (newVal > 36) newVal = 36;
        self->gainStep_ = static_cast<uint32_t>(newVal);
    }
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICEngine::muteChanged(OSObject *target, IOAudioControl *, SInt32, SInt32 newVal) {
    auto *self = OSDynamicCast(IntelSOFDMICEngine, target);
    if (self) self->muted_ = (newVal != 0);
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICEngine::performAudioEngineStart() {
    if (!dev_ || !rnnoiseBuf_) return kIOReturnNotReady;
    if (running_) return kIOReturnSuccess;

    IOReturn kr = dev_->engineStartHardware(twoPipelines_);
    if (kr != kIOReturnSuccess) {
        LOG("Engine: engineStartHardware failed kr=0x%x", kr);
        return kr;
    }

    lastFrame_     = 0;
    lastDpibBytes_ = 0;
    lastGen_       = dev_->captureGeneration();
    lastMovedNs_   = uptimeNowNs();
    healthTicks_   = 0;
    stallReported_ = false;
    wraps_         = 0;
    convCalls_     = 0;
    convNonZero_   = 0;
    convPeakAbs_   = 0;
    running_       = true;

    takeTimeStamp(false);
    if (pollTimer_) {
        pollTimer_->setTimeoutMS(kPollIntervalMs);
    }
    dev_->publishHealthProperty();
    LOG("Engine started (2pipe=%d, nr=%u%%, gate=%u, gen=%u)",
        twoPipelines_ ? 1 : 0, nrStrength_, nearGateDb_, lastGen_);
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICEngine::performAudioEngineStop() {
    if (pollTimer_) {
        pollTimer_->cancelTimeout();
    }
    const bool wasRunning = running_;
    running_ = false;
    if (dev_) {
        dev_->engineStopHardware();
        dev_->publishHealthProperty();
    }
    if (wasRunning) {
        LOG("Engine stopped: wraps=%u convCalls=%llu nonZero=%llu peak=%u nr=%u%% blk=%u skips=%u lim=%u",
            wraps_, convCalls_, convNonZero_, convPeakAbs_, nrStrength_,
            telemetry_.blocksProcessed, telemetry_.skipCount, telemetry_.limHits);
    }
    return kIOReturnSuccess;
}

void IntelSOFDMICEngine::forceStopForSleep() {
    if (pollTimer_) {
        pollTimer_->cancelTimeout();
    }
    running_ = false;
}

UInt32 IntelSOFDMICEngine::getCurrentSampleFrame() {
    if (!dev_ || !running_) return 0;
    const uint32_t posBytes = dev_->readCapturePositionUnlocked();
    return (posBytes / kBytesPerFrame) % kNumFrames;
}

void IntelSOFDMICEngine::pollTimerFired(OSObject *owner, IOTimerEventSource *sender) {
    auto *self = OSDynamicCast(IntelSOFDMICEngine, owner);
    if (!self || !self->running_ || !self->dev_) return;

    const uint64_t nowNs    = uptimeNowNs();
    const uint32_t gen      = self->dev_->captureGeneration();
    const uint32_t posBytes = self->dev_->readCapturePositionUnlocked();
    const uint32_t curFrame = (posBytes / kBytesPerFrame) % kNumFrames;

    // 1. Watchdog restarted capture stream: re-anchor CoreAudio timestamps cleanly!
    if (gen != self->lastGen_) {
        const uint64_t elapsedNs = (static_cast<uint64_t>(curFrame) * 1000000000ULL) / kSampleRate;
        const uint64_t wrapNs    = (nowNs > elapsedNs) ? (nowNs - elapsedNs) : nowNs;
        AbsoluteTime wrapAbs{};
        nanoseconds_to_absolutetime(wrapNs, &wrapAbs);
        self->takeTimeStamp(true, &wrapAbs);
        ++self->wraps_;
        self->lastGen_       = gen;
        self->lastFrame_     = curFrame;
        self->lastDpibBytes_ = posBytes;
        self->lastMovedNs_   = nowNs;
        self->stallReported_ = false;
        LOG("Engine: re-anchored timestamps after watchdog recovery (gen=%u)", gen);
        if (self->running_ && sender) sender->setTimeoutMS(kPollIntervalMs);
        return;
    }

    // 2. Stall detector: if DMA position stays frozen >= 500 ms while running, trigger watchdog
    if (posBytes != self->lastDpibBytes_) {
        self->lastDpibBytes_ = posBytes;
        self->lastMovedNs_   = nowNs;
        self->stallReported_ = false;
    } else if (!self->stallReported_ && nowNs > self->lastMovedNs_ &&
               (nowNs - self->lastMovedNs_) >= kStallTimeoutNs) {
        self->stallReported_ = true;
        LOG("Engine: DMA position frozen for %llu ms (dpib=%u) — notifying watchdog",
            (nowNs - self->lastMovedNs_) / 1000000ULL, posBytes);
        self->dev_->notifyCaptureStalled();
    }

    // 3. Exact back-dated ring wrap timestamp (341.3 ms ring period, 10 ms poll)
    if (curFrame < self->lastFrame_) {
        const uint64_t elapsedNs = (static_cast<uint64_t>(curFrame) * 1000000000ULL) / kSampleRate;
        const uint64_t wrapNs    = (nowNs > elapsedNs) ? (nowNs - elapsedNs) : nowNs;
        AbsoluteTime wrapAbs{};
        nanoseconds_to_absolutetime(wrapNs, &wrapAbs);
        self->takeTimeStamp(true, &wrapAbs);
        ++self->wraps_;
    }
    self->lastFrame_ = curFrame;

    // 4. Refresh IORegistry health telemetry every ~250 ms while recording
    if (++self->healthTicks_ >= 25u) {
        self->healthTicks_ = 0;
        self->dev_->publishHealthProperty();
    }

    if (self->running_ && sender) {
        sender->setTimeoutMS(kPollIntervalMs);
    }
}

IOReturn IntelSOFDMICEngine::performFormatChange(IOAudioStream *, const IOAudioStreamFormat *,
                                                 const IOAudioSampleRate *) {
    return kIOReturnSuccess;
}

// ============================================================================
// IntelSOFDMICDevice (IOAudioDevice matching IOResources -> locates HDEF@1F,3)
// ============================================================================
OSDefineMetaClassAndStructors(IntelSOFDMICDevice, IOAudioDevice)

bool IntelSOFDMICDevice::initHardware(IOService *provider) {
    if (PE_parse_boot_argn("-sofdmic-off", nullptr, 0)) {
        LOG("Disabled by -sofdmic-off boot-arg");
        return false;
    }

    if (!super::initHardware(provider)) return false;

    lock_ = IOLockAlloc();
    if (!lock_) return false;

    // Optional boot-args for default RNNoise strength (0..100) and near-voice gate (0 or 20..70)
    uint32_t argVal = 0;
    if (PE_parse_boot_argn("sofdmic-nr", &argVal, sizeof(argVal))) {
        nrStrength_ = (argVal <= 100u) ? argVal : 100u;
    }
    if (PE_parse_boot_argn("sofdmic-gate", &argVal, sizeof(argVal))) {
        nearGateDb_ = (argVal >= 20u && argVal <= 70u) ? argVal : 0u;
    }

    setProperty("IOAudioDeviceLocalizedBundle", "AppleHDA.kext");
    setDeviceName("DeviceNameMic");
    setDeviceShortName("DeviceShortName");
    setDeviceModelName("Intel Built-in Microphone");
    setManufacturerName("Intel cAVS SOF");
    setDeviceTransportType(kIOAudioDeviceTransportTypeBuiltIn);

    // Allocate persistent 128 KiB capture ring (32 scatter-gather pages) + 4 KiB ICCMAX buffer
    if (!capRing_.alloc(IntelSOFDMICEngine::kCaptureBufBytes, kIODirectionInOut) ||
        !iccmaxRing_.alloc(4096u, kIODirectionInOut)) {
        LOG("Failed to allocate DMA rings");
        return false;
    }

    // Attempt read-only discovery of HDEF@1F,3 right away (never writes hardware on boot!)
    if (ensureHdefMapped()) {
        const auto st = ctrl_.probeHardware(bus_,
            hdefPci_->configRead16(kIOPCIConfigVendorID),
            hdefPci_->configRead16(kIOPCIConfigDeviceID));
        LOG("Initial read-only HDEF probe (v%u.%u.%u): st=%d vid=0x%04x did=0x%04x ISS=%u OSS=%u cap=%u(tag %u) ldr=%u(tag %u)",
            IntelSOF::kDriverVerMajor, IntelSOF::kDriverVerMinor, IntelSOF::kDriverVerPatch,
            static_cast<int>(st), ctrl_.probe.vendorId, ctrl_.probe.deviceId,
            ctrl_.probe.numCapture, ctrl_.probe.numPlayback,
            ctrl_.probe.chosenCaptureIdx, ctrl_.probe.chosenCaptureTag,
            ctrl_.probe.chosenLoaderIdx, ctrl_.probe.chosenLoaderTag);
        setProperty("SOFDMICDeviceID", static_cast<uint64_t>(ctrl_.probe.deviceId), 32);
        setProperty("SOFDMICProbeStatus", static_cast<uint64_t>(static_cast<uint32_t>(static_cast<int32_t>(st))), 32);
    } else {
        LOG("HDEF@1F,3 not yet mapped during early initHardware; will retry lazily");
    }

    // Register idle power-down timer (5 s after recording stops) & stall-recovery watchdog timer
    idleTimer_     = IOTimerEventSource::timerEventSource(this, idlePowerDownFired);
    watchdogTimer_ = IOTimerEventSource::timerEventSource(this, watchdogFired);
    if (auto *wl = getWorkLoop()) {
        if (idleTimer_)     wl->addEventSource(idleTimer_);
        if (watchdogTimer_) wl->addEventSource(watchdogTimer_);
    }

    // Register priority sleep/wake notifier so DSP ALWAYS powers down before S0ix!
    sleepNotifier_ = registerPrioritySleepWakeInterest(sleepWakeHandler, this, nullptr);

    publishHealthProperty();
    registerService();
    return true;
}

void IntelSOFDMICDevice::stop(IOService *provider) {
    cancelIdlePowerDownTimer();
    if (watchdogTimer_) watchdogTimer_->cancelTimeout();
    if (sleepNotifier_) {
        sleepNotifier_->remove();
        sleepNotifier_ = nullptr;
    }
    if (lock_) {
        IOLockLock(lock_);
        ctrl_.powerDownDsp(bus_);
        IOLockUnlock(lock_);
    }
    super::stop(provider);
}

void IntelSOFDMICDevice::free() {
    if (watchdogTimer_) {
        watchdogTimer_->cancelTimeout();
        if (auto *wl = getWorkLoop()) {
            wl->removeEventSource(watchdogTimer_);
        }
        watchdogTimer_->release();
        watchdogTimer_ = nullptr;
    }
    if (idleTimer_) {
        idleTimer_->cancelTimeout();
        if (auto *wl = getWorkLoop()) {
            wl->removeEventSource(idleTimer_);
        }
        idleTimer_->release();
        idleTimer_ = nullptr;
    }
    if (engine_) {
        engine_->release();
        engine_ = nullptr;
    }
    capRing_.release();
    iccmaxRing_.release();
    if (fwBuf_)   { IOFree(fwBuf_, fwCap_); fwBuf_ = nullptr; fwCap_ = 0; }
    if (nhltBuf_) { IOFree(nhltBuf_, nhltCap_); nhltBuf_ = nullptr; nhltCap_ = 0; }
    if (bar0Map_) { bar0Map_->release(); bar0Map_ = nullptr; }
    if (bar4Map_) { bar4Map_->release(); bar4Map_ = nullptr; }
    if (hdefPci_) { hdefPci_->release(); hdefPci_ = nullptr; }
    if (lock_)    { IOLockFree(lock_); lock_ = nullptr; }
    super::free();
}

bool IntelSOFDMICDevice::ensureHdefMapped() {
    if (hdefPci_ && bus_.bar0 && bus_.bar4) return true;

    OSDictionary *match = IOService::serviceMatching("IOPCIDevice");
    if (!match) return false;
    OSIterator *it = IOService::getMatchingServices(match);
    match->release();
    if (!it) return false;

    IOPCIDevice *found = nullptr;
    while (IOService *svc = OSDynamicCast(IOService, it->getNextObject())) {
        IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, svc);
        if (!pci) continue;
        const uint16_t vid = pci->configRead16(kIOPCIConfigVendorID);
        const uint16_t did = pci->configRead16(kIOPCIConfigDeviceID);
        if (IntelSOF::isSupportedCAVS25Device(vid, did)) {
            found = pci;
            found->retain();
            break;
        }
    }
    it->release();
    if (!found) return false;

    IOMemoryMap *m0 = found->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
    IOMemoryMap *m4 = found->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress4);
    if (!m0 || !m4) {
        LOG("Failed to map HDEF BAR0 (%p) or BAR4 (%p)", m0, m4);
        if (m0) m0->release();
        if (m4) m4->release();
        found->release();
        return false;
    }

    hdefPci_     = found;
    bar0Map_     = m0;
    bar4Map_     = m4;
    bus_.pci     = hdefPci_;
    bus_.bar0    = reinterpret_cast<volatile uint8_t *>(bar0Map_->getVirtualAddress());
    bus_.bar0Len = static_cast<uint32_t>(bar0Map_->getLength());
    bus_.bar4    = reinterpret_cast<volatile uint8_t *>(bar4Map_->getVirtualAddress());
    bus_.bar4Len = static_cast<uint32_t>(bar4Map_->getLength());
    LOG("Mapped HDEF BAR0 (%u B) & BAR4 (%u B)", bus_.bar0Len, bus_.bar4Len);
    return true;
}

IOReturn IntelSOFDMICDevice::sleepWakeHandler(void *target, void *, UInt32 messageType,
                                              IOService *, void *, vm_size_t) {
    auto *self = static_cast<IntelSOFDMICDevice *>(target);
    if (!self) return kIOReturnSuccess;
    if (messageType == kIOMessageSystemWillSleep || messageType == kIOMessageSystemWillPowerOff) {
        self->cancelIdlePowerDownTimer();
        if (self->watchdogTimer_) self->watchdogTimer_->cancelTimeout();
        if (self->engine_) {
            self->engine_->forceStopForSleep();
        }
        IOLockLock(self->lock_);
        if (self->ctrl_.dspBooted || self->ctrl_.saved.valid) {
            LOG("System sleep: powering down cAVS DSP for S0ix");
            self->ctrl_.powerDownDsp(self->bus_);
        }
        IOLockUnlock(self->lock_);
    }
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::performPowerStateChange(IOAudioDevicePowerState,
                                                     IOAudioDevicePowerState newPowerState,
                                                     UInt32 *) {
    if (newPowerState == kIOAudioDeviceSleep) {
        cancelIdlePowerDownTimer();
        if (watchdogTimer_) watchdogTimer_->cancelTimeout();
        IOLockLock(lock_);
        if (ctrl_.dspBooted || ctrl_.saved.valid) {
            ctrl_.powerDownDsp(bus_);
        }
        IOLockUnlock(lock_);
    }
    return kIOReturnSuccess;
}

void IntelSOFDMICDevice::cancelIdlePowerDownTimer() {
    if (idleTimer_) idleTimer_->cancelTimeout();
}

void IntelSOFDMICDevice::scheduleIdlePowerDownTimer() {
    if (idleTimer_) idleTimer_->setTimeoutMS(5000u);
}

void IntelSOFDMICDevice::idlePowerDownFired(OSObject *owner, IOTimerEventSource *) {
    auto *self = OSDynamicCast(IntelSOFDMICDevice, owner);
    if (!self || !self->lock_) return;
    IOLockLock(self->lock_);
    if (!self->ctrl_.captureRunning && self->ctrl_.dspBooted) {
        LOG("Idle timeout (5s): powering down cAVS DSP");
        self->ctrl_.powerDownDsp(self->bus_);
    }
    IOLockUnlock(self->lock_);
    self->publishHealthProperty();
}

void IntelSOFDMICDevice::notifyCaptureStalled() {
    if (watchdogTimer_) {
        watchdogTimer_->setTimeoutMS(1u);
    }
}

void IntelSOFDMICDevice::watchdogFired(OSObject *owner, IOTimerEventSource *) {
    auto *self = OSDynamicCast(IntelSOFDMICDevice, owner);
    if (!self || !self->lock_) return;

    IOLockLock(self->lock_);
    ++self->stalls_;

    if (!self->ctrl_.captureRunning || !self->engine_ || !self->engine_->isRunning()) {
        IOLockUnlock(self->lock_);
        return;
    }

    const uint64_t nowNs = uptimeNowNs();
    if (self->watchdogRestarts_ >= kWatchdogMaxRestarts) {
        LOG("Watchdog: reached max %u restarts this boot; skipping", kWatchdogMaxRestarts);
        IOLockUnlock(self->lock_);
        return;
    }
    if (self->lastWatchdogNs_ != 0 && nowNs > self->lastWatchdogNs_ &&
        (nowNs - self->lastWatchdogNs_) < kWatchdogMinIntervalNs) {
        LOG("Watchdog: rate-limited (<10s since last recovery); skipping");
        IOLockUnlock(self->lock_);
        return;
    }

    self->lastWatchdogNs_ = nowNs;
    LOG("Watchdog: attempting Stage 1 stream restart (restart #%u)", self->watchdogRestarts_ + 1u);

    // Stage 1: fast stream restart without rebooting DSP
    self->ctrl_.stopDmicCapture(self->bus_);
    auto st = self->startDmic32Locked(self->activeTwoPipe_);

    // Stage 2 fallback: full DSP cold power-cycle + firmware reload + stream start
    if (st != IntelSOF::Status::Ok) {
        LOG("Watchdog: Stage 1 failed (st=%d); escalating to Stage 2 DSP reboot", static_cast<int>(st));
        self->ctrl_.powerDownDsp(self->bus_);
        st = self->bootDspLocked();
        if (st == IntelSOF::Status::Ok) {
            st = self->startDmic32Locked(self->activeTwoPipe_);
        }
    }

    if (st == IntelSOF::Status::Ok) {
        ++self->captureGen_;
        ++self->watchdogRestarts_;
        LOG("Watchdog: recovery SUCCEEDED (gen=%u, totalRestarts=%u)",
            self->captureGen_, self->watchdogRestarts_);
    } else {
        ++self->watchdogFailed_;
        LOG("Watchdog: recovery FAILED (st=%d, totalFailed=%u)",
            static_cast<int>(st), self->watchdogFailed_);
    }

    IOLockUnlock(self->lock_);
    self->publishHealthProperty();
}

void IntelSOFDMICDevice::publishHealthProperty() {
    char buf[192];
    const int32_t spTenths = engine_ ? engine_->telemetry().speechDbTenths : -990;
    const uint32_t wraps   = engine_ ? engine_->wraps() : 0u;
    const uint32_t blks    = engine_ ? engine_->telemetry().blocksProcessed : 0u;
    const uint32_t nr      = engine_ ? engine_->nrStrength() : nrStrength_;
    const uint32_t gate    = engine_ ? engine_->nearGateDb() : nearGateDb_;
    snprintf(buf, sizeof(buf),
             "v%u.%u.%u dsp=%d cap=%d nr=%u%% gate=%u speech=%d.%ddB wraps=%u blk=%u stalls=%u rec=%u/%u boot=%ums",
             IntelSOF::kDriverVerMajor, IntelSOF::kDriverVerMinor, IntelSOF::kDriverVerPatch,
             ctrl_.dspBooted ? 1 : 0, ctrl_.captureRunning ? 1 : 0,
             nr, gate,
             spTenths / 10, (spTenths < 0 ? (-spTenths) % 10 : spTenths % 10),
             wraps, blks, stalls_, watchdogRestarts_, watchdogFailed_, bootTimeMs_);
    setProperty("SOFDMICHealth", buf);
    setProperty("SOFDMICNrStrength", static_cast<uint64_t>(nr), 32);
    setProperty("SOFDMICNearGate", static_cast<uint64_t>(gate), 32);
}

void IntelSOFDMICDevice::fillStatusResult(IntelSOF::StatusResult &out, IntelSOF::Status st) const {
    memset(&out, 0, sizeof(out));
    out.status       = static_cast<int32_t>(st);
    out.lastIpcError = ctrl_.lastIpcErrorCode;
    out.romStatus    = ctrl_.lastRomStatus;
    out.romError     = ctrl_.lastRomError;
    if (bus_.bar4) {
        out.adspcs = bus_.dspRead32(IntelSOF::kDspRegADSPCS);
        if (ctrl_.dspBooted) {
            out.romStatus = bus_.dspRead32(IntelSOF::kDspRomStatusReg);
            out.romError  = bus_.dspRead32(IntelSOF::kDspRomErrorReg);
        }
    }
    if (bus_.bar0 && ctrl_.probe.ppCapOff) {
        const uint8_t capIdx = ctrl_.captureRunning ? ctrl_.activeCaptureIdx : ctrl_.probe.chosenCaptureIdx;
        out.ppctl   = bus_.hdaRead32(ctrl_.probe.ppCapOff + IntelSOF::kHdaPP_PPCTL);
        out.capCtl  = bus_.hdaRead32(IntelSOF::hdaStreamOffset(capIdx));
        out.capDpib = bus_.hdaRead32(IntelSOF::hdaDpibOffset(capIdx));
    }
}

IntelSOF::Status IntelSOFDMICDevice::bootDspLocked() {
    if (!ensureHdefMapped() || !fwReady_ || !fwBuf_) {
        return IntelSOF::Status::InvalidArg;
    }

    const uint64_t t0Ns = uptimeNowNs();
    auto st = IntelSOF::Status::DeviceNotReady;
    for (uint32_t attempt = 0; attempt < 10u; ++attempt) {
        st = ctrl_.probeHardware(bus_,
            hdefPci_->configRead16(kIOPCIConfigVendorID),
            hdefPci_->configRead16(kIOPCIConfigDeviceID));
        if (st != IntelSOF::Status::DeviceNotReady) break;
        IOSleep(50);
    }
    if (st == IntelSOF::Status::Ok) {
        DmaRing clRing{};
        if (!clRing.alloc(parsedFw_.payloadSize, kIODirectionOutIn)) {
            st = IntelSOF::Status::InvalidArg;
        } else {
            memcpy(clRing.dataVirt, fwBuf_ + parsedFw_.payloadOffset, parsedFw_.payloadSize);
            if (clRing.dataCmd) clRing.dataCmd->synchronize(kIODirectionOut);
            st = ctrl_.bootFirmware(bus_, clRing.info(), iccmaxRing_.info());
            clRing.release();
        }
    }
    if (st == IntelSOF::Status::Ok) {
        const uint64_t dtNs = uptimeNowNs() - t0Ns;
        bootTimeMs_ = static_cast<uint32_t>(dtNs / 1000000ULL);
    }
    return st;
}

IntelSOF::Status IntelSOFDMICDevice::startDmic32Locked(bool twoPipelines) {
    if (!hasNhlt32_ || !nhltBuf_) return IntelSOF::Status::InvalidArg;
    memset(capRing_.dataVirt, 0, capRing_.byteSize);

    IntelSOF::CaptureConfig cfg{};
    cfg.copierModuleId = parsedFw_.copierModuleId;
    cfg.dmicInstanceId = nhlt32_.instanceId;
    cfg.sampleRate     = nhlt32_.sampleRate;
    cfg.channels       = nhlt32_.channels;
    cfg.bitDepth       = nhlt32_.bitsPerSample;
    cfg.twoPipelines   = twoPipelines;
    cfg.nhltBlob       = nhltBuf_ + nhlt32_.blobOffset;
    cfg.nhltBlobSize   = nhlt32_.blobSize;

    return ctrl_.startDmicCapture(bus_, cfg, capRing_.info());
}

IOReturn IntelSOFDMICDevice::doProbe(IntelSOF::HardwareProbe &out) {
    IOLockLock(lock_);
    if (!ensureHdefMapped()) {
        IOLockUnlock(lock_);
        return kIOReturnNotFound;
    }
    const uint16_t vid = hdefPci_->configRead16(kIOPCIConfigVendorID);
    const uint16_t did = hdefPci_->configRead16(kIOPCIConfigDeviceID);
    if (ctrl_.dspBooted || ctrl_.captureRunning) {
        ctrl_.snapshotHardware(bus_, vid, did, out);
    } else {
        ctrl_.probeHardware(bus_, vid, did);
        out = ctrl_.probe;
    }
    IOLockUnlock(lock_);
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::doUploadBegin(uint32_t target, uint32_t totalBytes) {
    IOLockLock(lock_);
    if (target == IntelSOF::kUploadTargetFirmware) {
        if (totalBytes == 0 || totalBytes > IntelSOF::kMaxFirmwareBytes) {
            IOLockUnlock(lock_);
            return kIOReturnBadArgument;
        }
        if (fwBuf_) { IOFree(fwBuf_, fwCap_); fwBuf_ = nullptr; fwCap_ = 0; }
        fwBuf_   = static_cast<uint8_t *>(IOMalloc(totalBytes));
        fwSize_  = totalBytes;
        fwCap_   = fwBuf_ ? totalBytes : 0u;
        fwReady_ = false;
        if (fwBuf_) memset(fwBuf_, 0, totalBytes);
        IOLockUnlock(lock_);
        return fwBuf_ ? kIOReturnSuccess : kIOReturnNoMemory;
    } else if (target == IntelSOF::kUploadTargetNhlt) {
        if (totalBytes == 0 || totalBytes > IntelSOF::kMaxNhltBytes) {
            IOLockUnlock(lock_);
            return kIOReturnBadArgument;
        }
        if (nhltBuf_) { IOFree(nhltBuf_, nhltCap_); nhltBuf_ = nullptr; nhltCap_ = 0; }
        nhltBuf_   = static_cast<uint8_t *>(IOMalloc(totalBytes));
        nhltSize_  = totalBytes;
        nhltCap_   = nhltBuf_ ? totalBytes : 0u;
        nhltReady_ = false;
        hasNhlt32_ = hasNhlt16_ = false;
        if (nhltBuf_) memset(nhltBuf_, 0, totalBytes);
        IOLockUnlock(lock_);
        return nhltBuf_ ? kIOReturnSuccess : kIOReturnNoMemory;
    }
    IOLockUnlock(lock_);
    return kIOReturnBadArgument;
}

IOReturn IntelSOFDMICDevice::doUploadChunk(uint32_t target, uint32_t offset,
                                           const uint8_t *data, uint32_t len) {
    if (!data || len == 0 || len > IntelSOF::kMaxUploadChunkBytes) return kIOReturnBadArgument;
    IOLockLock(lock_);
    if (target == IntelSOF::kUploadTargetFirmware) {
        if (!fwBuf_ || offset > fwSize_ || len > fwSize_ - offset) {
            IOLockUnlock(lock_);
            return kIOReturnBadArgument;
        }
        memcpy(fwBuf_ + offset, data, len);
        if (offset + len == fwSize_) {
            fwReady_ = IntelSOF::parseSofIpc4Firmware(fwBuf_, fwSize_, parsedFw_);
            LOG("Firmware uploaded (%u B): valid=%d ver=%u.%u.%u.%u payload=%uB@0x%x copierModId=%u",
                fwSize_, fwReady_ ? 1 : 0,
                parsedFw_.fwMajor, parsedFw_.fwMinor, parsedFw_.fwHotfix, parsedFw_.fwBuild,
                parsedFw_.payloadSize, parsedFw_.payloadOffset, parsedFw_.copierModuleId);
        }
        IOLockUnlock(lock_);
        return kIOReturnSuccess;
    } else if (target == IntelSOF::kUploadTargetNhlt) {
        if (!nhltBuf_ || offset > nhltSize_ || len > nhltSize_ - offset) {
            IOLockUnlock(lock_);
            return kIOReturnBadArgument;
        }
        memcpy(nhltBuf_ + offset, data, len);
        if (offset + len == nhltSize_) {
            hasNhlt32_ = IntelSOF::findNhltDmicBlob(nhltBuf_, nhltSize_, 48000u, 2u, 32u, nhlt32_);
            hasNhlt16_ = IntelSOF::findNhltDmicBlob(nhltBuf_, nhltSize_, 48000u, 2u, 16u, nhlt16_);
            nhltReady_ = (hasNhlt32_ || hasNhlt16_);
            LOG("NHLT uploaded (%u B): 32b=%d(%uB) 16b=%d(%uB)",
                nhltSize_, hasNhlt32_ ? 1 : 0, nhlt32_.blobSize,
                hasNhlt16_ ? 1 : 0, nhlt16_.blobSize);
        }
        IOLockUnlock(lock_);
        return kIOReturnSuccess;
    }
    IOLockUnlock(lock_);
    return kIOReturnBadArgument;
}

IOReturn IntelSOFDMICDevice::doBootDsp(IntelSOF::BootResult &out) {
    memset(&out, 0, sizeof(out));
    cancelIdlePowerDownTimer();

    IOLockLock(lock_);
    const auto st = bootDspLocked();

    out.status         = static_cast<int32_t>(st);
    out.bootAttempts   = ctrl_.bootAttemptsUsed;
    out.fwMajor        = parsedFw_.fwMajor;
    out.fwMinor        = parsedFw_.fwMinor;
    out.fwHotfix       = parsedFw_.fwHotfix;
    out.fwBuild        = parsedFw_.fwBuild;
    out.copierModuleId = parsedFw_.copierModuleId;
    out.fwReadyPrimary = ctrl_.lastFwReadyPrimary;
    out.fwReadyExt     = ctrl_.lastFwReadyExt;
    out.romStatus      = ctrl_.dspBooted ? bus_.dspRead32(IntelSOF::kDspRomStatusReg) : ctrl_.lastRomStatus;
    out.romError       = ctrl_.dspBooted ? bus_.dspRead32(IntelSOF::kDspRomErrorReg) : ctrl_.lastRomError;
    out.adspcs         = bus_.dspRead32(IntelSOF::kDspRegADSPCS);
    if (ctrl_.probe.ppCapOff) {
        out.ppctl = bus_.hdaRead32(ctrl_.probe.ppCapOff + IntelSOF::kHdaPP_PPCTL);
    }

    LOG("bootDsp: st=%d attempts=%u bootMs=%u fwReady=0x%08x|0x%08x romSts=0x%08x adspcs=0x%08x ppctl=0x%08x",
        out.status, out.bootAttempts, bootTimeMs_, out.fwReadyPrimary, out.fwReadyExt,
        out.romStatus, out.adspcs, out.ppctl);

    IOLockUnlock(lock_);
    publishHealthProperty();
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::doStartCapture(uint32_t bitDepth, bool twoPipelines,
                                            IntelSOF::StatusResult &out) {
    cancelIdlePowerDownTimer();
    IOLockLock(lock_);
    if (!ctrl_.dspBooted || !nhltReady_ || !nhltBuf_) {
        fillStatusResult(out, IntelSOF::Status::NotBooted);
        IOLockUnlock(lock_);
        return kIOReturnNotReady;
    }

    const IntelSOF::NhltDmicMatch *m = nullptr;
    if (bitDepth == 16u && hasNhlt16_)      m = &nhlt16_;
    else if (bitDepth == 32u && hasNhlt32_) m = &nhlt32_;
    else if (hasNhlt32_)                    m = &nhlt32_;
    else if (hasNhlt16_)                    m = &nhlt16_;
    if (!m) {
        fillStatusResult(out, IntelSOF::Status::InvalidArg);
        IOLockUnlock(lock_);
        return kIOReturnBadArgument;
    }

    memset(capRing_.dataVirt, 0, capRing_.byteSize);
    IntelSOF::CaptureConfig cfg{};
    cfg.copierModuleId = parsedFw_.copierModuleId;
    cfg.dmicInstanceId = m->instanceId;
    cfg.sampleRate     = m->sampleRate;
    cfg.channels       = m->channels;
    cfg.bitDepth       = m->bitsPerSample;
    cfg.twoPipelines   = twoPipelines;
    cfg.nhltBlob       = nhltBuf_ + m->blobOffset;
    cfg.nhltBlobSize   = m->blobSize;

    const auto st = ctrl_.startDmicCapture(bus_, cfg, capRing_.info());
    if (st == IntelSOF::Status::Ok) {
        ++captureGen_;
    }
    fillStatusResult(out, st);
    LOG("startCapture (%ub, 2pipe=%d): st=%d ipcErr=%u capCtl=0x%08x ppctl=0x%08x",
        cfg.bitDepth, twoPipelines ? 1 : 0, out.status, out.lastIpcError, out.capCtl, out.ppctl);
    IOLockUnlock(lock_);
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::doReadCaptureBuf(uint32_t offset, uint32_t len, uint8_t *outBuf,
                                              uint32_t &outDpib, uint64_t &outLdp, uint32_t &outBufSize) {
    IOLockLock(lock_);
    outBufSize = capRing_.byteSize;
    outDpib    = ctrl_.readCapturePositionBytes(bus_);
    outLdp     = ctrl_.readCaptureLdp(bus_);
    if (outBuf && len > 0 && capRing_.dataVirt && offset < capRing_.byteSize) {
        const uint32_t avail = capRing_.byteSize - offset;
        const uint32_t copyLen = (len < avail) ? len : avail;
        memcpy(outBuf, static_cast<const uint8_t *>(capRing_.dataVirt) + offset, copyLen);
    }
    IOLockUnlock(lock_);
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::doStopCapture(IntelSOF::StatusResult &out) {
    IOLockLock(lock_);
    const auto st = ctrl_.stopDmicCapture(bus_);
    fillStatusResult(out, st);
    LOG("stopCapture: st=%d capCtl=0x%08x ppctl=0x%08x", out.status, out.capCtl, out.ppctl);
    IOLockUnlock(lock_);
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::doPowerDownDsp(IntelSOF::StatusResult &out) {
    cancelIdlePowerDownTimer();
    if (watchdogTimer_) watchdogTimer_->cancelTimeout();
    IOLockLock(lock_);
    const auto st = ctrl_.powerDownDsp(bus_);
    fillStatusResult(out, st);
    LOG("powerDownDsp: st=%d adspcs=0x%08x ppctl=0x%08x", out.status, out.adspcs, out.ppctl);
    IOLockUnlock(lock_);
    publishHealthProperty();
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::doActivateAudio(bool twoPipelines, IntelSOF::StatusResult &out) {
    IOLockLock(lock_);
    if (!fwReady_ || !hasNhlt32_) {
        fillStatusResult(out, IntelSOF::Status::InvalidArg);
        IOLockUnlock(lock_);
        return kIOReturnNotReady;
    }
    activeTwoPipe_ = twoPipelines;
    if (engine_) {
        engine_->setTwoPipelines(twoPipelines);
        engine_->setNrStrength(nrStrength_);
        engine_->setNearGateDb(nearGateDb_);
        fillStatusResult(out, IntelSOF::Status::Ok);
        IOLockUnlock(lock_);
        return kIOReturnSuccess;
    }
    IOLockUnlock(lock_);

    auto *eng = new IntelSOFDMICEngine;
    if (!eng || !eng->init(nullptr)) {
        if (eng) eng->release();
        fillStatusResult(out, IntelSOF::Status::InvalidArg);
        return kIOReturnNoMemory;
    }
    eng->setTwoPipelines(twoPipelines);
    eng->setNrStrength(nrStrength_);
    eng->setNearGateDb(nearGateDb_);

    // activateAudioEngine calls initHardware() and publishes the input device to CoreAudio!
    IOReturn kr = activateAudioEngine(eng);
    if (kr != kIOReturnSuccess) {
        eng->release();
        fillStatusResult(out, IntelSOF::Status::DeviceNotReady);
        return kr;
    }

    IOLockLock(lock_);
    engine_ = eng;
    fillStatusResult(out, IntelSOF::Status::Ok);
    IOLockUnlock(lock_);
    publishHealthProperty();
    LOG("CoreAudio IOAudioEngine activated (Intel Built-in Microphone, 48kHz 2ch 32-bit, 'imic', RNNoise=%u%%)",
        nrStrength_);
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::doSendRawIpc4(uint32_t pri, uint32_t ext,
                                           const uint8_t *tx, uint32_t txLen,
                                           IntelSOF::RawIpc4Reply &out) {
    memset(&out, 0, sizeof(out));
    IOLockLock(lock_);
    const auto r = ctrl_.sendIpc4(bus_, pri, ext, tx, txLen, out.rxData, sizeof(out.rxData));
    out.status         = static_cast<int32_t>(r.status);
    out.replyPrimary   = r.replyPrimary;
    out.replyExtension = r.replyExtension;
    out.fwErrorCode    = r.fwErrorCode;
    out.rxSize         = sizeof(out.rxData);
    IOLockUnlock(lock_);
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::doSetDspConfig(uint32_t nrStrength, uint32_t nearGateDb,
                                            IntelSOF::StatusResult &out) {
    IOLockLock(lock_);
    if (nrStrength != IntelSOF::kKeepCurrentParam) {
        nrStrength_ = (nrStrength <= 100u) ? nrStrength : 100u;
    }
    if (nearGateDb != IntelSOF::kKeepCurrentParam) {
        nearGateDb_ = (nearGateDb >= 20u && nearGateDb <= 70u) ? nearGateDb : 0u;
    }
    if (engine_) {
        engine_->setNrStrength(nrStrength_);
        engine_->setNearGateDb(nearGateDb_);
    }
    fillStatusResult(out, IntelSOF::Status::Ok);
    LOG("DSP config updated: RNNoise=%u%% (%s), nearGate=%u dBFS (%s)",
        nrStrength_, (nrStrength_ == 0u) ? "HPF bypass" : "active",
        nearGateDb_, (nearGateDb_ == 0u) ? "off" : "active");
    IOLockUnlock(lock_);
    publishHealthProperty();
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::doGetHealth(IntelSOF::HealthStatus &out) {
    memset(&out, 0, sizeof(out));
    IOLockLock(lock_);
    out.verMajor         = IntelSOF::kDriverVerMajor;
    out.verMinor         = IntelSOF::kDriverVerMinor;
    out.verPatch         = IntelSOF::kDriverVerPatch;
    out.dspBooted        = ctrl_.dspBooted ? 1u : 0u;
    out.captureRunning   = ctrl_.captureRunning ? 1u : 0u;
    out.engineActive     = (engine_ != nullptr) ? 1u : 0u;
    out.twoPipelines     = activeTwoPipe_ ? 1u : 0u;
    out.muted            = (engine_ && engine_->isMuted()) ? 1u : 0u;
    out.nrStrength       = engine_ ? engine_->nrStrength() : nrStrength_;
    out.nearGateDb       = engine_ ? engine_->nearGateDb() : nearGateDb_;
    out.gainStep         = engine_ ? engine_->gainStep() : 24u;
    out.speechDbTenths   = engine_ ? engine_->telemetry().speechDbTenths : -990;
    out.bootTimeMs       = bootTimeMs_;
    out.captureGen       = captureGen_;
    out.wraps            = engine_ ? engine_->wraps() : 0u;
    out.stalls           = stalls_;
    out.watchdogRestarts = watchdogRestarts_;
    out.watchdogFailed   = watchdogFailed_;
    if (engine_) {
        out.rnnoiseBlocks = engine_->telemetry().blocksProcessed;
        out.rnnoiseSkips  = engine_->telemetry().skipCount;
        out.limHits       = engine_->telemetry().limHits;
        out.gateCuts      = engine_->telemetry().gateCuts;
    }
    if (bus_.bar4) {
        out.adspcs = bus_.dspRead32(IntelSOF::kDspRegADSPCS);
    }
    if (bus_.bar0 && ctrl_.probe.ppCapOff) {
        const uint8_t capIdx = ctrl_.captureRunning ? ctrl_.activeCaptureIdx : ctrl_.probe.chosenCaptureIdx;
        out.ppctl   = bus_.hdaRead32(ctrl_.probe.ppCapOff + IntelSOF::kHdaPP_PPCTL);
        out.capCtl  = bus_.hdaRead32(IntelSOF::hdaStreamOffset(capIdx));
        out.capDpib = bus_.hdaRead32(IntelSOF::hdaDpibOffset(capIdx));
    }
    IOLockUnlock(lock_);
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICDevice::engineStartHardware(bool twoPipelines) {
    cancelIdlePowerDownTimer();
    if (watchdogTimer_) watchdogTimer_->cancelTimeout();

    IOLockLock(lock_);
    if (!ensureHdefMapped() || !fwReady_ || !hasNhlt32_) {
        IOLockUnlock(lock_);
        return kIOReturnNotReady;
    }

    if (ctrl_.dspBooted) {
        // Verify DSP is still powered and healthy (e.g., if AppleHDAController reset HDA)
        const uint32_t adspcs = bus_.dspRead32(IntelSOF::kDspRegADSPCS);
        if (adspcs == 0xFFFFFFFFu || (adspcs & IntelSOF::kDspADSPCS_CPA(0x1u)) == 0) {
            LOG("engineStartHardware: DSP powered down externally (adspcs=0x%08x), rebooting", adspcs);
            ctrl_.dspBooted      = false;
            ctrl_.pipelineActive = false;
            ctrl_.captureRunning = false;
            ctrl_.saved.valid    = false;
        }
    }

    if (!ctrl_.dspBooted) {
        const auto bst = bootDspLocked();
        if (bst != IntelSOF::Status::Ok) {
            LOG("engineStartHardware: auto-boot failed st=%d", static_cast<int>(bst));
            IOLockUnlock(lock_);
            return kIOReturnIOError;
        }
    }

    activeTwoPipe_ = twoPipelines;
    const auto st = startDmic32Locked(twoPipelines);
    if (st == IntelSOF::Status::Ok) {
        ++captureGen_;
    }
    IOLockUnlock(lock_);
    return (st == IntelSOF::Status::Ok) ? kIOReturnSuccess : kIOReturnIOError;
}

void IntelSOFDMICDevice::engineStopHardware() {
    if (watchdogTimer_) watchdogTimer_->cancelTimeout();
    IOLockLock(lock_);
    ctrl_.stopDmicCapture(bus_);
    IOLockUnlock(lock_);
    scheduleIdlePowerDownTimer();
}
