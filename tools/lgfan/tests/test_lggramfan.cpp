// SPDX-License-Identifier: BSD-3-Clause
// test_lggramfan.cpp — Host ASan/UBSan unit tests for LGGramFan.kext v0.3.3 pure logic.

#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../common/LGGramFanShared.hpp"
#include "../kext/LGGramFanLogic.hpp"

// Mirror AppleSmc.h key macro & VirtualSMCKeyValue::compare for host testing
static constexpr uint32_t makeSmcKey(char a, char b, char c, char d) {
    return (static_cast<uint32_t>(static_cast<uint8_t>(d)) << 24u) |
           (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 16u) |
           (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 8u)  |
           (static_cast<uint32_t>(static_cast<uint8_t>(a)));
}

static inline uint32_t swap32(uint32_t x) {
    return ((x & 0x000000FFu) << 24u) |
           ((x & 0x0000FF00u) << 8u)  |
           ((x & 0x00FF0000u) >> 8u)  |
           ((x & 0xFF000000u) >> 24u);
}

struct MockVsmcKeyValue {
    uint32_t key;
    std::atomic<void *> value {nullptr};
    std::atomic<void *> backup {nullptr};

    static int compare(const void *pa, const void *pb) {
        const uint32_t a = static_cast<const MockVsmcKeyValue *>(pa)->key;
        const uint32_t b = static_cast<const MockVsmcKeyValue *>(pb)->key;
        if (a == b) return 0;
        return (swap32(a) < swap32(b)) ? -1 : 1;
    }
};

static int gTestsPassed = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                            \
        }                                                                        \
    } while (0)

static int testSharedLayoutAndModes() {
    static_assert(sizeof(LGGramFanStatus) == 80, "LGGramFanStatus must be 80 bytes");
    static_assert(sizeof(LGGramFanDiag) == 96, "LGGramFanDiag must be 96 bytes");
    CHECK(sizeof(LGGramFanStatus) == 80);
    CHECK(sizeof(LGGramFanDiag) == 96);
    CHECK(LGGRAM_FAN_API_VERSION == 3u);
    CHECK(std::strcmp(LGGRAM_FAN_VERSION_STR, "0.3.3") == 0);
    CHECK(kLGFanCmdCount == 11u);
    CHECK(kLGFanPerfCount == 3u);
    CHECK(kLGFanRpmSourceCount == 7u);

    // True 16Z90RS BIOS hardware cooling cycle order (v0.3.3, TFN2._FSL MODE 1..4):
    //   Silent(3, 0x33, Fan Off) -> Low(1, 0x11, 400MHz) -> Normal(0, 0x00) -> High(2, 0x22) -> Silent(3)
    CHECK(lgGramFanNextMode(kLGFanModeSilent) == kLGFanModeLow);
    CHECK(lgGramFanNextMode(kLGFanModeLow) == kLGFanModeNormal);
    CHECK(lgGramFanNextMode(kLGFanModeNormal) == kLGFanModeHigh);
    CHECK(lgGramFanNextMode(kLGFanModeHigh) == kLGFanModeSilent);
    CHECK(lgGramFanNextMode(kLGFanModeUnknown) == kLGFanModeNormal);
    CHECK(lgGramFanNextMode(42u) == kLGFanModeNormal);

    // Performance cycle order: Eco(0) -> Balanced(1) -> Performance(2) -> Eco(0)
    CHECK(lgGramPerfNextMode(kLGFanPerfEco) == kLGFanPerfBalanced);
    CHECK(lgGramPerfNextMode(kLGFanPerfBalanced) == kLGFanPerfPerformance);
    CHECK(lgGramPerfNextMode(kLGFanPerfPerformance) == kLGFanPerfEco);
    CHECK(lgGramPerfNextMode(kLGFanPerfUnknown) == kLGFanPerfBalanced);

    // Mode validation
    CHECK(lgGramFanIsValidMode(kLGFanModeNormal));
    CHECK(lgGramFanIsValidMode(kLGFanModeSilent));
    CHECK(lgGramFanIsValidMode(kLGFanModeHigh));
    CHECK(lgGramFanIsValidMode(kLGFanModeLow));
    CHECK(!lgGramFanIsValidMode(4u));
    CHECK(!lgGramFanIsValidMode(kLGFanModeUnknown));

    CHECK(lgGramFanIsValidPerfMode(kLGFanPerfEco));
    CHECK(lgGramFanIsValidPerfMode(kLGFanPerfBalanced));
    CHECK(lgGramFanIsValidPerfMode(kLGFanPerfPerformance));
    CHECK(!lgGramFanIsValidPerfMode(kLGFanPerfCount));
    CHECK(!lgGramFanIsValidPerfMode(kLGFanPerfUnknown));

    // Hotkey trigger classification (v0.3.1: ONLY Fn+F1 & Fn+Shift+F1)
    CHECK(lgGramFanIsHotkeyTrigger(kLGFanTriggerHotkeyFnF1));
    CHECK(!lgGramFanIsHotkeyTrigger(kLGFanTriggerHotkeyFnF9));
    CHECK(lgGramFanIsHotkeyTrigger(kLGFanTriggerHotkeyModFnF1));
    CHECK(!lgGramFanIsHotkeyTrigger(kLGFanTriggerBoot));
    CHECK(!lgGramFanIsHotkeyTrigger(kLGFanTriggerWake));
    CHECK(!lgGramFanIsHotkeyTrigger(kLGFanTriggerCli));
    CHECK(!lgGramFanIsHotkeyTrigger(kLGFanTriggerOther));

    // _FSL levels (SSDT-5 primary non-hysteresis values)
    CHECK(lgGramFanModeToFslLevel(kLGFanModeSilent) == 10u);
    CHECK(lgGramFanModeToFslLevel(kLGFanModeLow) == 30u);
    CHECK(lgGramFanModeToFslLevel(kLGFanModeNormal) == 50u);
    CHECK(lgGramFanModeToFslLevel(kLGFanModeHigh) == 70u);
    CHECK(lgGramFanModeToFslLevel(99u) == 50u);

    // DFAN bytes
    CHECK(lgGramFanModeToDfanByte(kLGFanModeSilent) == 0x33u);
    CHECK(lgGramFanModeToDfanByte(kLGFanModeLow) == 0x11u);
    CHECK(lgGramFanModeToDfanByte(kLGFanModeNormal) == 0x00u);
    CHECK(lgGramFanModeToDfanByte(kLGFanModeHigh) == 0x22u);
    CHECK(lgGramFanModeToDfanByte(99u) == 0x00u);

    // DFAN decoding on AC (high nibble) and battery (low nibble)
    CHECK(lgGramFanDfanToMode(0x33u, true) == kLGFanModeSilent);
    CHECK(lgGramFanDfanToMode(0x33u, false) == kLGFanModeSilent);
    CHECK(lgGramFanDfanToMode(0x11u, true) == kLGFanModeLow);
    CHECK(lgGramFanDfanToMode(0x00u, false) == kLGFanModeNormal);
    CHECK(lgGramFanDfanToMode(0x22u, true) == kLGFanModeHigh);
    CHECK(lgGramFanDfanToMode(0x23u, true) == kLGFanModeHigh);
    CHECK(lgGramFanDfanToMode(0x23u, false) == kLGFanModeSilent);
    CHECK(lgGramFanDfanToMode(0x10u, true) == kLGFanModeLow);
    CHECK(lgGramFanDfanToMode(0x10u, false) == kLGFanModeNormal);

    gTestsPassed++;
    return 0;
}

