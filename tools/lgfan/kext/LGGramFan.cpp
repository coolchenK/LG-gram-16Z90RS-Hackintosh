// SPDX-License-Identifier: BSD-3-Clause
// LGGramFan.cpp — LG gram 16Z90RS ACPI fan controller, Intel RAPL performance modes,
// hotkey listener (Fn+F1 / Fn+F9), and VirtualSMC plugin (v0.3.0 / API v3).

#include "LGGramFan.hpp"

#include <IOKit/IOLib.h>
#include <IOKit/IORegistryEntry.h>
#include <IOKit/pwr_mgt/IOPMpowerState.h>
#include <i386/proc_reg.h>
#include <kern/clock.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSIterator.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <pexpert/pexpert.h>

#include <VirtualSMCSDK/kern_vsmcapi.hpp>

#ifndef PRODUCT_NAME
#define PRODUCT_NAME LGGramFan
#endif
#ifndef MODULE_VERSION
#define MODULE_VERSION 0.3.0
#endif

// Satisfy Lilu kern_util.hpp extern debug globals locally
bool     ADDPR(debugEnabled)    = false;
uint32_t ADDPR(debugPrintDelay) = 0u;

OSDefineMetaClassAndStructors(LGGramFan, IOService)

namespace {

// Static lock-free atomics read by VirtualSMC callbacks (never freed, zero ACPI/locks/SSE)
static _Atomic(uint32_t) gCachedRpm       = ATOMIC_VAR_INIT(0u);
static _Atomic(uint32_t) gCachedTargetRpm = ATOMIC_VAR_INIT(0u);
static _Atomic(bool)     gVsmcSubmitted   = ATOMIC_VAR_INIT(false);

// Static VirtualSMC plugin descriptor (MUST never be deallocated after submission)
static VirtualSMCAPI::Plugin gVsmcPlugin {
    xStringify(PRODUCT_NAME),
    parseModuleVersion(xStringify(MODULE_VERSION)),
    VirtualSMCAPI::Version,
    {},
    {}
};

class LGFanRpmValue final : public VirtualSMCValue {
protected:
    SMC_RESULT readAccess() override {
        const uint32_t raw = atomic_load_explicit(&gCachedRpm, memory_order_relaxed);
        const uint16_t rpm = lgGramFanClampRpm(raw);
        const uint16_t enc = VirtualSMCAPI::encodeIntFp(SmcKeyTypeFpe2, rpm);
        memcpy(data, &enc, sizeof(enc));
        return SmcSuccess;
    }
};

class LGFanTargetRpmValue final : public VirtualSMCValue {
protected:
    SMC_RESULT readAccess() override {
        const uint32_t raw = atomic_load_explicit(&gCachedTargetRpm, memory_order_relaxed);
        const uint16_t rpm = lgGramFanClampRpm(raw);
        const uint16_t enc = VirtualSMCAPI::encodeIntFp(SmcKeyTypeFpe2, rpm);
        memcpy(data, &enc, sizeof(enc));
        return SmcSuccess;
    }
};

static IOPMPowerState gPowerStates[2] = {
    { kIOPMPowerStateVersion1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { kIOPMPowerStateVersion1, kIOPMDeviceUsable | kIOPMPowerOn, kIOPMPowerOn, kIOPMPowerOn,
      0, 0, 0, 0, 0, 0, 0, 0 }
};

struct SetModeArgs {
    uint32_t         mode;
    bool             notifyHud;
    uint32_t         triggerSource;
    LGGramFanStatus *outStatus;
};

struct CycleModeArgs {
    bool             notifyHud;
    uint32_t         triggerSource;
    LGGramFanStatus *outStatus;
};

struct RegisterAsyncArgs {
    LGGramFanUserClient       *client;
    const io_user_reference_t *asyncRef;
    uint32_t                   asyncRefCount;
};

struct ReadEcRangeArgs {
    uint32_t startOffset;
    uint32_t length;
    uint8_t *outBuf;
};

struct SetRpmConfigArgs {
    uint32_t         source;
    uint32_t         ecOffset;
    LGGramFanStatus *outStatus;
};

struct SetPerfModeArgs {
    uint32_t         perfMode;
    bool             notifyHud;
    uint32_t         triggerSource;
    LGGramFanStatus *outStatus;
};

struct CyclePerfModeArgs {
    bool             notifyHud;
    uint32_t         triggerSource;
    LGGramFanStatus *outStatus;
};

struct SetPerfCoolingMapArgs {
    uint32_t         perfMode;
    uint32_t         coolMode;
    bool             applyIfCurrent;
    bool             notifyHud;
    LGGramFanStatus *outStatus;
};

} // namespace

// ============================================================================
// Lifecycle
// ============================================================================

bool LGGramFan::init(OSDictionary *dict) {
    if (!super::init(dict)) {
        return false;
    }
    for (uint32_t i = 0u; i < kLGFanMaxClients; ++i) {
        clients_[i] = nullptr;
    }
    coolingForPerf_[kLGFanPerfEco]         = lgGramDefaultCoolingForPerf(kLGFanPerfEco);
    coolingForPerf_[kLGFanPerfBalanced]    = lgGramDefaultCoolingForPerf(kLGFanPerfBalanced);
    coolingForPerf_[kLGFanPerfPerformance] = lgGramDefaultCoolingForPerf(kLGFanPerfPerformance);
    atomic_init(&vsmcRegistered_, false);
    return true;
}

bool LGGramFan::start(IOService *provider) {
    if (!super::start(provider)) {
        return false;
    }

    xini_ = OSDynamicCast(IOACPIPlatformDevice, provider);
    if (!xini_) {
        IOLog("LGGramFan: provider is not IOACPIPlatformDevice\n");
        return false;
    }
    xini_->retain();

    workLoop_ = IOWorkLoop::workLoop();
    if (!workLoop_) {
        IOLog("LGGramFan: failed to allocate IOWorkLoop\n");
        stop(provider);
        return false;
    }

    commandGate_ = IOCommandGate::commandGate(this);
    if (!commandGate_ || workLoop_->addEventSource(commandGate_) != kIOReturnSuccess) {
        IOLog("LGGramFan: failed to create/attach IOCommandGate\n");
        stop(provider);
        return false;
    }

    pollTimer_ = IOTimerEventSource::timerEventSource(this, pollTimerAction);
    if (!pollTimer_ || workLoop_->addEventSource(pollTimer_) != kIOReturnSuccess) {
        IOLog("LGGramFan: failed to create/attach IOTimerEventSource\n");
        stop(provider);
        return false;
    }

    // Boot defaults: perfMode = Balanced (1), coolingForPerf = { Low, Low, High }
    perfMode_ = kLGFanPerfBalanced;
    uint32_t bootArgPerf = kLGFanPerfBalanced;
    if (PE_parse_boot_argn("lgperfmode", &bootArgPerf, sizeof(bootArgPerf))) {
        if (lgGramFanIsValidPerfMode(bootArgPerf)) {
            perfMode_ = bootArgPerf;
            IOLog("LGGramFan: boot-arg lgperfmode=%u selected\n", perfMode_);
        } else {
            IOLog("LGGramFan: ignoring invalid boot-arg lgperfmode=%u (defaulting to Balanced=1)\n",
                  bootArgPerf);
        }
    }

    coolingForPerf_[kLGFanPerfEco]         = lgGramDefaultCoolingForPerf(kLGFanPerfEco);
    coolingForPerf_[kLGFanPerfBalanced]    = lgGramDefaultCoolingForPerf(kLGFanPerfBalanced);
    coolingForPerf_[kLGFanPerfPerformance] = lgGramDefaultCoolingForPerf(kLGFanPerfPerformance);

    uint32_t bootArgMode = coolingForPerf_[perfMode_];
    if (PE_parse_boot_argn("lgfanmode", &bootArgMode, sizeof(bootArgMode))) {
        if (lgGramFanIsValidMode(bootArgMode)) {
            coolingForPerf_[perfMode_] = bootArgMode;
            IOLog("LGGramFan: boot-arg lgfanmode=%u selected for perfMode=%u\n",
                  bootArgMode, perfMode_);
        } else {
            IOLog("LGGramFan: ignoring invalid boot-arg lgfanmode=%u\n", bootArgMode);
        }
    }
    desiredMode_ = coolingForPerf_[perfMode_];

    // Discover TFN1, TFN2, LGEC on IOACPIPlane
    discoverAcpiDevices();
    IOLog("LGGramFan: v%s started (XINI=%p TFN1=%p TFN2=%p LGEC=%p perfMode=%u desiredMode=%u)\n",
          LGGRAM_FAN_VERSION_STR, xini_, tfn1_, tfn2_, lgec_, perfMode_, desiredMode_);

    // Probe CPU TjMax via safe rdmsr_carefully(0x1A2) and initialize RAPL (MSR 0x610 + MCHBAR 0x59A0)
    probeCpuTjMax();
    initRaplLocked();
    if (perfMode_ != kLGFanPerfBalanced) {
        applyRaplForPerfModeLocked(perfMode_);
    }

    // Enable XINI WMI/hotkey event reporting via OREP(4, 1)
    IOReturn orepKr = evaluateOrep(true);
    if (orepKr != kIOReturnSuccess) {
        IOLog("LGGramFan: XINI.OREP(4, 1) failed: 0x%x\n", orepKr);
    }

    // Arm 40s (20 * 2s) boot enforce guard to survive late AppleACPIEC LGEC._REG -> N047(0) reset
    lgGramFanEnforceInitBoot(enforceState_);

    // Apply boot cooling mode via TFN2._FSL and refresh telemetry / verify DFAN
    applyCoolingModeLocked(desiredMode_, kLGFanTriggerBoot, false, false);
    IOLog("LGGramFan: boot perf=%u cool=%u (actual=%u DFAN=0x%02x PL1=%umW PL2=%uW RPM=%u src=%u AC=%u CPU=%dC)\n",
          perfMode_, desiredMode_, actualMode_, dfanRaw_, pl1Milliwatts_, pl2Watts_,
          fanRpm_, rpmSourceActive_, acPresent_ ? 1u : 0u, cpuPkgTempC_);

    // Register VirtualSMC fan sensor plugin handler
    vsmcNotifier_ = VirtualSMCAPI::registerHandler(vsmcNotificationHandler, this);
    if (!vsmcNotifier_) {
        IOLog("LGGramFan: VirtualSMCAPI::registerHandler returned null\n");
    }

    // Register IOKit power management for S0ix sleep/wake persistence
    PMinit();
    pmInitialized_ = true;
    provider->joinPMtree(this);
    registerPowerDriver(this, gPowerStates, 2);

    // Start low-frequency 2000ms (0.5 Hz) telemetry refresh timer
    pollTimer_->setTimeoutMS(kLGFanPollIntervalMs);

    registerService();
    return true;
}

void LGGramFan::stop(IOService *provider) {
    if (commandGate_) {
        commandGate_->runAction(stopPrepAction);
    } else {
        stopping_ = true;
        if (pollTimer_) {
            pollTimer_->cancelTimeout();
        }
        restoreBootRaplLocked();
    }

    if (vsmcNotifier_) {
        vsmcNotifier_->remove();
        vsmcNotifier_ = nullptr;
    }

    if (xini_ && orepEnabled_) {
        (void)evaluateOrep(false);
    }

    if (pmInitialized_) {
        PMstop();
        pmInitialized_ = false;
    }

    if (workLoop_) {
        if (pollTimer_) {
            workLoop_->removeEventSource(pollTimer_);
        }
        if (commandGate_) {
            workLoop_->removeEventSource(commandGate_);
        }
    }

    OSSafeReleaseNULL(pollTimer_);
    OSSafeReleaseNULL(commandGate_);
    OSSafeReleaseNULL(workLoop_);

    OSSafeReleaseNULL(mchbarMap_);
    OSSafeReleaseNULL(mchbarDesc_);

    OSSafeReleaseNULL(tfn1_);
    OSSafeReleaseNULL(tfn2_);
    OSSafeReleaseNULL(lgec_);
    OSSafeReleaseNULL(xini_);

    super::stop(provider);
}

void LGGramFan::free() {
    OSSafeReleaseNULL(pollTimer_);
    OSSafeReleaseNULL(commandGate_);
    OSSafeReleaseNULL(workLoop_);
    OSSafeReleaseNULL(mchbarMap_);
    OSSafeReleaseNULL(mchbarDesc_);
    OSSafeReleaseNULL(tfn1_);
    OSSafeReleaseNULL(tfn2_);
    OSSafeReleaseNULL(lgec_);
    OSSafeReleaseNULL(xini_);
    super::free();
}

IOReturn LGGramFan::stopPrepAction(OSObject *owner, void *, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    if (!self) {
        return kIOReturnBadArgument;
    }
    self->stopping_ = true;
    if (self->pollTimer_) {
        self->pollTimer_->cancelTimeout();
    }
    for (uint32_t i = 0u; i < kLGFanMaxClients; ++i) {
        if (self->clients_[i]) {
            self->clients_[i]->clearAsyncRefLocked();
            self->clients_[i] = nullptr;
        }
    }
    self->restoreBootRaplLocked();
    return kIOReturnSuccess;
}

// ============================================================================
// ACPI Discovery & 4-Char Local Method Helpers
// ============================================================================

bool LGGramFan::matchAcpiHid(IOACPIPlatformDevice *dev, const char *hid) {
    if (!dev || !hid) {
        return false;
    }
    const size_t hidLen = strlen(hid);
    OSObject *prop = dev->copyProperty("name");
    if (!prop) {
        return false;
    }

    bool matched = false;
    if (OSData *data = OSDynamicCast(OSData, prop)) {
        const unsigned int len = data->getLength();
        const char *bytes = static_cast<const char *>(data->getBytesNoCopy());
        if (bytes && (len == hidLen || (len == hidLen + 1u && bytes[hidLen] == '\0'))) {
            matched = (memcmp(bytes, hid, hidLen) == 0);
        }
    } else if (OSString *str = OSDynamicCast(OSString, prop)) {
        matched = str->isEqualTo(hid);
    }

    prop->release();
    return matched;
}

void LGGramFan::discoverAcpiDevices() {
    const IORegistryPlane *acpiPlane = IORegistryEntry::getPlane("IOACPIPlane");
    if (!acpiPlane) {
        IOLog("LGGramFan: IOACPIPlane not found\n");
        return;
    }

    IORegistryIterator *iter =
        IORegistryIterator::iterateOver(acpiPlane, kIORegistryIterateRecursively);
    if (!iter) {
        IOLog("LGGramFan: failed to iterate IOACPIPlane\n");
        return;
    }

    bool tfn1Exact = false;
    bool tfn2Exact = false;
    bool lgecExact = false;

    IORegistryEntry *entry = nullptr;
    while ((entry = iter->getNextObject()) != nullptr) {
        IOACPIPlatformDevice *dev = OSDynamicCast(IOACPIPlatformDevice, entry);
        if (!dev) {
            continue;
        }
        const char *name = dev->getName(acpiPlane);

        if (!tfn1Exact) {
            if (name && strcmp(name, "TFN1") == 0) {
                OSSafeReleaseNULL(tfn1_);
                tfn1_ = dev;
                tfn1_->retain();
                tfn1Exact = true;
            } else if (!tfn1_ && matchAcpiHid(dev, "PNP0C0B")) {
                tfn1_ = dev;
                tfn1_->retain();
            }
        }

        if (!tfn2Exact) {
            if (name && strcmp(name, "TFN2") == 0) {
                OSSafeReleaseNULL(tfn2_);
                tfn2_ = dev;
                tfn2_->retain();
                tfn2Exact = true;
            } else if (!tfn2_ && matchAcpiHid(dev, "INTC1048")) {
                tfn2_ = dev;
                tfn2_->retain();
            }
        }

        if (!lgecExact) {
            if (name && strcmp(name, "LGEC") == 0) {
                OSSafeReleaseNULL(lgec_);
                lgec_ = dev;
                lgec_->retain();
                lgecExact = true;
            } else if (!lgec_ && matchAcpiHid(dev, "PNP0C09")) {
                lgec_ = dev;
                lgec_->retain();
            }
        }

        if (tfn1Exact && tfn2Exact && lgecExact) {
            break;
        }
    }

    iter->release();
}

IOReturn LGGramFan::evaluateOrep(bool enable) {
    if (!xini_) {
        return kIOReturnNotReady;
    }
    OSNumber *arg0 = OSNumber::withNumber(4ULL, 32u);
    OSNumber *arg1 = OSNumber::withNumber(enable ? 1ULL : 0ULL, 32u);
    if (!arg0 || !arg1) {
        OSSafeReleaseNULL(arg0);
        OSSafeReleaseNULL(arg1);
        return kIOReturnNoMemory;
    }
    OSObject *params[2] = { arg0, arg1 };
    UInt32 result = 0u;
    const IOReturn kr = xini_->evaluateInteger("OREP", &result, params, 2u);
    arg0->release();
    arg1->release();

    if (kr == kIOReturnSuccess) {
        orepEnabled_ = enable;
    } else if (!enable) {
        orepEnabled_ = false;
    }
    return kr;
}

IOReturn LGGramFan::evaluateFsl(uint32_t mode) {
    if (!tfn2_) {
        return kIOReturnNotReady;
    }
    const uint32_t level = lgGramFanModeToFslLevel(mode);
    OSNumber *lvlObj = OSNumber::withNumber(static_cast<uint64_t>(level), 32u);
    if (!lvlObj) {
        return kIOReturnNoMemory;
    }
    OSObject *params[1] = { lvlObj };
    const IOReturn kr = tfn2_->evaluateObject("_FSL", nullptr, params, 1u);
    lvlObj->release();
    return kr;
}

IOReturn LGGramFan::evaluateFst(uint32_t &outRawTier, uint32_t &outRawRpm) {
    if (!tfn1_) {
        return kIOReturnNotReady;
    }
    OSObject *resObj = nullptr;
    const IOReturn kr = tfn1_->evaluateObject("_FST", &resObj);
    if (kr != kIOReturnSuccess || !resObj) {
        OSSafeReleaseNULL(resObj);
        return (kr != kIOReturnSuccess) ? kr : kIOReturnError;
    }

    IOReturn status = kIOReturnBadMedia;
    if (OSArray *arr = OSDynamicCast(OSArray, resObj)) {
        if (arr->getCount() >= 3u) {
            OSNumber *tierNum = OSDynamicCast(OSNumber, arr->getObject(1u));
            OSNumber *rpmNum  = OSDynamicCast(OSNumber, arr->getObject(2u));
            if (tierNum && rpmNum) {
                outRawTier = tierNum->unsigned32BitValue();
                outRawRpm  = rpmNum->unsigned32BitValue();
                status     = kIOReturnSuccess;
            }
        }
    }

    resObj->release();
    return status;
}

IOReturn LGGramFan::evaluateEcrx(uint32_t ecOffset, uint32_t &outByte) {
    if (!lgec_) {
        return kIOReturnNotReady;
    }
    OSNumber *offObj = OSNumber::withNumber(static_cast<uint64_t>(ecOffset), 32u);
    if (!offObj) {
        return kIOReturnNoMemory;
    }
    OSObject *params[1] = { offObj };
    UInt32 val32 = 0u;
    const IOReturn kr = lgec_->evaluateInteger("ECRX", &val32, params, 1u);
    offObj->release();

    if (kr == kIOReturnSuccess) {
        outByte = val32 & 0xFFu;
    }
    return kr;
}

IOReturn LGGramFan::evaluateWed(uint32_t notifyCode, uint32_t &outEventCode) {
    if (!xini_) {
        return kIOReturnNotReady;
    }
    OSNumber *argObj = OSNumber::withNumber(static_cast<uint64_t>(notifyCode), 32u);
    if (!argObj) {
        return kIOReturnNoMemory;
    }
    OSObject *params[1] = { argObj };
    UInt32 evt32 = 0u;
    const IOReturn kr = xini_->evaluateInteger("_WED", &evt32, params, 1u);
    argObj->release();

    if (kr == kIOReturnSuccess) {
        outEventCode = evt32;
    }
    return kr;
}

// ============================================================================
// Safe CPU Package Die Temperature via rdmsr_carefully
// ============================================================================

void LGGramFan::probeCpuTjMax() {
    uint32_t lo = 0u;
    uint32_t hi = 0u;
    if (rdmsr_carefully(kLGFanMsrTemperatureTarget, &lo, &hi) == 0) {
        const uint64_t msrVal = (static_cast<uint64_t>(hi) << 32u) | lo;
        tjMaxC_ = lgGramFanDecodeTjMax(msrVal);
    } else {
        tjMaxC_ = kLGFanDefaultTjMaxC;
    }
}

int32_t LGGramFan::readCpuPkgTempC() const {
    uint32_t lo = 0u;
    uint32_t hi = 0u;
    if (rdmsr_carefully(kLGFanMsrPkgThermStatus, &lo, &hi) != 0) {
        return -1;
    }
    const uint64_t msrVal = (static_cast<uint64_t>(hi) << 32u) | lo;
    return lgGramFanDecodeCpuPkgTemp(tjMaxC_, msrVal);
}

// ============================================================================
// Intel RAPL Performance Mode Control (MSR 0x610 + MCHBAR + 0x59A0)
// ============================================================================

bool LGGramFan::readRaplMmio64Locked(uint64_t &outVal) const {
    if (!mchbarMap_) {
        return false;
    }
    const IOVirtualAddress vaddr = mchbarMap_->getVirtualAddress();
    if (vaddr == 0 || (vaddr & 0x3u) != 0u) {
        return false;
    }
    volatile uint32_t *regs = reinterpret_cast<volatile uint32_t *>(vaddr);
    const uint32_t lo = regs[0];
    __asm__ volatile("" ::: "memory");
    const uint32_t hi = regs[1];
    if (lo == 0xFFFFFFFFu && hi == 0xFFFFFFFFu) {
        return false;
    }
    outVal = (static_cast<uint64_t>(hi) << 32u) | static_cast<uint64_t>(lo);
    return true;
}

void LGGramFan::writeRaplMmio64Locked(uint64_t val) {
    if (!mchbarMap_ || !raplMmioReadable_ || raplMmioLocked_) {
        return;
    }
    const IOVirtualAddress vaddr = mchbarMap_->getVirtualAddress();
    if (vaddr == 0 || (vaddr & 0x3u) != 0u) {
        return;
    }
    uint64_t liveVal = 0ULL;
    if (readRaplMmio64Locked(liveVal) && ((liveVal >> 63u) != 0ULL)) {
        raplMmioLocked_  = true;
        mmio59A0Current_ = liveVal;
        return;
    }
    val &= ~(1ULL << 63u); // NEVER set LOCK bit 63
    volatile uint32_t *regs = reinterpret_cast<volatile uint32_t *>(vaddr);
    regs[0] = static_cast<uint32_t>(val & 0xFFFFFFFFULL);
    __asm__ volatile("" ::: "memory");
    regs[1] = static_cast<uint32_t>(val >> 32u);
    __asm__ volatile("" ::: "memory");
}

void LGGramFan::writeRaplMsr64Locked(uint64_t val) {
    if (!raplMsrReadable_ || raplMsrLocked_) {
        return;
    }
    uint32_t lo = 0u;
    uint32_t hi = 0u;
    if (rdmsr_carefully(kLGFanMsrPkgPowerLimit, &lo, &hi) != 0) {
        return;
    }
    const uint64_t liveVal = (static_cast<uint64_t>(hi) << 32u) | static_cast<uint64_t>(lo);
    if ((liveVal >> 63u) != 0ULL) {
        raplMsrLocked_ = true;
        msr610Current_ = liveVal;
        return;
    }
    val &= ~(1ULL << 63u); // NEVER set LOCK bit 63
    wrmsr64(kLGFanMsrPkgPowerLimit, val);
}

void LGGramFan::initRaplMchbarLocked() {
    if (raplMcFound_) {
        return;
    }
    OSDictionary *matching = IOService::serviceMatching("IOPCIDevice");
    if (!matching) {
        return;
    }
    OSIterator *iter = IOService::getMatchingServices(matching);
    matching->release();
    if (!iter) {
        return;
    }

    IOPCIDevice *mc = nullptr;
    OSObject *obj = nullptr;
    while ((obj = iter->getNextObject()) != nullptr) {
        IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, obj);
        if (pci && pci->getBusNumber() == 0u && pci->getDeviceNumber() == 0u &&
            pci->getFunctionNumber() == 0u) {
            mc = pci;
            break;
        }
    }

