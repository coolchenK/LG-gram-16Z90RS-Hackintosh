#include "LGGramFanShared.hpp"
#include "lgfan_common.hpp"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach_error.h>

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <errno.h>
#include <string>
#include <unistd.h>

namespace {

volatile sig_atomic_t gStopRequested = 0;

void handleSignal(int /*sig*/) {
    gStopRequested = 1;
}

bool shouldUseColor() {
    if (!isatty(STDOUT_FILENO)) {
        return false;
    }
    const char *noColor = std::getenv("NO_COLOR");
    if (noColor && noColor[0] != '\0') {
        return false;
    }
    const char *term = std::getenv("TERM");
    if (term && std::strcmp(term, "dumb") == 0) {
        return false;
    }
    return true;
}

struct AnsiPalette {
    const char *reset  = "";
    const char *bold   = "";
    const char *dim    = "";
    const char *cyan   = "";
    const char *green  = "";
    const char *yellow = "";
    const char *orange = "";
    const char *red    = "";
    const char *white  = "";

    static AnsiPalette detect() {
        AnsiPalette p;
        if (shouldUseColor()) {
            p.reset  = "\033[0m";
            p.bold   = "\033[1m";
            p.dim    = "\033[2m";
            p.cyan   = "\033[38;5;39m";
            p.green  = "\033[38;5;78m";
            p.yellow = "\033[38;5;221m";
            p.orange = "\033[38;5;209m";
            p.red    = "\033[38;5;203m";
            p.white  = "\033[97m";
        }
        return p;
    }

    const char *modeColor(uint32_t mode) const {
        switch (mode) {
            case kLGFanModeSilent: return green;
            case kLGFanModeLow:    return yellow;
            case kLGFanModeNormal: return white;
            case kLGFanModeHigh:   return orange;
            default:               return yellow;
        }
    }

    const char *perfColor(uint32_t perfMode) const {
        switch (perfMode) {
            case kLGFanPerfEco:         return green;
            case kLGFanPerfBalanced:    return cyan;
            case kLGFanPerfPerformance: return red;
            default:                    return yellow;
        }
    }
};

class LGFanClient {
public:
    LGFanClient() = default;
    ~LGFanClient() { close(); }

    LGFanClient(const LGFanClient &) = delete;
    LGFanClient &operator=(const LGFanClient &) = delete;

    enum class OpenResult {
        Ok,
        ServiceNotFound,
        OpenFailed
    };

    OpenResult open(kern_return_t *outKr = nullptr) {
        close();
        CFMutableDictionaryRef matching = IOServiceMatching(LGGRAM_FAN_SERVICE_NAME);
        if (!matching) {
            if (outKr) {
                *outKr = kIOReturnNoMemory;
            }
            return OpenResult::OpenFailed;
        }

        io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault, matching);
        if (service == IO_OBJECT_NULL) {
            if (outKr) {
                *outKr = kIOReturnNotFound;
            }
            return OpenResult::ServiceNotFound;
        }

        kern_return_t kr = IOServiceOpen(service, mach_task_self(), 0, &conn_);
        IOObjectRelease(service);
        if (outKr) {
            *outKr = kr;
        }
        if (kr != KERN_SUCCESS) {
            conn_ = IO_OBJECT_NULL;
            return OpenResult::OpenFailed;
        }
        return OpenResult::Ok;
    }

    void close() {
        if (conn_ != IO_OBJECT_NULL) {
            IOServiceClose(conn_);
            conn_ = IO_OBJECT_NULL;
        }
    }

    bool isOpen() const { return conn_ != IO_OBJECT_NULL; }

    kern_return_t getStatus(LGGramFanStatus &status) const {
        std::memset(&status, 0, sizeof(status));
        size_t outSize = sizeof(status);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdGetStatus,
            nullptr, 0,
            nullptr, 0,
            nullptr, nullptr,
            &status, &outSize);
        if (kr == KERN_SUCCESS && outSize != sizeof(LGGramFanStatus)) {
            return kIOReturnMessageTooLarge;
        }
        return kr;
    }

    kern_return_t setMode(uint32_t coolMode, bool notifyHud, uint32_t trigger, LGGramFanStatus &status) const {
        std::memset(&status, 0, sizeof(status));
        uint64_t inScalars[3] = {
            static_cast<uint64_t>(coolMode),
            notifyHud ? 1ULL : 0ULL,
            static_cast<uint64_t>(trigger)
        };
        size_t outSize = sizeof(status);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdSetMode,
            inScalars, 3,
            nullptr, 0,
            nullptr, nullptr,
            &status, &outSize);
        if (kr == KERN_SUCCESS && outSize != sizeof(LGGramFanStatus)) {
            return kIOReturnMessageTooLarge;
        }
        return kr;
    }

    kern_return_t cycleMode(bool notifyHud, uint32_t trigger, LGGramFanStatus &status) const {
        std::memset(&status, 0, sizeof(status));
        uint64_t inScalars[2] = {
            notifyHud ? 1ULL : 0ULL,
            static_cast<uint64_t>(trigger)
        };
        size_t outSize = sizeof(status);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdCycleMode,
            inScalars, 2,
            nullptr, 0,
            nullptr, nullptr,
            &status, &outSize);
        if (kr == KERN_SUCCESS && outSize != sizeof(LGGramFanStatus)) {
            return kIOReturnMessageTooLarge;
        }
        return kr;
    }

    kern_return_t setPerfMode(uint32_t perfMode, bool notifyHud, uint32_t trigger, LGGramFanStatus &status) const {
        std::memset(&status, 0, sizeof(status));
        uint64_t inScalars[3] = {
            static_cast<uint64_t>(perfMode),
            notifyHud ? 1ULL : 0ULL,
            static_cast<uint64_t>(trigger)
        };
        size_t outSize = sizeof(status);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdSetPerfMode,
            inScalars, 3,
            nullptr, 0,
            nullptr, nullptr,
            &status, &outSize);
        if (kr == KERN_SUCCESS && outSize != sizeof(LGGramFanStatus)) {
            return kIOReturnMessageTooLarge;
        }
        return kr;
    }

    kern_return_t cyclePerfMode(bool notifyHud, uint32_t trigger, LGGramFanStatus &status) const {
        std::memset(&status, 0, sizeof(status));
        uint64_t inScalars[2] = {
            notifyHud ? 1ULL : 0ULL,
            static_cast<uint64_t>(trigger)
        };
        size_t outSize = sizeof(status);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdCyclePerfMode,
            inScalars, 2,
            nullptr, 0,
            nullptr, nullptr,
            &status, &outSize);
        if (kr == KERN_SUCCESS && outSize != sizeof(LGGramFanStatus)) {
            return kIOReturnMessageTooLarge;
        }
        return kr;
    }

    kern_return_t setPerfCoolingMap(uint32_t perfMode,
                                    uint32_t coolMode,
                                    bool applyIfCurrent,
                                    bool notifyHud,
                                    LGGramFanStatus &status) const {
        std::memset(&status, 0, sizeof(status));
        uint64_t inScalars[4] = {
            static_cast<uint64_t>(perfMode),
            static_cast<uint64_t>(coolMode),
            applyIfCurrent ? 1ULL : 0ULL,
            notifyHud ? 1ULL : 0ULL
        };
        size_t outSize = sizeof(status);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdSetPerfCoolingMap,
            inScalars, 4,
            nullptr, 0,
            nullptr, nullptr,
            &status, &outSize);
        if (kr == KERN_SUCCESS && outSize != sizeof(LGGramFanStatus)) {
            return kIOReturnMessageTooLarge;
        }
        return kr;
    }

    kern_return_t getDiag(LGGramFanDiag &diag) const {
        std::memset(&diag, 0, sizeof(diag));
        size_t outSize = sizeof(diag);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdGetDiag,
            nullptr, 0,
            nullptr, 0,
            nullptr, nullptr,
            &diag, &outSize);
        if (kr == KERN_SUCCESS && outSize != sizeof(LGGramFanDiag)) {
            return kIOReturnMessageTooLarge;
        }
        return kr;
    }

    kern_return_t readEcRange(uint32_t startOffset, uint32_t length, uint8_t *outBuf) const {
        if (!outBuf || length == 0 || length > 256u) {
            return kIOReturnBadArgument;
        }
        std::memset(outBuf, 0, length);
        uint64_t inScalars[2] = {
            static_cast<uint64_t>(startOffset),
            static_cast<uint64_t>(length)
        };
        size_t outSize = length;
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdReadEcRange,
            inScalars, 2,
            nullptr, 0,
            nullptr, nullptr,
            outBuf, &outSize);
        if (kr == KERN_SUCCESS && outSize != length) {
            return kIOReturnMessageTooLarge;
        }
        return kr;
    }

    kern_return_t setRpmConfig(uint32_t source, uint32_t ecOffset, LGGramFanStatus &status) const {
        std::memset(&status, 0, sizeof(status));
        uint64_t inScalars[2] = {
            static_cast<uint64_t>(source),
            static_cast<uint64_t>(ecOffset)
        };
        size_t outSize = sizeof(status);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdSetRpmConfig,
            inScalars, 2,
            nullptr, 0,
            nullptr, nullptr,
            &status, &outSize);
        if (kr == KERN_SUCCESS && outSize != sizeof(LGGramFanStatus)) {
            return kIOReturnMessageTooLarge;
        }
        return kr;
    }

private:
    io_connect_t conn_ = IO_OBJECT_NULL;
};

void postReloadPrefsNotification() {
    CFStringRef notif = CFStringCreateWithCString(
        kCFAllocatorDefault, kLGFanReloadPrefsNotificationName, kCFStringEncodingUTF8);
    if (!notif) {
        return;
    }
    CFNotificationCenterPostNotificationWithOptions(
        CFNotificationCenterGetDistributedCenter(),
        notif,
        nullptr,
        nullptr,
        kCFNotificationDeliverImmediately | kCFNotificationPostToAllSessions);
    CFRelease(notif);
}

bool persistCoolingPrefAndNotify(uint32_t perfMode, uint32_t coolMode) {
    const char *keyCStr = lgFanPrefKeyForPerfMode(perfMode);
    if (!keyCStr || !lgFanIsValidMode(coolMode)) {
        return false;
    }
    CFStringRef domain = CFStringCreateWithCString(kCFAllocatorDefault, kLGFanHudPrefsDomain, kCFStringEncodingUTF8);
    CFStringRef key    = CFStringCreateWithCString(kCFAllocatorDefault, keyCStr, kCFStringEncodingUTF8);
    int32_t modeInt    = static_cast<int32_t>(coolMode);
    CFNumberRef num    = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &modeInt);
    Boolean synced     = false;
    if (domain && key && num) {
        CFPreferencesSetAppValue(key, num, domain);
        synced = CFPreferencesAppSynchronize(domain);
        postReloadPrefsNotification();
    }
    if (num) CFRelease(num);
    if (key) CFRelease(key);
    if (domain) CFRelease(domain);
    return synced != false;
}

