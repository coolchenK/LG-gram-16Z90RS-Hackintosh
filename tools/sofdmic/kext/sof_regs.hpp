// SPDX-License-Identifier: BSD-3-Clause
// sof_regs.hpp — Intel cAVS 2.5 HDA/DSP registers, SOF IPC4 protocol structures,
// Extended Manifest v4 parser, and ACPI NHLT DMIC parser.
// Pure C++17 header with zero IOKit dependencies for standalone host unit testing.

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace IntelSOF {

// ============================================================================
// PCI Config Space Registers (Intel cAVS 2.5 HDA controller, e.g. 8086:51CA)
// ============================================================================
constexpr uint16_t kIntelVendorId = 0x8086u;

inline bool isSupportedCAVS25Device(uint16_t vendorId, uint16_t deviceId) {
    if (vendorId != kIntelVendorId) return false;
    switch (deviceId) {
        case 0xA0C8u: // Tiger Lake-LP
        case 0x43C8u: // Tiger Lake-H
        case 0x51C8u: // Alder Lake-P
        case 0x51C9u: // Alder Lake-PS
        case 0x51CAu: // Raptor Lake-P (LG gram 16Z90RS)
        case 0x51CBu: // Raptor Lake-P
        case 0x51CCu: // Alder Lake-M
        case 0x51CDu: // Alder Lake-PX
        case 0x51CEu: // Raptor Lake-M
        case 0x51CFu: // Raptor Lake-PX
        case 0x54C8u: // Alder Lake-N
        case 0x7AD0u: // Alder Lake-S
        case 0x7A50u: // Raptor Lake-S
            return true;
        default:
            return false;
    }
}

constexpr uint8_t  kPciRegPGCTL           = 0x44u;
constexpr uint32_t kPciPGCTL_ADSPPGD      = (1u << 2);  // 1 = disable DSP power gating
constexpr uint32_t kPciPGCTL_LSRMD        = (1u << 4);  // 1 = disable LP SRAM retention

constexpr uint8_t  kPciRegCGCTL           = 0x48u;
constexpr uint32_t kPciCGCTL_ADSPDCGE     = (1u << 1);  // 1 = enable DSP dynamic clock gating
constexpr uint32_t kPciCGCTL_MISCBDCGE    = (1u << 6);  // 1 = enable misc clock gating

// ============================================================================
// BAR0: Legacy HDA + Extended HDA Capability Registers
// ============================================================================
constexpr uint32_t kHdaRegGCAP            = 0x0000u;
constexpr uint32_t kHdaRegGCTL            = 0x0008u;
constexpr uint32_t kHdaGCTL_CRST          = (1u << 0);
constexpr uint32_t kHdaRegLLCH            = 0x0014u;
constexpr uint32_t kHdaRegINTCTL          = 0x0020u;
constexpr uint32_t kHdaRegINTSTS          = 0x0024u;
constexpr uint32_t kHdaRegDPLBASE         = 0x0070u;
constexpr uint32_t kHdaRegDPUBASE         = 0x0074u;

// Stream descriptor registers (BAR0 + 0x80 + 0x20 * streamIndex)
constexpr uint32_t kHdaSDBase             = 0x0080u;
constexpr uint32_t kHdaSDStride           = 0x0020u;
constexpr uint32_t kHdaSDRegCTL           = 0x00u; // 24-bit CTL (low 3 bytes of 32-bit reg)
constexpr uint32_t kHdaSDRegSTS           = 0x03u; // 8-bit STS (byte 3 of 32-bit reg)
constexpr uint32_t kHdaSDRegLPIB          = 0x04u;
constexpr uint32_t kHdaSDRegCBL           = 0x08u;
constexpr uint32_t kHdaSDRegLVI           = 0x0Cu;
constexpr uint32_t kHdaSDRegFIFOW         = 0x0Eu;
constexpr uint32_t kHdaSDRegFIFOS         = 0x10u;
constexpr uint32_t kHdaSDRegFMT           = 0x12u;
constexpr uint32_t kHdaSDRegBDLPL         = 0x18u;
constexpr uint32_t kHdaSDRegBDLPU         = 0x1Cu;

constexpr uint32_t kHdaSDCTL_SRST         = (1u << 0);
constexpr uint32_t kHdaSDCTL_RUN          = (1u << 1);
constexpr uint32_t kHdaSDCTL_IOCE         = (1u << 2);
constexpr uint32_t kHdaSDCTL_FEIE         = (1u << 3);
constexpr uint32_t kHdaSDCTL_DEIE         = (1u << 4);
constexpr uint32_t kHdaSDCTL_INT_MASK     = (kHdaSDCTL_IOCE | kHdaSDCTL_FEIE | kHdaSDCTL_DEIE);
constexpr uint32_t kHdaSDCTL_STRM_SHIFT   = 20u;
constexpr uint32_t kHdaSDCTL_STRM_MASK    = (0xFu << kHdaSDCTL_STRM_SHIFT);
constexpr uint8_t  kHdaSDSTS_CLEAR_ALL    = 0x1Cu; // BCIS | FIFOE | DESE

constexpr uint16_t kHdaCLStreamFormat     = 0x0040u;
constexpr uint16_t kHdaFmt48k2ch16b       = 0x0011u; // 48kHz, x1, /1, 16-bit (1<<4), 2ch (1)
constexpr uint16_t kHdaFmt48k2ch32b       = 0x0041u; // 48kHz, x1, /1, 32-bit (4<<4), 2ch (1)

// Intel Vendor-Specific BAR0 Registers
constexpr uint32_t kHdaVS_EM2             = 0x1030u;
constexpr uint32_t kHdaVS_EM2_L1SEN       = (1u << 13);
constexpr uint32_t kHdaVS_LTRP            = 0x1048u;
constexpr uint8_t  kHdaVS_LTRP_GB_MASK    = 0x3Fu;
constexpr uint8_t  kHdaVS_LTRP_BOOT_GB    = 95u;     // Linux HDA_LTRP_GB_VALUE_US
constexpr uint32_t kHdaVS_D0I3C           = 0x104Au;
constexpr uint32_t kHdaVS_SDxDPIB_BASE    = 0x1084u; // Shadow DPIB register per stream
constexpr uint32_t kHdaVS_SDxDPIB_STRIDE  = 0x0020u;

// Extended HDA Capability IDs
constexpr uint32_t kHdaCapIdGTS           = 0x1u;
constexpr uint32_t kHdaCapIdML            = 0x2u;
constexpr uint32_t kHdaCapIdPP            = 0x3u;
constexpr uint32_t kHdaCapIdSPIB          = 0x4u;
constexpr uint32_t kHdaCapIdDRSM          = 0x5u;
constexpr uint32_t kHdaCapNextMask        = 0xFFFFu;
constexpr uint32_t kHdaCapIdShift         = 16u;
constexpr uint32_t kHdaCapIdMask          = 0x0FFFu;

// Processing Pipe Capability (relative to ppCapOffset)
constexpr uint32_t kHdaPP_PPCTL           = 0x04u;
constexpr uint32_t kHdaPP_PPSTS           = 0x08u;
constexpr uint32_t kHdaPP_PPHC_BASE       = 0x10u;
constexpr uint32_t kHdaPP_PPHC_STRIDE     = 0x10u;
constexpr uint32_t kHdaPP_PPHC_LDPL       = 0x08u;
constexpr uint32_t kHdaPP_PPHC_LDPU       = 0x0Cu;
constexpr uint32_t kHdaPPCTL_GPROCEN      = (1u << 30);
constexpr uint32_t kHdaPPCTL_PIE          = (1u << 31);

// Software Position in Buffer Capability (relative to spibCapOffset)
constexpr uint32_t kHdaSPIB_SPBFCCTL      = 0x04u;
constexpr uint32_t kHdaSPIB_BASE          = 0x08u;
constexpr uint32_t kHdaSPIB_STRIDE        = 0x08u;

inline uint32_t hdaStreamOffset(uint32_t streamIdx) {
    return kHdaSDBase + kHdaSDStride * streamIdx;
}

inline uint32_t hdaDpibOffset(uint32_t streamIdx) {
    return kHdaVS_SDxDPIB_BASE + kHdaVS_SDxDPIB_STRIDE * streamIdx;
}

// ============================================================================
// BAR4: Intel cAVS 2.5 DSP MMIO Registers (CNL / TGL / ADL / RPL)
// ============================================================================
constexpr uint32_t kDspRegADSPCS          = 0x0004u;
constexpr uint32_t kDspRegADSPIC          = 0x0008u;
constexpr uint32_t kDspRegADSPIS          = 0x000Cu;
constexpr uint32_t kDspRegADSPIC2         = 0x0010u;
constexpr uint32_t kDspRegADSPIS2         = 0x0014u;

inline constexpr uint32_t kDspADSPCS_CRST(uint32_t m)   { return (m & 0xFFu) << 0u; }
inline constexpr uint32_t kDspADSPCS_CSTALL(uint32_t m) { return (m & 0xFFu) << 8u; }
inline constexpr uint32_t kDspADSPCS_SPA(uint32_t m)    { return (m & 0xFFu) << 16u; }
inline constexpr uint32_t kDspADSPCS_CPA(uint32_t m)    { return (m & 0xFFu) << 24u; }

// CNL / TGL / ADL / RPL IPC registers
constexpr uint32_t kDspRegHIPCTDR         = 0x00C0u; // DSP -> Host Doorbell / Primary
constexpr uint32_t kDspRegHIPCTDA         = 0x00C4u; // Host -> DSP Ack (DONE)
constexpr uint32_t kDspRegHIPCTDD         = 0x00C8u; // DSP -> Host Extension
constexpr uint32_t kDspRegHIPCIDR         = 0x00D0u; // Host -> DSP Doorbell / Primary
constexpr uint32_t kDspRegHIPCIDA         = 0x00D4u; // DSP -> Host Ack (DONE)
constexpr uint32_t kDspRegHIPCIDD         = 0x00D8u; // Host -> DSP Extension
constexpr uint32_t kDspRegHIPCCTL         = 0x00E8u;

constexpr uint32_t kDspIPC_BUSY           = (1u << 31);
constexpr uint32_t kDspIPC_DONE           = (1u << 31);
constexpr uint32_t kDspIPC_MSG_MASK       = 0x7FFFFFFFu;
constexpr uint32_t kDspHIPCCTL_BUSY       = (1u << 0);
constexpr uint32_t kDspHIPCCTL_DONE       = (1u << 1);

// SSP register initialization during ROM boot (TGL/ADL/RPL: 3 SSPs at 0x10000)
constexpr uint32_t kDspSspBaseOffset      = 0x10000u;
constexpr uint32_t kDspSspStride          = 0x01000u;
constexpr uint32_t kDspSspCountTgl        = 3u;
constexpr uint32_t kDspSspRegSSC1         = 0x0004u;
constexpr uint32_t kDspSspSetCbpCfp       = (1u << 25) | (1u << 24);

// SRAM Windows inside BAR4 (1 MiB)
constexpr uint32_t kDspSramWindow0        = 0x80000u; // FW registers + ROM status
constexpr uint32_t kDspMboxUplinkOffset   = 0x81000u; // DSP -> Host IPC4 payload (4 KiB)
constexpr uint32_t kDspSramWindow1        = 0xA0000u; // Host -> DSP IPC4 payload (4 KiB)
constexpr uint32_t kDspSramWindow2        = 0xC0000u; // Debug window
constexpr uint32_t kDspRomStatusReg       = kDspSramWindow0 + 0x00u;
constexpr uint32_t kDspRomErrorReg        = kDspSramWindow0 + 0x04u;
constexpr uint32_t kDspIpc4MaxMsgBytes    = 4096u;

// ROM Control IPC & Firmware Status Register (FSR)
constexpr uint32_t kDspRomIpcControl      = 0x01000000u;
constexpr uint32_t kDspRomIpcPurgeFw      = 0x00004000u;
constexpr uint32_t kFsrStateMask          = 0x00FFFFFFu;
constexpr uint32_t kFsrStateInitDone      = 0x00000001u;
constexpr uint32_t kFsrStateFwEntered     = 0x00000005u;

// ============================================================================
// HDA Buffer Descriptor List Entry (16 bytes, BDL base 128-byte aligned)
// ============================================================================
struct __attribute__((packed)) HdaBdle {
    uint32_t addrLow;
    uint32_t addrHigh;
    uint32_t length;
    uint32_t ioc;
};
static_assert(sizeof(HdaBdle) == 16, "HdaBdle must be 16 bytes");

constexpr uint32_t kHdaBdlMaxEntries = 256u;

// ============================================================================
// SOF IPC4 Protocol Definitions (Linux v6.12 sound/sof/ipc4/header.h)
// ============================================================================
constexpr uint32_t kIpc4TargetFwGen       = 0u;
constexpr uint32_t kIpc4TargetModule      = 1u;
constexpr uint32_t kIpc4DirRequest        = 0u;
constexpr uint32_t kIpc4DirReply          = 1u;

constexpr uint32_t kIpc4TargetShift       = 30u;
constexpr uint32_t kIpc4TargetMask        = (1u << 30);
constexpr uint32_t kIpc4DirShift          = 29u;
constexpr uint32_t kIpc4DirMask           = (1u << 29);
constexpr uint32_t kIpc4TypeShift         = 24u;
constexpr uint32_t kIpc4TypeMask          = (0x1Fu << 24);
constexpr uint32_t kIpc4ReplyStatusMask   = 0x00FFFFFFu;

// Global FW message types (target == 0)
constexpr uint32_t kIpc4GlbCreatePipeline     = 17u;
constexpr uint32_t kIpc4GlbDeletePipeline     = 18u;
constexpr uint32_t kIpc4GlbSetPipelineState   = 19u;
constexpr uint32_t kIpc4GlbNotification       = 27u;

// Notification subtypes (bits 23:16 when type == kIpc4GlbNotification)
constexpr uint32_t kIpc4NotifyFwReady         = 8u;
constexpr uint32_t kIpc4NotifyExceptionCaught = 10u;

// Pipeline states
constexpr uint32_t kIpc4PipeStateReset        = 2u;
constexpr uint32_t kIpc4PipeStatePaused       = 3u;
constexpr uint32_t kIpc4PipeStateRunning      = 4u;

// Module message types (target == 1)
constexpr uint32_t kIpc4ModInitInstance       = 0u;
constexpr uint32_t kIpc4ModLargeConfigGet     = 3u;
constexpr uint32_t kIpc4ModLargeConfigSet     = 4u;
constexpr uint32_t kIpc4ModBind               = 5u;
constexpr uint32_t kIpc4ModUnbind             = 6u;
constexpr uint32_t kIpc4ModSetDx              = 7u;
constexpr uint32_t kIpc4ModDeleteInstance     = 11u;

// Gateway Node Types (from official sof-hda-generic-cavs25-2ch.tplg)
constexpr uint32_t kIpc4GtwNodeHostOut        = 0u;  // Playback (Host -> DSP)
constexpr uint32_t kIpc4GtwNodeHostIn         = 1u;  // Capture  (DSP -> Host)
constexpr uint32_t kIpc4GtwNodeDmicIn         = 11u; // DMIC     (DMIC -> DSP)

inline constexpr uint32_t ipc4NodeId(uint32_t nodeType, uint32_t nodeIndex) {
    return ((nodeType & 0xFFu) << 8) | (nodeIndex & 0xFFu);
}

// Channel config / sample format constants
constexpr uint32_t kIpc4ChCfgMono             = 0u;
constexpr uint32_t kIpc4ChCfgStereo           = 1u;
constexpr uint32_t kIpc4ChMapStereo           = 0xFFFFFF10u; // L=0, R=1, unused=0xF
constexpr uint32_t kIpc4Interleaved           = 0u;
constexpr uint32_t kIpc4SampleTypeLsbInt      = 1u;

inline constexpr uint32_t ipc4MakeFmtCfg(uint32_t channels, uint32_t validBits, uint32_t sampleType) {
    return (channels & 0xFFu) | ((validBits & 0xFFu) << 8) | ((sampleType & 0xFFu) << 16);
}

struct __attribute__((packed, aligned(4))) Ipc4AudioFormat {
    uint32_t samplingFrequency;
    uint32_t bitDepth;
    uint32_t chMap;
    uint32_t chCfg;
    uint32_t interleavingStyle;
    uint32_t fmtCfg;
};
static_assert(sizeof(Ipc4AudioFormat) == 24, "Ipc4AudioFormat must be 24 bytes");

struct __attribute__((packed, aligned(4))) Ipc4BaseModuleCfg {
    uint32_t cpc;
    uint32_t ibs;
    uint32_t obs;
    uint32_t isPages;
    Ipc4AudioFormat audioFmt;
};
static_assert(sizeof(Ipc4BaseModuleCfg) == 40, "Ipc4BaseModuleCfg must be 40 bytes");

struct __attribute__((packed, aligned(4))) Ipc4CopierGatewayCfg {
    uint32_t nodeId;
    uint32_t dmaBufferSize;
    uint32_t configLengthDwords;
};
static_assert(sizeof(Ipc4CopierGatewayCfg) == 12, "Ipc4CopierGatewayCfg must be 12 bytes");

struct __attribute__((packed, aligned(4))) Ipc4CopierData {
    Ipc4BaseModuleCfg baseConfig;
    Ipc4AudioFormat outFormat;
    uint32_t copierFeatureMask;
    Ipc4CopierGatewayCfg gtwCfg;
};
static_assert(sizeof(Ipc4CopierData) == 80, "Ipc4CopierData must be 80 bytes");

struct __attribute__((packed, aligned(4))) Ipc4DxStateInfo {
    uint32_t coreMask;
    uint32_t dxMask;
};
static_assert(sizeof(Ipc4DxStateInfo) == 8, "Ipc4DxStateInfo must be 8 bytes");

// IPC4 Message Header Builders
struct Ipc4Header {
    uint32_t primary;
    uint32_t extension;
};

inline constexpr Ipc4Header makeCreatePipeline(uint8_t pipeId, uint8_t priority,
                                               uint16_t memPages, uint8_t coreId = 0,
                                               bool lpMode = false) {
    return {
        (kIpc4TargetFwGen << kIpc4TargetShift) |
        (kIpc4DirRequest << kIpc4DirShift) |
        (kIpc4GlbCreatePipeline << kIpc4TypeShift) |
        (static_cast<uint32_t>(pipeId) << 16) |
        (static_cast<uint32_t>(priority & 0x1Fu) << 11) |
        (static_cast<uint32_t>(memPages & 0x7FFu)),
        (static_cast<uint32_t>(coreId & 0xFu) << 20) |
        (lpMode ? 1u : 0u)
    };
}

inline constexpr Ipc4Header makeDeletePipeline(uint8_t pipeId) {
    return {
        (kIpc4TargetFwGen << kIpc4TargetShift) |
        (kIpc4DirRequest << kIpc4DirShift) |
        (kIpc4GlbDeletePipeline << kIpc4TypeShift) |
        (static_cast<uint32_t>(pipeId) << 16),
        0u
    };
}

inline constexpr Ipc4Header makeSetPipelineState(uint8_t pipeId, uint32_t state) {
    return {
        (kIpc4TargetFwGen << kIpc4TargetShift) |
        (kIpc4DirRequest << kIpc4DirShift) |
        (kIpc4GlbSetPipelineState << kIpc4TypeShift) |
        (static_cast<uint32_t>(pipeId) << 16) |
        (state & 0xFFFFu),
        0u
    };
}

inline constexpr Ipc4Header makeModInitInstance(uint16_t moduleId, uint8_t instanceId,
                                                uint8_t pipeId, uint32_t payloadBytes,
                                                uint8_t coreId = 0, uint8_t domain = 0) {
    return {
        (kIpc4TargetModule << kIpc4TargetShift) |
        (kIpc4DirRequest << kIpc4DirShift) |
        (kIpc4ModInitInstance << kIpc4TypeShift) |
        (static_cast<uint32_t>(instanceId) << 16) |
        static_cast<uint32_t>(moduleId),
        (static_cast<uint32_t>(domain & 1u) << 28) |
        (static_cast<uint32_t>(coreId & 0xFu) << 24) |
        (static_cast<uint32_t>(pipeId) << 16) |
        ((payloadBytes >> 2) & 0xFFFFu)
    };
}

inline constexpr Ipc4Header makeModBind(uint16_t srcModId, uint8_t srcInst, uint8_t srcQueue,
                                        uint16_t dstModId, uint8_t dstInst, uint8_t dstQueue) {
    return {
        (kIpc4TargetModule << kIpc4TargetShift) |
        (kIpc4DirRequest << kIpc4DirShift) |
        (kIpc4ModBind << kIpc4TypeShift) |
        (static_cast<uint32_t>(srcInst) << 16) |
        static_cast<uint32_t>(srcModId),
        (static_cast<uint32_t>(srcQueue & 0x7u) << 27) |
        (static_cast<uint32_t>(dstQueue & 0x7u) << 24) |
        (static_cast<uint32_t>(dstInst) << 16) |
        static_cast<uint32_t>(dstModId)
    };
}

inline constexpr Ipc4Header makeModSetDx() {
    return {
        (kIpc4TargetModule << kIpc4TargetShift) |
        (kIpc4DirRequest << kIpc4DirShift) |
        (kIpc4ModSetDx << kIpc4TypeShift),
        0u
    };
}

inline constexpr bool isIpc4Reply(uint32_t primary) {
    return (primary & kIpc4DirMask) != 0;
}

inline constexpr bool isIpc4FwReadyNotification(uint32_t primary) {
    return ((primary & kIpc4TargetMask) == 0) &&
           ((primary & kIpc4DirMask) == 0) &&
           (((primary & kIpc4TypeMask) >> kIpc4TypeShift) == kIpc4GlbNotification) &&
           (((primary >> 16) & 0xFFu) == kIpc4NotifyFwReady);
}

inline constexpr uint32_t ipc4ReplyStatus(uint32_t primary) {
    return primary & kIpc4ReplyStatusMask;
}

// ============================================================================
// Extended Manifest v4 Parser (sof-ipc4/rpl/intel-signed/sof-rpl.ri)
// ============================================================================
constexpr uint32_t kExtMan4Magic          = 0x31454124u; // "$AE1"
constexpr uint32_t kMan4FwHdrMagic        = 0x314D4124u; // "$AM1"
constexpr uint32_t kCpdMagic              = 0x44504324u; // "$CPD"
constexpr uint32_t kMan4FwHdrOffset       = 0x2000u;

// Copier UUID: 9ba00c83-ca12-4a83-943c-1fa2e82f9dda (little-endian GUID bytes)
constexpr uint8_t kCopierModuleUuid[16] = {
    0x83, 0x0c, 0xa0, 0x9b, 0x12, 0xca, 0x83, 0x4a,
    0x94, 0x3c, 0x1f, 0xa2, 0xe8, 0x2f, 0x9d, 0xda
};

struct __attribute__((packed)) ExtMan4Header {
    uint32_t id;
    uint32_t len;
    uint16_t versionMajor;
    uint16_t versionMinor;
    uint32_t numModuleEntries;
};

struct __attribute__((packed)) Man4FwBinaryHeader {
    uint32_t id;
    uint32_t len;
    uint8_t  name[8];
    uint32_t preloadPageCount;
    uint32_t fwImageFlags;
    uint32_t featureMask;
    uint16_t majorVersion;
    uint16_t minorVersion;
    uint16_t hotfixVersion;
    uint16_t buildVersion;
    uint32_t numModuleEntries;
    uint32_t hwBufBaseAddr;
    uint32_t hwBufLength;
    uint32_t loadOffset;
};

struct __attribute__((packed)) Man4SegmentDesc {
    uint32_t flags;
    uint32_t vBaseAddr;
    uint32_t fileOffset;
};

struct __attribute__((packed)) Man4ModuleEntry {
    uint32_t id;
    uint8_t  name[8];
    uint8_t  uuid[16];
    uint32_t type;
    uint8_t  hash[32];
    uint32_t entryPoint;
    uint16_t cfgOffset;
    uint16_t cfgCount;
    uint32_t affinityMask;
    uint16_t instanceMaxCount;
    uint16_t instanceStackSize;
    Man4SegmentDesc segments[3];
};
static_assert(sizeof(Man4ModuleEntry) == 116, "Man4ModuleEntry must be 116 bytes");

struct ParsedFirmware {
    uint32_t payloadOffset;
    uint32_t payloadSize;
    uint16_t fwMajor;
    uint16_t fwMinor;
    uint16_t fwHotfix;
    uint16_t fwBuild;
    uint32_t numModules;
    uint16_t copierModuleId;
    bool     hasCopier;
};

inline bool parseSofIpc4Firmware(const uint8_t *data, size_t size, ParsedFirmware &out) {
    memset(&out, 0, sizeof(out));
    if (!data || size <= sizeof(ExtMan4Header) + kMan4FwHdrOffset + sizeof(Man4FwBinaryHeader)) {
        return false;
    }

    ExtMan4Header extHdr{};
    memcpy(&extHdr, data, sizeof(extHdr));
    if (extHdr.id != kExtMan4Magic) return false;
    if (extHdr.len < sizeof(ExtMan4Header) || extHdr.len >= size) return false;

    const size_t payloadSize = size - extHdr.len;
    if (payloadSize < kMan4FwHdrOffset + sizeof(Man4FwBinaryHeader)) return false;

    uint32_t cpdMagic = 0;
    memcpy(&cpdMagic, data + extHdr.len, sizeof(cpdMagic));
    if (cpdMagic != kCpdMagic) return false;

    const size_t fwHdrOff = static_cast<size_t>(extHdr.len) + kMan4FwHdrOffset;
    Man4FwBinaryHeader fwHdr{};
    memcpy(&fwHdr, data + fwHdrOff, sizeof(fwHdr));
    if (fwHdr.id != kMan4FwHdrMagic) return false;
    if (fwHdr.len < sizeof(Man4FwBinaryHeader) || fwHdrOff + fwHdr.len > size) return false;

    const size_t modOff = fwHdrOff + fwHdr.len;
    if (fwHdr.numModuleEntries > 256u) return false;
    if (modOff + static_cast<size_t>(fwHdr.numModuleEntries) * sizeof(Man4ModuleEntry) > size) {
        return false;
    }

    out.payloadOffset = extHdr.len;
    out.payloadSize   = static_cast<uint32_t>(payloadSize);
    out.fwMajor       = fwHdr.majorVersion;
    out.fwMinor       = fwHdr.minorVersion;
    out.fwHotfix      = fwHdr.hotfixVersion;
    out.fwBuild       = fwHdr.buildVersion;
    out.numModules    = fwHdr.numModuleEntries;

    for (uint32_t i = 0; i < fwHdr.numModuleEntries; ++i) {
        Man4ModuleEntry mod{};
        memcpy(&mod, data + modOff + i * sizeof(Man4ModuleEntry), sizeof(mod));
        if (memcmp(mod.uuid, kCopierModuleUuid, sizeof(kCopierModuleUuid)) == 0) {
            out.copierModuleId = static_cast<uint16_t>(i);
            out.hasCopier = true;
            break;
        }
    }
    return out.hasCopier;
}

// ============================================================================
// ACPI NHLT Table Parser (Extract DMIC Capture Endpoint Format Blob)
// ============================================================================
constexpr uint32_t kNhltMagic             = 0x544C484Eu; // "NHLT"
constexpr uint8_t  kNhltLinkDmic          = 2u;
constexpr uint8_t  kNhltDirCapture        = 1u;

struct NhltDmicMatch {
    uint8_t  instanceId;
    uint16_t channels;
    uint32_t sampleRate;
    uint16_t bitsPerSample;
    uint16_t validBitsPerSample;
    uint32_t blobOffset;
    uint32_t blobSize;
};

inline uint16_t readLE16(const uint8_t *p) {
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8));
}

