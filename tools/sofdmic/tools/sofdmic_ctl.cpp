// SPDX-License-Identifier: BSD-3-Clause
// sofdmic_ctl.cpp — Userspace loader, probe, and WAV capture test tool for IntelSOFDMIC.kext.

#include <IOKit/IOKitLib.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vector>

#include "../kext/sof_dsp.hpp"
#include "../kext/SharedIoctl.hpp"

using namespace IntelSOF;

static io_connect_t openClient(uint32_t waitSec = 0) {
    io_service_t svc = IO_OBJECT_NULL;
    const uint32_t attempts = (waitSec * 2u) + 1u;
    for (uint32_t i = 0; i < attempts; ++i) {
        CFMutableDictionaryRef match = IOServiceMatching("IntelSOFDMICDevice");
        if (!match) {
            fprintf(stderr, "IOServiceMatching failed\n");
            return IO_OBJECT_NULL;
        }
        svc = IOServiceGetMatchingService(kIOMainPortDefault, match);
        if (svc) break;
        if (i + 1u < attempts) usleep(500000);
    }
    if (!svc) {
        fprintf(stderr, "IntelSOFDMICDevice not found in IORegistry (is IntelSOFDMIC.kext loaded?)\n");
        return IO_OBJECT_NULL;
    }
    io_connect_t conn = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), kUserClientType, &conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "IOServiceOpen failed: 0x%x (run with sudo)\n", kr);
        return IO_OBJECT_NULL;
    }
    return conn;
}

static bool readFileAll(const char *path, std::vector<uint8_t> &out) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        return false;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) {
        fclose(f);
        return false;
    }
    out.resize(static_cast<size_t>(sz));
    size_t n = fread(out.data(), 1, out.size(), f);
    fclose(f);
    return n == out.size();
}

static int uploadBlob(io_connect_t conn, uint32_t target, const char *path) {
    std::vector<uint8_t> buf;
    if (!readFileAll(path, buf)) return 1;

    uint64_t beginIn[2] = { target, static_cast<uint64_t>(buf.size()) };
    kern_return_t kr = IOConnectCallScalarMethod(conn, kCmdUploadBegin, beginIn, 2, nullptr, nullptr);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "kCmdUploadBegin(target=%u, size=%zu) failed: 0x%x\n", target, buf.size(), kr);
        return 1;
    }

    size_t off = 0;
    while (off < buf.size()) {
        size_t chunk = buf.size() - off;
        if (chunk > kMaxUploadChunkBytes) chunk = kMaxUploadChunkBytes;
        uint64_t chunkIn[2] = { target, static_cast<uint64_t>(off) };
        kr = IOConnectCallMethod(conn, kCmdUploadChunk,
                                 chunkIn, 2,
                                 buf.data() + off, chunk,
                                 nullptr, nullptr, nullptr, nullptr);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "kCmdUploadChunk(off=%zu, len=%zu) failed: 0x%x\n", off, chunk, kr);
            return 1;
        }
        off += chunk;
    }
    printf("Uploaded %s (%zu bytes, target=%u)\n", path, buf.size(), target);
    return 0;
}

