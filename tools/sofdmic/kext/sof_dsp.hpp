// SPDX-License-Identifier: BSD-3-Clause
// sof_dsp.hpp — Pure C++17 template<class BusIO> Intel cAVS 2.5 DSP loader,
// polling SOF IPC4 engine, and DMIC capture pipeline controller.
// Designed for zero-interrupt coexistence with AppleHDAController on HDEF@1F,3.

#pragma once

#include "sof_regs.hpp"

namespace IntelSOF {

enum class Status : int32_t {
    Ok                   = 0,
    InvalidArg           = -1,
    DeviceNotReady       = -2,
    MissingCaps          = -3,
    NoFreeStream         = -4,
    DspUnreachable       = -5,
    CorePowerTimeout     = -6,
    CoreResetTimeout     = -7,
    RomAckTimeout        = -8,
    RomInitTimeout       = -9,
    FwDownloadTimeout    = -10,
    FwReadyTimeout       = -11,
    StreamTimeout        = -12,
    IpcTxBusyTimeout     = -13,
    IpcReplyTimeout      = -14,
    IpcFwError           = -15,
    NotBooted            = -16,
};

struct StreamSnapshot {
    uint32_t ctl;
    uint32_t lpib;
    uint32_t cbl;
    uint32_t bdlpl;
    uint32_t bdlpu;
    uint16_t fmt;
    uint16_t fifos;
    uint32_t dpib;
};

struct HardwareProbe {
    uint16_t vendorId;
    uint16_t deviceId;
    uint16_t pciCommand;
    uint16_t pciPmcsr;
    uint32_t pciPgctl;
    uint32_t pciCgctl;

    uint16_t gcap;
    uint32_t gctl;
    uint32_t llch;
    uint32_t intctl;
    uint32_t intsts;
    uint32_t dplbase;
    uint32_t em2;
    uint8_t  ltrp;

    uint32_t ppCapOff;
    uint32_t spibCapOff;
    uint32_t mlCapOff;
    uint32_t drsmCapOff;
    uint32_t gtsCapOff;
    uint32_t ppctl;

    uint8_t  numCapture;
    uint8_t  numPlayback;
    uint8_t  chosenCaptureIdx;
    uint8_t  chosenCaptureTag;
    uint8_t  chosenLoaderIdx;
    uint8_t  chosenLoaderTag;
    bool     hasFreeStreams;

    uint32_t adspcs;
    uint32_t hipcidr;
    uint32_t hipcida;
    uint32_t hipctdr;
    uint32_t romStatus;
    uint32_t romError;

    StreamSnapshot streams[16];
};

struct DmaBufferInfo {
    uint64_t bdlPhys;
    uint32_t numFrags;
    uint32_t bufferBytes;
};

struct Ipc4Result {
    Status   status;
    uint32_t replyPrimary;
    uint32_t replyExtension;
    uint32_t fwErrorCode;
};

struct CaptureConfig {
    uint16_t copierModuleId;
    uint8_t  dmicInstanceId;
    uint32_t sampleRate;    // e.g. 48000
    uint32_t channels;      // e.g. 2
    uint32_t bitDepth;      // 32 or 16
    bool     twoPipelines;  // false = single pipeline 0; true = pipe 0 (DAI) -> pipe 1 (Host)
    const uint8_t *nhltBlob;
    uint32_t nhltBlobSize;
};

struct SavedRegState {
    bool     valid;
    uint32_t pciPgctl;
    uint32_t pciCgctl;
    uint32_t em2;
    uint8_t  ltrp;
    bool     gprocenWasClear;
};

template <class BusIO>
class CavsDspController {
public:
    HardwareProbe probe{};
    SavedRegState saved{};
    bool          dspBooted = false;
    bool          pipelineActive = false;
    bool          captureRunning = false;
    bool          usedTwoPipelines = false;
    uint8_t       activeCaptureIdx = 0;
    uint8_t       activeCaptureTag = 0;
    uint8_t       activeLoaderIdx  = 0;
    uint32_t      activeCaptureBufBytes = 0;
    uint32_t      lastFwReadyPrimary = 0;
    uint32_t      lastFwReadyExt = 0;
    uint32_t      lastRomStatus = 0;
    uint32_t      lastRomError = 0;
    uint32_t      lastIpcErrorCode = 0;
    uint32_t      bootAttemptsUsed = 0;

