#import <Cocoa/Cocoa.h>
#import <CoreFoundation/CoreFoundation.h>
#import <IOKit/IOKitLib.h>
#import <QuartzCore/QuartzCore.h>
#include <Carbon/Carbon.h>

#include "LGGramFanShared.hpp"
#include "lgfan_common.hpp"

#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <functional>
#include <string>

static constexpr CGFloat kHudWidth             = 424.0;
static constexpr CGFloat kHudHeight            = 172.0;
static constexpr CGFloat kHudCornerRadius      = 22.0;
static constexpr NSTimeInterval kHudDefaultDuration   = 2.4;
static constexpr NSTimeInterval kHudShowAnimDuration  = 0.14;
static constexpr NSTimeInterval kHudFadeOutDuration   = 0.35;
static constexpr NSTimeInterval kHudRotorSpinDuration = 0.50;
static constexpr uint64_t kFnF1DebounceNs             = 250ULL * 1000000ULL;

namespace {

struct ModeVisualSpec {
    uint32_t mode;
    CGFloat  r, g, b;
    CGFloat  spinDegrees;
    uint32_t barLevel;
    uint32_t barCount;
    const char *titleZh;
    const char *badgeEn;
    const char *subtitleZh;
    const char *segmentLabel;
};

CGFloat spinDegreesForCoolingMode(uint32_t coolMode) {
    switch (coolMode) {
        case kLGFanModeSilent: return 0.0;
        case kLGFanModeLow:    return 150.0;
        case kLGFanModeNormal: return 360.0;
        case kLGFanModeHigh:   return 540.0;
        default:               return 360.0;
    }
}

ModeVisualSpec specForCoolingMode(uint32_t coolMode) {
    switch (coolMode) {
        case kLGFanModeSilent:
            // Emerald #34D399 (1/4 bars — DFAN=0x33, fan off / noNoise, unthrottled)
            return { kLGFanModeSilent, 0x34 / 255.0, 0xD3 / 255.0, 0x99 / 255.0, 0.0, 1u, 4u,
                     lgFanModeTitleZh(kLGFanModeSilent), lgFanModeBadgeEn(kLGFanModeSilent),
                     lgFanModeSubtitleZh(kLGFanModeSilent), "无声 Silent" };
        case kLGFanModeLow:
            // Soft Violet #A78BFA (2/4 bars — DFAN=0x11, low fan + EC 400MHz lock)
            return { kLGFanModeLow, 0xA7 / 255.0, 0x8B / 255.0, 0xFA / 255.0, 150.0, 2u, 4u,
                     lgFanModeTitleZh(kLGFanModeLow), lgFanModeBadgeEn(kLGFanModeLow),
                     lgFanModeSubtitleZh(kLGFanModeLow), "低噪 Low" };
        case kLGFanModeNormal:
            // Silver White #E2E8F0 (3/4 bars — DFAN=0x00, boot default)
            return { kLGFanModeNormal, 0xE2 / 255.0, 0xE8 / 255.0, 0xF0 / 255.0, 360.0, 3u, 4u,
                     lgFanModeTitleZh(kLGFanModeNormal), lgFanModeBadgeEn(kLGFanModeNormal),
                     lgFanModeSubtitleZh(kLGFanModeNormal), "标准 Normal" };
        case kLGFanModeHigh:
            // Vibrant Orange #FB923C (4/4 bars — DFAN=0x22)
            return { kLGFanModeHigh, 0xFB / 255.0, 0x92 / 255.0, 0x3C / 255.0, 540.0, 4u, 4u,
                     lgFanModeTitleZh(kLGFanModeHigh), lgFanModeBadgeEn(kLGFanModeHigh),
                     lgFanModeSubtitleZh(kLGFanModeHigh), "高性能 High" };
        default:
            return { kLGFanModeNormal, 0xE2 / 255.0, 0xE8 / 255.0, 0xF0 / 255.0, 360.0, 3u, 4u,
                     lgFanModeTitleZh(coolMode), lgFanModeBadgeEn(coolMode),
                     lgFanModeSubtitleZh(coolMode), "未知" };
    }
}

ModeVisualSpec specForPerfMode(uint32_t perfMode, uint32_t activeCoolingMode) {
    const CGFloat rotorSpin = spinDegreesForCoolingMode(activeCoolingMode);
    switch (perfMode) {
        case kLGFanPerfEco:
            // Mint/Emerald Green #34D399 (1/3 bars)
            return { kLGFanPerfEco, 0x34 / 255.0, 0xD3 / 255.0, 0x99 / 255.0, rotorSpin, 1u, 3u,
                     lgFanPerfModeTitleZh(kLGFanPerfEco), lgFanPerfModeBadgeEn(kLGFanPerfEco),
                     lgFanPerfModeSubtitleZh(kLGFanPerfEco), "节能 Eco" };
        case kLGFanPerfBalanced:
            // LG Cyan-Blue #38BDF8 (2/3 bars)
            return { kLGFanPerfBalanced, 0x38 / 255.0, 0xBD / 255.0, 0xF8 / 255.0, rotorSpin, 2u, 3u,
                     lgFanPerfModeTitleZh(kLGFanPerfBalanced), lgFanPerfModeBadgeEn(kLGFanPerfBalanced),
                     lgFanPerfModeSubtitleZh(kLGFanPerfBalanced), "标准 Balanced" };
        case kLGFanPerfPerformance:
            // Crimson-Amber #F9603B (3/3 bars)
            return { kLGFanPerfPerformance, 0xF9 / 255.0, 0x60 / 255.0, 0x3B / 255.0, rotorSpin, 3u, 3u,
                     lgFanPerfModeTitleZh(kLGFanPerfPerformance), lgFanPerfModeBadgeEn(kLGFanPerfPerformance),
                     lgFanPerfModeSubtitleZh(kLGFanPerfPerformance), "高性能 Performance" };
        default:
            return { kLGFanPerfBalanced, 0x38 / 255.0, 0xBD / 255.0, 0xF8 / 255.0, rotorSpin, 2u, 3u,
                     lgFanPerfModeTitleZh(perfMode), lgFanPerfModeBadgeEn(perfMode),
                     lgFanPerfModeSubtitleZh(perfMode), "标准 Balanced" };
    }
}

NSColor *srgbColor(CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    return [NSColor colorWithSRGBRed:r green:g blue:b alpha:a];
}

// ============================================================================
// Event-driven IOKit Driver Bridge (0% idle CPU, 0 idle wakeups/s)
// ============================================================================

class LGFanDriverBridge {
public:
    using EventCallback      = std::function<void(const LGGramFanAsyncEvent &)>;
    using ConnectionCallback = std::function<void(bool connected)>;

    LGFanDriverBridge(EventCallback eventCb, ConnectionCallback connCb)
        : callback_(std::move(eventCb)), connCallback_(std::move(connCb)) {}
    ~LGFanDriverBridge() { stop(); }

    LGFanDriverBridge(const LGFanDriverBridge &) = delete;
    LGFanDriverBridge &operator=(const LGFanDriverBridge &) = delete;

    bool isConnected() const { return conn_ != IO_OBJECT_NULL; }

    bool getDiag(LGGramFanDiag &diag) const {
        if (conn_ == IO_OBJECT_NULL) {
            return false;
        }
        std::memset(&diag, 0, sizeof(diag));
        size_t outSize = sizeof(diag);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdGetDiag,
            nullptr, 0,
            nullptr, 0,
            nullptr, nullptr,
            &diag, &outSize);
        return (kr == KERN_SUCCESS && outSize == sizeof(LGGramFanDiag));
    }

    bool cycleCoolingMode(bool notifyHud, uint32_t triggerSource, LGGramFanStatus *outStatus = nullptr) const {
        if (conn_ == IO_OBJECT_NULL) {
            return false;
        }
        LGGramFanStatus st{};
        uint64_t inScalars[2] = {
            notifyHud ? 1ULL : 0ULL,
            static_cast<uint64_t>(triggerSource)
        };
        size_t outSize = sizeof(st);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdCycleMode,
            inScalars, 2,
            nullptr, 0,
            nullptr, nullptr,
            &st, &outSize);
        if (kr != KERN_SUCCESS) {
            std::fprintf(stderr, "[lgfan-hud] CycleCoolingMode(trigger=%u) failed: 0x%08x\n",
                         triggerSource, static_cast<unsigned int>(kr));
            std::fflush(stderr);
            return false;
        }
        if (outStatus && outSize == sizeof(LGGramFanStatus)) {
            *outStatus = st;
        }
        return true;
    }

    bool cyclePerfMode(bool notifyHud, uint32_t triggerSource, LGGramFanStatus *outStatus = nullptr) const {
        if (conn_ == IO_OBJECT_NULL) {
            return false;
        }
        LGGramFanStatus st{};
        uint64_t inScalars[2] = {
            notifyHud ? 1ULL : 0ULL,
            static_cast<uint64_t>(triggerSource)
        };
        size_t outSize = sizeof(st);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdCyclePerfMode,
            inScalars, 2,
            nullptr, 0,
            nullptr, nullptr,
            &st, &outSize);
        if (kr != KERN_SUCCESS) {
            std::fprintf(stderr, "[lgfan-hud] CyclePerfMode(trigger=%u) failed: 0x%08x\n",
                         triggerSource, static_cast<unsigned int>(kr));
            std::fflush(stderr);
            return false;
        }
        if (outStatus && outSize == sizeof(LGGramFanStatus)) {
            *outStatus = st;
        }
        return true;
    }

    bool setPerfCoolingMap(uint32_t perfMode,
                           uint32_t coolMode,
                           bool applyIfCurrent,
                           bool notifyHud) const {
        if (conn_ == IO_OBJECT_NULL || !lgFanIsValidPerfMode(perfMode) || !lgFanIsValidMode(coolMode)) {
            return false;
        }
        LGGramFanStatus st{};
        uint64_t inScalars[4] = {
            static_cast<uint64_t>(perfMode),
            static_cast<uint64_t>(coolMode),
            applyIfCurrent ? 1ULL : 0ULL,
            notifyHud ? 1ULL : 0ULL
        };
        size_t outSize = sizeof(st);
        kern_return_t kr = IOConnectCallMethod(
            conn_,
            kLGFanCmdSetPerfCoolingMap,
            inScalars, 4,
            nullptr, 0,
            nullptr, nullptr,
            &st, &outSize);
        if (kr != KERN_SUCCESS) {
            std::fprintf(stderr, "[lgfan-hud] SetPerfCoolingMap(perf=%u, cool=%u) failed: 0x%08x\n",
                         perfMode, coolMode, static_cast<unsigned int>(kr));
            std::fflush(stderr);
            return false;
        }
        return true;
    }

    bool start() {
        stop();

        notifyPort_ = IONotificationPortCreate(kIOMainPortDefault);
        if (!notifyPort_) {
            std::fprintf(stderr, "[lgfan-hud] Failed to create IONotificationPort\n");
            return false;
        }

        runLoopSource_ = IONotificationPortGetRunLoopSource(notifyPort_);
        if (!runLoopSource_) {
            IONotificationPortDestroy(notifyPort_);
            notifyPort_ = nullptr;
            return false;
        }
        CFRunLoopAddSource(CFRunLoopGetMain(), runLoopSource_, kCFRunLoopCommonModes);

        // 1) Monitor service arrival (also connects immediately if already loaded)
        CFMutableDictionaryRef matchArrive = IOServiceMatching(LGGRAM_FAN_SERVICE_NAME);
        if (!matchArrive) {
            stop();
            return false;
        }
        kern_return_t kr = IOServiceAddMatchingNotification(
            notifyPort_,
            kIOFirstMatchNotification,
            matchArrive,
            &LGFanDriverBridge::onFirstMatch,
            this,
            &firstMatchIter_);
        if (kr != KERN_SUCCESS) {
            std::fprintf(stderr, "[lgfan-hud] Failed to register kIOFirstMatchNotification: 0x%08x\n",
                         static_cast<unsigned int>(kr));
            stop();
            return false;
        }
        onFirstMatch(this, firstMatchIter_);

        // 2) Monitor service termination so we clean up if kext unloads
        CFMutableDictionaryRef matchTerm = IOServiceMatching(LGGRAM_FAN_SERVICE_NAME);
        if (!matchTerm) {
            stop();
            return false;
        }
        kr = IOServiceAddMatchingNotification(
            notifyPort_,
            kIOTerminatedNotification,
            matchTerm,
            &LGFanDriverBridge::onTerminated,
            this,
            &terminatedIter_);
        if (kr != KERN_SUCCESS) {
            std::fprintf(stderr, "[lgfan-hud] Failed to register kIOTerminatedNotification: 0x%08x\n",
                         static_cast<unsigned int>(kr));
            stop();
            return false;
        }
        onTerminated(this, terminatedIter_);

        return true;
    }

    void stop() {
        disconnect(false);

        if (firstMatchIter_ != IO_OBJECT_NULL) {
            IOObjectRelease(firstMatchIter_);
            firstMatchIter_ = IO_OBJECT_NULL;
        }
        if (terminatedIter_ != IO_OBJECT_NULL) {
            IOObjectRelease(terminatedIter_);
            terminatedIter_ = IO_OBJECT_NULL;
        }
        if (runLoopSource_) {
            CFRunLoopRemoveSource(CFRunLoopGetMain(), runLoopSource_, kCFRunLoopCommonModes);
            runLoopSource_ = nullptr;
        }
        if (notifyPort_) {
            IONotificationPortDestroy(notifyPort_);
            notifyPort_ = nullptr;
        }
    }

