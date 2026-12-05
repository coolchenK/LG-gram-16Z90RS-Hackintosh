// SPDX-License-Identifier: BSD-3-Clause
// sof_rnnoise_dsp.hpp — Real-time RNNoise v0.1.1 neural noise suppression pipeline.
//
// IMPORTANT (macOS XNU x86_64 kernel safety):
//   This header uses SSE/floating-point arithmetic and MUST ONLY be compiled in the
//   isolated float translation unit (IntelSOFDMIC_FloatDSP.cpp) and ONLY invoked from
//   IOAudioEngine::convertInputSamples() (which XNU runs on coreaudiod's FPU-enabled
//   userspace thread) or from userspace unit tests. NEVER include from kernel-thread TUs!
//
// Signal chain (48 kHz stereo S32 DMA ring -> CoreAudio stereo float32):
//   1. Stereo-to-mono sum + +24 dB (16x) pre-gain into RNNoise's 16-bit training range
//      (maps LG gram DMIC raw speech ~ -42 dBFS -> -18 dBFS, right in RNNoise sweet spot).
//   2. 4th-order Butterworth High-Pass Filter @ 95 Hz (24 dB/oct, double DF2T)
//      — Strips DC offset, hardware DMIC unmute transient, 50/60 Hz hum, desk rumble.
//   3. RNNoise v0.1.1 neural denoiser (480-sample / 10 ms blocks, BSD-3-Clause)
//      — Live tunable strength 0..100% (0 = clean HPF bypass; 1..100 = band floor
//        10^(-0.02 * pct), 100% = full stock RNNoise, default 90% = -36 dB floor).
//   4. Optional Near-Voice Gate (downward expander after RNNoise, 0 = off or 20..70 dBFS)
//      — Turns down distant chatter/room echo by up to -30 dB with 250 ms hold.
//   5. Smooth Peak Limiter (-1 dBFS, instant attack, 100 ms release) + startup fade-in.
//   6. Multi-client ring-frame deduplication (concurrent apps share denoised outRing_).
//   7. Output user volume slider (-18..+18 dB relative to +24 dB pre-gain = +6..+42 dB
//      total effective gain; default +6 dB = +30 dB total) + stateless soft-knee clip.

#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "rnnoise/rnnoise_kern.h"

namespace IntelSOF {

// Freestanding math helpers (no libm / no global macro pollution)
inline double dspSqrt(double x) {
    return __builtin_sqrt(x);
}

inline double dspLog10(double x) {
    if (!(x > 0.0)) return -308.0;
    union { double d; uint64_t u; } v;
    v.d = x;
    int e = static_cast<int>((v.u >> 52) & 0x7FFu) - 1023;
    if (e == -1023) return -308.0;
    v.u = (v.u & 0x000FFFFFFFFFFFFFULL) | 0x3FF0000000000000ULL;
    double m = v.d;
    if (m > 1.41421356237309504880) { m *= 0.5; ++e; }
    const double s  = (m - 1.0) / (m + 1.0);
    const double s2 = s * s;
    double ln = 2.0 * s * (1.0 + s2 * (1.0 / 3.0 + s2 * (1.0 / 5.0 + s2 * (1.0 / 7.0 +
                s2 * (1.0 / 9.0 + s2 * (1.0 / 11.0 + s2 * (1.0 / 13.0 + s2 * (1.0 / 15.0))))))));
    ln += static_cast<double>(e) * 0.69314718055994530942;
    return ln * 0.43429448190325182765;
}

// Double-precision Direct Form II Transposed Biquad (zero quantization noise)
struct BiquadF64 {
    double b0, b1, b2, a1, a2;
    double z1 = 0.0;
    double z2 = 0.0;

    void reset() {
        z1 = 0.0;
        z2 = 0.0;
    }