    if (mc) {
        raplMcFound_ = true;
        const uint32_t barLo = mc->configRead32(static_cast<UInt8>(0x48u));
        const uint32_t barHi = mc->configRead32(static_cast<UInt8>(0x4Cu));
        if ((barLo & 1u) != 0u) {
            const uint64_t phys =
                (static_cast<uint64_t>(barHi) << 32u) |
                (static_cast<uint64_t>(barLo) & ~0x7FFFULL);
            if (phys >= 0x80000000ULL && phys < 0x10000000000ULL &&
                phys != 0xFFFFFFFFFFFF8000ULL) {
                mchbarPhys_ = phys;
                mchbarDesc_ = IOMemoryDescriptor::withPhysicalAddress(
                    static_cast<IOPhysicalAddress>(phys + kLGFanMchbarRaplOffset),
                    8u, kIODirectionInOut);
                if (mchbarDesc_) {
                    mchbarMap_ = mchbarDesc_->map(kIOMapInhibitCache);
                    if (mchbarMap_) {
                        uint64_t mmioVal = 0ULL;
                        if (readRaplMmio64Locked(mmioVal)) {
                            mmio59A0Boot_     = mmioVal;
                            mmio59A0Current_  = mmioVal;
                            raplMmioReadable_ = true;
                            raplMmioLocked_   = ((mmioVal >> 63u) != 0ULL);
                        }
                    }
                }
            }
        }
    }