private:
    static void onFirstMatch(void *refcon, io_iterator_t iter) {
        auto *self = static_cast<LGFanDriverBridge *>(refcon);
        io_service_t service = IO_OBJECT_NULL;
        while ((service = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            if (self && self->conn_ == IO_OBJECT_NULL) {
                self->connectToService(service);
            }
            IOObjectRelease(service);
        }
    }

    static void onTerminated(void *refcon, io_iterator_t iter) {
        auto *self = static_cast<LGFanDriverBridge *>(refcon);
        io_service_t service = IO_OBJECT_NULL;
        bool hadAny = false;
        while ((service = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            hadAny = true;
            IOObjectRelease(service);
        }
        if (self && hadAny) {
            std::fprintf(stderr, "[lgfan-hud] %s terminated; disconnecting async client\n",
                         LGGRAM_FAN_SERVICE_NAME);
            std::fflush(stderr);
            self->disconnect(true);
        }
    }

    static void onAsyncCallback(void *refcon, IOReturn result, void **args, uint32_t numArgs) {
        auto *self = static_cast<LGFanDriverBridge *>(refcon);
        if (!self || result != kIOReturnSuccess || !args || numArgs == 0) {
            return;
        }

        uint64_t rawArgs[kLGFanAsyncArgCount] = {};
        uint32_t count = (numArgs < kLGFanAsyncArgCount) ? numArgs : kLGFanAsyncArgCount;
        for (uint32_t i = 0; i < count; ++i) {
            rawArgs[i] = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(args[i]));
        }

        LGGramFanAsyncEvent ev = lgFanUnpackAsyncArgs(rawArgs, count);
        if (self->callback_) {
            self->callback_(ev);
        }
    }

    void connectToService(io_service_t service) {
        kern_return_t kr = IOServiceOpen(service, mach_task_self(), 0, &conn_);
        if (kr != KERN_SUCCESS) {
            std::fprintf(stderr, "[lgfan-hud] IOServiceOpen(%s) failed: 0x%08x\n",
                         LGGRAM_FAN_SERVICE_NAME, static_cast<unsigned int>(kr));
            conn_ = IO_OBJECT_NULL;
            return;
        }

        io_user_reference_t asyncRef[kOSAsyncRef64Count] = {};
        asyncRef[kIOAsyncCalloutFuncIndex] =
            reinterpret_cast<io_user_reference_t>(
                static_cast<IOAsyncCallback>(&LGFanDriverBridge::onAsyncCallback));
        asyncRef[kIOAsyncCalloutRefconIndex] =
            reinterpret_cast<io_user_reference_t>(this);

        kr = IOConnectCallAsyncScalarMethod(
            conn_,
            kLGFanCmdRegisterAsync,
            IONotificationPortGetMachPort(notifyPort_),
            asyncRef,
            kOSAsyncRef64Count,
            nullptr, 0,
            nullptr, nullptr);
        if (kr != KERN_SUCCESS) {
            std::fprintf(stderr, "[lgfan-hud] RegisterAsync failed: 0x%08x\n",
                         static_cast<unsigned int>(kr));
            IOServiceClose(conn_);
            conn_ = IO_OBJECT_NULL;
            return;
        }

        std::fprintf(stderr, "[lgfan-hud] Connected to %s (v%s API v%u) and registered async notifications\n",
                     LGGRAM_FAN_SERVICE_NAME, LGGRAM_FAN_VERSION_STR, LGGRAM_FAN_API_VERSION);
        std::fflush(stderr);

        if (connCallback_) {
            connCallback_(true);
        }
    }

    void disconnect(bool notify) {
        bool wasConnected = (conn_ != IO_OBJECT_NULL);
        if (wasConnected) {
            (void)IOConnectCallScalarMethod(
                conn_, kLGFanCmdUnregisterAsync, nullptr, 0, nullptr, nullptr);
            IOServiceClose(conn_);
            conn_ = IO_OBJECT_NULL;
        }
        if (notify && wasConnected && connCallback_) {
            connCallback_(false);
        }
    }

    EventCallback callback_;
    ConnectionCallback connCallback_;
    IONotificationPortRef notifyPort_ = nullptr;
    CFRunLoopSourceRef runLoopSource_ = nullptr;
    io_iterator_t firstMatchIter_     = IO_OBJECT_NULL;
    io_iterator_t terminatedIter_     = IO_OBJECT_NULL;
    io_connect_t  conn_               = IO_OBJECT_NULL;
};

// ============================================================================
// Zero-TCC, Zero-Polling Carbon Global Hotkey Fallback for kVK_F1 (122)
// Registers bare F1 + Option/Shift/Control+F1 when FNLK=1 or hotkey-f1=on
// ============================================================================

class LGFanCarbonF1HotKey {
public:
    using TriggerCallback = std::function<void(bool forceCooling)>;

    static constexpr OSType kHotKeySignature = 'LGFN';
    static constexpr UInt32 kHotKeyIdBare    = 1u;
    static constexpr UInt32 kHotKeyIdShift   = 2u;

    explicit LGFanCarbonF1HotKey(TriggerCallback cb) : callback_(std::move(cb)) {}
    ~LGFanCarbonF1HotKey() { shutdown(); }

    LGFanCarbonF1HotKey(const LGFanCarbonF1HotKey &) = delete;
    LGFanCarbonF1HotKey &operator=(const LGFanCarbonF1HotKey &) = delete;

    bool ensureHandlerInstalled() {
        if (handlerRef_) {
            return true;
        }
        EventTypeSpec spec{};
        spec.eventClass = kEventClassKeyboard;
        spec.eventKind  = kEventHotKeyPressed;

        OSStatus st = InstallApplicationEventHandler(
            &LGFanCarbonF1HotKey::onHotKeyPressed,
            1,
            &spec,
            this,
            &handlerRef_);
        if (st != noErr) {
            std::fprintf(stderr, "[lgfan-hud] InstallApplicationEventHandler failed: %d\n",
                         static_cast<int>(st));
            std::fflush(stderr);
            handlerRef_ = nullptr;
            return false;
        }
        return true;
    }

    bool setRegistered(bool wantRegistered, const char *reason) {
        if (wantRegistered == registered_) {
            return true;
        }
        if (wantRegistered) {
            if (!ensureHandlerInstalled()) {
                return false;
            }
            struct Binding {
                UInt32 id;
                UInt32 mods;
                bool   required;
            };
            const Binding bindings[2] = {
                { kHotKeyIdBare,  0u,       true  },
                { kHotKeyIdShift, shiftKey, false }
            };

            for (size_t i = 0; i < 2; ++i) {
                EventHotKeyID hkId{};
                hkId.signature = kHotKeySignature;
                hkId.id        = bindings[i].id;
                OSStatus st = RegisterEventHotKey(
                    static_cast<UInt32>(kVK_F1),
                    bindings[i].mods,
                    hkId,
                    GetApplicationEventTarget(),
                    0u,
                    &hotKeyRefs_[i]);
                if (st != noErr) {
                    hotKeyRefs_[i] = nullptr;
                    if (bindings[i].required) {
                        std::fprintf(stderr, "[lgfan-hud] RegisterEventHotKey(kVK_F1, mods=0) failed: %d\n",
                                     static_cast<int>(st));
                        std::fflush(stderr);
                        unregisterAllRefs();
                        return false;
                    }
                }
            }

            registered_ = true;
            std::fprintf(stderr, "[lgfan-hud] Carbon F1 hotkey REGISTERED (kVK_F1=122 + Shift, reason=%s)\n",
                         reason ? reason : "policy");
            std::fflush(stderr);
            return true;
        }

        unregisterAllRefs();
        registered_ = false;
        std::fprintf(stderr, "[lgfan-hud] Carbon F1 hotkey UNREGISTERED (reason=%s)\n",
                     reason ? reason : "policy");
        std::fflush(stderr);
        return true;
    }

    bool isRegistered() const { return registered_; }

    void shutdown() {
        setRegistered(false, "shutdown");
        if (handlerRef_) {
            RemoveEventHandler(handlerRef_);
            handlerRef_ = nullptr;
        }
    }

private:
    void unregisterAllRefs() {
        for (size_t i = 0; i < 2; ++i) {
            if (hotKeyRefs_[i]) {
                UnregisterEventHotKey(hotKeyRefs_[i]);
                hotKeyRefs_[i] = nullptr;
            }
        }
    }

