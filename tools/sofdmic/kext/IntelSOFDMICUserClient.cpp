// SPDX-License-Identifier: BSD-3-Clause
// IntelSOFDMICUserClient.cpp — Root-only IOUserClient for sofdmic-ctl.

#include "IntelSOFDMIC.hpp"

OSDefineMetaClassAndStructors(IntelSOFDMICUserClient, IOUserClient)

bool IntelSOFDMICUserClient::initWithTask(task_t owningTask, void *securityToken, UInt32 type,
                                          OSDictionary *properties) {
    if (!owningTask) return false;
    if (clientHasPrivilege(owningTask, kIOClientPrivilegeAdministrator) != kIOReturnSuccess) {
        return false;
    }
    return super::initWithTask(owningTask, securityToken, type, properties);
}

bool IntelSOFDMICUserClient::start(IOService *provider) {
    if (!super::start(provider)) return false;
    dev_ = OSDynamicCast(IntelSOFDMICDevice, provider);
    return dev_ != nullptr;
}

IOReturn IntelSOFDMICUserClient::clientClose() {
    terminate();
    return kIOReturnSuccess;
}

IOReturn IntelSOFDMICUserClient::externalMethod(uint32_t selector,
                                                IOExternalMethodArguments *args,
                                                IOExternalMethodDispatch *,
                                                OSObject *,
                                                void *) {
    if (!dev_ || !args) return kIOReturnBadArgument;

    switch (selector) {
        case IntelSOF::kCmdProbe: {
            if (!args->structureOutput || args->structureOutputSize < sizeof(IntelSOF::HardwareProbe)) {
                return kIOReturnBadArgument;
            }
            IntelSOF::HardwareProbe probe{};
            IOReturn kr = dev_->doProbe(probe);
            if (kr == kIOReturnSuccess) {
                memcpy(args->structureOutput, &probe, sizeof(probe));
                args->structureOutputSize = sizeof(probe);
            }
            return kr;
        }
        case IntelSOF::kCmdUploadBegin: {
            if (args->scalarInputCount < 2) return kIOReturnBadArgument;
            return dev_->doUploadBegin(static_cast<uint32_t>(args->scalarInput[0]),
                                       static_cast<uint32_t>(args->scalarInput[1]));
        }
        case IntelSOF::kCmdUploadChunk: {
            if (args->scalarInputCount < 2 || !args->structureInput || args->structureInputSize == 0) {
                return kIOReturnBadArgument;
            }
            return dev_->doUploadChunk(static_cast<uint32_t>(args->scalarInput[0]),
                                       static_cast<uint32_t>(args->scalarInput[1]),
                                       static_cast<const uint8_t *>(args->structureInput),
                                       static_cast<uint32_t>(args->structureInputSize));
        }
        case IntelSOF::kCmdBootDsp: {
            if (!args->structureOutput || args->structureOutputSize < sizeof(IntelSOF::BootResult)) {
                return kIOReturnBadArgument;
            }
            IntelSOF::BootResult res{};
            IOReturn kr = dev_->doBootDsp(res);
            memcpy(args->structureOutput, &res, sizeof(res));
            args->structureOutputSize = sizeof(res);
            return kr;
        }
        case IntelSOF::kCmdStartCapture: {
            if (args->scalarInputCount < 2 || !args->structureOutput ||
                args->structureOutputSize < sizeof(IntelSOF::StatusResult)) {
                return kIOReturnBadArgument;
            }
            IntelSOF::StatusResult res{};
            IOReturn kr = dev_->doStartCapture(static_cast<uint32_t>(args->scalarInput[0]),
                                               args->scalarInput[1] != 0, res);
            memcpy(args->structureOutput, &res, sizeof(res));
            args->structureOutputSize = sizeof(res);
            return kr;
        }
        case IntelSOF::kCmdReadCaptureBuf: {
            if (args->scalarInputCount < 2 || args->scalarOutputCount < 4) {
                return kIOReturnBadArgument;
            }
            const uint32_t off = static_cast<uint32_t>(args->scalarInput[0]);
            uint32_t len       = static_cast<uint32_t>(args->scalarInput[1]);
            if (len > args->structureOutputSize) len = args->structureOutputSize;
            uint32_t dpib = 0, bufSize = 0;
            uint64_t ldp = 0;
            IOReturn kr = dev_->doReadCaptureBuf(off, len,
                static_cast<uint8_t *>(args->structureOutput), dpib, ldp, bufSize);
            args->scalarOutput[0] = dpib;
            args->scalarOutput[1] = static_cast<uint32_t>(ldp & 0xFFFFFFFFULL);
            args->scalarOutput[2] = static_cast<uint32_t>(ldp >> 32);
            args->scalarOutput[3] = bufSize;
            args->structureOutputSize = len;
            return kr;
        }
        case IntelSOF::kCmdStopCapture: {
            if (!args->structureOutput || args->structureOutputSize < sizeof(IntelSOF::StatusResult)) {
                return kIOReturnBadArgument;
            }
            IntelSOF::StatusResult res{};
            IOReturn kr = dev_->doStopCapture(res);
            memcpy(args->structureOutput, &res, sizeof(res));
            args->structureOutputSize = sizeof(res);
            return kr;
        }
        case IntelSOF::kCmdPowerDownDsp: {
            if (!args->structureOutput || args->structureOutputSize < sizeof(IntelSOF::StatusResult)) {
                return kIOReturnBadArgument;
            }
            IntelSOF::StatusResult res{};
            IOReturn kr = dev_->doPowerDownDsp(res);
            memcpy(args->structureOutput, &res, sizeof(res));
            args->structureOutputSize = sizeof(res);
            return kr;
        }
        case IntelSOF::kCmdActivateAudio: {
            if (args->scalarInputCount < 1 || !args->structureOutput ||
                args->structureOutputSize < sizeof(IntelSOF::StatusResult)) {
                return kIOReturnBadArgument;
            }
            IntelSOF::StatusResult res{};
            IOReturn kr = dev_->doActivateAudio(args->scalarInput[0] != 0, res);
            memcpy(args->structureOutput, &res, sizeof(res));
            args->structureOutputSize = sizeof(res);
            return kr;
        }
        case IntelSOF::kCmdSendRawIpc4: {
            if (args->scalarInputCount < 2 || !args->structureOutput ||
                args->structureOutputSize < sizeof(IntelSOF::RawIpc4Reply)) {
                return kIOReturnBadArgument;
            }
            IntelSOF::RawIpc4Reply rep{};
            IOReturn kr = dev_->doSendRawIpc4(
                static_cast<uint32_t>(args->scalarInput[0]),
                static_cast<uint32_t>(args->scalarInput[1]),
                static_cast<const uint8_t *>(args->structureInput),
                static_cast<uint32_t>(args->structureInputSize),
                rep);
            memcpy(args->structureOutput, &rep, sizeof(rep));
            args->structureOutputSize = sizeof(rep);
            return kr;
        }
        case IntelSOF::kCmdSetDspConfig: {
            if (args->scalarInputCount < 1 || !args->structureOutput ||
                args->structureOutputSize < sizeof(IntelSOF::StatusResult)) {
                return kIOReturnBadArgument;
            }
            uint32_t nrStr  = static_cast<uint32_t>(args->scalarInput[0]);
            uint32_t gateDb = IntelSOF::kKeepCurrentParam;
            if (args->scalarInputCount >= 2) {
                gateDb = static_cast<uint32_t>(args->scalarInput[1]);
            } else if (nrStr == 1u) {
                // Backward-compatible `dsp 1` -> default 90% RNNoise
                nrStr = IntelSOF::kDefaultNrStrength;
            }
            IntelSOF::StatusResult res{};
            IOReturn kr = dev_->doSetDspConfig(nrStr, gateDb, res);
            memcpy(args->structureOutput, &res, sizeof(res));
            args->structureOutputSize = sizeof(res);
            return kr;
        }
        case IntelSOF::kCmdGetHealth: {
            if (!args->structureOutput ||
                args->structureOutputSize < sizeof(IntelSOF::HealthStatus)) {
                return kIOReturnBadArgument;
            }
            IntelSOF::HealthStatus hs{};
            IOReturn kr = dev_->doGetHealth(hs);
            memcpy(args->structureOutput, &hs, sizeof(hs));
            args->structureOutputSize = sizeof(hs);
            return kr;
        }
        default:
            return kIOReturnUnsupported;
    }
}
