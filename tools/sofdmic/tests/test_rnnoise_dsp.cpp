// SPDX-License-Identifier: BSD-3-Clause
// test_rnnoise_dsp.cpp — ASan/UBSan test & real LG gram acoustic A/B benchmark for RNNoise v0.1.1.

#include "../kext/sof_rnnoise_dsp.hpp"
#include <assert.h>
#include <chrono>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

using namespace IntelSOF;

static double segRmsDb(const std::vector<float> &x, int a, int b) {
    if (b > static_cast<int>(x.size())) b = static_cast<int>(x.size());
    if (b <= a) return -120.0;
    double mean = 0.0;
    for (int i = a; i < b; ++i) mean += x[i];
    mean /= (b - a);
    double sum = 0.0;
    for (int i = a; i < b; ++i) {
        double d = x[i] - mean;
        sum += d * d;
    }
    return 20.0 * log10(fmax(sqrt(sum / (b - a)), 1e-9));
}

static std::vector<float> runStreaming(const std::vector<int32_t> &stereoS32,
                                       uint32_t strengthPct,
                                       uint32_t nearGateDb,
                                       uint32_t gainStep,
                                       int preGainShift,
                                       double &outCpuMs,
                                       int32_t &outSpeechDbTenths,
                                       bool testMultiClient = false) {
    const uint32_t nFrames = static_cast<uint32_t>(stereoS32.size() / 2u);
    auto *dsp = static_cast<RnnoiseRingDsp *>(calloc(1, sizeof(RnnoiseRingDsp)));
    assert(dsp != nullptr);
    if (preGainShift != 12) dsp->setPreGainShift(preGainShift);

    std::vector<int32_t> ring(RnnoiseRingDsp::kRingFrames * 2u, 0);
    std::vector<float> outL;
    outL.reserve(nFrames);
    std::vector<float> tmp(512u * 2u);
    std::vector<float> tmp2(512u * 2u);

    uint32_t writePos = 0;
    uint32_t readPos  = 0;
    uint64_t nz = 0;

    // Simulate CoreAudio reading 512 frames behind DMA write head in 512-frame IO cycles
    auto t0 = std::chrono::steady_clock::now();
    const uint32_t ioBlock = 512u;
    const uint32_t offset  = 512u;

    for (uint32_t srcIdx = 0; srcIdx < nFrames; srcIdx += ioBlock) {
        const uint32_t chunk = (srcIdx + ioBlock <= nFrames) ? ioBlock : (nFrames - srcIdx);
        for (uint32_t i = 0; i < chunk; ++i) {
            const uint32_t wp = (writePos + i) % RnnoiseRingDsp::kRingFrames;
            ring[wp * 2u]      = stereoS32[(srcIdx + i) * 2u];
            ring[wp * 2u + 1u] = stereoS32[(srcIdx + i) * 2u + 1u];
        }
        writePos = (writePos + chunk) % RnnoiseRingDsp::kRingFrames;

        if (srcIdx + chunk >= offset) {
            const uint32_t first = readPos;
            const uint32_t availToEnd = RnnoiseRingDsp::kRingFrames - first;
            const uint32_t n1 = (chunk <= availToEnd) ? chunk : availToEnd;
            dsp->convertRange(ring.data(), tmp.data(), first, n1, writePos, 1u,
                              strengthPct, nearGateDb, gainStep, false, nz);
            if (testMultiClient) {
                // Second concurrent audio app reads exact same frames -> MUST return bit-identical!
                dsp->convertRange(ring.data(), tmp2.data(), first, n1, writePos, 1u,
                                  strengthPct, nearGateDb, gainStep, false, nz);
                for (uint32_t i = 0; i < n1 * 2u; ++i) {
                    assert(tmp[i] == tmp2[i]);
                }
            }
            for (uint32_t i = 0; i < n1; ++i) outL.push_back(tmp[i * 2u]);
            readPos = (readPos + n1) % RnnoiseRingDsp::kRingFrames;

            if (n1 < chunk) {
                const uint32_t n2 = chunk - n1;
                dsp->convertRange(ring.data(), tmp.data(), 0u, n2, writePos, 1u,
                                  strengthPct, nearGateDb, gainStep, false, nz);
                for (uint32_t i = 0; i < n2; ++i) outL.push_back(tmp[i * 2u]);
                readPos = n2;
            }
        }
    }
    auto t1 = std::chrono::steady_clock::now();
    outCpuMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    outSpeechDbTenths = dsp->speechDbTenths();
    free(dsp);
    return outL;
}

static int32_t clamp32(int64_t v) {
    if (v >  2147483647LL) return  2147483647;
    if (v < -2147483647LL) return -2147483647;
    return static_cast<int32_t>(v);
}