inline uint32_t readLE32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline bool findNhltDmicBlob(const uint8_t *table, size_t tableSize,
                             uint32_t wantRate, uint16_t wantChannels,
                             uint16_t wantBits, NhltDmicMatch &out) {
    memset(&out, 0, sizeof(out));
    if (!table || tableSize < 37u) return false;
    if (readLE32(table) != kNhltMagic) return false;

    const uint32_t declaredLen = readLE32(table + 4);
    if (declaredLen < 37u || declaredLen > tableSize) return false;

    const uint8_t epCount = table[36];
    size_t off = 37u;
    for (uint8_t i = 0; i < epCount; ++i) {
        if (off + 23u > declaredLen) return false;
        const uint32_t epLen = readLE32(table + off);
        if (epLen < 24u || off + epLen > declaredLen) return false;

        const uint8_t linkType  = table[off + 4];
        const uint8_t instId    = table[off + 5];
        const uint8_t direction = table[off + 17];
        const uint32_t cfgSize  = readLE32(table + off + 19);
        const size_t fmtCntOff  = off + 23u + cfgSize;
        if (fmtCntOff + 1u > off + epLen) {
            off += epLen;
            continue;
        }

        if (linkType == kNhltLinkDmic && direction == kNhltDirCapture) {
            const uint8_t fmtCnt = table[fmtCntOff];
            size_t p = fmtCntOff + 1u;
            for (uint8_t j = 0; j < fmtCnt; ++j) {
                if (p + 44u > off + epLen) break;
                const uint16_t ch        = readLE16(table + p + 2);
                const uint32_t sr        = readLE32(table + p + 4);
                const uint16_t bps       = readLE16(table + p + 14);
                const uint16_t validBps  = readLE16(table + p + 18);
                const uint32_t blobSz    = readLE32(table + p + 40);
                if (p + 44u + blobSz > off + epLen) break;

                if (sr == wantRate && ch == wantChannels && bps == wantBits &&
                    blobSz > 0 && (blobSz % 4u) == 0u &&
                    sizeof(Ipc4CopierData) + blobSz <= kDspIpc4MaxMsgBytes) {
                    out.instanceId         = instId;
                    out.channels           = ch;
                    out.sampleRate         = sr;
                    out.bitsPerSample      = bps;
                    out.validBitsPerSample = validBps;
                    out.blobOffset         = static_cast<uint32_t>(p + 44u);
                    out.blobSize           = blobSz;
                    return true;
                }
                p += 44u + blobSz;
            }
        }
        off += epLen;
    }
    return false;
}