    iter->release();
}

void LGGramFan::initRaplLocked() {
    uint32_t lo = 0u;
    uint32_t hi = 0u;
    if (rdmsr_carefully(kLGFanMsrRaplPowerUnit, &lo, &hi) == 0) {
        const uint32_t shift = lo & 0x0Fu;
        if (shift <= kLGFanRaplMaxShift) {
            raplPowerUnitShift_ = shift;
        }
    }

    if (rdmsr_carefully(kLGFanMsrPkgPowerLimit, &lo, &hi) == 0) {
        msr610Boot_      = (static_cast<uint64_t>(hi) << 32u) | static_cast<uint64_t>(lo);
        msr610Current_   = msr610Boot_;
        raplMsrReadable_ = true;
        raplMsrLocked_   = ((msr610Boot_ >> 63u) != 0ULL);
    }

    initRaplMchbarLocked();
    if (!raplMcFound_) {
        raplMcRetryTicks_ = kLGFanBootEnforceTicks;
    }

    updateRaplPowerCacheLocked();
    IOLog("LGGramFan: RAPL shift=%u msr610=0x%llx(locked=%u) mchbar=0x%llx mmio59A0=0x%llx(locked=%u)\n",
          raplPowerUnitShift_,
          static_cast<unsigned long long>(msr610Boot_), raplMsrLocked_ ? 1u : 0u,
          static_cast<unsigned long long>(mchbarPhys_),
          static_cast<unsigned long long>(mmio59A0Boot_), raplMmioLocked_ ? 1u : 0u);
}

void LGGramFan::refreshRaplLiveLocked() {
    if (raplMsrReadable_) {
        uint32_t lo = 0u;
        uint32_t hi = 0u;
        if (rdmsr_carefully(kLGFanMsrPkgPowerLimit, &lo, &hi) == 0) {
            msr610Current_ = (static_cast<uint64_t>(hi) << 32u) | static_cast<uint64_t>(lo);
            if ((msr610Current_ >> 63u) != 0ULL) {
                raplMsrLocked_ = true;
            }
        }
    }
    if (raplMmioReadable_) {
        uint64_t mmioVal = 0ULL;
        if (readRaplMmio64Locked(mmioVal)) {
            mmio59A0Current_ = mmioVal;
            if ((mmio59A0Current_ >> 63u) != 0ULL) {
                raplMmioLocked_ = true;
            }
        }
    }
    updateRaplPowerCacheLocked();
}

void LGGramFan::updateRaplPowerCacheLocked() {
    lgGramRaplEffectiveLimits(raplMsrReadable_, msr610Current_,
                              raplMmioReadable_, mmio59A0Current_,
                              raplPowerUnitShift_,
                              pl1Milliwatts_, pl2Watts_);
}

