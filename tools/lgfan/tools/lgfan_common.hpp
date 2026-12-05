#ifndef LG_GRAM_FAN_TOOLS_COMMON_HPP
#define LG_GRAM_FAN_TOOLS_COMMON_HPP

#include "LGGramFanShared.hpp"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

static constexpr const char *kLGFanOsdNotificationName         = "com.lggram.lgfan.showosd";
static constexpr const char *kLGFanReloadPrefsNotificationName = "com.lggram.lgfan.reloadprefs";
static constexpr const char *kLGFanHudPrefsDomain              = "com.lggram.lgfan-hud";
static constexpr const char *kLGFanPrefKeyF1HotkeyMode         = "F1HotkeyMode";

static constexpr const char *kLGFanPrefKeyCoolingForEco         = "CoolingForEco";
static constexpr const char *kLGFanPrefKeyCoolingForBalanced    = "CoolingForBalanced";
static constexpr const char *kLGFanPrefKeyCoolingForPerformance = "CoolingForPerformance";

static constexpr const char *kLGFanOsdKeyMode       = "mode";
static constexpr const char *kLGFanOsdKeyPerfMode   = "perfMode";
static constexpr const char *kLGFanOsdKeyChangeKind = "changeKind";
static constexpr const char *kLGFanOsdKeyPl1Watts   = "pl1Watts";
static constexpr const char *kLGFanOsdKeyPl2Watts   = "pl2Watts";
static constexpr const char *kLGFanOsdKeyRpm        = "rpm";
static constexpr const char *kLGFanOsdKeyCpuTemp    = "cpuTemp";
static constexpr const char *kLGFanOsdKeyEcTmp1     = "ecTmp1";
static constexpr const char *kLGFanOsdKeyEcTmp2     = "ecTmp2";
static constexpr const char *kLGFanOsdKeyDfan       = "dfan";
static constexpr const char *kLGFanOsdKeyTrigger    = "trigger";
static constexpr const char *kLGFanOsdKeySeq        = "seq";

struct LGGramFanAsyncEvent {
    uint32_t coolingMode;      // LGGramFanMode (0..3)
    uint32_t perfMode;         // LGGramPerfMode (0..2)
    uint32_t changeKind;       // LGGramFanChangeKind (0=Cooling, 1=Performance, 2=RawFnF1)
    uint32_t pl1Watts;         // Active PL1 in watts (0 if unavailable)
    uint32_t pl2Watts;         // Active PL2 in watts (0 if unavailable)
    uint32_t fanRpm;           // Live fan RPM (0 if no tachometer)
    uint32_t dfanRaw;          // Raw EC 0xCF byte
    uint32_t coolingMapPacked; // Low 24 bits: b0=cool(Eco), b1=cool(Balanced), b2=cool(Perf)
    int16_t  cpuPkgTempC;      // CPU package temp in C (-1 if unavailable)
    int16_t  ecTmp1C;          // EC 0xC8 PCH VR temp in C (-1 if unavailable)
    int16_t  ecTmp2C;          // EC 0xC9 MB temp in C (-1 if unavailable)
    uint32_t triggerSource;    // LGGramFanTrigger
    uint32_t changeSeq;        // Monotonic sequence counter
};

static inline bool lgFanIsValidMode(uint32_t mode) {
    return mode <= kLGFanModeLow;
}

static inline bool lgFanIsValidPerfMode(uint32_t perfMode) {
    return perfMode < kLGFanPerfCount;
}

// Modifier detection for Option/Shift/Control + Fn+F1 (zero-TCC CGEventSourceFlagsState):
// Shift = 0x20000, Control = 0x40000, Alternate/Option = 0x80000 -> mask 0xE0000
static inline bool lgFanModifiersRequestCooling(uint64_t cgFlags) {
    return (cgFlags & 0xE0000ULL) != 0ULL;
}

static inline const char *lgFanPrefKeyForPerfMode(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return kLGFanPrefKeyCoolingForEco;
        case kLGFanPerfBalanced:    return kLGFanPrefKeyCoolingForBalanced;
        case kLGFanPerfPerformance: return kLGFanPrefKeyCoolingForPerformance;
        default:                    return nullptr;
    }
}

static inline uint64_t lgFanPackTempsArg(int32_t cpuPkgTempC, int32_t ecTmp1C, int32_t ecTmp2C) {
    uint64_t c  = static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(cpuPkgTempC)));
    uint64_t t1 = static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(ecTmp1C)));
    uint64_t t2 = static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(ecTmp2C)));
    return c | (t1 << 16) | (t2 << 32);
}

static inline void lgFanPackAsyncArgs(const LGGramFanAsyncEvent &ev, uint64_t outArgs[kLGFanAsyncArgCount]) {
    outArgs[kLGFanAsyncArgMode] =
          static_cast<uint64_t>(ev.coolingMode & 0xFFu)
        | (static_cast<uint64_t>(ev.perfMode & 0xFFu) << 8)
        | (static_cast<uint64_t>(ev.changeKind & 0xFFu) << 16)
        | (static_cast<uint64_t>(ev.pl1Watts & 0xFFFFu) << 24)
        | (static_cast<uint64_t>(ev.pl2Watts & 0xFFFFu) << 40);

    outArgs[kLGFanAsyncArgRpmDfan] =
          static_cast<uint64_t>(ev.fanRpm)
        | (static_cast<uint64_t>(ev.dfanRaw & 0xFFu) << 32)
        | (static_cast<uint64_t>(ev.coolingMapPacked & 0xFFFFFFu) << 40);

    outArgs[kLGFanAsyncArgTemps] = lgFanPackTempsArg(ev.cpuPkgTempC, ev.ecTmp1C, ev.ecTmp2C);

    outArgs[kLGFanAsyncArgMeta] =
          static_cast<uint64_t>(ev.triggerSource & 0xFFu)
        | (static_cast<uint64_t>(ev.changeSeq) << 8);
}

