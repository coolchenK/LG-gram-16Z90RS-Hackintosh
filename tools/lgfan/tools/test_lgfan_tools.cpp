#include "LGGramFanShared.hpp"
#include "lgfan_common.hpp"

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int gTestsRun = 0;

#define CHECK(cond)                                                             \
    do {                                                                        \
        ++gTestsRun;                                                            \
        if (!(cond)) {                                                          \
            std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                           \
        }                                                                       \
    } while (0)

static int testSharedContractV3() {
    CHECK(std::strcmp(LGGRAM_FAN_VERSION_STR, "0.3.3") == 0);
    CHECK(LGGRAM_FAN_API_VERSION == 3u);
    CHECK(sizeof(LGGramFanStatus) == 80);
    CHECK(sizeof(LGGramFanDiag) == 96);
    CHECK(kLGFanAsyncArgCount == 4);
    CHECK(kLGFanCmdCount == 11);
    CHECK(kLGFanPerfCount == 3);
    CHECK(kLGFanRpmSourceCount == 7);

    // Verify LGGramFanStatus v3 layout (64B v2 + 16B v3 = 80B)
    CHECK(offsetof(LGGramFanStatus, version) == 0);
    CHECK(offsetof(LGGramFanStatus, triggerSource) == 60);
    CHECK(offsetof(LGGramFanStatus, perfMode) == 64);
    CHECK(offsetof(LGGramFanStatus, lastChangeKind) == 68);
    CHECK(offsetof(LGGramFanStatus, pl1Milliwatts) == 72);
    CHECK(offsetof(LGGramFanStatus, coolingMapPacked) == 76);

    // Verify LGGramFanDiag v3 layout (40B scalars + 12B EC + 12B RAPL meta + 32B RAPL regs = 96B)
    CHECK(offsetof(LGGramFanDiag, version) == 0);
    CHECK(offsetof(LGGramFanDiag, fstKr) == 4);
    CHECK(offsetof(LGGramFanDiag, ec73Fnlk) == 40);
    CHECK(offsetof(LGGramFanDiag, ecE7Fnst) == 51);
    CHECK(offsetof(LGGramFanDiag, raplPowerUnitShift) == 52);
    CHECK(offsetof(LGGramFanDiag, raplFlags) == 56);
    CHECK(offsetof(LGGramFanDiag, mchbarPhysLo) == 60);
    CHECK(offsetof(LGGramFanDiag, msr610Boot) == 64);
    CHECK(offsetof(LGGramFanDiag, msr610Current) == 72);
    CHECK(offsetof(LGGramFanDiag, mmio59A0Boot) == 80);
    CHECK(offsetof(LGGramFanDiag, mmio59A0Current) == 88);

    // True 16Z90RS BIOS hardware cooling cycle order (v0.3.3, SSDT-5 TFN2._FSL MODE 1..4):
    //   Silent (3, 0x33, Fan Off) -> Low (1, 0x11, 400MHz) -> Normal (0, 0x00) -> High (2, 0x22) -> Silent (3)
    CHECK(lgGramFanNextMode(kLGFanModeSilent) == kLGFanModeLow);
    CHECK(lgGramFanNextMode(kLGFanModeLow) == kLGFanModeNormal);
    CHECK(lgGramFanNextMode(kLGFanModeNormal) == kLGFanModeHigh);
    CHECK(lgGramFanNextMode(kLGFanModeHigh) == kLGFanModeSilent);
    CHECK(lgGramFanNextMode(kLGFanModeUnknown) == kLGFanModeNormal);

    // Performance cycle order: Eco (0) -> Balanced (1) -> Performance (2) -> Eco (0)
    CHECK(lgGramPerfNextMode(kLGFanPerfEco) == kLGFanPerfBalanced);
    CHECK(lgGramPerfNextMode(kLGFanPerfBalanced) == kLGFanPerfPerformance);
    CHECK(lgGramPerfNextMode(kLGFanPerfPerformance) == kLGFanPerfEco);
    CHECK(lgGramPerfNextMode(kLGFanPerfUnknown) == kLGFanPerfBalanced);

    // Default cooling per perf mode (v0.3.3: Eco -> Silent 0x33, Balanced -> Normal 0x00, Perf -> High 0x22)
    CHECK(lgGramDefaultCoolingForPerf(kLGFanPerfEco) == kLGFanModeSilent);
    CHECK(lgGramDefaultCoolingForPerf(kLGFanPerfBalanced) == kLGFanModeNormal);
    CHECK(lgGramDefaultCoolingForPerf(kLGFanPerfPerformance) == kLGFanModeHigh);

    // Cooling map + PL2 packing/unpacking
    uint32_t packed = lgGramPackCoolingMap(kLGFanModeSilent, kLGFanModeLow, kLGFanModeHigh, 45u);
    CHECK(lgGramUnpackCoolingForPerf(packed, kLGFanPerfEco) == kLGFanModeSilent);
    CHECK(lgGramUnpackCoolingForPerf(packed, kLGFanPerfBalanced) == kLGFanModeLow);
    CHECK(lgGramUnpackCoolingForPerf(packed, kLGFanPerfPerformance) == kLGFanModeHigh);
    CHECK(lgGramUnpackPl2Watts(packed) == 45u);

    // DFAN nibble decoding (0=Normal, 1=Low/400MHz, 2=High, 3=Silent/Fan Off)
    CHECK(lgGramFanDfanToMode(0x33u, true) == kLGFanModeSilent);
    CHECK(lgGramFanDfanToMode(0x11u, true) == kLGFanModeLow);
    CHECK(lgGramFanDfanToMode(0x00u, true) == kLGFanModeNormal);
    CHECK(lgGramFanDfanToMode(0x22u, false) == kLGFanModeHigh);
    CHECK(lgGramFanDfanToMode(0x31u, true) == kLGFanModeSilent);
    CHECK(lgGramFanDfanToMode(0x31u, false) == kLGFanModeLow);
    CHECK(lgFanIsValidMode(kLGFanModeNormal));
    CHECK(lgFanIsValidMode(kLGFanModeLow));
    CHECK(lgFanIsValidMode(kLGFanModeHigh));
    CHECK(lgFanIsValidMode(kLGFanModeSilent));
    CHECK(!lgFanIsValidMode(4u));
    return 0;
}

