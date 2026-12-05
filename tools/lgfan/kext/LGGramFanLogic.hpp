// SPDX-License-Identifier: BSD-3-Clause
// LGGramFanLogic.hpp — Pure-integer, host-testable logic for LGGramFan.kext (v0.3.0 / API v3).

#ifndef LG_GRAM_FAN_LOGIC_HPP
#define LG_GRAM_FAN_LOGIC_HPP

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../common/LGGramFanShared.hpp"

// Timing & hardware constants
static constexpr uint32_t kLGFanPollIntervalMs        = 2000u;         // 0.5 Hz minimal wakeups
static constexpr uint64_t kLGFanHotkeyDebounceNs      = 250000000ULL;  // 250 ms
static constexpr uint32_t kLGFanMaxClients            = 8u;
static constexpr uint16_t kLGFanMaxRpmSpec            = 6000u;         // VirtualSMC F0Mx
static constexpr uint16_t kLGFanMaxRpmFpe2            = 16383u;        // 14-bit unsigned max
static constexpr uint32_t kLGFanAutoRpmSanityMax      = 12000u;        // Max plausible fan RPM in auto-detect
static constexpr uint32_t kLGFanMaxTier               = 4u;
static constexpr uint32_t kLGFanBootEnforceTicks      = 20u;           // 40s at 2000ms poll
static constexpr uint32_t kLGFanWakeEnforceTicks      = 6u;            // 12s at 2000ms poll

// EC read/config bounds
static constexpr uint32_t kLGFanEcMaxOffset           = 0x1FFu;
static constexpr uint32_t kLGFanEcMaxCustomOffset     = 0x1FEu;
static constexpr uint32_t kLGFanEcMaxReadLen          = 256u;

// ACPI notify & _WED event codes for LG gram XINI (LGEX0820)
// NOTE: Fn+Q (0x30010051) is intentionally removed in v0.3.0.
static constexpr uint32_t kLGFanNotifyMisc            = 0x82u;
static constexpr uint32_t kLGFanNotifyLegacy          = 0x80u;
static constexpr uint32_t kLGFanEventFnF1             = 0x0F070002u;   // Fn+F1 -> Performance (or Mod+Fn+F1 via HUD)
static constexpr uint32_t kLGFanEventQ3eFallback      = 0x0F070001u;   // _Q3E Fn+F1 fallback
static constexpr uint32_t kLGFanEventLegacyFnF1       = 0x00000070u;   // Legacy 0x80 Fn+F1 fallback
static constexpr uint32_t kLGFanEventFnF9             = 0x0F020000u;   // Fn+F9 (_Q72 Reader Mode) -> Cooling Mode

// EC register offsets read via LGEC.ECRX(offset)
static constexpr uint32_t kLGFanEcRegFnlk             = 0x73u;         // bit 2 = FNLK
static constexpr uint32_t kLGFanEcRegAcPresent        = 0x80u;         // bit 0 = ACP
static constexpr uint32_t kLGFanEcRegDptf             = 0xAAu;         // bit 0 = DPTF
static constexpr uint32_t kLGFanEcRegCfsh             = 0xAEu;         // CFSH
static constexpr uint32_t kLGFanEcRegCfsp             = 0xAFu;         // CFSP
static constexpr uint32_t kLGFanEcRegFspdLo           = 0xB4u;         // FSPD low
static constexpr uint32_t kLGFanEcRegFspdHi           = 0xB5u;         // FSPD high
static constexpr uint32_t kLGFanEcRegFmod             = 0xC2u;         // FMOD
static constexpr uint32_t kLGFanEcRegTmp1             = 0xC8u;         // PCH VR temp
static constexpr uint32_t kLGFanEcRegTmp2             = 0xC9u;         // MB temp
static constexpr uint32_t kLGFanEcRegRpm2             = 0xCAu;         // RPM2
static constexpr uint32_t kLGFanEcRegFrpm             = 0xCBu;         // FRPM
static constexpr uint32_t kLGFanEcRegGtmp             = 0xCDu;         // GTMP
static constexpr uint32_t kLGFanEcRegTmod             = 0xCEu;         // TMOD
static constexpr uint32_t kLGFanEcRegDfan             = 0xCFu;         // DFAN cooling mode
static constexpr uint32_t kLGFanEcRegFnkn             = 0xE4u;         // FNKN
static constexpr uint32_t kLGFanEcRegFnst             = 0xE7u;         // FNST