static inline LGGramFanAsyncEvent lgFanUnpackAsyncArgs(const uint64_t *args, uint32_t numArgs) {
    LGGramFanAsyncEvent ev{};
    ev.coolingMode      = kLGFanModeUnknown;
    ev.perfMode         = kLGFanPerfBalanced;
    ev.changeKind       = kLGFanChangeCooling;
    ev.pl1Watts         = 0u;
    ev.pl2Watts         = 0u;
    ev.fanRpm           = 0u;
    ev.dfanRaw          = 0xFFu;
    ev.coolingMapPacked = lgGramPackCoolingMap(
        lgGramDefaultCoolingForPerf(kLGFanPerfEco),
        lgGramDefaultCoolingForPerf(kLGFanPerfBalanced),
        lgGramDefaultCoolingForPerf(kLGFanPerfPerformance),
        0u) & 0xFFFFFFu;
    ev.cpuPkgTempC      = -1;
    ev.ecTmp1C          = -1;
    ev.ecTmp2C          = -1;
    ev.triggerSource    = kLGFanTriggerOther;
    ev.changeSeq        = 0u;

    if (!args) {
        return ev;
    }

    if (numArgs > kLGFanAsyncArgMode) {
        uint64_t a0 = args[kLGFanAsyncArgMode];
        ev.coolingMode = static_cast<uint32_t>(a0 & 0xFFu);
        ev.perfMode    = static_cast<uint32_t>((a0 >> 8) & 0xFFu);
        ev.changeKind  = static_cast<uint32_t>((a0 >> 16) & 0xFFu);
        ev.pl1Watts    = static_cast<uint32_t>((a0 >> 24) & 0xFFFFu);
        ev.pl2Watts    = static_cast<uint32_t>((a0 >> 40) & 0xFFFFu);
    }
    if (numArgs > kLGFanAsyncArgRpmDfan) {
        uint64_t rd = args[kLGFanAsyncArgRpmDfan];
        ev.fanRpm           = static_cast<uint32_t>(rd & 0xFFFFFFFFu);
        ev.dfanRaw          = static_cast<uint32_t>((rd >> 32) & 0xFFu);
        ev.coolingMapPacked = static_cast<uint32_t>((rd >> 40) & 0xFFFFFFu);
    }
    if (numArgs > kLGFanAsyncArgTemps) {
        uint64_t t = args[kLGFanAsyncArgTemps];
        ev.cpuPkgTempC = static_cast<int16_t>(t & 0xFFFFu);
        ev.ecTmp1C     = static_cast<int16_t>((t >> 16) & 0xFFFFu);
        ev.ecTmp2C     = static_cast<int16_t>((t >> 32) & 0xFFFFu);
    }
    if (numArgs > kLGFanAsyncArgMeta) {
        uint64_t m = args[kLGFanAsyncArgMeta];
        ev.triggerSource = static_cast<uint32_t>(m & 0xFFu);
        ev.changeSeq     = static_cast<uint32_t>((m >> 8) & 0xFFFFFFFFu);
    }
    return ev;
}

static inline bool lgFanDecodeFnlkBit(uint8_t ec73) {
    return (ec73 & 0x04u) != 0;
}

static inline bool lgFanDecodeDptfBit(uint8_t ecAA) {
    return (ecAA & 0x01u) != 0;
}

static inline uint16_t lgFanDecodeU16Le(uint8_t lo, uint8_t hi) {
    return static_cast<uint16_t>(static_cast<uint16_t>(lo) | (static_cast<uint16_t>(hi) << 8));
}

static inline uint16_t lgFanDecodeU16Be(uint8_t hi, uint8_t lo) {
    return static_cast<uint16_t>((static_cast<uint16_t>(hi) << 8) | static_cast<uint16_t>(lo));
}

struct LGGramRaplDecoded {
    double pl1Watts;
    double pl2Watts;
    bool   pl1Enabled;
    bool   pl1Clamped;
    bool   pl2Enabled;
    bool   pl2Clamped;
    bool   locked;
};

static inline LGGramRaplDecoded lgFanDecodeRaplReg(uint64_t raw, uint32_t powerUnitShift) {
    LGGramRaplDecoded d{};
    uint32_t shift = (powerUnitShift <= 15u) ? powerUnitShift : 3u;
    double divisor = static_cast<double>(1u << shift);
    uint32_t pl1Raw = static_cast<uint32_t>(raw & 0x7FFFu);
    uint32_t pl2Raw = static_cast<uint32_t>((raw >> 32) & 0x7FFFu);
    d.pl1Watts   = static_cast<double>(pl1Raw) / divisor;
    d.pl2Watts   = static_cast<double>(pl2Raw) / divisor;
    d.pl1Enabled = ((raw >> 15) & 1ULL) != 0;
    d.pl1Clamped = ((raw >> 16) & 1ULL) != 0;
    d.pl2Enabled = ((raw >> 47) & 1ULL) != 0;
    d.pl2Clamped = ((raw >> 48) & 1ULL) != 0;
    d.locked     = ((raw >> 63) & 1ULL) != 0;
    return d;
}

static inline std::string lgFanLowerAscii(const char *s) {
    std::string out;
    if (!s) {
        return out;
    }
    out.reserve(std::strlen(s));
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(s); *p; ++p) {
        out.push_back(static_cast<char>(std::tolower(*p)));
    }
    return out;
}

static inline bool lgFanParseMode(const char *raw, uint32_t &outMode) {
    if (!raw || raw[0] == '\0') {
        return false;
    }
    std::string s = lgFanLowerAscii(raw);
    if (s == "low" || s == "3" || s == "ultralow" || s == "ultra-low" || s == "极静") {
        outMode = kLGFanModeLow;
        return true;
    }
    if (s == "silent" || s == "quiet" || s == "1" || s == "安静" || s == "静音") {
        outMode = kLGFanModeSilent;
        return true;
    }
    if (s == "normal" || s == "opt" || s == "optimal" || s == "balanced" || s == "0" || s == "标准") {
        outMode = kLGFanModeNormal;
        return true;
    }
    if (s == "high" || s == "perf" || s == "performance" || s == "max" || s == "2" || s == "高性能" || s == "性能") {
        outMode = kLGFanModeHigh;
        return true;
    }
    return false;
}