static int testVirtualSmcKeySorting() {
    MockVsmcKeyValue kvs[8];
    const uint32_t unsortedKeys[8] = {
        makeSmcKey('F', 'N', 'u', 'm'),
        makeSmcKey('F', '0', 'A', 'c'),
        makeSmcKey('F', '0', 'M', 'n'),
        makeSmcKey('F', '0', 'M', 'x'),
        makeSmcKey('F', '0', 'T', 'g'),
        makeSmcKey('F', '0', 'M', 'd'),
        makeSmcKey('F', 'S', '!', ' '),
        makeSmcKey('F', '0', 'I', 'D'),
    };
    for (size_t i = 0; i < 8; ++i) {
        kvs[i].key = unsortedKeys[i];
        kvs[i].value.store(reinterpret_cast<void *>(0x1000u + i * 16u), std::memory_order_relaxed);
        kvs[i].backup.store(nullptr, std::memory_order_relaxed);
    }

    lgGramFanInsertionSort(kvs, 8, sizeof(MockVsmcKeyValue), MockVsmcKeyValue::compare);

    const uint32_t expected[8] = {
        makeSmcKey('F', '0', 'A', 'c'),
        makeSmcKey('F', '0', 'I', 'D'),
        makeSmcKey('F', '0', 'M', 'd'),
        makeSmcKey('F', '0', 'M', 'n'),
        makeSmcKey('F', '0', 'M', 'x'),
        makeSmcKey('F', '0', 'T', 'g'),
        makeSmcKey('F', 'N', 'u', 'm'),
        makeSmcKey('F', 'S', '!', ' '),
    };

    for (size_t i = 0; i < 8; ++i) {
        CHECK(kvs[i].key == expected[i]);
        if (i > 0) {
            CHECK(MockVsmcKeyValue::compare(&kvs[i - 1], &kvs[i]) < 0);
        }
    }

    CHECK(kvs[0].value.load() == reinterpret_cast<void *>(0x1010u));
    CHECK(kvs[1].value.load() == reinterpret_cast<void *>(0x1070u));
    CHECK(kvs[6].value.load() == reinterpret_cast<void *>(0x1000u));
    CHECK(kvs[7].value.load() == reinterpret_cast<void *>(0x1060u));

    lgGramFanInsertionSort(kvs, 0, sizeof(MockVsmcKeyValue), MockVsmcKeyValue::compare);
    lgGramFanInsertionSort(kvs, 1, sizeof(MockVsmcKeyValue), MockVsmcKeyValue::compare);

    struct LargeElem {
        uint32_t key;
        uint8_t  pad[96];
    };
    LargeElem big[3] {};
    big[0].key = 30u; big[0].pad[95] = 0xAAu;
    big[1].key = 10u; big[1].pad[95] = 0xBBu;
    big[2].key = 20u; big[2].pad[95] = 0xCCu;
    auto cmpLarge = [](const void *a, const void *b) -> int {
        const uint32_t ka = static_cast<const LargeElem *>(a)->key;
        const uint32_t kb = static_cast<const LargeElem *>(b)->key;
        return (ka < kb) ? -1 : (ka > kb ? 1 : 0);
    };
    lgGramFanInsertionSort(big, 3, sizeof(LargeElem), cmpLarge);
    CHECK(big[0].key == 10u && big[0].pad[95] == 0xBBu);
    CHECK(big[1].key == 20u && big[1].pad[95] == 0xCCu);
    CHECK(big[2].key == 30u && big[2].pad[95] == 0xAAu);

    gTestsPassed++;
    return 0;
}