    static OSStatus onHotKeyPressed(EventHandlerCallRef /*nextHandler*/,
                                    EventRef theEvent,
                                    void *userData) {
        auto *self = static_cast<LGFanCarbonF1HotKey *>(userData);
        if (!self || !theEvent) {
            return eventNotHandledErr;
        }

        EventHotKeyID hkId{};
        OSStatus st = GetEventParameter(
            theEvent,
            kEventParamDirectObject,
            typeEventHotKeyID,
            nullptr,
            sizeof(hkId),
            nullptr,
            &hkId);
        if (st != noErr || hkId.signature != kHotKeySignature ||
            hkId.id < kHotKeyIdBare || hkId.id > kHotKeyIdShift) {
            return eventNotHandledErr;
        }

        const bool forceCooling = (hkId.id == kHotKeyIdShift);
        if (self->callback_) {
            self->callback_(forceCooling);
        }
        return noErr;
    }

    TriggerCallback callback_;
    EventHandlerRef handlerRef_     = nullptr;
    EventHotKeyRef  hotKeyRefs_[2]  = { nullptr, nullptr };
    bool            registered_     = false;
};

// ============================================================================
// CFPreferences Helpers (com.lggram.lgfan-hud)
// ============================================================================

uint32_t readF1HotkeyModePreference() {
    uint32_t mode = kLGFanF1ModeAuto;
    CFStringRef domain = CFStringCreateWithCString(
        kCFAllocatorDefault, kLGFanHudPrefsDomain, kCFStringEncodingUTF8);
    CFStringRef key = CFStringCreateWithCString(
        kCFAllocatorDefault, kLGFanPrefKeyF1HotkeyMode, kCFStringEncodingUTF8);
    if (domain && key) {
        CFPreferencesAppSynchronize(domain);
        CFPropertyListRef val = CFPreferencesCopyAppValue(key, domain);
        if (val) {
            if (CFGetTypeID(val) == CFStringGetTypeID()) {
                char buf[64] = {};
                if (CFStringGetCString(static_cast<CFStringRef>(val),
                                       buf, sizeof(buf), kCFStringEncodingUTF8)) {
                    uint32_t parsed = kLGFanF1ModeAuto;
                    if (lgFanParseF1HotkeyMode(buf, parsed)) {
                        mode = parsed;
                    }
                }
            }
            CFRelease(val);
        }
    }
    if (key) CFRelease(key);
    if (domain) CFRelease(domain);
    return mode;
}

bool readPersistedCoolingPref(uint32_t perfMode, uint32_t &outCoolMode) {
    const char *keyCStr = lgFanPrefKeyForPerfMode(perfMode);
    if (!keyCStr) {
        return false;
    }
    CFStringRef domain = CFStringCreateWithCString(
        kCFAllocatorDefault, kLGFanHudPrefsDomain, kCFStringEncodingUTF8);
    CFStringRef key = CFStringCreateWithCString(
        kCFAllocatorDefault, keyCStr, kCFStringEncodingUTF8);
    bool found = false;
    if (domain && key) {
        CFPropertyListRef val = CFPreferencesCopyAppValue(key, domain);
        if (val) {
            if (CFGetTypeID(val) == CFNumberGetTypeID()) {
                int32_t numVal = -1;
                if (CFNumberGetValue(static_cast<CFNumberRef>(val), kCFNumberSInt32Type, &numVal) &&
                    numVal >= 0 && lgFanIsValidMode(static_cast<uint32_t>(numVal))) {
                    outCoolMode = static_cast<uint32_t>(numVal);
                    found = true;
                }
            } else if (CFGetTypeID(val) == CFStringGetTypeID()) {
                char buf[64] = {};
                if (CFStringGetCString(static_cast<CFStringRef>(val),
                                       buf, sizeof(buf), kCFStringEncodingUTF8)) {
                    uint32_t parsed = kLGFanModeLow;
                    if (lgFanParseMode(buf, parsed)) {
                        outCoolMode = parsed;
                        found = true;
                    }
                }
            }
            CFRelease(val);
        }
    }
    if (key) CFRelease(key);
    if (domain) CFRelease(domain);
    return found;
}

void writePersistedCoolingPref(uint32_t perfMode, uint32_t coolMode) {
    const char *keyCStr = lgFanPrefKeyForPerfMode(perfMode);
    if (!keyCStr || !lgFanIsValidMode(coolMode)) {
        return;
    }
    CFStringRef domain = CFStringCreateWithCString(
        kCFAllocatorDefault, kLGFanHudPrefsDomain, kCFStringEncodingUTF8);
    CFStringRef key = CFStringCreateWithCString(
        kCFAllocatorDefault, keyCStr, kCFStringEncodingUTF8);
    int32_t modeInt = static_cast<int32_t>(coolMode);
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &modeInt);
    if (domain && key && num) {
        CFPreferencesSetAppValue(key, num, domain);
        CFPreferencesAppSynchronize(domain);
    }
    if (num) CFRelease(num);
    if (key) CFRelease(key);
    if (domain) CFRelease(domain);
}

} // namespace

// ============================================================================
// Custom CoreGraphics Sculpted 4-Blade Fan Rotor Layer (Retina Vector)
// ============================================================================

@interface LGFanRotorLayer : CALayer
@property (nonatomic, assign) CGFloat accentR;
@property (nonatomic, assign) CGFloat accentG;
@property (nonatomic, assign) CGFloat accentB;
@end

@implementation LGFanRotorLayer

- (void)drawInContext:(CGContextRef)ctx {
    const CGRect b = self.bounds;
    const CGFloat cx = CGRectGetMidX(b);
    const CGFloat cy = CGRectGetMidY(b);

    CGContextSaveGState(ctx);
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);

    // Subtle outer shroud ring
    CGContextSetRGBStrokeColor(ctx, self.accentR, self.accentG, self.accentB, 0.30);
    CGContextSetLineWidth(ctx, 1.25);
    CGContextAddArc(ctx, cx, cy, 21.5, 0.0, M_PI * 2.0, 0);
    CGContextStrokePath(ctx);

    // Sculpted 4-blade swept aerodynamic fan blades
    for (int i = 0; i < 4; ++i) {
        CGContextSaveGState(ctx);
        CGContextTranslateCTM(ctx, cx, cy);
        CGContextRotateCTM(ctx, static_cast<CGFloat>(i) * static_cast<CGFloat>(M_PI_2));

        CGMutablePathRef blade = CGPathCreateMutable();
        CGPathMoveToPoint(blade, nullptr, 1.0, 4.6);
        CGPathAddCurveToPoint(blade, nullptr, 5.6, 6.0, 11.8, 9.2, 13.8, 13.8);
        CGPathAddCurveToPoint(blade, nullptr, 13.2, 18.0, 7.6, 20.2, 2.4, 19.5);
        CGPathAddCurveToPoint(blade, nullptr, -2.6, 16.0, -4.6, 10.0, -3.2, 4.4);
        CGPathCloseSubpath(blade);

        CGContextAddPath(ctx, blade);
        CGContextSetRGBFillColor(ctx, self.accentR, self.accentG, self.accentB, 0.94);
        CGContextFillPath(ctx);

        CGContextAddPath(ctx, blade);
        CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, 0.22);
        CGContextSetLineWidth(ctx, 0.65);
        CGContextStrokePath(ctx);

        CGPathRelease(blade);
        CGContextRestoreGState(ctx);
    }

    // Central hub backing
    CGContextSetRGBFillColor(ctx, 0.06, 0.09, 0.15, 0.96);
    CGContextAddArc(ctx, cx, cy, 6.4, 0.0, M_PI * 2.0, 0);
    CGContextFillPath(ctx);

    // Central hub accent ring
    CGContextSetRGBStrokeColor(ctx, self.accentR, self.accentG, self.accentB, 0.95);
    CGContextSetLineWidth(ctx, 1.6);
    CGContextAddArc(ctx, cx, cy, 5.6, 0.0, M_PI * 2.0, 0);
    CGContextStrokePath(ctx);

    // Central luminous hub dot
    CGContextSetRGBFillColor(ctx,
                             0.45 + 0.55 * self.accentR,
                             0.45 + 0.55 * self.accentG,
                             0.45 + 0.55 * self.accentB,
                             0.98);
    CGContextAddArc(ctx, cx, cy, 2.2, 0.0, M_PI * 2.0, 0);
    CGContextFillPath(ctx);

    CGContextRestoreGState(ctx);
}

@end

// ============================================================================
// Left Circular Icon Badge (68 x 68 pt) hosting LGFanRotorLayer
// ============================================================================

@interface LGFanBadgeView : NSView {
    LGFanRotorLayer *_rotorLayer;
    CGFloat _accentR;
    CGFloat _accentG;
    CGFloat _accentB;
}
- (void)applyAccentR:(CGFloat)r g:(CGFloat)g b:(CGFloat)b spinDegrees:(CGFloat)deg;
@end

@implementation LGFanBadgeView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        _accentR = 0.22;
        _accentG = 0.74;
        _accentB = 0.97;

        _rotorLayer = [LGFanRotorLayer layer];
        _rotorLayer.bounds = CGRectMake(0.0, 0.0, 48.0, 48.0);
        _rotorLayer.anchorPoint = CGPointMake(0.5, 0.5);
        _rotorLayer.position = CGPointMake(NSMidX(self.bounds), NSMidY(self.bounds));
        _rotorLayer.contentsScale = NSScreen.mainScreen ? NSScreen.mainScreen.backingScaleFactor : 2.0;
        _rotorLayer.needsDisplayOnBoundsChange = NO;
        [self.layer addSublayer:_rotorLayer];
    }
    return self;
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    CGFloat scale = self.window ? self.window.backingScaleFactor : 2.0;
    if (scale < 1.0) {
        scale = 2.0;
    }
    _rotorLayer.contentsScale = scale;
    [_rotorLayer setNeedsDisplay];
}

- (void)applyAccentR:(CGFloat)r g:(CGFloat)g b:(CGFloat)b spinDegrees:(CGFloat)deg {
    _accentR = r;
    _accentG = g;
    _accentB = b;

    _rotorLayer.accentR = r;
    _rotorLayer.accentG = g;
    _rotorLayer.accentB = b;
    [_rotorLayer setNeedsDisplay];

    // Smooth ease-out clockwise spin; deg <= 0 keeps blades visibly stationary for Silent (fan off).
    [_rotorLayer removeAnimationForKey:@"lgFanRotorSpin"];
    if (deg > 0.0) {
        CABasicAnimation *spin = [CABasicAnimation animationWithKeyPath:@"transform.rotation.z"];
        spin.fromValue = @(0.0);
        spin.toValue = @(-deg * M_PI / 180.0);
        spin.duration = kHudRotorSpinDuration;
        spin.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseOut];
        spin.removedOnCompletion = YES;
        spin.fillMode = kCAFillModeRemoved;
        [_rotorLayer addAnimation:spin forKey:@"lgFanRotorSpin"];
    }

    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect inset = NSInsetRect(self.bounds, 1.5, 1.5);
    NSBezierPath *circle = [NSBezierPath bezierPathWithOvalInRect:inset];

    [srgbColor(_accentR, _accentG, _accentB, 0.16) setFill];
    [circle fill];

    [srgbColor(_accentR, _accentG, _accentB, 0.56) setStroke];
    circle.lineWidth = 1.5;
    [circle stroke];
}