static inline bool lgFanParsePerfMode(const char *raw, uint32_t &outPerf) {
    if (!raw || raw[0] == '\0') {
        return false;
    }
    std::string s = lgFanLowerAscii(raw);
    if (s == "eco" || s == "save" || s == "powersave" || s == "0" || s == "节能") {
        outPerf = kLGFanPerfEco;
        return true;
    }
    if (s == "balanced" || s == "normal" || s == "std" || s == "standard" || s == "1" || s == "标准" || s == "均衡") {
        outPerf = kLGFanPerfBalanced;
        return true;
    }
    if (s == "performance" || s == "perf" || s == "high" || s == "boost" || s == "2" || s == "高性能" || s == "性能") {
        outPerf = kLGFanPerfPerformance;
        return true;
    }
    return false;
}

static inline bool lgFanParseTrigger(const char *raw, uint32_t &outTrigger) {
    if (!raw || raw[0] == '\0') {
        return false;
    }
    std::string s = lgFanLowerAscii(raw);
    if (s == "boot" || s == "0") {
        outTrigger = kLGFanTriggerBoot;
        return true;
    }
    if (s == "wake" || s == "1") {
        outTrigger = kLGFanTriggerWake;
        return true;
    }
    if (s == "fn+f1" || s == "fnf1" || s == "fn_f1" || s == "2") {
        outTrigger = kLGFanTriggerHotkeyFnF1;
        return true;
    }
    if (s == "fn+f9" || s == "fnf9" || s == "fn_f9" || s == "3") {
        outTrigger = kLGFanTriggerHotkeyFnF9;
        return true;
    }
    if (s == "mod_fn_f1" || s == "mod+fn+f1" || s == "modfnf1" ||
        s == "opt_fn_f1" || s == "shift_fn_f1" || s == "4") {
        outTrigger = kLGFanTriggerHotkeyModFnF1;
        return true;
    }
    if (s == "cli" || s == "5") {
        outTrigger = kLGFanTriggerCli;
        return true;
    }
    if (s == "auto" || s == "other" || s == "6") {
        outTrigger = kLGFanTriggerOther;
        return true;
    }
    return false;
}

enum LGFanF1HotkeyMode : uint32_t {
    kLGFanF1ModeAuto = 0,
    kLGFanF1ModeOn   = 1,
    kLGFanF1ModeOff  = 2
};

static inline bool lgFanParseF1HotkeyMode(const char *raw, uint32_t &outMode) {
    if (!raw || raw[0] == '\0') {
        return false;
    }
    std::string s = lgFanLowerAscii(raw);
    if (s == "auto") {
        outMode = kLGFanF1ModeAuto;
        return true;
    }
    if (s == "on" || s == "enable" || s == "enabled" || s == "true" || s == "1") {
        outMode = kLGFanF1ModeOn;
        return true;
    }
    if (s == "off" || s == "disable" || s == "disabled" || s == "false" || s == "0") {
        outMode = kLGFanF1ModeOff;
        return true;
    }
    return false;
}

static inline const char *lgFanF1HotkeyModeKey(uint32_t mode) {
    switch (mode) {
        case kLGFanF1ModeAuto: return "auto";
        case kLGFanF1ModeOn:   return "on";
        case kLGFanF1ModeOff:  return "off";
        default:               return "auto";
    }
}

static inline const char *lgFanF1HotkeyModeDisplayZhEn(uint32_t mode) {
    switch (mode) {
        case kLGFanF1ModeAuto: return "自动检测 EC Fn-Lock (auto)";
        case kLGFanF1ModeOn:   return "强制启用 Carbon F1 监听 (on)";
        case kLGFanF1ModeOff:  return "关闭 Carbon F1 监听 (off)";
        default:               return "自动检测 EC Fn-Lock (auto)";
    }
}

static inline bool lgFanShouldRegisterF1Hotkey(uint32_t prefMode,
                                               bool driverConnected,
                                               bool hasDiag,
                                               uint8_t ec73Fnlk) {
    switch (prefMode) {
        case kLGFanF1ModeOn:
            return true;
        case kLGFanF1ModeOff:
            return false;
        case kLGFanF1ModeAuto:
        default:
            return driverConnected && hasDiag && lgFanDecodeFnlkBit(ec73Fnlk);
    }
}

static inline const char *lgFanRpmSourceKey(uint32_t src) {
    switch (src) {
        case kLGFanRpmSourceAuto:    return "auto";
        case kLGFanRpmSourceFst:     return "fst";
        case kLGFanRpmSourceEc16Le:  return "ec16le";
        case kLGFanRpmSourceEc16Be:  return "ec16be";
        case kLGFanRpmSourceEc8x100: return "ec8x100";
        case kLGFanRpmSourceEc8x50:  return "ec8x50";
        case kLGFanRpmSourceEc8x25:  return "ec8x25";
        default:                     return "unknown";
    }
}

static inline const char *lgFanRpmSourceDisplayZhEn(uint32_t src) {
    switch (src) {
        case kLGFanRpmSourceAuto:    return "自动探测 (auto)";
        case kLGFanRpmSourceFst:     return "ACPI TFN1._FST (fst)";
        case kLGFanRpmSourceEc16Le:  return "EC 16-bit LE (ec16le)";
        case kLGFanRpmSourceEc16Be:  return "EC 16-bit BE (ec16be)";
        case kLGFanRpmSourceEc8x100: return "EC 8-bit ×100 (ec8x100)";
        case kLGFanRpmSourceEc8x50:  return "EC 8-bit ×50 (ec8x50)";
        case kLGFanRpmSourceEc8x25:  return "EC 8-bit ×25 (ec8x25)";
        default:                     return "未知 (unknown)";
    }
}