// ============================================================================
// IPC4 DMIC & Host Capture Copier Payload Builders
// ============================================================================
inline Ipc4AudioFormat makePcmFormat(uint32_t rate, uint32_t channels, uint32_t bitDepth,
                                     uint32_t validBits) {
    Ipc4AudioFormat fmt{};
    fmt.samplingFrequency = rate;
    fmt.bitDepth          = bitDepth;
    fmt.chMap             = (channels == 1u) ? 0xFFFFFFF0u : kIpc4ChMapStereo;
    fmt.chCfg             = (channels == 1u) ? kIpc4ChCfgMono : kIpc4ChCfgStereo;
    fmt.interleavingStyle = kIpc4Interleaved;
    fmt.fmtCfg            = ipc4MakeFmtCfg(channels, validBits, kIpc4SampleTypeLsbInt);
    return fmt;
}

// Build complete DMIC DAI Copier init payload (80B header + NHLT blob)
inline size_t buildDmicCopierInitPayload(uint8_t *dst, size_t dstCap,
                                         uint8_t dmicInstanceId,
                                         uint32_t rate, uint32_t channels, uint32_t bitDepth,
                                         const uint8_t *nhltBlob, uint32_t nhltBlobSize) {
    if (!dst || !nhltBlob || nhltBlobSize == 0 || (nhltBlobSize % 4u) != 0) return 0;
    const size_t total = sizeof(Ipc4CopierData) + nhltBlobSize;
    if (total > dstCap || total > kDspIpc4MaxMsgBytes) return 0;

    // 1 ms chunk size in bytes: (rate / 1000) * channels * (bitDepth / 8)
    const uint32_t bytesPerMs = (rate / 1000u) * channels * (bitDepth / 8u);
    const Ipc4AudioFormat fmt = makePcmFormat(rate, channels, bitDepth, bitDepth);

    Ipc4CopierData cd{};
    cd.baseConfig.cpc         = 0u; // 0 = disable clock scaling (full DSP clock)
    cd.baseConfig.ibs         = bytesPerMs;
    cd.baseConfig.obs         = bytesPerMs;
    cd.baseConfig.isPages     = 1u;
    cd.baseConfig.audioFmt    = fmt;
    cd.outFormat              = fmt;
    cd.copierFeatureMask      = 0u;
    cd.gtwCfg.nodeId          = ipc4NodeId(kIpc4GtwNodeDmicIn, dmicInstanceId & 0x7u);
    cd.gtwCfg.dmaBufferSize   = 2u * bytesPerMs; // SOF_IPC4_MIN_DMA_BUFFER_SIZE * obs
    cd.gtwCfg.configLengthDwords = nhltBlobSize / 4u;

    memcpy(dst, &cd, sizeof(cd));
    memcpy(dst + sizeof(cd), nhltBlob, nhltBlobSize);
    return total;
}

