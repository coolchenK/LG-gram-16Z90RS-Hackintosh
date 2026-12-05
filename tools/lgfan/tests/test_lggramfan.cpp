// SPDX-License-Identifier: BSD-3-Clause
// test_lggramfan.cpp — Host ASan/UBSan unit tests for LGGramFan.kext pure logic.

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
    static_assert(sizeof(LGGramFanStatus) == 64, "LGGramFanStatus must be 64 bytes");
    static_assert(sizeof(LGGramFanDiag) == 64, "LGGramFanDiag must be 64 bytes");
    CHECK(sizeof(LGGramFanStatus) == 64);
    CHECK(sizeof(LGGramFanDiag) == 64);
    CHECK(LGGRAM_FAN_API_VERSION == 2u);
    CHECK(std::strcmp(LGGRAM_FAN_VERSION_STR, "0.2.0") == 0);
    CHECK(kLGFanCmdCount == 8u);
    CHECK(kLGFanRpmSourceCount == 7u);

    // Cycle order: Low(3) -> Silent(1) -> Normal(0) -> High(2) -> Low(3)
    CHECK(lgGramFanNextMode(kLGFanModeLow) == kLGFanModeSilent);
    CHECK(lgGramFanNextMode(kLGFanModeSilent) == kLGFanModeNormal);
    CHECK(lgGramFanNextMode(kLGFanModeNormal) == kLGFanModeHigh);
    CHECK(lgGramFanNextMode(kLGFanModeHigh) == kLGFanModeLow);
    CHECK(lgGramFanNextMode(kLGFanModeUnknown) == kLGFanModeLow);
    CHECK(lgGramFanNextMode(42u) == kLGFanModeLow);

    // Mode validation
    CHECK(lgGramFanIsValidMode(kLGFanModeNormal));
    CHECK(lgGramFanIsValidMode(kLGFanModeSilent));
    CHECK(lgGramFanIsValidMode(kLGFanModeHigh));
    CHECK(lgGramFanIsValidMode(kLGFanModeLow));
    CHECK(!lgGramFanIsValidMode(4u));
    CHECK(!lgGramFanIsValidMode(kLGFanModeUnknown));

    // _FSL levels (SSDT-5 primary non-hysteresis values)
    CHECK(lgGramFanModeToFslLevel(kLGFanModeLow) == 10u);
    CHECK(lgGramFanModeToFslLevel(kLGFanModeSilent) == 30u);
    CHECK(lgGramFanModeToFslLevel(kLGFanModeNormal) == 50u);
    CHECK(lgGramFanModeToFslLevel(kLGFanModeHigh) == 70u);
    CHECK(lgGramFanModeToFslLevel(99u) == 10u);

    // DFAN bytes
    CHECK(lgGramFanModeToDfanByte(kLGFanModeLow) == 0x33u);
    CHECK(lgGramFanModeToDfanByte(kLGFanModeSilent) == 0x11u);
    CHECK(lgGramFanModeToDfanByte(kLGFanModeNormal) == 0x00u);
    CHECK(lgGramFanModeToDfanByte(kLGFanModeHigh) == 0x22u);
    CHECK(lgGramFanModeToDfanByte(99u) == 0x33u);

    // DFAN decoding on AC (high nibble) and battery (low nibble)
    CHECK(lgGramFanDfanToMode(0x33u, true) == kLGFanModeLow);
    CHECK(lgGramFanDfanToMode(0x33u, false) == kLGFanModeLow);
    CHECK(lgGramFanDfanToMode(0x11u, true) == kLGFanModeSilent);
    CHECK(lgGramFanDfanToMode(0x00u, false) == kLGFanModeNormal);
    CHECK(lgGramFanDfanToMode(0x22u, true) == kLGFanModeHigh);
    // Asymmetric AC/DC nibbles
    CHECK(lgGramFanDfanToMode(0x23u, true) == kLGFanModeHigh);
    CHECK(lgGramFanDfanToMode(0x23u, false) == kLGFanModeLow);
    CHECK(lgGramFanDfanToMode(0x10u, true) == kLGFanModeSilent);
    CHECK(lgGramFanDfanToMode(0x10u, false) == kLGFanModeNormal);

    gTestsPassed++;
    return 0;
}