void printDriverNotLoadedError(LGFanClient::OpenResult res, kern_return_t kr, bool jsonOutput) {
    if (jsonOutput) {
        std::printf(
            "{\n"
            "  \"ok\": false,\n"
            "  \"error\": \"%s\",\n"
            "  \"kernReturn\": %d,\n"
            "  \"service\": \"%s\",\n"
            "  \"hint\": \"Install LGGramFan.kext into EFI OC/Kexts + config.plist and reboot.\"\n"
            "}\n",
            (res == LGFanClient::OpenResult::ServiceNotFound) ? "service_not_found" : "open_failed",
            static_cast<int>(kr),
            LGGRAM_FAN_SERVICE_NAME);
        return;
    }

    if (res == LGFanClient::OpenResult::ServiceNotFound) {
        std::fprintf(stderr,
            "错误: 未找到内核驱动服务 \"%s\" (LGGramFan.kext 尚未加载)。\n"
            "Error: IOKit service \"%s\" not found (LGGramFan.kext is not loaded yet).\n\n"
            "请确认已完成以下步骤:\n"
            "  1. 已将 LGGramFan.kext 安装至 EFI 的 OC/Kexts/ 并添加到 OpenCore config.plist。\n"
            "  2. 安装 EFI 后已重新启动 macOS。\n"
            "  3. 重启后可用以下命令核对加载状态:\n"
            "       kmutil showloaded | grep LGGramFan\n"
            "       ioreg -rc %s\n\n"
            "提示: 如需在不加载驱动时预览桌面 OSD 弹窗，可运行:\n"
            "  lgfan osd-test perf balanced\n"
            "  lgfan osd-test cool silent\n",
            LGGRAM_FAN_SERVICE_NAME,
            LGGRAM_FAN_SERVICE_NAME,
            LGGRAM_FAN_SERVICE_NAME);
    } else {
        std::fprintf(stderr,
            "错误: 无法打开 \"%s\" UserClient 连接: 0x%08x (%s)\n"
            "Error: Failed to open \"%s\" UserClient: 0x%08x (%s)\n",
            LGGRAM_FAN_SERVICE_NAME,
            static_cast<unsigned int>(kr),
            mach_error_string(kr),
            LGGRAM_FAN_SERVICE_NAME,
            static_cast<unsigned int>(kr),
            mach_error_string(kr));
    }
}

void printIoctlError(kern_return_t kr, bool jsonOutput) {
    if (jsonOutput) {
        std::printf("{\"ok\": false, \"error\": \"ioctl_failed\", \"kernReturn\": %d, \"kernReturnHex\": \"0x%08X\", \"message\": \"%s\"}\n",
                    static_cast<int>(kr), static_cast<unsigned int>(kr), mach_error_string(kr));
    } else {
        std::fprintf(stderr, "错误: 驱动调用失败: 0x%08x (%s)\n",
                     static_cast<unsigned int>(kr), mach_error_string(kr));
    }
}