// Build complete Host Input (Capture) Copier init payload (80B header + 4B gtw_attr)
inline size_t buildHostCaptureCopierInitPayload(uint8_t *dst, size_t dstCap,
                                                uint8_t captureStreamTag,
                                                uint32_t rate, uint32_t channels, uint32_t bitDepth) {
    if (!dst || captureStreamTag == 0) return 0;
    const size_t total = sizeof(Ipc4CopierData) + sizeof(uint32_t);
    if (total > dstCap) return 0;

    const uint32_t bytesPerMs = (rate / 1000u) * channels * (bitDepth / 8u);
    const Ipc4AudioFormat fmt = makePcmFormat(rate, channels, bitDepth, bitDepth);

    Ipc4CopierData cd{};
    cd.baseConfig.cpc         = 0u;
    cd.baseConfig.ibs         = bytesPerMs;
    cd.baseConfig.obs         = bytesPerMs;
    cd.baseConfig.isPages     = 1u;
    cd.baseConfig.audioFmt    = fmt;
    cd.outFormat              = fmt;
    cd.copierFeatureMask      = 0u;
    // Host Input (Capture) node: node_type = 1, node_index = stream_tag - 1
    cd.gtwCfg.nodeId          = ipc4NodeId(kIpc4GtwNodeHostIn, static_cast<uint32_t>(captureStreamTag - 1u));
    cd.gtwCfg.dmaBufferSize   = 2u * bytesPerMs;
    cd.gtwCfg.configLengthDwords = 1u; // 1 dword sof_ipc4_gtw_attributes (all 0)

    const uint32_t gtwAttr = 0u;
    memcpy(dst, &cd, sizeof(cd));
    memcpy(dst + sizeof(cd), &gtwAttr, sizeof(gtwAttr));
    return total;
}