static int testF0idLayout() {
    static_assert(sizeof(FanTypeDescStruct) == 16, "F0ID must be 16 bytes");
    const FanTypeDescStruct fds = lgGramFanMakeFds();
    const uint8_t *raw = reinterpret_cast<const uint8_t *>(&fds);

    CHECK(raw[0] == 0u);
    CHECK(raw[1] == 1u);
    CHECK(raw[2] == 12u);
    CHECK(raw[3] == 0u);

    const uint8_t expectedDesc[12] = {'M','a','i','n',' ','F','a','n',0,0,0,0};
    CHECK(std::memcmp(raw + 4, expectedDesc, 12) == 0);

    gTestsPassed++;
    return 0;
}

static int testFpe2AndRpmClamp() {
    CHECK(lgGramFanEncodeFpe2Pure(0u) == 0x0000u);

    uint16_t enc1800 = lgGramFanEncodeFpe2Pure(1800u);
    uint8_t bytes[2];
    std::memcpy(bytes, &enc1800, 2);
    CHECK(bytes[0] == 0x1Cu && bytes[1] == 0x20u);

    uint16_t enc6000 = lgGramFanEncodeFpe2Pure(6000u);
    std::memcpy(bytes, &enc6000, 2);
    CHECK(bytes[0] == 0x5Du && bytes[1] == 0xC0u);

    uint16_t encMax = lgGramFanEncodeFpe2Pure(20000u);
    std::memcpy(bytes, &encMax, 2);
    CHECK(bytes[0] == 0xFFu && bytes[1] == 0xFCu);

    CHECK(lgGramFanClampRpm(0xFFFFFFFFu) == 0u);
    CHECK(lgGramFanClampRpm(0u) == 0u);
    CHECK(lgGramFanClampRpm(2850u) == 2850u);
    CHECK(lgGramFanClampRpm(25000u) == 16383u);

    CHECK(lgGramFanClampTier(0u) == 0u);
    CHECK(lgGramFanClampTier(4u) == 4u);
    CHECK(lgGramFanClampTier(5u) == 0u);
    CHECK(lgGramFanClampTier(0xFFFFFFFFu) == 0u);

    gTestsPassed++;
    return 0;
}

