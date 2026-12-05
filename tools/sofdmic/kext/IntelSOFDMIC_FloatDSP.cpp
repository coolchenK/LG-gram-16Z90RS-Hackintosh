// SPDX-License-Identifier: BSD-3-Clause
// IntelSOFDMIC_FloatDSP.cpp — Isolated SSE/floating-point translation unit for RNNoise v0.1.1.
//
// Per Apple's "Audio Device Driver Programming Guide":
//   - Only IOAudioEngine::convertInputSamples() executes here, strictly on coreaudiod's
//     userspace thread where XNU maintains a full x86_64 FPU/SSE context.
//   - All other kext translation units are compiled with -mno-sse -mno-sse2 -mno-mmx.

#include "IntelSOFDMIC.hpp"
#include "sof_rnnoise_dsp.hpp"

const size_t kRnnoiseDspBytes = sizeof(IntelSOF::RnnoiseRingDsp);

IOReturn IntelSOFDMICEngine::convertInputSamples(const void *sampleBuf,
                                                 void *destBuf,
                                                 UInt32 firstSampleFrame,
                                                 UInt32 numSampleFrames,
                                                 const IOAudioStreamFormat *streamFormat,
                                                 IOAudioStream *) {
    if (!sampleBuf || !destBuf || !streamFormat) return kIOReturnBadArgument;

    const uint32_t nCh = streamFormat->fNumChannels;
    float *dst = static_cast<float *>(destBuf);

    if (nCh != kNumChannels || !nrLock_ || !rnnoiseBuf_ || !dev_) {
        memset(dst, 0, static_cast<size_t>(numSampleFrames) * nCh * sizeof(float));
        return kIOReturnSuccess;
    }

    const uint32_t dmaWriteBytes = dev_->readCapturePositionUnlocked();
    const uint32_t dmaWriteFrame = (dmaWriteBytes / kBytesPerFrame) % kNumFrames;
    const uint32_t gen           = dev_->captureGeneration();
    const uint32_t nrStr         = nrStrength_;
    const uint32_t gateDb        = nearGateDb_;
    const uint32_t gStep         = gainStep_;
    const bool     isMuted       = muted_;

    auto *dsp = static_cast<IntelSOF::RnnoiseRingDsp *>(rnnoiseBuf_);

    IOLockLock(nrLock_);
    ++convCalls_;
    uint64_t nz = 0;
    const uint32_t pk = dsp->convertRange(
        static_cast<const int32_t *>(sampleBuf),
        dst,
        firstSampleFrame,
        numSampleFrames,
        dmaWriteFrame,
        gen,
        nrStr,
        gateDb,
        gStep,
        isMuted,
        nz);
    convNonZero_ += nz;
    if (pk > convPeakAbs_) convPeakAbs_ = pk;

    // Publish pure-integer telemetry for kernel threads / sofdmic-ctl status
    telemetry_.speechDbTenths  = dsp->speechDbTenths();
    telemetry_.blocksProcessed = dsp->blocksProcessed();
    telemetry_.skipCount       = dsp->skipCount();
    telemetry_.limHits         = dsp->limHits();
    telemetry_.gateCuts        = dsp->gateCuts();
    IOLockUnlock(nrLock_);

    return kIOReturnSuccess;
}