static inline const char *lgFanActiveRpmKindKey(uint32_t kind) {
    switch (kind) {
        case kLGFanRpmActiveNone:     return "none";
        case kLGFanRpmActiveFst:      return "tfn1_fst";
        case kLGFanRpmActiveFspdEcrx: return "ec_fspd_0xb4";
        case kLGFanRpmActiveFrpm100:  return "ec_frpm_0xcb_x100";
        case kLGFanRpmActiveCfsp:     return "ec_cfsh_cfsp_0xae";
        case kLGFanRpmActiveCustom:   return "custom_ec";
        default:                      return "unknown";
    }
}

static inline const char *lgFanActiveRpmKindDisplayZhEn(uint32_t kind) {
    switch (kind) {
        case kLGFanRpmActiveNone:     return "无有效读数 (none)";
        case kLGFanRpmActiveFst:      return "ACPI TFN1._FST (tfn1_fst)";
        case kLGFanRpmActiveFspdEcrx: return "EC FSPD 0xB4..0xB5 LE (ec_fspd_0xb4)";
        case kLGFanRpmActiveFrpm100:  return "EC FRPM 0xCB ×100 (ec_frpm_0xcb_x100)";
        case kLGFanRpmActiveCfsp:     return "EC CFSH/CFSP 0xAE..0xAF (ec_cfsh_cfsp_0xae)";
        case kLGFanRpmActiveCustom:   return "自定义 EC 偏移 (custom_ec)";
        default:                      return "未知 (unknown)";
    }
}

static inline bool lgFanParseHexOffsetStrict(const std::string &hexStr, uint32_t maxVal, uint32_t &outVal) {
    if (hexStr.empty()) {
        return false;
    }
    size_t pos = 0;
    if (hexStr.size() >= 2 && hexStr[0] == '0' && (hexStr[1] == 'x' || hexStr[1] == 'X')) {
        pos = 2;
    }
    if (pos >= hexStr.size() || (hexStr.size() - pos) > 8) {
        return false;
    }
    uint32_t acc = 0;
    for (size_t i = pos; i < hexStr.size(); ++i) {
        unsigned char ch = static_cast<unsigned char>(hexStr[i]);
        if (!std::isxdigit(ch)) {
            return false;
        }
        uint32_t nib = 0;
        if (ch >= '0' && ch <= '9') {
            nib = static_cast<uint32_t>(ch - '0');
        } else if (ch >= 'a' && ch <= 'f') {
            nib = static_cast<uint32_t>(ch - 'a' + 10);
        } else {
            nib = static_cast<uint32_t>(ch - 'A' + 10);
        }
        acc = (acc << 4) | nib;
    }
    if (acc > maxVal) {
        return false;
    }
    outVal = acc;
    return true;
}

static inline bool lgFanParseRpmSourceSpec(const char *raw,
                                           uint32_t &outSource,
                                           uint32_t &outOffset,
                                           std::string &errOut) {
    errOut.clear();
    if (!raw || raw[0] == '\0') {
        errOut = "RPM 来源规格为空 (Empty rpm-source spec)";
        return false;
    }
    std::string s = lgFanLowerAscii(raw);
    if (s == "auto") {
        outSource = kLGFanRpmSourceAuto;
        outOffset = 0u;
        return true;
    }
    if (s == "fst") {
        outSource = kLGFanRpmSourceFst;
        outOffset = 0u;
        return true;
    }
    if (s == "frpm") {
        outSource = kLGFanRpmSourceEc8x100;
        outOffset = 0xCBu;
        return true;
    }
    if (s == "fspd") {
        outSource = kLGFanRpmSourceEc16Le;
        outOffset = 0xB4u;
        return true;
    }

    size_t colon = s.find(':');
    if (colon == std::string::npos) {
        errOut = std::string("无效 RPM 来源规格 (Invalid rpm-source spec): ") + raw +
                 " (期望 auto | fst | frpm | fspd | ec16le:<hex> | ec16be:<hex> | ec8x100:<hex> | ec8x50:<hex> | ec8x25:<hex>)";
        return false;
    }

    std::string kind = s.substr(0, colon);
    std::string offStr = s.substr(colon + 1);
    uint32_t src = kLGFanRpmSourceAuto;
    uint32_t maxOffset = 0x1FFu;

    if (kind == "ec16le") {
        src = kLGFanRpmSourceEc16Le;
        maxOffset = 0x1FEu;
    } else if (kind == "ec16be") {
        src = kLGFanRpmSourceEc16Be;
        maxOffset = 0x1FEu;
    } else if (kind == "ec8x100") {
        src = kLGFanRpmSourceEc8x100;
        maxOffset = 0x1FFu;
    } else if (kind == "ec8x50") {
        src = kLGFanRpmSourceEc8x50;
        maxOffset = 0x1FFu;
    } else if (kind == "ec8x25") {
        src = kLGFanRpmSourceEc8x25;
        maxOffset = 0x1FFu;
    } else {
        errOut = std::string("不支持的 RPM 来源前缀 (Unsupported rpm-source type): ") + kind;
        return false;
    }

    uint32_t offset = 0u;
    if (!lgFanParseHexOffsetStrict(offStr, maxOffset, offset)) {
        errOut = std::string("无效 EC 十六进制偏移 (Invalid EC hex offset, expected 0x00..") +
                 (maxOffset == 0x1FEu ? "0x1FE" : "0x1FF") + "): " + offStr;
        return false;
    }

    outSource = src;
    outOffset = offset;
    return true;
}

// ============================================================================
// Cooling Mode Metadata
// ============================================================================

static inline const char *lgFanModeKey(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return "low";
        case kLGFanModeSilent: return "silent";
        case kLGFanModeNormal: return "normal";
        case kLGFanModeHigh:   return "high";
        default:               return "unknown";
    }
}

static inline const char *lgFanModeShortZh(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return "极静";
        case kLGFanModeSilent: return "安静";
        case kLGFanModeNormal: return "标准";
        case kLGFanModeHigh:   return "高性能";
        default:               return "未知";
    }
}

static inline const char *lgFanModeShortEn(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return "Low";
        case kLGFanModeSilent: return "Silent";
        case kLGFanModeNormal: return "Normal";
        case kLGFanModeHigh:   return "High";
        default:               return "Unknown";
    }
}