static int cmdProbe(io_connect_t conn) {
    HardwareProbe p{};
    size_t outSz = sizeof(p);
    kern_return_t kr = IOConnectCallStructMethod(conn, kCmdProbe, nullptr, 0, &p, &outSz);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "kCmdProbe failed: 0x%x\n", kr);
        return 1;
    }
    printf("=== HDEF PCI & HDA BAR0 / DSP BAR4 Read-Only Probe ===\n");
    printf("PCI  : VID=0x%04x DID=0x%04x CMD=0x%04x PGCTL=0x%08x CGCTL=0x%08x\n",
           p.vendorId, p.deviceId, p.pciCommand, p.pciPgctl, p.pciCgctl);
    printf("HDA  : GCAP=0x%04x (ISS=%u OSS=%u) GCTL=0x%08x LLCH=0x%08x INTCTL=0x%08x INTSTS=0x%08x\n",
           p.gcap, p.numCapture, p.numPlayback, p.gctl, p.llch, p.intctl, p.intsts);
    printf("HDA  : DPLBASE=0x%08x EM2=0x%08x LTRP=0x%02x\n", p.dplbase, p.em2, p.ltrp);
    printf("CAPS : PP=0x%04x SPIB=0x%04x ML=0x%04x DRSM=0x%04x GTS=0x%04x | PPCTL=0x%08x\n",
           p.ppCapOff, p.spibCapOff, p.mlCapOff, p.drsmCapOff, p.gtsCapOff, p.ppctl);
    printf("DSP  : ADSPCS=0x%08x HIPCIDR=0x%08x HIPCIDA=0x%08x HIPCTDR=0x%08x ROM=0x%08x ERR=0x%08x\n",
           p.adspcs, p.hipcidr, p.hipcida, p.hipctdr, p.romStatus, p.romError);
    printf("ALLOC: hasFree=%d captureIdx=%u(tag=%u) loaderIdx=%u(tag=%u)\n",
           p.hasFreeStreams ? 1 : 0, p.chosenCaptureIdx, p.chosenCaptureTag,
           p.chosenLoaderIdx, p.chosenLoaderTag);
    printf("STREAMS:\n");
    const uint32_t total = static_cast<uint32_t>(p.numCapture) + p.numPlayback;
    for (uint32_t i = 0; i < total && i < 16u; ++i) {
        const auto &s = p.streams[i];
        const char *dir = (i < p.numCapture) ? "IN " : "OUT";
        printf("  SD[%2u] %s: CTL=0x%08x FMT=0x%04x CBL=%8u LPIB=%8u DPIB=%8u BDL=0x%08x%08x\n",
               i, dir, s.ctl, s.fmt, s.cbl, s.lpib, s.dpib, s.bdlpu, s.bdlpl);
    }
    return 0;
}

static int cmdBoot(io_connect_t conn) {
    BootResult r{};
    size_t outSz = sizeof(r);
    kern_return_t kr = IOConnectCallStructMethod(conn, kCmdBootDsp, nullptr, 0, &r, &outSz);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "kCmdBootDsp ioctl failed: 0x%x\n", kr);
        return 1;
    }
    printf("Boot result: status=%d attempts=%u FW=v%u.%u.%u.%u copierModId=%u\n",
           r.status, r.bootAttempts, r.fwMajor, r.fwMinor, r.fwHotfix, r.fwBuild, r.copierModuleId);
    printf("  FW_READY=0x%08x|0x%08x ROM_STS=0x%08x ROM_ERR=0x%08x ADSPCS=0x%08x PPCTL=0x%08x\n",
           r.fwReadyPrimary, r.fwReadyExt, r.romStatus, r.romError, r.adspcs, r.ppctl);
    return r.status == 0 ? 0 : 1;
}

static void writeWavFile(const char *path, const std::vector<uint8_t> &pcm,
                         uint32_t sampleRate, uint16_t channels, uint16_t bitDepth) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    const uint32_t dataSz = static_cast<uint32_t>(pcm.size());
    const uint32_t riffSz = 36u + dataSz;
    const uint32_t byteRate = sampleRate * channels * (bitDepth / 8u);
    const uint16_t blockAlign = channels * (bitDepth / 8u);
    const uint16_t audioFmt = 1u; // PCM
    const uint32_t fmtSz = 16u;
    fwrite("RIFF", 1, 4, f); fwrite(&riffSz, 4, 1, f); fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f); fwrite(&fmtSz, 4, 1, f); fwrite(&audioFmt, 2, 1, f);
    fwrite(&channels, 2, 1, f); fwrite(&sampleRate, 4, 1, f); fwrite(&byteRate, 4, 1, f);
    fwrite(&blockAlign, 2, 1, f); fwrite(&bitDepth, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&dataSz, 4, 1, f);
    if (!pcm.empty()) fwrite(pcm.data(), 1, pcm.size(), f);
    fclose(f);
}