static int testAsyncPackUnpackV3() {
    // 1. Performance change event (Fn+F1)
    {
        uint32_t map24 = lgGramPackCoolingMap(kLGFanModeLow, kLGFanModeSilent, kLGFanModeHigh, 0u) & 0xFFFFFFu;
        LGGramFanAsyncEvent in{};
        in.coolingMode      = kLGFanModeHigh;
        in.perfMode         = kLGFanPerfPerformance;
        in.changeKind       = kLGFanChangePerformance;
        in.pl1Watts         = 38u;
        in.pl2Watts         = 56u;
        in.fanRpm           = 0u;
        in.dfanRaw          = 0x22u;
        in.coolingMapPacked = map24;
        in.cpuPkgTempC      = 72;
        in.ecTmp1C          = 44;
        in.ecTmp2C          = 39;
        in.triggerSource    = kLGFanTriggerHotkeyFnF1;
        in.changeSeq        = 42u;

        uint64_t raw[kLGFanAsyncArgCount] = {};
        lgFanPackAsyncArgs(in, raw);

        // Verify exact v3 bit layout per LGGramFanShared.hpp
        CHECK((raw[0] & 0xFFu) == kLGFanModeHigh);
        CHECK(((raw[0] >> 8) & 0xFFu) == kLGFanPerfPerformance);
        CHECK(((raw[0] >> 16) & 0xFFu) == kLGFanChangePerformance);
        CHECK(((raw[0] >> 24) & 0xFFFFu) == 38u);
        CHECK(((raw[0] >> 40) & 0xFFFFu) == 56u);
        CHECK((raw[1] & 0xFFFFFFFFu) == 0u);
        CHECK(((raw[1] >> 32) & 0xFFu) == 0x22u);
        CHECK(((raw[1] >> 40) & 0xFFFFFFu) == map24);
        CHECK(static_cast<int16_t>(raw[2] & 0xFFFFu) == 72);
        CHECK(static_cast<int16_t>((raw[2] >> 16) & 0xFFFFu) == 44);
        CHECK(static_cast<int16_t>((raw[2] >> 32) & 0xFFFFu) == 39);
        CHECK((raw[3] & 0xFFu) == kLGFanTriggerHotkeyFnF1);
        CHECK(((raw[3] >> 8) & 0xFFFFFFFFu) == 42u);

        // Roundtrip through void* (mirrors IOAsyncCallback on 64-bit macOS)
        void *ptrArgs[kLGFanAsyncArgCount] = {};
        uint64_t backArgs[kLGFanAsyncArgCount] = {};
        for (uint32_t i = 0; i < kLGFanAsyncArgCount; ++i) {
            ptrArgs[i] = reinterpret_cast<void *>(static_cast<uintptr_t>(raw[i]));
            backArgs[i] = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(ptrArgs[i]));
        }

        LGGramFanAsyncEvent out = lgFanUnpackAsyncArgs(backArgs, kLGFanAsyncArgCount);
        CHECK(out.coolingMode == in.coolingMode);
        CHECK(out.perfMode == in.perfMode);
        CHECK(out.changeKind == kLGFanChangePerformance);
        CHECK(out.pl1Watts == 38u);
        CHECK(out.pl2Watts == 56u);
        CHECK(out.fanRpm == 0u);
        CHECK(out.dfanRaw == 0x22u);
        CHECK(out.coolingMapPacked == map24);
        CHECK(lgGramUnpackCoolingForPerf(out.coolingMapPacked, kLGFanPerfBalanced) == kLGFanModeSilent);
        CHECK(out.cpuPkgTempC == 72);
        CHECK(out.ecTmp1C == 44);
        CHECK(out.ecTmp2C == 39);
        CHECK(out.triggerSource == kLGFanTriggerHotkeyFnF1);
        CHECK(out.changeSeq == 42u);
    }

    // 2. Cooling change event (Fn+Shift+F1) + negative (-1) temp sentinels
    {
        LGGramFanAsyncEvent in{};
        in.coolingMode      = kLGFanModeSilent;
        in.perfMode         = kLGFanPerfBalanced;
        in.changeKind       = kLGFanChangeCooling;
        in.pl1Watts         = 28u;
        in.pl2Watts         = 45u;
        in.fanRpm           = 1850u;
        in.dfanRaw          = 0x11u;
        in.coolingMapPacked = lgGramPackCoolingMap(kLGFanModeLow, kLGFanModeSilent, kLGFanModeHigh, 0u) & 0xFFFFFFu;
        in.cpuPkgTempC      = -1;
        in.ecTmp1C          = 35;
        in.ecTmp2C          = -1;
        in.triggerSource    = kLGFanTriggerHotkeyModFnF1;
        in.changeSeq        = 99u;

        uint64_t raw[kLGFanAsyncArgCount] = {};
        lgFanPackAsyncArgs(in, raw);
        LGGramFanAsyncEvent out = lgFanUnpackAsyncArgs(raw, kLGFanAsyncArgCount);
        CHECK(out.coolingMode == kLGFanModeSilent);
        CHECK(out.perfMode == kLGFanPerfBalanced);
        CHECK(out.changeKind == kLGFanChangeCooling);
        CHECK(out.pl1Watts == 28u);
        CHECK(out.pl2Watts == 45u);
        CHECK(out.fanRpm == 1850u);
        CHECK(out.dfanRaw == 0x11u);
        CHECK(out.cpuPkgTempC == -1);
        CHECK(out.ecTmp1C == 35);
        CHECK(out.ecTmp2C == -1);
        CHECK(out.triggerSource == kLGFanTriggerHotkeyModFnF1);
        CHECK(out.changeSeq == 99u);
    }

    // 3. Raw Fn+F1 notification (kLGFanChangeRawFnF1)
    {
        LGGramFanAsyncEvent in{};
        in.coolingMode      = kLGFanModeLow;
        in.perfMode         = kLGFanPerfBalanced;
        in.changeKind       = kLGFanChangeRawFnF1;
        in.triggerSource    = kLGFanTriggerHotkeyFnF1;
        in.changeSeq        = 7u;

        uint64_t raw[kLGFanAsyncArgCount] = {};
        lgFanPackAsyncArgs(in, raw);
        LGGramFanAsyncEvent out = lgFanUnpackAsyncArgs(raw, kLGFanAsyncArgCount);
        CHECK(out.changeKind == kLGFanChangeRawFnF1);
        CHECK(out.perfMode == kLGFanPerfBalanced);
        CHECK(out.coolingMode == kLGFanModeLow);
        CHECK(out.triggerSource == kLGFanTriggerHotkeyFnF1);
        CHECK(out.changeSeq == 7u);
    }

    // 4. Partial / null args degrade safely without UB or OOB reads
    {
        LGGramFanAsyncEvent nul = lgFanUnpackAsyncArgs(nullptr, 4);
        CHECK(nul.coolingMode == kLGFanModeUnknown);
        CHECK(nul.cpuPkgTempC == -1);
        CHECK(nul.ecTmp1C == -1);

        uint64_t oneArg[1] = {
            static_cast<uint64_t>(kLGFanModeSilent) |
            (static_cast<uint64_t>(kLGFanPerfEco) << 8) |
            (static_cast<uint64_t>(kLGFanChangePerformance) << 16)
        };
        LGGramFanAsyncEvent partial = lgFanUnpackAsyncArgs(oneArg, 1);
        CHECK(partial.coolingMode == kLGFanModeSilent);
        CHECK(partial.perfMode == kLGFanPerfEco);
        CHECK(partial.changeKind == kLGFanChangePerformance);
        CHECK(partial.fanRpm == 0u);
        CHECK(partial.cpuPkgTempC == -1);
        CHECK(partial.triggerSource == kLGFanTriggerOther);
    }

    return 0;
}