static int testVirtualSmcKeySorting() {
    // Unsorted registration order matching LGGramFan::vsmcNotificationHandler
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
        makeSmcKey('F', '0', 'A', 'c'), // 0x46304163
        makeSmcKey('F', '0', 'I', 'D'), // 0x46304944
        makeSmcKey('F', '0', 'M', 'd'), // 0x46304D64
        makeSmcKey('F', '0', 'M', 'n'), // 0x46304D6E
        makeSmcKey('F', '0', 'M', 'x'), // 0x46304D78
        makeSmcKey('F', '0', 'T', 'g'), // 0x46305467
        makeSmcKey('F', 'N', 'u', 'm'), // 0x464E756D
        makeSmcKey('F', 'S', '!', ' '), // 0x46532120
    };

    for (size_t i = 0; i < 8; ++i) {
        CHECK(kvs[i].key == expected[i]);
        if (i > 0) {
            CHECK(MockVsmcKeyValue::compare(&kvs[i - 1], &kvs[i]) < 0);
        }
    }

    // Verify associated atomic value pointer traveled intact with its key
    CHECK(kvs[0].value.load() == reinterpret_cast<void *>(0x1010u)); // F0Ac was index 1
    CHECK(kvs[1].value.load() == reinterpret_cast<void *>(0x1070u)); // F0ID was index 7
    CHECK(kvs[6].value.load() == reinterpret_cast<void *>(0x1000u)); // FNum was index 0
    CHECK(kvs[7].value.load() == reinterpret_cast<void *>(0x1060u)); // FS!  was index 6

    // Edge cases: 0 and 1 element + large (>64B) element fallback path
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

    CHECK(raw[0] == 0u);  // type = 0
    CHECK(raw[1] == 1u);  // zone = 1
    CHECK(raw[2] == 12u); // location = 12
    CHECK(raw[3] == 0u);  // rsvd = 0

    const uint8_t expectedDesc[12] = {'M','a','i','n',' ','F','a','n',0,0,0,0};
    CHECK(std::memcmp(raw + 4, expectedDesc, 12) == 0);

    gTestsPassed++;
    return 0;
}

static int testFpe2AndRpmClamp() {
    // 0 RPM -> 0x0000
    CHECK(lgGramFanEncodeFpe2Pure(0u) == 0x0000u);

    // 1800 RPM -> (1800 << 2) = 7200 = 0x1C20 -> big-endian bytes {0x1C, 0x20} -> LE uint16 0x201C
    uint16_t enc1800 = lgGramFanEncodeFpe2Pure(1800u);
    uint8_t bytes[2];
    std::memcpy(bytes, &enc1800, 2);
    CHECK(bytes[0] == 0x1Cu && bytes[1] == 0x20u);

    // 6000 RPM -> (6000 << 2) = 24000 = 0x5DC0 -> big-endian bytes {0x5D, 0xC0}
    uint16_t enc6000 = lgGramFanEncodeFpe2Pure(6000u);
    std::memcpy(bytes, &enc6000, 2);
    CHECK(bytes[0] == 0x5Du && bytes[1] == 0xC0u);

    // Max 14-bit RPM (16383) -> (16383 << 2) = 0xFFFC -> big-endian {0xFF, 0xFC}
    uint16_t encMax = lgGramFanEncodeFpe2Pure(20000u);
    std::memcpy(bytes, &encMax, 2);
    CHECK(bytes[0] == 0xFFu && bytes[1] == 0xFCu);

    // Clamp checks including uninitialized ACPI TFST 0xFFFFFFFF
    CHECK(lgGramFanClampRpm(0xFFFFFFFFu) == 0u);
    CHECK(lgGramFanClampRpm(0u) == 0u);
    CHECK(lgGramFanClampRpm(2850u) == 2850u);
    CHECK(lgGramFanClampRpm(25000u) == 16383u);

    // Tier clamp checks
    CHECK(lgGramFanClampTier(0u) == 0u);
    CHECK(lgGramFanClampTier(4u) == 4u);
    CHECK(lgGramFanClampTier(5u) == 0u);
    CHECK(lgGramFanClampTier(0xFFFFFFFFu) == 0u);

    gTestsPassed++;
    return 0;
}