void LGGramFan::applyRaplForPerfModeLocked(uint32_t perfMode) {
    if (!raplMcFound_) {
        initRaplMchbarLocked();
    }

    if (perfMode == kLGFanPerfBalanced) {
        // Restore exact BIOS factory default registers
        writeRaplMsr64Locked(msr610Boot_);
        writeRaplMmio64Locked(mmio59A0Boot_);
    } else {
        uint32_t bootPl1Mw = 0u;
        uint32_t bootPl2W  = 0u;
        lgGramRaplEffectiveLimits(raplMsrReadable_, msr610Boot_,
                                  raplMmioReadable_, mmio59A0Boot_,
                                  raplPowerUnitShift_,
                                  bootPl1Mw, bootPl2W);
        const uint32_t bootPl1W = (bootPl1Mw + 500u) / 1000u;

        uint32_t targetPl1W = 0u;
        uint32_t targetPl2W = 0u;
        lgGramPerfTargetWatts(perfMode, bootPl1W, bootPl2W, targetPl1W, targetPl2W);

        if (raplMsrReadable_ && !raplMsrLocked_) {
            const uint64_t newMsr = lgGramRaplBuildReg(msr610Boot_, raplPowerUnitShift_,
                                                       targetPl1W, targetPl2W);
            writeRaplMsr64Locked(newMsr);
        }
        if (raplMmioReadable_ && !raplMmioLocked_) {
            const uint64_t newMmio = lgGramRaplBuildReg(mmio59A0Boot_, raplPowerUnitShift_,
                                                        targetPl1W, targetPl2W);
            writeRaplMmio64Locked(newMmio);
        }
    }

    refreshRaplLiveLocked();
    IOLog("LGGramFan: RAPL perfMode=%u -> PL1=%umW PL2=%uW (msr610=0x%llx mmio59A0=0x%llx)\n",
          perfMode, pl1Milliwatts_, pl2Watts_,
          static_cast<unsigned long long>(msr610Current_),
          static_cast<unsigned long long>(mmio59A0Current_));
}

void LGGramFan::restoreBootRaplLocked() {
    if (raplMsrReadable_ && !raplMsrLocked_) {
        writeRaplMsr64Locked(msr610Boot_);
    }
    if (raplMmioReadable_ && !raplMmioLocked_) {
        writeRaplMmio64Locked(mmio59A0Boot_);
    }
}

// ============================================================================
// Telemetry, Diagnostics & Mode Application (Gated)
// ============================================================================

uint32_t LGGramFan::packCoolingMapLocked() const {
    return lgGramPackCoolingMap(coolingForPerf_[kLGFanPerfEco],
                                coolingForPerf_[kLGFanPerfBalanced],
                                coolingForPerf_[kLGFanPerfPerformance],
                                pl2Watts_);
}

void LGGramFan::refreshTelemetryLocked() {
    uint32_t rawTier = 0u;
    uint32_t rawRpm  = 0u;
    fstKr_ = evaluateFst(rawTier, rawRpm);
    if (fstKr_ == kIOReturnSuccess) {
        fstRawTier_ = rawTier;
        fstRawRpm_  = rawRpm;
    } else {
        fstRawTier_ = 0u;
        fstRawRpm_  = 0u;
    }

    uint32_t resolvedRpm  = 0u;
    uint32_t resolvedKind = kLGFanRpmActiveNone;

    if (rpmSourceConfig_ == kLGFanRpmSourceAuto) {
        const uint32_t clampedFst = static_cast<uint32_t>(lgGramFanClampRpm(fstRawRpm_));
        if (fstKr_ == kIOReturnSuccess && clampedFst > 0u) {
            // Fast path: TFN1._FST already supplied a live RPM; skip extra EC reads.
            resolvedRpm  = clampedFst;
            resolvedKind = kLGFanRpmActiveFst;
        } else {
            uint32_t vB4 = 0u;
            uint32_t vB5 = 0u;
            uint32_t vCB = 0u;
            uint32_t vAE = 0u;
            uint32_t vAF = 0u;
            if (evaluateEcrx(kLGFanEcRegFspdLo, vB4) == kIOReturnSuccess) {
                ecB4FspdLo_ = static_cast<uint8_t>(vB4);
            }
            if (evaluateEcrx(kLGFanEcRegFspdHi, vB5) == kIOReturnSuccess) {
                ecB5FspdHi_ = static_cast<uint8_t>(vB5);
            }
            if (evaluateEcrx(kLGFanEcRegFrpm, vCB) == kIOReturnSuccess) {
                ecCBFrpm_ = static_cast<uint8_t>(vCB);
            }
            if (evaluateEcrx(kLGFanEcRegCfsh, vAE) == kIOReturnSuccess) {
                ecAECfsh_ = static_cast<uint8_t>(vAE);
            }
            if (evaluateEcrx(kLGFanEcRegCfsp, vAF) == kIOReturnSuccess) {
                ecAFCfsp_ = static_cast<uint8_t>(vAF);
            }
            lgGramFanResolveAutoRpm(static_cast<int32_t>(fstKr_),
                                    fstRawRpm_,
                                    static_cast<uint8_t>(vB4),
                                    static_cast<uint8_t>(vB5),
                                    static_cast<uint8_t>(vCB),
                                    static_cast<uint8_t>(vAE),
                                    static_cast<uint8_t>(vAF),
                                    resolvedRpm,
                                    resolvedKind);
        }
    } else if (rpmSourceConfig_ == kLGFanRpmSourceFst) {
        if (fstKr_ == kIOReturnSuccess) {
            resolvedRpm  = static_cast<uint32_t>(lgGramFanClampRpm(fstRawRpm_));
            resolvedKind = kLGFanRpmActiveFst;
        }
    } else {
        uint32_t b0 = 0u;
        uint32_t b1 = 0u;
        const IOReturn kr0 = evaluateEcrx(rpmCustomOffset_, b0);
        IOReturn kr1 = kIOReturnSuccess;
        if (kr0 == kIOReturnSuccess && lgGramFanRpmSourceIs16Bit(rpmSourceConfig_)) {
            kr1 = evaluateEcrx(rpmCustomOffset_ + 1u, b1);
        }
        if (kr0 == kIOReturnSuccess && kr1 == kIOReturnSuccess) {
            resolvedRpm  = lgGramFanDecodeCustomRpm(rpmSourceConfig_,
                                                    static_cast<uint8_t>(b0),
                                                    static_cast<uint8_t>(b1));
            resolvedKind = kLGFanRpmActiveCustom;
        }
    }

    rpmSourceActive_ = resolvedKind;
    fanRpm_          = resolvedRpm;
    fanTier_         = (resolvedKind == kLGFanRpmActiveFst)
                       ? lgGramFanClampTier(fstRawTier_)
                       : lgGramFanTierFromRpm(resolvedRpm);

    atomic_store_explicit(&gCachedRpm, fanRpm_, memory_order_relaxed);
    atomic_store_explicit(&gCachedTargetRpm, fanRpm_, memory_order_relaxed);

    uint32_t val = 0u;
    if (evaluateEcrx(kLGFanEcRegAcPresent, val) == kIOReturnSuccess) {
        acPresent_ = ((val & 0x01u) != 0u);
    }
    if (evaluateEcrx(kLGFanEcRegDfan, val) == kIOReturnSuccess) {
        dfanRaw_    = val;
        actualMode_ = lgGramFanDfanToMode(dfanRaw_, acPresent_);
        lowApplied_ = (actualMode_ == kLGFanModeLow &&
                       dfanRaw_ == lgGramFanModeToDfanByte(kLGFanModeLow));
    }
    if (evaluateEcrx(kLGFanEcRegTmp1, val) == kIOReturnSuccess) {
        ecTmp1C_ = lgGramFanDecodeEcTemp(val);
    }
    if (evaluateEcrx(kLGFanEcRegTmp2, val) == kIOReturnSuccess) {
        ecTmp2C_ = lgGramFanDecodeEcTemp(val);
    }
    if (evaluateEcrx(kLGFanEcRegGtmp, val) == kIOReturnSuccess) {
        ecGtmpC_ = lgGramFanDecodeEcTemp(val);
    }

    cpuPkgTempC_ = readCpuPkgTempC();
    refreshRaplLiveLocked();
}

void LGGramFan::refreshDiagEcBytesLocked() {
    uint32_t val = 0u;
    if (evaluateEcrx(kLGFanEcRegFnlk,   val) == kIOReturnSuccess) ec73Fnlk_   = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegDptf,   val) == kIOReturnSuccess) ecAADptf_   = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegCfsh,   val) == kIOReturnSuccess) ecAECfsh_   = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegCfsp,   val) == kIOReturnSuccess) ecAFCfsp_   = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegFspdLo, val) == kIOReturnSuccess) ecB4FspdLo_ = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegFspdHi, val) == kIOReturnSuccess) ecB5FspdHi_ = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegFmod,   val) == kIOReturnSuccess) ecC2Fmod_   = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegRpm2,   val) == kIOReturnSuccess) ecCARpm2_   = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegFrpm,   val) == kIOReturnSuccess) ecCBFrpm_   = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegTmod,   val) == kIOReturnSuccess) ecCETmod_   = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegFnkn,   val) == kIOReturnSuccess) ecE4Fnkn_   = static_cast<uint8_t>(val);
    if (evaluateEcrx(kLGFanEcRegFnst,   val) == kIOReturnSuccess) ecE7Fnst_   = static_cast<uint8_t>(val);
}