    // 100% read-only hardware snapshot into caller-provided struct (safe during active streaming!)
    Status snapshotHardware(BusIO &io, uint16_t vid, uint16_t did, HardwareProbe &out) const {
        memset(&out, 0, sizeof(out));
        out.vendorId   = vid;
        out.deviceId   = did;
        out.pciCommand = io.pciRead16(0x04u);
        out.pciPgctl   = io.pciRead32(kPciRegPGCTL);
        out.pciCgctl   = io.pciRead32(kPciRegCGCTL);

        out.gcap    = io.hdaRead16(kHdaRegGCAP);
        out.gctl    = io.hdaRead32(kHdaRegGCTL);
        out.llch    = io.hdaRead32(kHdaRegLLCH);
        out.intctl  = io.hdaRead32(kHdaRegINTCTL);
        out.intsts  = io.hdaRead32(kHdaRegINTSTS);
        out.dplbase = io.hdaRead32(kHdaRegDPLBASE);
        out.em2     = io.hdaRead32(kHdaVS_EM2);
        out.ltrp    = io.hdaRead8(kHdaVS_LTRP);

        if (out.gcap == 0xFFFFu || out.gctl == 0xFFFFFFFFu) {
            return Status::DeviceNotReady;
        }
        if ((out.gctl & kHdaGCTL_CRST) == 0) {
            return Status::DeviceNotReady;
        }

        out.numCapture  = static_cast<uint8_t>((out.gcap >> 8) & 0x0Fu);
        out.numPlayback = static_cast<uint8_t>((out.gcap >> 12) & 0x0Fu);
        const uint32_t totalStreams = static_cast<uint32_t>(out.numCapture) + out.numPlayback;

        // Walk HDA Extended Capabilities from LLCH
        uint32_t off = out.llch & kHdaCapNextMask;
        for (int count = 0; count < 16 && off != 0 && off < 0x4000u; ++count) {
            const uint32_t cap = io.hdaRead32(off);
            if (cap == 0xFFFFFFFFu) break;
            const uint32_t capId = (cap >> kHdaCapIdShift) & kHdaCapIdMask;
            switch (capId) {
                case kHdaCapIdGTS:  out.gtsCapOff  = off; break;
                case kHdaCapIdML:   out.mlCapOff   = off; break;
                case kHdaCapIdPP:   out.ppCapOff   = off; break;
                case kHdaCapIdSPIB: out.spibCapOff = off; break;
                case kHdaCapIdDRSM: out.drsmCapOff = off; break;
                default: break;
            }
            const uint32_t nextOff = cap & kHdaCapNextMask;
            if (nextOff == off) break;
            off = nextOff;
        }

        if (out.ppCapOff) {
            out.ppctl = io.hdaRead32(out.ppCapOff + kHdaPP_PPCTL);
        }

        // Snapshot all streams read-only
        const uint32_t snapCount = (totalStreams < 16u) ? totalStreams : 16u;
        for (uint32_t i = 0; i < snapCount; ++i) {
            const uint32_t sd = hdaStreamOffset(i);
            out.streams[i].ctl   = io.hdaRead32(sd + kHdaSDRegCTL);
            out.streams[i].lpib  = io.hdaRead32(sd + kHdaSDRegLPIB);
            out.streams[i].cbl   = io.hdaRead32(sd + kHdaSDRegCBL);
            out.streams[i].bdlpl = io.hdaRead32(sd + kHdaSDRegBDLPL);
            out.streams[i].bdlpu = io.hdaRead32(sd + kHdaSDRegBDLPU);
            out.streams[i].fmt   = io.hdaRead16(sd + kHdaSDRegFMT);
            out.streams[i].fifos = io.hdaRead16(sd + kHdaSDRegFIFOS);
            out.streams[i].dpib  = io.hdaRead32(hdaDpibOffset(i));
        }

        // Snapshot BAR4 read-only (will be 0xFFFFFFFF if GPROCEN is 0)
        out.adspcs    = io.dspRead32(kDspRegADSPCS);
        out.hipcidr   = io.dspRead32(kDspRegHIPCIDR);
        out.hipcida   = io.dspRead32(kDspRegHIPCIDA);
        out.hipctdr   = io.dspRead32(kDspRegHIPCTDR);
        out.romStatus = io.dspRead32(kDspRomStatusReg);
        out.romError  = io.dspRead32(kDspRomErrorReg);

        if (out.ppCapOff == 0 || out.spibCapOff == 0) {
            return Status::MissingCaps;
        }

        // Choose highest unused Capture stream (leaving stream 0 for AppleHDAController)
        bool foundCap = false;
        if (out.numCapture >= 2u) {
            for (int i = static_cast<int>(out.numCapture) - 1; i >= 1; --i) {
                if (isStreamIdle(out.streams[i])) {
                    out.chosenCaptureIdx = static_cast<uint8_t>(i);
                    out.chosenCaptureTag = static_cast<uint8_t>(i + 1);
                    foundCap = true;
                    break;
                }
            }
        }

        // Choose highest unused Playback stream (leaving first output stream for AppleHDAController)
        bool foundPb = false;
        if (out.numPlayback >= 2u) {
            const int firstPb = static_cast<int>(out.numCapture);
            const int lastPb  = firstPb + static_cast<int>(out.numPlayback) - 1;
            for (int i = lastPb; i >= firstPb + 1; --i) {
                if (i < 16 && isStreamIdle(out.streams[i])) {
                    out.chosenLoaderIdx = static_cast<uint8_t>(i);
                    out.chosenLoaderTag = static_cast<uint8_t>((i - firstPb) + 1);
                    foundPb = true;
                    break;
                }
            }
        }

        out.hasFreeStreams = (foundCap && foundPb);
        return out.hasFreeStreams ? Status::Ok : Status::NoFreeStream;
    }

    // 100% read-only hardware discovery & stream selection into controller state
    Status probeHardware(BusIO &io, uint16_t vid, uint16_t did) {
        return snapshotHardware(io, vid, did, probe);
    }