static int cmdCapture(io_connect_t conn, uint32_t seconds, const char *wavPath,
                      uint32_t bitDepth, bool twoPipelines) {
    uint64_t inScalars[2] = { bitDepth, twoPipelines ? 1ULL : 0ULL };
    StatusResult sr{};
    size_t srSz = sizeof(sr);
    kern_return_t kr = IOConnectCallMethod(conn, kCmdStartCapture,
                                           inScalars, 2, nullptr, 0,
                                           nullptr, nullptr, &sr, &srSz);
    if (kr != KERN_SUCCESS || sr.status != 0) {
        fprintf(stderr, "kCmdStartCapture failed: kr=0x%x status=%d ipcErr=%u rom=0x%08x adspcs=0x%08x\n",
                kr, sr.status, sr.lastIpcError, sr.romStatus, sr.adspcs);
        return 1;
    }
    printf("Capture started (%ub, 2pipe=%d): capCtl=0x%08x ppctl=0x%08x\n",
           bitDepth, twoPipelines ? 1 : 0, sr.capCtl, sr.ppctl);

    std::vector<uint8_t> recorded;
    const uint32_t bytesPerSec = 48000u * 2u * (bitDepth / 8u);
    const uint32_t targetBytes = bytesPerSec * seconds;
    recorded.reserve(targetBytes + 65536u);

    uint32_t readCursor = 0;
    uint32_t bufSize = 0;
    uint64_t firstLdp = 0, lastLdp = 0;
    uint32_t loops = 0;
    const uint32_t maxLoops = seconds * 200u + 200u; // 5 ms per poll

    while (recorded.size() < targetBytes && loops++ < maxLoops) {
        usleep(5000);
        uint64_t rIn[2] = { 0, 0 };
        uint64_t rOut[4] = {};
        uint32_t rOutCnt = 4;
        size_t dummySz = 0;
        kr = IOConnectCallMethod(conn, kCmdReadCaptureBuf, rIn, 2, nullptr, 0,
                                 rOut, &rOutCnt, nullptr, &dummySz);
        if (kr != KERN_SUCCESS) break;

        const uint32_t dpib = static_cast<uint32_t>(rOut[0]);
        const uint64_t ldp  = (rOut[2] << 32) | (rOut[1] & 0xFFFFFFFFULL);
        bufSize = static_cast<uint32_t>(rOut[3]);
        if (loops == 1) firstLdp = ldp;
        lastLdp = ldp;
        if (bufSize == 0) continue;

        uint32_t avail = (dpib >= readCursor) ? (dpib - readCursor) : (bufSize - readCursor + dpib);
        // Align to frame size
        const uint32_t frameBytes = 2u * (bitDepth / 8u);
        avail = (avail / frameBytes) * frameBytes;
        while (avail > 0) {
            uint32_t chunk = avail;
            if (readCursor + chunk > bufSize) chunk = bufSize - readCursor;
            if (chunk > kMaxUploadChunkBytes) chunk = (kMaxUploadChunkBytes / frameBytes) * frameBytes;
            uint8_t tmp[kMaxUploadChunkBytes];
            uint64_t cIn[2] = { readCursor, chunk };
            uint64_t cOut[4] = {};
            uint32_t cOutCnt = 4;
            size_t cOutSz = chunk;
            kr = IOConnectCallMethod(conn, kCmdReadCaptureBuf, cIn, 2, nullptr, 0,
                                     cOut, &cOutCnt, tmp, &cOutSz);
            if (kr != KERN_SUCCESS) break;
            recorded.insert(recorded.end(), tmp, tmp + cOutSz);
            readCursor = (readCursor + chunk) % bufSize;
            avail -= chunk;
        }
    }

    // Stop capture cleanly
    StatusResult stopRes{};
    size_t stopSz = sizeof(stopRes);
    IOConnectCallStructMethod(conn, kCmdStopCapture, nullptr, 0, &stopRes, &stopSz);

    printf("Captured %zu bytes (LDP delta=%llu, bufSize=%u, stopStatus=%d)\n",
           recorded.size(), static_cast<unsigned long long>(lastLdp - firstLdp), bufSize, stopRes.status);

    // Compute audio stats (non-zero count, RMS & Peak dBFS per channel)
    if (bitDepth == 32u && recorded.size() >= 8u) {
        const size_t frames = recorded.size() / 8u;
        const int32_t *s = reinterpret_cast<const int32_t *>(recorded.data());
        double sumSq[2] = {0, 0};
        double peak[2] = {0, 0};
        size_t nonZero = 0;
        for (size_t i = 0; i < frames; ++i) {
            for (int ch = 0; ch < 2; ++ch) {
                int32_t v = s[i * 2 + ch];
                if (v != 0) ++nonZero;
                double f = static_cast<double>(v) / 2147483648.0;
                sumSq[ch] += f * f;
                if (fabs(f) > peak[ch]) peak[ch] = fabs(f);
            }
        }
        double rmsL = sqrt(sumSq[0] / frames);
        double rmsR = sqrt(sumSq[1] / frames);
        printf("PCM32 stats: frames=%zu nonZero=%zu | L: rms=%.1f dBFS peak=%.1f dBFS | R: rms=%.1f dBFS peak=%.1f dBFS\n",
               frames, nonZero,
               rmsL > 1e-12 ? 20.0 * log10(rmsL) : -120.0,
               peak[0] > 1e-12 ? 20.0 * log10(peak[0]) : -120.0,
               rmsR > 1e-12 ? 20.0 * log10(rmsR) : -120.0,
               peak[1] > 1e-12 ? 20.0 * log10(peak[1]) : -120.0);
    } else if (bitDepth == 16u && recorded.size() >= 4u) {
        const size_t frames = recorded.size() / 4u;
        const int16_t *s = reinterpret_cast<const int16_t *>(recorded.data());
        double sumSq[2] = {0, 0};
        double peak[2] = {0, 0};
        size_t nonZero = 0;
        for (size_t i = 0; i < frames; ++i) {
            for (int ch = 0; ch < 2; ++ch) {
                int16_t v = s[i * 2 + ch];
                if (v != 0) ++nonZero;
                double f = static_cast<double>(v) / 32768.0;
                sumSq[ch] += f * f;
                if (fabs(f) > peak[ch]) peak[ch] = fabs(f);
            }
        }
        double rmsL = sqrt(sumSq[0] / frames);
        double rmsR = sqrt(sumSq[1] / frames);
        printf("PCM16 stats: frames=%zu nonZero=%zu | L: rms=%.1f dBFS peak=%.1f dBFS | R: rms=%.1f dBFS peak=%.1f dBFS\n",
               frames, nonZero,
               rmsL > 1e-12 ? 20.0 * log10(rmsL) : -120.0,
               peak[0] > 1e-12 ? 20.0 * log10(peak[0]) : -120.0,
               rmsR > 1e-12 ? 20.0 * log10(rmsR) : -120.0,
               peak[1] > 1e-12 ? 20.0 * log10(peak[1]) : -120.0);
    }

    if (wavPath && wavPath[0] != '\0') {
        writeWavFile(wavPath, recorded, 48000u, 2u, static_cast<uint16_t>(bitDepth));
        printf("Wrote WAV: %s\n", wavPath);
    }
    return 0;
}