void LGGramFan::fillStatusLocked(LGGramFanStatus &outStatus) const {
    memset(&outStatus, 0, sizeof(outStatus));
    outStatus.version          = LGGRAM_FAN_API_VERSION;
    outStatus.desiredMode      = desiredMode_;
    outStatus.actualMode       = actualMode_;
    outStatus.dfanRaw          = dfanRaw_;
    outStatus.fanRpm           = fanRpm_;
    outStatus.fanTier          = fanTier_;
    outStatus.cpuPkgTempC      = cpuPkgTempC_;
    outStatus.ecTmp1C          = ecTmp1C_;
    outStatus.ecTmp2C          = ecTmp2C_;
    outStatus.ecGtmpC          = ecGtmpC_;
    outStatus.lastNotifyCode   = lastNotifyCode_;
    outStatus.lastEventCode    = lastEventCode_;
    outStatus.hotkeyCount      = hotkeyCount_;
    outStatus.changeSeq        = changeSeq_;
    outStatus.triggerSource    = triggerSource_;
    outStatus.perfMode         = perfMode_;
    outStatus.lastChangeKind   = lastChangeKind_;
    outStatus.pl1Milliwatts    = pl1Milliwatts_;
    outStatus.coolingMapPacked = packCoolingMapLocked();

    uint32_t flags = 0u;
    if (tfn1_)                                                           flags |= kLGFanFlagTfn1Ready;
    if (tfn2_)                                                           flags |= kLGFanFlagTfn2Ready;
    if (lgec_)                                                           flags |= kLGFanFlagLgecReady;
    if (orepEnabled_)                                                    flags |= kLGFanFlagOrepEnabled;
    if (atomic_load_explicit(&vsmcRegistered_, memory_order_relaxed))    flags |= kLGFanFlagVsmcRegistered;
    if (acPresent_)                                                      flags |= kLGFanFlagAcPresent;
    if (lowApplied_)                                                     flags |= kLGFanFlagLowApplied;
    if (raplMsrReadable_ && !raplMsrLocked_)                             flags |= kLGFanFlagRaplMsrWritable;
    if (raplMmioReadable_ && !raplMmioLocked_)                           flags |= kLGFanFlagRaplMmioWritable;
    outStatus.flags = flags;
}

void LGGramFan::fillDiagLocked(LGGramFanDiag &outDiag) const {
    memset(&outDiag, 0, sizeof(outDiag));
    outDiag.version            = LGGRAM_FAN_API_VERSION;
    outDiag.fstKr              = static_cast<int32_t>(fstKr_);
    outDiag.fstRawRpm          = fstRawRpm_;
    outDiag.fstRawTier         = fstRawTier_;
    outDiag.rpmSourceConfig    = rpmSourceConfig_;
    outDiag.rpmSourceActive    = rpmSourceActive_;
    outDiag.rpmCustomOffset    = rpmCustomOffset_;
    outDiag.bootEnforceCount   = bootEnforceCount_;
    outDiag.anyNotifyCount     = anyNotifyCount_;
    outDiag.lastRawNotifyCode  = lastRawNotifyCode_;
    outDiag.ec73Fnlk           = ec73Fnlk_;
    outDiag.ecAADptf           = ecAADptf_;
    outDiag.ecAECfsh           = ecAECfsh_;
    outDiag.ecAFCfsp           = ecAFCfsp_;
    outDiag.ecB4FspdLo         = ecB4FspdLo_;
    outDiag.ecB5FspdHi         = ecB5FspdHi_;
    outDiag.ecC2Fmod           = ecC2Fmod_;
    outDiag.ecCARpm2           = ecCARpm2_;
    outDiag.ecCBFrpm           = ecCBFrpm_;
    outDiag.ecCETmod           = ecCETmod_;
    outDiag.ecE4Fnkn           = ecE4Fnkn_;
    outDiag.ecE7Fnst           = ecE7Fnst_;
    outDiag.raplPowerUnitShift = raplPowerUnitShift_;

    uint32_t rFlags = 0u;
    if (raplMsrReadable_)  rFlags |= kLGFanRaplMsrReadable;
    if (raplMsrLocked_)    rFlags |= kLGFanRaplMsrLocked;
    if (raplMmioReadable_) rFlags |= kLGFanRaplMmioReadable;
    if (raplMmioLocked_)   rFlags |= kLGFanRaplMmioLocked;
    if (raplMcFound_)      rFlags |= kLGFanRaplMcFound;
    outDiag.raplFlags       = rFlags;
    outDiag.mchbarPhysLo    = static_cast<uint32_t>(mchbarPhys_ & 0xFFFFFFFFULL);
    outDiag.msr610Boot      = msr610Boot_;
    outDiag.msr610Current   = msr610Current_;
    outDiag.mmio59A0Boot    = mmio59A0Boot_;
    outDiag.mmio59A0Current = mmio59A0Current_;
}

IOReturn LGGramFan::applyCoolingModeLocked(uint32_t mode, uint32_t trigger, bool isHotkey,
                                           bool notifyClients) {
    if (!lgGramFanIsValidMode(mode)) {
        return kIOReturnBadArgument;
    }
    const IOReturn kr = evaluateFsl(mode);
    if (kr != kIOReturnSuccess) {
        IOLog("LGGramFan: TFN2._FSL(mode=%u level=%u) failed: 0x%x\n",
              mode, lgGramFanModeToFslLevel(mode), kr);
    }

    coolingForPerf_[perfMode_] = mode;
    desiredMode_               = mode;
    lastChangeKind_            = kLGFanChangeCooling;
    triggerSource_             = trigger;
    changeSeq_++;
    if (isHotkey) {
        hotkeyCount_++;
    }

    refreshTelemetryLocked();

    if (notifyClients) {
        notifyAsyncClientsLocked();
    }
    return kr;
}

IOReturn LGGramFan::applyPerfModeLocked(uint32_t perfMode, uint32_t trigger, bool isHotkey,
                                        bool notifyClients) {
    if (!lgGramFanIsValidPerfMode(perfMode)) {
        return kIOReturnBadArgument;
    }

    perfMode_ = perfMode;
    applyRaplForPerfModeLocked(perfMode_);

    const uint32_t targetCool = coolingForPerf_[perfMode_];
    const IOReturn kr = evaluateFsl(targetCool);
    if (kr != kIOReturnSuccess) {
        IOLog("LGGramFan: TFN2._FSL(mode=%u level=%u) failed during perf switch: 0x%x\n",
              targetCool, lgGramFanModeToFslLevel(targetCool), kr);
    }

    desiredMode_    = targetCool;
    lastChangeKind_ = kLGFanChangePerformance;
    triggerSource_  = trigger;
    changeSeq_++;
    if (isHotkey) {
        hotkeyCount_++;
    }

    refreshTelemetryLocked();

    IOLog("LGGramFan: perfMode=%u coolMode=%u (DFAN=0x%02x) PL1=%umW PL2=%uW trigger=%u\n",
          perfMode_, desiredMode_, dfanRaw_, pl1Milliwatts_, pl2Watts_, triggerSource_);

    if (notifyClients) {
        notifyAsyncClientsLocked();
    }
    return kr;
}

bool LGGramFan::hasActiveAsyncClientLocked() const {
    for (uint32_t i = 0u; i < kLGFanMaxClients; ++i) {
        if (clients_[i] && clients_[i]->hasAsyncLocked()) {
            return true;
        }
    }
    return false;
}

bool LGGramFan::notifyFirstAsyncClientLocked(uint32_t changeKind, uint32_t trigger) {
    io_user_reference_t args[kLGFanAsyncArgCount] {};
    lgGramFanPackAsyncArgs(desiredMode_,
                           perfMode_,
                           changeKind,
                           pl1Milliwatts_,
                           pl2Watts_,
                           fanRpm_,
                           dfanRaw_,
                           packCoolingMapLocked(),
                           cpuPkgTempC_,
                           ecTmp1C_,
                           ecTmp2C_,
                           trigger,
                           changeSeq_,
                           args);

    for (uint32_t i = 0u; i < kLGFanMaxClients; ++i) {
        LGGramFanUserClient *client = clients_[i];
        if (!client || !client->hasAsyncLocked()) {
            continue;
        }
        const IOReturn kr = client->deliverAsyncNotificationLocked(args, kLGFanAsyncArgCount);
        if (kr == MACH_SEND_INVALID_DEST) {
            IOLog("LGGramFan: dropping stale async wake port for client slot %u\n", i);
            client->clearAsyncRefLocked();
            continue;
        }
        return (kr == kIOReturnSuccess);
    }
    return false;
}

void LGGramFan::notifyAsyncClientsLocked() {
    io_user_reference_t args[kLGFanAsyncArgCount] {};
    lgGramFanPackAsyncArgs(desiredMode_,
                           perfMode_,
                           lastChangeKind_,
                           pl1Milliwatts_,
                           pl2Watts_,
                           fanRpm_,
                           dfanRaw_,
                           packCoolingMapLocked(),
                           cpuPkgTempC_,
                           ecTmp1C_,
                           ecTmp2C_,
                           triggerSource_,
                           changeSeq_,
                           args);

    for (uint32_t i = 0u; i < kLGFanMaxClients; ++i) {
        LGGramFanUserClient *client = clients_[i];
        if (!client || !client->hasAsyncLocked()) {
            continue;
        }
        const IOReturn kr = client->deliverAsyncNotificationLocked(args, kLGFanAsyncArgCount);
        if (kr == MACH_SEND_INVALID_DEST) {
            IOLog("LGGramFan: dropping stale async wake port for client slot %u\n", i);
            client->clearAsyncRefLocked();
        }
    }
}

// ============================================================================
// Periodic 2000ms (0.5 Hz) Polling Timer + Boot/Wake Enforce Guard
// ============================================================================

void LGGramFan::pollTimerAction(OSObject *owner, IOTimerEventSource *) {
    if (LGGramFan *self = OSDynamicCast(LGGramFan, owner)) {
        self->pollTimerFired();
    }
}

