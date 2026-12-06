// SPDX-License-Identifier: BSD-3-Clause
// LGGramFan.hpp — Kernel driver & IOUserClient declarations for LG gram 16Z90RS (v0.3.3 / API v3).

#ifndef LG_GRAM_FAN_HPP
#define LG_GRAM_FAN_HPP

#include <IOKit/IOCommandGate.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOService.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/pwr_mgt/IOPM.h>
#include <stdatomic.h>

#include "LGGramFanLogic.hpp"

class LGGramFanUserClient;

class LGGramFan : public IOService {
    OSDeclareDefaultStructors(LGGramFan)
    using super = IOService;

public:
    bool init(OSDictionary *dict = nullptr) override;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    void free() override;

    IOReturn message(UInt32 type, IOService *provider, void *argument = nullptr) override;
    IOReturn setPowerState(unsigned long powerStateOrdinal, IOService *whatDevice) override;

    // UserClient entrypoints (all serialized through commandGate_)
    IOReturn attachUserClient(LGGramFanUserClient *client);
    void     detachUserClient(LGGramFanUserClient *client);

    IOReturn handleGetStatus(LGGramFanStatus &outStatus);
    IOReturn handleSetMode(uint32_t mode, bool notifyHud, uint32_t triggerSource,
                           LGGramFanStatus &outStatus);
    IOReturn handleCycleMode(bool notifyHud, uint32_t triggerSource, LGGramFanStatus &outStatus);
    IOReturn registerClientAsync(LGGramFanUserClient *client,
                                 const io_user_reference_t *asyncRef,
                                 uint32_t asyncRefCount);
    IOReturn unregisterClientAsync(LGGramFanUserClient *client);
    IOReturn handleReadEcRange(uint32_t startOffset, uint32_t length, uint8_t *outBuf);
    IOReturn handleSetRpmConfig(uint32_t source, uint32_t ecOffset, LGGramFanStatus &outStatus);
    IOReturn handleGetDiag(LGGramFanDiag &outDiag);
    IOReturn handleSetPerfMode(uint32_t perfMode, bool notifyHud, uint32_t triggerSource,
                               LGGramFanStatus &outStatus);
    IOReturn handleCyclePerfMode(bool notifyHud, uint32_t triggerSource,
                                 LGGramFanStatus &outStatus);
    IOReturn handleSetPerfCoolingMap(uint32_t perfMode, uint32_t coolMode,
                                     bool applyIfCurrent, bool notifyHud,
                                     LGGramFanStatus &outStatus);

    void markVsmcRegistered();

private:
    // ACPI discovery & primitives
    void     discoverAcpiDevices();
    static bool matchAcpiHid(IOACPIPlatformDevice *dev, const char *hid);
    IOReturn evaluateOrep(bool enable);
    IOReturn evaluateFsl(uint32_t mode);
    IOReturn evaluateFst(uint32_t &outRawTier, uint32_t &outRawRpm);
    IOReturn evaluateEcrx(uint32_t ecOffset, uint32_t &outByte);
    IOReturn evaluateWed(uint32_t notifyCode, uint32_t &outEventCode);

    // MSR CPU package temperature
    void    probeCpuTjMax();
    int32_t readCpuPkgTempC() const;

    // Intel RAPL (MSR 0x610 + MCHBAR 0x59A0)
    void    initRaplLocked();
    void    initRaplMchbarLocked();
    bool    readRaplMmio64Locked(uint64_t &outVal) const;
    void    writeRaplMmio64Locked(uint64_t val);
    void    writeRaplMsr64Locked(uint64_t val);
    void    refreshRaplLiveLocked();
    void    updateRaplPowerCacheLocked();
    void    applyRaplForPerfModeLocked(uint32_t perfMode);
    void    restoreBootRaplLocked();

