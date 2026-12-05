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

static constexpr const char *kLGFanOsdKeyMode    = "mode";
static constexpr const char *kLGFanOsdKeyRpm     = "rpm";
static constexpr const char *kLGFanOsdKeyCpuTemp = "cpuTemp";
static constexpr const char *kLGFanOsdKeyEcTmp1  = "ecTmp1";
static constexpr const char *kLGFanOsdKeyEcTmp2  = "ecTmp2";
static constexpr const char *kLGFanOsdKeyDfan    = "dfan";
static constexpr const char *kLGFanOsdKeyTrigger = "trigger";
static constexpr const char *kLGFanOsdKeySeq     = "seq";

struct LGGramFanAsyncEvent {
    uint32_t mode;
    uint32_t fanRpm;
    uint32_t dfanRaw;
    int16_t  cpuPkgTempC;
    int16_t  ecTmp1C;
    int16_t  ecTmp2C;
    uint32_t triggerSource;
    uint32_t changeSeq;
};

static inline uint64_t lgFanPackTempsArg(int32_t cpuPkgTempC, int32_t ecTmp1C, int32_t ecTmp2C) {
    uint64_t c  = static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(cpuPkgTempC)));
    uint64_t t1 = static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(ecTmp1C)));
    uint64_t t2 = static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(ecTmp2C)));
    return c | (t1 << 16) | (t2 << 32);
}

static inline void lgFanPackAsyncArgs(const LGGramFanAsyncEvent &ev, uint64_t outArgs[kLGFanAsyncArgCount]) {
    outArgs[kLGFanAsyncArgMode]    = static_cast<uint64_t>(ev.mode);
    outArgs[kLGFanAsyncArgRpmDfan] = static_cast<uint64_t>(ev.fanRpm)
                                   | (static_cast<uint64_t>(ev.dfanRaw & 0xFFu) << 32);
    outArgs[kLGFanAsyncArgTemps]   = lgFanPackTempsArg(ev.cpuPkgTempC, ev.ecTmp1C, ev.ecTmp2C);
    outArgs[kLGFanAsyncArgMeta]    = static_cast<uint64_t>(ev.triggerSource & 0xFFu)
                                   | (static_cast<uint64_t>(ev.changeSeq) << 8);
}

