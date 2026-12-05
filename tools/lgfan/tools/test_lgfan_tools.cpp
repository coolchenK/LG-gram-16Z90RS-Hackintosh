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

static int testSharedContract() {
    CHECK(std::strcmp(LGGRAM_FAN_VERSION_STR, "0.2.0") == 0);
    CHECK(LGGRAM_FAN_API_VERSION == 2u);
    CHECK(sizeof(LGGramFanStatus) == 64);
    CHECK(sizeof(LGGramFanDiag) == 64);
    CHECK(kLGFanAsyncArgCount == 4);
    CHECK(kLGFanCmdCount == 8);
    CHECK(kLGFanRpmSourceCount == 7);

    // Verify LGGramFanDiag layout boundaries (40B scalars + 12B EC bytes + 12B reserved = 64B)
    CHECK(offsetof(LGGramFanDiag, version) == 0);
    CHECK(offsetof(LGGramFanDiag, fstKr) == 4);
    CHECK(offsetof(LGGramFanDiag, ec73Fnlk) == 40);
    CHECK(offsetof(LGGramFanDiag, ecE7Fnst) == 51);
    CHECK(offsetof(LGGramFanDiag, reserved) == 52);

    // Cycle order: Low (3) -> Silent (1) -> Normal (0) -> High (2) -> Low (3)
    CHECK(lgGramFanNextMode(kLGFanModeLow) == kLGFanModeSilent);
    CHECK(lgGramFanNextMode(kLGFanModeSilent) == kLGFanModeNormal);
    CHECK(lgGramFanNextMode(kLGFanModeNormal) == kLGFanModeHigh);
    CHECK(lgGramFanNextMode(kLGFanModeHigh) == kLGFanModeLow);
    CHECK(lgGramFanNextMode(kLGFanModeUnknown) == kLGFanModeLow);

    // DFAN nibble decoding
    CHECK(lgGramFanDfanToMode(0x33u, true) == kLGFanModeLow);
    CHECK(lgGramFanDfanToMode(0x11u, true) == kLGFanModeSilent);
    CHECK(lgGramFanDfanToMode(0x00u, true) == kLGFanModeNormal);
    CHECK(lgGramFanDfanToMode(0x22u, false) == kLGFanModeHigh);
    CHECK(lgGramFanDfanToMode(0x31u, true) == kLGFanModeLow);
    CHECK(lgGramFanDfanToMode(0x31u, false) == kLGFanModeSilent);
    return 0;
}

