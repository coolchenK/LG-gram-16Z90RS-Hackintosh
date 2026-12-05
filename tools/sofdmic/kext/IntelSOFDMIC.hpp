// SPDX-License-Identifier: BSD-3-Clause
// IntelSOFDMIC.hpp — macOS IOKit cAVS 2.5 SOF IPC4 DMIC Audio Driver (v0.3.0).
//
// Kernel FPU/SSE isolation contract:
//   - IntelSOFDMIC.cpp & IntelSOFDMICUserClient.cpp are compiled with -mno-sse -mno-sse2 -mno-mmx
//     so NO kernel thread (workloop, timer, PM, userclient) ever executes FPU/SSE instructions.
//   - IntelSOFDMIC_FloatDSP.cpp & kext/rnnoise/*.c are compiled with -msse2 and ONLY invoked
//     from IntelSOFDMICEngine::convertInputSamples() on coreaudiod's FPU-enabled thread.

#pragma once

#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOMessage.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/audio/IOAudioDevice.h>
#include <IOKit/audio/IOAudioEngine.h>
#include <IOKit/audio/IOAudioStream.h>
#include <IOKit/audio/IOAudioLevelControl.h>
#include <IOKit/audio/IOAudioToggleControl.h>
#include <IOKit/audio/IOAudioSelectorControl.h>
#include <IOKit/audio/IOAudioTypes.h>
#include <IOKit/audio/IOAudioDefines.h>

#include "sof_dsp.hpp"
#include "SharedIoctl.hpp"

class IntelSOFDMICDevice;
class IntelSOFDMICEngine;
class IntelSOFDMICUserClient;

// Size of opaque IntelSOF::RnnoiseRingDsp buffer (defined in IntelSOFDMIC_FloatDSP.cpp)
extern const size_t kRnnoiseDspBytes;

// Pure-integer telemetry written by IntelSOFDMIC_FloatDSP.cpp and read by kernel threads
struct RnnoiseTelemetry {
    volatile int32_t  speechDbTenths;
    volatile uint32_t blocksProcessed;
    volatile uint32_t skipCount;
    volatile uint32_t limHits;
    volatile uint32_t gateCuts;
};

// Concrete PCI/MMIO BusIO adapter for IntelSOF::CavsDspController
struct MacCavsBusIO {
    IOPCIDevice *pci = nullptr;
    volatile uint8_t *bar0 = nullptr;
    uint32_t bar0Len = 0;
    volatile uint8_t *bar4 = nullptr;
    uint32_t bar4Len = 0;

    uint16_t pciRead16(uint8_t reg) const {
        return pci ? pci->configRead16(reg) : 0xFFFFu;
    }
    uint32_t pciRead32(uint8_t reg) const {
        return pci ? pci->configRead32(reg) : 0xFFFFFFFFu;
    }
    void pciWrite32(uint8_t reg, uint32_t val) const {
        if (pci) pci->configWrite32(reg, val);
    }

    uint8_t hdaRead8(uint32_t off) const {
        if (!bar0 || off >= bar0Len) return 0xFFu;
        return *reinterpret_cast<const volatile uint8_t *>(bar0 + off);
    }
    uint16_t hdaRead16(uint32_t off) const {
        if (!bar0 || off + 2u > bar0Len) return 0xFFFFu;
        return *reinterpret_cast<const volatile uint16_t *>(bar0 + off);
    }
    uint32_t hdaRead32(uint32_t off) const {
        if (!bar0 || off + 4u > bar0Len) return 0xFFFFFFFFu;
        return *reinterpret_cast<const volatile uint32_t *>(bar0 + off);
    }
    void hdaWrite8(uint32_t off, uint8_t v) const {
        if (!bar0 || off >= bar0Len) return;
        *reinterpret_cast<volatile uint8_t *>(bar0 + off) = v;
        (void)*reinterpret_cast<const volatile uint8_t *>(bar0 + off);
    }
    void hdaWrite16(uint32_t off, uint16_t v) const {
        if (!bar0 || off + 2u > bar0Len) return;
        *reinterpret_cast<volatile uint16_t *>(bar0 + off) = v;
        (void)*reinterpret_cast<const volatile uint16_t *>(bar0 + off);
    }
    void hdaWrite32(uint32_t off, uint32_t v) const {
        if (!bar0 || off + 4u > bar0Len) return;
        *reinterpret_cast<volatile uint32_t *>(bar0 + off) = v;
        (void)*reinterpret_cast<const volatile uint32_t *>(bar0 + off);
    }