static int testHotkeyAndDebounce() {
    uint32_t trig = 99u;
    // ONLY Fn+F1 (primary + fallbacks) accepted in v0.3.1
    CHECK(lgGramFanClassifyHotkey(0x82u, 0x0F070002u, trig) && trig == kLGFanTriggerHotkeyFnF1);
    CHECK(lgGramFanClassifyHotkey(0x82u, 0x0F070001u, trig) && trig == kLGFanTriggerHotkeyFnF1);
    CHECK(lgGramFanClassifyHotkey(0x80u, 0x00000070u, trig) && trig == kLGFanTriggerHotkeyFnF1);

    // Fn+Q (0x30010051) and Fn+F9 (0x0F020000) MUST BE REJECTED in v0.3.1!
    CHECK(!lgGramFanClassifyHotkey(0x82u, 0x30010051u, trig));
    CHECK(!lgGramFanClassifyHotkey(0x80u, 0x30010051u, trig));
    CHECK(!lgGramFanClassifyHotkey(0x82u, 0x0F020000u, trig));

    // Other non-fan events must NOT match
    CHECK(!lgGramFanClassifyHotkey(0x82u, 0x00000000u, trig));
    CHECK(!lgGramFanClassifyHotkey(0x82u, 0x00000070u, trig));
    CHECK(!lgGramFanClassifyHotkey(0x80u, 0x0F070002u, trig));
    CHECK(!lgGramFanClassifyHotkey(0x80u, 0x0F020000u, trig));
    CHECK(!lgGramFanClassifyHotkey(0x81u, 0x0F070002u, trig));

    // Debounce window = 250ms
    const uint64_t w = kLGFanHotkeyDebounceNs;
    CHECK(!lgGramFanShouldDebounce(100000000ULL, 0ULL, w));
    CHECK(lgGramFanShouldDebounce(100000000ULL, 100000000ULL, w));
    CHECK(lgGramFanShouldDebounce(349999999ULL, 100000000ULL, w));
    CHECK(!lgGramFanShouldDebounce(350000000ULL, 100000000ULL, w));
    CHECK(!lgGramFanShouldDebounce(600000000ULL, 100000000ULL, w));
    CHECK(!lgGramFanShouldDebounce(50000000ULL, 100000000ULL, w));

    gTestsPassed++;
    return 0;
}

static int testAsyncArgPackingV3() {
    uint64_t args[kLGFanAsyncArgCount] {};

    // Case 1: Balanced Performance + Silent Cooling, PL1=28000mW (28W), PL2=56W
    const uint32_t mapPacked =
        lgGramPackCoolingMap(kLGFanModeLow, kLGFanModeSilent, kLGFanModeHigh, 56u);
    lgGramFanPackAsyncArgs(kLGFanModeSilent,
                           kLGFanPerfBalanced,
                           kLGFanChangeCooling,
                           28000u,
                           56u,
                           2450u,
                           0x11u,
                           mapPacked,
                           58, 41, 37,
                           kLGFanTriggerHotkeyModFnF1,
                           17u,
                           args);

    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMode] & 0xFFu) == kLGFanModeSilent);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgMode] >> 8u) & 0xFFu) == kLGFanPerfBalanced);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgMode] >> 16u) & 0xFFu) == kLGFanChangeCooling);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgMode] >> 24u) & 0xFFFFu) == 28u);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgMode] >> 40u) & 0xFFFFu) == 56u);

    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgRpmDfan] & 0xFFFFFFFFULL) == 2450u);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgRpmDfan] >> 32u) & 0xFFu) == 0x11u);
    const uint32_t unpackedMap =
        static_cast<uint32_t>((args[kLGFanAsyncArgRpmDfan] >> 40u) & 0xFFFFFFu);
    CHECK(lgGramUnpackCoolingForPerf(unpackedMap, kLGFanPerfEco) == kLGFanModeLow);
    CHECK(lgGramUnpackCoolingForPerf(unpackedMap, kLGFanPerfBalanced) == kLGFanModeSilent);
    CHECK(lgGramUnpackCoolingForPerf(unpackedMap, kLGFanPerfPerformance) == kLGFanModeHigh);

    CHECK(static_cast<int16_t>(args[kLGFanAsyncArgTemps] & 0xFFFFu) == 58);
    CHECK(static_cast<int16_t>((args[kLGFanAsyncArgTemps] >> 16u) & 0xFFFFu) == 41);
    CHECK(static_cast<int16_t>((args[kLGFanAsyncArgTemps] >> 32u) & 0xFFFFu) == 37);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMeta] & 0xFFu) == kLGFanTriggerHotkeyModFnF1);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMeta] >> 8u) == 17u);

    // Case 2: RawFnF1 delegation + unavailable (-1) temps + rounded PL1 (12500mW -> 13W)
    lgGramFanPackAsyncArgs(kLGFanModeLow,
                           kLGFanPerfEco,
                           kLGFanChangeRawFnF1,
                           12500u,
                           18u,
                           0u,
                           0x33u,
                           mapPacked,
                           -1, 42, -1,
                           kLGFanTriggerHotkeyFnF1,
                           0x12345u,
                           args);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMode] & 0xFFu) == kLGFanModeLow);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgMode] >> 8u) & 0xFFu) == kLGFanPerfEco);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgMode] >> 16u) & 0xFFu) == kLGFanChangeRawFnF1);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgMode] >> 24u) & 0xFFFFu) == 13u);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgMode] >> 40u) & 0xFFFFu) == 18u);
    CHECK(static_cast<int16_t>(args[kLGFanAsyncArgTemps] & 0xFFFFu) == -1);
    CHECK(static_cast<int16_t>((args[kLGFanAsyncArgTemps] >> 16u) & 0xFFFFu) == 42);
    CHECK(static_cast<int16_t>((args[kLGFanAsyncArgTemps] >> 32u) & 0xFFFFu) == -1);
    CHECK((args[kLGFanAsyncArgTemps] >> 48u) == 0ULL);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMeta] & 0xFFu) == kLGFanTriggerHotkeyFnF1);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMeta] >> 8u) == 0x12345u);

    gTestsPassed++;
    return 0;
}