static inline const char *lgFanModeDisplayZhEn(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return "极静 (Low)";
        case kLGFanModeSilent: return "安静 (Silent)";
        case kLGFanModeNormal: return "标准 (Normal)";
        case kLGFanModeHigh:   return "高性能 (High)";
        default:               return "未知 (Unknown)";
    }
}

static inline const char *lgFanModeTitleZh(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return "极静";
        case kLGFanModeSilent: return "安静";
        case kLGFanModeNormal: return "标准";
        case kLGFanModeHigh:   return "高性能";
        default:               return "未知";
    }
}

static inline const char *lgFanModeBadgeEn(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return "LOW";
        case kLGFanModeSilent: return "SILENT";
        case kLGFanModeNormal: return "NORMAL";
        case kLGFanModeHigh:   return "HIGH";
        default:               return "UNKNOWN";
    }
}

static inline const char *lgFanModeSubtitleZh(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return "最低风噪 · 适合录音与夜间";
        case kLGFanModeSilent: return "静音优先 · 轻度办公续航";
        case kLGFanModeNormal: return "均衡温控 · 日常性能平衡";
        case kLGFanModeHigh:   return "全速散热 · 重载性能释放";
        default:               return "冷却状态同步中";
    }
}

static inline uint32_t lgFanModeBarLevel(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return 1u;
        case kLGFanModeSilent: return 2u;
        case kLGFanModeNormal: return 3u;
        case kLGFanModeHigh:   return 4u;
        default:               return 0u;
    }
}

// ============================================================================
// Performance Mode Metadata (v0.3.0 RAPL PL1/PL2)
// ============================================================================

static inline const char *lgFanPerfModeKey(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return "eco";
        case kLGFanPerfBalanced:    return "balanced";
        case kLGFanPerfPerformance: return "performance";
        default:                    return "unknown";
    }
}

static inline const char *lgFanPerfModeShortZh(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return "节能";
        case kLGFanPerfBalanced:    return "标准";
        case kLGFanPerfPerformance: return "高性能";
        default:                    return "未知";
    }
}

static inline const char *lgFanPerfModeTitleZh(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return "节能模式";
        case kLGFanPerfBalanced:    return "标准模式";
        case kLGFanPerfPerformance: return "高性能模式";
        default:                    return "未知模式";
    }
}

static inline const char *lgFanPerfModeBadgeEn(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return "ECO";
        case kLGFanPerfBalanced:    return "BALANCED";
        case kLGFanPerfPerformance: return "PERFORMANCE";
        default:                    return "UNKNOWN";
    }
}

static inline const char *lgFanPerfModeDisplayZhEn(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return "节能 (Eco)";
        case kLGFanPerfBalanced:    return "标准 (Balanced)";
        case kLGFanPerfPerformance: return "高性能 (Performance)";
        default:                    return "未知 (Unknown)";
    }
}

static inline const char *lgFanPerfModeSubtitleZh(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return "低功耗省电 · 延长电池续航";
        case kLGFanPerfBalanced:    return "均衡性能 · 日常能效平衡";
        case kLGFanPerfPerformance: return "高功耗释放 · 满载持续输出";
        default:                    return "性能状态同步中";
    }
}

static inline uint32_t lgFanPerfModeBarLevel(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return 1u;
        case kLGFanPerfBalanced:    return 2u;
        case kLGFanPerfPerformance: return 3u;
        default:                    return 0u;
    }
}

static inline uint32_t lgFanSamplePl1WattsForPerf(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return 12u;
        case kLGFanPerfBalanced:    return 28u;
        case kLGFanPerfPerformance: return 38u;
        default:                    return 28u;
    }
}

static inline uint32_t lgFanSamplePl2WattsForPerf(uint32_t perfMode) {
    switch (perfMode) {
        case kLGFanPerfEco:         return 18u;
        case kLGFanPerfBalanced:    return 45u;
        case kLGFanPerfPerformance: return 56u;
        default:                    return 45u;
    }
}

// ============================================================================
// Trigger & ChangeKind Metadata (v0.3.0: Fn+Q removed)
// ============================================================================

static inline const char *lgFanChangeKindKey(uint32_t changeKind) {
    switch (changeKind) {
        case kLGFanChangeCooling:     return "cooling";
        case kLGFanChangePerformance: return "performance";
        case kLGFanChangeRawFnF1:     return "raw_fn_f1";
        default:                      return "unknown";
    }
}

static inline const char *lgFanTriggerKey(uint32_t trigger) {
    switch (trigger) {
        case kLGFanTriggerBoot:          return "boot";
        case kLGFanTriggerWake:          return "wake";
        case kLGFanTriggerHotkeyFnF1:    return "fn_f1";
        case kLGFanTriggerHotkeyFnF9:    return "fn_f9";
        case kLGFanTriggerHotkeyModFnF1: return "mod_fn_f1";
        case kLGFanTriggerCli:           return "cli";
        default:                         return "other";
    }
}

static inline const char *lgFanTriggerDisplayZhEn(uint32_t trigger) {
    switch (trigger) {
        case kLGFanTriggerBoot:          return "开机默认 (Boot)";
        case kLGFanTriggerWake:          return "唤醒恢复 (Wake)";
        case kLGFanTriggerHotkeyFnF1:    return "快捷键 (Fn+F1)";
        case kLGFanTriggerHotkeyFnF9:    return "快捷键 (Fn+F9)";
        case kLGFanTriggerHotkeyModFnF1: return "快捷键 (修饰+Fn+F1)";
        case kLGFanTriggerCli:           return "命令行 (CLI)";
        default:                         return "自动/其他 (AUTO)";
    }
}

static inline const char *lgFanTriggerHudTag(uint32_t trigger) {
    switch (trigger) {
        case kLGFanTriggerHotkeyFnF1:    return "Fn+F1";
        case kLGFanTriggerHotkeyFnF9:    return "Fn+F9";
        case kLGFanTriggerHotkeyModFnF1: return "⌥/⇧+Fn+F1";
        case kLGFanTriggerCli:           return "CLI";
        case kLGFanTriggerBoot:
        case kLGFanTriggerWake:
        default:                         return "AUTO";
    }
}