    uint32_t dspRead32(uint32_t off) const {
        if (!bar4 || off + 4u > bar4Len) return 0xFFFFFFFFu;
        return *reinterpret_cast<const volatile uint32_t *>(bar4 + off);
    }
    void dspWrite32(uint32_t off, uint32_t v) const {
        if (!bar4 || off + 4u > bar4Len) return;
        *reinterpret_cast<volatile uint32_t *>(bar4 + off) = v;
        (void)*reinterpret_cast<const volatile uint32_t *>(bar4 + off);
    }
    void dspWriteBlock(uint32_t off, const void *src, size_t len) const {
        if (!bar4 || !src || off + len > bar4Len) return;
        const uint8_t *p = static_cast<const uint8_t *>(src);
        size_t i = 0;
        for (; i + 4u <= len; i += 4u) {
            uint32_t w = 0;
            memcpy(&w, p + i, 4u);
            *reinterpret_cast<volatile uint32_t *>(bar4 + off + i) = w;
        }
        if (i < len) {
            uint32_t w = 0;
            memcpy(&w, p + i, len - i);
            *reinterpret_cast<volatile uint32_t *>(bar4 + off + i) = w;
        }
        (void)*reinterpret_cast<const volatile uint32_t *>(bar4 + off);
    }
    void dspReadBlock(uint32_t off, void *dst, size_t len) const {
        if (!bar4 || !dst || off + len > bar4Len) return;
        uint8_t *p = static_cast<uint8_t *>(dst);
        size_t i = 0;
        for (; i + 4u <= len; i += 4u) {
            uint32_t w = *reinterpret_cast<const volatile uint32_t *>(bar4 + off + i);
            memcpy(p + i, &w, 4u);
        }
        if (i < len) {
            uint32_t w = *reinterpret_cast<const volatile uint32_t *>(bar4 + off + i);
            memcpy(p + i, &w, len - i);
        }
    }

    void delayUs(uint32_t us) const { IODelay(us); }
    void sleepMs(uint32_t ms) const { IOSleep(ms); }
};

// Reusable DMA buffer + 4KB BDL wrapper
struct DmaRing {
    IOBufferMemoryDescriptor *dataDesc = nullptr;
    IODMACommand             *dataCmd  = nullptr;
    IOBufferMemoryDescriptor *bdlDesc  = nullptr;
    void                     *dataVirt = nullptr;
    IntelSOF::HdaBdle        *bdlVirt  = nullptr;
    uint64_t                  bdlPhys  = 0;
    uint32_t                  numFrags = 0;
    uint32_t                  byteSize = 0;

    bool alloc(uint32_t bytes, IODirection dir);
    void release();
    IntelSOF::DmaBufferInfo info() const {
        return {bdlPhys, numFrags, byteSize};
    }
};

class IntelSOFDMICEngine : public IOAudioEngine {
    OSDeclareDefaultStructors(IntelSOFDMICEngine)
    using super = IOAudioEngine;

public:
    static constexpr uint32_t kSampleRate       = 48000u;
    static constexpr uint32_t kNumChannels      = 2u;
    static constexpr uint32_t kBitDepth         = 32u;
    static constexpr uint32_t kBytesPerFrame    = kNumChannels * (kBitDepth / 8u); // 8
    static constexpr uint32_t kNumFrames        = 16384u; // 341.333 ms @ 48 kHz
    static constexpr uint32_t kCaptureBufBytes  = kNumFrames * kBytesPerFrame; // 131072 (32 pages)
    static constexpr uint32_t kPollIntervalMs   = 10u;
    static constexpr uint32_t kSampleOffset     = 512u;   // 10.67 ms DMA safety offset
    static constexpr uint32_t kInputLatency     = 1472u;  // 512 + 960 (20 ms RNNoise lookahead)
    static constexpr uint64_t kStallTimeoutNs   = 500000000ULL; // 500 ms frozen DMA triggers watchdog

