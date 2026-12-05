// SPDX-License-Identifier: BSD-3-Clause
// test_sof_dmic.cpp — Standalone C++17 unit tests for sof_regs.hpp + sof_dsp.hpp.

#include "../kext/sof_dsp.hpp"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

using namespace IntelSOF;

struct RecordedIpc {
    uint32_t primary;
    uint32_t extension;
    std::vector<uint8_t> payload;
};

struct MockCavsBusIO {
    uint16_t pciCmd = 0x0006u;
    uint32_t pciPgctl = 0x00000010u; // initial LSRMD=1
    uint32_t pciCgctl = 0x00FB09FFu; // initial clock gating enabled

    uint8_t hda[0x4000]{};
    uint8_t dsp[0x100000]{};
    uint32_t hdaWrites = 0;
    uint32_t dspWrites = 0;
    uint32_t pciWrites = 0;
    bool appleHdaTouched = false;
    bool irqBitsEnabled = false;
    bool romBootStarted = false;
    bool fwEntered = false;
    uint32_t expectedLoaderIdx = 15;
    std::vector<RecordedIpc> ipcs;

    static constexpr uint32_t kPpOff   = 0x0800u;
    static constexpr uint32_t kSpibOff = 0x0C00u;
    static constexpr uint32_t kMlOff   = 0x0E00u;

    MockCavsBusIO() {
        // GCAP: 9 playback (OSS=9), 7 capture (ISS=7), 64OK=1 -> (9<<12)|(7<<8)|1 = 0x9701
        w16(hda, kHdaRegGCAP, 0x9701u);
        w32(hda, kHdaRegGCTL, kHdaGCTL_CRST);
        w32(hda, kHdaRegLLCH, kPpOff);
        w32(hda, kHdaRegINTCTL, 0xC0000081u); // AppleHDAController owns global + SD0 + SD7
        w32(hda, kHdaRegDPLBASE, 0x12345001u);
        w32(hda, kHdaVS_EM2, kHdaVS_EM2_L1SEN);
        hda[kHdaVS_LTRP] = 0x2Au;

        // Extended capability chain: PP (0x800) -> SPIB (0xC00) -> ML (0xE00) -> 0
        w32(hda, kPpOff,   (kHdaCapIdPP   << 16) | kSpibOff);
        w32(hda, kSpibOff, (kHdaCapIdSPIB << 16) | kMlOff);
        w32(hda, kMlOff,   (kHdaCapIdML   << 16) | 0u);

        // Simulate AppleHDAController actively owning SD0 (capture) and SD7 (playback)
        w32(hda, hdaStreamOffset(0) + kHdaSDRegCTL,   (1u << 20) | kHdaSDCTL_RUN);
        w32(hda, hdaStreamOffset(0) + kHdaSDRegBDLPL, 0x20000000u);
        w32(hda, hdaStreamOffset(7) + kHdaSDRegCTL,   (1u << 20) | kHdaSDCTL_RUN);
        w32(hda, hdaStreamOffset(7) + kHdaSDRegBDLPL, 0x20001000u);

        // DSP default ADSPCS when GPROCEN enabled: core 0 stalled & in reset, powered off
        w32(dsp, kDspRegADSPCS, kDspADSPCS_CRST(0xFu) | kDspADSPCS_CSTALL(0xFu));
    }

    static uint16_t r16(const uint8_t *b, uint32_t o) { uint16_t v; memcpy(&v, b + o, 2); return v; }
    static uint32_t r32(const uint8_t *b, uint32_t o) { uint32_t v; memcpy(&v, b + o, 4); return v; }
    static void w16(uint8_t *b, uint32_t o, uint16_t v) { memcpy(b + o, &v, 2); }
    static void w32(uint8_t *b, uint32_t o, uint32_t v) { memcpy(b + o, &v, 4); }

    bool gprocen() const { return (r32(hda, kPpOff + kHdaPP_PPCTL) & kHdaPPCTL_GPROCEN) != 0; }