static int testModifiersAndRaplDecode() {
    // Modifier classification (v0.3.1): ONLY Shift (0x20000) requests cooling cycle;
    // Control (0x40000) and Option (0x80000) do NOT trigger cooling cycle.
    CHECK(!lgFanModifiersRequestCooling(0x000000ULL));
    CHECK(!lgFanModifiersRequestCooling(0x010000ULL)); // CapsLock
    CHECK(!lgFanModifiersRequestCooling(0x040000ULL)); // Control (rejected in v0.3.1)
    CHECK(!lgFanModifiersRequestCooling(0x080000ULL)); // Option (rejected in v0.3.1)
    CHECK(!lgFanModifiersRequestCooling(0x100000ULL)); // Command
    CHECK(!lgFanModifiersRequestCooling(0x800000ULL)); // SecondaryFn (bare Fn+F1)
    CHECK(!lgFanModifiersRequestCooling(0x840000ULL)); // Fn + Control (rejected)
    CHECK(!lgFanModifiersRequestCooling(0x880000ULL)); // Fn + Option (rejected)
    CHECK(!lgFanModifiersRequestCooling(0x910000ULL)); // Fn + Cmd + CapsLock

    CHECK(lgFanModifiersRequestCooling(0x020000ULL));  // Shift
    CHECK(lgFanModifiersRequestCooling(0x820000ULL));  // Fn + Shift
    CHECK(lgFanModifiersRequestCooling(0x0E0000ULL));  // Shift + Control + Option (Shift bit set)

    // Intel RAPL register decoding (powerUnitShift = 3 -> 1/8 W)
    // PL1 = 28W (224 = 0xE0, EN=1, CLMP=1), PL2 = 45W (360 = 0x168, EN=1, CLMP=0), LOCK=1
    uint64_t reg = (224ULL) | (1ULL << 15) | (1ULL << 16)
                 | (360ULL << 32) | (1ULL << 47)
                 | (1ULL << 63);
    LGGramRaplDecoded dec = lgFanDecodeRaplReg(reg, 3u);
    CHECK(std::fabs(dec.pl1Watts - 28.0) < 1e-6);
    CHECK(std::fabs(dec.pl2Watts - 45.0) < 1e-6);
    CHECK(dec.pl1Enabled && dec.pl1Clamped);
    CHECK(dec.pl2Enabled && !dec.pl2Clamped);
    CHECK(dec.locked);

    // Out-of-range shift clamped safely (no UB shift)
    LGGramRaplDecoded decSafe = lgFanDecodeRaplReg(reg, 99u);
    CHECK(std::fabs(decSafe.pl1Watts - 28.0) < 1e-6);
    CHECK(std::fabs(decSafe.pl2Watts - 45.0) < 1e-6);

    // Pref keys per performance mode
    CHECK(std::strcmp(lgFanPrefKeyForPerfMode(kLGFanPerfEco), "CoolingForEco") == 0);
    CHECK(std::strcmp(lgFanPrefKeyForPerfMode(kLGFanPerfBalanced), "CoolingForBalanced") == 0);
    CHECK(std::strcmp(lgFanPrefKeyForPerfMode(kLGFanPerfPerformance), "CoolingForPerformance") == 0);
    CHECK(lgFanPrefKeyForPerfMode(kLGFanPerfUnknown) == nullptr);
    return 0;
}