// Intel MSRs & MCHBAR MMIO offsets for thermal + RAPL power limits
static constexpr uint32_t kLGFanMsrTemperatureTarget  = 0x000001A2u;   // bits 23:16 = TjMax
static constexpr uint32_t kLGFanMsrPkgThermStatus     = 0x000001B1u;   // bit 31 valid, bits 22:16 readout
static constexpr uint32_t kLGFanDefaultTjMaxC         = 100u;

static constexpr uint32_t kLGFanMsrRaplPowerUnit      = 0x00000606u;   // bits 3:0 = power unit shift
static constexpr uint32_t kLGFanMsrPkgPowerLimit      = 0x00000610u;   // MSR_PKG_POWER_LIMIT
static constexpr uint32_t kLGFanMchbarRaplOffset      = 0x000059A0u;   // MCHBAR PACKAGE_RAPL_LIMIT
static constexpr uint32_t kLGFanRaplMaxShift          = 8u;

// Apple SMC '{fds' (FanTypeDescStruct) 16-byte packed layout
#pragma pack(push, 1)
struct FanTypeDescStruct {
    uint8_t type;
    uint8_t zone;
    uint8_t location;
    uint8_t rsvd;
    char    description[12];
};
#pragma pack(pop)

static_assert(sizeof(FanTypeDescStruct) == 16, "FanTypeDescStruct must be 16 bytes");

static inline FanTypeDescStruct lgGramFanMakeFds(void) {
    FanTypeDescStruct fds {};
    fds.type     = 0u;
    fds.zone     = 1u;
    fds.location = 12u;
    fds.rsvd     = 0u;
    static const char kName[12] = {'M','a','i','n',' ','F','a','n','\0','\0','\0','\0'};
    memcpy(fds.description, kName, sizeof(fds.description));
    return fds;
}

// Pure-integer big-endian fpe2 encoder (matches VirtualSMCAPI::encodeIntFp(SmcKeyTypeFpe2, rpm))
static inline uint16_t lgGramFanEncodeFpe2Pure(uint16_t rpm) {
    const uint16_t clamped = (rpm > kLGFanMaxRpmFpe2) ? kLGFanMaxRpmFpe2 : rpm;
    const uint16_t hostVal = static_cast<uint16_t>(clamped << 2u);
    return static_cast<uint16_t>((hostVal >> 8u) | (hostVal << 8u));
}

static inline uint16_t lgGramFanClampRpm(uint32_t rawRpm) {
    // TFN1._FST initializes TFST[2] to 0xFFFFFFFF when ECAV == 0.
    if (rawRpm == 0xFFFFFFFFu) {
        return 0u;
    }
    if (rawRpm > kLGFanMaxRpmFpe2) {
        return kLGFanMaxRpmFpe2;
    }
    return static_cast<uint16_t>(rawRpm);
}

static inline uint32_t lgGramFanClampTier(uint32_t rawTier) {
    if (rawTier > kLGFanMaxTier) {
        return 0u;
    }
    return rawTier;
}

// OEM IPTZ fan tier mapping (SSDT-5): 0 -> 0, <=2500 -> 1, <=2900 -> 2, <=3600 -> 3, >3600 -> 4
static inline uint32_t lgGramFanTierFromRpm(uint32_t rpm) {
    if (rpm == 0u) {
        return 0u;
    }
    if (rpm <= 2500u) {
        return 1u;
    }
    if (rpm <= 2900u) {
        return 2u;
    }
    if (rpm <= 3600u) {
        return 3u;
    }
    return 4u;
}

static inline bool lgGramFanRpmSourceIs16Bit(uint32_t source) {
    return source == kLGFanRpmSourceEc16Le || source == kLGFanRpmSourceEc16Be;
}