static int cmdPowerDown(io_connect_t conn) {
    StatusResult sr{};
    size_t srSz = sizeof(sr);
    kern_return_t kr = IOConnectCallStructMethod(conn, kCmdPowerDownDsp, nullptr, 0, &sr, &srSz);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "kCmdPowerDownDsp failed: 0x%x\n", kr);
        return 1;
    }
    printf("PowerDown: status=%d ADSPCS=0x%08x PPCTL=0x%08x\n", sr.status, sr.adspcs, sr.ppctl);
    return sr.status == 0 ? 0 : 1;
}

static int cmdActivate(io_connect_t conn, bool twoPipelines) {
    uint64_t inS = twoPipelines ? 1ULL : 0ULL;
    StatusResult sr{};
    size_t srSz = sizeof(sr);
    kern_return_t kr = IOConnectCallMethod(conn, kCmdActivateAudio, &inS, 1, nullptr, 0,
                                           nullptr, nullptr, &sr, &srSz);
    if (kr != KERN_SUCCESS || sr.status != 0) {
        fprintf(stderr, "kCmdActivateAudio failed: kr=0x%x status=%d\n", kr, sr.status);
        return 1;
    }
    printf("CoreAudio engine activated (twoPipelines=%d)!\n", twoPipelines ? 1 : 0);
    return 0;
}