    // Boot SOF IPC4 firmware via CL-DMA with ICCMAX workaround (polling, zero IRQ)
    Status bootFirmware(BusIO &io, const DmaBufferInfo &clDma, const DmaBufferInfo &iccmaxDma) {
        if (!probe.ppCapOff || !probe.spibCapOff || !probe.hasFreeStreams) {
            return Status::MissingCaps;
        }
        if (!clDma.bdlPhys || !clDma.numFrags || !clDma.bufferBytes ||
            !iccmaxDma.bdlPhys || !iccmaxDma.numFrags || !iccmaxDma.bufferBytes) {
            return Status::InvalidArg;
        }

        // Re-verify chosen streams are still unused by AppleHDAController
        if (!isStreamIdleLive(io, probe.chosenCaptureIdx) ||
            !isStreamIdleLive(io, probe.chosenLoaderIdx)) {
            return Status::NoFreeStream;
        }
        activeCaptureIdx = probe.chosenCaptureIdx;
        activeCaptureTag = probe.chosenCaptureTag;
        activeLoaderIdx  = probe.chosenLoaderIdx;

        // Save original registers once so powerDownDsp restores exact hardware state
        if (!saved.valid) {
            saved.pciPgctl        = io.pciRead32(kPciRegPGCTL);
            saved.pciCgctl        = io.pciRead32(kPciRegCGCTL);
            saved.em2             = io.hdaRead32(kHdaVS_EM2);
            saved.ltrp            = io.hdaRead8(kHdaVS_LTRP);
            saved.gprocenWasClear = ((io.hdaRead32(probe.ppCapOff + kHdaPP_PPCTL) & kHdaPPCTL_GPROCEN) == 0);
            saved.valid           = true;
        }

        // 1. Enable Processing Pipe global enable (DO NOT set PIE!)
        hdaUpdate32(io, probe.ppCapOff + kHdaPP_PPCTL, kHdaPPCTL_GPROCEN, kHdaPPCTL_GPROCEN);
        io.delayUs(100);

        if (io.dspRead32(kDspRegADSPCS) == 0xFFFFFFFFu) {
            restoreHardwareOnFailure(io);
            return Status::DspUnreachable;
        }

        // 2. Pre-FW run: disable DSP clock gating, power gating, and DMI L1
        setClockPowerGating(io, false, true);

        // 3. Prepare & start ICCMAX dummy capture stream + LTRP guardband = 95 us
        const uint8_t origLtrpGb = io.hdaRead8(kHdaVS_LTRP) & kHdaVS_LTRP_GB_MASK;
        Status st = prepareIccmaxStream(io, probe.chosenCaptureIdx, iccmaxDma);
        if (st != Status::Ok) {
            restoreHardwareOnFailure(io);
            return st;
        }

        // 4. Prepare CL-DMA playback stream (with SPIB enabled = stripped FW size)
        st = prepareStream(io, probe.chosenLoaderIdx, probe.chosenLoaderTag,
                           kHdaCLStreamFormat, clDma, true);
        if (st != Status::Ok) {
            cleanupStream(io, probe.chosenCaptureIdx, false);
            restoreLtrp(io, origLtrpGb);
            restoreHardwareOnFailure(io);
            return st;
        }

        // 5. Try ROM init up to 3 times (matches Linux HDA_FW_BOOT_ATTEMPTS)
        bootAttemptsUsed = 0;
        st = Status::RomInitTimeout;
        for (uint32_t attempt = 1; attempt <= 3u; ++attempt) {
            bootAttemptsUsed = attempt;
            st = clDspInitCore0(io, probe.chosenLoaderTag);
            if (st == Status::Ok) break;
            coreStallResetPowerDown(io, 0x1u);
            io.sleepMs(5);
        }

        if (st == Status::Ok) {
            // 6. Start CL-DMA playback and wait for FW_ENTERED
            st = runCodeLoaderDma(io, probe.chosenLoaderIdx);
        }

        // Always clean up CL-DMA and ICCMAX streams and restore LTRP guardband
        cleanupStream(io, probe.chosenLoaderIdx, true);
        cleanupStream(io, probe.chosenCaptureIdx, false);
        restoreLtrp(io, origLtrpGb);

        if (st != Status::Ok) {
            lastRomStatus = io.dspRead32(kDspRomStatusReg);
            lastRomError  = io.dspRead32(kDspRomErrorReg);
            coreStallResetPowerDown(io, 0x1u);
            restoreHardwareOnFailure(io);
            return st;
        }

        // 7. Wait for SOF_IPC4_NOTIFY_FW_READY notification (2000 ms)
        st = waitForFwReady(io, 2000u);
        if (st != Status::Ok) {
            lastRomStatus = io.dspRead32(kDspRomStatusReg);
            lastRomError  = io.dspRead32(kDspRomErrorReg);
            coreStallResetPowerDown(io, 0x1u);
            restoreHardwareOnFailure(io);
            return st;
        }

        // 8. Post-FW run: re-enable DSP clock/power gating (keep L1SEN disabled while active)
        setClockPowerGating(io, true, false);
        dspBooted = true;
        return Status::Ok;
    }

    // Synchronous polling IPC4 request/reply (zero interrupts!)
    Ipc4Result sendIpc4(BusIO &io, uint32_t primary, uint32_t extension,
                        const void *txData, size_t txSize,
                        void *rxData = nullptr, size_t rxMaxSize = 0,
                        uint32_t timeoutMs = 500u) {
        Ipc4Result res{};
        res.status = Status::Ok;

        if (!dspBooted) {
            res.status = Status::NotBooted;
            return res;
        }
        if (txSize > kDspIpc4MaxMsgBytes) {
            res.status = Status::InvalidArg;
            return res;
        }

        // Drain any pending async DSP notifications before TX
        drainNotifications(io, 8u);

        // Wait for previous TX to complete
        if (!pollDspCleared(io, kDspRegHIPCIDR, kDspIPC_BUSY, 100000u)) {
            res.status = Status::IpcTxBusyTimeout;
            return res;
        }
        if (io.dspRead32(kDspRegHIPCIDA) & kDspIPC_DONE) {
            io.dspWrite32(kDspRegHIPCIDA, kDspIPC_DONE);
        }

        // Write payload into Host Outbox (SRAM Window 1 = 0xA0000)
        if (txSize > 0 && txData) {
            io.dspWriteBlock(kDspSramWindow1, txData, txSize);
        }

        // Ring IPC4 doorbell
        io.dspWrite32(kDspRegHIPCIDD, extension);
        io.dspWrite32(kDspRegHIPCIDR, (primary & kDspIPC_MSG_MASK) | kDspIPC_BUSY);

        // Poll for DSP ack (HIPCIDA.DONE) and reply (HIPCTDR.BUSY with DIR=1)
        const uint32_t maxIters = timeoutMs * 10u; // 100 us per iteration
        for (uint32_t i = 0; i < maxIters; ++i) {
            const uint32_t hipcida = io.dspRead32(kDspRegHIPCIDA);
            if (hipcida & kDspIPC_DONE) {
                io.dspWrite32(kDspRegHIPCIDA, kDspIPC_DONE);
            }

            const uint32_t hipctdr = io.dspRead32(kDspRegHIPCTDR);
            if (hipctdr & kDspIPC_BUSY) {
                const uint32_t hipctdd = io.dspRead32(kDspRegHIPCTDD);
                const uint32_t rPri = hipctdr & kDspIPC_MSG_MASK;
                const uint32_t rExt = hipctdd & kDspIPC_MSG_MASK;

                if (isIpc4Reply(rPri)) {
                    res.replyPrimary   = rPri;
                    res.replyExtension = rExt;
                    res.fwErrorCode    = ipc4ReplyStatus(rPri);
                    if (rxData && rxMaxSize > 0 && res.fwErrorCode == 0) {
                        io.dspReadBlock(kDspMboxUplinkOffset, rxData, rxMaxSize);
                    }
                    ackDspTargetIpc(io);
                    if (res.fwErrorCode != 0) {
                        lastIpcErrorCode = res.fwErrorCode;
                        res.status = Status::IpcFwError;
                    }
                    return res;
                } else {
                    // Async notification (e.g., LOG_BUFFER_STATUS) — ack and keep waiting
                    ackDspTargetIpc(io);
                }
            }
            io.delayUs(100);
        }

        res.status = Status::IpcReplyTimeout;
        return res;
    }