@end

// ============================================================================
// Ambient Glow + Crisp 1.5 pt Rounded Border Overlay
// ============================================================================

@interface LGFanChromeOverlayView : NSView {
    CGFloat _accentR;
    CGFloat _accentG;
    CGFloat _accentB;
}
- (void)setAccentR:(CGFloat)r g:(CGFloat)g b:(CGFloat)b;
@end

@implementation LGFanChromeOverlayView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        _accentR = 0.22;
        _accentG = 0.74;
        _accentB = 0.97;
    }
    return self;
}

- (void)setAccentR:(CGFloat)r g:(CGFloat)g b:(CGFloat)b {
    _accentR = r;
    _accentG = g;
    _accentB = b;
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    if (!ctx) {
        return;
    }

    CGContextSaveGState(ctx);
    NSBezierPath *clipPath = [NSBezierPath bezierPathWithRoundedRect:self.bounds
                                                             xRadius:kHudCornerRadius
                                                             yRadius:kHudCornerRadius];
    [clipPath addClip];

    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (cs) {
        const CGFloat comps[8] = {
            _accentR, _accentG, _accentB, 0.16,
            _accentR, _accentG, _accentB, 0.00
        };
        const CGFloat locs[2] = { 0.0, 1.0 };
        CGGradientRef grad = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
        if (grad) {
            CGPoint glowCenter = CGPointMake(56.0, 108.0);
            CGContextDrawRadialGradient(ctx, grad, glowCenter, 4.0, glowCenter, 134.0, 0);
            CGGradientRelease(grad);
        }
        CGColorSpaceRelease(cs);
    }

    // Subtle horizontal divider above bottom segment bar
    [srgbColor(1.0, 1.0, 1.0, 0.11) setFill];
    NSRectFillUsingOperation(NSMakeRect(20.0, 55.0, NSWidth(self.bounds) - 40.0, 0.75),
                             NSCompositingOperationSourceOver);
    CGContextRestoreGState(ctx);

    // Crisp 1.5 pt accent-tinted glowing border
    NSRect borderRect = NSInsetRect(self.bounds, 0.75, 0.75);
    NSBezierPath *borderPath = [NSBezierPath bezierPathWithRoundedRect:borderRect
                                                               xRadius:kHudCornerRadius - 0.75
                                                               yRadius:kHudCornerRadius - 0.75];
    borderPath.lineWidth = 1.5;
    [srgbColor(_accentR, _accentG, _accentB, 0.65) setStroke];
    [borderPath stroke];
}

@end

// ============================================================================
// Compact 3-Bar (Perf) / 4-Bar (Cooling) Level Indicator
// ============================================================================

@interface LGFanLevelBarsView : NSView {
    uint32_t _level;
    uint32_t _count;
    CGFloat _accentR;
    CGFloat _accentG;
    CGFloat _accentB;
}
- (void)setLevel:(uint32_t)level count:(uint32_t)count r:(CGFloat)r g:(CGFloat)g b:(CGFloat)b;
@end

@implementation LGFanLevelBarsView

- (void)setLevel:(uint32_t)level count:(uint32_t)count r:(CGFloat)r g:(CGFloat)g b:(CGFloat)b {
    _level = level;
    _count = (count == 3u) ? 3u : 4u;
    _accentR = r;
    _accentG = g;
    _accentB = b;
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    const CGFloat barW = (_count == 3u) ? 4.5 : 3.5;
    const CGFloat gap  = (_count == 3u) ? 3.0 : 2.5;
    const CGFloat totalW = static_cast<CGFloat>(_count) * barW + static_cast<CGFloat>(_count - 1u) * gap;
    const CGFloat startX = std::max<CGFloat>(0.0, NSWidth(self.bounds) - totalW);

    const CGFloat heights3[3] = { 6.0, 10.0, 14.0 };
    const CGFloat heights4[4] = { 5.0, 8.0, 11.0, 14.0 };

    for (uint32_t i = 0; i < _count; ++i) {
        CGFloat x = startX + static_cast<CGFloat>(i) * (barW + gap);
        CGFloat h = (_count == 3u) ? heights3[i] : heights4[i];
        NSRect r = NSMakeRect(x, 1.0, barW, h);
        NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:r xRadius:1.5 yRadius:1.5];
        if (i < _level) {
            [srgbColor(_accentR, _accentG, _accentB, 0.96) setFill];
        } else {
            [srgbColor(1.0, 1.0, 1.0, 0.18) setFill];
        }
        [p fill];
    }
}

@end

// ============================================================================
// Bottom Segment Mode Pill View (shared by 3-seg Perf & 4-seg Cooling bars)
// ============================================================================

@interface LGFanSegmentItemView : NSView {
    NSTextField *_label;
    BOOL _active;
    CGFloat _accentR;
    CGFloat _accentG;
    CGFloat _accentB;
}
@property (nonatomic, assign, readonly) uint32_t modeValue;
- (instancetype)initWithFrame:(NSRect)frameRect mode:(uint32_t)mode title:(NSString *)title;
- (void)setActive:(BOOL)active accentR:(CGFloat)r g:(CGFloat)g b:(CGFloat)b;
@end

@implementation LGFanSegmentItemView

- (instancetype)initWithFrame:(NSRect)frameRect mode:(uint32_t)mode title:(NSString *)title {
    self = [super initWithFrame:frameRect];
    if (self) {
        _modeValue = mode;
        _label = [NSTextField labelWithString:title];
        _label.alignment = NSTextAlignmentCenter;
        _label.lineBreakMode = NSLineBreakByTruncatingTail;
        _label.font = [NSFont systemFontOfSize:11.0 weight:NSFontWeightMedium];
        _label.frame = NSMakeRect(3.0, 8.0, NSWidth(frameRect) - 6.0, 16.0);
        [self addSubview:_label];
    }
    return self;
}

- (void)setActive:(BOOL)active accentR:(CGFloat)r g:(CGFloat)g b:(CGFloat)b {
    _active = active;
    _accentR = r;
    _accentG = g;
    _accentB = b;

    if (active) {
        _label.font = [NSFont systemFontOfSize:11.2 weight:NSFontWeightBold];
        _label.textColor = srgbColor(0.05, 0.08, 0.14, 0.98);
    } else {
        _label.font = [NSFont systemFontOfSize:11.0 weight:NSFontWeightMedium];
        _label.textColor = srgbColor(1.0, 1.0, 1.0, 0.62);
    }
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect inset = NSInsetRect(self.bounds, 0.5, 0.5);
    NSBezierPath *pill = [NSBezierPath bezierPathWithRoundedRect:inset xRadius:10.0 yRadius:10.0];
    if (_active) {
        [srgbColor(_accentR, _accentG, _accentB, 0.96) setFill];
        [pill fill];
        [srgbColor(1.0, 1.0, 1.0, 0.30) setStroke];
        pill.lineWidth = 0.75;
        [pill stroke];
    } else {
        [srgbColor(1.0, 1.0, 1.0, 0.07) setFill];
        [pill fill];
        [srgbColor(1.0, 1.0, 1.0, 0.12) setStroke];
        pill.lineWidth = 0.75;
        [pill stroke];
    }
}

@end

// ============================================================================
// Rounded Pill Badge Label (for Mode Badge + Trigger Pill)
// ============================================================================

@interface LGFanPillView : NSView {
    NSTextField *_label;
    NSColor *_fillColor;
    NSColor *_borderColor;
    CGFloat _cornerRadius;
}
- (instancetype)initWithFontSize:(CGFloat)fontSize weight:(NSFontWeight)weight cornerRadius:(CGFloat)radius;
- (CGFloat)updateText:(NSString *)text
            textColor:(NSColor *)textColor
            fillColor:(NSColor *)fillColor
          borderColor:(NSColor *)borderColor
           horizontal:(CGFloat)hPad
               height:(CGFloat)height;
@end

@implementation LGFanPillView

- (instancetype)initWithFontSize:(CGFloat)fontSize weight:(NSFontWeight)weight cornerRadius:(CGFloat)radius {
    self = [super initWithFrame:NSMakeRect(0.0, 0.0, 40.0, 18.0)];
    if (self) {
        _cornerRadius = radius;
        _label = [NSTextField labelWithString:@""];
        _label.alignment = NSTextAlignmentCenter;
        _label.font = [NSFont systemFontOfSize:fontSize weight:weight];
        [self addSubview:_label];
    }
    return self;
}

- (CGFloat)updateText:(NSString *)text
            textColor:(NSColor *)textColor
            fillColor:(NSColor *)fillColor
          borderColor:(NSColor *)borderColor
           horizontal:(CGFloat)hPad
               height:(CGFloat)height {
    _label.stringValue = text ? text : @"";
    _label.textColor = textColor;
    _fillColor = fillColor;
    _borderColor = borderColor;

    [_label sizeToFit];
    CGSize ts = _label.frame.size;
    CGFloat totalW = std::ceil(ts.width) + hPad * 2.0;
    CGFloat labelY = std::floor((height - ts.height) * 0.5);
    _label.frame = NSMakeRect(hPad, labelY, std::ceil(ts.width), std::ceil(ts.height));

    NSRect f = self.frame;
    f.size = NSMakeSize(totalW, height);
    self.frame = f;
    [self setNeedsDisplay:YES];
    return totalW;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect inset = NSInsetRect(self.bounds, 0.5, 0.5);
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:inset
                                                         xRadius:_cornerRadius
                                                         yRadius:_cornerRadius];
    if (_fillColor) {
        [_fillColor setFill];
        [path fill];
    }
    if (_borderColor) {
        [_borderColor setStroke];
        path.lineWidth = 0.85;
        [path stroke];
    }
}

@end

// ============================================================================
// Non-Activating Borderless Floating HUD Panel
// ============================================================================

@interface LGFanHUDPanel : NSPanel
@end

@implementation LGFanHUDPanel

- (BOOL)canBecomeKeyWindow {
    return NO;
}

- (BOOL)canBecomeMainWindow {
    return NO;
}

@end

// ============================================================================
// Dual-Dimension HUD Presentation Controller (v0.3.0)
// ============================================================================

@interface LGFanHUDController : NSObject {
    LGFanHUDPanel *_panel;
    NSView *_cardContainer;
    NSVisualEffectView *_effectView;
    LGFanChromeOverlayView *_chromeOverlay;
    LGFanBadgeView *_badgeView;

    NSTextField *_eyebrowLabel;
    LGFanPillView *_triggerPill;
    LGFanLevelBarsView *_levelBars;

    NSTextField *_titleLabel;
    LGFanPillView *_modeBadgePill;

    NSTextField *_primaryContextLabel;
    NSTextField *_secondaryContextLabel;

    NSArray<LGFanSegmentItemView *> *_coolSegments;
    NSArray<LGFanSegmentItemView *> *_perfSegments;

    NSTimer *_dismissTimer;
    BOOL _isVisible;
    BOOL _isFadingOut;
    uint64_t _presentationToken;
    NSTimeInterval _displayDuration;
    BOOL _exitOnDismiss;
}