    virtual bool init(OSDictionary *properties) override;
    virtual void free() override;
    virtual bool initHardware(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    virtual IOReturn performAudioEngineStart() override;
    virtual IOReturn performAudioEngineStop() override;
    virtual UInt32   getCurrentSampleFrame() override;
    virtual IOReturn performFormatChange(IOAudioStream *audioStream,
                                         const IOAudioStreamFormat *newFormat,
                                         const IOAudioSampleRate *newSampleRate) override;
    // Implemented in isolated float TU: kext/IntelSOFDMIC_FloatDSP.cpp
    virtual IOReturn convertInputSamples(const void *sampleBuf,
                                         void *destBuf,
                                         UInt32 firstSampleFrame,
                                         UInt32 numSampleFrames,
                                         const IOAudioStreamFormat *streamFormat,
                                         IOAudioStream *audioStream) override;

    void setTwoPipelines(bool v)     { twoPipelines_ = v; }
    void setNrStrength(uint32_t pct) { nrStrength_ = (pct <= 100u) ? pct : 100u; }
    void setNearGateDb(uint32_t db)  { nearGateDb_ = (db >= 20u && db <= 70u) ? db : 0u; }
    void forceStopForSleep();

    uint32_t nrStrength() const      { return nrStrength_; }
    uint32_t nearGateDb() const      { return nearGateDb_; }
    uint32_t gainStep() const        { return gainStep_; }
    bool     isMuted() const         { return muted_; }
    bool     isRunning() const       { return running_; }
    uint32_t wraps() const           { return wraps_; }
    const RnnoiseTelemetry &telemetry() const { return telemetry_; }

private:
    static void pollTimerFired(OSObject *owner, IOTimerEventSource *sender);
    static IOReturn gainChanged(OSObject *target, IOAudioControl *control, SInt32 oldVal, SInt32 newVal);
    static IOReturn muteChanged(OSObject *target, IOAudioControl *control, SInt32 oldVal, SInt32 newVal);

    IntelSOFDMICDevice *dev_            = nullptr;
    IOAudioStream      *inputStream_    = nullptr;
    IOTimerEventSource *pollTimer_      = nullptr;
    IOLock             *nrLock_         = nullptr; // Serializes convertInputSamples RNNoise calls
    void               *rnnoiseBuf_     = nullptr; // Opaque RnnoiseRingDsp (zero-allocated in kext)

    RnnoiseTelemetry    telemetry_{};
    uint32_t            lastFrame_      = 0;
    uint32_t            lastDpibBytes_  = 0;
    uint32_t            lastGen_        = 0;
    uint64_t            lastMovedNs_    = 0;
    uint32_t            healthTicks_    = 0;
    bool                stallReported_  = false;

    uint32_t            wraps_          = 0;
    uint64_t            convCalls_      = 0;
    uint64_t            convNonZero_    = 0;
    uint32_t            convPeakAbs_    = 0;

    volatile uint32_t   gainStep_       = 24u; // 0..36 (+6..+42 dB total; default 24 = +30 dB)
    volatile uint32_t   nrStrength_     = IntelSOF::kDefaultNrStrength;
    volatile uint32_t   nearGateDb_     = IntelSOF::kDefaultNearGateDb;
    volatile bool       muted_          = false;
    bool                running_        = false;
    bool                twoPipelines_   = true;
};

class IntelSOFDMICDevice : public IOAudioDevice {
    OSDeclareDefaultStructors(IntelSOFDMICDevice)
    using super = IOAudioDevice;

public:
    static constexpr uint32_t kWatchdogMaxRestarts  = 5u;
    static constexpr uint64_t kWatchdogMinIntervalNs = 10000000000ULL; // 10 s

    virtual bool initHardware(IOService *provider) override;
    virtual void stop(IOService *provider) override;
    virtual void free() override;
    virtual IOReturn performPowerStateChange(IOAudioDevicePowerState oldPowerState,
                                             IOAudioDevicePowerState newPowerState,
                                             UInt32 *microsecondsUntilComplete) override;

    // Locked hardware operations shared by IOUserClient and IntelSOFDMICEngine
    bool     ensureHdefMapped();
    IOReturn doProbe(IntelSOF::HardwareProbe &out);
    IOReturn doUploadBegin(uint32_t target, uint32_t totalBytes);
    IOReturn doUploadChunk(uint32_t target, uint32_t offset, const uint8_t *data, uint32_t len);
    IOReturn doBootDsp(IntelSOF::BootResult &out);
    IOReturn doStartCapture(uint32_t bitDepth, bool twoPipelines, IntelSOF::StatusResult &out);
    IOReturn doReadCaptureBuf(uint32_t offset, uint32_t len, uint8_t *outBuf,
                              uint32_t &outDpib, uint64_t &outLdp, uint32_t &outBufSize);
    IOReturn doStopCapture(IntelSOF::StatusResult &out);
    IOReturn doPowerDownDsp(IntelSOF::StatusResult &out);
    IOReturn doActivateAudio(bool twoPipelines, IntelSOF::StatusResult &out);
    IOReturn doSendRawIpc4(uint32_t pri, uint32_t ext, const uint8_t *tx, uint32_t txLen,
                           IntelSOF::RawIpc4Reply &out);
    IOReturn doSetDspConfig(uint32_t nrStrength, uint32_t nearGateDb, IntelSOF::StatusResult &out);
    IOReturn doGetHealth(IntelSOF::HealthStatus &out);