// Multi-source automatic RPM fallback resolution (fstKr == 0 means kIOReturnSuccess)
static inline void lgGramFanResolveAutoRpm(int32_t  fstKr,
                                           uint32_t fstRpm,
                                           uint8_t  ecB4,
                                           uint8_t  ecB5,
                                           uint8_t  ecCB,
                                           uint8_t  ecAE,
                                           uint8_t  ecAF,
                                           uint32_t &outRpm,
                                           uint32_t &outActiveKind) {
    // 1. TFN1._FST (ignoring 0 and 0xFFFFFFFF uninitialized sentinel)
    const uint32_t clampedFst = static_cast<uint32_t>(lgGramFanClampRpm(fstRpm));
    if (fstKr == 0 && clampedFst > 0u) {
        outRpm        = clampedFst;
        outActiveKind = kLGFanRpmActiveFst;
        return;
    }

    // 2. EC FSPD 16-bit LE (0xB4 low, 0xB5 high)
    const uint32_t fspd16 =
        static_cast<uint32_t>(ecB4) | (static_cast<uint32_t>(ecB5) << 8u);
    if (fspd16 > 0u && fspd16 <= kLGFanAutoRpmSanityMax) {
        outRpm        = static_cast<uint32_t>(lgGramFanClampRpm(fspd16));
        outActiveKind = kLGFanRpmActiveFspdEcrx;
        return;
    }

    // 3. EC FRPM (0xCB) in 100-RPM units
    if (ecCB > 0u && ecCB <= 120u) {
        outRpm        = static_cast<uint32_t>(ecCB) * 100u;
        outActiveKind = kLGFanRpmActiveFrpm100;
        return;
    }

    // 4. EC CFSH (0xAE) / CFSP (0xAF): <= 120 treated as *100 RPM, else direct 16-bit BE RPM
    const uint32_t cf16 =
        (static_cast<uint32_t>(ecAE) << 8u) | static_cast<uint32_t>(ecAF);
    if (cf16 > 0u && cf16 <= kLGFanAutoRpmSanityMax) {
        outRpm        = (cf16 <= 120u)
                        ? (cf16 * 100u)
                        : static_cast<uint32_t>(lgGramFanClampRpm(cf16));
        outActiveKind = kLGFanRpmActiveCfsp;
        return;
    }

    // 5. Fan stopped or no readable tach source
    outRpm        = 0u;
    outActiveKind = kLGFanRpmActiveNone;
}

static inline uint32_t lgGramFanDecodeCustomRpm(uint32_t source, uint8_t b0, uint8_t b1) {
    uint32_t raw = 0u;
    switch (source) {
        case kLGFanRpmSourceEc16Le:
            raw = static_cast<uint32_t>(b0) | (static_cast<uint32_t>(b1) << 8u);
            break;
        case kLGFanRpmSourceEc16Be:
            raw = (static_cast<uint32_t>(b0) << 8u) | static_cast<uint32_t>(b1);
            break;
        case kLGFanRpmSourceEc8x100:
            raw = static_cast<uint32_t>(b0) * 100u;
            break;
        case kLGFanRpmSourceEc8x50:
            raw = static_cast<uint32_t>(b0) * 50u;
            break;
        case kLGFanRpmSourceEc8x25:
            raw = static_cast<uint32_t>(b0) * 25u;
            break;
        default:
            return 0u;
    }
    return static_cast<uint32_t>(lgGramFanClampRpm(raw));
}

// ============================================================================
// Pure-Integer Intel RAPL (MSR 0x610 + MCHBAR 0x59A0) Helpers
// ============================================================================

static inline uint32_t lgGramRaplDecodeMilliwatts(uint64_t regVal, uint32_t shift, bool isPl2) {
    if (shift > kLGFanRaplMaxShift) {
        return 0u;
    }
    const uint64_t raw = isPl2 ? ((regVal >> 32u) & 0x7FFFULL) : (regVal & 0x7FFFULL);
    return static_cast<uint32_t>((raw * 1000ULL) >> shift);
}

static inline uint32_t lgGramRaplDecodeWatts(uint64_t regVal, uint32_t shift, bool isPl2) {
    if (shift > kLGFanRaplMaxShift) {
        return 0u;
    }
    const uint64_t raw  = isPl2 ? ((regVal >> 32u) & 0x7FFFULL) : (regVal & 0x7FFFULL);
    const uint64_t half = (shift > 0u) ? (1ULL << (shift - 1u)) : 0ULL;
    return static_cast<uint32_t>((raw + half) >> shift);
}