static int testHotkeyAndDebounce() {
    uint32_t trig = 99u;
    CHECK(lgGramFanClassifyHotkey(0x82u, 0x0F070002u, trig) && trig == kLGFanTriggerHotkeyFnF1);
    CHECK(lgGramFanClassifyHotkey(0x82u, 0x30010051u, trig) && trig == kLGFanTriggerHotkeyFnQ);
    CHECK(lgGramFanClassifyHotkey(0x82u, 0x0F070001u, trig) && trig == kLGFanTriggerHotkeyFnF1);
    CHECK(lgGramFanClassifyHotkey(0x80u, 0x00000070u, trig) && trig == kLGFanTriggerHotkeyFnF1);

    // Non-fan events must NOT match
    CHECK(!lgGramFanClassifyHotkey(0x82u, 0x00000000u, trig));
    CHECK(!lgGramFanClassifyHotkey(0x82u, 0x00000070u, trig));
    CHECK(!lgGramFanClassifyHotkey(0x80u, 0x0F070002u, trig));
    CHECK(!lgGramFanClassifyHotkey(0x81u, 0x0F070002u, trig));

    // Debounce window = 250ms
    const uint64_t w = kLGFanHotkeyDebounceNs; // 250,000,000 ns
    CHECK(!lgGramFanShouldDebounce(100000000ULL, 0ULL, w));                  // first event
    CHECK(lgGramFanShouldDebounce(100000000ULL, 100000000ULL, w));           // 0 ns delta
    CHECK(lgGramFanShouldDebounce(349999999ULL, 100000000ULL, w));           // 249.999999 ms
    CHECK(!lgGramFanShouldDebounce(350000000ULL, 100000000ULL, w));          // exact 250 ms
    CHECK(!lgGramFanShouldDebounce(600000000ULL, 100000000ULL, w));          // 500 ms
    CHECK(!lgGramFanShouldDebounce(50000000ULL, 100000000ULL, w));           // clock rewind guard

    gTestsPassed++;
    return 0;
}

static int testAsyncArgPacking() {
    uint64_t args[kLGFanAsyncArgCount] {};

    // Case 1: Normal positive temperatures
    lgGramFanPackAsyncArgs(kLGFanModeSilent, 2450u, 0x11u, 58, 41, 37,
                           kLGFanTriggerHotkeyFnF1, 17u, args);
    CHECK(args[kLGFanAsyncArgMode] == kLGFanModeSilent);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgRpmDfan] & 0xFFFFFFFFULL) == 2450u);
    CHECK(static_cast<uint32_t>((args[kLGFanAsyncArgRpmDfan] >> 32u) & 0xFFu) == 0x11u);
    CHECK(static_cast<int16_t>(args[kLGFanAsyncArgTemps] & 0xFFFFu) == 58);
    CHECK(static_cast<int16_t>((args[kLGFanAsyncArgTemps] >> 16u) & 0xFFFFu) == 41);
    CHECK(static_cast<int16_t>((args[kLGFanAsyncArgTemps] >> 32u) & 0xFFFFu) == 37);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMeta] & 0xFFu) == kLGFanTriggerHotkeyFnF1);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMeta] >> 8u) == 17u);

    // Case 2: Unavailable (-1) temperatures must NOT sign-extend into upper 16-bit slots
    lgGramFanPackAsyncArgs(kLGFanModeLow, 0u, 0x33u, -1, 42, -1,
                           kLGFanTriggerWake, 0x12345u, args);
    CHECK(args[kLGFanAsyncArgMode] == kLGFanModeLow);
    CHECK(static_cast<int16_t>(args[kLGFanAsyncArgTemps] & 0xFFFFu) == -1);
    CHECK(static_cast<int16_t>((args[kLGFanAsyncArgTemps] >> 16u) & 0xFFFFu) == 42);
    CHECK(static_cast<int16_t>((args[kLGFanAsyncArgTemps] >> 32u) & 0xFFFFu) == -1);
    CHECK((args[kLGFanAsyncArgTemps] >> 48u) == 0ULL);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMeta] & 0xFFu) == kLGFanTriggerWake);
    CHECK(static_cast<uint32_t>(args[kLGFanAsyncArgMeta] >> 8u) == 0x12345u);

    gTestsPassed++;
    return 0;
}

static int testTemperatures() {
    // TjMax decoding (MSR 0x1A2 bits 23:16)
    CHECK(lgGramFanDecodeTjMax(100ULL << 16u) == 100u);
    CHECK(lgGramFanDecodeTjMax(105ULL << 16u) == 105u);
    CHECK(lgGramFanDecodeTjMax(0ULL) == 100u);          // fallback
    CHECK(lgGramFanDecodeTjMax(200ULL << 16u) == 100u); // out of range fallback

    // CPU package temp decoding (MSR 0x1B1 bit 31 valid, bits 22:16 readout)
    CHECK(lgGramFanDecodeCpuPkgTemp(100u, 0ULL) == -1);                       // invalid bit 31
    CHECK(lgGramFanDecodeCpuPkgTemp(100u, (1ULL << 31u) | (42ULL << 16u)) == 58);
    CHECK(lgGramFanDecodeCpuPkgTemp(100u, (1ULL << 31u) | (0ULL << 16u)) == 100);
    CHECK(lgGramFanDecodeCpuPkgTemp(100u, (1ULL << 31u) | (120ULL << 16u)) == 0); // clamped >= 0

    // EC temperature decoding
    CHECK(lgGramFanDecodeEcTemp(0u) == 0);
    CHECK(lgGramFanDecodeEcTemp(47u) == 47);
    CHECK(lgGramFanDecodeEcTemp(125u) == 125);
    CHECK(lgGramFanDecodeEcTemp(126u) == -1);
    CHECK(lgGramFanDecodeEcTemp(0xFFu) == -1);

    gTestsPassed++;
    return 0;
}