- (instancetype)initWithDuration:(NSTimeInterval)duration exitOnDismiss:(BOOL)exitOnDismiss;
- (void)showWithEvent:(const LGGramFanAsyncEvent &)event;
- (void)hideImmediately;

@end

@implementation LGFanHUDController

- (instancetype)initWithDuration:(NSTimeInterval)duration exitOnDismiss:(BOOL)exitOnDismiss {
    self = [super init];
    if (self) {
        _displayDuration = (duration > 0.2) ? duration : kHudDefaultDuration;
        _exitOnDismiss = exitOnDismiss;
        [self buildPanel];
    }
    return self;
}

- (void)buildPanel {
    NSRect frame = NSMakeRect(0.0, 0.0, kHudWidth, kHudHeight);
    _panel = [[LGFanHUDPanel alloc] initWithContentRect:frame
                                              styleMask:(NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel)
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    _panel.opaque = NO;
    _panel.backgroundColor = [NSColor clearColor];
    _panel.hasShadow = YES;
    _panel.ignoresMouseEvents = YES;
    _panel.hidesOnDeactivate = NO;
    _panel.releasedWhenClosed = NO;
    _panel.movable = NO;
    _panel.animationBehavior = NSWindowAnimationBehaviorNone;
    _panel.level = static_cast<NSWindowLevel>(CGWindowLevelForKey(kCGOverlayWindowLevelKey));
    _panel.collectionBehavior = (NSWindowCollectionBehaviorCanJoinAllSpaces |
                                 NSWindowCollectionBehaviorFullScreenAuxiliary |
                                 NSWindowCollectionBehaviorStationary |
                                 NSWindowCollectionBehaviorIgnoresCycle);

    NSView *root = [[NSView alloc] initWithFrame:frame];
    root.wantsLayer = YES;
    _panel.contentView = root;

    _cardContainer = [[NSView alloc] initWithFrame:frame];
    _cardContainer.wantsLayer = YES;
    [root addSubview:_cardContainer];

    _effectView = [[NSVisualEffectView alloc] initWithFrame:frame];
    _effectView.material = NSVisualEffectMaterialHUDWindow;
    _effectView.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    _effectView.state = NSVisualEffectStateActive;
    _effectView.appearance = [NSAppearance appearanceNamed:NSAppearanceNameVibrantDark];
    _effectView.wantsLayer = YES;
    _effectView.layer.cornerRadius = kHudCornerRadius;
    _effectView.layer.masksToBounds = YES;
    [_cardContainer addSubview:_effectView];

    // Ambient glow + divider + 1.5pt glowing accent border
    _chromeOverlay = [[LGFanChromeOverlayView alloc] initWithFrame:frame];
    [_effectView addSubview:_chromeOverlay];

    // Left 68 x 68 circular icon badge
    _badgeView = [[LGFanBadgeView alloc] initWithFrame:NSMakeRect(22.0, 74.0, 68.0, 68.0)];
    [_effectView addSubview:_badgeView];

    // Row 1: Eyebrow + Trigger pill + 3/4-bar level indicator
    _eyebrowLabel = [NSTextField labelWithString:@""];
    _eyebrowLabel.frame = NSMakeRect(104.0, 139.0, 195.0, 15.0);
    [_effectView addSubview:_eyebrowLabel];

    _triggerPill = [[LGFanPillView alloc] initWithFontSize:9.5 weight:NSFontWeightBold cornerRadius:6.0];
    [_effectView addSubview:_triggerPill];

    _levelBars = [[LGFanLevelBarsView alloc] initWithFrame:NSMakeRect(kHudWidth - 20.0 - 24.0, 139.0, 24.0, 16.0)];
    [_effectView addSubview:_levelBars];

    // Row 2: Bold 22.5 pt Chinese Title + English Mode Badge Pill
    _titleLabel = [NSTextField labelWithString:@""];
    _titleLabel.font = [NSFont systemFontOfSize:22.5 weight:NSFontWeightBold];
    _titleLabel.textColor = srgbColor(1.0, 1.0, 1.0, 0.98);
    _titleLabel.frame = NSMakeRect(104.0, 105.0, 180.0, 29.0);
    [_effectView addSubview:_titleLabel];

    _modeBadgePill = [[LGFanPillView alloc] initWithFontSize:10.0 weight:NSFontWeightHeavy cornerRadius:7.0];
    [_effectView addSubview:_modeBadgePill];

    // Row 3a: Primary telemetry / cross-dimension context line
    _primaryContextLabel = [NSTextField labelWithString:@""];
    _primaryContextLabel.font = [NSFont monospacedDigitSystemFontOfSize:12.0 weight:NSFontWeightMedium];
    _primaryContextLabel.textColor = srgbColor(1.0, 1.0, 1.0, 0.86);
    _primaryContextLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    _primaryContextLabel.frame = NSMakeRect(104.0, 83.0, kHudWidth - 104.0 - 18.0, 17.0);
    [_effectView addSubview:_primaryContextLabel];

    // Row 3b: Secondary confirmation / subtitle line
    _secondaryContextLabel = [NSTextField labelWithString:@""];
    _secondaryContextLabel.font = [NSFont monospacedDigitSystemFontOfSize:11.5 weight:NSFontWeightMedium];
    _secondaryContextLabel.textColor = srgbColor(1.0, 1.0, 1.0, 0.64);
    _secondaryContextLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    _secondaryContextLabel.frame = NSMakeRect(104.0, 64.0, kHudWidth - 104.0 - 18.0, 16.0);
    [_effectView addSubview:_secondaryContextLabel];

    const CGFloat barX   = 20.0;
    const CGFloat barY   = 13.0;
    const CGFloat barH   = 33.0;
    const CGFloat gap    = 6.0;
    const CGFloat totalW = kHudWidth - barX * 2.0;

    // Bottom 4-segment cooling mode bar (true 16Z90RS BIOS order): Silent(0x33) | Low(0x11, 400MHz) | Normal(0x00) | High(0x22)
    {
        const uint32_t orderedCool[4] = {
            kLGFanModeSilent, kLGFanModeLow, kLGFanModeNormal, kLGFanModeHigh
        };
        const CGFloat segW = std::floor((totalW - gap * 3.0) / 4.0);
        NSMutableArray<LGFanSegmentItemView *> *arr = [NSMutableArray arrayWithCapacity:4];
        for (int i = 0; i < 4; ++i) {
            ModeVisualSpec sp = specForCoolingMode(orderedCool[i]);
            CGFloat x = barX + static_cast<CGFloat>(i) * (segW + gap);
            LGFanSegmentItemView *seg = [[LGFanSegmentItemView alloc]
                initWithFrame:NSMakeRect(x, barY, segW, barH)
                         mode:orderedCool[i]
                        title:[NSString stringWithUTF8String:sp.segmentLabel]];
            [_effectView addSubview:seg];
            [arr addObject:seg];
        }
        _coolSegments = [arr copy];
    }

    // Bottom 3-segment performance mode bar: Eco | Balanced | Performance
    {
        const uint32_t orderedPerf[3] = {
            kLGFanPerfEco, kLGFanPerfBalanced, kLGFanPerfPerformance
        };
        const CGFloat segW = std::floor((totalW - gap * 2.0) / 3.0);
        NSMutableArray<LGFanSegmentItemView *> *arr = [NSMutableArray arrayWithCapacity:3];
        for (int i = 0; i < 3; ++i) {
            ModeVisualSpec sp = specForPerfMode(orderedPerf[i], kLGFanModeLow);
            CGFloat x = barX + static_cast<CGFloat>(i) * (segW + gap);
            LGFanSegmentItemView *seg = [[LGFanSegmentItemView alloc]
                initWithFrame:NSMakeRect(x, barY, segW, barH)
                         mode:orderedPerf[i]
                        title:[NSString stringWithUTF8String:sp.segmentLabel]];
            seg.hidden = YES;
            [_effectView addSubview:seg];
            [arr addObject:seg];
        }
        _perfSegments = [arr copy];
    }
}

- (NSScreen *)targetScreenForCursor {
    NSPoint mouseLoc = [NSEvent mouseLocation];
    for (NSScreen *scr in [NSScreen screens]) {
        if (NSPointInRect(mouseLoc, scr.frame)) {
            return scr;
        }
    }
    if ([NSScreen mainScreen]) {
        return [NSScreen mainScreen];
    }
    return [NSScreen screens].firstObject;
}

- (void)positionPanelOnTargetScreen {
    NSScreen *screen = [self targetScreenForCursor];
    if (!screen) {
        return;
    }
    NSRect frame = screen.frame;
    NSRect visible = screen.visibleFrame;

    CGFloat x = std::round(NSMinX(frame) + (NSWidth(frame) - kHudWidth) * 0.5);
    CGFloat desiredY = std::round(NSMinY(frame) + NSHeight(frame) * 0.18 - kHudHeight * 0.5);
    CGFloat minY = NSMinY(visible) + 22.0;
    CGFloat maxY = NSMaxY(visible) - kHudHeight - 22.0;
    CGFloat y = desiredY;
    if (y < minY) {
        y = minY;
    }
    if (maxY >= minY && y > maxY) {
        y = maxY;
    }

    [_panel setFrameOrigin:NSMakePoint(x, y)];
}

- (void)setEyebrowText:(NSString *)text accentR:(CGFloat)r g:(CGFloat)g b:(CGFloat)b {
    NSMutableAttributedString *attr = [[NSMutableAttributedString alloc]
        initWithString:text
            attributes:@{
                NSFontAttributeName: [NSFont systemFontOfSize:10.0 weight:NSFontWeightSemibold],
                NSForegroundColorAttributeName: srgbColor(0.60 + 0.40 * r, 0.60 + 0.40 * g, 0.60 + 0.40 * b, 0.78),
                NSKernAttributeName: @(0.8)
            }];
    _eyebrowLabel.attributedStringValue = attr;
}

- (NSString *)formatPerfPrimaryTelemetry:(const LGGramFanAsyncEvent &)event {
    NSMutableArray<NSString *> *parts = [NSMutableArray arrayWithCapacity:4];
    NSString *coolZh = [NSString stringWithUTF8String:lgFanModeShortZh(event.coolingMode)];
    if (event.coolingMode == kLGFanModeLow) {
        [parts addObject:[NSString stringWithFormat:@"冷却: %@(400MHz)", coolZh]];
    } else if (event.coolingMode == kLGFanModeSilent) {
        [parts addObject:[NSString stringWithFormat:@"冷却: %@(停转)", coolZh]];
    } else {
        [parts addObject:[NSString stringWithFormat:@"冷却: %@", coolZh]];
    }
    if (event.pl1Watts > 0u) {
        [parts addObject:[NSString stringWithFormat:@"PL1 %uW", event.pl1Watts]];
    }
    if (event.cpuPkgTempC >= 0) {
        [parts addObject:[NSString stringWithFormat:@"CPU %d°C", static_cast<int>(event.cpuPkgTempC)]];
    }
    if (event.ecTmp1C >= 0) {
        [parts addObject:[NSString stringWithFormat:@"机身 %d°C", static_cast<int>(event.ecTmp1C)]];
    }
    return [parts componentsJoinedByString:@" · "];
}

- (NSString *)formatCoolingPrimaryTelemetry:(const LGGramFanAsyncEvent &)event {
    NSMutableArray<NSString *> *parts = [NSMutableArray arrayWithCapacity:4];
    const uint32_t perf = lgFanIsValidPerfMode(event.perfMode) ? event.perfMode : kLGFanPerfBalanced;
    NSString *perfZh = [NSString stringWithUTF8String:lgFanPerfModeShortZh(perf)];
    if (event.pl1Watts > 0u) {
        [parts addObject:[NSString stringWithFormat:@"性能: %@(%uW)", perfZh, event.pl1Watts]];
    } else {
        [parts addObject:[NSString stringWithFormat:@"性能: %@", perfZh]];
    }
    const std::string fanSeg = lgFanFormatHudFanSegment(event.fanRpm);
    [parts addObject:[NSString stringWithUTF8String:fanSeg.c_str()]];
    if (event.cpuPkgTempC >= 0) {
        [parts addObject:[NSString stringWithFormat:@"CPU %d°C", static_cast<int>(event.cpuPkgTempC)]];
    }
    if (event.ecTmp1C >= 0) {
        [parts addObject:[NSString stringWithFormat:@"机身 %d°C", static_cast<int>(event.ecTmp1C)]];
    }
    return [parts componentsJoinedByString:@" · "];
}

- (void)applyVisualsForEvent:(const LGGramFanAsyncEvent &)event {
    const BOOL isPerfHud = (event.changeKind == kLGFanChangePerformance);
    const uint32_t validPerf = lgFanIsValidPerfMode(event.perfMode) ? event.perfMode : kLGFanPerfBalanced;
    const uint32_t validCool = lgFanIsValidMode(event.coolingMode) ? event.coolingMode : kLGFanModeNormal;

    ModeVisualSpec spec = isPerfHud
        ? specForPerfMode(validPerf, validCool)
        : specForCoolingMode(validCool);

    [_chromeOverlay setAccentR:spec.r g:spec.g b:spec.b];
    // Rotor spin always reflects active coolingMode speed
    [_badgeView applyAccentR:spec.r g:spec.g b:spec.b spinDegrees:spec.spinDegrees];
    [_levelBars setLevel:spec.barLevel count:spec.barCount r:spec.r g:spec.g b:spec.b];

    // Row 1: Eyebrow + Trigger pill + Level bars
    [self setEyebrowText:(isPerfHud ? @"性能模式 · PERFORMANCE" : @"冷却模式 · COOLING")
                 accentR:spec.r g:spec.g b:spec.b];

    NSString *triggerTag = [NSString stringWithUTF8String:lgFanTriggerHudTag(event.triggerSource)];
    CGFloat triggerW = [_triggerPill updateText:triggerTag
                                      textColor:srgbColor(1.0, 1.0, 1.0, 0.86)
                                      fillColor:srgbColor(1.0, 1.0, 1.0, 0.10)
                                    borderColor:srgbColor(1.0, 1.0, 1.0, 0.18)
                                     horizontal:7.0
                                         height:17.0];
    CGFloat barsX = kHudWidth - 20.0 - 24.0;
    _levelBars.frame = NSMakeRect(barsX, 139.0, 24.0, 16.0);
    _triggerPill.frame = NSMakeRect(barsX - 8.0 - triggerW, 138.0, triggerW, 17.0);

    // Row 2: Title + English Mode Badge Pill
    _titleLabel.stringValue = [NSString stringWithUTF8String:spec.titleZh];
    [_titleLabel sizeToFit];
    NSRect titleFrame = _titleLabel.frame;
    titleFrame.origin = NSMakePoint(104.0, 105.0);
    _titleLabel.frame = titleFrame;

    NSString *badgeText = [NSString stringWithUTF8String:spec.badgeEn];
    CGFloat badgeW = [_modeBadgePill updateText:badgeText
                                      textColor:srgbColor(spec.r, spec.g, spec.b, 0.98)
                                      fillColor:srgbColor(spec.r, spec.g, spec.b, 0.20)
                                    borderColor:srgbColor(spec.r, spec.g, spec.b, 0.65)
                                     horizontal:9.0
                                         height:20.0];
    CGFloat badgeX = NSMaxX(titleFrame) + 9.0;
    CGFloat badgeY = NSMinY(titleFrame) + std::floor((NSHeight(titleFrame) - 20.0) * 0.5) - 1.0;
    _modeBadgePill.frame = NSMakeRect(badgeX, badgeY, badgeW, 20.0);

    // Row 3a & 3b: Cross-dimension telemetry + binding confirmation
    if (isPerfHud) {
        _primaryContextLabel.stringValue = [self formatPerfPrimaryTelemetry:event];
        NSString *subZh = [NSString stringWithUTF8String:spec.subtitleZh];
        if (event.pl2Watts > 0u) {
            _secondaryContextLabel.stringValue = [NSString stringWithFormat:@"%@ · PL2 %uW",
                                                  subZh, event.pl2Watts];
        } else {
            _secondaryContextLabel.stringValue = subZh;
        }
        _secondaryContextLabel.textColor = srgbColor(1.0, 1.0, 1.0, 0.64);
    } else {
        _primaryContextLabel.stringValue = [self formatCoolingPrimaryTelemetry:event];
        NSString *perfZh = [NSString stringWithUTF8String:lgFanPerfModeShortZh(validPerf)];
        if (validCool == kLGFanModeLow) {
            _secondaryContextLabel.stringValue =
                [NSString stringWithFormat:@"EC 硬件锁频 400MHz · 已为「%@」记住", perfZh];
        } else if (validCool == kLGFanModeSilent) {
            _secondaryContextLabel.stringValue =
                [NSString stringWithFormat:@"风扇停转零风噪 · 已为「%@」记住", perfZh];
        } else {
            _secondaryContextLabel.stringValue =
                [NSString stringWithFormat:@"已为「%@」记住此冷却档", perfZh];
        }
        _secondaryContextLabel.textColor = srgbColor(0.55 + 0.45 * spec.r,
                                                     0.55 + 0.45 * spec.g,
                                                     0.55 + 0.45 * spec.b,
                                                     0.86);
    }

    // Bottom segment bar (3 segments for Performance, 4 segments for Cooling)
    for (LGFanSegmentItemView *seg in _perfSegments) {
        seg.hidden = !isPerfHud;
        if (isPerfHud) {
            [seg setActive:(seg.modeValue == validPerf) accentR:spec.r g:spec.g b:spec.b];
        }
    }
    for (LGFanSegmentItemView *seg in _coolSegments) {
        seg.hidden = isPerfHud;
        if (!isPerfHud) {
            [seg setActive:(seg.modeValue == validCool) accentR:spec.r g:spec.g b:spec.b];
        }
    }
}

- (void)showWithEvent:(const LGGramFanAsyncEvent &)event {
    _presentationToken += 1;

    if (_dismissTimer) {
        [_dismissTimer invalidate];
        _dismissTimer = nil;
    }

    [self applyVisualsForEvent:event];

    if (!_isVisible) {
        [self positionPanelOnTargetScreen];
        _panel.alphaValue = 0.0;
        [_panel orderFrontRegardless];

        CALayer *cardLayer = _cardContainer.layer;
        if (cardLayer) {
            [cardLayer removeAnimationForKey:@"lgFanHudScaleIn"];
            CGFloat cx = kHudWidth * 0.5;
            CGFloat cy = kHudHeight * 0.5;
            CATransform3D startTransform = CATransform3DIdentity;
            startTransform = CATransform3DTranslate(startTransform, cx, cy, 0.0);
            startTransform = CATransform3DScale(startTransform, 0.96, 0.96, 1.0);
            startTransform = CATransform3DTranslate(startTransform, -cx, -cy, 0.0);

            CABasicAnimation *scaleAnim = [CABasicAnimation animationWithKeyPath:@"transform"];
            scaleAnim.fromValue = [NSValue valueWithCATransform3D:startTransform];
            scaleAnim.toValue = [NSValue valueWithCATransform3D:CATransform3DIdentity];
            scaleAnim.duration = kHudShowAnimDuration;
            scaleAnim.timingFunction = [CAMediaTimingFunction functionWithControlPoints:0.20f :0.90f :0.30f :1.0f];
            scaleAnim.removedOnCompletion = YES;
            scaleAnim.fillMode = kCAFillModeRemoved;
            [cardLayer addAnimation:scaleAnim forKey:@"lgFanHudScaleIn"];
        }

        [NSAnimationContext runAnimationGroup:^(NSAnimationContext *ctx) {
            ctx.duration = kHudShowAnimDuration;
            ctx.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseOut];
            self->_panel.animator.alphaValue = 1.0;
        } completionHandler:nil];

        _isVisible = YES;
        _isFadingOut = NO;
    } else if (_isFadingOut) {
        _isFadingOut = NO;
        [NSAnimationContext runAnimationGroup:^(NSAnimationContext *ctx) {
            ctx.duration = 0.10;
            ctx.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseOut];
            self->_panel.animator.alphaValue = 1.0;
        } completionHandler:nil];
    } else {
        _panel.alphaValue = 1.0;
    }

    _dismissTimer = [NSTimer scheduledTimerWithTimeInterval:_displayDuration
                                                     target:self
                                                   selector:@selector(onDismissTimerFired:)
                                                   userInfo:@(_presentationToken)
                                                    repeats:NO];
}