    uint16_t pciRead16(uint8_t reg) { return reg == 0x04u ? pciCmd : 0u; }
    uint32_t pciRead32(uint8_t reg) {
        if (reg == kPciRegPGCTL) return pciPgctl;
        if (reg == kPciRegCGCTL) return pciCgctl;
        return 0u;
    }
    void pciWrite32(uint8_t reg, uint32_t v) {
        ++pciWrites;
        if (reg == kPciRegPGCTL) pciPgctl = v;
        if (reg == kPciRegCGCTL) pciCgctl = v;
    }

    uint8_t  hdaRead8(uint32_t o)  { return hda[o]; }
    uint16_t hdaRead16(uint32_t o) { return r16(hda, o); }
    uint32_t hdaRead32(uint32_t o) { return r32(hda, o); }

    void checkNotAppleHda(uint32_t o) {
        if (o == kHdaRegGCTL || o == kHdaRegINTCTL || o == kHdaRegDPLBASE || o == kHdaRegDPUBASE) {
            appleHdaTouched = true;
        }
        if ((o >= hdaStreamOffset(0) && o < hdaStreamOffset(1)) ||
            (o >= hdaStreamOffset(7) && o < hdaStreamOffset(8))) {
            appleHdaTouched = true;
        }
    }

    void hdaWrite8(uint32_t o, uint8_t v) {
        ++hdaWrites;
        checkNotAppleHda(o);
        hda[o] = v;
    }
    void hdaWrite16(uint32_t o, uint16_t v) {
        ++hdaWrites;
        checkNotAppleHda(o);
        w16(hda, o, v);
    }
    void hdaWrite32(uint32_t o, uint32_t v) {
        ++hdaWrites;
        checkNotAppleHda(o);
        if (o == kPpOff + kHdaPP_PPCTL) {
            if (v & kHdaPPCTL_PIE) irqBitsEnabled = true;
        }
        if (o >= kHdaSDBase && o < kHdaSDBase + 16u * kHdaSDStride && ((o - kHdaSDBase) % kHdaSDStride) == 0) {
            if (v & kHdaSDCTL_INT_MASK) irqBitsEnabled = true;
            const uint32_t sIdx = (o - kHdaSDBase) / kHdaSDStride;
            if (sIdx == expectedLoaderIdx && (v & kHdaSDCTL_RUN) && romBootStarted) {
                // Simulate ROM finishing firmware DMA -> FW_ENTERED + FW_READY notification!
                w32(dsp, kDspRomStatusReg, kFsrStateFwEntered);
                fwEntered = true;
                // Queue FW_READY notification in HIPCTDR
                const uint32_t fwReadyPri =
                    (kIpc4GlbNotification << kIpc4TypeShift) | (kIpc4NotifyFwReady << 16);
                w32(dsp, kDspRegHIPCTDR, kDspIPC_BUSY | fwReadyPri);
                w32(dsp, kDspRegHIPCTDD, 0u);
            }
        }
        w32(hda, o, v);
    }

    uint32_t dspRead32(uint32_t o) {
        if (!gprocen()) return 0xFFFFFFFFu;
        return r32(dsp, o);
    }