static int testTemperatures() {
    CHECK(lgGramFanDecodeTjMax(100ULL << 16u) == 100u);
    CHECK(lgGramFanDecodeTjMax(105ULL << 16u) == 105u);
    CHECK(lgGramFanDecodeTjMax(0ULL) == 100u);
    CHECK(lgGramFanDecodeTjMax(200ULL << 16u) == 100u);

    CHECK(lgGramFanDecodeCpuPkgTemp(100u, 0ULL) == -1);
    CHECK(lgGramFanDecodeCpuPkgTemp(100u, (1ULL << 31u) | (42ULL << 16u)) == 58);
    CHECK(lgGramFanDecodeCpuPkgTemp(100u, (1ULL << 31u) | (0ULL << 16u)) == 100);
    CHECK(lgGramFanDecodeCpuPkgTemp(100u, (1ULL << 31u) | (120ULL << 16u)) == 0);

    CHECK(lgGramFanDecodeEcTemp(0u) == 0);
    CHECK(lgGramFanDecodeEcTemp(47u) == 47);
    CHECK(lgGramFanDecodeEcTemp(125u) == 125);
    CHECK(lgGramFanDecodeEcTemp(126u) == -1);
    CHECK(lgGramFanDecodeEcTemp(0xFFu) == -1);

    gTestsPassed++;
    return 0;
}

static int testTierFromRpm() {
    CHECK(lgGramFanTierFromRpm(0u) == 0u);
    CHECK(lgGramFanTierFromRpm(1u) == 1u);
    CHECK(lgGramFanTierFromRpm(1800u) == 1u);
    CHECK(lgGramFanTierFromRpm(2500u) == 1u);
    CHECK(lgGramFanTierFromRpm(2501u) == 2u);
    CHECK(lgGramFanTierFromRpm(2900u) == 2u);
    CHECK(lgGramFanTierFromRpm(2901u) == 3u);
    CHECK(lgGramFanTierFromRpm(3600u) == 3u);
    CHECK(lgGramFanTierFromRpm(3601u) == 4u);
    CHECK(lgGramFanTierFromRpm(6000u) == 4u);

    gTestsPassed++;
    return 0;
}

static int testAutoRpmFallback() {
    uint32_t rpm  = 999u;
    uint32_t kind = 999u;

    lgGramFanResolveAutoRpm(0, 2450u, 0x34u, 0x12u, 30u, 0x0Au, 0x00u, rpm, kind);
    CHECK(rpm == 2450u && kind == kLGFanRpmActiveFst);

    lgGramFanResolveAutoRpm(0, 0u, 0xF0u, 0x0Au, 30u, 0x00u, 0x1Cu, rpm, kind);
    CHECK(rpm == 2800u && kind == kLGFanRpmActiveFspdEcrx);

    lgGramFanResolveAutoRpm(0, 0xFFFFFFFFu, 0xDCu, 0x05u, 0u, 0u, 0u, rpm, kind);
    CHECK(rpm == 1500u && kind == kLGFanRpmActiveFspdEcrx);

    lgGramFanResolveAutoRpm(-1, 2450u, 0xDCu, 0x05u, 0u, 0u, 0u, rpm, kind);
    CHECK(rpm == 1500u && kind == kLGFanRpmActiveFspdEcrx);

    lgGramFanResolveAutoRpm(0, 0u, 0xFFu, 0xFFu, 27u, 0x0Bu, 0xB8u, rpm, kind);
    CHECK(rpm == 2700u && kind == kLGFanRpmActiveFrpm100);

    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 120u, 0u, 0u, rpm, kind);
    CHECK(rpm == 12000u && kind == kLGFanRpmActiveFrpm100);

    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 0xFFu, 0x0Cu, 0x80u, rpm, kind);
    CHECK(rpm == 3200u && kind == kLGFanRpmActiveCfsp);

    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 0u, 0x00u, 24u, rpm, kind);
    CHECK(rpm == 2400u && kind == kLGFanRpmActiveCfsp);

    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 0u, 0x00u, 121u, rpm, kind);
    CHECK(rpm == 121u && kind == kLGFanRpmActiveCfsp);

    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 0u, 0xFFu, 0xFFu, rpm, kind);
    CHECK(rpm == 0u && kind == kLGFanRpmActiveNone);

    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 0u, 0u, 0u, rpm, kind);
    CHECK(rpm == 0u && kind == kLGFanRpmActiveNone);

    gTestsPassed++;
    return 0;
}