void LGGramFan::pollTimerFired() {
    if (stopping_ || isSleeping_) {
        return;
    }

    if (!raplMcFound_ && raplMcRetryTicks_ > 0u) {
        raplMcRetryTicks_--;
        initRaplMchbarLocked();
        if (raplMcFound_) {
            IOLog("LGGramFan: deferred MC@0 discovered: mchbar=0x%llx mmio59A0=0x%llx(locked=%u)\n",
                  static_cast<unsigned long long>(mchbarPhys_),
                  static_cast<unsigned long long>(mmio59A0Boot_),
                  raplMmioLocked_ ? 1u : 0u);
            if (perfMode_ != kLGFanPerfBalanced) {
                applyRaplForPerfModeLocked(perfMode_);
            }
        }
    }

    refreshTelemetryLocked();

    if (lgGramFanEnforceTick(enforceState_, desiredMode_, dfanRaw_)) {
        const uint32_t oldDfan = dfanRaw_;
        (void)evaluateFsl(desiredMode_);
        bootEnforceCount_++;

        uint32_t newDfan = 0u;
        if (evaluateEcrx(kLGFanEcRegDfan, newDfan) == kIOReturnSuccess) {
            dfanRaw_    = newDfan;
            actualMode_ = lgGramFanDfanToMode(dfanRaw_, acPresent_);
            lowApplied_ = (actualMode_ == kLGFanModeLow &&
                           dfanRaw_ == lgGramFanModeToDfanByte(kLGFanModeLow));
        }
        IOLog("LGGramFan: enforced mode=%u DFAN 0x%02x -> 0x%02x (count=%u)\n",
              desiredMode_, oldDfan, dfanRaw_, bootEnforceCount_);
    }

    if (!stopping_ && !isSleeping_ && pollTimer_) {
        pollTimer_->setTimeoutMS(kLGFanPollIntervalMs);
    }
}

// ============================================================================
// Power Management (S0ix Sleep/Wake Persistence)
// ============================================================================

IOReturn LGGramFan::setPowerState(unsigned long powerStateOrdinal, IOService *) {
    if (commandGate_ && !stopping_) {
        commandGate_->runAction(setPowerStateAction,
                                reinterpret_cast<void *>(static_cast<uintptr_t>(powerStateOrdinal)));
    }
    return kIOPMAckImplied;
}

IOReturn LGGramFan::setPowerStateAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    if (!self) {
        return kIOReturnBadArgument;
    }
    return self->setPowerStateLocked(static_cast<unsigned long>(reinterpret_cast<uintptr_t>(arg0)));
}

IOReturn LGGramFan::setPowerStateLocked(unsigned long powerStateOrdinal) {
    if (stopping_) {
        return kIOReturnSuccess;
    }

    if (powerStateOrdinal == 0ul) {
        // Entering sleep: cancel periodic timer for ZERO S0ix timer wakeups
        isSleeping_ = true;
        if (pollTimer_) {
            pollTimer_->cancelTimeout();
        }
        return kIOReturnSuccess;
    }

    // Resuming awake (state 1)
    const bool wasSleeping = isSleeping_;
    isSleeping_ = false;

    if (wasSleeping) {
        // 1. Re-enable XINI hotkey notifications after wake
        const IOReturn orepKr = evaluateOrep(true);
        if (orepKr != kIOReturnSuccess) {
            IOLog("LGGramFan: wake XINI.OREP(4, 1) failed: 0x%x\n", orepKr);
        }

        // 2. Re-apply active Performance Mode RAPL limits (MSR 0x610 + MCHBAR 0x59A0)
        applyRaplForPerfModeLocked(perfMode_);

        // 3. Check EC DFAN (0xCF) and restore desiredMode_ if firmware reset it
        const uint32_t expectedDfan = lgGramFanModeToDfanByte(desiredMode_);
        uint32_t currentDfan = 0xFFu;
        const IOReturn dfanKr = evaluateEcrx(kLGFanEcRegDfan, currentDfan);
        if (dfanKr != kIOReturnSuccess || currentDfan != expectedDfan) {
            bootEnforceCount_++;
            IOLog("LGGramFan: wake restore DFAN=0x%02x (kr=0x%x) -> re-applying mode %u (0x%02x)\n",
                  currentDfan, dfanKr, desiredMode_, expectedDfan);
            (void)applyCoolingModeLocked(desiredMode_, kLGFanTriggerWake, false, true);
        } else {
            refreshTelemetryLocked();
        }

        // 4. Arm 12s (6 * 2s) post-wake enforce guard in case EC resets DFAN after wake
        lgGramFanEnforceOnWake(enforceState_);
    }

    if (!stopping_ && pollTimer_) {
        pollTimer_->setTimeoutMS(kLGFanPollIntervalMs);
    }
    return kIOReturnSuccess;
}

// ============================================================================
// ACPI Hotkey & Diagnostic Notification Handler (ALL XINI notifications)
// ============================================================================

IOReturn LGGramFan::message(UInt32 type, IOService *provider, void *argument) {
    if (type == kIOACPIMessageDeviceNotification && argument != nullptr &&
        (provider == nullptr || provider == xini_)) {
        const uint32_t notifyCode = *static_cast<const uint32_t *>(argument);
        if (commandGate_ && !stopping_) {
            commandGate_->runAction(handleAcpiNotifyAction,
                                    reinterpret_cast<void *>(static_cast<uintptr_t>(notifyCode)));
            return kIOReturnSuccess;
        }
    }
    return super::message(type, provider, argument);
}

IOReturn LGGramFan::handleAcpiNotifyAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    if (!self) {
        return kIOReturnBadArgument;
    }
    return self->handleAcpiNotifyLocked(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(arg0)));
}

IOReturn LGGramFan::handleAcpiNotifyLocked(uint32_t notifyCode) {
    if (stopping_ || !xini_) {
        return kIOReturnNotReady;
    }

    anyNotifyCount_++;
    lastRawNotifyCode_ = notifyCode;

    if (notifyCode != kLGFanNotifyMisc && notifyCode != kLGFanNotifyLegacy) {
        // Rate-limited diagnostic log for any non-WMI XINI notification (e.g. 0x81, 0xC0, 0x10, 0x20)
        if (nonWmiLogCount_ < 32u ||
            (notifyCode != lastNonWmiNotify_ && nonWmiLogCount_ < 128u)) {
            nonWmiLogCount_++;
            lastNonWmiNotify_ = notifyCode;
            IOLog("LGGramFan: ACPI non-WMI notify=0x%x (count=%u)\n",
                  notifyCode, anyNotifyCount_);
        }
        return kIOReturnSuccess;
    }

    uint32_t eventCode = 0u;
    const IOReturn wedKr = evaluateWed(notifyCode, eventCode);
    if (wedKr != kIOReturnSuccess) {
        IOLog("LGGramFan: XINI._WED(0x%x) failed: 0x%x\n", notifyCode, wedKr);
        return wedKr;
    }

    lastNotifyCode_ = notifyCode;
    lastEventCode_  = eventCode;

    uint32_t trigger = kLGFanTriggerOther;
    if (!lgGramFanClassifyHotkey(notifyCode, eventCode, trigger)) {
        // Rate-limited diagnostic log for non-fan XINI WMI events (including removed Fn+Q 0x30010051)
        if (unknownLogCount_ < 16u ||
            ((notifyCode != lastUnknownNotify_ || eventCode != lastUnknownEvent_) &&
             unknownLogCount_ < 128u)) {
            unknownLogCount_++;
            lastUnknownNotify_ = notifyCode;
            lastUnknownEvent_  = eventCode;
            IOLog("LGGramFan: ACPI notify=0x%x event=0x%08x (non-fan)\n", notifyCode, eventCode);
        }
        return kIOReturnSuccess;
    }

    uint64_t uptime = 0ULL;
    uint64_t nowNs  = 0ULL;
    clock_get_uptime(&uptime);
    absolutetime_to_nanoseconds(uptime, &nowNs);

    if (lgGramFanShouldDebounce(nowNs, lastHotkeyNs_, kLGFanHotkeyDebounceNs)) {
        IOLog("LGGramFan: debounced ACPI notify=0x%x event=0x%08x\n", notifyCode, eventCode);
        return kIOReturnSuccess;
    }
    lastHotkeyNs_ = nowNs;

    if (trigger == kLGFanTriggerHotkeyFnF9) {
        // Fn+F9 (0x0F020000): directly cycle Cooling Mode for current Performance Mode
        lgGramFanEnforceOnUserChange(enforceState_);
        const uint32_t oldCool  = desiredMode_;
        const uint32_t nextCool = lgGramFanNextMode(oldCool);
        IOLog("LGGramFan: ACPI Fn+F9 (0x%x/0x%08x) -> cycling cooling %u -> %u (perf=%u)\n",
              notifyCode, eventCode, oldCool, nextCool, perfMode_);
        (void)applyCoolingModeLocked(nextCool, kLGFanTriggerHotkeyFnF9, true, true);
        return kIOReturnSuccess;
    }

    // Fn+F1 (0x0F070002 / fallbacks):
    // If an active async HUD client is connected, delegate RawFnF1 to the FIRST active client so
    // it can inspect live Option/Shift/Control modifier keys and call CyclePerfMode or CycleMode.
    if (hasActiveAsyncClientLocked() &&
        notifyFirstAsyncClientLocked(kLGFanChangeRawFnF1, kLGFanTriggerHotkeyFnF1)) {
        IOLog("LGGramFan: ACPI Fn+F1 (0x%x/0x%08x) -> delegated RawFnF1 to HUD client\n",
              notifyCode, eventCode);
        return kIOReturnSuccess;
    }

    // No active HUD client connected (e.g., login screen): directly cycle Performance Mode in kernel
    lgGramFanEnforceOnUserChange(enforceState_);
    const uint32_t oldPerf  = perfMode_;
    const uint32_t nextPerf = lgGramPerfNextMode(oldPerf);
    IOLog("LGGramFan: ACPI Fn+F1 (0x%x/0x%08x, no HUD) -> cycling perf %u -> %u (cool=%u)\n",
          notifyCode, eventCode, oldPerf, nextPerf, coolingForPerf_[nextPerf]);
    (void)applyPerfModeLocked(nextPerf, kLGFanTriggerHotkeyFnF1, true, false);
    return kIOReturnSuccess;
}