static int testFnlkAndEcDecoding() {
    CHECK(!lgFanDecodeFnlkBit(0x00));
    CHECK(!lgFanDecodeFnlkBit(0xFB));
    CHECK(lgFanDecodeFnlkBit(0x04));
    CHECK(lgFanDecodeFnlkBit(0xFF));

    CHECK(!lgFanDecodeDptfBit(0x00));
    CHECK(lgFanDecodeDptfBit(0x01));

    CHECK(lgFanDecodeU16Le(0x7C, 0x0A) == 2684u);
    CHECK(lgFanDecodeU16Be(0x7C, 0x0A) == 0x7C0Au);

    CHECK(lgFanShouldRegisterF1Hotkey(kLGFanF1ModeOn, false, false, 0x00));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeOff, true, true, 0x04));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, false, true, 0x04));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, true, false, 0x04));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, true, true, 0x00));
    CHECK(lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, true, true, 0x04));
    return 0;
}

static int testRpmSourceSpecParsing() {
    uint32_t src = 99u;
    uint32_t off = 99u;
    std::string err;

    CHECK(lgFanParseRpmSourceSpec("auto", src, off, err) && src == kLGFanRpmSourceAuto && off == 0u);
    CHECK(lgFanParseRpmSourceSpec("fst", src, off, err) && src == kLGFanRpmSourceFst && off == 0u);
    CHECK(lgFanParseRpmSourceSpec("frpm", src, off, err) && src == kLGFanRpmSourceEc8x100 && off == 0xCBu);
    CHECK(lgFanParseRpmSourceSpec("fspd", src, off, err) && src == kLGFanRpmSourceEc16Le && off == 0xB4u);
    CHECK(lgFanParseRpmSourceSpec("ec16le:0xB4", src, off, err) && src == kLGFanRpmSourceEc16Le && off == 0xB4u);
    CHECK(lgFanParseRpmSourceSpec("ec16be:0x1FE", src, off, err) && src == kLGFanRpmSourceEc16Be && off == 0x1FEu);
    CHECK(lgFanParseRpmSourceSpec("ec8x100:0xCB", src, off, err) && src == kLGFanRpmSourceEc8x100 && off == 0xCBu);
    CHECK(lgFanParseRpmSourceSpec("ec8x50:0x1FF", src, off, err) && src == kLGFanRpmSourceEc8x50 && off == 0x1FFu);
    CHECK(lgFanParseRpmSourceSpec("ec8x25:0x00", src, off, err) && src == kLGFanRpmSourceEc8x25 && off == 0x00u);

    CHECK(!lgFanParseRpmSourceSpec(nullptr, src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("ec16le:0x1FF", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("ec8x100:0x200", src, off, err));
    return 0;
}

static int testModeAndTriggerAliases() {
    uint32_t m = kLGFanModeUnknown;
    CHECK(lgFanParseMode("silent", m) && m == kLGFanModeSilent);
    CHECK(lgFanParseMode("nonoise", m) && m == kLGFanModeSilent);
    CHECK(lgFanParseMode("quiet", m) && m == kLGFanModeSilent);
    CHECK(lgFanParseMode("3", m) && m == kLGFanModeSilent);
    CHECK(lgFanParseMode("无声", m) && m == kLGFanModeSilent);
    CHECK(lgFanParseMode("极静", m) && m == kLGFanModeSilent);
    CHECK(lgFanParseMode("low", m) && m == kLGFanModeLow);
    CHECK(lgFanParseMode("1", m) && m == kLGFanModeLow);
    CHECK(lgFanParseMode("低噪", m) && m == kLGFanModeLow);
    CHECK(lgFanParseMode("安静", m) && m == kLGFanModeLow);
    CHECK(lgFanParseMode("normal", m) && m == kLGFanModeNormal);
    CHECK(lgFanParseMode("opt", m) && m == kLGFanModeNormal);
    CHECK(lgFanParseMode("high", m) && m == kLGFanModeHigh);
    CHECK(!lgFanParseMode("4", m));

    uint32_t p = kLGFanPerfUnknown;
    CHECK(lgFanParsePerfMode("eco", p) && p == kLGFanPerfEco);
    CHECK(lgFanParsePerfMode("save", p) && p == kLGFanPerfEco);
    CHECK(lgFanParsePerfMode("powersave", p) && p == kLGFanPerfEco);
    CHECK(lgFanParsePerfMode("0", p) && p == kLGFanPerfEco);
    CHECK(lgFanParsePerfMode("节能", p) && p == kLGFanPerfEco);

    CHECK(lgFanParsePerfMode("balanced", p) && p == kLGFanPerfBalanced);
    CHECK(lgFanParsePerfMode("normal", p) && p == kLGFanPerfBalanced);
    CHECK(lgFanParsePerfMode("std", p) && p == kLGFanPerfBalanced);
    CHECK(lgFanParsePerfMode("standard", p) && p == kLGFanPerfBalanced);
    CHECK(lgFanParsePerfMode("1", p) && p == kLGFanPerfBalanced);
    CHECK(lgFanParsePerfMode("标准", p) && p == kLGFanPerfBalanced);

    CHECK(lgFanParsePerfMode("performance", p) && p == kLGFanPerfPerformance);
    CHECK(lgFanParsePerfMode("perf", p) && p == kLGFanPerfPerformance);
    CHECK(lgFanParsePerfMode("high", p) && p == kLGFanPerfPerformance);
    CHECK(lgFanParsePerfMode("boost", p) && p == kLGFanPerfPerformance);
    CHECK(lgFanParsePerfMode("2", p) && p == kLGFanPerfPerformance);
    CHECK(lgFanParsePerfMode("高性能", p) && p == kLGFanPerfPerformance);
    CHECK(!lgFanParsePerfMode("turbo", p));

    // Trigger parsing (v0.3.1): ONLY Fn+F1 and Fn+Shift+F1 active; Fn+Q & Fn+F9 rejected
    uint32_t t = kLGFanTriggerOther;
    CHECK(lgFanParseTrigger("fn_f1", t) && t == kLGFanTriggerHotkeyFnF1);
    CHECK(lgFanParseTrigger("fn+f1", t) && t == kLGFanTriggerHotkeyFnF1);
    CHECK(lgFanParseTrigger("fn_shift_f1", t) && t == kLGFanTriggerHotkeyModFnF1);
    CHECK(lgFanParseTrigger("fn+shift+f1", t) && t == kLGFanTriggerHotkeyModFnF1);
    CHECK(lgFanParseTrigger("shift+fn+f1", t) && t == kLGFanTriggerHotkeyModFnF1);
    CHECK(lgFanParseTrigger("mod_fn_f1", t) && t == kLGFanTriggerHotkeyModFnF1);
    CHECK(lgFanParseTrigger("cli", t) && t == kLGFanTriggerCli);
    CHECK(!lgFanParseTrigger("fn_f9", t));
    CHECK(!lgFanParseTrigger("fn+f9", t));
    CHECK(!lgFanParseTrigger("fn_q", t));
    CHECK(!lgFanParseTrigger("fn+q", t));
    return 0;
}

static bool parseVec(const std::vector<const char *> &args, LGFanCliCommand &cmd, std::string &err) {
    return lgFanParseCliArgs(static_cast<int>(args.size()), args.data(), cmd, err);
}

static int testCliParsingV3() {
    LGFanCliCommand cmd;
    std::string err;

    // Default -> status
    CHECK(parseVec({"lgfan"}, cmd, err) && cmd.action == kCliActionStatus && !cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "status", "--json"}, cmd, err) && cmd.action == kCliActionStatus && cmd.jsonOutput);

    // v0.3.0: perf <eco|balanced|performance|cycle> [--no-hud] [--json]
    CHECK(parseVec({"lgfan", "perf", "eco"}, cmd, err));
    CHECK(cmd.action == kCliActionPerfSet && cmd.targetPerfMode == kLGFanPerfEco && !cmd.noHud);

    CHECK(parseVec({"lgfan", "perf", "balanced", "--no-hud", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionPerfSet && cmd.targetPerfMode == kLGFanPerfBalanced && cmd.noHud && cmd.jsonOutput);

    CHECK(parseVec({"lgfan", "perf", "performance"}, cmd, err));
    CHECK(cmd.action == kCliActionPerfSet && cmd.targetPerfMode == kLGFanPerfPerformance);

    CHECK(parseVec({"lgfan", "perf", "boost"}, cmd, err));
    CHECK(cmd.action == kCliActionPerfSet && cmd.targetPerfMode == kLGFanPerfPerformance);

    CHECK(parseVec({"lgfan", "perf", "cycle", "--no-hud"}, cmd, err));
    CHECK(cmd.action == kCliActionPerfCycle && cmd.noHud);

    CHECK(!parseVec({"lgfan", "perf"}, cmd, err));
    CHECK(!parseVec({"lgfan", "perf", "invalid"}, cmd, err));
    CHECK(!parseVec({"lgfan", "perf", "eco", "--for", "balanced"}, cmd, err));

    // v0.3.0: cool <low|silent|normal|high|cycle> [--for <perf>] [--no-hud] [--json]
    CHECK(parseVec({"lgfan", "cool", "silent"}, cmd, err));
    CHECK(cmd.action == kCliActionCoolSet && cmd.targetMode == kLGFanModeSilent && !cmd.hasForPerfMode);

    CHECK(parseVec({"lgfan", "cool", "silent", "--for", "balanced", "--no-hud", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionCoolSet && cmd.targetMode == kLGFanModeSilent &&
          cmd.hasForPerfMode && cmd.forPerfMode == kLGFanPerfBalanced && cmd.noHud && cmd.jsonOutput);

    CHECK(parseVec({"lgfan", "cool", "high", "--for", "performance"}, cmd, err));
    CHECK(cmd.action == kCliActionCoolSet && cmd.targetMode == kLGFanModeHigh &&
          cmd.hasForPerfMode && cmd.forPerfMode == kLGFanPerfPerformance);

    CHECK(parseVec({"lgfan", "cool", "cycle"}, cmd, err));
    CHECK(cmd.action == kCliActionCoolCycle && !cmd.noHud);

    CHECK(!parseVec({"lgfan", "cool"}, cmd, err));
    CHECK(!parseVec({"lgfan", "cool", "cycle", "--for", "eco"}, cmd, err));
    CHECK(!parseVec({"lgfan", "cool", "low", "--for"}, cmd, err));
    CHECK(!parseVec({"lgfan", "cool", "low", "--for", "badperf"}, cmd, err));

    // Backward-compatible shortcuts -> CoolSet / CoolCycle
    CHECK(parseVec({"lgfan", "low"}, cmd, err) && cmd.action == kCliActionCoolSet && cmd.targetMode == kLGFanModeLow);
    CHECK(parseVec({"lgfan", "quiet", "--no-hud"}, cmd, err) && cmd.action == kCliActionCoolSet && cmd.targetMode == kLGFanModeSilent && cmd.noHud);
    CHECK(parseVec({"lgfan", "opt"}, cmd, err) && cmd.action == kCliActionCoolSet && cmd.targetMode == kLGFanModeNormal);
    CHECK(parseVec({"lgfan", "high", "--json"}, cmd, err) && cmd.action == kCliActionCoolSet && cmd.targetMode == kLGFanModeHigh && cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "set", "high", "--no-hud"}, cmd, err) && cmd.action == kCliActionCoolSet && cmd.targetMode == kLGFanModeHigh && cmd.noHud);
    CHECK(parseVec({"lgfan", "cycle", "--no-hud"}, cmd, err) && cmd.action == kCliActionCoolCycle && cmd.noHud);

    // v0.3.1: osd-test [perf|cool] <mode> [--trigger fn_f1|fn_shift_f1|cli]
    CHECK(parseVec({"lgfan", "osd-test"}, cmd, err));
    CHECK(cmd.action == kCliActionOsdTest && cmd.osdChangeKind == kLGFanChangeCooling && !cmd.hasExplicitMode);

    CHECK(parseVec({"lgfan", "osd-test", "low"}, cmd, err));
    CHECK(cmd.action == kCliActionOsdTest && cmd.osdChangeKind == kLGFanChangeCooling &&
          cmd.hasExplicitMode && cmd.targetMode == kLGFanModeLow);

    CHECK(parseVec({"lgfan", "osd-test", "cool", "silent", "--trigger", "fn_shift_f1"}, cmd, err));
    CHECK(cmd.action == kCliActionOsdTest && cmd.osdChangeKind == kLGFanChangeCooling &&
          cmd.hasExplicitMode && cmd.targetMode == kLGFanModeSilent &&
          cmd.osdTrigger == kLGFanTriggerHotkeyModFnF1);

    CHECK(parseVec({"lgfan", "osd-test", "cool", "high", "--trigger", "mod_fn_f1"}, cmd, err));
    CHECK(cmd.action == kCliActionOsdTest && cmd.osdChangeKind == kLGFanChangeCooling &&
          cmd.targetMode == kLGFanModeHigh && cmd.osdTrigger == kLGFanTriggerHotkeyModFnF1);

    CHECK(parseVec({"lgfan", "osd-test", "perf", "balanced", "--trigger", "fn_f1"}, cmd, err));
    CHECK(cmd.action == kCliActionOsdTest && cmd.osdChangeKind == kLGFanChangePerformance &&
          cmd.hasExplicitMode && cmd.targetPerfMode == kLGFanPerfBalanced &&
          cmd.osdTrigger == kLGFanTriggerHotkeyFnF1);

    CHECK(parseVec({"lgfan", "osd-test", "perf", "eco"}, cmd, err));
    CHECK(cmd.action == kCliActionOsdTest && cmd.osdChangeKind == kLGFanChangePerformance &&
          cmd.targetPerfMode == kLGFanPerfEco);

    CHECK(!parseVec({"lgfan", "osd-test", "cool", "high", "--trigger", "fn_q"}, cmd, err));
    CHECK(!parseVec({"lgfan", "osd-test", "cool", "high", "--trigger", "fn_f9"}, cmd, err));
    CHECK(!parseVec({"lgfan", "osd-test", "badmode"}, cmd, err));

    // Existing v0.2.0 commands remain clean
    CHECK(parseVec({"lgfan", "diag", "--json"}, cmd, err) && cmd.action == kCliActionDiag && cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "ec-dump", "--ext", "--json"}, cmd, err) && cmd.action == kCliActionEcDump && cmd.ecDumpExt && cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "rpm-source", "fspd"}, cmd, err) && cmd.action == kCliActionRpmSource && cmd.rpmOffset == 0xB4u);
    CHECK(parseVec({"lgfan", "hotkey-f1", "status"}, cmd, err) && cmd.action == kCliActionHotkeyF1 && !cmd.hotkeyF1Write);
    CHECK(parseVec({"lgfan", "watch", "0.5"}, cmd, err) && cmd.action == kCliActionWatch && std::fabs(cmd.watchInterval - 0.5) < 1e-6);

    return 0;
}