    inline double process(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        // Flush denormals to zero so silence never spikes CPU
        if (z1 > -1e-20 && z1 < 1e-20) z1 = 0.0;
        if (z2 > -1e-20 && z2 < 1e-20) z2 = 0.0;
        return y;
    }
};

// Exact 4th-order Butterworth HPF @ 95 Hz, fs = 48000 Hz (Q1 = 0.54119610, Q2 = 1.30656296)
inline BiquadF64 makeHpf95Stage1F64() {
    return {
         0.988606620581, -1.977213241162,  0.988606620581,
        -1.977136776715,  0.977289705610,  0.0, 0.0
    };
}
inline BiquadF64 makeHpf95Stage2F64() {
    return {
         0.995228711519, -1.990457423039,  0.995228711519,
        -1.990380446960,  0.990534399117,  0.0, 0.0
    };
}

// Precomputed band gain floor table: 10^(-0.02 * pct) for pct = 0..99, 0.0f for 100
static constexpr float kRnnoiseFloorTable[101] = {
    1.000000e+00f, 9.549926e-01f, 9.120108e-01f, 8.709636e-01f, 8.317638e-01f, 7.943282e-01f,
    7.585776e-01f, 7.244360e-01f, 6.918310e-01f, 6.606934e-01f, 6.309573e-01f, 6.025596e-01f,
    5.754399e-01f, 5.495409e-01f, 5.248075e-01f, 5.011872e-01f, 4.786301e-01f, 4.570882e-01f,
    4.365158e-01f, 4.168694e-01f, 3.981072e-01f, 3.801894e-01f, 3.630781e-01f, 3.467369e-01f,
    3.311311e-01f, 3.162278e-01f, 3.019952e-01f, 2.884032e-01f, 2.754229e-01f, 2.630268e-01f,
    2.511886e-01f, 2.398833e-01f, 2.290868e-01f, 2.187762e-01f, 2.089296e-01f, 1.995262e-01f,
    1.905461e-01f, 1.819701e-01f, 1.737801e-01f, 1.659587e-01f, 1.584893e-01f, 1.513561e-01f,
    1.445440e-01f, 1.380384e-01f, 1.318257e-01f, 1.258925e-01f, 1.202264e-01f, 1.148154e-01f,
    1.096478e-01f, 1.047129e-01f, 1.000000e-01f, 9.549926e-02f, 9.120108e-02f, 8.709636e-02f,
    8.317638e-02f, 7.943282e-02f, 7.585776e-02f, 7.244360e-02f, 6.918310e-02f, 6.606934e-02f,
    6.309573e-02f, 6.025596e-02f, 5.754399e-02f, 5.495409e-02f, 5.248075e-02f, 5.011872e-02f,
    4.786301e-02f, 4.570882e-02f, 4.365158e-02f, 4.168694e-02f, 3.981072e-02f, 3.801894e-02f,
    3.630781e-02f, 3.467369e-02f, 3.311311e-02f, 3.162278e-02f, 3.019952e-02f, 2.884032e-02f,
    2.754229e-02f, 2.630268e-02f, 2.511886e-02f, 2.398833e-02f, 2.290868e-02f, 2.187762e-02f,
    2.089296e-02f, 1.995262e-02f, 1.905461e-02f, 1.819701e-02f, 1.737801e-02f, 1.659587e-02f,
    1.584893e-02f, 1.513561e-02f, 1.445440e-02f, 1.380384e-02f, 1.318257e-02f, 1.258925e-02f,
    1.202264e-02f, 1.148154e-02f, 1.096478e-02f, 1.047129e-02f, 0.000000e+00f
};

// Post-gain slider table for steps 0..36 (-18 dB .. +18 dB on top of +24 dB pre-gain
// = +6 dB .. +42 dB total effective gain; default step 24 = +6 dB post = +30 dB total)
static constexpr float kPostGainLinear[37] = {
    0.125893f, 0.141254f, 0.158489f, 0.177828f, 0.199526f, 0.223872f, // -18..-13 dB (+6..+11)
    0.251189f, 0.281838f, 0.316228f, 0.354813f, 0.398107f, 0.446684f, // -12.. -7 dB (+12..+17)
    0.501187f, 0.562341f, 0.630957f, 0.707946f, 0.794328f, 0.891251f, //  -6.. -1 dB (+18..+23)
    1.000000f, 1.122018f, 1.258925f, 1.412538f, 1.584893f, 1.778279f, //   0.. +5 dB (+24..+29)
    1.995262f, 2.238721f, 2.511886f, 2.818383f, 3.162278f, 3.548134f, //  +6..+11 dB (+30..+35)
    3.981072f, 4.466836f, 5.011872f, 5.623413f, 6.309573f, 7.079458f, // +12..+17 dB (+36..+41)
    7.943282f                                                         // +18 dB      (+42 dB)
};

// Stateless soft-knee limiter on normalized float32 [-1.0, +1.0]:
//   |x| <= 0.75 -> exact linear (zero distortion on normal speech)
//   |x| >  0.75 -> smooth hyperbolic asymptote toward +/- 0.95 (-0.45 dBFS)
inline float softLimitF32(float x) {
    const float a = (x < 0.0f) ? -x : x;
    if (a <= 0.75f) return x;
    const float over = a - 0.75f;
    const float y = 0.75f + (0.20f * over) / (0.20f + over);
    return (x < 0.0f) ? -y : y;
}

class RnnoiseRingDsp {
public:
    static constexpr uint32_t kRingFrames       = 16384u; // 341.3 ms @ 48 kHz
    static constexpr uint32_t kPreRollFrames    = 2u * RNNK_FRAME; // 960 frames (20 ms)
    static constexpr uint32_t kMaxFeedFrames    = 4096u;
    static constexpr uint32_t kMaxAgeFrames     = kRingFrames - 2048u;
    static constexpr uint32_t kConvertChunk     = 4096u;
    static constexpr float    kPeakLimit16      = 29204.0f;      // -1 dBFS in 16-bit scale
    static constexpr float    kPeakLimRelease   = 0.000208312f;  // 100 ms @ 48 kHz
    static constexpr uint32_t kGateMinDb        = 20u;
    static constexpr uint32_t kGateMaxDb        = 70u;
    static constexpr uint32_t kGateHoldBlocks   = 25u;           // 250 ms hold
    static constexpr float    kGateFloor        = 0.0316228f;    // -30 dB max cut
    static constexpr float    kGateFallPerBlock = 0.85f;         // -1.4 dB / 10 ms block
    static constexpr float    kSpeechVadThresh  = 0.55f;
    static constexpr float    kSpeechDecayBlock = 0.05f;         // 5 dB/s fall
    static constexpr uint32_t kStartupFadeBlks  = 8u;            // 80 ms fade-in

