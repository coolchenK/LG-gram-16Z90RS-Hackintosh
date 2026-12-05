// SPDX-License-Identifier: BSD-3-Clause
// LGGramFanUserClient.cpp — Multi-client IOUserClient with v3 async notifications,
// Performance/Cooling mode control, per-perf cooling map, EC dump, and diagnostics.

#include "LGGramFan.hpp"

#include <IOKit/IOLib.h>

OSDefineMetaClassAndStructors(LGGramFanUserClient, IOUserClient)

bool LGGramFanUserClient::initWithTask(task_t owningTask, void *securityToken, UInt32 type,
                                       OSDictionary *properties) {
    if (!owningTask) {
        return false;
    }
    // Allow non-root local users (e.g., LaunchAgent lgfan-hud + lgfan CLI) to open the client.
    return super::initWithTask(owningTask, securityToken, type, properties);
}

bool LGGramFanUserClient::start(IOService *provider) {
    if (!super::start(provider)) {
        return false;
    }
    provider_ = OSDynamicCast(LGGramFan, provider);
    if (!provider_) {
        return false;
    }
    if (provider_->attachUserClient(this) != kIOReturnSuccess) {
        provider_ = nullptr;
        return false;
    }
    return true;
}

IOReturn LGGramFanUserClient::clientClose() {
    if (provider_) {
        provider_->detachUserClient(this);
    }
    terminate();
    return kIOReturnSuccess;
}

void LGGramFanUserClient::stop(IOService *provider) {
    if (provider_) {
        provider_->detachUserClient(this);
        provider_ = nullptr;
    }
    super::stop(provider);
}

void LGGramFanUserClient::setAsyncRefLocked(const io_user_reference_t *asyncRef, uint32_t count) {
    if (hasAsync_) {
        IOUserClient::releaseAsyncReference64(asyncRef_);
        memset(asyncRef_, 0, sizeof(asyncRef_));
        hasAsync_ = false;
    }
    const uint32_t copyCount = (count < kOSAsyncRef64Count) ? count : kOSAsyncRef64Count;
    memcpy(asyncRef_, asyncRef, copyCount * sizeof(io_user_reference_t));
    hasAsync_ = true;
}

void LGGramFanUserClient::clearAsyncRefLocked() {
    if (hasAsync_) {
        IOUserClient::releaseAsyncReference64(asyncRef_);
        memset(asyncRef_, 0, sizeof(asyncRef_));
        hasAsync_ = false;
    }
}

IOReturn LGGramFanUserClient::deliverAsyncNotificationLocked(
    io_user_reference_t args[kLGFanAsyncArgCount], uint32_t argCount) {
    if (!hasAsync_) {
        return kIOReturnNotOpen;
    }
    return sendAsyncResult64(asyncRef_, kIOReturnSuccess, args, argCount);
}