static int cmdRawIpc(io_connect_t conn, uint32_t pri, uint32_t ext) {
    uint64_t inS[2] = { pri, ext };
    RawIpc4Reply rep{};
    size_t repSz = sizeof(rep);
    kern_return_t kr = IOConnectCallMethod(conn, kCmdSendRawIpc4, inS, 2, nullptr, 0,
                                           nullptr, nullptr, &rep, &repSz);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "kCmdSendRawIpc4 ioctl failed: 0x%x\n", kr);
        return 1;
    }
    printf("IPC4 reply: status=%d fwErr=%u pri=0x%08x ext=0x%08x\n",
           rep.status, rep.fwErrorCode, rep.replyPrimary, rep.replyExtension);
    return rep.status == 0 ? 0 : 1;
}

static int cmdSetDsp(io_connect_t conn, uint32_t nrStrength, uint32_t nearGateDb) {
    uint64_t inS[2] = { nrStrength, nearGateDb };
    StatusResult sr{};
    size_t srSz = sizeof(sr);
    kern_return_t kr = IOConnectCallMethod(conn, kCmdSetDspConfig, inS, 2, nullptr, 0,
                                           nullptr, nullptr, &sr, &srSz);
    if (kr != KERN_SUCCESS || sr.status != 0) {
        fprintf(stderr, "kCmdSetDspConfig failed: kr=0x%x status=%d\n", kr, sr.status);
        return 1;
    }
    if (nrStrength != kKeepCurrentParam) {
        if (nrStrength == 0u) {
            printf("RNNoise DISABLED (95Hz HPF + gain + limiter bypass)\n");
        } else {
            printf("RNNoise strength set to %u%% (live)\n", nrStrength > 100u ? 100u : nrStrength);
        }
    }
    if (nearGateDb != kKeepCurrentParam) {
        if (nearGateDb < 20u || nearGateDb > 70u) {
            printf("Near-voice gate DISABLED\n");
        } else {
            printf("Near-voice gate threshold set to -%u dBFS (live)\n", nearGateDb);
        }
    }
    return 0;
}