    // Gated internal state transitions (must hold workLoop_ / commandGate_)
    uint32_t packCoolingMapLocked() const;
    void     refreshTelemetryLocked();
    void     refreshDiagEcBytesLocked();
    void     fillStatusLocked(LGGramFanStatus &outStatus) const;
    void     fillDiagLocked(LGGramFanDiag &outDiag) const;
    IOReturn applyCoolingModeLocked(uint32_t mode, uint32_t trigger, bool isHotkey,
                                    bool notifyClients);
    IOReturn applyPerfModeLocked(uint32_t perfMode, uint32_t trigger, bool isHotkey,
                                 bool notifyClients);
    bool     hasActiveAsyncClientLocked() const;
    bool     notifyFirstAsyncClientLocked(uint32_t changeKind, uint32_t trigger);
    void     notifyAsyncClientsLocked();

    // Static trampolines for IOWorkLoop / IOCommandGate / VirtualSMC
    static void     pollTimerAction(OSObject *owner, IOTimerEventSource *sender);
    void            pollTimerFired();

    static IOReturn handleAcpiNotifyAction(OSObject *owner, void *arg0, void *, void *, void *);
    IOReturn        handleAcpiNotifyLocked(uint32_t notifyCode);

    static IOReturn setPowerStateAction(OSObject *owner, void *arg0, void *, void *, void *);
    IOReturn        setPowerStateLocked(unsigned long powerStateOrdinal);

    static IOReturn attachClientAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn detachClientAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn getStatusAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn setModeAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn cycleModeAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn registerAsyncAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn unregisterAsyncAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn readEcRangeAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn setRpmConfigAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn getDiagAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn setPerfModeAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn cyclePerfModeAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn setPerfCoolingMapAction(OSObject *owner, void *arg0, void *, void *, void *);
    static IOReturn stopPrepAction(OSObject *owner, void *, void *, void *, void *);

    static bool vsmcNotificationHandler(void *sensors, void *refCon, IOService *vsmc, IONotifier *notifier);

    // Retained ACPI devices
    IOACPIPlatformDevice *xini_ {nullptr};
    IOACPIPlatformDevice *tfn1_ {nullptr};
    IOACPIPlatformDevice *tfn2_ {nullptr};
    IOACPIPlatformDevice *lgec_ {nullptr};

    // MCHBAR MMIO mapping for PACKAGE_RAPL_LIMIT (0x59A0)
    IOMemoryDescriptor   *mchbarDesc_ {nullptr};
    IOMemoryMap          *mchbarMap_  {nullptr};

    // Serialization & periodic polling
    IOWorkLoop         *workLoop_     {nullptr};
    IOCommandGate      *commandGate_  {nullptr};
    IOTimerEventSource *pollTimer_    {nullptr};
    IONotifier         *vsmcNotifier_ {nullptr};

    // Active UserClients (protected by commandGate_)
    LGGramFanUserClient *clients_[kLGFanMaxClients] {};

    // Driver state (protected by commandGate_)
    uint32_t desiredMode_       {kLGFanModeNormal};
    uint32_t actualMode_        {kLGFanModeUnknown};
    uint32_t dfanRaw_           {0u};
    uint32_t fanRpm_            {0u};
    uint32_t fanTier_           {0u};
    int32_t  cpuPkgTempC_       {-1};
    int32_t  ecTmp1C_           {-1};
    int32_t  ecTmp2C_           {-1};
    int32_t  ecGtmpC_           {-1};
    uint32_t lastNotifyCode_    {0u};
    uint32_t lastEventCode_     {0u};
    uint32_t hotkeyCount_       {0u};
    uint32_t changeSeq_         {0u};
    uint32_t triggerSource_     {kLGFanTriggerBoot};

    // v0.3.3 Performance mode, per-perf remembered cooling map, and RAPL state
    uint32_t perfMode_          {kLGFanPerfBalanced};
    uint32_t lastChangeKind_    {kLGFanChangeCooling};
    uint32_t coolingForPerf_[kLGFanPerfCount] {
        kLGFanModeSilent, kLGFanModeNormal, kLGFanModeHigh
    };