static inline uint64_t lgGramRaplBuildReg(uint64_t baseReg,
                                          uint32_t shift,
                                          uint32_t pl1Watts,
                                          uint32_t pl2Watts) {
    const uint32_t effShift = (shift <= kLGFanRaplMaxShift) ? shift : 3u;
    uint64_t raw1 = static_cast<uint64_t>(pl1Watts) << effShift;
    uint64_t raw2 = static_cast<uint64_t>(pl2Watts) << effShift;
    if (raw1 < 1ULL) {
        raw1 = 1ULL;
    } else if (raw1 > 0x7FFFULL) {
        raw1 = 0x7FFFULL;
    }
    if (raw2 < 1ULL) {
        raw2 = 1ULL;
    } else if (raw2 > 0x7FFFULL) {
        raw2 = 0x7FFFULL;
    }

    // Preserve time-window bits (23:17, 55:49) and reserved bits (31:24, 62:56).
    // Clear PL1 [16:0], PL2 [48:32], and LOCK [63].
    constexpr uint64_t kClearMask =
        0x0001FFFFULL | (0x0001FFFFULL << 32u) | (1ULL << 63u);
    uint64_t reg = baseReg & ~kClearMask;

    // Set PL1 (14:0), enable (15), clamp (16) and PL2 (46:32), enable (47), clamp (48)
    reg |= raw1 | (1ULL << 15u) | (1ULL << 16u);
    reg |= (raw2 << 32u) | (1ULL << 47u) | (1ULL << 48u);
    // ALWAYS keep LOCK bit 63 = 0
    reg &= ~(1ULL << 63u);
    return reg;
}

static inline void lgGramPerfTargetWatts(uint32_t perfMode,
                                         uint32_t bootPl1W,
                                         uint32_t bootPl2W,
                                         uint32_t &outPl1W,
                                         uint32_t &outPl2W) {
    const uint32_t b1 = (bootPl1W >= 8u && bootPl1W <= 65u) ? bootPl1W : 28u;
    const uint32_t b2 = (bootPl2W >= 12u && bootPl2W <= 100u) ? bootPl2W : 56u;

    switch (perfMode) {
        case kLGFanPerfEco: {
            uint32_t p1 = (12u < b1) ? 12u : b1;
            if (p1 < 8u) {
                p1 = 8u;
            }
            uint32_t p2 = (18u < b2) ? 18u : b2;
            if (p2 < p1) {
                p2 = p1;
            }
            outPl1W = p1;
            outPl2W = p2;
            break;
        }
        case kLGFanPerfPerformance: {
            uint32_t p1 = (b1 > 38u) ? b1 : 38u;
            if (p1 > 45u) {
                p1 = 45u;
            }
            uint32_t p2 = (b2 > 56u) ? b2 : 56u;
            if (p2 > 64u) {
                p2 = 64u;
            }
            if (p2 < p1) {
                p2 = p1;
            }
            outPl1W = p1;
            outPl2W = p2;
            break;
        }
        case kLGFanPerfBalanced:
        default:
            outPl1W = b1;
            outPl2W = b2;
            break;
    }
}

// Compute effective hardware PL1 (mW) and PL2 (W) as min of readable positive MSR & MMIO domains
static inline void lgGramRaplEffectiveLimits(bool     msrReadable,
                                             uint64_t msrVal,
                                             bool     mmioReadable,
                                             uint64_t mmioVal,
                                             uint32_t shift,
                                             uint32_t &outPl1Mw,
                                             uint32_t &outPl2W) {
    const uint32_t msrPl1  = msrReadable  ? lgGramRaplDecodeMilliwatts(msrVal, shift, false) : 0u;
    const uint32_t mmioPl1 = mmioReadable ? lgGramRaplDecodeMilliwatts(mmioVal, shift, false) : 0u;
    if (msrPl1 > 0u && mmioPl1 > 0u) {
        outPl1Mw = (msrPl1 < mmioPl1) ? msrPl1 : mmioPl1;
    } else {
        outPl1Mw = (msrPl1 > 0u) ? msrPl1 : mmioPl1;
    }

    const uint32_t msrPl2  = msrReadable  ? lgGramRaplDecodeWatts(msrVal, shift, true) : 0u;
    const uint32_t mmioPl2 = mmioReadable ? lgGramRaplDecodeWatts(mmioVal, shift, true) : 0u;
    if (msrPl2 > 0u && mmioPl2 > 0u) {
        outPl2W = (msrPl2 < mmioPl2) ? msrPl2 : mmioPl2;
    } else {
        outPl2W = (msrPl2 > 0u) ? msrPl2 : mmioPl2;
    }
}