static int testAsyncPackUnpack() {
    // 1. Standard telemetry with positive temps
    {
        LGGramFanAsyncEvent in{};
        in.mode          = kLGFanModeHigh;
        in.fanRpm        = 4350u;
        in.dfanRaw       = 0x22u;
        in.cpuPkgTempC   = 74;
        in.ecTmp1C       = 44;
        in.ecTmp2C       = 39;
        in.triggerSource = kLGFanTriggerHotkeyFnF1;
        in.changeSeq     = 42u;

        uint64_t raw[kLGFanAsyncArgCount] = {};
        lgFanPackAsyncArgs(in, raw);

        // Verify exact bit layout specified in LGGramFanShared.hpp
        CHECK(raw[0] == static_cast<uint64_t>(kLGFanModeHigh));
        CHECK((raw[1] & 0xFFFFFFFFu) == 4350u);
        CHECK(((raw[1] >> 32) & 0xFFu) == 0x22u);
        CHECK(static_cast<int16_t>(raw[2] & 0xFFFFu) == 74);
        CHECK(static_cast<int16_t>((raw[2] >> 16) & 0xFFFFu) == 44);
        CHECK(static_cast<int16_t>((raw[2] >> 32) & 0xFFFFu) == 39);
        CHECK((raw[3] & 0xFFu) == kLGFanTriggerHotkeyFnF1);
        CHECK(((raw[3] >> 8) & 0xFFFFFFFFu) == 42u);

        // Verify roundtrip through void* (mirrors IOAsyncCallback on 64-bit macOS)
        void *ptrArgs[kLGFanAsyncArgCount] = {};
        uint64_t backArgs[kLGFanAsyncArgCount] = {};
        for (uint32_t i = 0; i < kLGFanAsyncArgCount; ++i) {
            ptrArgs[i] = reinterpret_cast<void *>(static_cast<uintptr_t>(raw[i]));
            backArgs[i] = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(ptrArgs[i]));
        }

        LGGramFanAsyncEvent out = lgFanUnpackAsyncArgs(backArgs, kLGFanAsyncArgCount);
        CHECK(out.mode == in.mode);
        CHECK(out.fanRpm == in.fanRpm);
        CHECK(out.dfanRaw == in.dfanRaw);
        CHECK(out.cpuPkgTempC == in.cpuPkgTempC);
        CHECK(out.ecTmp1C == in.ecTmp1C);
        CHECK(out.ecTmp2C == in.ecTmp2C);
        CHECK(out.triggerSource == in.triggerSource);
        CHECK(out.changeSeq == in.changeSeq);
    }

    // 2. Negative (-1) unavailable temperature sentinels sign-extend cleanly
    {
        LGGramFanAsyncEvent in{};
        in.mode          = kLGFanModeLow;
        in.fanRpm        = 0u;
        in.dfanRaw       = 0x33u;
        in.cpuPkgTempC   = -1;
        in.ecTmp1C       = 31;
        in.ecTmp2C       = -1;
        in.triggerSource = kLGFanTriggerBoot;
        in.changeSeq     = 1u;

        uint64_t raw[kLGFanAsyncArgCount] = {};
        lgFanPackAsyncArgs(in, raw);
        LGGramFanAsyncEvent out = lgFanUnpackAsyncArgs(raw, kLGFanAsyncArgCount);
        CHECK(out.mode == kLGFanModeLow);
        CHECK(out.fanRpm == 0u);
        CHECK(out.dfanRaw == 0x33u);
        CHECK(out.cpuPkgTempC == -1);
        CHECK(out.ecTmp1C == 31);
        CHECK(out.ecTmp2C == -1);
        CHECK(out.triggerSource == kLGFanTriggerBoot);
        CHECK(out.changeSeq == 1u);
    }

    // 3. Partial / null args degrade safely without UB or OOB reads
    {
        LGGramFanAsyncEvent nul = lgFanUnpackAsyncArgs(nullptr, 4);
        CHECK(nul.mode == kLGFanModeUnknown);
        CHECK(nul.cpuPkgTempC == -1);
        CHECK(nul.ecTmp1C == -1);

        uint64_t oneArg[1] = { kLGFanModeSilent };
        LGGramFanAsyncEvent partial = lgFanUnpackAsyncArgs(oneArg, 1);
        CHECK(partial.mode == kLGFanModeSilent);
        CHECK(partial.fanRpm == 0u);
        CHECK(partial.cpuPkgTempC == -1);
        CHECK(partial.ecTmp1C == -1);
        CHECK(partial.triggerSource == kLGFanTriggerOther);
    }

    return 0;
}

static int testFnlkAndEcDecoding() {
    // EC 0x73 bit 2 = FNLK
    CHECK(!lgFanDecodeFnlkBit(0x00));
    CHECK(!lgFanDecodeFnlkBit(0x01));
    CHECK(!lgFanDecodeFnlkBit(0x02));
    CHECK(!lgFanDecodeFnlkBit(0xFB)); // all bits except bit 2
    CHECK(lgFanDecodeFnlkBit(0x04));
    CHECK(lgFanDecodeFnlkBit(0x05));
    CHECK(lgFanDecodeFnlkBit(0xFF));

    // EC 0xAA bit 0 = DPTF
    CHECK(!lgFanDecodeDptfBit(0x00));
    CHECK(!lgFanDecodeDptfBit(0xFE));
    CHECK(lgFanDecodeDptfBit(0x01));
    CHECK(lgFanDecodeDptfBit(0x05));

    // 16-bit LE/BE decoders (e.g. 0xB4=0x7C, 0xB5=0x0A -> LE=0x0A7C=2684, BE=0x7C0A=31754)
    CHECK(lgFanDecodeU16Le(0x7C, 0x0A) == 2684u);
    CHECK(lgFanDecodeU16Be(0x7C, 0x0A) == 0x7C0Au);

    // Carbon F1 hotkey policy matrix
    CHECK(lgFanShouldRegisterF1Hotkey(kLGFanF1ModeOn, false, false, 0x00));
    CHECK(lgFanShouldRegisterF1Hotkey(kLGFanF1ModeOn, true, true, 0x00));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeOff, true, true, 0x04));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeOff, false, false, 0xFF));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, false, true, 0x04));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, true, false, 0x04));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, true, true, 0x00));
    CHECK(!lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, true, true, 0xFB));
    CHECK(lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, true, true, 0x04));
    CHECK(lgFanShouldRegisterF1Hotkey(kLGFanF1ModeAuto, true, true, 0x24));
    return 0;
}