- (void)onDismissTimerFired:(NSTimer *)timer {
    uint64_t timerToken = [timer.userInfo unsignedLongLongValue];
    if (timerToken != _presentationToken) {
        return;
    }
    _dismissTimer = nil;
    _isFadingOut = YES;

    uint64_t expectedToken = _presentationToken;
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext *ctx) {
        ctx.duration = kHudFadeOutDuration;
        ctx.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseInEaseOut];
        self->_panel.animator.alphaValue = 0.0;
    } completionHandler:^{
        if (self->_presentationToken == expectedToken) {
            [self->_panel orderOut:nil];
            self->_isVisible = NO;
            self->_isFadingOut = NO;
            if (self->_exitOnDismiss) {
                [NSApp terminate:nil];
            }
        }
    }];
}

- (void)hideImmediately {
    _presentationToken += 1;
    if (_dismissTimer) {
        [_dismissTimer invalidate];
        _dismissTimer = nil;
    }
    [_panel orderOut:nil];
    _isVisible = NO;
    _isFadingOut = NO;
}

@end

// ============================================================================
// Application Delegate (Daemon & Preview Coordinator)
// ============================================================================

@interface LGFanHudAppDelegate : NSObject <NSApplicationDelegate> {
    LGFanHUDController *_hudController;
    LGFanDriverBridge *_driverBridge;
    LGFanCarbonF1HotKey *_f1HotKey;
    dispatch_source_t _sigIntSource;
    dispatch_source_t _sigTermSource;
    uint64_t _lastFnF1DispatchNs;