static int testCustomRpmDecoders() {
    CHECK(lgGramFanRpmSourceIs16Bit(kLGFanRpmSourceEc16Le));
    CHECK(lgGramFanRpmSourceIs16Bit(kLGFanRpmSourceEc16Be));
    CHECK(!lgGramFanRpmSourceIs16Bit(kLGFanRpmSourceEc8x100));
    CHECK(!lgGramFanRpmSourceIs16Bit(kLGFanRpmSourceEc8x50));
    CHECK(!lgGramFanRpmSourceIs16Bit(kLGFanRpmSourceEc8x25));
    CHECK(!lgGramFanRpmSourceIs16Bit(kLGFanRpmSourceAuto));

    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc16Le, 0xC4u, 0x09u) == 2500u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc16Le, 0xFFu, 0xFFu) == 16383u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc16Be, 0x0Du, 0x48u) == 3400u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc16Be, 0xFFu, 0xFFu) == 16383u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x100, 32u, 0xAAu) == 3200u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x100, 255u, 0u) == 16383u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x50, 48u, 0xBBu) == 2400u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x50, 255u, 0u) == 12750u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x25, 100u, 0xCCu) == 2500u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x25, 255u, 0u) == 6375u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceAuto, 0x50u, 0x10u) == 0u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceFst, 0x50u, 0x10u) == 0u);
    CHECK(lgGramFanDecodeCustomRpm(99u, 0x50u, 0x10u) == 0u);

    gTestsPassed++;
    return 0;
}

static int testBootAndWakeEnforceGuard() {
    LGGramFanEnforceState st {};
    lgGramFanEnforceInitBoot(st);
    CHECK(st.ticksRemaining == 20u);
    CHECK(!st.userOverridden);
    CHECK(!st.isWakeEnforce);

    CHECK(!lgGramFanEnforceTick(st, kLGFanModeSilent, 0x33u));
    CHECK(st.ticksRemaining == 19u);
    CHECK(lgGramFanEnforceTick(st, kLGFanModeSilent, 0x00u));
    CHECK(st.ticksRemaining == 18u);

    for (uint32_t i = 0; i < 18u; ++i) {
        CHECK(!lgGramFanEnforceTick(st, kLGFanModeSilent, 0x33u));
    }
    CHECK(st.ticksRemaining == 0u);
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeSilent, 0x00u));

    lgGramFanEnforceInitBoot(st);
    lgGramFanEnforceOnUserChange(st);
    CHECK(st.userOverridden && !st.isWakeEnforce && st.ticksRemaining == 0u);
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeSilent, 0x00u));

    lgGramFanEnforceOnWake(st);
    CHECK(st.userOverridden && st.isWakeEnforce && st.ticksRemaining == 6u);
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeLow, 0x11u));
    CHECK(lgGramFanEnforceTick(st, kLGFanModeLow, 0x00u));
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeLow, 0x11u));
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeLow, 0x11u));
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeLow, 0x11u));
    CHECK(lgGramFanEnforceTick(st, kLGFanModeLow, 0x00u));
    CHECK(st.ticksRemaining == 0u && !st.isWakeEnforce);
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeLow, 0x00u));

    lgGramFanEnforceOnWake(st);
    lgGramFanEnforceOnUserChange(st);
    CHECK(!st.isWakeEnforce && st.ticksRemaining == 0u);
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeHigh, 0x00u));

    gTestsPassed++;
    return 0;
}