    // Engine helpers (called on IOAudioEngine workloop / convertInputSamples)
    void    *captureBufferVirt() const { return capRing_.dataVirt; }
    uint32_t captureBufferBytes() const { return capRing_.byteSize; }
    uint32_t captureGeneration() const { return captureGen_; }
    uint32_t readCapturePositionUnlocked() {
        return ctrl_.readCapturePositionBytes(bus_);
    }
    IOReturn engineStartHardware(bool twoPipelines);
    void     engineStopHardware();
    void     notifyCaptureStalled();
    void     publishHealthProperty();

private:
    static IOReturn sleepWakeHandler(void *target, void *refCon, UInt32 messageType,
                                     IOService *provider, void *messageArgument, vm_size_t argSize);
    static void idlePowerDownFired(OSObject *owner, IOTimerEventSource *sender);
    static void watchdogFired(OSObject *owner, IOTimerEventSource *sender);

    void fillStatusResult(IntelSOF::StatusResult &out, IntelSOF::Status st) const;
    void cancelIdlePowerDownTimer();
    void scheduleIdlePowerDownTimer();
    IntelSOF::Status bootDspLocked();
    IntelSOF::Status startDmic32Locked(bool twoPipelines);

    IOLock              *lock_          = nullptr;
    IOPCIDevice         *hdefPci_       = nullptr;
    IOMemoryMap         *bar0Map_       = nullptr;
    IOMemoryMap         *bar4Map_       = nullptr;
    IONotifier          *sleepNotifier_ = nullptr;
    IOTimerEventSource  *idleTimer_     = nullptr;
    IOTimerEventSource  *watchdogTimer_ = nullptr;
    IntelSOFDMICEngine  *engine_        = nullptr;

    MacCavsBusIO bus_{};
    IntelSOF::CavsDspController<MacCavsBusIO> ctrl_{};

    DmaRing capRing_{};
    DmaRing iccmaxRing_{};

    uint8_t *fwBuf_       = nullptr;
    uint32_t fwSize_      = 0;
    uint32_t fwCap_       = 0;
    bool     fwReady_     = false;
    IntelSOF::ParsedFirmware parsedFw_{};

    uint8_t *nhltBuf_     = nullptr;
    uint32_t nhltSize_    = 0;
    uint32_t nhltCap_     = 0;
    bool     nhltReady_   = false;
    IntelSOF::NhltDmicMatch nhlt32_{};
    IntelSOF::NhltDmicMatch nhlt16_{};
    bool     hasNhlt32_   = false;
    bool     hasNhlt16_   = false;

    volatile uint32_t captureGen_       = 0;
    uint32_t          nrStrength_       = IntelSOF::kDefaultNrStrength;
    uint32_t          nearGateDb_       = IntelSOF::kDefaultNearGateDb;
    bool              activeTwoPipe_    = true;
    uint32_t          bootTimeMs_       = 0;
    uint32_t          stalls_           = 0;
    uint32_t          watchdogRestarts_ = 0;
    uint32_t          watchdogFailed_   = 0;
    uint64_t          lastWatchdogNs_   = 0;
};

class IntelSOFDMICUserClient : public IOUserClient {
    OSDeclareDefaultStructors(IntelSOFDMICUserClient)
    using super = IOUserClient;

public:
    virtual bool initWithTask(task_t owningTask, void *securityToken, UInt32 type,
                              OSDictionary *properties) override;
    virtual bool start(IOService *provider) override;
    virtual IOReturn clientClose() override;
    virtual IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args,
                                    IOExternalMethodDispatch *dispatch, OSObject *target,
                                    void *reference) override;

private:
    IntelSOFDMICDevice *dev_ = nullptr;
};