    // Caller must hold nrLock_ before calling any method below!
    // Initializes a zeroed raw buffer (from IOMalloc) without requiring placement new or kernel-thread FPU.
    bool ensureInit(uint32_t strengthPct) {
        if (initialized_) return true;
        if (!preGainOverride_) preGainScale_ = 1.0 / 4096.0; // +24 dB into RNNoise 16-bit sweet spot
        appliedGateDb_ = 0u;
        gateThr_       = 0.0f;
        lastGen_       = 0u;
        lastWasNr_     = true;
        blocksTotal_   = 0u;
        skips_         = 0u;
        behindReads_   = 0u;
        limHits_       = 0u;
        gateCuts_      = 0u;
        if (strengthPct > 100u) strengthPct = 100u;
        appliedStrength_ = strengthPct;
        const float fl = (strengthPct > 0u) ? kRnnoiseFloorTable[strengthPct] : 1.0f;
        if (rnnk_init(fl) != 0) return false;
        initialized_ = true;
        resetLocked();
        return true;
    }

    void resetLocked() {
        memset(outRing_, 0, sizeof(outRing_));
        hpf1_           = makeHpf95Stage1F64();
        hpf2_           = makeHpf95Stage2F64();
        hpfBypassL1_    = makeHpf95Stage1F64();
        hpfBypassL2_    = makeHpf95Stage2F64();
        hpfBypassR1_    = makeHpf95Stage1F64();
        hpfBypassR2_    = makeHpf95Stage2F64();
        fill_           = 0;
        inPos_          = 0;
        blockStart_     = 0;
        limGain_        = 1.0f;
        gateGain_       = 1.0f;
        gateHold_       = 0;
        speechDb_       = -99.0f;
        speechDbTenths_ = -990;
        activeBlocks_   = 0;
        synced_         = false;
        if (initialized_) {
            rnnk_reset();
        }
    }

    void setPreGainShift(int shiftBits) {
        // Default: raw S32 / 2^12 = +24 dB relative to 16-bit scale (16x)
        // shiftBits = 12 -> +24 dB, shiftBits = 13 -> +18 dB, shiftBits = 14 -> +12 dB
        double div = 1.0;
        for (int i = 0; i < shiftBits; ++i) div *= 2.0;
        preGainScale_    = 1.0 / div;
        preGainOverride_ = true;
    }