// ============================================================================
// VirtualSMC 1.3.8 Fan Sensor Plugin
// ============================================================================

void LGGramFan::markVsmcRegistered() {
    atomic_store_explicit(&vsmcRegistered_, true, memory_order_relaxed);
}

bool LGGramFan::vsmcNotificationHandler(void *sensors, void *, IOService *vsmc, IONotifier *) {
    if (!sensors || !vsmc) {
        return true;
    }
    LGGramFan *self = static_cast<LGGramFan *>(sensors);

    if (atomic_exchange_explicit(&gVsmcSubmitted, true, memory_order_acq_rel)) {
        self->markVsmcRegistered();
        return true;
    }

    const uint16_t zeroFpe2 = VirtualSMCAPI::encodeIntFp(SmcKeyTypeFpe2, 0u);
    const uint16_t maxFpe2  = VirtualSMCAPI::encodeIntFp(SmcKeyTypeFpe2, kLGFanMaxRpmSpec);
    const FanTypeDescStruct fds = lgGramFanMakeFds();

    // FNum: 1 fan (ui8, READ|CONST)
    VirtualSMCAPI::addKey(
        SMC_MAKE_KEY('F', 'N', 'u', 'm'),
        gVsmcPlugin.data,
        VirtualSMCAPI::valueWithUint8(1u, nullptr,
                                      SMC_KEY_ATTRIBUTE_READ | SMC_KEY_ATTRIBUTE_CONST));

    // F0Ac: Actual fan RPM (fpe2, lock-free atomic readAccess, READ)
    if (LGFanRpmValue *rpmVal = new LGFanRpmValue) {
        VirtualSMCAPI::addKey(
            SMC_MAKE_KEY('F', '0', 'A', 'c'),
            gVsmcPlugin.data,
            VirtualSMCAPI::valueWithData(reinterpret_cast<const SMC_DATA *>(&zeroFpe2),
                                         sizeof(zeroFpe2), SmcKeyTypeFpe2,
                                         rpmVal, SMC_KEY_ATTRIBUTE_READ));
    }

    // F0Mn: Minimum fan RPM = 0 (fpe2, READ)
    VirtualSMCAPI::addKey(
        SMC_MAKE_KEY('F', '0', 'M', 'n'),
        gVsmcPlugin.data,
        VirtualSMCAPI::valueWithData(reinterpret_cast<const SMC_DATA *>(&zeroFpe2),
                                     sizeof(zeroFpe2), SmcKeyTypeFpe2,
                                     nullptr, SMC_KEY_ATTRIBUTE_READ));

    // F0Mx: Maximum fan RPM = 6000 (fpe2, READ)
    VirtualSMCAPI::addKey(
        SMC_MAKE_KEY('F', '0', 'M', 'x'),
        gVsmcPlugin.data,
        VirtualSMCAPI::valueWithData(reinterpret_cast<const SMC_DATA *>(&maxFpe2),
                                     sizeof(maxFpe2), SmcKeyTypeFpe2,
                                     nullptr, SMC_KEY_ATTRIBUTE_READ));

    // F0Tg: Target/live fan RPM (fpe2, lock-free atomic readAccess, READ)
    if (LGFanTargetRpmValue *tgVal = new LGFanTargetRpmValue) {
        VirtualSMCAPI::addKey(
            SMC_MAKE_KEY('F', '0', 'T', 'g'),
            gVsmcPlugin.data,
            VirtualSMCAPI::valueWithData(reinterpret_cast<const SMC_DATA *>(&zeroFpe2),
                                         sizeof(zeroFpe2), SmcKeyTypeFpe2,
                                         tgVal, SMC_KEY_ATTRIBUTE_READ));
    }

    // F0Md: Fan mode = 0 auto (ui8, READ)
    VirtualSMCAPI::addKey(
        SMC_MAKE_KEY('F', '0', 'M', 'd'),
        gVsmcPlugin.data,
        VirtualSMCAPI::valueWithUint8(0u, nullptr, SMC_KEY_ATTRIBUTE_READ));

    // FS! : Forced fan bitmask = 0 (ui16, READ)
    VirtualSMCAPI::addKey(
        SMC_MAKE_KEY('F', 'S', '!', ' '),
        gVsmcPlugin.data,
        VirtualSMCAPI::valueWithUint16(0u, nullptr, SMC_KEY_ATTRIBUTE_READ));

    // F0ID: Fan descriptor ({fds, 16 bytes, READ|CONST)
    VirtualSMCAPI::addKey(
        SMC_MAKE_KEY('F', '0', 'I', 'D'),
        gVsmcPlugin.data,
        VirtualSMCAPI::valueWithData(reinterpret_cast<const SMC_DATA *>(&fds),
                                     sizeof(fds), SmcKeyTypeFds,
                                     nullptr,
                                     SMC_KEY_ATTRIBUTE_READ | SMC_KEY_ATTRIBUTE_CONST));

    // VirtualSMC strictly requires sorted key storage; use self-contained insertion sort
    lgGramFanInsertionSort(gVsmcPlugin.data.data(),
                           gVsmcPlugin.data.size(),
                           sizeof(VirtualSMCKeyValue),
                           VirtualSMCKeyValue::compare);

    const IOReturn kr = vsmc->callPlatformFunction(
        VirtualSMCAPI::SubmitPlugin, true, self, &gVsmcPlugin, nullptr, nullptr);
    if (kr == kIOReturnSuccess) {
        self->markVsmcRegistered();
        IOLog("LGGramFan: VirtualSMC fan plugin submitted (%zu keys)\n", gVsmcPlugin.data.size());
    } else {
        IOLog("LGGramFan: VirtualSMC SubmitPlugin failed: 0x%x\n", kr);
    }

    return true;
}

// ============================================================================
// UserClient Gated Entrypoints
// ============================================================================

