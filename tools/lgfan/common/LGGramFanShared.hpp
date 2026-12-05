#ifndef LG_GRAM_FAN_SHARED_HPP
#define LG_GRAM_FAN_SHARED_HPP

#include <stdint.h>

#define LGGRAM_FAN_SERVICE_NAME     "LGGramFan"
#define LGGRAM_FAN_BUNDLE_ID        "com.lggram.LGGramFan"
#define LGGRAM_FAN_VERSION_STR      "0.2.0"
#define LGGRAM_FAN_API_VERSION      2u

enum LGGramFanMode : uint32_t {
    kLGFanModeNormal  = 0, // EC DFAN 0x00, TFN2._FSL(50)
    kLGFanModeSilent  = 1, // EC DFAN 0x11, TFN2._FSL(30)
    kLGFanModeHigh    = 2, // EC DFAN 0x22, TFN2._FSL(70)
    kLGFanModeLow     = 3, // EC DFAN 0x33, TFN2._FSL(10) - Boot Default
    kLGFanModeUnknown = 0xFFu
};

enum LGGramFanTrigger : uint32_t {
    kLGFanTriggerBoot       = 0,
    kLGFanTriggerWake       = 1,
    kLGFanTriggerHotkeyFnF1 = 2,
    kLGFanTriggerHotkeyFnQ  = 3,
    kLGFanTriggerCli        = 4,
    kLGFanTriggerOther      = 5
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
    kLGFanCmdGetStatus       = 0, // outStruct: LGGramFanStatus
    kLGFanCmdSetMode         = 1, // inScalar[0]: mode (0..3), opt inScalar[1]: notifyHud (0|1); outStruct: LGGramFanStatus
    kLGFanCmdCycleMode       = 2, // opt inScalar[0]: notifyHud (0|1), opt inScalar[1]: triggerSource; outStruct: LGGramFanStatus
    kLGFanCmdRegisterAsync   = 3, // async register: receives 4 uint64_t args on mode change
    kLGFanCmdUnregisterAsync = 4, // async unregister
    kLGFanCmdReadEcRange     = 5, // inScalar[0]: startOffset (0..0x1FF), inScalar[1]: length (1..256); outStruct: uint8_t[length]
    kLGFanCmdSetRpmConfig    = 6, // inScalar[0]: LGGramFanRpmSource, inScalar[1]: ecOffset; outStruct: LGGramFanStatus
    kLGFanCmdGetDiag         = 7, // outStruct: LGGramFanDiag (64 bytes)
    kLGFanCmdCount           = 8
};

enum LGGramFanStatusFlags : uint32_t {
    kLGFanFlagTfn1Ready      = (1u << 0),
    kLGFanFlagTfn2Ready      = (1u << 1),
    kLGFanFlagLgecReady      = (1u << 2),
    kLGFanFlagOrepEnabled    = (1u << 3),
    kLGFanFlagVsmcRegistered = (1u << 4),
    kLGFanFlagAcPresent      = (1u << 5),
    kLGFanFlagLowApplied     = (1u << 6)
};

// Fixed-size 64-byte POD returned by kLGFanCmdGetStatus / SetMode / CycleMode / SetRpmConfig
struct LGGramFanStatus {
    uint32_t version;         // LGGRAM_FAN_API_VERSION
    uint32_t desiredMode;     // LGGramFanMode (0..3)
    uint32_t actualMode;      // LGGramFanMode decoded from EC DFAN (0..3 or 0xFF)
    uint32_t dfanRaw;         // Raw EC 0xCF byte (0x00, 0x11, 0x22, 0x33)
    uint32_t fanRpm;          // Live fan RPM (selected via LGGramFanRpmSource)
    uint32_t fanTier;         // Fan tier 0..4
    int32_t  cpuPkgTempC;     // CPU package die temperature in C (-1 if unavailable)
    int32_t  ecTmp1C;         // EC 0xC8 PCH VR temp in C (-1 if unavailable)
    int32_t  ecTmp2C;         // EC 0xC9 MB temp in C (-1 if unavailable)
    int32_t  ecGtmpC;         // EC 0xCD GTMP in C (-1 if unavailable)
    uint32_t lastNotifyCode;  // Last ACPI 0x80/0x82 notify code received on XINI
    uint32_t lastEventCode;   // Last _WED event code received on XINI
    uint32_t hotkeyCount;     // Total fan-cycle hotkey presses handled
    uint32_t changeSeq;       // Monotonic counter incremented on every mode change
    uint32_t flags;           // Bitmask of LGGramFanStatusFlags
    uint32_t triggerSource;   // LGGramFanTrigger for the most recent change
};