// Formats the fan telemetry segment for HUD/CLI (Option A):
// - fanRpm > 0: displays live tachometer RPM ("风扇 <N> RPM")
// - fanRpm == 0: displays "EC 温控" so models without an EC tachometer (e.g. 16Z90RS)
//   do not show a misleading "0 RPM" while the fan is spinning under EC thermal control.
static inline std::string lgFanFormatHudFanSegment(uint32_t fanRpm) {
    if (fanRpm > 0u) {
        return "风扇 " + std::to_string(fanRpm) + " RPM";
    }
    return "EC 温控";
}

// Sample telemetry used only for `lgfan osd-test` / `lgfan-hud --preview` when kext is not loaded
static inline LGGramFanAsyncEvent lgFanSampleEventForCooling(uint32_t coolMode,
                                                             uint32_t perfMode,
                                                             uint32_t trigger) {
    LGGramFanAsyncEvent ev{};
    ev.coolingMode   = lgFanIsValidMode(coolMode) ? coolMode : kLGFanModeLow;
    ev.perfMode      = lgFanIsValidPerfMode(perfMode) ? perfMode : kLGFanPerfBalanced;
    ev.changeKind    = kLGFanChangeCooling;
    ev.pl1Watts      = lgFanSamplePl1WattsForPerf(ev.perfMode);
    ev.pl2Watts      = lgFanSamplePl2WattsForPerf(ev.perfMode);
    ev.dfanRaw       = lgGramFanModeToDfanByte(ev.coolingMode);
    ev.coolingMapPacked = lgGramPackCoolingMap(
        (ev.perfMode == kLGFanPerfEco) ? ev.coolingMode : lgGramDefaultCoolingForPerf(kLGFanPerfEco),
        (ev.perfMode == kLGFanPerfBalanced) ? ev.coolingMode : lgGramDefaultCoolingForPerf(kLGFanPerfBalanced),
        (ev.perfMode == kLGFanPerfPerformance) ? ev.coolingMode : lgGramDefaultCoolingForPerf(kLGFanPerfPerformance),
        0u) & 0xFFFFFFu;
    ev.triggerSource = trigger;
    ev.changeSeq     = 1u;

    switch (ev.coolingMode) {
        case kLGFanModeLow:
            ev.fanRpm      = 0u;
            ev.cpuPkgTempC = 39;
            ev.ecTmp1C     = 32;
            ev.ecTmp2C     = 30;
            break;
        case kLGFanModeSilent:
            ev.fanRpm      = 0u;
            ev.cpuPkgTempC = 45;
            ev.ecTmp1C     = 35;
            ev.ecTmp2C     = 32;
            break;
        case kLGFanModeNormal:
            ev.fanRpm      = 0u;
            ev.cpuPkgTempC = 54;
            ev.ecTmp1C     = 39;
            ev.ecTmp2C     = 35;
            break;
        case kLGFanModeHigh:
            ev.fanRpm      = 0u;
            ev.cpuPkgTempC = 68;
            ev.ecTmp1C     = 43;
            ev.ecTmp2C     = 38;
            break;
        default:
            ev.fanRpm      = 0u;
            ev.cpuPkgTempC = -1;
            ev.ecTmp1C     = -1;
            ev.ecTmp2C     = -1;
            break;
    }
    return ev;
}

static inline LGGramFanAsyncEvent lgFanSampleEventForPerf(uint32_t perfMode, uint32_t trigger) {
    uint32_t validPerf = lgFanIsValidPerfMode(perfMode) ? perfMode : kLGFanPerfBalanced;
    uint32_t coolMode  = lgGramDefaultCoolingForPerf(validPerf);
    LGGramFanAsyncEvent ev = lgFanSampleEventForCooling(coolMode, validPerf, trigger);
    ev.changeKind = kLGFanChangePerformance;
    switch (validPerf) {
        case kLGFanPerfEco:
            ev.cpuPkgTempC = 38;
            ev.ecTmp1C     = 31;
            ev.ecTmp2C     = 29;
            break;
        case kLGFanPerfBalanced:
            ev.cpuPkgTempC = 48;
            ev.ecTmp1C     = 36;
            ev.ecTmp2C     = 33;
            break;
        case kLGFanPerfPerformance:
            ev.cpuPkgTempC = 66;
            ev.ecTmp1C     = 42;
            ev.ecTmp2C     = 38;
            break;
        default:
            break;
    }
    return ev;
}

// ============================================================================
// CLI Argument Parser (v0.3.0)
// ============================================================================

enum LGFanCliAction : uint32_t {
    kCliActionStatus    = 0,
    kCliActionCoolSet   = 1,
    kCliActionCoolCycle = 2,
    kCliActionPerfSet   = 3,
    kCliActionPerfCycle = 4,
    kCliActionWatch     = 5,
    kCliActionOsdTest   = 6,
    kCliActionDiag      = 7,
    kCliActionEcDump    = 8,
    kCliActionRpmSource = 9,
    kCliActionHotkeyF1  = 10,
    kCliActionHelp      = 11,
    kCliActionVersion   = 12
};

struct LGFanCliCommand {
    LGFanCliAction action   = kCliActionStatus;
    uint32_t targetMode     = kLGFanModeLow;        // Cooling mode for CoolSet / OsdTest(cool)
    uint32_t targetPerfMode = kLGFanPerfBalanced;   // Perf mode for PerfSet / OsdTest(perf)
    uint32_t osdChangeKind  = kLGFanChangeCooling;  // Cooling or Performance for osd-test
    bool hasExplicitMode    = false;
    bool hasForPerfMode     = false;
    uint32_t forPerfMode    = kLGFanPerfBalanced;   // `--for <perf>` target on `cool`
    bool jsonOutput         = false;
    bool noHud              = false;
    bool ecDumpExt          = false;
    double watchInterval    = 1.0;
    uint32_t osdTrigger     = kLGFanTriggerCli;
    bool hasExplicitTrigger = false;
    uint32_t rpmSource      = kLGFanRpmSourceAuto;
    uint32_t rpmOffset      = 0u;
    bool hotkeyF1Write      = false;
    uint32_t hotkeyF1Mode   = kLGFanF1ModeAuto;
};