// ============================================================================
// Boot & Post-Wake DFAN Enforce State Machine
// ============================================================================

struct LGGramFanEnforceState {
    uint32_t ticksRemaining;
    bool     userOverridden;
    bool     isWakeEnforce;
};

static inline void lgGramFanEnforceInitBoot(LGGramFanEnforceState &state) {
    state.ticksRemaining = kLGFanBootEnforceTicks;
    state.userOverridden = false;
    state.isWakeEnforce  = false;
}

static inline void lgGramFanEnforceOnUserChange(LGGramFanEnforceState &state) {
    state.userOverridden = true;
    state.isWakeEnforce  = false;
    state.ticksRemaining = 0u;
}

static inline void lgGramFanEnforceOnWake(LGGramFanEnforceState &state) {
    state.isWakeEnforce  = true;
    state.ticksRemaining = kLGFanWakeEnforceTicks;
}

static inline bool lgGramFanEnforceTick(LGGramFanEnforceState &state,
                                        uint32_t desiredMode,
                                        uint32_t dfanRaw) {
    if (state.ticksRemaining == 0u) {
        return false;
    }
    state.ticksRemaining--;
    const bool active = (!state.userOverridden) || state.isWakeEnforce;
    if (state.ticksRemaining == 0u) {
        state.isWakeEnforce = false;
    }
    if (!active) {
        return false;
    }
    return (dfanRaw & 0xFFu) != lgGramFanModeToDfanByte(desiredMode);
}

// ============================================================================
// Thermal, Mode Validation, Hotkey Classification, and v3 Async Packing
// ============================================================================

static inline uint32_t lgGramFanDecodeTjMax(uint64_t msrTempTarget) {
    const uint32_t tj = static_cast<uint32_t>((msrTempTarget >> 16u) & 0xFFu);
    if (tj >= 50u && tj <= 125u) {
        return tj;
    }
    return kLGFanDefaultTjMaxC;
}

static inline int32_t lgGramFanDecodeCpuPkgTemp(uint32_t tjMaxC, uint64_t msrPkgThermStatus) {
    if ((msrPkgThermStatus & (1ULL << 31u)) == 0ULL) {
        return -1;
    }
    const uint32_t effTj = (tjMaxC >= 50u && tjMaxC <= 125u) ? tjMaxC : kLGFanDefaultTjMaxC;
    const uint32_t readout = static_cast<uint32_t>((msrPkgThermStatus >> 16u) & 0x7Fu);
    int32_t tempC = static_cast<int32_t>(effTj) - static_cast<int32_t>(readout);
    if (tempC < 0) {
        tempC = 0;
    } else if (tempC > 125) {
        tempC = 125;
    }
    return tempC;
}

static inline int32_t lgGramFanDecodeEcTemp(uint32_t rawByte) {
    const uint32_t v = rawByte & 0xFFu;
    if (v <= 125u) {
        return static_cast<int32_t>(v);
    }
    return -1;
}

static inline bool lgGramFanIsValidMode(uint32_t mode) {
    return mode <= kLGFanModeLow;
}

static inline bool lgGramFanIsValidPerfMode(uint32_t perfMode) {
    return perfMode < kLGFanPerfCount;
}

static inline bool lgGramFanIsHotkeyTrigger(uint32_t trigger) {
    return trigger == kLGFanTriggerHotkeyFnF1 ||
           trigger == kLGFanTriggerHotkeyFnF9 ||
           trigger == kLGFanTriggerHotkeyModFnF1;
}

// v0.3.0: ONLY Fn+F1 (0x0F070002 / fallbacks) and Fn+F9 (0x0F020000); Fn+Q (0x30010051) removed!
static inline bool lgGramFanClassifyHotkey(uint32_t notifyCode, uint32_t eventCode,
                                           uint32_t &outTrigger) {
    if (notifyCode == kLGFanNotifyMisc) {
        if (eventCode == kLGFanEventFnF1 || eventCode == kLGFanEventQ3eFallback) {
            outTrigger = kLGFanTriggerHotkeyFnF1;
            return true;
        }
        if (eventCode == kLGFanEventFnF9) {
            outTrigger = kLGFanTriggerHotkeyFnF9;
            return true;
        }
    } else if (notifyCode == kLGFanNotifyLegacy) {
        if (eventCode == kLGFanEventLegacyFnF1) {
            outTrigger = kLGFanTriggerHotkeyFnF1;
            return true;
        }
    }
    return false;
}