    BOOL _previewMode;
    uint32_t _previewChangeKind;
    uint32_t _previewCoolMode;
    uint32_t _previewPerfMode;
    uint32_t _previewTrigger;
    NSTimeInterval _duration;
}
- (instancetype)initPreview:(BOOL)isPreview
                 changeKind:(uint32_t)changeKind
                   coolMode:(uint32_t)coolMode
                   perfMode:(uint32_t)perfMode
                    trigger:(uint32_t)trigger
                   duration:(NSTimeInterval)duration;
- (void)reevaluateF1HotkeyForReason:(const char *)reason;
- (void)syncPersistedCoolingMapToDriver:(const char *)reason;
- (void)dispatchFnF1WithForceCooling:(BOOL)forceCooling;
@end

@implementation LGFanHudAppDelegate

- (instancetype)initPreview:(BOOL)isPreview
                 changeKind:(uint32_t)changeKind
                   coolMode:(uint32_t)coolMode
                   perfMode:(uint32_t)perfMode
                    trigger:(uint32_t)trigger
                   duration:(NSTimeInterval)duration {
    self = [super init];
    if (self) {
        _previewMode = isPreview;
        _previewChangeKind = changeKind;
        _previewCoolMode = coolMode;
        _previewPerfMode = perfMode;
        _previewTrigger = trigger;
        _duration = duration;
        _lastFnF1DispatchNs = 0;
    }
    return self;
}

- (void)dealloc {
    if (_f1HotKey) {
        delete _f1HotKey;
        _f1HotKey = nullptr;
    }
    if (_driverBridge) {
        delete _driverBridge;
        _driverBridge = nullptr;
    }
}

- (void)installSignalHandlers {
    std::signal(SIGINT, SIG_IGN);
    std::signal(SIGTERM, SIG_IGN);

    __weak typeof(self) weakSelf = self;
    dispatch_source_t (^makeSigSource)(int) = ^dispatch_source_t(int sig) {
        dispatch_source_t src = dispatch_source_create(
            DISPATCH_SOURCE_TYPE_SIGNAL, static_cast<uintptr_t>(sig), 0, dispatch_get_main_queue());
        dispatch_source_set_event_handler(src, ^{
            __strong typeof(weakSelf) strongSelf = weakSelf;
            if (strongSelf) {
                [NSApp terminate:nil];
            }
        });
        dispatch_resume(src);
        return src;
    };

    _sigIntSource = makeSigSource(SIGINT);
    _sigTermSource = makeSigSource(SIGTERM);
}

- (void)dispatchFnF1WithForceCooling:(BOOL)forceCooling {
    if (!_driverBridge || !_driverBridge->isConnected()) {
        return;
    }

    uint64_t nowNs = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    if (_lastFnF1DispatchNs != 0 && (nowNs - _lastFnF1DispatchNs) < kFnF1DebounceNs) {
        return;
    }
    _lastFnF1DispatchNs = nowNs;

    // Zero-TCC modifier state check (Option/Shift/Control -> cycle cooling, bare -> cycle perf)
    CGEventFlags flags = CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState);
    const bool requestCooling = forceCooling || lgFanModifiersRequestCooling(static_cast<uint64_t>(flags));
    if (requestCooling) {
        _driverBridge->cycleCoolingMode(true, kLGFanTriggerHotkeyModFnF1, nullptr);
    } else {
        _driverBridge->cyclePerfMode(true, kLGFanTriggerHotkeyFnF1, nullptr);
    }
}

- (void)syncPersistedCoolingMapToDriver:(const char *)reason {
    if (!_driverBridge || !_driverBridge->isConnected()) {
        return;
    }
    CFStringRef domain = CFStringCreateWithCString(
        kCFAllocatorDefault, kLGFanHudPrefsDomain, kCFStringEncodingUTF8);
    if (domain) {
        CFPreferencesAppSynchronize(domain);
        CFRelease(domain);
    }

    for (uint32_t perfIdx = 0; perfIdx < kLGFanPerfCount; ++perfIdx) {
        uint32_t coolMode = kLGFanModeLow;
        if (readPersistedCoolingPref(perfIdx, coolMode)) {
            if (_driverBridge->setPerfCoolingMap(perfIdx, coolMode, true, false)) {
                std::fprintf(stderr, "[lgfan-hud] Synced cooling map (%s): %s -> %s\n",
                             reason ? reason : "prefs",
                             lgFanPerfModeKey(perfIdx),
                             lgFanModeKey(coolMode));
            }
        }
    }
    std::fflush(stderr);
}

- (void)reevaluateF1HotkeyForReason:(const char *)reason {
    if (!_f1HotKey) {
        return;
    }

    uint32_t prefMode = readF1HotkeyModePreference();
    bool connected = (_driverBridge != nullptr && _driverBridge->isConnected());
    bool hasDiag = false;
    uint8_t ec73Fnlk = 0;

    if (prefMode == kLGFanF1ModeAuto && connected) {
        LGGramFanDiag diag{};
        if (_driverBridge->getDiag(diag)) {
            hasDiag = true;
            ec73Fnlk = diag.ec73Fnlk;
        }
    }

    bool shouldArm = lgFanShouldRegisterF1Hotkey(prefMode, connected, hasDiag, ec73Fnlk);
    char detail[128];
    if (prefMode == kLGFanF1ModeAuto) {
        std::snprintf(detail, sizeof(detail), "%s:pref=auto,conn=%d,diag=%d,fnlk=%u(0x%02X)",
                      reason ? reason : "eval",
                      connected ? 1 : 0,
                      hasDiag ? 1 : 0,
                      lgFanDecodeFnlkBit(ec73Fnlk) ? 1u : 0u,
                      ec73Fnlk);
    } else {
        std::snprintf(detail, sizeof(detail), "%s:pref=%s",
                      reason ? reason : "eval",
                      lgFanF1HotkeyModeKey(prefMode));
    }
    _f1HotKey->setRegistered(shouldArm, detail);
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;

    [self installSignalHandlers];
    _hudController = [[LGFanHUDController alloc] initWithDuration:_duration exitOnDismiss:_previewMode];

    if (_previewMode) {
        LGGramFanAsyncEvent ev = (_previewChangeKind == kLGFanChangePerformance)
            ? lgFanSampleEventForPerf(_previewPerfMode, _previewTrigger)
            : lgFanSampleEventForCooling(_previewCoolMode, _previewPerfMode, _previewTrigger);
        [_hudController showWithEvent:ev];
        return;
    }

    // 1) Subscribe to NSDistributedNotificationCenter for `lgfan osd-test` and live prefs reload
    NSDistributedNotificationCenter *distCenter = [NSDistributedNotificationCenter defaultCenter];
    [distCenter addObserver:self
                   selector:@selector(onDistributedOsdNotification:)
                       name:[NSString stringWithUTF8String:kLGFanOsdNotificationName]
                     object:nil
         suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];

    [distCenter addObserver:self
                   selector:@selector(onReloadPrefsNotification:)
                       name:[NSString stringWithUTF8String:kLGFanReloadPrefsNotificationName]
                     object:nil
         suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];

    // Re-evaluate EC FNLK on system wake (event-driven, zero idle wakeups)
    [[[NSWorkspace sharedWorkspace] notificationCenter]
        addObserver:self
           selector:@selector(onSystemDidWake:)
               name:NSWorkspaceDidWakeNotification
             object:nil];

    // 2) Zero-TCC Carbon global F1 fallback handler
    __weak typeof(self) weakSelf = self;
    _f1HotKey = new LGFanCarbonF1HotKey([weakSelf](bool forceCooling) {
        __strong typeof(weakSelf) strongSelf = weakSelf;
        if (strongSelf) {
            [strongSelf dispatchFnF1WithForceCooling:forceCooling];
        }
    });

    [self reevaluateF1HotkeyForReason:"startup"];

    // 3) Start strictly event-driven IOKit driver bridge
    _driverBridge = new LGFanDriverBridge(
        [weakSelf](const LGGramFanAsyncEvent &ev) {
            LGGramFanAsyncEvent copyEv = ev;
            dispatch_async(dispatch_get_main_queue(), ^{
                __strong typeof(weakSelf) strongSelf = weakSelf;
                if (!strongSelf) {
                    return;
                }
                // Raw Fn+F1 from kernel: classify modifiers via zero-TCC CGEventSourceFlagsState
                if (copyEv.changeKind == kLGFanChangeRawFnF1) {
                    [strongSelf dispatchFnF1WithForceCooling:NO];
                    return;
                }
                // Persist per-performance cooling binding on any cooling mode change
                if (copyEv.changeKind == kLGFanChangeCooling &&
                    lgFanIsValidPerfMode(copyEv.perfMode) &&
                    lgFanIsValidMode(copyEv.coolingMode)) {
                    writePersistedCoolingPref(copyEv.perfMode, copyEv.coolingMode);
                }
                if (strongSelf->_hudController) {
                    [strongSelf->_hudController showWithEvent:copyEv];
                }
            });
        },
        [weakSelf](bool connected) {
            __strong typeof(weakSelf) strongSelf = weakSelf;
            if (!strongSelf) {
                return;
            }
            if (connected) {
                [strongSelf syncPersistedCoolingMapToDriver:"driver-connect"];
                [strongSelf reevaluateF1HotkeyForReason:"driver-connect"];
            } else if (strongSelf->_f1HotKey) {
                strongSelf->_f1HotKey->setRegistered(false, "driver-disconnect");
            }
        });
    _driverBridge->start();
}

- (void)onReloadPrefsNotification:(NSNotification *)notification {
    (void)notification;
    dispatch_async(dispatch_get_main_queue(), ^{
        [self syncPersistedCoolingMapToDriver:"reloadprefs"];
        [self reevaluateF1HotkeyForReason:"reloadprefs"];
    });
}

- (void)onSystemDidWake:(NSNotification *)notification {
    (void)notification;
    dispatch_async(dispatch_get_main_queue(), ^{
        [self reevaluateF1HotkeyForReason:"wake"];
    });
}