static int testRpmSourceSpecParsing() {
    uint32_t src = 99u;
    uint32_t off = 99u;
    std::string err;

    CHECK(lgFanParseRpmSourceSpec("auto", src, off, err) && src == kLGFanRpmSourceAuto && off == 0u);
    CHECK(lgFanParseRpmSourceSpec("AUTO", src, off, err) && src == kLGFanRpmSourceAuto && off == 0u);
    CHECK(lgFanParseRpmSourceSpec("fst", src, off, err) && src == kLGFanRpmSourceFst && off == 0u);
    CHECK(lgFanParseRpmSourceSpec("frpm", src, off, err) && src == kLGFanRpmSourceEc8x100 && off == 0xCBu);
    CHECK(lgFanParseRpmSourceSpec("fspd", src, off, err) && src == kLGFanRpmSourceEc16Le && off == 0xB4u);

    CHECK(lgFanParseRpmSourceSpec("ec16le:0xB4", src, off, err) && src == kLGFanRpmSourceEc16Le && off == 0xB4u);
    CHECK(lgFanParseRpmSourceSpec("ec16le:b4", src, off, err) && src == kLGFanRpmSourceEc16Le && off == 0xB4u);
    CHECK(lgFanParseRpmSourceSpec("ec16be:0x1FE", src, off, err) && src == kLGFanRpmSourceEc16Be && off == 0x1FEu);
    CHECK(lgFanParseRpmSourceSpec("ec8x100:0xCB", src, off, err) && src == kLGFanRpmSourceEc8x100 && off == 0xCBu);
    CHECK(lgFanParseRpmSourceSpec("ec8x50:0x1FF", src, off, err) && src == kLGFanRpmSourceEc8x50 && off == 0x1FFu);
    CHECK(lgFanParseRpmSourceSpec("ec8x25:0x00", src, off, err) && src == kLGFanRpmSourceEc8x25 && off == 0x00u);

    // Invalid specs rejected cleanly
    CHECK(!lgFanParseRpmSourceSpec(nullptr, src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("unknown", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("ec16le:", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("ec16le:0x", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("ec16le:0x1FF", src, off, err)); // 16-bit cannot start at 0x1FF
    CHECK(!lgFanParseRpmSourceSpec("ec16be:0x200", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("ec8x100:0x200", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("ec8x100:-1", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("ec8x50:zz", src, off, err));
    CHECK(!lgFanParseRpmSourceSpec("ec32le:0xB4", src, off, err));
    return 0;
}

static int testModeAliases() {
    uint32_t m = kLGFanModeUnknown;

    CHECK(lgFanParseMode("low", m) && m == kLGFanModeLow);
    CHECK(lgFanParseMode("LOW", m) && m == kLGFanModeLow);
    CHECK(lgFanParseMode("3", m) && m == kLGFanModeLow);
    CHECK(lgFanParseMode("极静", m) && m == kLGFanModeLow);

    CHECK(lgFanParseMode("silent", m) && m == kLGFanModeSilent);
    CHECK(lgFanParseMode("quiet", m) && m == kLGFanModeSilent);
    CHECK(lgFanParseMode("1", m) && m == kLGFanModeSilent);
    CHECK(lgFanParseMode("安静", m) && m == kLGFanModeSilent);

    CHECK(lgFanParseMode("normal", m) && m == kLGFanModeNormal);
    CHECK(lgFanParseMode("opt", m) && m == kLGFanModeNormal);
    CHECK(lgFanParseMode("balanced", m) && m == kLGFanModeNormal);
    CHECK(lgFanParseMode("0", m) && m == kLGFanModeNormal);
    CHECK(lgFanParseMode("标准", m) && m == kLGFanModeNormal);

    CHECK(lgFanParseMode("high", m) && m == kLGFanModeHigh);
    CHECK(lgFanParseMode("perf", m) && m == kLGFanModeHigh);
    CHECK(lgFanParseMode("2", m) && m == kLGFanModeHigh);
    CHECK(lgFanParseMode("高性能", m) && m == kLGFanModeHigh);

    CHECK(!lgFanParseMode("", m));
    CHECK(!lgFanParseMode(nullptr, m));
    CHECK(!lgFanParseMode("4", m));
    CHECK(!lgFanParseMode("turbo", m));
    return 0;
}

static bool parseVec(const std::vector<const char *> &args, LGFanCliCommand &cmd, std::string &err) {
    return lgFanParseCliArgs(static_cast<int>(args.size()), args.data(), cmd, err);
}

static int testCliParsing() {
    LGFanCliCommand cmd;
    std::string err;

    // Default -> status
    CHECK(parseVec({"lgfan"}, cmd, err));
    CHECK(cmd.action == kCliActionStatus && !cmd.jsonOutput);

    // status --json (both orders)
    CHECK(parseVec({"lgfan", "status", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionStatus && cmd.jsonOutput);

    CHECK(parseVec({"lgfan", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionStatus && cmd.jsonOutput);

    // Direct mode shortcuts + aliases
    CHECK(parseVec({"lgfan", "low"}, cmd, err));
    CHECK(cmd.action == kCliActionSet && cmd.targetMode == kLGFanModeLow && !cmd.noHud);

    CHECK(parseVec({"lgfan", "quiet", "--no-hud"}, cmd, err));
    CHECK(cmd.action == kCliActionSet && cmd.targetMode == kLGFanModeSilent && cmd.noHud);

    CHECK(parseVec({"lgfan", "opt"}, cmd, err));
    CHECK(cmd.action == kCliActionSet && cmd.targetMode == kLGFanModeNormal);

    CHECK(parseVec({"lgfan", "perf", "--no-hud", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionSet && cmd.targetMode == kLGFanModeHigh && cmd.noHud && cmd.jsonOutput);

    CHECK(parseVec({"lgfan", "3"}, cmd, err));
    CHECK(cmd.action == kCliActionSet && cmd.targetMode == kLGFanModeLow);

    // Explicit `set <mode> [--no-hud]`
    CHECK(parseVec({"lgfan", "set", "high", "--no-hud"}, cmd, err));
    CHECK(cmd.action == kCliActionSet && cmd.targetMode == kLGFanModeHigh && cmd.noHud);

    CHECK(!parseVec({"lgfan", "set"}, cmd, err));
    CHECK(!parseVec({"lgfan", "set", "invalid"}, cmd, err));

    // cycle [--no-hud]
    CHECK(parseVec({"lgfan", "cycle"}, cmd, err));
    CHECK(cmd.action == kCliActionCycle && !cmd.noHud);

    CHECK(parseVec({"lgfan", "cycle", "--no-hud"}, cmd, err));
    CHECK(cmd.action == kCliActionCycle && cmd.noHud);

    // watch [interval]
    CHECK(parseVec({"lgfan", "watch"}, cmd, err));
    CHECK(cmd.action == kCliActionWatch && std::fabs(cmd.watchInterval - 1.0) < 1e-6);

    CHECK(parseVec({"lgfan", "watch", "0.5"}, cmd, err));
    CHECK(cmd.action == kCliActionWatch && std::fabs(cmd.watchInterval - 0.5) < 1e-6);

    CHECK(!parseVec({"lgfan", "watch", "0.01"}, cmd, err));
    CHECK(!parseVec({"lgfan", "watch", "abc"}, cmd, err));
    CHECK(!parseVec({"lgfan", "watch", "--json"}, cmd, err));

    // osd-test [mode] [--trigger ...]
    CHECK(parseVec({"lgfan", "osd-test"}, cmd, err));
    CHECK(cmd.action == kCliActionOsdTest && !cmd.hasExplicitMode);

    CHECK(parseVec({"lgfan", "osd-test", "high", "--trigger", "fn_f1"}, cmd, err));
    CHECK(cmd.action == kCliActionOsdTest && cmd.hasExplicitMode &&
          cmd.targetMode == kLGFanModeHigh && cmd.osdTrigger == kLGFanTriggerHotkeyFnF1);

    CHECK(!parseVec({"lgfan", "osd-test", "badmode"}, cmd, err));

    // v0.2.0: diag [--json]
    CHECK(parseVec({"lgfan", "diag"}, cmd, err));
    CHECK(cmd.action == kCliActionDiag && !cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "diag", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionDiag && cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "--json", "diag"}, cmd, err));
    CHECK(cmd.action == kCliActionDiag && cmd.jsonOutput);
    CHECK(!parseVec({"lgfan", "diag", "--no-hud"}, cmd, err));
    CHECK(!parseVec({"lgfan", "diag", "--ext"}, cmd, err));

    // v0.2.0: ec-dump [--ext] [--json]
    CHECK(parseVec({"lgfan", "ec-dump"}, cmd, err));
    CHECK(cmd.action == kCliActionEcDump && !cmd.ecDumpExt && !cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "ec-dump", "--ext"}, cmd, err));
    CHECK(cmd.action == kCliActionEcDump && cmd.ecDumpExt && !cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "ec-dump", "--ext", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionEcDump && cmd.ecDumpExt && cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "ecdump", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionEcDump && !cmd.ecDumpExt && cmd.jsonOutput);

    // v0.2.0: rpm-source <spec> [--json]
    CHECK(parseVec({"lgfan", "rpm-source", "auto"}, cmd, err));
    CHECK(cmd.action == kCliActionRpmSource && cmd.rpmSource == kLGFanRpmSourceAuto && cmd.rpmOffset == 0u);
    CHECK(parseVec({"lgfan", "rpm-source", "frpm", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionRpmSource && cmd.rpmSource == kLGFanRpmSourceEc8x100 && cmd.rpmOffset == 0xCBu && cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "rpm-source", "fspd"}, cmd, err));
    CHECK(cmd.action == kCliActionRpmSource && cmd.rpmSource == kLGFanRpmSourceEc16Le && cmd.rpmOffset == 0xB4u);
    CHECK(parseVec({"lgfan", "rpm-source", "ec16be:0xAE"}, cmd, err));
    CHECK(cmd.action == kCliActionRpmSource && cmd.rpmSource == kLGFanRpmSourceEc16Be && cmd.rpmOffset == 0xAEu);
    CHECK(!parseVec({"lgfan", "rpm-source"}, cmd, err));
    CHECK(!parseVec({"lgfan", "rpm-source", "--json"}, cmd, err));
    CHECK(!parseVec({"lgfan", "rpm-source", "ec16le:0x1FF"}, cmd, err));

    // v0.2.0: hotkey-f1 <auto|on|off|status> [--json]
    CHECK(parseVec({"lgfan", "hotkey-f1"}, cmd, err));
    CHECK(cmd.action == kCliActionHotkeyF1 && !cmd.hotkeyF1Write);
    CHECK(parseVec({"lgfan", "hotkey-f1", "status", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionHotkeyF1 && !cmd.hotkeyF1Write && cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "hotkey-f1", "auto"}, cmd, err));
    CHECK(cmd.action == kCliActionHotkeyF1 && cmd.hotkeyF1Write && cmd.hotkeyF1Mode == kLGFanF1ModeAuto);
    CHECK(parseVec({"lgfan", "hotkey-f1", "on", "--json"}, cmd, err));
    CHECK(cmd.action == kCliActionHotkeyF1 && cmd.hotkeyF1Write && cmd.hotkeyF1Mode == kLGFanF1ModeOn && cmd.jsonOutput);
    CHECK(parseVec({"lgfan", "hotkey-f1", "off"}, cmd, err));
    CHECK(cmd.action == kCliActionHotkeyF1 && cmd.hotkeyF1Write && cmd.hotkeyF1Mode == kLGFanF1ModeOff);
    CHECK(!parseVec({"lgfan", "hotkey-f1", "maybe"}, cmd, err));

    // help & version
    CHECK(parseVec({"lgfan", "--help"}, cmd, err) && cmd.action == kCliActionHelp);
    CHECK(parseVec({"lgfan", "-h"}, cmd, err) && cmd.action == kCliActionHelp);
    CHECK(parseVec({"lgfan", "--version"}, cmd, err) && cmd.action == kCliActionVersion);

    // Unknown flag / command rejected cleanly
    CHECK(!parseVec({"lgfan", "--bogus"}, cmd, err));
    CHECK(!parseVec({"lgfan", "unknowncmd"}, cmd, err));
    CHECK(!parseVec({"lgfan", "status", "--no-hud"}, cmd, err));
    CHECK(!parseVec({"lgfan", "--no-hud", "status"}, cmd, err));
    CHECK(!parseVec({"lgfan", "status", "--ext"}, cmd, err));

    return 0;
}

static int testDisplayMetadata() {
    CHECK(std::strcmp(lgFanModeBadgeEn(kLGFanModeLow), "LOW") == 0);
    CHECK(std::strcmp(lgFanModeBadgeEn(kLGFanModeSilent), "SILENT") == 0);
    CHECK(std::strcmp(lgFanModeBadgeEn(kLGFanModeNormal), "NORMAL") == 0);
    CHECK(std::strcmp(lgFanModeBadgeEn(kLGFanModeHigh), "HIGH") == 0);

    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerHotkeyFnF1), "Fn+F1") == 0);
    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerHotkeyFnQ), "Fn+Q") == 0);
    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerCli), "CLI") == 0);
    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerBoot), "AUTO") == 0);
    CHECK(std::strcmp(lgFanTriggerHudTag(kLGFanTriggerWake), "AUTO") == 0);

    CHECK(std::strcmp(lgFanRpmSourceKey(kLGFanRpmSourceAuto), "auto") == 0);
    CHECK(std::strcmp(lgFanRpmSourceKey(kLGFanRpmSourceFst), "fst") == 0);
    CHECK(std::strcmp(lgFanRpmSourceKey(kLGFanRpmSourceEc16Le), "ec16le") == 0);
    CHECK(std::strcmp(lgFanRpmSourceKey(kLGFanRpmSourceEc16Be), "ec16be") == 0);
    CHECK(std::strcmp(lgFanRpmSourceKey(kLGFanRpmSourceEc8x100), "ec8x100") == 0);
    CHECK(std::strcmp(lgFanRpmSourceKey(kLGFanRpmSourceEc8x50), "ec8x50") == 0);
    CHECK(std::strcmp(lgFanRpmSourceKey(kLGFanRpmSourceEc8x25), "ec8x25") == 0);

    CHECK(std::strcmp(lgFanActiveRpmKindKey(kLGFanRpmActiveNone), "none") == 0);
    CHECK(std::strcmp(lgFanActiveRpmKindKey(kLGFanRpmActiveFst), "tfn1_fst") == 0);
    CHECK(std::strcmp(lgFanActiveRpmKindKey(kLGFanRpmActiveFspdEcrx), "ec_fspd_0xb4") == 0);
    CHECK(std::strcmp(lgFanActiveRpmKindKey(kLGFanRpmActiveFrpm100), "ec_frpm_0xcb_x100") == 0);
    CHECK(std::strcmp(lgFanActiveRpmKindKey(kLGFanRpmActiveCfsp), "ec_cfsh_cfsp_0xae") == 0);
    CHECK(std::strcmp(lgFanActiveRpmKindKey(kLGFanRpmActiveCustom), "custom_ec") == 0);

    CHECK(std::strcmp(lgFanF1HotkeyModeKey(kLGFanF1ModeAuto), "auto") == 0);
    CHECK(std::strcmp(lgFanF1HotkeyModeKey(kLGFanF1ModeOn), "on") == 0);
    CHECK(std::strcmp(lgFanF1HotkeyModeKey(kLGFanF1ModeOff), "off") == 0);

    CHECK(lgFanModeBarLevel(kLGFanModeLow) == 1u);
    CHECK(lgFanModeBarLevel(kLGFanModeSilent) == 2u);
    CHECK(lgFanModeBarLevel(kLGFanModeNormal) == 3u);
    CHECK(lgFanModeBarLevel(kLGFanModeHigh) == 4u);

    CHECK(lgFanFormatHudFanSegment(0u) == "EC 温控");
    CHECK(lgFanFormatHudFanSegment(1850u) == "风扇 1850 RPM");
    CHECK(lgFanFormatHudFanSegment(4200u) == "风扇 4200 RPM");
    return 0;
}

int main() {
    if (testSharedContract() != 0) return 1;
    if (testAsyncPackUnpack() != 0) return 1;
    if (testFnlkAndEcDecoding() != 0) return 1;
    if (testRpmSourceSpecParsing() != 0) return 1;
    if (testModeAliases() != 0) return 1;
    if (testCliParsing() != 0) return 1;
    if (testDisplayMetadata() != 0) return 1;

    std::printf("PASS: %d assertions passed in test_lgfan_tools (ASan/UBSan)\n", gTestsRun);
    return 0;
}