static inline bool lgFanParseDoubleStrict(const char *s, double &outVal) {
    if (!s || s[0] == '\0') {
        return false;
    }
    char *end = nullptr;
    double v = std::strtod(s, &end);
    if (end == s || !end || *end != '\0' || !std::isfinite(v)) {
        return false;
    }
    outVal = v;
    return true;
}

static inline bool lgFanIsModeMutatingAction(LGFanCliAction action) {
    return action == kCliActionCoolSet ||
           action == kCliActionCoolCycle ||
           action == kCliActionPerfSet ||
           action == kCliActionPerfCycle;
}

static inline bool lgFanParseCliArgs(int argc, const char *const *argv,
                                     LGFanCliCommand &cmd, std::string &errOut) {
    cmd = LGFanCliCommand{};
    errOut.clear();

    if (argc <= 1) {
        cmd.action = kCliActionStatus;
        return true;
    }

    int idx = 1;
    // Allow leading --json / --no-hud / -h / --help / --version
    while (idx < argc && argv[idx] && argv[idx][0] == '-') {
        std::string flag = argv[idx];
        if (flag == "-h" || flag == "--help") {
            cmd.action = kCliActionHelp;
            return true;
        }
        if (flag == "-V" || flag == "--version") {
            cmd.action = kCliActionVersion;
            return true;
        }
        if (flag == "--json") {
            cmd.jsonOutput = true;
            ++idx;
            continue;
        }
        if (flag == "--no-hud") {
            cmd.noHud = true;
            ++idx;
            continue;
        }
        errOut = "未知选项 (Unknown option): " + flag;
        return false;
    }

    if (idx >= argc) {
        cmd.action = kCliActionStatus;
        return true;
    }

    std::string sub = lgFanLowerAscii(argv[idx++]);
    uint32_t directCoolMode = kLGFanModeUnknown;

    if (sub == "help") {
        cmd.action = kCliActionHelp;
        return true;
    }
    if (sub == "version") {
        cmd.action = kCliActionVersion;
        return true;
    }
    if (sub == "status" || sub == "stat" || sub == "info") {
        cmd.action = kCliActionStatus;
    } else if (sub == "perf" || sub == "performance") {
        if (idx >= argc || !argv[idx] || argv[idx][0] == '-') {
            errOut = "缺少性能模式参数 (Missing argument for 'perf'): 请指定 eco|balanced|performance|cycle";
            return false;
        }
        std::string pArg = lgFanLowerAscii(argv[idx++]);
        if (pArg == "cycle" || pArg == "next") {
            cmd.action = kCliActionPerfCycle;
        } else if (lgFanParsePerfMode(pArg.c_str(), cmd.targetPerfMode)) {
            cmd.action = kCliActionPerfSet;
            cmd.hasExplicitMode = true;
        } else {
            errOut = "无效性能模式 (Invalid performance mode, expected eco|balanced|performance|cycle): " + pArg;
            return false;
        }
    } else if (sub == "cool" || sub == "cooling") {
        if (idx >= argc || !argv[idx] || argv[idx][0] == '-') {
            errOut = "缺少冷却模式参数 (Missing argument for 'cool'): 请指定 low|silent|normal|high|cycle";
            return false;
        }
        std::string cArg = lgFanLowerAscii(argv[idx++]);
        if (cArg == "cycle" || cArg == "next") {
            cmd.action = kCliActionCoolCycle;
        } else if (lgFanParseMode(cArg.c_str(), cmd.targetMode)) {
            cmd.action = kCliActionCoolSet;
            cmd.hasExplicitMode = true;
        } else {
            errOut = "无效冷却模式 (Invalid cooling mode, expected low|silent|normal|high|cycle): " + cArg;
            return false;
        }
    } else if (sub == "set") {
        cmd.action = kCliActionCoolSet;
        if (idx >= argc || !argv[idx] || argv[idx][0] == '-') {
            errOut = "缺少模式参数 (Missing mode for 'set'): 请指定 low|silent|normal|high (或 0|1|2|3)";
            return false;
        }
        if (!lgFanParseMode(argv[idx], cmd.targetMode)) {
            errOut = std::string("无效冷却模式 (Invalid mode): ") + argv[idx];
            return false;
        }
        cmd.hasExplicitMode = true;
        ++idx;
    } else if (lgFanParseMode(sub.c_str(), directCoolMode)) {
        // Backward-compatible shortcuts: lgfan low|silent|normal|high|0|1|2|3|quiet|opt
        cmd.action = kCliActionCoolSet;
        cmd.targetMode = directCoolMode;
        cmd.hasExplicitMode = true;
    } else if (sub == "cycle" || sub == "next") {
        cmd.action = kCliActionCoolCycle;
    } else if (sub == "watch") {
        cmd.action = kCliActionWatch;
        if (idx < argc && argv[idx] && argv[idx][0] != '-') {
            double sec = 0.0;
            if (!lgFanParseDoubleStrict(argv[idx], sec) || sec < 0.1 || sec > 3600.0) {
                errOut = std::string("无效刷新间隔 (Invalid watch interval, expected 0.1..3600): ") + argv[idx];
                return false;
            }
            cmd.watchInterval = sec;
            ++idx;
        }
    } else if (sub == "osd-test" || sub == "osd") {
        cmd.action = kCliActionOsdTest;
        cmd.osdChangeKind = kLGFanChangeCooling;
        if (idx < argc && argv[idx] && argv[idx][0] != '-') {
            std::string first = lgFanLowerAscii(argv[idx]);
            if (first == "perf" || first == "performance") {
                cmd.osdChangeKind = kLGFanChangePerformance;
                ++idx;
                if (idx < argc && argv[idx] && argv[idx][0] != '-') {
                    if (!lgFanParsePerfMode(argv[idx], cmd.targetPerfMode)) {
                        errOut = std::string("无效 OSD 性能测试模式 (Invalid osd-test perf mode): ") + argv[idx];
                        return false;
                    }
                    cmd.hasExplicitMode = true;
                    ++idx;
                }
            } else if (first == "cool" || first == "cooling") {
                cmd.osdChangeKind = kLGFanChangeCooling;
                ++idx;
                if (idx < argc && argv[idx] && argv[idx][0] != '-') {
                    if (!lgFanParseMode(argv[idx], cmd.targetMode)) {
                        errOut = std::string("无效 OSD 冷却测试模式 (Invalid osd-test cool mode): ") + argv[idx];
                        return false;
                    }
                    cmd.hasExplicitMode = true;
                    ++idx;
                }
            } else if (lgFanParseMode(first.c_str(), cmd.targetMode)) {
                // Backward-compatible `lgfan osd-test low|silent|normal|high`
                cmd.osdChangeKind = kLGFanChangeCooling;
                cmd.hasExplicitMode = true;
                ++idx;
            } else if (lgFanParsePerfMode(first.c_str(), cmd.targetPerfMode)) {
                // Convenience `lgfan osd-test eco`
                cmd.osdChangeKind = kLGFanChangePerformance;
                cmd.hasExplicitMode = true;
                ++idx;
            } else {
                errOut = std::string("无效 OSD 测试模式 (Invalid osd-test mode): ") + argv[idx];
                return false;
            }
        }
    } else if (sub == "diag" || sub == "diagnostics") {
        cmd.action = kCliActionDiag;
    } else if (sub == "ec-dump" || sub == "ecdump") {
        cmd.action = kCliActionEcDump;
    } else if (sub == "rpm-source" || sub == "rpmsource") {
        cmd.action = kCliActionRpmSource;
        if (idx >= argc || !argv[idx] || argv[idx][0] == '-') {
            errOut = "缺少 RPM 来源参数 (Missing spec for 'rpm-source'): 请指定 auto|fst|frpm|fspd|ec16le:<hex>|ec16be:<hex>|ec8x100:<hex>|ec8x50:<hex>|ec8x25:<hex>";
            return false;
        }
        if (!lgFanParseRpmSourceSpec(argv[idx], cmd.rpmSource, cmd.rpmOffset, errOut)) {
            return false;
        }
        ++idx;
    } else if (sub == "hotkey-f1" || sub == "f1") {
        cmd.action = kCliActionHotkeyF1;
        if (idx < argc && argv[idx] && argv[idx][0] != '-') {
            std::string modeArg = lgFanLowerAscii(argv[idx]);
            if (modeArg == "status" || modeArg == "show") {
                cmd.hotkeyF1Write = false;
            } else if (lgFanParseF1HotkeyMode(modeArg.c_str(), cmd.hotkeyF1Mode)) {
                cmd.hotkeyF1Write = true;
            } else {
                errOut = std::string("无效 hotkey-f1 参数 (Invalid hotkey-f1 mode, expected auto|on|off|status): ") + argv[idx];
                return false;
            }
            ++idx;
        } else {
            cmd.hotkeyF1Write = false;
        }
    } else {
        errOut = "未知命令 (Unknown command): " + sub;
        return false;
    }

    // Validate leading flags against resolved action
    if (cmd.noHud && !lgFanIsModeMutatingAction(cmd.action)) {
        errOut = "--no-hud 仅适用于 perf / cool / set / cycle 模式切换命令";
        return false;
    }
    if (cmd.jsonOutput && cmd.action == kCliActionWatch) {
        errOut = "'watch' 模式不支持 --json (watch does not support --json)";
        return false;
    }

    // Parse trailing flags
    while (idx < argc) {
        std::string arg = argv[idx++];
        if (arg == "-h" || arg == "--help") {
            cmd.action = kCliActionHelp;
            return true;
        }
        if (arg == "--json") {
            if (cmd.action == kCliActionWatch) {
                errOut = "'watch' 模式不支持 --json (watch does not support --json)";
                return false;
            }
            cmd.jsonOutput = true;
        } else if (arg == "--no-hud") {
            if (!lgFanIsModeMutatingAction(cmd.action)) {
                errOut = "--no-hud 仅适用于 perf / cool / set / cycle 模式切换命令";
                return false;
            }
            cmd.noHud = true;
        } else if (arg == "--for") {
            if (cmd.action != kCliActionCoolSet) {
                errOut = "--for 仅适用于 'lgfan cool <mode> --for <eco|balanced|performance>'";
                return false;
            }
            if (idx >= argc || !argv[idx] || argv[idx][0] == '-') {
                errOut = "--for 需要性能模式参数 (eco|balanced|performance)";
                return false;
            }
            if (!lgFanParsePerfMode(argv[idx], cmd.forPerfMode)) {
                errOut = std::string("无效 --for 性能模式 (Invalid --for perf mode): ") + argv[idx];
                return false;
            }
            cmd.hasForPerfMode = true;
            ++idx;
        } else if (arg == "--ext") {
            if (cmd.action != kCliActionEcDump) {
                errOut = "--ext 仅适用于 ec-dump 命令";
                return false;
            }
            cmd.ecDumpExt = true;
        } else if (arg == "--trigger" && cmd.action == kCliActionOsdTest) {
            if (idx >= argc) {
                errOut = "--trigger 需要参数 (fn_f1|fn_f9|mod_fn_f1|cli|auto)";
                return false;
            }
            if (!lgFanParseTrigger(argv[idx], cmd.osdTrigger)) {
                errOut = std::string("无效触发源 (Invalid trigger): ") + argv[idx];
                return false;
            }
            cmd.hasExplicitTrigger = true;
            ++idx;
        } else {
            errOut = "多余或未知参数 (Unexpected argument): " + arg;
            return false;
        }
    }

    return true;
}

#endif /* LG_GRAM_FAN_TOOLS_COMMON_HPP */