- (void)applicationWillTerminate:(NSNotification *)notification {
    (void)notification;
    if (!_previewMode) {
        [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
        [[[NSWorkspace sharedWorkspace] notificationCenter] removeObserver:self];
    }
    if (_f1HotKey) {
        _f1HotKey->shutdown();
        delete _f1HotKey;
        _f1HotKey = nullptr;
    }
    if (_driverBridge) {
        _driverBridge->stop();
        delete _driverBridge;
        _driverBridge = nullptr;
    }
    [_hudController hideImmediately];
}

static int32_t parseDictInt(NSDictionary *dict, const char *keyStr, int32_t fallback) {
    if (!dict) {
        return fallback;
    }
    id val = dict[[NSString stringWithUTF8String:keyStr]];
    if ([val isKindOfClass:[NSNumber class]]) {
        return [static_cast<NSNumber *>(val) intValue];
    }
    if ([val isKindOfClass:[NSString class]]) {
        return [static_cast<NSString *>(val) intValue];
    }
    return fallback;
}

- (void)onDistributedOsdNotification:(NSNotification *)notification {
    NSDictionary *info = notification.userInfo;

    uint32_t changeKind = kLGFanChangeCooling;
    if (info) {
        id kindVal = info[[NSString stringWithUTF8String:kLGFanOsdKeyChangeKind]];
        if ([kindVal isKindOfClass:[NSNumber class]]) {
            uint32_t k = [static_cast<NSNumber *>(kindVal) unsignedIntValue];
            changeKind = (k == kLGFanChangePerformance) ? kLGFanChangePerformance : kLGFanChangeCooling;
        } else if ([kindVal isKindOfClass:[NSString class]]) {
            std::string ks = lgFanLowerAscii([static_cast<NSString *>(kindVal) UTF8String]);
            if (ks == "perf" || ks == "performance" || ks == "1") {
                changeKind = kLGFanChangePerformance;
            }
        }
    }

    uint32_t perfMode = kLGFanPerfBalanced;
    if (info) {
        id perfVal = info[[NSString stringWithUTF8String:kLGFanOsdKeyPerfMode]];
        if ([perfVal isKindOfClass:[NSNumber class]]) {
            uint32_t p = [static_cast<NSNumber *>(perfVal) unsignedIntValue];
            if (lgFanIsValidPerfMode(p)) {
                perfMode = p;
            }
        } else if ([perfVal isKindOfClass:[NSString class]]) {
            uint32_t parsed = kLGFanPerfBalanced;
            if (lgFanParsePerfMode([static_cast<NSString *>(perfVal) UTF8String], parsed)) {
                perfMode = parsed;
            }
        }
    }

    uint32_t coolMode = lgGramDefaultCoolingForPerf(perfMode);
    if (info) {
        id modeVal = info[[NSString stringWithUTF8String:kLGFanOsdKeyMode]];
        if ([modeVal isKindOfClass:[NSNumber class]]) {
            uint32_t m = [static_cast<NSNumber *>(modeVal) unsignedIntValue];
            if (lgFanIsValidMode(m)) {
                coolMode = m;
            }
        } else if ([modeVal isKindOfClass:[NSString class]]) {
            uint32_t parsed = kLGFanModeLow;
            if (lgFanParseMode([static_cast<NSString *>(modeVal) UTF8String], parsed)) {
                coolMode = parsed;
            }
        }
    }

    uint32_t trigger = kLGFanTriggerCli;
    if (info) {
        id trigVal = info[[NSString stringWithUTF8String:kLGFanOsdKeyTrigger]];
        if ([trigVal isKindOfClass:[NSNumber class]]) {
            trigger = [static_cast<NSNumber *>(trigVal) unsignedIntValue];
        } else if ([trigVal isKindOfClass:[NSString class]]) {
            uint32_t parsed = kLGFanTriggerCli;
            if (lgFanParseTrigger([static_cast<NSString *>(trigVal) UTF8String], parsed)) {
                trigger = parsed;
            }
        }
    }

    LGGramFanAsyncEvent ev = (changeKind == kLGFanChangePerformance)
        ? lgFanSampleEventForPerf(perfMode, trigger)
        : lgFanSampleEventForCooling(coolMode, perfMode, trigger);
    ev.coolingMode = coolMode;
    ev.perfMode    = perfMode;
    ev.changeKind  = changeKind;

    if (info && info[[NSString stringWithUTF8String:kLGFanOsdKeyPl1Watts]]) {
        int32_t v = parseDictInt(info, kLGFanOsdKeyPl1Watts, 0);
        ev.pl1Watts = (v >= 0) ? static_cast<uint32_t>(v) : 0u;
    }
    if (info && info[[NSString stringWithUTF8String:kLGFanOsdKeyPl2Watts]]) {
        int32_t v = parseDictInt(info, kLGFanOsdKeyPl2Watts, 0);
        ev.pl2Watts = (v >= 0) ? static_cast<uint32_t>(v) : 0u;
    }
    if (info && info[[NSString stringWithUTF8String:kLGFanOsdKeyRpm]]) {
        int32_t rpmVal = parseDictInt(info, kLGFanOsdKeyRpm, 0);
        ev.fanRpm = (rpmVal >= 0) ? static_cast<uint32_t>(rpmVal) : 0u;
    }
    if (info && info[[NSString stringWithUTF8String:kLGFanOsdKeyCpuTemp]]) {
        ev.cpuPkgTempC = static_cast<int16_t>(parseDictInt(info, kLGFanOsdKeyCpuTemp, -1));
    }
    if (info && info[[NSString stringWithUTF8String:kLGFanOsdKeyEcTmp1]]) {
        ev.ecTmp1C = static_cast<int16_t>(parseDictInt(info, kLGFanOsdKeyEcTmp1, -1));
    }
    if (info && info[[NSString stringWithUTF8String:kLGFanOsdKeyEcTmp2]]) {
        ev.ecTmp2C = static_cast<int16_t>(parseDictInt(info, kLGFanOsdKeyEcTmp2, -1));
    }
    if (info && info[[NSString stringWithUTF8String:kLGFanOsdKeyDfan]]) {
        ev.dfanRaw = static_cast<uint32_t>(parseDictInt(info, kLGFanOsdKeyDfan, static_cast<int32_t>(ev.dfanRaw)) & 0xFF);
    }

    dispatch_async(dispatch_get_main_queue(), ^{
        [self->_hudController showWithEvent:ev];
    });
}

@end

static void printHudHelp() {
    std::printf(
        "lgfan-hud v%s — LG gram Style 16 原生双维度 (性能 + 冷却) OSD 守护进程\n"
        "\n"
        "用法 (Usage):\n"
        "  lgfan-hud                                            作为常驻后台守护进程启动 (0%% 空闲 CPU)\n"
        "  lgfan-hud --preview [cool] [silent|low|normal|high]  预览冷却模式 OSD 弹窗 (默认 2.4 秒)\n"
        "  lgfan-hud --preview perf [eco|balanced|performance]  预览性能模式 OSD 弹窗 (默认 2.4 秒)\n"
        "  lgfan-hud --preview ... --trigger <src>              指定预览触发来源 (fn_f1|fn_shift_f1|cli|auto)\n"
        "  lgfan-hud --preview ... --duration <sec>             自定义显示时长 (0.2..30.0 秒)\n"
        "  lgfan-hud --help | -h                                显示此帮助信息\n"
        "  lgfan-hud --version | -V                             显示版本号\n",
        LGGRAM_FAN_VERSION_STR);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        BOOL previewMode = NO;
        uint32_t previewChangeKind = kLGFanChangeCooling;
        uint32_t previewCoolMode   = kLGFanModeSilent;
        uint32_t previewPerfMode   = kLGFanPerfBalanced;
        uint32_t previewTrigger    = kLGFanTriggerHotkeyModFnF1;
        bool hasExplicitTrigger    = false;
        NSTimeInterval duration    = kHudDefaultDuration;

        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "-h" || arg == "--help") {
                printHudHelp();
                return 0;
            }
            if (arg == "-V" || arg == "--version") {
                std::printf("lgfan-hud %s (LGGramFan API v%u)\n",
                            LGGRAM_FAN_VERSION_STR, LGGRAM_FAN_API_VERSION);
                return 0;
            }
            if (arg == "--preview") {
                previewMode = YES;
                if (i + 1 < argc && argv[i + 1] && argv[i + 1][0] != '-') {
                    std::string tok = lgFanLowerAscii(argv[i + 1]);
                    if (tok == "perf" || tok == "performance") {
                        previewChangeKind = kLGFanChangePerformance;
                        if (!hasExplicitTrigger) {
                            previewTrigger = kLGFanTriggerHotkeyFnF1;
                        }
                        ++i;
                        if (i + 1 < argc && argv[i + 1] && argv[i + 1][0] != '-') {
                            if (!lgFanParsePerfMode(argv[i + 1], previewPerfMode)) {
                                std::fprintf(stderr, "无效性能预览模式 (Invalid perf preview mode): %s\n", argv[i + 1]);
                                return 2;
                            }
                            previewCoolMode = lgGramDefaultCoolingForPerf(previewPerfMode);
                            ++i;
                        }
                    } else if (tok == "cool" || tok == "cooling") {
                        previewChangeKind = kLGFanChangeCooling;
                        if (!hasExplicitTrigger) {
                            previewTrigger = kLGFanTriggerHotkeyModFnF1;
                        }
                        ++i;
                        if (i + 1 < argc && argv[i + 1] && argv[i + 1][0] != '-') {
                            if (!lgFanParseMode(argv[i + 1], previewCoolMode)) {
                                std::fprintf(stderr, "无效冷却预览模式 (Invalid cool preview mode): %s\n", argv[i + 1]);
                                return 2;
                            }
                            ++i;
                        }
                    } else if (lgFanParseMode(argv[i + 1], previewCoolMode)) {
                        previewChangeKind = kLGFanChangeCooling;
                        if (!hasExplicitTrigger) {
                            previewTrigger = kLGFanTriggerHotkeyModFnF1;
                        }
                        ++i;
                    } else if (lgFanParsePerfMode(argv[i + 1], previewPerfMode)) {
                        previewChangeKind = kLGFanChangePerformance;
                        previewCoolMode = lgGramDefaultCoolingForPerf(previewPerfMode);
                        if (!hasExplicitTrigger) {
                            previewTrigger = kLGFanTriggerHotkeyFnF1;
                        }
                        ++i;
                    } else {
                        std::fprintf(stderr, "无效预览模式 (Invalid preview mode): %s\n", argv[i + 1]);
                        return 2;
                    }
                }
            } else if (arg == "--trigger") {
                if (i + 1 >= argc) {
                    std::fprintf(stderr, "--trigger 需要参数 (fn_f1|fn_shift_f1|cli|auto)\n");
                    return 2;
                }
                if (!lgFanParseTrigger(argv[++i], previewTrigger)) {
                    std::fprintf(stderr, "无效触发源 (Invalid trigger): %s\n", argv[i]);
                    return 2;
                }
                hasExplicitTrigger = true;
            } else if (arg == "--duration") {
                if (i + 1 >= argc) {
                    std::fprintf(stderr, "--duration 需要秒数参数\n");
                    return 2;
                }
                double sec = 0.0;
                if (!lgFanParseDoubleStrict(argv[++i], sec) || sec < 0.2 || sec > 30.0) {
                    std::fprintf(stderr, "无效持续时间 (expected 0.2..30.0): %s\n", argv[i]);
                    return 2;
                }
                duration = sec;
            } else {
                std::fprintf(stderr, "未知参数 (Unknown argument): %s\n使用 'lgfan-hud --help' 查看帮助。\n",
                             arg.c_str());
                return 2;
            }
        }

        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];

        LGFanHudAppDelegate *delegate = [[LGFanHudAppDelegate alloc]
            initPreview:previewMode
             changeKind:previewChangeKind
               coolMode:previewCoolMode
               perfMode:previewPerfMode
                trigger:previewTrigger
               duration:duration];
        [app setDelegate:delegate];
        [app run];
    }
    return 0;
}