static int testRaplDecodeEncodeAndTargets() {
    // Typical Raptor Lake-P MSR 0x610: shift=3 (1/8 W), PL1=28W (224=0x00E0), PL2=64W (512=0x0200),
    // time windows in [23:17] = 0x5A, [55:49] = 0x24, reserved bits [31:24]=0xAB, [62:56]=0x3C.
    const uint64_t factoryBase =
        (static_cast<uint64_t>(0x3Cu) << 56u) |
        (static_cast<uint64_t>(0x24u) << 49u) |
        (1ULL << 48u) | (1ULL << 47u) |
        (static_cast<uint64_t>(64u << 3u) << 32u) |
        (static_cast<uint64_t>(0xABu) << 24u) |
        (static_cast<uint64_t>(0x5Au) << 17u) |
        (1ULL << 16u) | (1ULL << 15u) |
        static_cast<uint64_t>(28u << 3u);

    // Decode mW and rounded W
    CHECK(lgGramRaplDecodeMilliwatts(factoryBase, 3u, false) == 28000u);
    CHECK(lgGramRaplDecodeMilliwatts(factoryBase, 3u, true)  == 64000u);
    CHECK(lgGramRaplDecodeWatts(factoryBase, 3u, false) == 28u);
    CHECK(lgGramRaplDecodeWatts(factoryBase, 3u, true)  == 64u);

    // Fractional watts rounding: 12.5W (raw=100 @ shift=3) -> 12500mW, 13W rounded
    const uint64_t fracReg = 100ULL | (148ULL << 32u); // 12.5W / 18.5W
    CHECK(lgGramRaplDecodeMilliwatts(fracReg, 3u, false) == 12500u);
    CHECK(lgGramRaplDecodeWatts(fracReg, 3u, false) == 13u);
    CHECK(lgGramRaplDecodeMilliwatts(fracReg, 3u, true) == 18500u);
    CHECK(lgGramRaplDecodeWatts(fracReg, 3u, true) == 19u);

    // Invalid shift (> 8) safely returns 0
    CHECK(lgGramRaplDecodeMilliwatts(factoryBase, 9u, false) == 0u);
    CHECK(lgGramRaplDecodeWatts(factoryBase, 15u, true) == 0u);

    // Build register for Eco (12W / 18W) EVEN IF baseReg mistakenly had LOCK bit 63 set:
    // LOCK bit MUST be cleared, time-window & reserved bits MUST be preserved, enable/clamp set!
    const uint64_t lockedBase = factoryBase | (1ULL << 63u);
    const uint64_t ecoReg = lgGramRaplBuildReg(lockedBase, 3u, 12u, 18u);
    CHECK(((ecoReg >> 63u) & 1ULL) == 0ULL);                          // LOCK bit ALWAYS 0!
    CHECK(lgGramRaplDecodeMilliwatts(ecoReg, 3u, false) == 12000u);   // PL1 = 12W
    CHECK(lgGramRaplDecodeMilliwatts(ecoReg, 3u, true)  == 18000u);   // PL2 = 18W
    CHECK(((ecoReg >> 15u) & 3ULL) == 3ULL);                          // PL1 enable + clamp
    CHECK(((ecoReg >> 47u) & 3ULL) == 3ULL);                          // PL2 enable + clamp
    // Preserved time windows and reserved fields
    CHECK(((ecoReg >> 17u) & 0x7FULL) == 0x5Au);
    CHECK(((ecoReg >> 24u) & 0xFFULL) == 0xABu);
    CHECK(((ecoReg >> 49u) & 0x7FULL) == 0x24u);
    CHECK(((ecoReg >> 56u) & 0x7FULL) == 0x3Cu);

    // Clamp extreme PL1/PL2 inputs to 15-bit max 0x7FFF and min 1
    const uint64_t clampedReg = lgGramRaplBuildReg(0ULL, 3u, 0u, 99999u);
    CHECK((clampedReg & 0x7FFFULL) == 1ULL);
    CHECK(((clampedReg >> 32u) & 0x7FFFULL) == 0x7FFFULL);
    CHECK(((clampedReg >> 63u) & 1ULL) == 0ULL);

    // Target watts calculation
    uint32_t p1 = 0u, p2 = 0u;
    // Standard 28W / 56W boot BIOS
    lgGramPerfTargetWatts(kLGFanPerfEco, 28u, 56u, p1, p2);
    CHECK(p1 == 12u && p2 == 18u);
    lgGramPerfTargetWatts(kLGFanPerfBalanced, 28u, 56u, p1, p2);
    CHECK(p1 == 28u && p2 == 56u);
    lgGramPerfTargetWatts(kLGFanPerfPerformance, 28u, 56u, p1, p2);
    CHECK(p1 == 38u && p2 == 56u);

    // Lower 20W / 45W boot BIOS -> Eco=12/18, Balanced=20/45, Perf=38/56
    lgGramPerfTargetWatts(kLGFanPerfEco, 20u, 45u, p1, p2);
    CHECK(p1 == 12u && p2 == 18u);
    lgGramPerfTargetWatts(kLGFanPerfBalanced, 20u, 45u, p1, p2);
    CHECK(p1 == 20u && p2 == 45u);
    lgGramPerfTargetWatts(kLGFanPerfPerformance, 20u, 45u, p1, p2);
    CHECK(p1 == 38u && p2 == 56u);

    // High 50W / 80W boot BIOS -> Performance capped at 45W / 64W
    lgGramPerfTargetWatts(kLGFanPerfPerformance, 50u, 80u, p1, p2);
    CHECK(p1 == 45u && p2 == 64u);

    // Out-of-range boot BIOS (0W / 0W) -> normalized to 28W / 56W
    lgGramPerfTargetWatts(kLGFanPerfBalanced, 0u, 0u, p1, p2);
    CHECK(p1 == 28u && p2 == 56u);

    // Effective limit arbitration: min of readable positive MSR & MMIO
    uint32_t effPl1Mw = 0u, effPl2W = 0u;
    const uint64_t reg28_56 = lgGramRaplBuildReg(0ULL, 3u, 28u, 56u);
    const uint64_t reg12_18 = lgGramRaplBuildReg(0ULL, 3u, 12u, 18u);
    lgGramRaplEffectiveLimits(true, reg28_56, true, reg12_18, 3u, effPl1Mw, effPl2W);
    CHECK(effPl1Mw == 12000u && effPl2W == 18u);
    // MSR readable only
    lgGramRaplEffectiveLimits(true, reg28_56, false, 0ULL, 3u, effPl1Mw, effPl2W);
    CHECK(effPl1Mw == 28000u && effPl2W == 56u);
    // MMIO zero (unprogrammed) does not mask valid MSR
    lgGramRaplEffectiveLimits(true, reg28_56, true, 0ULL, 3u, effPl1Mw, effPl2W);
    CHECK(effPl1Mw == 28000u && effPl2W == 56u);

    gTestsPassed++;
    return 0;
}