static int cmdStatus(io_connect_t conn) {
    HealthStatus h{};
    size_t hSz = sizeof(h);
    kern_return_t kr = IOConnectCallMethod(conn, kCmdGetHealth, nullptr, 0, nullptr, 0,
                                           nullptr, nullptr, &h, &hSz);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "kCmdGetHealth failed: kr=0x%x\n", kr);
        return 1;
    }
    const int32_t spWhole = h.speechDbTenths / 10;
    const int32_t spFrac  = (h.speechDbTenths < 0) ? ((-h.speechDbTenths) % 10) : (h.speechDbTenths % 10);
    printf("=== IntelSOFDMIC v%u.%u.%u Health & DSP Status ===\n", h.verMajor, h.verMinor, h.verPatch);
    printf("State    : dspBooted=%u captureRunning=%u engineActive=%u 2pipe=%u muted=%u\n",
           h.dspBooted, h.captureRunning, h.engineActive, h.twoPipelines, h.muted);
    printf("DSP/NR   : RNNoise=%u%% (%s) | NearGate=%u (%s) | GainStep=%u/36 (+%u dB total)\n",
           h.nrStrength, h.nrStrength ? "active" : "HPF bypass",
           h.nearGateDb, h.nearGateDb ? "active" : "off",
           h.gainStep, 6u + h.gainStep);
    printf("Level    : recentSpeech=%d.%d dBFS | rnnoiseBlocks=%u skips=%u limHits=%u gateCuts=%u\n",
           spWhole, spFrac, h.rnnoiseBlocks, h.rnnoiseSkips, h.limHits, h.gateCuts);
    printf("Watchdog : bootTime=%u ms gen=%u wraps=%u stalls=%u restarts=%u failed=%u\n",
           h.bootTimeMs, h.captureGen, h.wraps, h.stalls, h.watchdogRestarts, h.watchdogFailed);
    printf("Hardware : ADSPCS=0x%08x PPCTL=0x%08x CAP_CTL=0x%08x DPIB=%u\n",
           h.adspcs, h.ppctl, h.capCtl, h.capDpib);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr,
            "Usage: sudo sofdmic-ctl <command> [args...]\n"
            "  status                                Show driver version, RNNoise/gate & watchdog health\n"
            "  probe                                 Read-only dump of HDEF BAR0/BAR4 & streams\n"
            "  load <sof-rpl.ri> <NHLT-1.aml>        Upload firmware + NHLT table to kext\n"
            "  boot                                  Boot cAVS 2.5 DSP via CL-DMA\n"
            "  capture <sec> <out.wav> [32|16] [0|1] Capture raw DMIC PCM (bits, twoPipelines)\n"
            "  activate [0|1]                        Publish CoreAudio input device (twoPipelines)\n"
            "  nr <0..100>                           Set RNNoise strength live (0=bypass, default 90)\n"
            "  gate <0|20..70>                       Set near-voice gate threshold -N dBFS (0=off)\n"
            "  dsp <1|0>                             Shortcut: 1=RNNoise 90%%, 0=bypass\n"
            "  powerdown                             Stop pipeline & power off DSP for S0ix\n"
            "  auto <sof-rpl.ri> <NHLT-1.aml> [0|1]  Upload FW+NHLT and activate CoreAudio engine\n");
        return 1;
    }

    const char *cmd = argv[1];
    io_connect_t conn = openClient((strcmp(cmd, "auto") == 0) ? 30u : 0u);
    if (!conn) return 1;

    int rc = 0;
    if (strcmp(cmd, "status") == 0) {
        rc = cmdStatus(conn);
    } else if (strcmp(cmd, "probe") == 0) {
        rc = cmdProbe(conn);
    } else if (strcmp(cmd, "load") == 0 && argc >= 4) {
        rc = uploadBlob(conn, kUploadTargetFirmware, argv[2]);
        if (rc == 0) rc = uploadBlob(conn, kUploadTargetNhlt, argv[3]);
    } else if (strcmp(cmd, "boot") == 0) {
        rc = cmdBoot(conn);
    } else if (strcmp(cmd, "capture") == 0 && argc >= 4) {
        uint32_t sec = static_cast<uint32_t>(atoi(argv[2]));
        if (sec == 0) sec = 2;
        uint32_t bits = (argc >= 5) ? static_cast<uint32_t>(atoi(argv[4])) : 32u;
        bool twoPipe  = (argc >= 6) ? (atoi(argv[5]) != 0) : true;
        rc = cmdCapture(conn, sec, argv[3], bits, twoPipe);
    } else if (strcmp(cmd, "activate") == 0) {
        bool twoPipe = (argc >= 3) ? (atoi(argv[2]) != 0) : true;
        rc = cmdActivate(conn, twoPipe);
    } else if (strcmp(cmd, "powerdown") == 0) {
        rc = cmdPowerDown(conn);
    } else if (strcmp(cmd, "auto") == 0 && argc >= 4) {
        bool twoPipe = (argc >= 5) ? (atoi(argv[4]) != 0) : true;
        rc = uploadBlob(conn, kUploadTargetFirmware, argv[2]);
        if (rc == 0) rc = uploadBlob(conn, kUploadTargetNhlt, argv[3]);
        if (rc == 0) rc = cmdActivate(conn, twoPipe);
    } else if (strcmp(cmd, "nr") == 0 && argc >= 3) {
        int v = atoi(argv[2]);
        if (v < 0) v = 0;
        if (v > 100) v = 100;
        rc = cmdSetDsp(conn, static_cast<uint32_t>(v), kKeepCurrentParam);
    } else if (strcmp(cmd, "gate") == 0 && argc >= 3) {
        int v = atoi(argv[2]);
        if (v != 0 && (v < 20 || v > 70)) {
            fprintf(stderr, "gate threshold must be 0 (off) or 20..70 (-dBFS)\n");
            rc = 1;
        } else {
            rc = cmdSetDsp(conn, kKeepCurrentParam, static_cast<uint32_t>(v));
        }
    } else if (strcmp(cmd, "dsp") == 0 && argc >= 3) {
        rc = cmdSetDsp(conn, (atoi(argv[2]) != 0) ? kDefaultNrStrength : 0u, kKeepCurrentParam);
    } else if (strcmp(cmd, "ipc") == 0 && argc >= 4) {
        uint32_t pri = static_cast<uint32_t>(strtoul(argv[2], nullptr, 0));
        uint32_t ext = static_cast<uint32_t>(strtoul(argv[3], nullptr, 0));
        rc = cmdRawIpc(conn, pri, ext);
    } else {
        fprintf(stderr, "Unknown or incomplete command: %s\n", cmd);
        rc = 1;
    }

    IOServiceClose(conn);
    return rc;
}