    void dspWrite32(uint32_t o, uint32_t v) {
        ++dspWrites;
        if (!gprocen()) return;
        if (o == kDspRegADSPIC && v != 0) irqBitsEnabled = true;
        if (o == kDspRegADSPCS) {
            // Mirror SPA bits to CPA bits
            const uint32_t spa = (v >> 16) & 0xFFu;
            v = (v & 0x00FFFFFFu) | (spa << 24);
            w32(dsp, o, v);
            // If core 0 just unstalled and ROM_CONTROL was sent, simulate ROM init!
            if ((v & 0x01010101u) == 0x01010000u && (r32(dsp, kDspRegHIPCIDR) & kDspIPC_BUSY)) {
                const uint32_t hdr = r32(dsp, kDspRegHIPCIDR);
                assert((hdr & kDspRomIpcControl) != 0);
                assert((hdr & kDspRomIpcPurgeFw) != 0);
                w32(dsp, kDspRegHIPCIDR, hdr & ~kDspIPC_BUSY);
                w32(dsp, kDspRegHIPCIDA, kDspIPC_DONE);
                w32(dsp, kDspRomStatusReg, kFsrStateInitDone);
                romBootStarted = true;
            }
            return;
        }
        if (o == kDspRegHIPCIDA) {
            w32(dsp, o, r32(dsp, o) & ~v); // W1C
            return;
        }
        if (o == kDspRegHIPCTDR) {
            w32(dsp, o, r32(dsp, o) & ~v); // W1C
            return;
        }
        if (o == kDspRegHIPCIDR && (v & kDspIPC_BUSY) && fwEntered) {
            // Simulate SOF IPC4 firmware receiving message and replying OK!
            const uint32_t pri = v & kDspIPC_MSG_MASK;
            const uint32_t ext = r32(dsp, kDspRegHIPCIDD);
            RecordedIpc rec{pri, ext, {}};
            const bool isMod = (pri & kIpc4TargetMask) != 0;
            const uint32_t type = (pri & kIpc4TypeMask) >> kIpc4TypeShift;
            if (isMod && type == kIpc4ModInitInstance) {
                const uint32_t bytes = (ext & 0xFFFFu) * 4u;
                rec.payload.assign(dsp + kDspSramWindow1, dsp + kDspSramWindow1 + bytes);
            } else if (isMod && type == kIpc4ModSetDx) {
                rec.payload.assign(dsp + kDspSramWindow1, dsp + kDspSramWindow1 + sizeof(Ipc4DxStateInfo));
            }
            ipcs.push_back(rec);

            w32(dsp, kDspRegHIPCIDR, pri); // clear BUSY
            w32(dsp, kDspRegHIPCIDA, kDspIPC_DONE);
            // Send IPC4 reply (same target & type, DIR=1, status=0)
            const uint32_t replyPri = (pri & (kIpc4TargetMask | kIpc4TypeMask)) | kIpc4DirMask;
            w32(dsp, kDspRegHIPCTDR, kDspIPC_BUSY | replyPri);
            w32(dsp, kDspRegHIPCTDD, 0u);
            return;
        }
        w32(dsp, o, v);
    }

    void dspWriteBlock(uint32_t o, const void *src, size_t len) {
        if (!gprocen()) return;
        memcpy(dsp + o, src, len);
    }
    void dspReadBlock(uint32_t o, void *dst, size_t len) {
        if (!gprocen()) return;
        memcpy(dst, dsp + o, len);
    }
    void delayUs(uint32_t) {}
    void sleepMs(uint32_t) {}
};

static std::vector<uint8_t> readFile(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return {};
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    if (sz > 0) {
        size_t n = fread(buf.data(), 1, buf.size(), f);
        assert(n == buf.size());
    }
    fclose(f);
    return buf;
}