    // Create DMIC capture pipeline, bind DMIC Copier -> Host Capture Copier, start pipeline & DMA
    Status startDmicCapture(BusIO &io, const CaptureConfig &cfg, const DmaBufferInfo &capDma) {
        if (!dspBooted) return Status::NotBooted;
        if (captureRunning || pipelineActive) return Status::InvalidArg;
        if (!cfg.nhltBlob || cfg.nhltBlobSize == 0 || !capDma.bdlPhys ||
            !capDma.numFrags || !capDma.bufferBytes) {
            return Status::InvalidArg;
        }
        if (cfg.bitDepth != 16u && cfg.bitDepth != 32u) return Status::InvalidArg;

        if (!isStreamIdleLive(io, probe.chosenCaptureIdx)) {
            return Status::NoFreeStream;
        }
        activeCaptureIdx = probe.chosenCaptureIdx;
        activeCaptureTag = probe.chosenCaptureTag;

        const uint16_t hdaFmt = (cfg.bitDepth == 32u) ? kHdaFmt48k2ch32b : kHdaFmt48k2ch16b;
        Status st = prepareStream(io, activeCaptureIdx, activeCaptureTag,
                                  hdaFmt, capDma, false);
        if (st != Status::Ok) return st;

        // Build DMIC DAI Copier & Host Capture Copier payloads
        uint8_t dmicPayload[kDspIpc4MaxMsgBytes];
        const size_t dmicLen = buildDmicCopierInitPayload(
            dmicPayload, sizeof(dmicPayload), cfg.dmicInstanceId,
            cfg.sampleRate, cfg.channels, cfg.bitDepth, cfg.nhltBlob, cfg.nhltBlobSize);
        if (dmicLen == 0) {
            cleanupStream(io, activeCaptureIdx, false);
            return Status::InvalidArg;
        }

        uint8_t hostPayload[128];
        const size_t hostLen = buildHostCaptureCopierInitPayload(
            hostPayload, sizeof(hostPayload), activeCaptureTag,
            cfg.sampleRate, cfg.channels, cfg.bitDepth);
        if (hostLen == 0) {
            cleanupStream(io, activeCaptureIdx, false);
            return Status::InvalidArg;
        }

        const uint8_t daiPipeId  = 0u;
        const uint8_t hostPipeId = cfg.twoPipelines ? 1u : 0u;
        usedTwoPipelines = cfg.twoPipelines;

        // 1. CREATE_PIPELINE(s) — generous 8 pages per pipeline (4 KiB * 8 = 32 KiB)
        {
            const Ipc4Header h = makeCreatePipeline(daiPipeId, 0u, 8u, 0u, false);
            const auto r = sendIpc4(io, h.primary, h.extension, nullptr, 0);
            if (r.status != Status::Ok) {
                cleanupStream(io, activeCaptureIdx, false);
                return r.status;
            }
        }
        if (cfg.twoPipelines) {
            const Ipc4Header h = makeCreatePipeline(hostPipeId, 0u, 8u, 0u, false);
            const auto r = sendIpc4(io, h.primary, h.extension, nullptr, 0);
            if (r.status != Status::Ok) {
                const Ipc4Header del = makeDeletePipeline(daiPipeId);
                sendIpc4(io, del.primary, del.extension, nullptr, 0);
                cleanupStream(io, activeCaptureIdx, false);
                return r.status;
            }
        }
        pipelineActive = true;

        // 2. INIT_INSTANCE: DMIC DAI Copier (instance 0 on daiPipeId)
        {
            const Ipc4Header h = makeModInitInstance(cfg.copierModuleId, 0u, daiPipeId,
                                                     static_cast<uint32_t>(dmicLen), 0u, 0u);
            const auto r = sendIpc4(io, h.primary, h.extension, dmicPayload, dmicLen);
            if (r.status != Status::Ok) {
                teardownPipelinesAndStream(io);
                return r.status;
            }
        }

        // 3. INIT_INSTANCE: Host Capture Copier (instance 1 on hostPipeId)
        {
            const Ipc4Header h = makeModInitInstance(cfg.copierModuleId, 1u, hostPipeId,
                                                     static_cast<uint32_t>(hostLen), 0u, 0u);
            const auto r = sendIpc4(io, h.primary, h.extension, hostPayload, hostLen);
            if (r.status != Status::Ok) {
                teardownPipelinesAndStream(io);
                return r.status;
            }
        }

        // 4. MOD_BIND: DMIC Copier (inst 0, pin 0) -> Host Copier (inst 1, pin 0)
        {
            const Ipc4Header h = makeModBind(cfg.copierModuleId, 0u, 0u,
                                             cfg.copierModuleId, 1u, 0u);
            const auto r = sendIpc4(io, h.primary, h.extension, nullptr, 0);
            if (r.status != Status::Ok) {
                teardownPipelinesAndStream(io);
                return r.status;
            }
        }

        // 5. Trigger pipelines: UNINITIALIZED -> PAUSED -> RUNNING (sink first!)
        if (cfg.twoPipelines) {
            if (setPipelineState(io, hostPipeId, kIpc4PipeStatePaused) != Status::Ok ||
                setPipelineState(io, daiPipeId,  kIpc4PipeStatePaused) != Status::Ok ||
                setPipelineState(io, hostPipeId, kIpc4PipeStateRunning) != Status::Ok ||
                setPipelineState(io, daiPipeId,  kIpc4PipeStateRunning) != Status::Ok) {
                teardownPipelinesAndStream(io);
                return Status::IpcFwError;
            }
        } else {
            if (setPipelineState(io, daiPipeId, kIpc4PipeStatePaused) != Status::Ok ||
                setPipelineState(io, daiPipeId, kIpc4PipeStateRunning) != Status::Ok) {
                teardownPipelinesAndStream(io);
                return Status::IpcFwError;
            }
        }

        // 6. Start HDA Capture Stream DMA (ipc_first_on_start == true, ZERO IRQ bits!)
        st = startStreamDma(io, activeCaptureIdx);
        if (st != Status::Ok) {
            teardownPipelinesAndStream(io);
            return st;
        }

        activeCaptureBufBytes = capDma.bufferBytes;
        captureRunning = true;
        return Status::Ok;
    }

