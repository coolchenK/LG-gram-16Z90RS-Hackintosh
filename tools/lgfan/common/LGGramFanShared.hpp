#ifndef LG_GRAM_FAN_SHARED_HPP
#define LG_GRAM_FAN_SHARED_HPP

#include <stdint.h>

#define LGGRAM_FAN_SERVICE_NAME     "LGGramFan"
#define LGGRAM_FAN_BUNDLE_ID        "com.lggram.LGGramFan"
#define LGGRAM_FAN_VERSION_STR      "0.3.3"
#define LGGRAM_FAN_API_VERSION      3u

enum LGGramFanMode : uint32_t {
    kLGFanModeNormal  = 0, // EC DFAN 0x00, TFN2._FSL(50) [MODE=3] - Standard Cooling (Boot Default)
    kLGFanModeLow     = 1, // EC DFAN 0x11, TFN2._FSL(30) [MODE=2] - Low-Noise Fan + EC 400MHz Lock
    kLGFanModeHigh    = 2, // EC DFAN 0x22, TFN2._FSL(70) [MODE=4] - High-Speed Cooling
    kLGFanModeSilent  = 3, // EC DFAN 0x33, TFN2._FSL(10) [MODE=1] - Silent / noNoise (Fan Off, Unthrottled)
    kLGFanModeMax     = 3,
    kLGFanModeUnknown = 0xFFu
};

enum LGGramPerfMode : uint32_t {
    kLGFanPerfEco         = 0, // 节能: PL1 12W / PL2 18W  (default cooling: Silent / 0x33)
    kLGFanPerfBalanced    = 1, // 标准: Boot default ~28W / 43W (default cooling: Normal / 0x00)
    kLGFanPerfPerformance = 2, // 高性能: PL1 38W / PL2 56W (default cooling: High / 0x22)
    kLGFanPerfCount       = 3,
    kLGFanPerfUnknown     = 0xFFu
};

enum LGGramFanTrigger : uint32_t {
    kLGFanTriggerBoot          = 0,
    kLGFanTriggerWake          = 1,
    kLGFanTriggerHotkeyFnF1    = 2, // Fn+F1 -> Performance Mode
    kLGFanTriggerHotkeyFnF9    = 3, // Reserved (unused since v0.3.1)
    kLGFanTriggerHotkeyModFnF1 = 4, // Fn+Shift+F1 -> Cooling Mode for current Perf Mode
    kLGFanTriggerCli           = 5,
    kLGFanTriggerOther         = 6
};

enum LGGramFanChangeKind : uint32_t {
    kLGFanChangeCooling     = 0, // Cooling mode changed (HUD highlights Cooling, shows Perf context)
    kLGFanChangePerformance = 1, // Performance mode changed (HUD highlights Perf, shows Cooling context)
    kLGFanChangeRawFnF1     = 2  // Kernel -> lgfan-hud raw Fn+F1 notification for modifier dispatch
};

enum LGGramFanRpmSource : uint32_t {
    kLGFanRpmSourceAuto    = 0, // TFN1._FST -> EC16_LE(0xB4) -> FRPM(0xCB)*100 -> CFSH/CFSP(0xAE..0xAF)
    kLGFanRpmSourceFst     = 1, // TFN1._FST only
    kLGFanRpmSourceEc16Le  = 2, // 16-bit LE at ecOffset..ecOffset+1
    kLGFanRpmSourceEc16Be  = 3, // 16-bit BE at ecOffset..ecOffset+1
    kLGFanRpmSourceEc8x100 = 4, // 8-bit at ecOffset * 100
    kLGFanRpmSourceEc8x50  = 5, // 8-bit at ecOffset * 50
    kLGFanRpmSourceEc8x25  = 6, // 8-bit at ecOffset * 25
    kLGFanRpmSourceCount   = 7
};

enum LGGramFanActiveRpmKind : uint32_t {
    kLGFanRpmActiveNone     = 0,
    kLGFanRpmActiveFst      = 1,
    kLGFanRpmActiveFspdEcrx = 2,
    kLGFanRpmActiveFrpm100  = 3,
    kLGFanRpmActiveCfsp     = 4,
    kLGFanRpmActiveCustom   = 5
};