IOReturn LGGramFan::attachUserClient(LGGramFanUserClient *client) {
    if (!client || !commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    return commandGate_->runAction(attachClientAction, client);
}

void LGGramFan::detachUserClient(LGGramFanUserClient *client) {
    if (!client) {
        return;
    }
    if (commandGate_) {
        (void)commandGate_->runAction(detachClientAction, client);
    }
}

IOReturn LGGramFan::handleGetStatus(LGGramFanStatus &outStatus) {
    if (!commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    return commandGate_->runAction(getStatusAction, &outStatus);
}

IOReturn LGGramFan::handleSetMode(uint32_t mode, bool notifyHud, uint32_t triggerSource,
                                  LGGramFanStatus &outStatus) {
    if (!commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    if (!lgGramFanIsValidMode(mode) || triggerSource > kLGFanTriggerOther) {
        return kIOReturnBadArgument;
    }
    SetModeArgs args { mode, notifyHud, triggerSource, &outStatus };
    return commandGate_->runAction(setModeAction, &args);
}

IOReturn LGGramFan::handleCycleMode(bool notifyHud, uint32_t triggerSource,
                                    LGGramFanStatus &outStatus) {
    if (!commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    if (triggerSource > kLGFanTriggerOther) {
        return kIOReturnBadArgument;
    }
    CycleModeArgs args { notifyHud, triggerSource, &outStatus };
    return commandGate_->runAction(cycleModeAction, &args);
}

IOReturn LGGramFan::registerClientAsync(LGGramFanUserClient *client,
                                        const io_user_reference_t *asyncRef,
                                        uint32_t asyncRefCount) {
    if (!client || !asyncRef || !commandGate_ || stopping_) {
        return kIOReturnBadArgument;
    }
    RegisterAsyncArgs args { client, asyncRef, asyncRefCount };
    return commandGate_->runAction(registerAsyncAction, &args);
}

IOReturn LGGramFan::unregisterClientAsync(LGGramFanUserClient *client) {
    if (!client || !commandGate_) {
        return kIOReturnBadArgument;
    }
    return commandGate_->runAction(unregisterAsyncAction, client);
}

IOReturn LGGramFan::handleReadEcRange(uint32_t startOffset, uint32_t length, uint8_t *outBuf) {
    if (!commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    if (!outBuf || startOffset > kLGFanEcMaxOffset || length < 1u ||
        length > kLGFanEcMaxReadLen || (startOffset + length) > (kLGFanEcMaxOffset + 1u)) {
        return kIOReturnBadArgument;
    }
    ReadEcRangeArgs args { startOffset, length, outBuf };
    return commandGate_->runAction(readEcRangeAction, &args);
}

IOReturn LGGramFan::handleSetRpmConfig(uint32_t source, uint32_t ecOffset,
                                       LGGramFanStatus &outStatus) {
    if (!commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    if (source >= kLGFanRpmSourceCount || ecOffset > kLGFanEcMaxCustomOffset) {
        return kIOReturnBadArgument;
    }
    SetRpmConfigArgs args { source, ecOffset, &outStatus };
    return commandGate_->runAction(setRpmConfigAction, &args);
}

IOReturn LGGramFan::handleGetDiag(LGGramFanDiag &outDiag) {
    if (!commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    return commandGate_->runAction(getDiagAction, &outDiag);
}

IOReturn LGGramFan::handleSetPerfMode(uint32_t perfMode, bool notifyHud, uint32_t triggerSource,
                                      LGGramFanStatus &outStatus) {
    if (!commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    if (!lgGramFanIsValidPerfMode(perfMode) || triggerSource > kLGFanTriggerOther) {
        return kIOReturnBadArgument;
    }
    SetPerfModeArgs args { perfMode, notifyHud, triggerSource, &outStatus };
    return commandGate_->runAction(setPerfModeAction, &args);
}

IOReturn LGGramFan::handleCyclePerfMode(bool notifyHud, uint32_t triggerSource,
                                        LGGramFanStatus &outStatus) {
    if (!commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    if (triggerSource > kLGFanTriggerOther) {
        return kIOReturnBadArgument;
    }
    CyclePerfModeArgs args { notifyHud, triggerSource, &outStatus };
    return commandGate_->runAction(cyclePerfModeAction, &args);
}

IOReturn LGGramFan::handleSetPerfCoolingMap(uint32_t perfMode, uint32_t coolMode,
                                            bool applyIfCurrent, bool notifyHud,
                                            LGGramFanStatus &outStatus) {
    if (!commandGate_ || stopping_) {
        return kIOReturnNotReady;
    }
    if (!lgGramFanIsValidPerfMode(perfMode) || !lgGramFanIsValidMode(coolMode)) {
        return kIOReturnBadArgument;
    }
    SetPerfCoolingMapArgs args { perfMode, coolMode, applyIfCurrent, notifyHud, &outStatus };
    return commandGate_->runAction(setPerfCoolingMapAction, &args);
}

IOReturn LGGramFan::attachClientAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    LGGramFanUserClient *client = static_cast<LGGramFanUserClient *>(arg0);
    if (!self || !client || self->stopping_) {
        return kIOReturnNotReady;
    }
    for (uint32_t i = 0u; i < kLGFanMaxClients; ++i) {
        if (self->clients_[i] == client) {
            return kIOReturnSuccess;
        }
    }
    for (uint32_t i = 0u; i < kLGFanMaxClients; ++i) {
        if (self->clients_[i] == nullptr) {
            self->clients_[i] = client;
            return kIOReturnSuccess;
        }
    }
    return kIOReturnNoResources;
}

IOReturn LGGramFan::detachClientAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    LGGramFanUserClient *client = static_cast<LGGramFanUserClient *>(arg0);
    if (!self || !client) {
        return kIOReturnBadArgument;
    }
    client->clearAsyncRefLocked();
    for (uint32_t i = 0u; i < kLGFanMaxClients; ++i) {
        if (self->clients_[i] == client) {
            self->clients_[i] = nullptr;
        }
    }
    return kIOReturnSuccess;
}

IOReturn LGGramFan::getStatusAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    LGGramFanStatus *outStatus = static_cast<LGGramFanStatus *>(arg0);
    if (!self || !outStatus || self->stopping_) {
        return kIOReturnNotReady;
    }
    if (!self->isSleeping_) {
        self->refreshTelemetryLocked();
    }
    self->fillStatusLocked(*outStatus);
    return kIOReturnSuccess;
}

IOReturn LGGramFan::setModeAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    SetModeArgs *args = static_cast<SetModeArgs *>(arg0);
    if (!self || !args || !args->outStatus || self->stopping_) {
        return kIOReturnNotReady;
    }
    lgGramFanEnforceOnUserChange(self->enforceState_);
    const bool isHotkey = lgGramFanIsHotkeyTrigger(args->triggerSource);
    const IOReturn kr =
        self->applyCoolingModeLocked(args->mode, args->triggerSource, isHotkey, args->notifyHud);
    self->fillStatusLocked(*args->outStatus);
    return kr;
}

IOReturn LGGramFan::cycleModeAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    CycleModeArgs *args = static_cast<CycleModeArgs *>(arg0);
    if (!self || !args || !args->outStatus || self->stopping_) {
        return kIOReturnNotReady;
    }
    lgGramFanEnforceOnUserChange(self->enforceState_);
    const bool isHotkey = lgGramFanIsHotkeyTrigger(args->triggerSource);
    const uint32_t nextMode = lgGramFanNextMode(self->desiredMode_);
    const IOReturn kr =
        self->applyCoolingModeLocked(nextMode, args->triggerSource, isHotkey, args->notifyHud);
    self->fillStatusLocked(*args->outStatus);
    return kr;
}

IOReturn LGGramFan::registerAsyncAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    RegisterAsyncArgs *args = static_cast<RegisterAsyncArgs *>(arg0);
    if (!self || !args || !args->client || !args->asyncRef || self->stopping_) {
        return kIOReturnNotReady;
    }
    bool attached = false;
    for (uint32_t i = 0u; i < kLGFanMaxClients; ++i) {
        if (self->clients_[i] == args->client) {
            attached = true;
            break;
        }
    }
    if (!attached) {
        return kIOReturnNotOpen;
    }
    args->client->setAsyncRefLocked(args->asyncRef, args->asyncRefCount);
    return kIOReturnSuccess;
}

IOReturn LGGramFan::unregisterAsyncAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    LGGramFanUserClient *client = static_cast<LGGramFanUserClient *>(arg0);
    if (!self || !client) {
        return kIOReturnBadArgument;
    }
    client->clearAsyncRefLocked();
    return kIOReturnSuccess;
}

IOReturn LGGramFan::readEcRangeAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    ReadEcRangeArgs *args = static_cast<ReadEcRangeArgs *>(arg0);
    if (!self || !args || !args->outBuf || self->stopping_ || self->isSleeping_ || !self->lgec_) {
        return kIOReturnNotReady;
    }
    for (uint32_t i = 0u; i < args->length; ++i) {
        uint32_t byteVal = 0u;
        const IOReturn kr = self->evaluateEcrx(args->startOffset + i, byteVal);
        if (kr != kIOReturnSuccess) {
            return kr;
        }
        args->outBuf[i] = static_cast<uint8_t>(byteVal & 0xFFu);
    }
    return kIOReturnSuccess;
}

IOReturn LGGramFan::setRpmConfigAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    SetRpmConfigArgs *args = static_cast<SetRpmConfigArgs *>(arg0);
    if (!self || !args || !args->outStatus || self->stopping_) {
        return kIOReturnNotReady;
    }
    self->rpmSourceConfig_ = args->source;
    self->rpmCustomOffset_ = args->ecOffset;
    IOLog("LGGramFan: RPM source config set: source=%u offset=0x%03x\n",
          self->rpmSourceConfig_, self->rpmCustomOffset_);
    if (!self->isSleeping_) {
        self->refreshTelemetryLocked();
    }
    self->fillStatusLocked(*args->outStatus);
    return kIOReturnSuccess;
}

IOReturn LGGramFan::getDiagAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    LGGramFanDiag *outDiag = static_cast<LGGramFanDiag *>(arg0);
    if (!self || !outDiag || self->stopping_) {
        return kIOReturnNotReady;
    }
    if (!self->isSleeping_) {
        if (!self->raplMcFound_) {
            self->initRaplMchbarLocked();
        }
        self->refreshTelemetryLocked();
        self->refreshDiagEcBytesLocked();
    }
    self->fillDiagLocked(*outDiag);
    return kIOReturnSuccess;
}

IOReturn LGGramFan::setPerfModeAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    SetPerfModeArgs *args = static_cast<SetPerfModeArgs *>(arg0);
    if (!self || !args || !args->outStatus || self->stopping_) {
        return kIOReturnNotReady;
    }
    lgGramFanEnforceOnUserChange(self->enforceState_);
    const bool isHotkey = lgGramFanIsHotkeyTrigger(args->triggerSource);
    const IOReturn kr =
        self->applyPerfModeLocked(args->perfMode, args->triggerSource, isHotkey, args->notifyHud);
    self->fillStatusLocked(*args->outStatus);
    return kr;
}

IOReturn LGGramFan::cyclePerfModeAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    CyclePerfModeArgs *args = static_cast<CyclePerfModeArgs *>(arg0);
    if (!self || !args || !args->outStatus || self->stopping_) {
        return kIOReturnNotReady;
    }
    lgGramFanEnforceOnUserChange(self->enforceState_);
    const bool isHotkey = lgGramFanIsHotkeyTrigger(args->triggerSource);
    const uint32_t nextPerf = lgGramPerfNextMode(self->perfMode_);
    const IOReturn kr =
        self->applyPerfModeLocked(nextPerf, args->triggerSource, isHotkey, args->notifyHud);
    self->fillStatusLocked(*args->outStatus);
    return kr;
}

IOReturn LGGramFan::setPerfCoolingMapAction(OSObject *owner, void *arg0, void *, void *, void *) {
    LGGramFan *self = OSDynamicCast(LGGramFan, owner);
    SetPerfCoolingMapArgs *args = static_cast<SetPerfCoolingMapArgs *>(arg0);
    if (!self || !args || !args->outStatus || self->stopping_) {
        return kIOReturnNotReady;
    }
    self->coolingForPerf_[args->perfMode] = args->coolMode;
    IOReturn kr = kIOReturnSuccess;
    if (args->applyIfCurrent && args->perfMode == self->perfMode_) {
        lgGramFanEnforceOnUserChange(self->enforceState_);
        kr = self->applyCoolingModeLocked(args->coolMode, kLGFanTriggerCli, false, args->notifyHud);
    } else if (!self->isSleeping_) {
        self->refreshTelemetryLocked();
    }
    self->fillStatusLocked(*args->outStatus);
    return kr;
}