    // Stop DMIC capture and delete pipeline cleanly (DSP remains booted or ready to power down)
    Status stopDmicCapture(BusIO &io) {
        if (!captureRunning && !pipelineActive) return Status::Ok;
        teardownPipelinesAndStream(io);
        return Status::Ok;
    }

    // Read current DMA byte offset inside circular capture buffer [0 .. activeCaptureBufBytes - 1]
    uint32_t readCapturePositionBytes(BusIO &io) const {
        if (!captureRunning || activeCaptureBufBytes == 0) return 0;
        uint32_t pos = io.hdaRead32(hdaDpibOffset(activeCaptureIdx));
        if (pos >= activeCaptureBufBytes) {
            pos = io.hdaRead32(hdaStreamOffset(activeCaptureIdx) + kHdaSDRegLPIB);
            if (pos >= activeCaptureBufBytes) pos = 0;
        }
        return pos;
    }

    // Read 64-bit monotonic Linear DMA Position from PPHC[capIdx]
    uint64_t readCaptureLdp(BusIO &io) const {
        if (!probe.ppCapOff) return 0;
        const uint8_t capIdx = captureRunning ? activeCaptureIdx : probe.chosenCaptureIdx;
        const uint32_t pphc = probe.ppCapOff + kHdaPP_PPHC_BASE +
                              kHdaPP_PPHC_STRIDE * capIdx;
        const uint32_t lo = io.hdaRead32(pphc + kHdaPP_PPHC_LDPL);
        const uint32_t hi = io.hdaRead32(pphc + kHdaPP_PPHC_LDPU);
        return (static_cast<uint64_t>(hi) << 32) | lo;
    }

    // Complete DSP power-down & hardware restoration (for idle & S0ix sleep!)
    Status powerDownDsp(BusIO &io) {
        if (captureRunning || pipelineActive) {
            teardownPipelinesAndStream(io);
        }

        if (dspBooted) {
            // Notify BaseFW (mod=0, inst=0) that core 0 is entering D3 (best effort)
            Ipc4DxStateInfo dx{1u, 0u};
            const Ipc4Header h = makeModSetDx();
            sendIpc4(io, h.primary, h.extension, &dx, sizeof(dx), nullptr, 0, 100u);

            // Disable any DSP IPC interrupts
            io.dspWrite32(kDspRegADSPIC, 0u);
            io.dspWrite32(kDspRegHIPCCTL, 0u);

            // Stall + Reset + Power down Core 0
            coreStallResetPowerDown(io, 0x1u);
            dspBooted = false;
        }

        // Restore exact pre-boot PPCTL / EM2 / LTRP / PCI_CGCTL / PCI_PGCTL
        if (saved.valid && probe.ppCapOff) {
            // Ensure our stream PROCEN bits are cleared
            const uint32_t streamMask = (1u << activeCaptureIdx) | (1u << activeLoaderIdx) |
                                        (1u << probe.chosenCaptureIdx) | (1u << probe.chosenLoaderIdx);
            hdaUpdate32(io, probe.ppCapOff + kHdaPP_PPCTL, streamMask, 0u);
            if (saved.gprocenWasClear) {
                hdaUpdate32(io, probe.ppCapOff + kHdaPP_PPCTL, kHdaPPCTL_GPROCEN, 0u);
            }
            io.hdaWrite32(kHdaVS_EM2, saved.em2);
            restoreLtrp(io, saved.ltrp & kHdaVS_LTRP_GB_MASK);
            io.pciWrite32(kPciRegCGCTL, saved.pciCgctl);
            io.pciWrite32(kPciRegPGCTL, saved.pciPgctl);
            saved.valid = false;
        }

        return Status::Ok;
    }

private:
    static bool isStreamIdle(const StreamSnapshot &s) {
        return ((s.ctl & kHdaSDCTL_RUN) == 0) && (s.bdlpl == 0) && (s.bdlpu == 0);
    }

    static bool isStreamIdleLive(BusIO &io, uint8_t idx) {
        const uint32_t sd = hdaStreamOffset(idx);
        const uint32_t ctl   = io.hdaRead32(sd + kHdaSDRegCTL);
        const uint32_t bdlpl = io.hdaRead32(sd + kHdaSDRegBDLPL);
        const uint32_t bdlpu = io.hdaRead32(sd + kHdaSDRegBDLPU);
        return ((ctl & kHdaSDCTL_RUN) == 0) && (bdlpl == 0) && (bdlpu == 0);
    }

    static void hdaUpdate32(BusIO &io, uint32_t off, uint32_t mask, uint32_t val) {
        const uint32_t cur = io.hdaRead32(off);
        io.hdaWrite32(off, (cur & ~mask) | (val & mask));
    }

    // Safe 24-bit SDnCTL update without touching W1C SDnSTS byte at +0x03
    static void sdCtlUpdate(BusIO &io, uint32_t sdOff, uint32_t mask, uint32_t val) {
        const uint32_t cur = io.hdaRead32(sdOff + kHdaSDRegCTL) & 0x00FFFFFFu;
        const uint32_t nxt = ((cur & ~mask) | (val & mask)) & 0x00FFFFFFu;
        io.hdaWrite32(sdOff + kHdaSDRegCTL, nxt);
    }

    static void dspUpdate32(BusIO &io, uint32_t off, uint32_t mask, uint32_t val) {
        const uint32_t cur = io.dspRead32(off);
        io.dspWrite32(off, (cur & ~mask) | (val & mask));
    }

    static void pciUpdate32(BusIO &io, uint8_t reg, uint32_t mask, uint32_t val) {
        const uint32_t cur = io.pciRead32(reg);
        io.pciWrite32(reg, (cur & ~mask) | (val & mask));
    }