    // Process a single non-wrapping CoreAudio convertInputSamples request.
    // Returns peak absolute output (in 0..32768 integer scale for telemetry).
    uint32_t convertRange(const int32_t *dmaRingS32,
                          float         *dstStereoF32,
                          uint32_t       firstFrame,
                          uint32_t       numFrames,
                          uint32_t       dmaWriteFrame,
                          uint32_t       captureGen,
                          uint32_t       strengthPct,
                          uint32_t       nearGateDb,
                          uint32_t       gainStep,
                          bool           muted,
                          uint64_t      &outNonZero) {
        if (firstFrame >= kRingFrames || numFrames == 0 || numFrames > kRingFrames - firstFrame) {
            if (numFrames > 0) memset(dstStereoF32, 0, numFrames * 2u * sizeof(float));
            return 0u;
        }
        if (muted) {
            memset(dstStereoF32, 0, numFrames * 2u * sizeof(float));
            return 0u;
        }
        if (strengthPct > 100u) strengthPct = 100u;
        if (gainStep > 36u)     gainStep    = 36u;
        const float postGain = kPostGainLinear[gainStep];

        // Mode 0: Clean HPF + Gain + SoftLimit stereo bypass (no RNNoise — instant A/B test!)
        if (strengthPct == 0u) {
            if (preGainScale_ == 0.0) {
                preGainScale_ = 1.0 / 4096.0;
            }
            if (captureGen != lastGen_ || lastWasNr_) {
                hpfBypassL1_ = makeHpf95Stage1F64();
                hpfBypassL2_ = makeHpf95Stage2F64();
                hpfBypassR1_ = makeHpf95Stage1F64();
                hpfBypassR2_ = makeHpf95Stage2F64();
                lastGen_     = captureGen;
                lastWasNr_   = false;
                synced_      = false;
            }
            const float outScale = postGain * (1.0f / 32768.0f);
            uint32_t pk = 0u;
            uint64_t nz = 0u;
            for (uint32_t i = 0; i < numFrames; ++i) {
                const uint32_t idx = (firstFrame + i) * 2u;
                const double xl = static_cast<double>(dmaRingS32[idx])      * preGainScale_;
                const double xr = static_cast<double>(dmaRingS32[idx + 1u]) * preGainScale_;
                const double yl = hpfBypassL2_.process(hpfBypassL1_.process(xl));
                const double yr = hpfBypassR2_.process(hpfBypassR1_.process(xr));
                const float  fl = softLimitF32(static_cast<float>(yl) * outScale);
                const float  fr = softLimitF32(static_cast<float>(yr) * outScale);
                dstStereoF32[i * 2u]      = fl;
                dstStereoF32[i * 2u + 1u] = fr;
                if (fl != 0.0f) {
                    ++nz;
                    const uint32_t m = static_cast<uint32_t>(((fl < 0.0f) ? -fl : fl) * 32768.0f);
                    if (m > pk) pk = m;
                }
                if (fr != 0.0f) {
                    ++nz;
                    const uint32_t m = static_cast<uint32_t>(((fr < 0.0f) ? -fr : fr) * 32768.0f);
                    if (m > pk) pk = m;
                }
            }
            outNonZero += nz;
            return pk;
        }

        // Lazy one-time RNNoise init (runs strictly on coreaudiod's FPU-enabled thread!)
        if (!ensureInit(strengthPct)) {
            memset(dstStereoF32, 0, numFrames * 2u * sizeof(float));
            return 0u;
        }
        lastWasNr_ = true;

        if (captureGen != lastGen_) {
            lastGen_ = captureGen;
            synced_  = false;
        }
        if (strengthPct != appliedStrength_) {
            rnnk_set_floor(kRnnoiseFloorTable[strengthPct]);
            appliedStrength_ = strengthPct;
        }

        // Process in chunks of at most kConvertChunk frames
        uint32_t peak = 0u;
        for (uint32_t off = 0; off < numFrames; off += kConvertChunk) {
            const uint32_t c = (numFrames - off < kConvertChunk) ? (numFrames - off) : kConvertChunk;
            const uint32_t p = convertChunkLocked(
                dmaRingS32, dstStereoF32 + off * 2u, firstFrame + off, c,
                dmaWriteFrame, nearGateDb, postGain, outNonZero);
            if (p > peak) peak = p;
        }
        return peak;
    }