enum LGGramFanUserClientSelector : uint32_t {
    kLGFanCmdGetStatus          = 0,  // outStruct: LGGramFanStatus (80B)
    kLGFanCmdSetMode            = 1,  // inScalar[0]: coolMode (0..3), opt [1]: notifyHud, opt [2]: trigger; outStruct: Status
    kLGFanCmdCycleMode          = 2,  // opt inScalar[0]: notifyHud, opt [1]: trigger; cycles coolMode for current perfMode
    kLGFanCmdRegisterAsync      = 3,  // async register: receives 4 uint64_t args
    kLGFanCmdUnregisterAsync    = 4,  // async unregister
    kLGFanCmdReadEcRange        = 5,  // inScalar[0]: start (0..0x1FF), inScalar[1]: len (1..256); outStruct: uint8_t[len]
    kLGFanCmdSetRpmConfig       = 6,  // inScalar[0]: LGGramFanRpmSource, inScalar[1]: ecOffset; outStruct: Status
    kLGFanCmdGetDiag            = 7,  // outStruct: LGGramFanDiag (96B)
    kLGFanCmdSetPerfMode        = 8,  // inScalar[0]: perfMode (0..2), opt [1]: notifyHud, opt [2]: trigger; outStruct: Status
    kLGFanCmdCyclePerfMode      = 9,  // opt inScalar[0]: notifyHud, opt [1]: trigger; cycles perfMode & applies remembered cooling
    kLGFanCmdSetPerfCoolingMap  = 10, // inScalar[0]: perfMode (0..2), [1]: coolMode (0..3), opt [2]: applyIfCurrent (def 1), opt [3]: notifyHud (def 0)
    kLGFanCmdCount              = 11
};

enum LGGramFanStatusFlags : uint32_t {
    kLGFanFlagTfn1Ready        = (1u << 0),
    kLGFanFlagTfn2Ready        = (1u << 1),
    kLGFanFlagLgecReady        = (1u << 2),
    kLGFanFlagOrepEnabled      = (1u << 3),
    kLGFanFlagVsmcRegistered   = (1u << 4),
    kLGFanFlagAcPresent        = (1u << 5),
    kLGFanFlagLowApplied       = (1u << 6),
    kLGFanFlagRaplMsrWritable  = (1u << 7),
    kLGFanFlagRaplMmioWritable = (1u << 8)
};

enum LGGramRaplDiagFlags : uint32_t {
    kLGFanRaplMsrReadable   = (1u << 0),
    kLGFanRaplMsrLocked     = (1u << 1),
    kLGFanRaplMmioReadable  = (1u << 2),
    kLGFanRaplMmioLocked    = (1u << 3),
    kLGFanRaplMcFound       = (1u << 4)
};

// Fixed-size 80-byte POD returned by GetStatus / SetMode / CycleMode / SetPerfMode / CyclePerfMode / SetPerfCoolingMap / SetRpmConfig
struct LGGramFanStatus {
    uint32_t version;           // LGGRAM_FAN_API_VERSION (3)
    uint32_t desiredMode;       // Desired EC cooling mode (LGGramFanMode 0..3)
    uint32_t actualMode;        // Actual EC cooling mode decoded from EC DFAN (0..3 or 0xFF)
    uint32_t dfanRaw;           // Raw EC 0xCF byte (0x00, 0x11, 0x22, 0x33)
    uint32_t fanRpm;            // Live fan RPM (0 if firmware has no tachometer)
    uint32_t fanTier;           // Fan tier 0..4
    int32_t  cpuPkgTempC;       // CPU package die temperature in C (-1 if unavailable)
    int32_t  ecTmp1C;           // EC 0xC8 PCH VR temp in C (-1 if unavailable)
    int32_t  ecTmp2C;           // EC 0xC9 MB temp in C (-1 if unavailable)
    int32_t  ecGtmpC;           // EC 0xCD GTMP in C (-1 if unavailable)
    uint32_t lastNotifyCode;    // Last ACPI 0x80/0x82 notify code received on XINI
    uint32_t lastEventCode;     // Last _WED event code received on XINI
    uint32_t hotkeyCount;       // Total hotkey presses handled
    uint32_t changeSeq;         // Monotonic counter incremented on every mode change
    uint32_t flags;             // Bitmask of LGGramFanStatusFlags
    uint32_t triggerSource;     // LGGramFanTrigger for the most recent change
    uint32_t perfMode;          // Active LGGramPerfMode (0=Eco, 1=Balanced, 2=Performance)
    uint32_t lastChangeKind;    // LGGramFanChangeKind (0=Cooling, 1=Performance)
    uint32_t pl1Milliwatts;     // Active CPU RAPL PL1 in mW (0 if unavailable)
    uint32_t coolingMapPacked;  // b0=cool(Eco), b1=cool(Balanced), b2=cool(Perf), b3=pl2Watts (0..255)
};