std::string formatTemp(int32_t tempC) {
    if (tempC < 0) {
        return "N/A";
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d°C", tempC);
    return buf;
}

std::string formatOffsetHex(uint32_t offset) {
    char buf[16];
    if (offset >= 0x100u) {
        std::snprintf(buf, sizeof(buf), "0x%03X", offset);
    } else {
        std::snprintf(buf, sizeof(buf), "0x%02X", offset);
    }
    return buf;
}

std::string formatWatts(uint32_t milliwatts) {
    if (milliwatts == 0u) {
        return "N/A";
    }
    char buf[32];
    if (milliwatts % 1000u == 0u) {
        std::snprintf(buf, sizeof(buf), "%uW", milliwatts / 1000u);
    } else {
        std::snprintf(buf, sizeof(buf), "%.1fW", static_cast<double>(milliwatts) / 1000.0);
    }
    return buf;
}

void printJsonTempField(const char *name, int32_t tempC, bool trailingComma) {
    if (tempC < 0) {
        std::printf("  \"%s\": null%s\n", name, trailingComma ? "," : "");
    } else {
        std::printf("  \"%s\": %d%s\n", name, tempC, trailingComma ? "," : "");
    }
}

void printStatusJson(const LGGramFanStatus &st) {
    const bool synced = (st.desiredMode == st.actualMode);
    const bool tfn1   = (st.flags & kLGFanFlagTfn1Ready) != 0;
    const bool tfn2   = (st.flags & kLGFanFlagTfn2Ready) != 0;
    const bool lgec   = (st.flags & kLGFanFlagLgecReady) != 0;
    const bool orep   = (st.flags & kLGFanFlagOrepEnabled) != 0;
    const bool vsmc   = (st.flags & kLGFanFlagVsmcRegistered) != 0;
    const bool ac     = (st.flags & kLGFanFlagAcPresent) != 0;
    const bool lowApp = (st.flags & kLGFanFlagLowApplied) != 0;
    const bool msrWr  = (st.flags & kLGFanFlagRaplMsrWritable) != 0;
    const bool mmioWr = (st.flags & kLGFanFlagRaplMmioWritable) != 0;

    const uint32_t coolEco  = lgGramUnpackCoolingForPerf(st.coolingMapPacked, kLGFanPerfEco);
    const uint32_t coolBal  = lgGramUnpackCoolingForPerf(st.coolingMapPacked, kLGFanPerfBalanced);
    const uint32_t coolPerf = lgGramUnpackCoolingForPerf(st.coolingMapPacked, kLGFanPerfPerformance);
    const uint32_t pl2W     = lgGramUnpackPl2Watts(st.coolingMapPacked);
    const double   pl1W     = static_cast<double>(st.pl1Milliwatts) / 1000.0;

    std::printf("{\n");
    std::printf("  \"ok\": true,\n");
    std::printf("  \"apiVersion\": %u,\n", st.version);
    std::printf("  \"perfMode\": %u,\n", st.perfMode);
    std::printf("  \"perfModeKey\": \"%s\",\n", lgFanPerfModeKey(st.perfMode));
    std::printf("  \"lastChangeKind\": %u,\n", st.lastChangeKind);
    std::printf("  \"lastChangeKindKey\": \"%s\",\n", lgFanChangeKindKey(st.lastChangeKind));
    std::printf("  \"pl1Milliwatts\": %u,\n", st.pl1Milliwatts);
    std::printf("  \"pl1Watts\": %.2f,\n", pl1W);
    std::printf("  \"pl2Watts\": %u,\n", pl2W);
    std::printf("  \"desiredMode\": %u,\n", st.desiredMode);
    std::printf("  \"desiredModeKey\": \"%s\",\n", lgFanModeKey(st.desiredMode));
    std::printf("  \"actualMode\": %u,\n", st.actualMode);
    std::printf("  \"actualModeKey\": \"%s\",\n", lgFanModeKey(st.actualMode));
    std::printf("  \"synced\": %s,\n", synced ? "true" : "false");
    std::printf("  \"dfanRaw\": %u,\n", st.dfanRaw);
    std::printf("  \"dfanHex\": \"0x%02X\",\n", st.dfanRaw & 0xFFu);
    std::printf("  \"coolingMapPacked\": %u,\n", st.coolingMapPacked);
    std::printf("  \"coolingMap\": {\n");
    std::printf("    \"eco\": \"%s\",\n", lgFanModeKey(coolEco));
    std::printf("    \"balanced\": \"%s\",\n", lgFanModeKey(coolBal));
    std::printf("    \"performance\": \"%s\"\n", lgFanModeKey(coolPerf));
    std::printf("  },\n");
    std::printf("  \"fanRpm\": %u,\n", st.fanRpm);
    std::printf("  \"fanTier\": %u,\n", st.fanTier);
    printJsonTempField("cpuPkgTempC", st.cpuPkgTempC, true);
    printJsonTempField("ecTmp1C", st.ecTmp1C, true);
    printJsonTempField("ecTmp2C", st.ecTmp2C, true);
    printJsonTempField("ecGtmpC", st.ecGtmpC, true);
    std::printf("  \"lastNotifyCode\": %u,\n", st.lastNotifyCode);
    std::printf("  \"lastNotifyHex\": \"0x%02X\",\n", st.lastNotifyCode);
    std::printf("  \"lastEventCode\": %u,\n", st.lastEventCode);
    std::printf("  \"lastEventHex\": \"0x%04X\",\n", st.lastEventCode);
    std::printf("  \"hotkeyCount\": %u,\n", st.hotkeyCount);
    std::printf("  \"changeSeq\": %u,\n", st.changeSeq);
    std::printf("  \"triggerSource\": %u,\n", st.triggerSource);
    std::printf("  \"triggerKey\": \"%s\",\n", lgFanTriggerKey(st.triggerSource));
    std::printf("  \"flagsRaw\": %u,\n", st.flags);
    std::printf("  \"flags\": {\n");
    std::printf("    \"tfn1Ready\": %s,\n", tfn1 ? "true" : "false");
    std::printf("    \"tfn2Ready\": %s,\n", tfn2 ? "true" : "false");
    std::printf("    \"lgecReady\": %s,\n", lgec ? "true" : "false");
    std::printf("    \"orepEnabled\": %s,\n", orep ? "true" : "false");
    std::printf("    \"vsmcRegistered\": %s,\n", vsmc ? "true" : "false");
    std::printf("    \"acPresent\": %s,\n", ac ? "true" : "false");
    std::printf("    \"lowApplied\": %s,\n", lowApp ? "true" : "false");
    std::printf("    \"raplMsrWritable\": %s,\n", msrWr ? "true" : "false");
    std::printf("    \"raplMmioWritable\": %s\n", mmioWr ? "true" : "false");
    std::printf("  }\n");
    std::printf("}\n");
}

void printStatusPretty(const LGGramFanStatus &st, const char *headerBanner = nullptr) {
    const AnsiPalette c = AnsiPalette::detect();
    const uint32_t displayCool = lgFanIsValidMode(st.actualMode) ? st.actualMode : st.desiredMode;
    const uint32_t displayPerf = lgFanIsValidPerfMode(st.perfMode) ? st.perfMode : kLGFanPerfBalanced;
    const bool synced = (st.desiredMode == st.actualMode);

    const bool tfn1   = (st.flags & kLGFanFlagTfn1Ready) != 0;
    const bool tfn2   = (st.flags & kLGFanFlagTfn2Ready) != 0;
    const bool lgec   = (st.flags & kLGFanFlagLgecReady) != 0;
    const bool orep   = (st.flags & kLGFanFlagOrepEnabled) != 0;
    const bool vsmc   = (st.flags & kLGFanFlagVsmcRegistered) != 0;
    const bool ac     = (st.flags & kLGFanFlagAcPresent) != 0;
    const bool lowApp = (st.flags & kLGFanFlagLowApplied) != 0;
    const bool msrWr  = (st.flags & kLGFanFlagRaplMsrWritable) != 0;
    const bool mmioWr = (st.flags & kLGFanFlagRaplMmioWritable) != 0;

    const uint32_t coolEco  = lgGramUnpackCoolingForPerf(st.coolingMapPacked, kLGFanPerfEco);
    const uint32_t coolBal  = lgGramUnpackCoolingForPerf(st.coolingMapPacked, kLGFanPerfBalanced);
    const uint32_t coolPerf = lgGramUnpackCoolingForPerf(st.coolingMapPacked, kLGFanPerfPerformance);
    const uint32_t pl2W     = lgGramUnpackPl2Watts(st.coolingMapPacked);
    const std::string pl1Str = formatWatts(st.pl1Milliwatts);

    if (headerBanner && headerBanner[0] != '\0') {
        std::printf("%s%s%s\n", c.bold, headerBanner, c.reset);
    } else {
        std::printf("%sLG gram 双维度性能与冷却状态%s %s(LGGramFan v%s, API v%u)%s\n",
                    c.bold, c.reset, c.dim, LGGRAM_FAN_VERSION_STR, st.version, c.reset);
    }
    std::printf("%s──────────────────────────────────────────────────────────────%s\n", c.dim, c.reset);

    if (st.version != LGGRAM_FAN_API_VERSION) {
        std::printf("%s[警告] 驱动 API 版本 (%u) 与 CLI (%u) 不一致%s\n",
                    c.yellow, st.version, LGGRAM_FAN_API_VERSION, c.reset);
    }

    // Performance mode + RAPL PL1/PL2 line
    std::printf("性能模式     : %s%s%s%s  ",
                c.bold, c.perfColor(displayPerf), lgFanPerfModeDisplayZhEn(displayPerf), c.reset);
    if (st.pl1Milliwatts > 0u || pl2W > 0u) {
        std::printf("%s[RAPL PL1=%s / PL2=%uW]%s  ", c.dim, pl1Str.c_str(), pl2W, c.reset);
    } else {
        std::printf("%s[RAPL N/A]%s  ", c.dim, c.reset);
    }
    std::printf("MSR %s%s%s / MMIO %s%s%s\n",
                msrWr ? c.green : c.yellow, msrWr ? "✓" : "只读", c.reset,
                mmioWr ? c.green : c.yellow, mmioWr ? "✓" : "只读", c.reset);

    // Current Cooling mode line
    std::printf("当前冷却模式 : %s%s%s%s  %s[DFAN=0x%02X]%s  ",
                c.bold, c.modeColor(displayCool),
                lgFanModeDisplayZhEn(displayCool), c.reset,
                c.dim, st.dfanRaw & 0xFFu, c.reset);
    if (synced) {
        std::printf("%s✓ 已同步%s\n", c.green, c.reset);
    } else {
        std::printf("%s! 不一致 (期望 %s / 实际 %s)%s\n",
                    c.yellow,
                    lgFanModeDisplayZhEn(st.desiredMode),
                    lgFanModeDisplayZhEn(st.actualMode),
                    c.reset);
    }

    // Per-Performance Cooling Map
    std::printf("冷却记忆映射 : %s节能 → %s%s  |  %s标准 → %s%s  |  %s高性能 → %s%s\n",
                (displayPerf == kLGFanPerfEco) ? c.bold : c.dim,
                lgFanModeShortZh(coolEco), c.reset,
                (displayPerf == kLGFanPerfBalanced) ? c.bold : c.dim,
                lgFanModeShortZh(coolBal), c.reset,
                (displayPerf == kLGFanPerfPerformance) ? c.bold : c.dim,
                lgFanModeShortZh(coolPerf), c.reset);

    // Fan speed line (Option A: EC 温控 when fanRpm == 0)
    if (st.fanRpm > 0u) {
        std::printf("风扇转速     : %s%u RPM%s  %s(档位 %u/4)%s\n",
                    c.bold, st.fanRpm, c.reset,
                    c.dim, st.fanTier, c.reset);
    } else {
        std::printf("风扇转速     : %sEC 温控%s  %s(固件无转速计读数)%s\n",
                    c.bold, c.reset, c.dim, c.reset);
    }

    // Temperatures
    std::string cpuStr  = formatTemp(st.cpuPkgTempC);
    std::string tmp1Str = formatTemp(st.ecTmp1C);
    std::string tmp2Str = formatTemp(st.ecTmp2C);
    std::string gtmpStr = formatTemp(st.ecGtmpC);
    std::printf("温度         : CPU 封装 %s%s%s  |  EC PCH VR (TMP1) %s%s%s\n",
                c.bold, cpuStr.c_str(), c.reset,
                c.bold, tmp1Str.c_str(), c.reset);
    std::printf("               EC 主板 (TMP2) %s%s%s  |  EC GTMP %s%s%s\n",
                c.bold, tmp2Str.c_str(), c.reset,
                c.bold, gtmpStr.c_str(), c.reset);

    std::printf("%s──────────────────────────────────────────────────────────────%s\n", c.dim, c.reset);

    // Driver status
    std::printf("驱动状态     : VirtualSMC %s%s%s  |  OREP (Fn+F1) %s%s%s\n",
                vsmc ? c.green : c.yellow, vsmc ? "已注册 ✓" : "未注册", c.reset,
                orep ? c.green : c.yellow, orep ? "已启用 ✓" : "未启用", c.reset);
    std::printf("               TFN1 %s%s%s / TFN2 %s%s%s / LGEC %s%s%s  |  无声停转 %s%s%s\n",
                tfn1 ? c.green : c.red, tfn1 ? "✓" : "✗", c.reset,
                tfn2 ? c.green : c.red, tfn2 ? "✓" : "✗", c.reset,
                lgec ? c.green : c.red, lgec ? "✓" : "✗", c.reset,
                lowApp ? c.green : c.dim, lowApp ? "已启用" : "未启用", c.reset);
    std::printf("电源与事件   : AC 电源 %s%s%s  |  快捷键计数 %s%u%s\n",
                ac ? c.cyan : c.yellow, ac ? "已接入 (AC)" : "电池 (DC)", c.reset,
                c.bold, st.hotkeyCount, c.reset);
    std::printf("               最近 ACPI 事件 Notify=0x%02X  _WED=0x%04X  |  来源 %s (#%u)\n",
                st.lastNotifyCode, st.lastEventCode,
                lgFanTriggerDisplayZhEn(st.triggerSource), st.changeSeq);
    std::printf("快捷键说明   : %sFn+F1 性能%s  |  %sFn+Shift+F1 冷却%s\n",
                c.cyan, c.reset, c.green, c.reset);
}

void printPerfChangedCompact(const LGGramFanStatus &st, bool isCycle) {
    const AnsiPalette c = AnsiPalette::detect();
    const uint32_t perf = lgFanIsValidPerfMode(st.perfMode) ? st.perfMode : kLGFanPerfBalanced;
    const uint32_t cool = lgFanIsValidMode(st.actualMode) ? st.actualMode : st.desiredMode;
    const uint32_t pl2W = lgGramUnpackPl2Watts(st.coolingMapPacked);
    const std::string pl1Str = formatWatts(st.pl1Milliwatts);
    const std::string fanSeg = lgFanFormatHudFanSegment(st.fanRpm);

    std::printf("%s%s✓ 性能模式已%s: %s%s  %s[PL1=%s / PL2=%uW]%s\n",
                c.bold, c.perfColor(perf),
                isCycle ? "循环切换至" : "切换至",
                lgFanPerfModeDisplayZhEn(perf),
                c.reset,
                c.dim, pl1Str.c_str(), pl2W, c.reset);
    std::printf("  自动恢复冷却: %s%s%s [DFAN=0x%02X]  |  %s  |  CPU: %s  |  机身(TMP1): %s\n",
                c.modeColor(cool), lgFanModeDisplayZhEn(cool), c.reset,
                st.dfanRaw & 0xFFu,
                fanSeg.c_str(),
                formatTemp(st.cpuPkgTempC).c_str(),
                formatTemp(st.ecTmp1C).c_str());
}

void printCoolingChangedCompact(const LGGramFanStatus &st, bool isCycle, bool isExplicitFor, uint32_t forPerf) {
    const AnsiPalette c = AnsiPalette::detect();
    const uint32_t displayCool = lgFanIsValidMode(st.actualMode) ? st.actualMode : st.desiredMode;
    const uint32_t activePerf  = lgFanIsValidPerfMode(st.perfMode) ? st.perfMode : kLGFanPerfBalanced;
    const uint32_t targetPerf  = isExplicitFor ? forPerf : activePerf;
    const uint32_t mappedCool  = lgGramUnpackCoolingForPerf(st.coolingMapPacked, targetPerf);
    const bool synced = (st.desiredMode == st.actualMode);

    if (isExplicitFor) {
        std::printf("%s%s✓ 已为「%s」绑定冷却档: %s%s%s\n",
                    c.bold, c.modeColor(mappedCool),
                    lgFanPerfModeShortZh(targetPerf),
                    lgFanModeDisplayZhEn(mappedCool),
                    c.reset,
                    (targetPerf == activePerf) ? " (已立即应用并持久化)" : " (已持久化，切换至该性能档时生效)");
        const uint32_t coolEco  = lgGramUnpackCoolingForPerf(st.coolingMapPacked, kLGFanPerfEco);
        const uint32_t coolBal  = lgGramUnpackCoolingForPerf(st.coolingMapPacked, kLGFanPerfBalanced);
        const uint32_t coolPerf = lgGramUnpackCoolingForPerf(st.coolingMapPacked, kLGFanPerfPerformance);
        std::printf("  冷却记忆映射: 节能 → %s  |  标准 → %s  |  高性能 → %s\n",
                    lgFanModeShortZh(coolEco), lgFanModeShortZh(coolBal), lgFanModeShortZh(coolPerf));
    } else {
        std::printf("%s%s✓ 冷却模式已%s: %s%s  %s[DFAN=0x%02X]%s%s  (已为「%s」记住)\n",
                    c.bold, c.modeColor(displayCool),
                    isCycle ? "循环切换至" : "切换至",
                    lgFanModeDisplayZhEn(displayCool),
                    c.reset,
                    c.dim, st.dfanRaw & 0xFFu, c.reset,
                    synced ? "" : " (同步中)",
                    lgFanPerfModeShortZh(activePerf));
    }

    if (st.fanRpm > 0u) {
        std::printf("  风扇: %u RPM (档位 %u/4)  |  CPU 封装: %s  |  EC PCH VR (TMP1): %s  |  EC 主板 (TMP2): %s\n",
                    st.fanRpm,
                    st.fanTier,
                    formatTemp(st.cpuPkgTempC).c_str(),
                    formatTemp(st.ecTmp1C).c_str(),
                    formatTemp(st.ecTmp2C).c_str());
    } else {
        std::printf("  风扇: EC 温控  |  CPU 封装: %s  |  EC PCH VR (TMP1): %s  |  EC 主板 (TMP2): %s\n",
                    formatTemp(st.cpuPkgTempC).c_str(),
                    formatTemp(st.ecTmp1C).c_str(),
                    formatTemp(st.ecTmp2C).c_str());
    }
}

void printRaplJsonEntry(const char *name, uint64_t raw, uint32_t shift, bool trailingComma) {
    LGGramRaplDecoded dec = lgFanDecodeRaplReg(raw, shift);
    std::printf("    \"%s\": {\"rawHex\": \"0x%016llX\", \"pl1Watts\": %.3f, \"pl1Enabled\": %s, \"pl1Clamped\": %s, \"pl2Watts\": %.3f, \"pl2Enabled\": %s, \"pl2Clamped\": %s, \"locked\": %s}%s\n",
                name,
                static_cast<unsigned long long>(raw),
                dec.pl1Watts,
                dec.pl1Enabled ? "true" : "false",
                dec.pl1Clamped ? "true" : "false",
                dec.pl2Watts,
                dec.pl2Enabled ? "true" : "false",
                dec.pl2Clamped ? "true" : "false",
                dec.locked ? "true" : "false",
                trailingComma ? "," : "");
}

void printDiagJson(const LGGramFanDiag &d) {
    const bool fnlk = lgFanDecodeFnlkBit(d.ec73Fnlk);
    const bool dptf = lgFanDecodeDptfBit(d.ecAADptf);
    const uint16_t cfspLe = lgFanDecodeU16Le(d.ecAECfsh, d.ecAFCfsp);
    const uint16_t cfspBe = lgFanDecodeU16Be(d.ecAECfsh, d.ecAFCfsp);
    const uint16_t fspdLe = lgFanDecodeU16Le(d.ecB4FspdLo, d.ecB5FspdHi);
    const uint16_t fspdBe = lgFanDecodeU16Be(d.ecB4FspdLo, d.ecB5FspdHi);
    const std::string offHex = formatOffsetHex(d.rpmCustomOffset);

    std::printf("{\n");
    std::printf("  \"ok\": true,\n");
    std::printf("  \"apiVersion\": %u,\n", d.version);
    std::printf("  \"fst\": {\n");
    std::printf("    \"kr\": %d,\n", d.fstKr);
    std::printf("    \"krHex\": \"0x%08X\",\n", static_cast<unsigned int>(d.fstKr));
    std::printf("    \"rawRpm\": %u,\n", d.fstRawRpm);
    std::printf("    \"rawTier\": %u\n", d.fstRawTier);
    std::printf("  },\n");
    std::printf("  \"rpmSource\": {\n");
    std::printf("    \"config\": %u,\n", d.rpmSourceConfig);
    std::printf("    \"configKey\": \"%s\",\n", lgFanRpmSourceKey(d.rpmSourceConfig));
    std::printf("    \"active\": %u,\n", d.rpmSourceActive);
    std::printf("    \"activeKey\": \"%s\",\n", lgFanActiveRpmKindKey(d.rpmSourceActive));
    std::printf("    \"customOffset\": %u,\n", d.rpmCustomOffset);
    std::printf("    \"customOffsetHex\": \"%s\"\n", offHex.c_str());
    std::printf("  },\n");
    std::printf("  \"bootEnforceCount\": %u,\n", d.bootEnforceCount);
    std::printf("  \"anyNotifyCount\": %u,\n", d.anyNotifyCount);
    std::printf("  \"lastRawNotifyCode\": %u,\n", d.lastRawNotifyCode);
    std::printf("  \"lastRawNotifyHex\": \"0x%02X\",\n", d.lastRawNotifyCode);
    std::printf("  \"ec\": {\n");
    std::printf("    \"ec73Fnlk\": %u,\n", d.ec73Fnlk);
    std::printf("    \"fnlkBit\": %u,\n", fnlk ? 1u : 0u);
    std::printf("    \"ecAADptf\": %u,\n", d.ecAADptf);
    std::printf("    \"dptfBit\": %u,\n", dptf ? 1u : 0u);
    std::printf("    \"ecAECfsh\": %u,\n", d.ecAECfsh);
    std::printf("    \"ecAFCfsp\": %u,\n", d.ecAFCfsp);
    std::printf("    \"cfspLe\": %u,\n", cfspLe);
    std::printf("    \"cfspBe\": %u,\n", cfspBe);
    std::printf("    \"ecB4FspdLo\": %u,\n", d.ecB4FspdLo);
    std::printf("    \"ecB5FspdHi\": %u,\n", d.ecB5FspdHi);
    std::printf("    \"fspdLe\": %u,\n", fspdLe);
    std::printf("    \"fspdBe\": %u,\n", fspdBe);
    std::printf("    \"ecC2Fmod\": %u,\n", d.ecC2Fmod);
    std::printf("    \"ecCARpm2\": %u,\n", d.ecCARpm2);
    std::printf("    \"ecCBFrpm\": %u,\n", d.ecCBFrpm);
    std::printf("    \"frpmX100\": %u,\n", static_cast<unsigned int>(d.ecCBFrpm) * 100u);
    std::printf("    \"ecCETmod\": %u,\n", d.ecCETmod);
    std::printf("    \"ecE4Fnkn\": %u,\n", d.ecE4Fnkn);
    std::printf("    \"ecE7Fnst\": %u\n", d.ecE7Fnst);
    std::printf("  },\n");
    std::printf("  \"rapl\": {\n");
    std::printf("    \"powerUnitShift\": %u,\n", d.raplPowerUnitShift);
    std::printf("    \"raplFlags\": %u,\n", d.raplFlags);
    std::printf("    \"flags\": {\n");
    std::printf("      \"msrReadable\": %s,\n", (d.raplFlags & kLGFanRaplMsrReadable) ? "true" : "false");
    std::printf("      \"msrLocked\": %s,\n", (d.raplFlags & kLGFanRaplMsrLocked) ? "true" : "false");
    std::printf("      \"mmioReadable\": %s,\n", (d.raplFlags & kLGFanRaplMmioReadable) ? "true" : "false");
    std::printf("      \"mmioLocked\": %s,\n", (d.raplFlags & kLGFanRaplMmioLocked) ? "true" : "false");
    std::printf("      \"mcFound\": %s\n", (d.raplFlags & kLGFanRaplMcFound) ? "true" : "false");
    std::printf("    },\n");
    std::printf("    \"mchbarPhysLo\": %u,\n", d.mchbarPhysLo);
    std::printf("    \"mchbarPhysLoHex\": \"0x%08X\",\n", d.mchbarPhysLo);
    printRaplJsonEntry("msr610Boot", d.msr610Boot, d.raplPowerUnitShift, true);
    printRaplJsonEntry("msr610Current", d.msr610Current, d.raplPowerUnitShift, true);
    printRaplJsonEntry("mmio59A0Boot", d.mmio59A0Boot, d.raplPowerUnitShift, true);
    printRaplJsonEntry("mmio59A0Current", d.mmio59A0Current, d.raplPowerUnitShift, false);
    std::printf("  }\n");
    std::printf("}\n");
}

void printRaplPrettyLine(const char *label, uint64_t raw, uint32_t shift, const AnsiPalette &c) {
    LGGramRaplDecoded dec = lgFanDecodeRaplReg(raw, shift);
    std::printf("  %-15s : 0x%016llX  |  PL1 %s%5.2fW%s (EN=%u CLMP=%u)  PL2 %s%5.2fW%s (EN=%u CLMP=%u)  LOCK=%s%u%s\n",
                label,
                static_cast<unsigned long long>(raw),
                c.bold, dec.pl1Watts, c.reset,
                dec.pl1Enabled ? 1u : 0u,
                dec.pl1Clamped ? 1u : 0u,
                c.bold, dec.pl2Watts, c.reset,
                dec.pl2Enabled ? 1u : 0u,
                dec.pl2Clamped ? 1u : 0u,
                dec.locked ? c.red : c.green,
                dec.locked ? 1u : 0u,
                c.reset);
}

void printDiagPretty(const LGGramFanDiag &d) {
    const AnsiPalette c = AnsiPalette::detect();
    const bool fnlk = lgFanDecodeFnlkBit(d.ec73Fnlk);
    const bool dptf = lgFanDecodeDptfBit(d.ecAADptf);
    const uint16_t cfspLe = lgFanDecodeU16Le(d.ecAECfsh, d.ecAFCfsp);
    const uint16_t cfspBe = lgFanDecodeU16Be(d.ecAECfsh, d.ecAFCfsp);
    const uint16_t fspdLe = lgFanDecodeU16Le(d.ecB4FspdLo, d.ecB5FspdHi);
    const uint16_t fspdBe = lgFanDecodeU16Be(d.ecB4FspdLo, d.ecB5FspdHi);
    const std::string offHex = formatOffsetHex(d.rpmCustomOffset);
    const uint32_t safeShift = (d.raplPowerUnitShift <= 15u) ? d.raplPowerUnitShift : 3u;

    std::printf("%sLG gram 驱动诊断、RAPL 与 EC 寄存器快照%s %s(LGGramFan v%s, API v%u)%s\n",
                c.bold, c.reset, c.dim, LGGRAM_FAN_VERSION_STR, d.version, c.reset);
    std::printf("%s────────────────────────────────────────────────────────────────────────────%s\n", c.dim, c.reset);

    if (d.version != LGGRAM_FAN_API_VERSION) {
        std::printf("%s[警告] 驱动 API 版本 (%u) 与 CLI (%u) 不一致%s\n",
                    c.yellow, d.version, LGGRAM_FAN_API_VERSION, c.reset);
    }

    std::printf("TFN1._FST    : kr=%s0x%08X%s (%s)  |  rawRpm=%s%u%s  |  rawTier=%s%u%s\n",
                (d.fstKr == KERN_SUCCESS) ? c.green : c.yellow,
                static_cast<unsigned int>(d.fstKr), c.reset,
                mach_error_string(d.fstKr),
                c.bold, d.fstRawRpm, c.reset,
                c.bold, d.fstRawTier, c.reset);

    std::printf("RPM 来源配置 : %s%s%s  %s(customOffset=%s)%s\n",
                c.bold, lgFanRpmSourceDisplayZhEn(d.rpmSourceConfig), c.reset,
                c.dim, offHex.c_str(), c.reset);
    std::printf("RPM 当前生效 : %s%s%s\n",
                (d.rpmSourceActive != kLGFanRpmActiveNone) ? c.green : c.yellow,
                lgFanActiveRpmKindDisplayZhEn(d.rpmSourceActive), c.reset);

    std::printf("保护与事件   : Boot/Wake Enforce Count = %s%u%s  |  XINI Any-Notify = %s%u%s  |  Last Raw Notify = %s0x%02X%s\n",
                c.bold, d.bootEnforceCount, c.reset,
                c.bold, d.anyNotifyCount, c.reset,
                c.bold, d.lastRawNotifyCode, c.reset);

    std::printf("%s────────────────────────────────────────────────────────────────────────────%s\n", c.dim, c.reset);
    std::printf("%sIntel RAPL 功耗限制诊断 (MSR 0x610 & MCHBAR+0x59A0):%s\n", c.bold, c.reset);
    std::printf("  PowerUnitShift  : %u (1/%u W)  |  MCHBAR Lo: 0x%08X  |  Flags: 0x%02X\n",
                d.raplPowerUnitShift,
                1u << safeShift,
                d.mchbarPhysLo,
                d.raplFlags);
    std::printf("  RAPL 状态标志   : MCFound=%u  MSR_RD=%u  MSR_LOCK=%u  MMIO_RD=%u  MMIO_LOCK=%u\n",
                (d.raplFlags & kLGFanRaplMcFound) ? 1u : 0u,
                (d.raplFlags & kLGFanRaplMsrReadable) ? 1u : 0u,
                (d.raplFlags & kLGFanRaplMsrLocked) ? 1u : 0u,
                (d.raplFlags & kLGFanRaplMmioReadable) ? 1u : 0u,
                (d.raplFlags & kLGFanRaplMmioLocked) ? 1u : 0u);
    printRaplPrettyLine("MSR 0x610 Boot", d.msr610Boot, d.raplPowerUnitShift, c);
    printRaplPrettyLine("MSR 0x610 Curr", d.msr610Current, d.raplPowerUnitShift, c);
    printRaplPrettyLine("MMIO 59A0 Boot", d.mmio59A0Boot, d.raplPowerUnitShift, c);
    printRaplPrettyLine("MMIO 59A0 Curr", d.mmio59A0Current, d.raplPowerUnitShift, c);

    std::printf("%s────────────────────────────────────────────────────────────────────────────%s\n", c.dim, c.reset);
    std::printf("%sEC 关键寄存器快照 (Annotated EC Bytes):%s\n", c.bold, c.reset);
    std::printf("  0x73 (FNLK)      : FNLK=%s%u%s (%s)  raw=0x%02X\n",
                fnlk ? c.cyan : c.dim, fnlk ? 1u : 0u, c.reset,
                fnlk ? "Fn-Lock ON -> Fn+F1 发 kVK_F1" : "Fn-Lock OFF",
                d.ec73Fnlk);
    std::printf("  0xAA (DPTF)      : DPTF=%s%u%s  raw=0x%02X\n",
                dptf ? c.green : c.dim, dptf ? 1u : 0u, c.reset,
                d.ecAADptf);
    std::printf("  0xAE/0xAF (CFSP) : CFSH=0x%02X  CFSP=0x%02X  |  LE=%u  BE=%u\n",
                d.ecAECfsh, d.ecAFCfsp, cfspLe, cfspBe);
    std::printf("  0xB4/0xB5 (FSPD) : lo=0x%02X    hi=0x%02X    |  LE=%s%u%s  BE=%u\n",
                d.ecB4FspdLo, d.ecB5FspdHi, c.bold, fspdLe, c.reset, fspdBe);
    std::printf("  0xC2 (FMOD)      : 0x%02X  (%u)\n", d.ecC2Fmod, d.ecC2Fmod);
    std::printf("  0xCA (RPM2)      : 0x%02X  (%u, x100=%u)\n",
                d.ecCARpm2, d.ecCARpm2, static_cast<unsigned int>(d.ecCARpm2) * 100u);
    std::printf("  0xCB (FRPM)      : 0x%02X  (%u, x100=%s%u%s)\n",
                d.ecCBFrpm, d.ecCBFrpm, c.bold, static_cast<unsigned int>(d.ecCBFrpm) * 100u, c.reset);
    std::printf("  0xCE (TMOD)      : 0x%02X  (%u)\n", d.ecCETmod, d.ecCETmod);
    std::printf("  0xE4 (FNKN)      : 0x%02X  (%u)\n", d.ecE4Fnkn, d.ecE4Fnkn);
    std::printf("  0xE7 (FNST)      : 0x%02X  (%u)\n", d.ecE7Fnst, d.ecE7Fnst);
}

void printEcDumpJson(uint32_t startOffset, const uint8_t buf[256], bool isExt) {
    std::printf("{\n");
    std::printf("  \"ok\": true,\n");
    std::printf("  \"bank\": \"%s\",\n", isExt ? "ext" : "base");
    std::printf("  \"startOffset\": %u,\n", startOffset);
    std::printf("  \"startOffsetHex\": \"0x%03X\",\n", startOffset);
    std::printf("  \"length\": 256,\n");
    std::printf("  \"bytes\": [");
    for (int i = 0; i < 256; ++i) {
        if (i % 16 == 0) {
            std::printf("\n    ");
        }
        std::printf("%3u%s", static_cast<unsigned int>(buf[i]), (i == 255) ? "" : ", ");
    }
    std::printf("\n  ],\n");

    std::printf("  \"hexRows\": [\n");
    for (int row = 0; row < 16; ++row) {
        uint32_t rowAddr = startOffset + static_cast<uint32_t>(row * 16);
        std::printf("    \"%03X:", rowAddr);
        for (int col = 0; col < 16; ++col) {
            std::printf(" %02X", buf[row * 16 + col]);
        }
        std::printf("\"%s\n", (row == 15) ? "" : ",");
    }
    std::printf("  ]");

    if (!isExt) {
        const uint8_t ec73 = buf[0x73];
        const uint8_t ec80 = buf[0x80];
        const uint8_t ecAA = buf[0xAA];
        const uint8_t ecAE = buf[0xAE];
        const uint8_t ecAF = buf[0xAF];
        const uint8_t ecB4 = buf[0xB4];
        const uint8_t ecB5 = buf[0xB5];
        const uint8_t ecC2 = buf[0xC2];
        const uint8_t ecC8 = buf[0xC8];
        const uint8_t ecC9 = buf[0xC9];
        const uint8_t ecCA = buf[0xCA];
        const uint8_t ecCB = buf[0xCB];
        const uint8_t ecCE = buf[0xCE];
        const uint8_t ecCF = buf[0xCF];
        const uint8_t ecE4 = buf[0xE4];
        const uint8_t ecE7 = buf[0xE7];

        std::printf(",\n  \"highlights\": {\n");
        std::printf("    \"0x73_FNLK\": {\"raw\": %u, \"fnlkBit\": %u},\n", ec73, lgFanDecodeFnlkBit(ec73) ? 1u : 0u);
        std::printf("    \"0x80_ACP\": {\"raw\": %u, \"acPresent\": %s},\n", ec80, (ec80 & 0x01u) ? "true" : "false");
        std::printf("    \"0xAA_DPTF\": {\"raw\": %u, \"dptfBit\": %u},\n", ecAA, lgFanDecodeDptfBit(ecAA) ? 1u : 0u);
        std::printf("    \"0xAE_0xAF_CFSH_CFSP\": {\"cfsh\": %u, \"cfsp\": %u, \"le\": %u, \"be\": %u},\n",
                    ecAE, ecAF, lgFanDecodeU16Le(ecAE, ecAF), lgFanDecodeU16Be(ecAE, ecAF));
        std::printf("    \"0xB4_0xB5_FSPD\": {\"lo\": %u, \"hi\": %u, \"le\": %u, \"be\": %u},\n",
                    ecB4, ecB5, lgFanDecodeU16Le(ecB4, ecB5), lgFanDecodeU16Be(ecB4, ecB5));
        std::printf("    \"0xC2_FMOD\": %u,\n", ecC2);
        std::printf("    \"0xC8_TMP1_C\": %u,\n", ecC8);
        std::printf("    \"0xC9_TMP2_C\": %u,\n", ecC9);
        std::printf("    \"0xCA_RPM2\": {\"raw\": %u, \"x100\": %u},\n", ecCA, static_cast<unsigned int>(ecCA) * 100u);
        std::printf("    \"0xCB_FRPM\": {\"raw\": %u, \"x100\": %u},\n", ecCB, static_cast<unsigned int>(ecCB) * 100u);
        std::printf("    \"0xCE_TMOD\": %u,\n", ecCE);
        std::printf("    \"0xCF_DFAN\": {\"raw\": %u, \"acMode\": \"%s\", \"dcMode\": \"%s\"},\n",
                    ecCF,
                    lgFanModeKey(lgGramFanDfanToMode(ecCF, true)),
                    lgFanModeKey(lgGramFanDfanToMode(ecCF, false)));
        std::printf("    \"0xE4_FNKN\": %u,\n", ecE4);
        std::printf("    \"0xE7_FNST\": %u\n", ecE7);
        std::printf("  }\n");
    } else {
        std::printf("\n");
    }
    std::printf("}\n");
}

void printEcDumpPretty(uint32_t startOffset, const uint8_t buf[256], bool isExt) {
    const AnsiPalette c = AnsiPalette::detect();
    std::printf("%sLG gram EC 只读寄存器转储%s %s(0x%03X..0x%03X, 256 bytes, %s bank)%s\n",
                c.bold, c.reset, c.dim, startOffset, startOffset + 0xFFu,
                isExt ? "extended" : "base", c.reset);
    std::printf("%s─────────────────────────────────────────────────────────────────────────%s\n", c.dim, c.reset);

    if (isExt) {
        std::printf("%s      00 01 02 03 04 05 06 07  08 09 0A 0B 0C 0D 0E 0F  ASCII%s\n", c.dim, c.reset);
    } else {
        std::printf("%s     00 01 02 03 04 05 06 07  08 09 0A 0B 0C 0D 0E 0F  ASCII%s\n", c.dim, c.reset);
    }

    for (int row = 0; row < 16; ++row) {
        uint32_t rowAddr = startOffset + static_cast<uint32_t>(row * 16);
        if (isExt) {
            std::printf("%s%03X:%s ", c.cyan, rowAddr, c.reset);
        } else {
            std::printf("%s%02X:%s ", c.cyan, rowAddr, c.reset);
        }

        for (int col = 0; col < 16; ++col) {
            if (col == 8) {
                std::printf(" ");
            }
            uint8_t b = buf[row * 16 + col];
            if (b == 0x00) {
                std::printf(" %s00%s", c.dim, c.reset);
            } else {
                std::printf(" %02X", b);
            }
        }

        std::printf("  %s|", c.dim);
        for (int col = 0; col < 16; ++col) {
            uint8_t b = buf[row * 16 + col];
            char ch = (b >= 0x20 && b <= 0x7E) ? static_cast<char>(b) : '.';
            std::printf("%c", ch);
        }
        std::printf("|%s\n", c.reset);
    }

    std::printf("%s─────────────────────────────────────────────────────────────────────────%s\n", c.dim, c.reset);

    if (!isExt) {
        const uint8_t ec73 = buf[0x73];
        const uint8_t ec80 = buf[0x80];
        const uint8_t ecAA = buf[0xAA];
        const uint8_t ecAE = buf[0xAE];
        const uint8_t ecAF = buf[0xAF];
        const uint8_t ecB4 = buf[0xB4];
        const uint8_t ecB5 = buf[0xB5];
        const uint8_t ecC2 = buf[0xC2];
        const uint8_t ecC8 = buf[0xC8];
        const uint8_t ecC9 = buf[0xC9];
        const uint8_t ecCA = buf[0xCA];
        const uint8_t ecCB = buf[0xCB];
        const uint8_t ecCE = buf[0xCE];
        const uint8_t ecCF = buf[0xCF];
        const uint8_t ecE4 = buf[0xE4];
        const uint8_t ecE7 = buf[0xE7];

        const bool fnlk = lgFanDecodeFnlkBit(ec73);
        const bool acp  = (ec80 & 0x01u) != 0;
        const bool dptf = lgFanDecodeDptfBit(ecAA);

        std::printf("%s重点风扇 / 温控 / 快捷键寄存器解析:%s\n", c.bold, c.reset);
        std::printf("  0x73 FNLK       : 0x%02X  (bit2 FNLK=%s%u%s -> Fn-Lock %s)\n",
                    ec73, fnlk ? c.cyan : c.dim, fnlk ? 1u : 0u, c.reset, fnlk ? "ON" : "OFF");
        std::printf("  0x80 ACP        : 0x%02X  (bit0=%u -> %s)\n",
                    ec80, acp ? 1u : 0u, acp ? "AC 已接入" : "电池 DC");
        std::printf("  0xAA DPTF       : 0x%02X  (bit0 DPTF=%u)\n", ecAA, dptf ? 1u : 0u);
        std::printf("  0xAE..0xAF CFSP : CFSH=0x%02X  CFSP=0x%02X  (LE=%u, BE=%u)\n",
                    ecAE, ecAF, lgFanDecodeU16Le(ecAE, ecAF), lgFanDecodeU16Be(ecAE, ecAF));
        std::printf("  0xB4..0xB5 FSPD : lo=0x%02X    hi=0x%02X    (LE=%s%u%s, BE=%u)\n",
                    ecB4, ecB5, c.bold, lgFanDecodeU16Le(ecB4, ecB5), c.reset, lgFanDecodeU16Be(ecB4, ecB5));
        std::printf("  0xC2 FMOD       : 0x%02X  (%u)\n", ecC2, ecC2);
        std::printf("  0xC8 TMP1       : 0x%02X  (%u°C PCH VR)   |  0xC9 TMP2 : 0x%02X (%u°C 主板)\n",
                    ecC8, ecC8, ecC9, ecC9);
        std::printf("  0xCA RPM2       : 0x%02X  (%u, x100=%u)   |  0xCB FRPM : 0x%02X (%u, x100=%s%u%s)\n",
                    ecCA, ecCA, static_cast<unsigned int>(ecCA) * 100u,
                    ecCB, ecCB, c.bold, static_cast<unsigned int>(ecCB) * 100u, c.reset);
        std::printf("  0xCE TMOD       : 0x%02X  (%u)\n", ecCE, ecCE);
        std::printf("  0xCF DFAN       : 0x%02X  (AC=%s / DC=%s)\n",
                    ecCF,
                    lgFanModeDisplayZhEn(lgGramFanDfanToMode(ecCF, true)),
                    lgFanModeDisplayZhEn(lgGramFanDfanToMode(ecCF, false)));
        std::printf("  0xE4 FNKN       : 0x%02X  (%u)            |  0xE7 FNST : 0x%02X (%u)\n",
                    ecE4, ecE4, ecE7, ecE7);
    } else {
        int nonZero = 0;
        std::printf("%s扩展区非零偏移汇总 (0x100..0x1FF):%s ", c.bold, c.reset);
        for (int i = 0; i < 256; ++i) {
            if (buf[i] != 0) {
                if (nonZero % 6 == 0) {
                    std::printf("\n  ");
                }
                std::printf("0x%03X=0x%02X(%3u)  ", startOffset + static_cast<uint32_t>(i), buf[i], buf[i]);
                ++nonZero;
            }
        }
        if (nonZero == 0) {
            std::printf("(全零 / all zero)\n");
        } else {
            std::printf("\n  共 %d 个非零字节。\n", nonZero);
        }
    }
}

void printRpmSourceUpdated(uint32_t cfgSource, uint32_t cfgOffset,
                           const LGGramFanStatus &st,
                           bool hasDiag, const LGGramFanDiag &diag,
                           bool jsonOutput) {
    const std::string offHex = formatOffsetHex(cfgOffset);
    if (jsonOutput) {
        std::printf("{\n");
        std::printf("  \"ok\": true,\n");
        std::printf("  \"configuredSource\": %u,\n", cfgSource);
        std::printf("  \"configuredSourceKey\": \"%s\",\n", lgFanRpmSourceKey(cfgSource));
        std::printf("  \"configuredOffset\": %u,\n", cfgOffset);
        std::printf("  \"configuredOffsetHex\": \"%s\",\n", offHex.c_str());
        if (hasDiag) {
            std::printf("  \"activeSource\": %u,\n", diag.rpmSourceActive);
            std::printf("  \"activeSourceKey\": \"%s\",\n", lgFanActiveRpmKindKey(diag.rpmSourceActive));
        } else {
            std::printf("  \"activeSource\": null,\n");
            std::printf("  \"activeSourceKey\": null,\n");
        }
        std::printf("  \"fanRpm\": %u,\n", st.fanRpm);
        std::printf("  \"fanTier\": %u,\n", st.fanTier);
        std::printf("  \"actualMode\": %u,\n", st.actualMode);
        std::printf("  \"actualModeKey\": \"%s\",\n", lgFanModeKey(st.actualMode));
        std::printf("  \"dfanHex\": \"0x%02X\",\n", st.dfanRaw & 0xFFu);
        printJsonTempField("cpuPkgTempC", st.cpuPkgTempC, true);
        printJsonTempField("ecTmp1C", st.ecTmp1C, true);
        printJsonTempField("ecTmp2C", st.ecTmp2C, false);
        std::printf("}\n");
        return;
    }

    const AnsiPalette c = AnsiPalette::detect();
    std::printf("%s%s✓ RPM 采集来源已更新:%s %s%s%s",
                c.bold, c.green, c.reset,
                c.bold, lgFanRpmSourceDisplayZhEn(cfgSource), c.reset);
    if (cfgSource != kLGFanRpmSourceAuto && cfgSource != kLGFanRpmSourceFst) {
        std::printf("  %s[EC offset=%s]%s", c.dim, offHex.c_str(), c.reset);
    }
    std::printf("\n");
    if (hasDiag) {
        std::printf("  当前生效来源: %s\n", lgFanActiveRpmKindDisplayZhEn(diag.rpmSourceActive));
    }
    const std::string fanSeg = lgFanFormatHudFanSegment(st.fanRpm);
    std::printf("  实时风扇状态: %s%s%s (档位 %u/4)  |  当前模式: %s [DFAN=0x%02X]\n",
                c.bold, fanSeg.c_str(), c.reset, st.fanTier,
                lgFanModeDisplayZhEn(lgFanIsValidMode(st.actualMode) ? st.actualMode : st.desiredMode),
                st.dfanRaw & 0xFFu);
    std::printf("  当前温度    : CPU 封装 %s  |  EC PCH VR (TMP1) %s  |  EC 主板 (TMP2) %s\n",
                formatTemp(st.cpuPkgTempC).c_str(),
                formatTemp(st.ecTmp1C).c_str(),
                formatTemp(st.ecTmp2C).c_str());
}

bool readF1HotkeyPref(uint32_t &outMode, bool &outIsExplicit) {
    outMode = kLGFanF1ModeAuto;
    outIsExplicit = false;

    CFStringRef domain = CFStringCreateWithCString(kCFAllocatorDefault, kLGFanHudPrefsDomain, kCFStringEncodingUTF8);
    CFStringRef key    = CFStringCreateWithCString(kCFAllocatorDefault, kLGFanPrefKeyF1HotkeyMode, kCFStringEncodingUTF8);
    if (!domain || !key) {
        if (domain) CFRelease(domain);
        if (key) CFRelease(key);
        return false;
    }

    CFPreferencesAppSynchronize(domain);
    CFPropertyListRef val = CFPreferencesCopyAppValue(key, domain);
    if (val) {
        if (CFGetTypeID(val) == CFStringGetTypeID()) {
            char buf[64] = {};
            if (CFStringGetCString(static_cast<CFStringRef>(val), buf, sizeof(buf), kCFStringEncodingUTF8)) {
                uint32_t parsed = kLGFanF1ModeAuto;
                if (lgFanParseF1HotkeyMode(buf, parsed)) {
                    outMode = parsed;
                    outIsExplicit = true;
                }
            }
        }
        CFRelease(val);
    }

    CFRelease(key);
    CFRelease(domain);
    return true;
}

bool writeF1HotkeyPrefAndNotify(uint32_t mode) {
    CFStringRef domain = CFStringCreateWithCString(kCFAllocatorDefault, kLGFanHudPrefsDomain, kCFStringEncodingUTF8);
    CFStringRef key    = CFStringCreateWithCString(kCFAllocatorDefault, kLGFanPrefKeyF1HotkeyMode, kCFStringEncodingUTF8);
    CFStringRef valStr = CFStringCreateWithCString(kCFAllocatorDefault, lgFanF1HotkeyModeKey(mode), kCFStringEncodingUTF8);

    if (!domain || !key || !valStr) {
        if (domain) CFRelease(domain);
        if (key) CFRelease(key);
        if (valStr) CFRelease(valStr);
        return false;
    }

    CFPreferencesSetAppValue(key, valStr, domain);
    Boolean synced = CFPreferencesAppSynchronize(domain);
    postReloadPrefsNotification();

    CFRelease(valStr);
    CFRelease(key);
    CFRelease(domain);
    return synced != false;
}

int runHotkeyF1(const LGFanCliCommand &cmd) {
    bool wrote = false;
    bool notified = false;
    if (cmd.hotkeyF1Write) {
        if (!writeF1HotkeyPrefAndNotify(cmd.hotkeyF1Mode)) {
            if (cmd.jsonOutput) {
                std::printf("{\"ok\": false, \"error\": \"prefs_sync_failed\"}\n");
            } else {
                std::fprintf(stderr, "错误: 写入 CFPreferences (%s / %s) 失败。\n",
                             kLGFanHudPrefsDomain, kLGFanPrefKeyF1HotkeyMode);
            }
            return 1;
        }
        wrote = true;
        notified = true;
    }

    uint32_t prefMode = kLGFanF1ModeAuto;
    bool isExplicit = false;
    readF1HotkeyPref(prefMode, isExplicit);

    bool driverConnected = false;
    bool hasDiag = false;
    uint8_t ec73Fnlk = 0;
    {
        LGFanClient client;
        if (client.open() == LGFanClient::OpenResult::Ok) {
            driverConnected = true;
            LGGramFanDiag diag{};
            if (client.getDiag(diag) == KERN_SUCCESS) {
                hasDiag = true;
                ec73Fnlk = diag.ec73Fnlk;
            }
        }
    }

    const bool fnlkOn = hasDiag && lgFanDecodeFnlkBit(ec73Fnlk);
    const bool expectedArmed = lgFanShouldRegisterF1Hotkey(prefMode, driverConnected, hasDiag, ec73Fnlk);

    if (cmd.jsonOutput) {
        std::printf("{\n");
        std::printf("  \"ok\": true,\n");
        std::printf("  \"domain\": \"%s\",\n", kLGFanHudPrefsDomain);
        std::printf("  \"key\": \"%s\",\n", kLGFanPrefKeyF1HotkeyMode);
        std::printf("  \"mode\": \"%s\",\n", lgFanF1HotkeyModeKey(prefMode));
        std::printf("  \"explicit\": %s,\n", isExplicit ? "true" : "false");
        std::printf("  \"updated\": %s,\n", wrote ? "true" : "false");
        std::printf("  \"reloadNotified\": %s,\n", notified ? "true" : "false");
        std::printf("  \"driverConnected\": %s,\n", driverConnected ? "true" : "false");
        if (hasDiag) {
            std::printf("  \"ec73FnlkRaw\": %u,\n", ec73Fnlk);
            std::printf("  \"fnlkBit\": %u,\n", fnlkOn ? 1u : 0u);
        } else {
            std::printf("  \"ec73FnlkRaw\": null,\n");
            std::printf("  \"fnlkBit\": null,\n");
        }
        std::printf("  \"carbonF1ExpectedArmed\": %s\n", expectedArmed ? "true" : "false");
        std::printf("}\n");
        return 0;
    }

    const AnsiPalette c = AnsiPalette::detect();
    if (wrote) {
        std::printf("%s%s✓ 已更新 F1 快捷键配置并通知 lgfan-hud 即时生效%s\n", c.bold, c.green, c.reset);
    } else {
        std::printf("%sLG gram Carbon F1 快捷键配置状态%s\n", c.bold, c.reset);
    }
    std::printf("  偏好域 / 键 : %s / %s\n", kLGFanHudPrefsDomain, kLGFanPrefKeyF1HotkeyMode);
    std::printf("  当前策略    : %s%s%s%s\n",
                c.bold, lgFanF1HotkeyModeDisplayZhEn(prefMode), c.reset,
                isExplicit ? "" : " (未显式设置，使用默认 auto)");
    if (hasDiag) {
        std::printf("  EC 0x73 FNLK: FNLK=%s%u%s (raw=0x%02X, Fn-Lock %s)\n",
                    fnlkOn ? c.cyan : c.dim, fnlkOn ? 1u : 0u, c.reset,
                    ec73Fnlk, fnlkOn ? "ON" : "OFF");
        std::printf("  Carbon F1   : 预期状态 %s%s%s (零辅助功能权限, kVK_F1=122 + 修饰键)\n",
                    expectedArmed ? c.green : c.yellow,
                    expectedArmed ? "已注册监听 ✓" : "未拦截 F1",
                    c.reset);
    } else if (driverConnected) {
        std::printf("  EC 0x73 FNLK: 驱动已加载但未返回 v3 诊断 (请升级至 LGGramFan v0.3.3)\n");
    } else {
        std::printf("  EC 0x73 FNLK: 驱动未加载 (在 auto 模式下将待驱动连接后自动检测)\n");
    }
    if (notified) {
        std::printf("  通知频道    : %s\n", kLGFanReloadPrefsNotificationName);
    }
    return 0;
}

void printHelp() {
    std::printf(
        "lgfan v%s — LG gram Style 16 双维度性能 (RAPL) 与冷却控制命令行工具\n"
        "\n"
        "硬件快捷键 (v0.3.3):\n"
        "  Fn+F1                 循环切换性能模式 (节能 -> 标准 -> 高性能)，自动恢复对应记忆冷却档\n"
        "  Fn+Shift+F1           独立循环切换当前性能档的冷却模式 (无声[停转] -> 低噪[400MHz] -> 标准 -> 高性能) 并持久化记忆\n"
        "\n"
        "用法 (Usage):\n"
        "  lgfan [status] [--json]                            查看性能档、RAPL PL1/PL2、冷却档、记忆映射与温度\n"
        "  lgfan perf <eco|balanced|performance|cycle> [--no-hud] [--json]\n"
        "                                                     切换或循环性能模式 (控制 Intel RAPL PL1/PL2)\n"
        "  lgfan cool <silent|low|normal|high|cycle> [--for <eco|balanced|performance>] [--no-hud] [--json]\n"
        "                                                     设置/循环冷却模式，或用 --for 指定某性能档的记忆冷却\n"
        "  lgfan <silent|low|normal|high|cycle> [--no-hud] [--json]\n"
        "                                                     快捷别名 (等同于 lgfan cool <...>)\n"
        "  lgfan watch [interval_sec]                         实时刷新监控 (默认 1.0 秒, Ctrl-C 退出)\n"
        "  lgfan diag [--json]                                查看 TFN1 / RPM / Intel RAPL / EC 诊断\n"
        "  lgfan ec-dump [--ext] [--json]                     只读转储 256B EC 寄存器 (默认 0x00..0xFF, --ext 0x100..0x1FF)\n"
        "  lgfan rpm-source <spec> [--json]                   实时校准 RPM 采集源并立即返回读数\n"
        "  lgfan hotkey-f1 <auto|on|off|status> [--json]      配置/查看 lgfan-hud 零权限 Carbon F1 兜底策略\n"
        "  lgfan osd-test [perf|cool] <mode> [--trigger <src>]\n"
        "                                                     发送分布式通知预览桌面双维度 OSD (无需加载驱动)\n"
        "  lgfan --help | -h                                  显示此帮助信息\n"
        "  lgfan --version | -V                               显示版本号\n"
        "\n"
        "性能模式别名 (Performance Aliases):\n"
        "  eco         | 0 | save | powersave | 节能          节能模式 (默认 PL1 12W / PL2 18W)\n"
        "  balanced    | 1 | normal | std | 标准              标准模式 (开机默认 PL1 ~28W / PL2 43W)\n"
        "  performance | 2 | perf | high | boost | 高性能     高性能模式 (PL1 38W / PL2 56W)\n"
        "\n"
        "冷却模式别名 (Cooling Aliases, 按 16Z90RS BIOS 真实风扇曲线顺序):\n"
        "  silent | nonoise | 3 | 无声                        无声 (DFAN=0x33, _FSL=10, 风扇停转零风噪 · 不锁频)\n"
        "  low    | 1 | 低噪 | 安静                           低噪 (DFAN=0x11, _FSL=30, 低速风扇 · EC 硬件锁频 400MHz)\n"
        "  normal | 0 | opt | balanced | 标准                 标准 (DFAN=0x00, _FSL=50, 流畅平衡 · 开机默认)\n"
        "  high   | 2 | max | 高性能                          高性能 (DFAN=0x22, _FSL=70, 全速散热曲线)\n"
        "\n"
        "RPM 来源规格 (rpm-source <spec>):\n"
        "  auto | fst | fspd | frpm | ec16le:<hex> | ec16be:<hex> | ec8x100:<hex> | ec8x50:<hex> | ec8x25:<hex>\n"
        "\n"
        "选项 (Options):\n"
        "  --json                 以 JSON 格式输出结果\n"
        "  --no-hud               切换模式时静默执行，不触发桌面 OSD 弹窗\n"
        "  --for <perf>           配合 cool <mode> 指定绑定的性能档位 (eco|balanced|performance)\n"
        "  --ext                  配合 ec-dump 读取扩展 EC 地址段 0x100..0x1FF\n"
        "  --trigger <src>        配合 osd-test 指定来源标签 (fn_f1|fn_shift_f1|cli|auto)\n",
        LGGRAM_FAN_VERSION_STR);
}

void setDictInt32(CFMutableDictionaryRef dict, const char *keyStr, int32_t value) {
    CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, keyStr, kCFStringEncodingUTF8);
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &value);
    if (key && num) {
        CFDictionarySetValue(dict, key, num);
    }
    if (num) {
        CFRelease(num);
    }
    if (key) {
        CFRelease(key);
    }
}