static_assert(sizeof(LGGramFanStatus) == 64, "LGGramFanStatus must be 64 bytes");

// Fixed-size 64-byte diagnostic POD returned by kLGFanCmdGetDiag
struct LGGramFanDiag {
    uint32_t version;           // LGGRAM_FAN_API_VERSION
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
    uint32_t reserved[3];       // Reserved for future use
};

static_assert(sizeof(LGGramFanDiag) == 64, "LGGramFanDiag must be 64 bytes");

// Async notification payload indices sent via sendAsyncResult64 (4 args):
//   args[0] = newMode (LGGramFanMode 0..3)
//   args[1] = fanRpm (uint32_t) | ((uint64_t)(dfanRaw & 0xFFu) << 32)
//   args[2] = (uint32_t)(cpuPkgTempC & 0xFFFF) | ((uint64_t)(ecTmp1C & 0xFFFF) << 16) | ((uint64_t)(ecTmp2C & 0xFFFF) << 32)
//   args[3] = (triggerSource & 0xFFu) | ((uint64_t)changeSeq << 8)
enum LGGramFanAsyncArgIndex : uint32_t {
    kLGFanAsyncArgMode    = 0,
    kLGFanAsyncArgRpmDfan = 1,
    kLGFanAsyncArgTemps   = 2,
    kLGFanAsyncArgMeta    = 3,
    kLGFanAsyncArgCount   = 4
};

// Cycle order: Low (3) -> Silent (1) -> Normal (0) -> High (2) -> Low (3)
static inline uint32_t lgGramFanNextMode(uint32_t current) {
    switch (current) {
        case kLGFanModeLow:    return kLGFanModeSilent;
        case kLGFanModeSilent: return kLGFanModeNormal;
        case kLGFanModeNormal: return kLGFanModeHigh;
        case kLGFanModeHigh:   return kLGFanModeLow;
        default:               return kLGFanModeLow;
    }
}

// Primary non-hysteresis TFN2._FSL level for each cooling mode (SSDT-5:1293-1343)
static inline uint32_t lgGramFanModeToFslLevel(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return 0x0Au; // 10 -> DFAN 0x33
        case kLGFanModeSilent: return 0x1Eu; // 30 -> DFAN 0x11
        case kLGFanModeNormal: return 0x32u; // 50 -> DFAN 0x00
        case kLGFanModeHigh:   return 0x46u; // 70 -> DFAN 0x22
        default:               return 0x0Au;
    }
}

static inline uint32_t lgGramFanModeToDfanByte(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return 0x33u;
        case kLGFanModeSilent: return 0x11u;
        case kLGFanModeNormal: return 0x00u;
        case kLGFanModeHigh:   return 0x22u;
        default:               return 0x33u;
    }
}

static inline uint32_t lgGramFanDfanToMode(uint32_t dfanByte, bool acPresent) {
    uint32_t nibble = acPresent ? ((dfanByte >> 4) & 0x03u) : (dfanByte & 0x03u);
    return (nibble <= 3u) ? nibble : kLGFanModeUnknown;
}

#endif /* LG_GRAM_FAN_SHARED_HPP */