    static void restoreLtrp(BusIO &io, uint8_t gb) {
        const uint8_t cur = io.hdaRead8(kHdaVS_LTRP);
        io.hdaWrite8(kHdaVS_LTRP, static_cast<uint8_t>((cur & ~kHdaVS_LTRP_GB_MASK) | (gb & kHdaVS_LTRP_GB_MASK)));
    }

    void setClockPowerGating(BusIO &io, bool enable, bool touchL1) {
        pciUpdate32(io, kPciRegCGCTL, kPciCGCTL_ADSPDCGE, enable ? kPciCGCTL_ADSPDCGE : 0u);
        if (touchL1) {
            hdaUpdate32(io, kHdaVS_EM2, kHdaVS_EM2_L1SEN, enable ? kHdaVS_EM2_L1SEN : 0u);
        }
        pciUpdate32(io, kPciRegPGCTL, kPciPGCTL_ADSPPGD | kPciPGCTL_LSRMD,
                    enable ? 0u : kPciPGCTL_ADSPPGD);
    }

    static bool pollHdaMask(BusIO &io, uint32_t off, uint32_t mask, uint32_t expect, uint32_t timeoutUs) {
        for (uint32_t elapsed = 0; elapsed <= timeoutUs; elapsed += 10u) {
            if ((io.hdaRead32(off) & mask) == expect) return true;
            io.delayUs(10);
        }
        return false;
    }

    static bool pollDspMask(BusIO &io, uint32_t off, uint32_t mask, uint32_t expect, uint32_t timeoutUs) {
        for (uint32_t elapsed = 0; elapsed <= timeoutUs; elapsed += 50u) {
            if ((io.dspRead32(off) & mask) == expect) return true;
            io.delayUs(50);
        }
        return false;
    }

    static bool pollDspCleared(BusIO &io, uint32_t off, uint32_t mask, uint32_t timeoutUs) {
        return pollDspMask(io, off, mask, 0u, timeoutUs);
    }

    Status streamReset(BusIO &io, uint8_t idx) {
        const uint32_t sd = hdaStreamOffset(idx);
        sdCtlUpdate(io, sd, kHdaSDCTL_SRST, kHdaSDCTL_SRST);
        if (!pollHdaMask(io, sd + kHdaSDRegCTL, kHdaSDCTL_SRST, kHdaSDCTL_SRST, 3000u)) {
            return Status::StreamTimeout;
        }
        sdCtlUpdate(io, sd, kHdaSDCTL_SRST, 0u);
        io.delayUs(5);
        if (!pollHdaMask(io, sd + kHdaSDRegCTL, kHdaSDCTL_SRST, 0u, 3000u)) {
            return Status::StreamTimeout;
        }
        return Status::Ok;
    }

    void spibConfig(BusIO &io, uint8_t idx, bool enable, uint32_t size) {
        const uint32_t mask = (1u << idx);
        hdaUpdate32(io, probe.spibCapOff + kHdaSPIB_SPBFCCTL, mask, enable ? mask : 0u);
        io.hdaWrite32(probe.spibCapOff + kHdaSPIB_BASE + kHdaSPIB_STRIDE * idx, size);
    }

    Status prepareIccmaxStream(BusIO &io, uint8_t idx, const DmaBufferInfo &dma) {
        const uint32_t sd = hdaStreamOffset(idx);
        const uint32_t mask = (1u << idx);

        io.hdaWrite32(sd + kHdaSDRegBDLPL, 0u);
        io.hdaWrite32(sd + kHdaSDRegBDLPU, 0u);
        io.hdaWrite32(sd + kHdaSDRegBDLPL, static_cast<uint32_t>(dma.bdlPhys & 0xFFFFFFFFULL));
        io.hdaWrite32(sd + kHdaSDRegBDLPU, static_cast<uint32_t>(dma.bdlPhys >> 32));
        io.hdaWrite32(sd + kHdaSDRegCBL, dma.bufferBytes);
        io.hdaWrite16(sd + kHdaSDRegLVI, static_cast<uint16_t>(dma.numFrags - 1u));

        hdaUpdate32(io, probe.ppCapOff + kHdaPP_PPCTL, mask, mask);
        restoreLtrp(io, kHdaVS_LTRP_BOOT_GB);

        // Start dummy ICCMAX capture DMA (no interrupt bits!)
        sdCtlUpdate(io, sd, kHdaSDCTL_RUN | kHdaSDCTL_INT_MASK, kHdaSDCTL_RUN);
        return Status::Ok;
    }

    Status prepareStream(BusIO &io, uint8_t idx, uint8_t streamTag, uint16_t formatVal,
                         const DmaBufferInfo &dma, bool enableSpib) {
        const uint32_t sd = hdaStreamOffset(idx);
        const uint32_t mask = (1u << idx);

        // Decouple host/link DMA for this stream only
        hdaUpdate32(io, probe.ppCapOff + kHdaPP_PPCTL, mask, mask);

        // Ensure stopped and cleared
        sdCtlUpdate(io, sd, kHdaSDCTL_RUN | kHdaSDCTL_INT_MASK, 0u);
        if (!pollHdaMask(io, sd + kHdaSDRegCTL, kHdaSDCTL_RUN, 0u, 3000u)) {
            return Status::StreamTimeout;
        }
        io.hdaWrite8(sd + kHdaSDRegSTS, kHdaSDSTS_CLEAR_ALL);

        Status st = streamReset(io, idx);
        if (st != Status::Ok) return st;

        io.hdaWrite32(sd + kHdaSDRegBDLPL, 0u);
        io.hdaWrite32(sd + kHdaSDRegBDLPU, 0u);
        io.hdaWrite8(sd + kHdaSDRegSTS, kHdaSDSTS_CLEAR_ALL);

        // Set stream tag, CBL, format, LVI, BDL (NO interrupt bits!)
        sdCtlUpdate(io, sd, kHdaSDCTL_STRM_MASK | kHdaSDCTL_INT_MASK,
                    (static_cast<uint32_t>(streamTag & 0xFu) << kHdaSDCTL_STRM_SHIFT));
        io.hdaWrite32(sd + kHdaSDRegCBL, dma.bufferBytes);
        io.hdaWrite16(sd + kHdaSDRegFMT, formatVal);
        io.hdaWrite16(sd + kHdaSDRegLVI, static_cast<uint16_t>(dma.numFrags - 1u));
        io.hdaWrite32(sd + kHdaSDRegBDLPL, static_cast<uint32_t>(dma.bdlPhys & 0xFFFFFFFFULL));
        io.hdaWrite32(sd + kHdaSDRegBDLPU, static_cast<uint32_t>(dma.bdlPhys >> 32));

        if (enableSpib) {
            spibConfig(io, idx, true, dma.bufferBytes);
        }
        return Status::Ok;
    }