IOReturn LGGramFanUserClient::externalMethod(uint32_t selector,
                                             IOExternalMethodArguments *args,
                                             IOExternalMethodDispatch *,
                                             OSObject *,
                                             void *) {
    if (!provider_ || isInactive() || !args) {
        return kIOReturnNotOpen;
    }

    // Reject unexpected async wake ports on non-register selectors so MIG releases the port.
    if (selector != kLGFanCmdRegisterAsync && args->asyncWakePort != MACH_PORT_NULL) {
        return kIOReturnBadArgument;
    }

    switch (selector) {
        case kLGFanCmdGetStatus: {
            if (!args->structureOutput || args->structureOutputSize < sizeof(LGGramFanStatus)) {
                return kIOReturnBadArgument;
            }
            LGGramFanStatus status {};
            const IOReturn kr = provider_->handleGetStatus(status);
            if (kr == kIOReturnSuccess) {
                memcpy(args->structureOutput, &status, sizeof(status));
                args->structureOutputSize = sizeof(status);
            }
            return kr;
        }

        case kLGFanCmdSetMode: {
            if (args->scalarInputCount < 1u || !args->scalarInput) {
                return kIOReturnBadArgument;
            }
            const uint64_t mode64 = args->scalarInput[0];
            if (mode64 > static_cast<uint64_t>(kLGFanModeLow)) {
                return kIOReturnBadArgument;
            }
            const uint32_t mode = static_cast<uint32_t>(mode64);
            const bool notifyHud = (args->scalarInputCount >= 2u) && (args->scalarInput[1] != 0u);
            uint32_t triggerSource = kLGFanTriggerCli;
            if (args->scalarInputCount >= 3u) {
                const uint64_t trig64 = args->scalarInput[2];
                if (trig64 > static_cast<uint64_t>(kLGFanTriggerOther)) {
                    return kIOReturnBadArgument;
                }
                triggerSource = static_cast<uint32_t>(trig64);
            }
            if (args->structureOutput != nullptr &&
                args->structureOutputSize < sizeof(LGGramFanStatus)) {
                return kIOReturnBadArgument;
            }

            LGGramFanStatus status {};
            const IOReturn kr = provider_->handleSetMode(mode, notifyHud, triggerSource, status);
            if (args->structureOutput != nullptr) {
                memcpy(args->structureOutput, &status, sizeof(status));
                args->structureOutputSize = sizeof(status);
            }
            return kr;
        }

        case kLGFanCmdCycleMode: {
            if (args->scalarInputCount >= 1u && !args->scalarInput) {
                return kIOReturnBadArgument;
            }
            const bool notifyHud =
                (args->scalarInputCount >= 1u) && (args->scalarInput[0] != 0u);
            uint32_t triggerSource = kLGFanTriggerCli;
            if (args->scalarInputCount >= 2u) {
                const uint64_t trig64 = args->scalarInput[1];
                if (trig64 > static_cast<uint64_t>(kLGFanTriggerOther)) {
                    return kIOReturnBadArgument;
                }
                triggerSource = static_cast<uint32_t>(trig64);
            }
            if (args->structureOutput != nullptr &&
                args->structureOutputSize < sizeof(LGGramFanStatus)) {
                return kIOReturnBadArgument;
            }

            LGGramFanStatus status {};
            const IOReturn kr = provider_->handleCycleMode(notifyHud, triggerSource, status);
            if (args->structureOutput != nullptr) {
                memcpy(args->structureOutput, &status, sizeof(status));
                args->structureOutputSize = sizeof(status);
            }
            return kr;
        }

        case kLGFanCmdRegisterAsync: {
            if (args->asyncWakePort == MACH_PORT_NULL ||
                args->asyncReference == nullptr ||
                args->asyncReferenceCount < kIOAsyncCalloutCount) {
                return kIOReturnBadArgument;
            }
            return provider_->registerClientAsync(this, args->asyncReference,
                                                  args->asyncReferenceCount);
        }

        case kLGFanCmdUnregisterAsync: {
            return provider_->unregisterClientAsync(this);
        }

        case kLGFanCmdReadEcRange: {
            if (args->scalarInputCount < 2u || !args->scalarInput) {
                return kIOReturnBadArgument;
            }
            const uint64_t start64 = args->scalarInput[0];
            const uint64_t len64   = args->scalarInput[1];
            if (start64 > static_cast<uint64_t>(kLGFanEcMaxOffset) ||
                len64 < 1ULL ||
                len64 > static_cast<uint64_t>(kLGFanEcMaxReadLen) ||
                (start64 + len64) > (static_cast<uint64_t>(kLGFanEcMaxOffset) + 1ULL)) {
                return kIOReturnBadArgument;
            }
            if (!args->structureOutput || args->structureOutputSize < len64) {
                return kIOReturnBadArgument;
            }
            const uint32_t start = static_cast<uint32_t>(start64);
            const uint32_t len   = static_cast<uint32_t>(len64);
            uint8_t buf[kLGFanEcMaxReadLen] {};
            const IOReturn kr = provider_->handleReadEcRange(start, len, buf);
            if (kr == kIOReturnSuccess) {
                memcpy(args->structureOutput, buf, len);
                args->structureOutputSize = len;
            }
            return kr;
        }

        case kLGFanCmdSetRpmConfig: {
            if (args->scalarInputCount < 2u || !args->scalarInput) {
                return kIOReturnBadArgument;
            }
            const uint64_t src64 = args->scalarInput[0];
            const uint64_t off64 = args->scalarInput[1];
            if (src64 >= static_cast<uint64_t>(kLGFanRpmSourceCount) ||
                off64 > static_cast<uint64_t>(kLGFanEcMaxCustomOffset)) {
                return kIOReturnBadArgument;
            }
            if (args->structureOutput != nullptr &&
                args->structureOutputSize < sizeof(LGGramFanStatus)) {
                return kIOReturnBadArgument;
            }

            LGGramFanStatus status {};
            const IOReturn kr = provider_->handleSetRpmConfig(static_cast<uint32_t>(src64),
                                                              static_cast<uint32_t>(off64),
                                                              status);
            if (kr == kIOReturnSuccess && args->structureOutput != nullptr) {
                memcpy(args->structureOutput, &status, sizeof(status));
                args->structureOutputSize = sizeof(status);
            }
            return kr;
        }

        case kLGFanCmdGetDiag: {
            if (!args->structureOutput || args->structureOutputSize < sizeof(LGGramFanDiag)) {
                return kIOReturnBadArgument;
            }
            LGGramFanDiag diag {};
            const IOReturn kr = provider_->handleGetDiag(diag);
            if (kr == kIOReturnSuccess) {
                memcpy(args->structureOutput, &diag, sizeof(diag));
                args->structureOutputSize = sizeof(diag);
            }
            return kr;
        }

        case kLGFanCmdSetPerfMode: {
            if (args->scalarInputCount < 1u || !args->scalarInput) {
                return kIOReturnBadArgument;
            }
            const uint64_t perf64 = args->scalarInput[0];
            if (perf64 >= static_cast<uint64_t>(kLGFanPerfCount)) {
                return kIOReturnBadArgument;
            }
            const bool notifyHud = (args->scalarInputCount >= 2u) && (args->scalarInput[1] != 0u);
            uint32_t triggerSource = kLGFanTriggerCli;
            if (args->scalarInputCount >= 3u) {
                const uint64_t trig64 = args->scalarInput[2];
                if (trig64 > static_cast<uint64_t>(kLGFanTriggerOther)) {
                    return kIOReturnBadArgument;
                }
                triggerSource = static_cast<uint32_t>(trig64);
            }
            if (args->structureOutput != nullptr &&
                args->structureOutputSize < sizeof(LGGramFanStatus)) {
                return kIOReturnBadArgument;
            }

            LGGramFanStatus status {};
            const IOReturn kr = provider_->handleSetPerfMode(static_cast<uint32_t>(perf64),
                                                             notifyHud, triggerSource, status);
            if (args->structureOutput != nullptr) {
                memcpy(args->structureOutput, &status, sizeof(status));
                args->structureOutputSize = sizeof(status);
            }
            return kr;
        }

        case kLGFanCmdCyclePerfMode: {
            if (args->scalarInputCount >= 1u && !args->scalarInput) {
                return kIOReturnBadArgument;
            }
            const bool notifyHud =
                (args->scalarInputCount >= 1u) && (args->scalarInput[0] != 0u);
            uint32_t triggerSource = kLGFanTriggerCli;
            if (args->scalarInputCount >= 2u) {
                const uint64_t trig64 = args->scalarInput[1];
                if (trig64 > static_cast<uint64_t>(kLGFanTriggerOther)) {
                    return kIOReturnBadArgument;
                }
                triggerSource = static_cast<uint32_t>(trig64);
            }
            if (args->structureOutput != nullptr &&
                args->structureOutputSize < sizeof(LGGramFanStatus)) {
                return kIOReturnBadArgument;
            }

            LGGramFanStatus status {};
            const IOReturn kr = provider_->handleCyclePerfMode(notifyHud, triggerSource, status);
            if (args->structureOutput != nullptr) {
                memcpy(args->structureOutput, &status, sizeof(status));
                args->structureOutputSize = sizeof(status);
            }
            return kr;
        }

        case kLGFanCmdSetPerfCoolingMap: {
            if (args->scalarInputCount < 2u || !args->scalarInput) {
                return kIOReturnBadArgument;
            }
            const uint64_t perf64 = args->scalarInput[0];
            const uint64_t cool64 = args->scalarInput[1];
            if (perf64 >= static_cast<uint64_t>(kLGFanPerfCount) ||
                cool64 > static_cast<uint64_t>(kLGFanModeLow)) {
                return kIOReturnBadArgument;
            }
            const bool applyIfCurrent =
                (args->scalarInputCount < 3u) || (args->scalarInput[2] != 0u);
            const bool notifyHud =
                (args->scalarInputCount >= 4u) && (args->scalarInput[3] != 0u);
            if (args->structureOutput != nullptr &&
                args->structureOutputSize < sizeof(LGGramFanStatus)) {
                return kIOReturnBadArgument;
            }

            LGGramFanStatus status {};
            const IOReturn kr = provider_->handleSetPerfCoolingMap(
                static_cast<uint32_t>(perf64), static_cast<uint32_t>(cool64),
                applyIfCurrent, notifyHud, status);
            if (args->structureOutput != nullptr) {
                memcpy(args->structureOutput, &status, sizeof(status));
                args->structureOutputSize = sizeof(status);
            }
            return kr;
        }

        default:
            return kIOReturnUnsupported;
    }
}