int runOsdTest(const LGFanCliCommand &cmd) {
    uint32_t trigger = cmd.osdTrigger;
    if (!cmd.hasExplicitTrigger) {
        trigger = (cmd.osdChangeKind == kLGFanChangePerformance)
            ? kLGFanTriggerHotkeyFnF1
            : kLGFanTriggerCli;
    }

    LGGramFanAsyncEvent ev = (cmd.osdChangeKind == kLGFanChangePerformance)
        ? lgFanSampleEventForPerf(cmd.hasExplicitMode ? cmd.targetPerfMode : kLGFanPerfBalanced, trigger)
        : lgFanSampleEventForCooling(cmd.hasExplicitMode ? cmd.targetMode : kLGFanModeNormal, kLGFanPerfBalanced, trigger);

    bool usedLiveTelemetry = false;
    LGFanClient client;
    if (client.open() == LGFanClient::OpenResult::Ok) {
        LGGramFanStatus st{};
        if (client.getStatus(st) == KERN_SUCCESS) {
            if (cmd.osdChangeKind == kLGFanChangePerformance) {
                if (!cmd.hasExplicitMode && lgFanIsValidPerfMode(st.perfMode)) {
                    ev.perfMode = st.perfMode;
                }
                ev.coolingMode = lgGramUnpackCoolingForPerf(st.coolingMapPacked, ev.perfMode);
                ev.dfanRaw     = lgGramFanModeToDfanByte(ev.coolingMode);
            } else {
                if (!cmd.hasExplicitMode && lgFanIsValidMode(st.actualMode)) {
                    ev.coolingMode = st.actualMode;
                    ev.dfanRaw     = st.dfanRaw;
                }
                if (lgFanIsValidPerfMode(st.perfMode)) {
                    ev.perfMode = st.perfMode;
                }
            }
            if (st.pl1Milliwatts > 0u) {
                ev.pl1Watts = (st.pl1Milliwatts + 500u) / 1000u;
            }
            uint32_t pl2W = lgGramUnpackPl2Watts(st.coolingMapPacked);
            if (pl2W > 0u) {
                ev.pl2Watts = pl2W;
            }
            ev.fanRpm      = st.fanRpm;
            ev.cpuPkgTempC = static_cast<int16_t>(st.cpuPkgTempC);
            ev.ecTmp1C     = static_cast<int16_t>(st.ecTmp1C);
            ev.ecTmp2C     = static_cast<int16_t>(st.ecTmp2C);
            ev.changeSeq   = st.changeSeq;
            usedLiveTelemetry = true;
        }
    }

    CFMutableDictionaryRef userInfo = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 12,
        &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    if (!userInfo) {
        std::fprintf(stderr, "Error: Failed to allocate CFMutableDictionary.\n");
        return 1;
    }

    setDictInt32(userInfo, kLGFanOsdKeyChangeKind, static_cast<int32_t>(ev.changeKind));
    setDictInt32(userInfo, kLGFanOsdKeyPerfMode,   static_cast<int32_t>(ev.perfMode));
    setDictInt32(userInfo, kLGFanOsdKeyMode,       static_cast<int32_t>(ev.coolingMode));
    setDictInt32(userInfo, kLGFanOsdKeyPl1Watts,   static_cast<int32_t>(ev.pl1Watts));
    setDictInt32(userInfo, kLGFanOsdKeyPl2Watts,   static_cast<int32_t>(ev.pl2Watts));
    setDictInt32(userInfo, kLGFanOsdKeyRpm,        static_cast<int32_t>(ev.fanRpm));
    setDictInt32(userInfo, kLGFanOsdKeyCpuTemp,    static_cast<int32_t>(ev.cpuPkgTempC));
    setDictInt32(userInfo, kLGFanOsdKeyEcTmp1,     static_cast<int32_t>(ev.ecTmp1C));
    setDictInt32(userInfo, kLGFanOsdKeyEcTmp2,     static_cast<int32_t>(ev.ecTmp2C));
    setDictInt32(userInfo, kLGFanOsdKeyDfan,       static_cast<int32_t>(ev.dfanRaw & 0xFFu));
    setDictInt32(userInfo, kLGFanOsdKeyTrigger,    static_cast<int32_t>(ev.triggerSource));
    setDictInt32(userInfo, kLGFanOsdKeySeq,        static_cast<int32_t>(ev.changeSeq));

    CFStringRef notifName = CFStringCreateWithCString(
        kCFAllocatorDefault, kLGFanOsdNotificationName, kCFStringEncodingUTF8);
    if (!notifName) {
        CFRelease(userInfo);
        std::fprintf(stderr, "Error: Failed to create notification name.\n");
        return 1;
    }

    CFNotificationCenterRef center = CFNotificationCenterGetDistributedCenter();
    CFNotificationCenterPostNotificationWithOptions(
        center,
        notifName,
        nullptr,
        userInfo,
        kCFNotificationDeliverImmediately | kCFNotificationPostToAllSessions);

    CFRelease(notifName);
    CFRelease(userInfo);

    if (cmd.jsonOutput) {
        std::printf(
            "{\n"
            "  \"ok\": true,\n"
            "  \"notification\": \"%s\",\n"
            "  \"changeKind\": %u,\n"
            "  \"changeKindKey\": \"%s\",\n"
            "  \"perfMode\": %u,\n"
            "  \"perfModeKey\": \"%s\",\n"
            "  \"coolingMode\": %u,\n"
            "  \"coolingModeKey\": \"%s\",\n"
            "  \"pl1Watts\": %u,\n"
            "  \"pl2Watts\": %u,\n"
            "  \"rpm\": %u,\n"
            "  \"cpuTemp\": %d,\n"
            "  \"ecTmp1\": %d,\n"
            "  \"trigger\": \"%s\",\n"
            "  \"liveTelemetry\": %s\n"
            "}\n",
            kLGFanOsdNotificationName,
            ev.changeKind,
            lgFanChangeKindKey(ev.changeKind),
            ev.perfMode,
            lgFanPerfModeKey(ev.perfMode),
            ev.coolingMode,
            lgFanModeKey(ev.coolingMode),
            ev.pl1Watts,
            ev.pl2Watts,
            ev.fanRpm,
            static_cast<int>(ev.cpuPkgTempC),
            static_cast<int>(ev.ecTmp1C),
            lgFanTriggerKey(ev.triggerSource),
            usedLiveTelemetry ? "true" : "false");
    } else {
        const std::string fanSeg = lgFanFormatHudFanSegment(ev.fanRpm);
        std::printf("✓ 已发送 OSD 预览通知 (%s, 维度: %s)\n",
                    kLGFanOsdNotificationName,
                    (ev.changeKind == kLGFanChangePerformance) ? "性能模式" : "冷却模式");
        std::printf("  性能: %s (PL1 %uW)  |  冷却: %s  |  %s  |  CPU: %s  |  机身(TMP1): %s  |  来源: %s (%s)\n",
                    lgFanPerfModeDisplayZhEn(ev.perfMode),
                    ev.pl1Watts,
                    lgFanModeDisplayZhEn(ev.coolingMode),
                    fanSeg.c_str(),
                    formatTemp(ev.cpuPkgTempC).c_str(),
                    formatTemp(ev.ecTmp1C).c_str(),
                    lgFanTriggerHudTag(ev.triggerSource),
                    usedLiveTelemetry ? "实时遥测" : "模拟遥测");
        if (ev.changeKind == kLGFanChangePerformance) {
            std::printf("  提示: 若未看到弹窗，可执行 lgfan-hud --preview perf %s\n",
                        lgFanPerfModeKey(ev.perfMode));
        } else {
            std::printf("  提示: 若未看到弹窗，可执行 lgfan-hud --preview cool %s\n",
                        lgFanModeKey(ev.coolingMode));
        }
    }
    return 0;
}