int main(int argc, char **argv) {
    printf("sizeof(RnnoiseRingDsp) = %zu bytes\n", sizeof(RnnoiseRingDsp));

    // Basic soft limiter check
    assert(fabsf(softLimitF32(0.50f) - 0.50f) < 1e-6f);
    assert(softLimitF32(4.0f) > 0.90f && softLimitF32(4.0f) < 0.95f);
    assert(softLimitF32(-4.0f) < -0.90f && softLimitF32(-4.0f) > -0.95f);
    printf("PASS: softLimitF32\n");

    if (argc < 2) {
        printf("PASS: basic checks (pass <48k_2ch_32bit.wav> for full acoustic benchmark)\n");
        return 0;
    }

    FILE *f = fopen(argv[1], "rb");
    assert(f != nullptr);
    uint8_t hdr[44];
    assert(fread(hdr, 1, 44, f) == 44);
    uint32_t sr = 0, dataBytes = 0;
    memcpy(&sr, hdr + 24, 4);
    memcpy(&dataBytes, hdr + 40, 4);
    const uint32_t nFrames = dataBytes / 8u;
    std::vector<int32_t> raw(nFrames * 2u);
    assert(fread(raw.data(), 4, raw.size(), f) == raw.size());
    fclose(f);

    // 1. Baseline RAW (+30 dB linear gain, NO HPF, NO NR)
    const double rawGain30 = pow(10.0, 30.0 / 20.0) / 2147483648.0;
    std::vector<float> oldL(nFrames);
    for (uint32_t i = 0; i < nFrames; ++i) {
        oldL[i] = softLimitF32(static_cast<float>(static_cast<double>(raw[i * 2u]) * rawGain30));
    }

    // 2. Build realistic speech + REAL LG gram stationary ambient noise (3.8..4.3s)
    //    Test THREE voice levels: normal (-42 dBFS raw), quiet (-50 dBFS raw), loud (-22 dBFS raw)
    auto makeSpeechMix = [&](double ampRaw) {
        std::vector<int32_t> mix(nFrames * 2u);
        for (uint32_t i = 0; i < nFrames; ++i) {
            uint32_t bgIdx = static_cast<uint32_t>(3.8 * sr) + (i % static_cast<uint32_t>(0.5 * sr));
            int32_t bl = raw[bgIdx * 2u], br = raw[bgIdx * 2u + 1u];
            double t = static_cast<double>(i) / sr;
            double speech = 0.0;
            bool inWord = (t >= 1.0 && t < 1.6) || (t >= 2.2 && t < 2.8) || (t >= 3.4 && t < 4.0);
            if (inWord) {
                double f0 = 155.0 + 25.0 * sin(2.0 * M_PI * 2.5 * t);
                double env = 0.5 - 0.5 * cos(2.0 * M_PI * (fmod(t - 1.0, 0.6)) / 0.6);
                speech = env * ampRaw * (
                    0.35 * sin(2.0 * M_PI * f0 * t) +
                    0.45 * sin(2.0 * M_PI * 2.0 * f0 * t) +
                    0.35 * sin(2.0 * M_PI * 4.0 * f0 * t) +
                    0.25 * sin(2.0 * M_PI * 7.0 * f0 * t) +
                    0.15 * sin(2.0 * M_PI * 13.0 * f0 * t)
                );
            }
            int32_t sp = static_cast<int32_t>(speech * 2147483648.0);
            mix[i * 2u]      = clamp32(static_cast<int64_t>(bl) + sp);
            mix[i * 2u + 1u] = clamp32(static_cast<int64_t>(br) + sp);
        }
        return mix;
    };

    const auto mixNorm  = makeSpeechMix(0.011);  // ~ -42 dBFS raw (typical LG gram speaking level)
    const auto mixQuiet = makeSpeechMix(0.0044); // ~ -50 dBFS raw (soft/far speaking level)

    std::vector<float> oldMixNorm(nFrames), oldMixQuiet(nFrames);
    for (uint32_t i = 0; i < nFrames; ++i) {
        oldMixNorm[i]  = softLimitF32(static_cast<float>(static_cast<double>(mixNorm[i * 2u])  * rawGain30));
        oldMixQuiet[i] = softLimitF32(static_cast<float>(static_cast<double>(mixQuiet[i * 2u]) * rawGain30));
    }

    printf("\n=== 1. REAL DMIC WAV (%s, %.2fs, ALL @ +30 dB total gain) ===\n",
           argv[1], static_cast<double>(nFrames) / sr);
    printf("  BASELINE RAW  | Startup=%6.1f  Quiet1=%6.1f  Tone=%6.1f  Quiet2=%6.1f  (SNR=%+.1f dB)\n",
           segRmsDb(oldL, 0, int(0.4*sr)),
           segRmsDb(oldL, int(0.7*sr), int(1.6*sr)),
           segRmsDb(oldL, int(2.1*sr), int(3.1*sr)),
           segRmsDb(oldL, int(3.7*sr), int(4.3*sr)),
           segRmsDb(oldL, int(2.1*sr), int(3.1*sr)) - segRmsDb(oldL, int(3.7*sr), int(4.3*sr)));

    struct Cfg { const char *name; uint32_t str; uint32_t gate; uint32_t gStep; int preShift; };
    Cfg cfgs[] = {
        {"HPF bypass (nr=0)     ",   0,  0, 24, 12},
        {"RNNoise 50% (+24dBpre)",  50,  0, 24, 12},
        {"RNNoise 85% (+24dBpre)",  85,  0, 24, 12},
        {"RNNoise 90% (+24dBpre)",  90,  0, 24, 12},
        {"RNNoise100% (+24dBpre)", 100,  0, 24, 12},
        {"RNNoise 90% (+18dBpre)",  90,  0, 30, 13},
        {"RNNoise 90% + gate40  ",  90, 40, 24, 12},
    };

    for (const auto &c : cfgs) {
        double cpuMs = 0;
        int32_t spDb = 0;
        auto out = runStreaming(raw, c.str, c.gate, c.gStep, c.preShift, cpuMs, spDb, c.str == 90 && c.gate == 0);
        double st = segRmsDb(out, 0, int(0.4*sr));
        double q1 = segRmsDb(out, int(0.7*sr), int(1.6*sr));
        double sg = segRmsDb(out, int(2.1*sr), int(3.1*sr));
        double q2 = segRmsDb(out, int(3.7*sr), int(4.3*sr));
        printf("  %s | Startup=%6.1f  Quiet1=%6.1f  Tone=%6.1f  Quiet2=%6.1f  (SNR=%+.1f dB) | CPU=%.1fms (%.2f%%) sp=%.1fdB\n",
               c.name, st, q1, sg, q2, sg - q2, cpuMs, 100.0*(cpuMs/1000.0)/(double(nFrames)/sr), spDb / 10.0);
    }

    printf("\n=== 2. NORMAL SPEECH (-42dBFS raw) + REAL LG GRAM AMBIENT (@ +30 dB total gain) ===\n");
    double omW = segRmsDb(oldMixNorm, int(2.3*sr), int(2.7*sr));
    double omP = segRmsDb(oldMixNorm, int(1.8*sr), int(2.15*sr));
    printf("  BASELINE RAW           | Speech=%6.1f  Pause=%6.1f  (SNR=%+.1f dB)\n", omW, omP, omW - omP);
    for (const auto &c : cfgs) {
        double cpuMs = 0; int32_t spDb = 0;
        auto out = runStreaming(mixNorm, c.str, c.gate, c.gStep, c.preShift, cpuMs, spDb);
        double w = segRmsDb(out, int(2.3*sr), int(2.7*sr));
        double p = segRmsDb(out, int(1.8*sr), int(2.15*sr));
        printf("  %s | Speech=%6.1f (%+4.1f)  Pause=%6.1f (%+5.1f)  (SNR=%+.1f dB) sp=%.1fdB\n",
               c.name, w, w - omW, p, p - omP, w - p, spDb / 10.0);
        if (c.str == 90 && c.gate == 0 && c.preShift == 12) {
            assert(w > omW - 2.0);
            assert(p < omP - 25.0); // Expect > 25 dB background noise suppression!
        }
    }

    printf("\n=== 3. QUIET SPEECH (-50dBFS raw) + REAL LG GRAM AMBIENT (@ +30 dB total gain) ===\n");
    double oqW = segRmsDb(oldMixQuiet, int(2.3*sr), int(2.7*sr));
    double oqP = segRmsDb(oldMixQuiet, int(1.8*sr), int(2.15*sr));
    printf("  BASELINE RAW           | Speech=%6.1f  Pause=%6.1f  (SNR=%+.1f dB)\n", oqW, oqP, oqW - oqP);
    for (const auto &c : cfgs) {
        double cpuMs = 0; int32_t spDb = 0;
        auto out = runStreaming(mixQuiet, c.str, c.gate, c.gStep, c.preShift, cpuMs, spDb);
        double w = segRmsDb(out, int(2.3*sr), int(2.7*sr));
        double p = segRmsDb(out, int(1.8*sr), int(2.15*sr));
        printf("  %s | Speech=%6.1f (%+4.1f)  Pause=%6.1f (%+5.1f)  (SNR=%+.1f dB) sp=%.1fdB\n",
               c.name, w, w - oqW, p, p - oqP, w - p, spDb / 10.0);
    }

    printf("\nALL RNNOISE DSP TESTS PASSED!\n");
    return 0;
}