static inline LGGramFanAsyncEvent lgFanUnpackAsyncArgs(const uint64_t *args, uint32_t numArgs) {
    LGGramFanAsyncEvent ev{};
    ev.mode          = kLGFanModeUnknown;
    ev.fanRpm        = 0u;
    ev.dfanRaw       = 0xFFu;
    ev.cpuPkgTempC   = -1;
    ev.ecTmp1C       = -1;
    ev.ecTmp2C       = -1;
    ev.triggerSource = kLGFanTriggerOther;
    ev.changeSeq     = 0u;

    if (!args) {
        return ev;
    }

    if (numArgs > kLGFanAsyncArgMode) {
        ev.mode = static_cast<uint32_t>(args[kLGFanAsyncArgMode] & 0xFFFFFFFFu);
    }
    if (numArgs > kLGFanAsyncArgRpmDfan) {
        uint64_t rd = args[kLGFanAsyncArgRpmDfan];
        ev.fanRpm  = static_cast<uint32_t>(rd & 0xFFFFFFFFu);
        ev.dfanRaw = static_cast<uint32_t>((rd >> 32) & 0xFFu);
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

static inline bool lgFanIsValidMode(uint32_t mode) {
    return mode <= kLGFanModeLow;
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
    if (s == "fn+q" || s == "fnq" || s == "fn_q" || s == "3") {
        outTrigger = kLGFanTriggerHotkeyFnQ;
        return true;
    }
    if (s == "cli" || s == "4") {
        outTrigger = kLGFanTriggerCli;
        return true;
    }
    if (s == "auto" || s == "other" || s == "5") {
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

static inline const char *lgFanModeKey(uint32_t mode) {
    switch (mode) {
        case kLGFanModeLow:    return "low";
        case kLGFanModeSilent: return "silent";
        case kLGFanModeNormal: return "normal";
        case kLGFanModeHigh:   return "high";
        default:               return "unknown";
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
        case kLGFanModeLow:    return "极静模式";
        case kLGFanModeSilent: return "安静模式";
        case kLGFanModeNormal: return "标准模式";
        case kLGFanModeHigh:   return "高性能模式";
        default:               return "未知模式";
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

static inline const char *lgFanTriggerKey(uint32_t trigger) {
    switch (trigger) {
        case kLGFanTriggerBoot:       return "boot";
        case kLGFanTriggerWake:       return "wake";
        case kLGFanTriggerHotkeyFnF1: return "fn_f1";
        case kLGFanTriggerHotkeyFnQ:  return "fn_q";
        case kLGFanTriggerCli:        return "cli";
        default:                      return "other";
    }
}

static inline const char *lgFanTriggerDisplayZhEn(uint32_t trigger) {
    switch (trigger) {
        case kLGFanTriggerBoot:       return "开机默认 (Boot)";
        case kLGFanTriggerWake:       return "唤醒恢复 (Wake)";
        case kLGFanTriggerHotkeyFnF1: return "快捷键 (Fn+F1)";
        case kLGFanTriggerHotkeyFnQ:  return "快捷键 (Fn+Q)";
        case kLGFanTriggerCli:        return "命令行 (CLI)";
        default:                      return "自动/其他 (AUTO)";
    }
}

static inline const char *lgFanTriggerHudTag(uint32_t trigger) {
    switch (trigger) {
        case kLGFanTriggerHotkeyFnF1: return "Fn+F1";
        case kLGFanTriggerHotkeyFnQ:  return "Fn+Q";
        case kLGFanTriggerCli:        return "CLI";
        case kLGFanTriggerBoot:
        case kLGFanTriggerWake:
        default:                      return "AUTO";
    }
}

// Formats the fan telemetry segment for HUD/CLI:
// - fanRpm > 0: displays live tachometer RPM ("风扇 <N> RPM")
// - fanRpm == 0: displays "EC 温控" so models without an EC tachometer (e.g. 16Z90RS)
//   do not show a misleading "0 RPM" while the fan is spinning under EC thermal control.
static inline std::string lgFanFormatHudFanSegment(uint32_t fanRpm) {
    if (fanRpm > 0u) {
        return "风扇 " + std::to_string(fanRpm) + " RPM";
    }
    return "EC 温控";
}

// Sample telemetry used only for `lgfan osd-test` when kext is not loaded
static inline LGGramFanAsyncEvent lgFanSampleEventForMode(uint32_t mode, uint32_t trigger) {
    LGGramFanAsyncEvent ev{};
    ev.mode = lgFanIsValidMode(mode) ? mode : kLGFanModeLow;
    ev.dfanRaw = lgGramFanModeToDfanByte(ev.mode);
    ev.triggerSource = trigger;
    ev.changeSeq = 1u;
    switch (ev.mode) {
        case kLGFanModeLow:
            ev.fanRpm      = 0u;
            ev.cpuPkgTempC = 39;
            ev.ecTmp1C     = 32;
            ev.ecTmp2C     = 30;
            break;
        case kLGFanModeSilent:
            ev.fanRpm      = 1850u;
            ev.cpuPkgTempC = 45;
            ev.ecTmp1C     = 35;
            ev.ecTmp2C     = 32;
            break;
        case kLGFanModeNormal:
            ev.fanRpm      = 2700u;
            ev.cpuPkgTempC = 54;
            ev.ecTmp1C     = 39;
            ev.ecTmp2C     = 35;
            break;
        case kLGFanModeHigh:
            ev.fanRpm      = 4200u;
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

enum LGFanCliAction : uint32_t {
    kCliActionStatus    = 0,
    kCliActionSet       = 1,
    kCliActionCycle     = 2,
    kCliActionWatch     = 3,
    kCliActionOsdTest   = 4,
    kCliActionDiag      = 5,
    kCliActionEcDump    = 6,
    kCliActionRpmSource = 7,
    kCliActionHotkeyF1  = 8,
    kCliActionHelp      = 9,
    kCliActionVersion   = 10
};

struct LGFanCliCommand {
    LGFanCliAction action = kCliActionStatus;
    uint32_t targetMode   = kLGFanModeLow;
    bool hasExplicitMode  = false;
    bool jsonOutput       = false;
    bool noHud            = false;
    bool ecDumpExt        = false;
    double watchInterval  = 1.0;
    uint32_t osdTrigger   = kLGFanTriggerCli;
    uint32_t rpmSource    = kLGFanRpmSourceAuto;
    uint32_t rpmOffset    = 0u;
    bool hotkeyF1Write    = false;
    uint32_t hotkeyF1Mode = kLGFanF1ModeAuto;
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
    uint32_t directMode = kLGFanModeUnknown;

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
    } else if (sub == "set") {
        cmd.action = kCliActionSet;
        if (idx >= argc) {
            errOut = "缺少模式参数 (Missing mode for 'set'): 请指定 low|silent|normal|high (或 0|1|2|3)";
            return false;
        }
        if (!lgFanParseMode(argv[idx], cmd.targetMode)) {
            errOut = std::string("无效冷却模式 (Invalid mode): ") + argv[idx];
            return false;
        }
        cmd.hasExplicitMode = true;
        ++idx;
    } else if (lgFanParseMode(sub.c_str(), directMode)) {
        cmd.action = kCliActionSet;
        cmd.targetMode = directMode;
        cmd.hasExplicitMode = true;
    } else if (sub == "cycle" || sub == "next") {
        cmd.action = kCliActionCycle;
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
        if (idx < argc && argv[idx] && argv[idx][0] != '-') {
            if (!lgFanParseMode(argv[idx], cmd.targetMode)) {
                errOut = std::string("无效 OSD 测试模式 (Invalid osd-test mode): ") + argv[idx];
                return false;
            }
            cmd.hasExplicitMode = true;
            ++idx;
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
            // Default bare `lgfan hotkey-f1` to status read
            cmd.hotkeyF1Write = false;
        }
    } else {
        errOut = "未知命令 (Unknown command): " + sub;
        return false;
    }

    // Validate leading flags against resolved action
    if (cmd.noHud && cmd.action != kCliActionSet && cmd.action != kCliActionCycle) {
        errOut = "--no-hud 仅适用于 set / cycle / 模式切换命令";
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
            if (cmd.action != kCliActionSet && cmd.action != kCliActionCycle) {
                errOut = "--no-hud 仅适用于 set / cycle / 模式切换命令";
                return false;
            }
            cmd.noHud = true;
        } else if (arg == "--ext") {
            if (cmd.action != kCliActionEcDump) {
                errOut = "--ext 仅适用于 ec-dump 命令";
                return false;
            }
            cmd.ecDumpExt = true;
        } else if (arg == "--trigger" && cmd.action == kCliActionOsdTest) {
            if (idx >= argc) {
                errOut = "--trigger 需要参数 (fn_f1|fn_q|cli|auto)";
                return false;
            }
            if (!lgFanParseTrigger(argv[idx], cmd.osdTrigger)) {
                errOut = std::string("无效触发源 (Invalid trigger): ") + argv[idx];
                return false;
            }
            ++idx;
        } else {
            errOut = "多余或未知参数 (Unexpected argument): " + arg;
            return false;
        }
    }

    return true;
}

#endif /* LG_GRAM_FAN_TOOLS_COMMON_HPP */