    Status startStreamDma(BusIO &io, uint8_t idx) {
        const uint32_t sd = hdaStreamOffset(idx);
        sdCtlUpdate(io, sd, kHdaSDCTL_RUN | kHdaSDCTL_INT_MASK, kHdaSDCTL_RUN);
        if (!pollHdaMask(io, sd + kHdaSDRegCTL, kHdaSDCTL_RUN, kHdaSDCTL_RUN, 3000u)) {
            return Status::StreamTimeout;
        }
        return Status::Ok;
    }

    void stopStreamDma(BusIO &io, uint8_t idx) {
        const uint32_t sd = hdaStreamOffset(idx);
        sdCtlUpdate(io, sd, kHdaSDCTL_RUN | kHdaSDCTL_INT_MASK, 0u);
        pollHdaMask(io, sd + kHdaSDRegCTL, kHdaSDCTL_RUN, 0u, 3000u);
        io.hdaWrite8(sd + kHdaSDRegSTS, kHdaSDSTS_CLEAR_ALL);
    }

    void cleanupStream(BusIO &io, uint8_t idx, bool disableSpib) {
        const uint32_t sd = hdaStreamOffset(idx);
        stopStreamDma(io, idx);
        if (disableSpib) {
            spibConfig(io, idx, false, 0u);
        }
        streamReset(io, idx);
        io.hdaWrite32(sd + kHdaSDRegBDLPL, 0u);
        io.hdaWrite32(sd + kHdaSDRegBDLPU, 0u);
        io.hdaWrite32(sd + kHdaSDRegCBL, 0u);
        io.hdaWrite16(sd + kHdaSDRegLVI, 0u);
        io.hdaWrite32(sd + kHdaSDRegCTL, 0u);
        hdaUpdate32(io, probe.ppCapOff + kHdaPP_PPCTL, (1u << idx), 0u);
    }

    Status coreStallResetPowerDown(BusIO &io, uint32_t coreMask) {
        dspUpdate32(io, kDspRegADSPCS, kDspADSPCS_CSTALL(coreMask), kDspADSPCS_CSTALL(coreMask));
        dspUpdate32(io, kDspRegADSPCS, kDspADSPCS_CRST(coreMask), kDspADSPCS_CRST(coreMask));
        pollDspMask(io, kDspRegADSPCS, kDspADSPCS_CRST(coreMask), kDspADSPCS_CRST(coreMask), 50000u);
        dspUpdate32(io, kDspRegADSPCS, kDspADSPCS_SPA(coreMask), 0u);
        if (!pollDspMask(io, kDspRegADSPCS, kDspADSPCS_CPA(coreMask), 0u, 50000u)) {
            return Status::CorePowerTimeout;
        }
        return Status::Ok;
    }

    Status clDspInitCore0(BusIO &io, uint8_t loaderStreamTag) {
        constexpr uint32_t kCore0 = 0x1u;

        // If core 0 was left running, reset & power it down cleanly first
        if (io.dspRead32(kDspRegADSPCS) & kDspADSPCS_CPA(kCore0)) {
            coreStallResetPowerDown(io, kCore0);
            io.delayUs(500);
        }

        // Step 1: Ensure core 0 is stalled & in reset before powering up
        dspUpdate32(io, kDspRegADSPCS, kDspADSPCS_CRST(kCore0) | kDspADSPCS_CSTALL(kCore0),
                    kDspADSPCS_CRST(kCore0) | kDspADSPCS_CSTALL(kCore0));
        dspUpdate32(io, kDspRegADSPCS, kDspADSPCS_SPA(kCore0), kDspADSPCS_SPA(kCore0));
        if (!pollDspMask(io, kDspRegADSPCS, kDspADSPCS_CPA(kCore0), kDspADSPCS_CPA(kCore0), 50000u)) {
            return Status::CorePowerTimeout;
        }

        // Step 1b: Set all TGL/ADL/RPL SSPs to consumer/provider mode
        for (uint32_t i = 0; i < kDspSspCountTgl; ++i) {
            dspUpdate32(io, kDspSspBaseOffset + i * kDspSspStride + kDspSspRegSSC1,
                        kDspSspSetCbpCfp, kDspSspSetCbpCfp);
        }

        // Keep DSP PCI interrupts completely masked (ADSPIC=0, PPCTL.PIE=0),
        // while enabling HIPCCTL internal status signaling (matches Linux cAVS 2.5)
        io.dspWrite32(kDspRegADSPIC, 0u);
        io.dspWrite32(kDspRegHIPCCTL, kDspHIPCCTL_BUSY | kDspHIPCCTL_DONE);

        // Clear any stale HIPCIDA.DONE before sending ROM_CONTROL
        if (io.dspRead32(kDspRegHIPCIDA) & kDspIPC_DONE) {
            io.dspWrite32(kDspRegHIPCIDA, kDspIPC_DONE);
        }

        // Step 2: Send ROM_CONTROL IPC with 0-based playback DMA stream index
        const uint32_t ipcHdr = kDspIPC_BUSY | kDspRomIpcControl | kDspRomIpcPurgeFw |
                                (static_cast<uint32_t>(loaderStreamTag - 1u) << 9);
        io.dspWrite32(kDspRegHIPCIDR, ipcHdr);

        // Step 3: Release reset & unstall core 0
        dspUpdate32(io, kDspRegADSPCS, kDspADSPCS_CRST(kCore0), 0u);
        if (!pollDspMask(io, kDspRegADSPCS, kDspADSPCS_CRST(kCore0), 0u, 50000u)) {
            return Status::CoreResetTimeout;
        }
        dspUpdate32(io, kDspRegADSPCS, kDspADSPCS_CSTALL(kCore0), 0u);

        // Verify core 0 is powered and running
        const uint32_t adspcs = io.dspRead32(kDspRegADSPCS);
        if ((adspcs & kDspADSPCS_CPA(kCore0)) == 0 ||
            (adspcs & kDspADSPCS_SPA(kCore0)) == 0 ||
            (adspcs & kDspADSPCS_CRST(kCore0)) != 0 ||
            (adspcs & kDspADSPCS_CSTALL(kCore0)) != 0) {
            return Status::CoreResetTimeout;
        }

        // Step 4: Wait for ROM to ACK ROM_CONTROL (HIPCIDA.DONE)
        if (!pollDspMask(io, kDspRegHIPCIDA, kDspIPC_DONE, kDspIPC_DONE, 500000u)) {
            return Status::RomAckTimeout;
        }
        io.dspWrite32(kDspRegHIPCIDA, kDspIPC_DONE);

        // Step 5: Wait for ROM_STATUS == FSR_STATE_INIT_DONE (0x1)
        for (uint32_t elapsed = 0; elapsed <= 300000u; elapsed += 500u) {
            const uint32_t fsr = io.dspRead32(kDspRomStatusReg);
            if ((fsr & kFsrStateMask) == kFsrStateInitDone) {
                return Status::Ok;
            }
            io.delayUs(500);
        }
        return Status::RomInitTimeout;
    }