static_assert(sizeof(LGGramFanStatus) == 80, "LGGramFanStatus must be 80 bytes");

// Fixed-size 96-byte diagnostic POD returned by kLGFanCmdGetDiag
struct LGGramFanDiag {
    uint32_t version;           // LGGRAM_FAN_API_VERSION (3)
    int32_t  fstKr;             // Last IOReturn from TFN1._FST
    uint32_t fstRawRpm;         // Raw TFST[2]
    uint32_t fstRawTier;        // Raw TFST[1]
    uint32_t rpmSourceConfig;   // Configured LGGramFanRpmSource
    uint32_t rpmSourceActive;   // LGGramFanActiveRpmKind that supplied fanRpm
    uint32_t rpmCustomOffset;   // Custom EC offset for non-auto RPM modes
    uint32_t bootEnforceCount;  // Times boot/wake enforce guard re-applied desiredMode
    uint32_t anyNotifyCount;    // Total kIOACPIMessageDeviceNotification seen on XINI
    uint32_t lastRawNotifyCode; // Last raw notifyCode seen on XINI (any code)
    uint8_t  ec73Fnlk;          // EC 0x73 (bit 2 = FNLK)
    uint8_t  ecAADptf;          // EC 0xAA (bit 0 = DPTF)
    uint8_t  ecAECfsh;          // EC 0xAE (CFSH)
    uint8_t  ecAFCfsp;          // EC 0xAF (CFSP)
    uint8_t  ecB4FspdLo;        // EC 0xB4 (FSPD low)
    uint8_t  ecB5FspdHi;        // EC 0xB5 (FSPD high)
    uint8_t  ecC2Fmod;          // EC 0xC2 (FMOD)
    uint8_t  ecCARpm2;          // EC 0xCA (RPM2)
    uint8_t  ecCBFrpm;          // EC 0xCB (FRPM)
    uint8_t  ecCETmod;          // EC 0xCE (TMOD)
    uint8_t  ecE4Fnkn;          // EC 0xE4 (FNKN)
    uint8_t  ecE7Fnst;          // EC 0xE7 (FNST)
    uint32_t raplPowerUnitShift;// MSR 0x606 bits 3:0 (typically 3 -> 1/8 W)
    uint32_t raplFlags;         // Bitmask of LGGramRaplDiagFlags
    uint32_t mchbarPhysLo;      // MCHBAR physical base low 32 bits
    uint64_t msr610Boot;        // Saved boot MSR 0x610 (MSR_PKG_POWER_LIMIT)
    uint64_t msr610Current;     // Current live MSR 0x610
    uint64_t mmio59A0Boot;      // Saved boot MCHBAR+0x59A0
    uint64_t mmio59A0Current;   // Current live MCHBAR+0x59A0
};

static_assert(sizeof(LGGramFanDiag) == 96, "LGGramFanDiag must be 96 bytes");

// Async notification payload indices sent via sendAsyncResult64 (4 args):
//   args[0] = (coolingMode & 0xFFu)
//           | ((uint64_t)(perfMode & 0xFFu) << 8)
//           | ((uint64_t)(changeKind & 0xFFu) << 16)
//           | ((uint64_t)(pl1Watts & 0xFFFFu) << 24)
//           | ((uint64_t)(pl2Watts & 0xFFFFu) << 40)
//   args[1] = (fanRpm & 0xFFFFFFFFu)
//           | ((uint64_t)(dfanRaw & 0xFFu) << 32)
//           | ((uint64_t)(coolingMapPacked & 0xFFFFFFu) << 40)
//   args[2] = (uint32_t)(cpuPkgTempC & 0xFFFF)
//           | ((uint64_t)(ecTmp1C & 0xFFFF) << 16)
//           | ((uint64_t)(ecTmp2C & 0xFFFF) << 32)
//   args[3] = (triggerSource & 0xFFu) | ((uint64_t)changeSeq << 8)
enum LGGramFanAsyncArgIndex : uint32_t {
    kLGFanAsyncArgMode    = 0,
    kLGFanAsyncArgRpmDfan = 1,
    kLGFanAsyncArgTemps   = 2,
    kLGFanAsyncArgMeta    = 3,
    kLGFanAsyncArgCount   = 4
};