void sleepInterruptible(double seconds) {
    if (seconds <= 0.0) {
        return;
    }
    struct timespec req{};
    req.tv_sec  = static_cast<time_t>(seconds);
    req.tv_nsec = static_cast<long>((seconds - static_cast<double>(req.tv_sec)) * 1e9);
    if (req.tv_nsec < 0) {
        req.tv_nsec = 0;
    } else if (req.tv_nsec >= 1000000000L) {
        req.tv_sec += 1;
        req.tv_nsec -= 1000000000L;
    }

    struct timespec rem{};
    while (!gStopRequested) {
        if (nanosleep(&req, &rem) == 0) {
            break;
        }
        if (errno == EINTR) {
            if (gStopRequested) {
                break;
            }
            req = rem;
        } else {
            break;
        }
    }
}

int runWatch(LGFanClient &client, double intervalSec) {
    struct sigaction sa{};
    sa.sa_handler = handleSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);

    const bool isTty = isatty(STDOUT_FILENO);

    while (!gStopRequested) {
        LGGramFanStatus st{};
        kern_return_t kr = client.getStatus(st);
        if (kr != KERN_SUCCESS) {
            std::fprintf(stderr, "\n错误: 读取状态失败: 0x%08x (%s)\n",
                         static_cast<unsigned int>(kr), mach_error_string(kr));
            return 1;
        }

        std::time_t now = std::time(nullptr);
        struct tm tmBuf{};
        localtime_r(&now, &tmBuf);
        char ts[32];
        std::strftime(ts, sizeof(ts), "%H:%M:%S", &tmBuf);

        char banner[160];
        std::snprintf(banner, sizeof(banner),
                      "LG gram 实时性能与冷却监控  [%s | 每 %.1fs 刷新 | Ctrl-C 退出]",
                      ts, intervalSec);

        if (isTty) {
            std::printf("\033[2J\033[H");
        }
        printStatusPretty(st, banner);
        if (!isTty) {
            std::printf("\n");
        }
        std::fflush(stdout);

        sleepInterruptible(intervalSec);
    }

    if (isTty) {
        std::printf("\n已停止监控。\n");
    }
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    LGFanCliCommand cmd;
    std::string parseErr;
    if (!lgFanParseCliArgs(argc, argv, cmd, parseErr)) {
        std::fprintf(stderr, "参数错误: %s\n使用 'lgfan --help' 查看完整用法。\n", parseErr.c_str());
        return 2;
    }

    switch (cmd.action) {
        case kCliActionHelp:
            printHelp();
            return 0;

        case kCliActionVersion:
            std::printf("lgfan %s (LGGramFan API v%u)\n", LGGRAM_FAN_VERSION_STR, LGGRAM_FAN_API_VERSION);
            return 0;

        case kCliActionOsdTest:
            return runOsdTest(cmd);

        case kCliActionHotkeyF1:
            return runHotkeyF1(cmd);

        case kCliActionStatus:
        case kCliActionCoolSet:
        case kCliActionCoolCycle:
        case kCliActionPerfSet:
        case kCliActionPerfCycle:
        case kCliActionWatch:
        case kCliActionDiag:
        case kCliActionEcDump:
        case kCliActionRpmSource:
            break;
    }

    LGFanClient client;
    kern_return_t openKr = KERN_SUCCESS;
    LGFanClient::OpenResult openRes = client.open(&openKr);
    if (openRes != LGFanClient::OpenResult::Ok) {
        printDriverNotLoadedError(openRes, openKr, cmd.jsonOutput);
        return 1;
    }

    if (cmd.action == kCliActionWatch) {
        return runWatch(client, cmd.watchInterval);
    }

    if (cmd.action == kCliActionDiag) {
        LGGramFanDiag diag{};
        kern_return_t kr = client.getDiag(diag);
        if (kr != KERN_SUCCESS) {
            printIoctlError(kr, cmd.jsonOutput);
            return 1;
        }
        if (cmd.jsonOutput) {
            printDiagJson(diag);
        } else {
            printDiagPretty(diag);
        }
        return 0;
    }

    if (cmd.action == kCliActionEcDump) {
        uint8_t buf[256] = {};
        const uint32_t startOffset = cmd.ecDumpExt ? 0x100u : 0x00u;
        kern_return_t kr = client.readEcRange(startOffset, 256u, buf);
        if (kr != KERN_SUCCESS) {
            printIoctlError(kr, cmd.jsonOutput);
            return 1;
        }
        if (cmd.jsonOutput) {
            printEcDumpJson(startOffset, buf, cmd.ecDumpExt);
        } else {
            printEcDumpPretty(startOffset, buf, cmd.ecDumpExt);
        }
        return 0;
    }

    if (cmd.action == kCliActionRpmSource) {
        LGGramFanStatus st{};
        kern_return_t kr = client.setRpmConfig(cmd.rpmSource, cmd.rpmOffset, st);
        if (kr != KERN_SUCCESS) {
            printIoctlError(kr, cmd.jsonOutput);
            return 1;
        }
        LGGramFanDiag diag{};
        bool hasDiag = (client.getDiag(diag) == KERN_SUCCESS);
        printRpmSourceUpdated(cmd.rpmSource, cmd.rpmOffset, st, hasDiag, diag, cmd.jsonOutput);
        return 0;
    }

    LGGramFanStatus st{};
    kern_return_t kr = KERN_SUCCESS;
    if (cmd.action == kCliActionStatus) {
        kr = client.getStatus(st);
    } else if (cmd.action == kCliActionPerfSet) {
        kr = client.setPerfMode(cmd.targetPerfMode, !cmd.noHud, kLGFanTriggerCli, st);
    } else if (cmd.action == kCliActionPerfCycle) {
        kr = client.cyclePerfMode(!cmd.noHud, kLGFanTriggerCli, st);
    } else if (cmd.action == kCliActionCoolSet) {
        if (cmd.hasForPerfMode) {
            kr = client.setPerfCoolingMap(cmd.forPerfMode, cmd.targetMode, true, !cmd.noHud, st);
        } else {
            kr = client.setMode(cmd.targetMode, !cmd.noHud, kLGFanTriggerCli, st);
        }
    } else if (cmd.action == kCliActionCoolCycle) {
        kr = client.cycleMode(!cmd.noHud, kLGFanTriggerCli, st);
    }

    if (kr != KERN_SUCCESS) {
        printIoctlError(kr, cmd.jsonOutput);
        return 1;
    }

    // Persist per-performance cooling mapping whenever CLI changes cooling mode/map
    if (cmd.action == kCliActionCoolSet) {
        uint32_t perfToSave = cmd.hasForPerfMode ? cmd.forPerfMode : st.perfMode;
        uint32_t coolToSave = cmd.hasForPerfMode ? cmd.targetMode : st.desiredMode;
        if (lgFanIsValidPerfMode(perfToSave) && lgFanIsValidMode(coolToSave)) {
            persistCoolingPrefAndNotify(perfToSave, coolToSave);
        }
    } else if (cmd.action == kCliActionCoolCycle) {
        if (lgFanIsValidPerfMode(st.perfMode) && lgFanIsValidMode(st.desiredMode)) {
            persistCoolingPrefAndNotify(st.perfMode, st.desiredMode);
        }
    }

    if (cmd.jsonOutput) {
        printStatusJson(st);
    } else if (cmd.action == kCliActionStatus) {
        printStatusPretty(st);
    } else if (cmd.action == kCliActionPerfSet || cmd.action == kCliActionPerfCycle) {
        printPerfChangedCompact(st, cmd.action == kCliActionPerfCycle);
    } else {
        printCoolingChangedCompact(st,
                                   cmd.action == kCliActionCoolCycle,
                                   cmd.hasForPerfMode,
                                   cmd.forPerfMode);
    }

    return 0;
}