    int32_t  speechDbTenths() const { return speechDbTenths_; }
    uint32_t blocksProcessed() const { return blocksTotal_; }
    uint32_t skipCount() const { return skips_; }
    uint32_t limHits() const { return limHits_; }
    uint32_t gateCuts() const { return gateCuts_; }

private:
    uint32_t convertChunkLocked(const int32_t *dmaRingS32,
                                float         *dstStereoF32,
                                uint32_t       firstFrame,
                                uint32_t       numFrames,
                                uint32_t       dmaWriteFrame,
                                uint32_t       nearGateDb,
                                float          postGain,
                                uint64_t      &outNonZero) {
        const uint32_t end     = (firstFrame + numFrames) % kRingFrames;
        const uint32_t w       = dmaWriteFrame % kRingFrames;
        const uint32_t ageIn   = (w + kRingFrames - inPos_) % kRingFrames;
        const uint32_t ageEnd  = (w + kRingFrames - end) % kRingFrames;
        const uint32_t restart = (firstFrame + kRingFrames - kPreRollFrames) % kRingFrames;

        if (!synced_) {
            resetLocked();
            inPos_ = restart;
            feedLocked(dmaRingS32, end, nearGateDb);
            synced_ = true;
        } else if (ageEnd >= ageIn) {
            // Already denoised (e.g., second concurrent audio app reading overlapping frames)
            ++behindReads_;
        } else if (ageIn > kMaxAgeFrames || (ageIn - ageEnd) > kMaxFeedFrames) {
            // Big jump or DMA wrapped over old position: skip ahead cleanly without full reset
            ++skips_;
            fill_  = 0;
            inPos_ = restart;
            feedLocked(dmaRingS32, end, nearGateDb);
        } else {
            feedLocked(dmaRingS32, end, nearGateDb);
        }

        const float outScale = postGain * (1.0f / 32768.0f);
        uint32_t pk = 0u;
        uint64_t nz = 0u;
        for (uint32_t i = 0; i < numFrames; ++i) {
            const float raw = outRing_[(firstFrame + i) % kRingFrames];
            const float v   = softLimitF32(raw * outScale);
            dstStereoF32[i * 2u]      = v;
            dstStereoF32[i * 2u + 1u] = v;
            if (v != 0.0f) {
                nz += 2u;
                const uint32_t m = static_cast<uint32_t>(((v < 0.0f) ? -v : v) * 32768.0f);
                if (m > pk) pk = m;
            }
        }
        outNonZero += nz;
        return pk;
    }

    void applyGateAndMeterLocked(float vad, uint32_t nearGateDb) {
        double energy = 0.0;
        for (uint32_t i = 0; i < RNNK_FRAME; ++i) {
            energy += static_cast<double>(blk_[i]) * static_cast<double>(blk_[i]);
        }
        const float rms = static_cast<float>(dspSqrt(energy / static_cast<double>(RNNK_FRAME)));

        // Speech level meter (tracks active speech peak in dBFS, falls 5 dB/s)
        float lvl = speechDb_ - kSpeechDecayBlock;
        if (vad >= kSpeechVadThresh && rms >= 1.0f) {
            const float db = static_cast<float>(20.0 * dspLog10(static_cast<double>(rms) / 32768.0));
            if (db > lvl) lvl = db;
        }
        speechDb_ = (lvl < -99.0f) ? -99.0f : lvl;
        speechDbTenths_ = static_cast<int32_t>(speechDb_ * 10.0f);

        // Update near-voice gate threshold when changed
        if (nearGateDb != appliedGateDb_) {
            float thr = 0.0f;
            if (nearGateDb >= kGateMinDb && nearGateDb <= kGateMaxDb) {
                thr = 32768.0f;
                for (uint32_t d = 0; d < nearGateDb; ++d) {
                    thr *= 0.891250938f; // 10^(-1/20)
                }
            }
            gateThr_       = thr;
            appliedGateDb_ = nearGateDb;
            gateHold_      = 0;
        }

        float target = 1.0f;
        if (gateThr_ > 0.0f) {
            if (rms >= gateThr_) {
                gateHold_ = kGateHoldBlocks;
            } else if (gateHold_ > 0u) {
                --gateHold_;
            } else {
                const float r = rms / gateThr_;
                target = r * r; // 1:3 downward expander
                if (target < kGateFloor) target = kGateFloor;
            }
            if (target < gateGain_ * kGateFallPerBlock) {
                target = gateGain_ * kGateFallPerBlock;
            }
            if (target < 0.5f) ++gateCuts_;
        }

        if (target == 1.0f && gateGain_ == 1.0f) return;

        float g = gateGain_;
        const float step = (target - g) / static_cast<float>(RNNK_FRAME);
        for (uint32_t i = 0; i < RNNK_FRAME; ++i) {
            g += step;
            blk_[i] *= g;
        }
        gateGain_ = target;
    }