static void testProtocolEncoding() {
    // 1. Verify IPC4 headers match Linux v6.12 bit definitions
    const auto cp = makeCreatePipeline(0, 0, 8, 0, false);
    assert(cp.primary == ((17u << 24) | 8u));
    assert(cp.extension == 0u);

    const auto sp = makeSetPipelineState(1, kIpc4PipeStateRunning);
    assert(sp.primary == ((19u << 24) | (1u << 16) | 4u));
    assert(sp.extension == 0u);

    const auto mi = makeModInitInstance(4, 1, 0, 84u, 0, 0);
    assert(mi.primary == ((1u << 30) | (1u << 16) | 4u));
    assert(mi.extension == 21u); // 84 bytes == 21 dwords

    const auto bd = makeModBind(4, 0, 0, 4, 1, 0);
    assert(bd.primary == ((1u << 30) | (5u << 24) | 4u));
    assert(bd.extension == ((1u << 16) | 4u));

    const uint32_t fwReady = (kIpc4GlbNotification << kIpc4TypeShift) | (kIpc4NotifyFwReady << 16);
    assert(isIpc4FwReadyNotification(fwReady));
    assert(!isIpc4FwReadyNotification(fwReady | kIpc4DirMask));

    // 2. Verify copier payloads match official sof-hda-generic-cavs25-2ch.tplg values
    uint8_t dummyNhlt[3048];
    memset(dummyNhlt, 0x5A, sizeof(dummyNhlt));
    uint8_t dmicBuf[kDspIpc4MaxMsgBytes];
    const size_t dmicLen = buildDmicCopierInitPayload(dmicBuf, sizeof(dmicBuf), 0, 48000, 2, 32,
                                                      dummyNhlt, sizeof(dummyNhlt));
    assert(dmicLen == 80u + 3048u);
    Ipc4CopierData cd{};
    memcpy(&cd, dmicBuf, sizeof(cd));
    assert(cd.baseConfig.ibs == 384u);
    assert(cd.baseConfig.obs == 384u);
    assert(cd.baseConfig.isPages == 1u);
    assert(cd.baseConfig.audioFmt.samplingFrequency == 48000u);
    assert(cd.baseConfig.audioFmt.bitDepth == 32u);
    assert(cd.baseConfig.audioFmt.chMap == 0xFFFFFF10u);
    assert(cd.baseConfig.audioFmt.chCfg == 1u);
    assert(cd.baseConfig.audioFmt.fmtCfg == 73730u); // 0x00012002 exact match to official tplg!
    assert(cd.gtwCfg.nodeId == 0x0B00u);
    assert(cd.gtwCfg.dmaBufferSize == 768u);
    assert(cd.gtwCfg.configLengthDwords == 762u);
    assert(dmicBuf[80] == 0x5Au && dmicBuf[80 + 3047] == 0x5Au);

    uint8_t hostBuf[128];
    const size_t hostLen = buildHostCaptureCopierInitPayload(hostBuf, sizeof(hostBuf), 7, 48000, 2, 32);
    assert(hostLen == 84u);
    memcpy(&cd, hostBuf, sizeof(cd));
    assert(cd.gtwCfg.nodeId == 0x0106u); // Host Capture node_type=1, index=stream_tag-1=6!
    assert(cd.gtwCfg.dmaBufferSize == 768u);
    assert(cd.gtwCfg.configLengthDwords == 1u);
    printf("PASS: testProtocolEncoding\n");
}

static void testPcmS32ToFloat32() {
    auto bitsToFloat = [](uint32_t b) {
        float f;
        memcpy(&f, &b, sizeof(f));
        return f;
    };
    assert(bitsToFloat(pcmS32ToFloat32Bits(0, 0x10000u)) == 0.0f);
    assert(bitsToFloat(pcmS32ToFloat32Bits(12345678, 0u)) == 0.0f);
    assert(bitsToFloat(pcmS32ToFloat32Bits(INT32_MIN, 0x10000u)) == -1.0f);
    assert(fabsf(bitsToFloat(pcmS32ToFloat32Bits(INT32_MAX, 0x10000u)) - 1.0f) < 1e-6f);
    assert(fabsf(bitsToFloat(pcmS32ToFloat32Bits(0x40000000, 0x10000u)) - 0.5f) < 1e-6f);
    assert(fabsf(bitsToFloat(pcmS32ToFloat32Bits(-0x40000000, 0x10000u)) + 0.5f) < 1e-6f);
    assert(fabsf(bitsToFloat(pcmS32ToFloat32Bits(0x10000000, 0x40000u)) - 0.5f) < 1e-6f);  // 0.125 * 4.0 = 0.5
    assert(bitsToFloat(pcmS32ToFloat32Bits(0x40000000, 0x40000u)) == 1.0f);               // clamp +1.0
    assert(bitsToFloat(pcmS32ToFloat32Bits(-0x40000000, 0x40000u)) == -1.0f);             // clamp -1.0
    for (int i = -1000; i <= 1000; i += 7) {
        int32_t s = i * 1000000;
        float got = bitsToFloat(pcmS32ToFloat32Bits(s, 0x10000u));
        float ref = static_cast<float>(static_cast<double>(s) / 2147483648.0);
        assert(fabsf(got - ref) < 1e-6f);
    }
    printf("PASS: testPcmS32ToFloat32\n");
}