static int testTierFromRpm() {
    // OEM IPTZ thresholds: 0 -> 0, <=2500 -> 1, <=2900 -> 2, <=3600 -> 3, >3600 -> 4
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

    // 1. TFN1._FST succeeds with non-zero RPM -> takes priority over EC bytes
    lgGramFanResolveAutoRpm(0, 2450u, 0x34u, 0x12u, 30u, 0x0Au, 0x00u, rpm, kind);
    CHECK(rpm == 2450u && kind == kLGFanRpmActiveFst);

    // 2. TFN1._FST returns 0 (real-hardware bug) -> falls back to FSPD 16-bit LE (0xB4, 0xB5)
    //    2800 = 0x0AF0 -> ecB4 = 0xF0, ecB5 = 0x0A
    lgGramFanResolveAutoRpm(0, 0u, 0xF0u, 0x0Au, 30u, 0x00u, 0x1Cu, rpm, kind);
    CHECK(rpm == 2800u && kind == kLGFanRpmActiveFspdEcrx);

    //    TFN1._FST returns 0xFFFFFFFF (ECAV==0 sentinel) -> also falls back to FSPD
    lgGramFanResolveAutoRpm(0, 0xFFFFFFFFu, 0xDCu, 0x05u, 0u, 0u, 0u, rpm, kind);
    CHECK(rpm == 1500u && kind == kLGFanRpmActiveFspdEcrx);

    //    TFN1._FST fails (kr != 0) -> falls back to FSPD
    lgGramFanResolveAutoRpm(-1, 2450u, 0xDCu, 0x05u, 0u, 0u, 0u, rpm, kind);
    CHECK(rpm == 1500u && kind == kLGFanRpmActiveFspdEcrx);

    //    FSPD > 12000 (e.g. 0xFFFF garbage) rejected -> falls back to FRPM (0xCB * 100)
    lgGramFanResolveAutoRpm(0, 0u, 0xFFu, 0xFFu, 27u, 0x0Bu, 0xB8u, rpm, kind);
    CHECK(rpm == 2700u && kind == kLGFanRpmActiveFrpm100);

    // 3. FSPD == 0 and FRPM == 120 -> 12000 RPM (upper bound accepted)
    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 120u, 0u, 0u, rpm, kind);
    CHECK(rpm == 12000u && kind == kLGFanRpmActiveFrpm100);

    //    FRPM > 120 (e.g. 121 or 0xFF) rejected -> falls back to CFSH/CFSP (0xAE, 0xAF)
    //    Case 4a: direct 16-bit BE RPM in (121..12000): 3200 = 0x0C80
    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 0xFFu, 0x0Cu, 0x80u, rpm, kind);
    CHECK(rpm == 3200u && kind == kLGFanRpmActiveCfsp);

    //    Case 4b: small CFSP <= 120 (ecAE == 0, ecAF == 24) -> 24 * 100 = 2400 RPM
    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 0u, 0x00u, 24u, rpm, kind);
    CHECK(rpm == 2400u && kind == kLGFanRpmActiveCfsp);

    //    Case 4c: CFSH/CFSP == 121 -> direct 121 RPM (boundary > 120)
    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 0u, 0x00u, 121u, rpm, kind);
    CHECK(rpm == 121u && kind == kLGFanRpmActiveCfsp);

    //    Case 4d: CFSH/CFSP > 12000 (e.g. 0xFFFF) rejected -> None
    lgGramFanResolveAutoRpm(0, 0u, 0u, 0u, 0u, 0xFFu, 0xFFu, rpm, kind);
    CHECK(rpm == 0u && kind == kLGFanRpmActiveNone);

    // 5. All zero -> 0 RPM, None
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

    // Ec16Le: 0x09C4 = 2500 -> b0=0xC4, b1=0x09
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc16Le, 0xC4u, 0x09u) == 2500u);
    // Ec16Le clamped to 16383
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc16Le, 0xFFu, 0xFFu) == 16383u);

    // Ec16Be: 0x0D48 = 3400 -> b0=0x0D, b1=0x48
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc16Be, 0x0Du, 0x48u) == 3400u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc16Be, 0xFFu, 0xFFu) == 16383u);

    // Ec8x100: 32 * 100 = 3200; 255 * 100 = 25500 -> clamped to 16383
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x100, 32u, 0xAAu) == 3200u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x100, 255u, 0u) == 16383u);

    // Ec8x50: 48 * 50 = 2400; 255 * 50 = 12750
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x50, 48u, 0xBBu) == 2400u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x50, 255u, 0u) == 12750u);

    // Ec8x25: 100 * 25 = 2500; 255 * 25 = 6375
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x25, 100u, 0xCCu) == 2500u);
    CHECK(lgGramFanDecodeCustomRpm(kLGFanRpmSourceEc8x25, 255u, 0u) == 6375u);

    // Non-custom sources return 0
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

    // Tick 1: DFAN already 0x33 for Low -> no re-apply needed
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeLow, 0x33u));
    CHECK(st.ticksRemaining == 19u);

    // Tick 2: LGEC._REG -> N047(0) clobbered DFAN to 0x00 -> MUST enforce!
    CHECK(lgGramFanEnforceTick(st, kLGFanModeLow, 0x00u));
    CHECK(st.ticksRemaining == 18u);

    // Drain remaining 18 ticks while DFAN == 0x33
    for (uint32_t i = 0; i < 18u; ++i) {
        CHECK(!lgGramFanEnforceTick(st, kLGFanModeLow, 0x33u));
    }
    CHECK(st.ticksRemaining == 0u);

    // Tick 21: boot window expired -> must NOT enforce even if DFAN drifts
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeLow, 0x00u));

    // User override mid-boot: must immediately disarm boot guard
    lgGramFanEnforceInitBoot(st);
    CHECK(st.ticksRemaining == 20u);
    lgGramFanEnforceOnUserChange(st);
    CHECK(st.userOverridden);
    CHECK(!st.isWakeEnforce);
    CHECK(st.ticksRemaining == 0u);
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeLow, 0x00u));

    // S0ix wake AFTER user had previously overridden mode:
    // Post-wake guard MUST still enforce user's chosen mode (e.g. Silent=0x11) for 6 ticks!
    lgGramFanEnforceOnWake(st);
    CHECK(st.userOverridden);
    CHECK(st.isWakeEnforce);
    CHECK(st.ticksRemaining == 6u);
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeSilent, 0x11u)); // tick 1 (5 left)
    CHECK(lgGramFanEnforceTick(st, kLGFanModeSilent, 0x00u));  // tick 2 (4 left): firmware reset -> enforce!
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeSilent, 0x11u)); // tick 3 (3 left)
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeSilent, 0x11u)); // tick 4 (2 left)
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeSilent, 0x11u)); // tick 5 (1 left)
    CHECK(lgGramFanEnforceTick(st, kLGFanModeSilent, 0x00u));  // tick 6 (0 left): still active on final tick!
    CHECK(st.ticksRemaining == 0u);
    CHECK(!st.isWakeEnforce);                                  // cleared when countdown expires
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeSilent, 0x00u)); // tick 7: expired

    // User change mid-wake guard: immediately cancels wake guard so we never fight the user
    lgGramFanEnforceOnWake(st);
    CHECK(st.isWakeEnforce && st.ticksRemaining == 6u);
    lgGramFanEnforceOnUserChange(st);
    CHECK(!st.isWakeEnforce && st.ticksRemaining == 0u);
    CHECK(!lgGramFanEnforceTick(st, kLGFanModeHigh, 0x00u));

    gTestsPassed++;
    return 0;
}

int main() {
    if (testSharedLayoutAndModes() != 0) return 1;
    if (testVirtualSmcKeySorting() != 0) return 1;
    if (testF0idLayout() != 0) return 1;
    if (testFpe2AndRpmClamp() != 0) return 1;
    if (testHotkeyAndDebounce() != 0) return 1;
    if (testAsyncArgPacking() != 0) return 1;
    if (testTemperatures() != 0) return 1;
    if (testTierFromRpm() != 0) return 1;
    if (testAutoRpmFallback() != 0) return 1;
    if (testCustomRpmDecoders() != 0) return 1;
    if (testBootAndWakeEnforceGuard() != 0) return 1;

    std::printf("ALL %d LGGramFan unit test groups PASSED!\n", gTestsPassed);
    return 0;
}
