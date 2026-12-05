// SPDX-License-Identifier: BSD-3-Clause
// SharedIoctl.hpp — Shared IOUserClient selector and structure definitions
// between IntelSOFDMIC.kext and sofdmic-ctl.

#pragma once

#include <stdint.h>

namespace IntelSOF {

constexpr uint32_t kUserClientType = 0x534F464Du; // 'SOFM'

constexpr uint16_t kDriverVerMajor = 0u;
constexpr uint16_t kDriverVerMinor = 3u;
constexpr uint16_t kDriverVerPatch = 1u;

constexpr uint32_t kDefaultNrStrength = 90u; // 90% RNNoise (-36 dB band floor)
constexpr uint32_t kDefaultNearGateDb = 0u;  // 0 = off (valid threshold: 20..70 dBFS)

enum UserClientSelector : uint32_t {
    kCmdProbe           = 0,  // Out struct: HardwareProbe
    kCmdUploadBegin     = 1,  // In scalars: [target (0=FW,1=NHLT), totalBytes]
    kCmdUploadChunk     = 2,  // In scalars: [target, offset], In struct: chunk bytes (<=4000)
    kCmdBootDsp         = 3,  // Out struct: BootResult
    kCmdStartCapture    = 4,  // In scalars: [bitDepth (32/16), twoPipelines (0/1)] -> Out struct: StatusResult
    kCmdReadCaptureBuf  = 5,  // In scalars: [offset, len (<=4000)] -> Out scalars: [dpibPos, ldpLo, ldpHi, bufBytes], Out struct: bytes
    kCmdStopCapture     = 6,  // Out struct: StatusResult
    kCmdPowerDownDsp    = 7,  // Out struct: StatusResult
    kCmdActivateAudio   = 8,  // In scalars: [twoPipelines (0/1)] -> Out struct: StatusResult
    kCmdSendRawIpc4     = 9,  // In scalars: [primary, ext], In struct: txPayload -> Out struct: RawIpc4Reply
    kCmdSetDspConfig    = 10, // In scalars: [nrStrength (0..100, or ~0u=keep), nearGateDb (0 or 20..70, or ~0u=keep)] -> Out struct: StatusResult
    kCmdGetHealth       = 11, // Out struct: HealthStatus
    kCmdCount           = 12,
};

constexpr uint32_t kUploadTargetFirmware = 0u;
constexpr uint32_t kUploadTargetNhlt     = 1u;
constexpr uint32_t kMaxUploadChunkBytes  = 4000u;
constexpr uint32_t kMaxFirmwareBytes     = 2u * 1024u * 1024u; // 2 MiB
constexpr uint32_t kMaxNhltBytes         = 64u * 1024u;        // 64 KiB
constexpr uint32_t kKeepCurrentParam     = 0xFFFFFFFFu;

struct BootResult {
    int32_t  status;
    uint32_t bootAttempts;
    uint16_t fwMajor;
    uint16_t fwMinor;
    uint16_t fwHotfix;
    uint16_t fwBuild;
    uint16_t copierModuleId;
    uint16_t reserved;
    uint32_t fwReadyPrimary;
    uint32_t fwReadyExt;
    uint32_t romStatus;
    uint32_t romError;
    uint32_t adspcs;
    uint32_t ppctl;
};

struct StatusResult {
    int32_t  status;
    uint32_t lastIpcError;
    uint32_t romStatus;
    uint32_t romError;
    uint32_t adspcs;
    uint32_t ppctl;
    uint32_t capCtl;
    uint32_t capDpib;
};

struct RawIpc4Reply {
    int32_t  status;
    uint32_t replyPrimary;
    uint32_t replyExtension;
    uint32_t fwErrorCode;
    uint32_t rxSize;
    uint8_t  rxData[256];
};

struct HealthStatus {
    uint16_t verMajor;
    uint16_t verMinor;
    uint16_t verPatch;
    uint8_t  dspBooted;
    uint8_t  captureRunning;
    uint8_t  engineActive;
    uint8_t  twoPipelines;
    uint8_t  muted;
    uint8_t  reserved;
    uint32_t nrStrength;       // 0..100% (0 = HPF bypass)
    uint32_t nearGateDb;       // 0 = off, 20..70 = -N dBFS threshold
    uint32_t gainStep;         // 0..36 (+6..+42 dB total)
    int32_t  speechDbTenths;   // Recent speech peak in tenths of dBFS (-990 = none)
    uint32_t bootTimeMs;
    uint32_t captureGen;
    uint32_t wraps;
    uint32_t stalls;
    uint32_t watchdogRestarts;
    uint32_t watchdogFailed;
    uint32_t rnnoiseBlocks;
    uint32_t rnnoiseSkips;
    uint32_t limHits;
    uint32_t gateCuts;
    uint32_t adspcs;
    uint32_t ppctl;
    uint32_t capCtl;
    uint32_t capDpib;
};

} // namespace IntelSOF