    Status runCodeLoaderDma(BusIO &io, uint8_t loaderIdx) {
        Status st = startStreamDma(io, loaderIdx);
        if (st != Status::Ok) return st;

        // Poll ROM_STATUS until FSR_STATE_FW_ENTERED (0x5), up to 3000 ms
        bool entered = false;
        for (uint32_t ms = 0; ms < 3000u; ++ms) {
            const uint32_t fsr = io.dspRead32(kDspRomStatusReg);
            if ((fsr & kFsrStateMask) == kFsrStateFwEntered) {
                entered = true;
                break;
            }
            io.sleepMs(1);
        }

        stopStreamDma(io, loaderIdx);
        return entered ? Status::Ok : Status::FwDownloadTimeout;
    }

    static void ackDspTargetIpc(BusIO &io) {
        io.dspWrite32(kDspRegHIPCTDR, kDspIPC_BUSY); // W1C clear BUSY
        io.dspWrite32(kDspRegHIPCTDA, kDspIPC_DONE); // Tell DSP host processed msg
    }

    void drainNotifications(BusIO &io, uint32_t maxCount) {
        for (uint32_t i = 0; i < maxCount; ++i) {
            const uint32_t hipctdr = io.dspRead32(kDspRegHIPCTDR);
            if ((hipctdr & kDspIPC_BUSY) == 0) break;
            ackDspTargetIpc(io);
            io.delayUs(20);
        }
    }

    Status waitForFwReady(BusIO &io, uint32_t timeoutMs) {
        for (uint32_t ms = 0; ms < timeoutMs; ++ms) {
            const uint32_t hipctdr = io.dspRead32(kDspRegHIPCTDR);
            if (hipctdr & kDspIPC_BUSY) {
                const uint32_t pri = hipctdr & kDspIPC_MSG_MASK;
                const uint32_t ext = io.dspRead32(kDspRegHIPCTDD) & kDspIPC_MSG_MASK;
                ackDspTargetIpc(io);
                if (isIpc4FwReadyNotification(pri)) {
                    lastFwReadyPrimary = pri;
                    lastFwReadyExt     = ext;
                    return Status::Ok;
                }
            }
            io.sleepMs(1);
        }
        return Status::FwReadyTimeout;
    }

    Status setPipelineState(BusIO &io, uint8_t pipeId, uint32_t state) {
        const Ipc4Header h = makeSetPipelineState(pipeId, state);
        return sendIpc4(io, h.primary, h.extension, nullptr, 0).status;
    }

    void teardownPipelinesAndStream(BusIO &io) {
        if (captureRunning) {
            stopStreamDma(io, activeCaptureIdx);
            captureRunning = false;
        }
        if (pipelineActive && dspBooted) {
            if (usedTwoPipelines) {
                setPipelineState(io, 0u, kIpc4PipeStatePaused);
                setPipelineState(io, 1u, kIpc4PipeStatePaused);
                setPipelineState(io, 1u, kIpc4PipeStateReset);
                setPipelineState(io, 0u, kIpc4PipeStateReset);
                const Ipc4Header del1 = makeDeletePipeline(1u);
                sendIpc4(io, del1.primary, del1.extension, nullptr, 0);
                const Ipc4Header del0 = makeDeletePipeline(0u);
                sendIpc4(io, del0.primary, del0.extension, nullptr, 0);
            } else {
                setPipelineState(io, 0u, kIpc4PipeStatePaused);
                setPipelineState(io, 0u, kIpc4PipeStateReset);
                const Ipc4Header del0 = makeDeletePipeline(0u);
                sendIpc4(io, del0.primary, del0.extension, nullptr, 0);
            }
            pipelineActive = false;
        }
        cleanupStream(io, activeCaptureIdx, false);
        activeCaptureBufBytes = 0;
    }

    void restoreHardwareOnFailure(BusIO &io) {
        if (saved.valid && probe.ppCapOff) {
            if (saved.gprocenWasClear) {
                hdaUpdate32(io, probe.ppCapOff + kHdaPP_PPCTL, kHdaPPCTL_GPROCEN, 0u);
            }
            io.hdaWrite32(kHdaVS_EM2, saved.em2);
            restoreLtrp(io, saved.ltrp & kHdaVS_LTRP_GB_MASK);
            io.pciWrite32(kPciRegCGCTL, saved.pciCgctl);
            io.pciWrite32(kPciRegPGCTL, saved.pciPgctl);
            saved.valid = false;
        }
    }
};

} // namespace IntelSOF