static void testFullMockLifecycle(const uint8_t *nhltBlob, uint32_t nhltBlobSize,
                                  uint16_t copierModId, bool twoPipelines) {
    MockCavsBusIO io;
    CavsDspController<MockCavsBusIO> ctrl;

    // 1. Read-only probe must not write any registers and must avoid AppleHDA streams SD0 & SD7
    assert(ctrl.probeHardware(io, 0x8086u, 0x51CAu) == Status::Ok);
    assert(io.hdaWrites == 0 && io.dspWrites == 0 && io.pciWrites == 0);
    assert(ctrl.probe.numCapture == 7u && ctrl.probe.numPlayback == 9u);
    assert(ctrl.probe.ppCapOff == MockCavsBusIO::kPpOff);
    assert(ctrl.probe.spibCapOff == MockCavsBusIO::kSpibOff);
    assert(ctrl.probe.chosenCaptureIdx == 6u && ctrl.probe.chosenCaptureTag == 7u);
    assert(ctrl.probe.chosenLoaderIdx == 15u && ctrl.probe.chosenLoaderTag == 9u);
    assert(ctrl.probe.adspcs == 0xFFFFFFFFu); // GPROCEN still 0!

    const uint32_t origPgctl = io.pciPgctl;
    const uint32_t origCgctl = io.pciCgctl;
    const uint32_t origEm2   = io.hdaRead32(kHdaVS_EM2);
    const uint8_t  origLtrp  = io.hdaRead8(kHdaVS_LTRP);
    const uint32_t origPpctl = io.hdaRead32(MockCavsBusIO::kPpOff + kHdaPP_PPCTL);

    // 2. Boot firmware via CL-DMA + ICCMAX
    const DmaBufferInfo clDma{0x30000000ULL, 172u, 704512u};
    const DmaBufferInfo iccDma{0x30100000ULL, 1u, 4096u};
    assert(ctrl.bootFirmware(io, clDma, iccDma) == Status::Ok);
    assert(ctrl.dspBooted);
    assert(ctrl.bootAttemptsUsed == 1u);
    assert(!io.appleHdaTouched);
    assert(!io.irqBitsEnabled);
    // Loader and ICCMAX streams must be cleaned up & decoupled bits cleared after boot
    assert((io.hdaRead32(MockCavsBusIO::kPpOff + kHdaPP_PPCTL) & ((1u << 6) | (1u << 15))) == 0u);
    assert(io.hdaRead8(kHdaVS_LTRP) == origLtrp);

    // 3. Start DMIC capture
    CaptureConfig cfg{};
    cfg.copierModuleId = copierModId;
    cfg.dmicInstanceId = 0u;
    cfg.sampleRate     = 48000u;
    cfg.channels       = 2u;
    cfg.bitDepth       = 32u;
    cfg.twoPipelines   = twoPipelines;
    cfg.nhltBlob       = nhltBlob;
    cfg.nhltBlobSize   = nhltBlobSize;

    const DmaBufferInfo capDma{0x30200000ULL, 8u, 32768u};
    assert(ctrl.startDmicCapture(io, cfg, capDma) == Status::Ok);
    assert(ctrl.captureRunning);
    assert((io.hdaRead32(hdaStreamOffset(6) + kHdaSDRegCTL) & kHdaSDCTL_RUN) != 0);
    assert((io.hdaRead32(MockCavsBusIO::kPpOff + kHdaPP_PPCTL) & (1u << 6)) != 0);
    assert(io.hdaRead16(hdaStreamOffset(6) + kHdaSDRegFMT) == kHdaFmt48k2ch32b);

    // Verify DPIB position read & concurrent read-only snapshot safety
    MockCavsBusIO::w32(io.hda, hdaDpibOffset(6), 12288u);
    assert(ctrl.readCapturePositionBytes(io) == 12288u);
    HardwareProbe liveSnap{};
    assert(ctrl.snapshotHardware(io, 0x8086, 0x51CA, liveSnap) == Status::Ok);
    assert(liveSnap.chosenCaptureIdx == 5u); // Snapshot sees SD[6] busy
    assert(ctrl.activeCaptureIdx == 6u);     // Active capture stream MUST stay SD[6]!
    assert(ctrl.readCapturePositionBytes(io) == 12288u);

    // 4. Stop capture & power down DSP (S0ix cleanliness verification!)
    assert(ctrl.stopDmicCapture(io) == Status::Ok);
    assert(!ctrl.captureRunning && !ctrl.pipelineActive);
    assert(ctrl.powerDownDsp(io) == Status::Ok);
    assert(!ctrl.dspBooted);

    // Verify ZERO AppleHDA interference, ZERO IRQ bits enabled, and BIT-FOR-BIT hardware restore!
    assert(!io.appleHdaTouched);
    assert(!io.irqBitsEnabled);
    assert(io.pciPgctl == origPgctl);
    assert(io.pciCgctl == origCgctl);
    assert(io.hdaRead32(kHdaVS_EM2) == origEm2);
    assert(io.hdaRead8(kHdaVS_LTRP) == origLtrp);
    assert(io.hdaRead32(MockCavsBusIO::kPpOff + kHdaPP_PPCTL) == origPpctl);
    assert((io.hdaRead32(hdaStreamOffset(0) + kHdaSDRegCTL) & kHdaSDCTL_RUN) != 0);
    assert((io.hdaRead32(hdaStreamOffset(7) + kHdaSDRegCTL) & kHdaSDCTL_RUN) != 0);
    printf("PASS: testFullMockLifecycle (twoPipelines=%d, ipcs=%zu)\n",
           twoPipelines ? 1 : 0, io.ipcs.size());
}