    uint32_t raplPowerUnitShift_ {3u};
    bool     raplMsrReadable_    {false};
    bool     raplMsrLocked_      {false};
    bool     raplMmioReadable_   {false};
    bool     raplMmioLocked_     {false};
    bool     raplMcFound_        {false};
    uint32_t raplMcRetryTicks_   {0u};

    uint64_t mchbarPhys_         {0ULL};
    uint64_t msr610Boot_         {0ULL};
    uint64_t msr610Current_      {0ULL};
    uint64_t mmio59A0Boot_       {0ULL};
    uint64_t mmio59A0Current_    {0ULL};
    uint32_t pl1Milliwatts_      {0u};
    uint32_t pl2Watts_           {0u};

    // v0.2.0 RPM resolution, boot/wake enforce guard, and diagnostics
    IOReturn fstKr_             {kIOReturnNotReady};
    uint32_t fstRawRpm_         {0u};
    uint32_t fstRawTier_        {0u};
    uint32_t rpmSourceConfig_   {kLGFanRpmSourceAuto};
    uint32_t rpmSourceActive_   {kLGFanRpmActiveNone};
    uint32_t rpmCustomOffset_   {kLGFanEcRegFspdLo};

    LGGramFanEnforceState enforceState_ {0u, false, false};
    uint32_t bootEnforceCount_  {0u};
    uint32_t anyNotifyCount_    {0u};
    uint32_t lastRawNotifyCode_ {0u};

    uint8_t  ec73Fnlk_          {0u};
    uint8_t  ecAADptf_          {0u};
    uint8_t  ecAECfsh_          {0u};
    uint8_t  ecAFCfsp_          {0u};
    uint8_t  ecB4FspdLo_        {0u};
    uint8_t  ecB5FspdHi_        {0u};
    uint8_t  ecC2Fmod_          {0u};
    uint8_t  ecCARpm2_          {0u};
    uint8_t  ecCBFrpm_          {0u};
    uint8_t  ecCETmod_          {0u};
    uint8_t  ecE4Fnkn_          {0u};
    uint8_t  ecE7Fnst_          {0u};

    uint32_t tjMaxC_            {kLGFanDefaultTjMaxC};
    uint64_t lastHotkeyNs_      {0ULL};
    uint32_t unknownLogCount_   {0u};
    uint32_t lastUnknownNotify_ {0u};
    uint32_t lastUnknownEvent_  {0u};
    uint32_t nonWmiLogCount_    {0u};
    uint32_t lastNonWmiNotify_  {0u};

    bool orepEnabled_           {false};
    bool acPresent_             {false};
    bool lowApplied_            {false};
    bool isSleeping_            {false};
    bool stopping_              {false};
    bool pmInitialized_         {false};

    _Atomic(bool) vsmcRegistered_ = ATOMIC_VAR_INIT(false);
};

class LGGramFanUserClient : public IOUserClient {
    OSDeclareDefaultStructors(LGGramFanUserClient)
    using super = IOUserClient;

public:
    bool     initWithTask(task_t owningTask, void *securityToken, UInt32 type,
                          OSDictionary *properties) override;
    bool     start(IOService *provider) override;
    IOReturn clientClose() override;
    void     stop(IOService *provider) override;

    IOReturn externalMethod(uint32_t selector,
                            IOExternalMethodArguments *arguments,
                            IOExternalMethodDispatch *dispatch,
                            OSObject *target,
                            void *reference) override;

    // Called ONLY while holding LGGramFan::commandGate_
    void     setAsyncRefLocked(const io_user_reference_t *asyncRef, uint32_t count);
    void     clearAsyncRefLocked();
    bool     hasAsyncLocked() const { return hasAsync_; }
    IOReturn deliverAsyncNotificationLocked(io_user_reference_t args[kLGFanAsyncArgCount],
                                            uint32_t argCount);

private:
    LGGramFan          *provider_ {nullptr};
    OSAsyncReference64  asyncRef_ {};
    bool                hasAsync_ {false};
};

#endif /* LG_GRAM_FAN_HPP */