static int testPerPerfCoolingMemory() {
    // Default remembered cooling map: Eco=Silent(3, 0x33), Balanced=Normal(0, 0x00), Performance=High(2, 0x22)
    uint32_t map[kLGFanPerfCount] = {
        lgGramDefaultCoolingForPerf(kLGFanPerfEco),
        lgGramDefaultCoolingForPerf(kLGFanPerfBalanced),
        lgGramDefaultCoolingForPerf(kLGFanPerfPerformance),
    };
    CHECK(map[kLGFanPerfEco]         == kLGFanModeSilent);
    CHECK(map[kLGFanPerfBalanced]    == kLGFanModeNormal);
    CHECK(map[kLGFanPerfPerformance] == kLGFanModeHigh);

    // Simulate user in Balanced setting Low cooling, switching to Performance -> Eco -> Balanced
    uint32_t curPerf = kLGFanPerfBalanced;
    map[curPerf] = kLGFanModeLow; // Balanced -> Low

    curPerf = lgGramPerfNextMode(curPerf); // -> Performance
    CHECK(curPerf == kLGFanPerfPerformance);
    CHECK(map[curPerf] == kLGFanModeHigh);

    curPerf = lgGramPerfNextMode(curPerf); // -> Eco
    CHECK(curPerf == kLGFanPerfEco);
    CHECK(map[curPerf] == kLGFanModeSilent);

    curPerf = lgGramPerfNextMode(curPerf); // -> Balanced
    CHECK(curPerf == kLGFanPerfBalanced);
    CHECK(map[curPerf] == kLGFanModeLow); // Automatically recovered!

    // Pack & unpack with PL2 watts (clamped to 255)
    const uint32_t packed = lgGramPackCoolingMap(map[0], map[1], map[2], 56u);
    CHECK(lgGramUnpackCoolingForPerf(packed, kLGFanPerfEco)         == kLGFanModeSilent);
    CHECK(lgGramUnpackCoolingForPerf(packed, kLGFanPerfBalanced)    == kLGFanModeLow);
    CHECK(lgGramUnpackCoolingForPerf(packed, kLGFanPerfPerformance) == kLGFanModeHigh);
    CHECK(lgGramUnpackPl2Watts(packed) == 56u);

    const uint32_t packedClamp = lgGramPackCoolingMap(0u, 1u, 2u, 500u);
    CHECK(lgGramUnpackPl2Watts(packedClamp) == 255u);

    gTestsPassed++;
    return 0;
}

int main() {
    if (testSharedLayoutAndModes() != 0) return 1;
    if (testVirtualSmcKeySorting() != 0) return 1;
    if (testF0idLayout() != 0) return 1;
    if (testFpe2AndRpmClamp() != 0) return 1;
    if (testHotkeyAndDebounce() != 0) return 1;
    if (testAsyncArgPackingV3() != 0) return 1;
    if (testTemperatures() != 0) return 1;
    if (testTierFromRpm() != 0) return 1;
    if (testAutoRpmFallback() != 0) return 1;
    if (testCustomRpmDecoders() != 0) return 1;
    if (testBootAndWakeEnforceGuard() != 0) return 1;
    if (testRaplDecodeEncodeAndTargets() != 0) return 1;
    if (testPerPerfCoolingMemory() != 0) return 1;

    std::printf("ALL %d LGGramFan unit test groups PASSED!\n", gTestsPassed);
    return 0;
}