// True 16Z90RS BIOS hardware cooling cycle order (v0.3.3, SSDT-5 TFN2._FSL MODE 1..4):
//   Silent (3, 0x33, _FSL=10, Fan Off / noNoise) -> Low (1, 0x11, _FSL=30, Low Fan + EC 400MHz lock)
//   -> Normal (0, 0x00, _FSL=50, Boot Default) -> High (2, 0x22, _FSL=70) -> Silent (3)
static inline uint32_t lgGramFanNextMode(uint32_t current) {
    switch (current) {
        case kLGFanModeSilent: return kLGFanModeLow;
        case kLGFanModeLow:    return kLGFanModeNormal;
        case kLGFanModeNormal: return kLGFanModeHigh;
        case kLGFanModeHigh:   return kLGFanModeSilent;
        default:               return kLGFanModeNormal;
    }
}

// Performance cycle order: Eco (0) -> Balanced (1) -> Performance (2) -> Eco (0)
static inline uint32_t lgGramPerfNextMode(uint32_t current) {
    switch (current) {
        case kLGFanPerfEco:         return kLGFanPerfBalanced;
        case kLGFanPerfBalanced:    return kLGFanPerfPerformance;
        case kLGFanPerfPerformance: return kLGFanPerfEco;
        default:                    return kLGFanPerfBalanced;
    }
}

// Default remembered cooling mode for each performance mode (v0.3.3):
// Eco (12W/18W) defaults to Silent (0x33, fan off & unthrottled);
// Balanced (28W/43W) boots with Normal (0x00); Performance (38W/56W) defaults to High (0x22).
static inline uint32_t lgGramDefaultCoolingForPerf(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return kLGFanModeSilent;
        case kLGFanPerfBalanced:    return kLGFanModeNormal;
        case kLGFanPerfPerformance: return kLGFanModeHigh;
        default:                    return kLGFanModeNormal;
    }
}

static inline uint32_t lgGramPackCoolingMap(uint32_t coolEco,
                                            uint32_t coolBalanced,
                                            uint32_t coolPerf,
                                            uint32_t pl2Watts) {
    const uint32_t pl2Clamped = (pl2Watts > 255u) ? 255u : pl2Watts;
    return (coolEco & 0xFFu)
         | ((coolBalanced & 0xFFu) << 8u)
         | ((coolPerf & 0xFFu) << 16u)
         | (pl2Clamped << 24u);
}

static inline uint32_t lgGramUnpackCoolingForPerf(uint32_t packed, uint32_t perfMode) {
    if (perfMode >= kLGFanPerfCount) {
        return kLGFanModeNormal;
    }
    const uint32_t val = (packed >> (perfMode * 8u)) & 0xFFu;
    return (val <= kLGFanModeMax) ? val : lgGramDefaultCoolingForPerf(perfMode);
}

static inline uint32_t lgGramUnpackPl2Watts(uint32_t packed) {
    return (packed >> 24u) & 0xFFu;
}

// Primary non-hysteresis TFN2._FSL level for each cooling mode (SSDT-5:1293-1343)
static inline uint32_t lgGramFanModeToFslLevel(uint32_t mode) {
    switch (mode) {
        case kLGFanModeSilent: return 0x0Au; // 10 -> MODE=1, DFAN 0x33 (noNoise / Fan Off)
        case kLGFanModeLow:    return 0x1Eu; // 30 -> MODE=2, DFAN 0x11 (Low Fan + EC 400MHz)
        case kLGFanModeNormal: return 0x32u; // 50 -> MODE=3, DFAN 0x00 (Normal)
        case kLGFanModeHigh:   return 0x46u; // 70 -> MODE=4, DFAN 0x22 (High)
        default:               return 0x32u;
    }
}

static inline uint32_t lgGramFanModeToDfanByte(uint32_t mode) {
    switch (mode) {
        case kLGFanModeSilent: return 0x33u;
        case kLGFanModeLow:    return 0x11u;
        case kLGFanModeNormal: return 0x00u;
        case kLGFanModeHigh:   return 0x22u;
        default:               return 0x00u;
    }
}

static inline uint32_t lgGramFanDfanToMode(uint32_t dfanByte, bool acPresent) {
    uint32_t nibble = acPresent ? ((dfanByte >> 4) & 0x03u) : (dfanByte & 0x03u);
    return (nibble <= kLGFanModeMax) ? nibble : kLGFanModeUnknown;
}

#endif /* LG_GRAM_FAN_SHARED_HPP */