    void feedLocked(const int32_t *dmaRingS32, uint32_t endFrame, uint32_t nearGateDb) {
        uint32_t todo = (endFrame + kRingFrames - inPos_) % kRingFrames;
        while (todo-- > 0u) {
            if (fill_ == 0u) blockStart_ = inPos_;
            const int32_t *f = dmaRingS32 + (inPos_ * 2u);
            // Mono sum + pre-gain into RNNoise's 16-bit scale
            const double x = 0.5 * (static_cast<double>(f[0]) + static_cast<double>(f[1])) * preGainScale_;
            // 4th-order Butterworth HPF @ 95 Hz (24 dB/oct)
            const double y = hpf2_.process(hpf1_.process(x));
            in_[fill_++]   = static_cast<float>(y);
            inPos_         = (inPos_ + 1u) % kRingFrames;

            if (fill_ == RNNK_FRAME) {
                const float vad = rnnk_process(blk_, in_);
                applyGateAndMeterLocked(vad, nearGateDb);

                // Smooth 80 ms fade-in on stream start to hide DMIC unmute transient
                const float fade = (activeBlocks_ < kStartupFadeBlks)
                    ? (static_cast<float>(activeBlocks_) / static_cast<float>(kStartupFadeBlks))
                    : 1.0f;
                ++activeBlocks_;

                // RNNoise introduces 1 frame (480 samples) lookahead/synthesis delay, so block
                // [blockStart_, blockStart_+480) maps cleanly to outRing_[blockStart_+480 .. +960).
                const uint32_t outBase = (blockStart_ + RNNK_FRAME) % kRingFrames;
                for (uint32_t i = 0; i < RNNK_FRAME; ++i) {
                    const float v = blk_[i] * fade;
                    const float a = (v < 0.0f) ? -v : v;
                    if (a * limGain_ > kPeakLimit16) {
                        limGain_ = kPeakLimit16 / a;
                        ++limHits_;
                    } else {
                        limGain_ += (1.0f - limGain_) * kPeakLimRelease;
                    }
                    outRing_[(outBase + i) % kRingFrames] = v * limGain_;
                }
                fill_ = 0u;
                ++blocksTotal_;
            }
        }
    }

    BiquadF64 hpf1_        = makeHpf95Stage1F64();
    BiquadF64 hpf2_        = makeHpf95Stage2F64();
    BiquadF64 hpfBypassL1_ = makeHpf95Stage1F64();
    BiquadF64 hpfBypassL2_ = makeHpf95Stage2F64();
    BiquadF64 hpfBypassR1_ = makeHpf95Stage1F64();
    BiquadF64 hpfBypassR2_ = makeHpf95Stage2F64();

    double    preGainScale_ = 1.0 / 4096.0; // +24 dB into RNNoise 16-bit scale

    float     in_[RNNK_FRAME]        = {};
    float     blk_[RNNK_FRAME]       = {};
    float     outRing_[kRingFrames]  = {};

    uint32_t  inPos_           = 0;
    uint32_t  blockStart_      = 0;
    uint32_t  fill_            = 0;
    uint32_t  lastGen_         = 0;
    uint32_t  appliedStrength_ = 90u;
    uint32_t  appliedGateDb_   = 0u;
    float     gateThr_         = 0.0f;
    float     gateGain_        = 1.0f;
    uint32_t  gateHold_        = 0;
    float     limGain_         = 1.0f;
    float     speechDb_        = -99.0f;
    volatile int32_t speechDbTenths_ = -990;

    uint32_t  activeBlocks_    = 0;
    uint32_t  blocksTotal_     = 0;
    uint32_t  skips_           = 0;
    uint32_t  behindReads_     = 0;
    uint32_t  limHits_         = 0;
    uint32_t  gateCuts_        = 0;
    bool      initialized_     = false;
    bool      synced_          = false;
    bool      lastWasNr_       = true;
    bool      preGainOverride_ = false;
};

} // namespace IntelSOF