static inline bool lgGramFanShouldDebounce(uint64_t nowNs, uint64_t lastNs, uint64_t windowNs) {
    if (lastNs == 0ULL) {
        return false;
    }
    if (nowNs < lastNs) {
        return false;
    }
    return (nowNs - lastNs) < windowNs;
}

// v3 async payload layout (matches common/LGGramFanShared.hpp lines 159-171):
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
static inline void lgGramFanPackAsyncArgs(uint32_t coolingMode,
                                          uint32_t perfMode,
                                          uint32_t changeKind,
                                          uint32_t pl1Milliwatts,
                                          uint32_t pl2Watts,
                                          uint32_t fanRpm,
                                          uint32_t dfanRaw,
                                          uint32_t coolingMapPacked,
                                          int32_t  cpuPkgTempC,
                                          int32_t  ecTmp1C,
                                          int32_t  ecTmp2C,
                                          uint32_t triggerSource,
                                          uint32_t changeSeq,
                                          uint64_t outArgs[kLGFanAsyncArgCount]) {
    const uint32_t pl1Watts = (pl1Milliwatts + 500u) / 1000u;
    const uint64_t tCpu     = static_cast<uint64_t>(static_cast<uint16_t>(cpuPkgTempC));
    const uint64_t tTmp1    = static_cast<uint64_t>(static_cast<uint16_t>(ecTmp1C));
    const uint64_t tTmp2    = static_cast<uint64_t>(static_cast<uint16_t>(ecTmp2C));

    outArgs[kLGFanAsyncArgMode] =
        static_cast<uint64_t>(coolingMode & 0xFFu)
        | (static_cast<uint64_t>(perfMode & 0xFFu) << 8u)
        | (static_cast<uint64_t>(changeKind & 0xFFu) << 16u)
        | (static_cast<uint64_t>(pl1Watts & 0xFFFFu) << 24u)
        | (static_cast<uint64_t>(pl2Watts & 0xFFFFu) << 40u);

    outArgs[kLGFanAsyncArgRpmDfan] =
        static_cast<uint64_t>(fanRpm)
        | (static_cast<uint64_t>(dfanRaw & 0xFFu) << 32u)
        | (static_cast<uint64_t>(coolingMapPacked & 0xFFFFFFu) << 40u);

    outArgs[kLGFanAsyncArgTemps] = tCpu | (tTmp1 << 16u) | (tTmp2 << 32u);

    outArgs[kLGFanAsyncArgMeta] =
        static_cast<uint64_t>(triggerSource & 0xFFu)
        | (static_cast<uint64_t>(changeSeq) << 8u);
}

// Self-contained byte-level insertion sort (zero external qsort symbol, safe on _Atomic structs
// prior to VirtualSMC publication).
static inline void lgGramFanInsertionSort(void *base,
                                          size_t count,
                                          size_t elemSize,
                                          int (*cmp)(const void *, const void *)) {
    if (!base || count < 2u || elemSize == 0u || !cmp) {
        return;
    }
    uint8_t *bytes = static_cast<uint8_t *>(base);
    uint8_t stackTmp[64];
    for (size_t i = 1u; i < count; ++i) {
        if (elemSize <= sizeof(stackTmp)) {
            memcpy(stackTmp, bytes + i * elemSize, elemSize);
            size_t j = i;
            while (j > 0u && cmp(bytes + (j - 1u) * elemSize, stackTmp) > 0) {
                memcpy(bytes + j * elemSize, bytes + (j - 1u) * elemSize, elemSize);
                --j;
            }
            if (j != i) {
                memcpy(bytes + j * elemSize, stackTmp, elemSize);
            }
        } else {
            size_t j = i;
            while (j > 0u && cmp(bytes + (j - 1u) * elemSize, bytes + j * elemSize) > 0) {
                uint8_t *a = bytes + (j - 1u) * elemSize;
                uint8_t *b = bytes + j * elemSize;
                for (size_t k = 0u; k < elemSize; ++k) {
                    const uint8_t t = a[k];
                    a[k] = b[k];
                    b[k] = t;
                }
                --j;
            }
        }
    }
}

#endif /* LG_GRAM_FAN_LOGIC_HPP */