// ============================================================================
// Pure-integer S32 PCM -> IEEE-754 float32 conversion (zero FPU/SSE in kernel!)
// gainQ16: 0x10000 = 1.0x (0 dB), 0x40000 = 4.0x (+12 dB), 0 = mute.
// ============================================================================
inline uint32_t pcmS32ToFloat32Bits(int32_t sample, uint32_t gainQ16) {
    if (sample == 0 || gainQ16 == 0) return 0u;

    const uint32_t sign = (sample < 0) ? 0x80000000u : 0u;
    const uint64_t absVal = (sample < 0)
        ? (0ULL - static_cast<uint64_t>(static_cast<int64_t>(sample)))
        : static_cast<uint64_t>(sample);

    // Apply Q16 gain and clamp to 1.0 full scale (0x80000000)
    uint64_t scaled = (absVal * static_cast<uint64_t>(gainQ16)) >> 16;
    if (scaled == 0) return 0u;
    if (scaled >= 0x80000000ULL) {
        return sign | 0x3F800000u; // +/- 1.0f
    }

    const uint32_t mag = static_cast<uint32_t>(scaled); // in [1, 0x7FFFFFFF]
    const int lz = __builtin_clz(mag);                  // in [1, 31]
    uint32_t exp = static_cast<uint32_t>(127 - lz);     // in [96, 126]
    const uint32_t norm = mag << lz;                    // leading 1 at bit 31
    // Round-to-nearest on bits [7:0]
    uint32_t mant = (norm >> 8) & 0x7FFFFFu;
    if ((norm & 0xFFu) > 0x80u || ((norm & 0xFFu) == 0x80u && (mant & 1u))) {
        ++mant;
        if (mant >= 0x800000u) {
            mant = 0u;
            ++exp;
        }
    }
    return sign | (exp << 23) | mant;
}

} // namespace IntelSOF