int main(int argc, char **argv) {
    testProtocolEncoding();
    testPcmS32ToFloat32();

    uint16_t copierModId = 4u;
    if (argc >= 2 && argv[1][0] != '\0') {
        auto fw = readFile(argv[1]);
        assert(!fw.empty());
        ParsedFirmware pf{};
        assert(parseSofIpc4Firmware(fw.data(), fw.size(), pf));
        assert(pf.payloadOffset == 0x9DCu);
        assert(pf.fwMajor == 2 && pf.fwMinor == 12);
        assert(pf.copierModuleId == 4u);
        copierModId = pf.copierModuleId;
        printf("PASS: parseSofIpc4Firmware (%s: v%u.%u.%u.%u, payload=%uB @ 0x%x, copierModId=%u)\n",
               argv[1], pf.fwMajor, pf.fwMinor, pf.fwHotfix, pf.fwBuild,
               pf.payloadSize, pf.payloadOffset, pf.copierModuleId);
    }

    std::vector<uint8_t> nhltBlob(3048u, 0xA5u);
    if (argc >= 3 && argv[2][0] != '\0') {
        auto nhlt = readFile(argv[2]);
        assert(!nhlt.empty());
        NhltDmicMatch m32{}, m16{}, bad{};
        assert(findNhltDmicBlob(nhlt.data(), nhlt.size(), 48000, 2, 32, m32));
        assert(m32.instanceId == 0 && m32.blobSize == 3048u);
        assert(findNhltDmicBlob(nhlt.data(), nhlt.size(), 48000, 2, 16, m16));
        assert(m16.instanceId == 0 && m16.blobSize == 3048u);
        assert(!findNhltDmicBlob(nhlt.data(), nhlt.size(), 96000, 4, 32, bad));
        nhltBlob.assign(nhlt.data() + m32.blobOffset, nhlt.data() + m32.blobOffset + m32.blobSize);
        printf("PASS: findNhltDmicBlob (%s: 48k/2ch/32b blob=%uB @ 0x%x, 16b blob=%uB @ 0x%x)\n",
               argv[2], m32.blobSize, m32.blobOffset, m16.blobSize, m16.blobOffset);
    }

    testFullMockLifecycle(nhltBlob.data(), static_cast<uint32_t>(nhltBlob.size()), copierModId, false);
    testFullMockLifecycle(nhltBlob.data(), static_cast<uint32_t>(nhltBlob.size()), copierModId, true);
    printf("ALL TESTS PASSED!\n");
    return 0;
}