static int testDisplayMetadataAndOptionA() {
    // Cooling badges (v0.3.3: true 16Z90RS BIOS order Silent[0x33] -> Low[0x11, 400MHz] -> Normal -> High)
    CHECK(std::strcmp(lgFanModeBadgeEn(kLGFanModeSilent), "SILENT · NO NOISE") == 0);
    CHECK(std::strcmp(lgFanModeBadgeEn(kLGFanModeLow), "LOW · 400MHz") == 0);
    CHECK(std::strcmp(lgFanModeBadgeEn(kLGFanModeNormal), "NORMAL") == 0);
    CHECK(std::strcmp(lgFanModeBadgeEn(kLGFanModeHigh), "HIGH") == 0);

    // Performance badges & bars
    CHECK(std::strcmp(lgFanPerfModeKey(kLGFanPerfEco), "eco") == 0);
    CHECK(std::strcmp(lgFanPerfModeKey(kLGFanPerfBalanced), "balanced") == 0);
    CHECK(std::strcmp(lgFanPerfModeKey(kLGFanPerfPerformance), "performance") == 0);
    CHECK(std::strcmp(lgFanPerfModeBadgeEn(kLGFanPerfEco), "ECO") == 0);
    CHECK(std::strcmp(lgFanPerfModeBadgeEn(kLGFanPerfBalanced), "BALANCED") == 0);
    CHECK(std::strcmp(lgFanPerfModeBadgeEn(kLGFanPerfPerformance), "PERFORMANCE") == 0);
    CHECK(lgFanPerfModeBarLevel(kLGFanPerfEco) == 1u);
    CHECK(lgFanPerfModeBarLevel(kLGFanPerfBalanced) == 2u);
    CHECK(lgFanPerfModeBarLevel(kLGFanPerfPerformance) == 3u);

    // Trigger HUD tags & keys (v0.3.1: ONLY Fn+F1 and Fn+Shift+F1)
    CHECK(std::strcmp(lgFanTriggerKey(kLGFanTriggerHotkeyFnF1), "fn_f1") == 0);
    CHECK(std::strcmp(lgFanTriggerKey(kLGFanTriggerHotkeyModFnF1), "fn_shift_f1") == 0);
    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerHotkeyFnF1), "Fn+F1") == 0);
    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerHotkeyModFnF1), "Fn+Shift+F1") == 0);
    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerCli), "CLI") == 0);
    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerBoot), "AUTO") == 0);
    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerWake), "AUTO") == 0);

    // Option A: fanRpm == 0 displays "EC 温控", > 0 displays "风扇 <N> RPM"
    CHECK(lgFanFormatHudFanSegment(0u) == "EC 温控");
    CHECK(lgFanFormatHudFanSegment(1850u) == "风扇 1850 RPM");
    CHECK(lgFanFormatHudFanSegment(4200u) == "风扇 4200 RPM");

    CHECK(lgFanModeBarLevel(kLGFanModeSilent) == 1u);
    CHECK(lgFanModeBarLevel(kLGFanModeLow) == 2u);
    CHECK(lgFanModeBarLevel(kLGFanModeNormal) == 3u);
    CHECK(lgFanModeBarLevel(kLGFanModeHigh) == 4u);
    return 0;
}

int main() {
    if (testSharedContractV3() != 0) return 1;
    if (testAsyncPackUnpackV3() != 0) return 1;
    if (testModifiersAndRaplDecode() != 0) return 1;
    if (testFnlkAndEcDecoding() != 0) return 1;
    if (testRpmSourceSpecParsing() != 0) return 1;
    if (testModeAndTriggerAliases() != 0) return 1;
    if (testCliParsingV3() != 0) return 1;
    if (testDisplayMetadataAndOptionA() != 0) return 1;

    std::printf("PASS: %d assertions passed in test_lgfan_tools (v0.3.3 ASan/UBSan)\n", gTestsRun);
    return 0;
}
