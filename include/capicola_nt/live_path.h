// Capicola for disting NT: independently maintained wrapper integration, 2026.
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "AdaptiveComb.h"
#include "Detector.h"
#include "KeyframeRecorder.h"
#include "PcmRing.h"
#include "Shapers.h"
#include "SparseLine.h"
#include "StereoAlign.h"
#include "filter.h"

namespace capicola_nt {

// Upstream exposes musical events instead of detector gate state.
// A running pulse consumes further events without extending or queuing them.
class TransientPulse {
public:
    void reset() { remaining_ = 0; }
    void fire() { if (remaining_ == 0) remaining_ = 480; }
    float tick() {
        if (remaining_ == 0) return 0.0f;
        --remaining_;
        return 5.0f;
    }
    void advanceSilent(std::size_t frames) {
        remaining_ = frames >= remaining_ ? 0 : remaining_ - frames;
    }
    bool active() const { return remaining_ != 0; }

private:
    std::size_t remaining_ = 0;
};

template <typename Channel>
class StereoLivePath {
public:
    void init() {
        channels_[0].init();
        channels_[1].init();
    }

    void process(const float* left, const float* right, float* outLeft,
                 float* outRight, std::size_t frames) {
        channels_[0].process(left, outLeft, frames);
        channels_[1].process(right != nullptr ? right : left, outRight, frames);
    }

private:
    Channel channels_[2];
};

// Values match the Stereo Mode parameter's enum order.
enum StereoMode {
    kStereoLinked,
    kStereoLocked,
    kStereoMidSide,
    kStereoMono,
    kNumStereoModes,
};

/**
 * Two linked Capicola channels. A null right input applies NT's left-only
 * normalization rule. Processing controls are shared by both channels.
 */
template <int RingFrames, int MaxBlockFrames = 256>
class CapicolaStereoLivePath {
public:
    // Construction only: this clears the whole buffer, which holds
    // framesPerChannel samples for each channel and must outlive the path.
    // Without it, Pristine has no effect.
    void setHistoryStorage(std::int16_t* samples, std::uint32_t framesPerChannel) {
        for (int channel = 0; channel < 2; ++channel) {
            history_[channel].Init(samples + channel * framesPerChannel, framesPerChannel);
        }
        hasHistory_ = true;
    }

    void init() {
        // Tabulation is construction-time work; source changes only reset the
        // bounded realtime state and must not rebuild the tables.
        if (!shapersInitialized_) {
            shapers_.Init();
            shapersInitialized_ = true;
        }
        for (int channel = 0; channel < 2; ++channel) {
            channels_[channel].Init(rings_[channel], &shapers_,
                                    hasHistory_ ? &history_[channel] : nullptr);
            channels_[channel].SubmitRequest(capicola::Request::LIVE_EFFECT);
            feedbackCombs_[channel].Init();
            for (int i = 0; i < MaxBlockFrames; ++i) {
                feedback_[channel][i] = 0.0f;
            }
        }
        stereoAlign_.Init();
        feedbackTone_ = 0.02f;
        clearFeedbackMemory();
        requestedStereoMode_ = kStereoLinked;
        stereoModeSettled_ = false;
        outputDetector_.Init();
        feedbackAmount_ = 0.0f;
        mix_ = 1.0f;
        inputEnvelope_ = 0.0f;
        outputEnvelope_ = 0.0f;
        inputTransient_ = false;
        outputTransient_ = false;
        inputPulse_.reset();
        outputPulse_.reset();
        pendingManualSlice_ = false;
    }

    void setPitchSemitones(float semitones) {
        setPitchRate(std::exp2(semitones / 12.0f));
    }

    void setPitchRate(float rate) {
        for (auto& channel : channels_) channel.SetGrainPitch(rate);
    }

    void setStretch(float stretch) {
        for (auto& channel : channels_) channel.SetGrainStretch(stretch);
    }

    void setTransientThreshold(float threshold) {
        for (auto& channel : channels_) channel.SetTransientThreshold(threshold);
        outputDetector_.SetThreshold(threshold);
    }

    void setGrainSize(int keyframes) {
        for (auto& channel : channels_) channel.SetGrainLeash(keyframes);
    }

    void setQuality(float epsilon) {
        for (auto& channel : channels_) channel.SetThreshold(epsilon);
    }

    // 0 plays the keyframes, 1 the captured audio. Changes ramp over up to
    // 960 samples, and a head outside the captured history plays keyframes.
    void setPristine(float share) {
        for (auto& channel : channels_) channel.SetPcm(share);
    }

    void setFeedback(float amount) {
        feedbackAmount_ = amount < 0.0f ? 0.0f : amount;
    }

    void setEnvelopeSmoothing(float cutoff) {
        for (auto& channel : channels_) channel.SetTkeoCutoff(cutoff);
        outputDetector_.SetCutoff(cutoff);
    }

    void setFade(float frames) {
        for (auto& channel : channels_) channel.SetGrainFade(frames);
    }

    void setDrive(float drive) {
        for (auto& channel : channels_) channel.SetDistortDrive(drive);
    }

    void setDriveCharacter(float character) {
        for (auto& channel : channels_) channel.SetDistortCharacter(character);
    }

    void setFeedbackTone(float cutoff) {
        feedbackTone_ = cutoff;
        for (auto& filter : feedbackFilters_) filter.SetControls(cutoff, 0.01f);
    }

    // Zero is off: the feedback then passes through the comb unchanged.
    void setCombSize(float size) {
        for (auto& comb : feedbackCombs_) comb.SetSize(size);
    }

    void setCombSpread(float spread) {
        for (auto& comb : feedbackCombs_) comb.SetSpread(spread);
    }

    void setStereoMode(int mode) {
        requestedStereoMode_ = mode < kStereoLinked ? kStereoLinked
            : mode > kStereoMono ? kStereoMono : static_cast<StereoMode>(mode);
    }

    void setMix(float wet) {
        mix_ = wet < 0.0f ? 0.0f : (wet > 1.0f ? 1.0f : wet);
    }

    void triggerSlice() {
        for (auto& channel : channels_) {
            // Preserve the queued LIVE_EFFECT request until audio starts.
            if (channel.GetState() == capicola::State::LIVE_EFFECT) {
                pendingManualSlice_ = true;
            }
        }
    }

    bool inputTransient() const { return inputTransient_; }
    bool outputTransient() const { return outputTransient_; }
    float inputEnvelope() const { return inputEnvelope_; }
    float outputEnvelope() const { return outputEnvelope_; }

    void advanceSilent(std::size_t frames) {
        inputPulse_.advanceSilent(frames);
        outputPulse_.advanceSilent(frames);
        pendingManualSlice_ = false;
        inputTransient_ = false;
        outputTransient_ = false;
    }

    void process(const float* left,
                 const float* right,
                 float* outLeft,
                 float* outRight,
                 std::size_t frames,
                 float* inputTransientCv = nullptr,
                 float* outputTransientCv = nullptr) {
        if (frames == 0) return;
        const bool manualSlice = pendingManualSlice_;
        pendingManualSlice_ = false;
        if (manualSlice) {
            for (auto& channel : channels_) {
                channel.SubmitRequest(capicola::Request::SLICE);
            }
        }
        const float* inputs[2] = {left, right != nullptr ? right : left};
        float* outputs[2] = {outLeft, outRight};
        const float* sources[2] = {inputs[0], inputs[1]};
        const bool useFeedback = feedbackAmount_ > 0.0f &&
                                 frames <= static_cast<std::size_t>(MaxBlockFrames);
        // Raising Feedback later must not replay what the loop last held.
        if (!useFeedback && feedbackRunning_) clearFeedbackMemory();
        feedbackRunning_ = useFeedback;
        const float wetStep = updateStereoMode();
        const bool midSide = usesMidSide(stereoMode_);

        for (int channel = 0; useFeedback && channel < 2; ++channel) {
            capicola::AdaptiveComb& comb = feedbackCombs_[channel];
            // In mid/side the second recorder holds the side, so both combs
            // take their length from the mid.
            const auto& timing = channels_[midSide ? 0 : channel];
            comb.SetKeyframes(timing.KeyframeSpacing(), timing.GrainLength());
            comb.Block(static_cast<int>(frames));
            for (std::size_t i = 0; i < frames; ++i) {
                feedbackFilters_[channel].Tick(
                    0.5f * shapers_.ReadSinc(feedback_[channel][i]));
                // Unity-peak band-pass: the recorder now level-matches Drive,
                // so 100% stays a loop gain of about one, as in v0.6.x.
                float injection = comb.Process(
                    feedbackFilters_[channel].GetNormBandpass()) * feedbackAmount_;
                if (injection > 1.0f) injection = 1.0f;
                if (injection < -1.0f) injection = -1.0f;
                injected_[channel][i] = inputs[channel][i] + injection;
            }
            sources[channel] = injected_[channel];
        }

        if (midSide) {
            // The recorders capture a whole block before writing it, so the
            // output buffers can carry their encoded input.
            for (std::size_t i = 0; i < frames; ++i) {
                const float l = sources[0][i], r = sources[1][i];
                outLeft[i] = 0.5f * (l + r);
                outRight[i] = 0.5f * (l - r);
            }
            sources[0] = outLeft;
            sources[1] = outRight;
        }
        for (int channel = 0; channel < 2; ++channel) {
            channels_[channel].ProcessBlock(sources[channel], outputs[channel], frames);
        }
        decodeStereo(outLeft, outRight, frames, midSide, wetStep);

        const float dry = 1.0f - mix_;
        for (int channel = 0; channel < 2; ++channel) {
            if (frames <= static_cast<std::size_t>(MaxBlockFrames)) {
                for (std::size_t i = 0; i < frames; ++i) {
                    feedback_[channel][i] = outputs[channel][i];
                }
            }
            for (std::size_t i = 0; i < frames; ++i) {
                outputs[channel][i] = mix_ * outputs[channel][i] +
                                      dry * inputs[channel][i];
            }
        }

        // A follow realigns the quiet channel onto the same hit from the next
        // block. It is not another musical event, so it adds no pulse.
        if (manualSlice || channels_[0].FiredThisBlock() ||
            channels_[1].FiredThisBlock()) {
            inputPulse_.fire();
        }
        stereoAlign_.Process(channels_[0], channels_[1], static_cast<int>(frames));

        // Mirror Capicola's audited panel/CV analysis: the output detector sees
        // the post-mix mono sum while the input analysis comes from the linked
        // per-channel recorders.
        for (std::size_t i = 0; i < frames; ++i) {
            if (outputDetector_.Analyze(outLeft[i] + outRight[i])) {
                outputPulse_.fire();
            }
            const float inputVoltage = inputPulse_.tick();
            const float outputVoltage = outputPulse_.tick();
            if (inputTransientCv != nullptr) inputTransientCv[i] = inputVoltage;
            if (outputTransientCv != nullptr) outputTransientCv[i] = outputVoltage;
        }
        const float leftEnvelope = channels_[0].TkeoEnvelope();
        const float rightEnvelope = channels_[1].TkeoEnvelope();
        inputEnvelope_ = normalizeEnvelope(
            leftEnvelope > rightEnvelope ? leftEnvelope : rightEnvelope);
        outputEnvelope_ = normalizeEnvelope(outputDetector_.Envelope());
        inputTransient_ = inputPulse_.active();
        outputTransient_ = outputPulse_.active();
    }

private:
    void clearFeedbackMemory() {
        for (auto& comb : feedbackCombs_) comb.Forget();
        for (auto& filter : feedbackFilters_) {
            filter.Init();
            filter.SetControls(feedbackTone_, 0.01f);
        }
        feedbackRunning_ = false;
    }

    // 2 ms, counted in frames because Sample blocks can be split very short.
    static constexpr float kStereoStep = 1.0f / 96.0f;

    static bool usesMidSide(StereoMode mode) { return mode >= kStereoMidSide; }

    // Linked/Locked and Mid/Side/Mono feed the recorders different signals.
    // Crossing between those pairs fades the wet out, then restarts the
    // recorders, which fade themselves in, so audio stored as left/right is
    // never decoded as mid/side. Other changes need no restart.
    // Returns the wet gain's step per frame.
    float updateStereoMode() {
        const bool restart = stereoModeSettled_ &&
            usesMidSide(requestedStereoMode_) != usesMidSide(stereoMode_);
        if (restart && wetGain_ > 0.0f) return -kStereoStep;
        if (restart) {
            for (auto& channel : channels_) {
                channel.SubmitRequest(capicola::Request::LIVE_EFFECT);
            }
            stereoAlign_.Init();
        }
        stereoMode_ = requestedStereoMode_;
        stereoAlign_.SetLock(stereoMode_ != kStereoLinked);
        if (restart || !stereoModeSettled_) {
            wetGain_ = 1.0f;
            sideGain_ = stereoMode_ == kStereoMono ? 0.0f : 1.0f;
        }
        stereoModeSettled_ = true;
        return kStereoStep;
    }

    void decodeStereo(float* left, float* right, std::size_t frames,
                      bool midSide, float wetStep) {
        const float sideStep = stereoMode_ == kStereoMono ? -kStereoStep : kStereoStep;
        if (midSide) {
            for (std::size_t i = 0; i < frames; ++i) {
                sideGain_ = clampUnit(sideGain_ + sideStep);
                const float mid = left[i], side = right[i] * sideGain_;
                left[i] = mid + side;
                right[i] = mid - side;
            }
        }
        if (wetStep > 0.0f && wetGain_ >= 1.0f) return;
        for (std::size_t i = 0; i < frames; ++i) {
            wetGain_ = clampUnit(wetGain_ + wetStep);
            left[i] *= wetGain_;
            right[i] *= wetGain_;
        }
    }

    static float clampUnit(float value) {
        return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
    }

    static float normalizeEnvelope(float envelope) {
        float normalized = envelope * 200.0f;
        if (normalized < 0.0f) normalized = 0.0f;
        if (normalized > 1.0f) normalized = 1.0f;
        return std::sqrt(normalized);
    }

    capicola::Shapers shapers_;
    bool shapersInitialized_ = false;
    // Recorders only reference their keyframe and captured-audio storage, so
    // both must live as long as they do.
    capicola::SparseLine<RingFrames> rings_[2];
    capicola::PcmRing history_[2];
    bool hasHistory_ = false;
    capicola::KeyframeRecorder<RingFrames> channels_[2];
    capicola::StereoAlign<RingFrames> stereoAlign_;
    capicola::StateVariable feedbackFilters_[2];
    capicola::AdaptiveComb feedbackCombs_[2];
    capicola::Detector outputDetector_;
    float feedback_[2][MaxBlockFrames];
    float injected_[2][MaxBlockFrames];
    float feedbackAmount_;
    float feedbackTone_;
    bool feedbackRunning_;
    float mix_;
    StereoMode requestedStereoMode_;
    StereoMode stereoMode_ = kStereoLinked;
    bool stereoModeSettled_;
    float wetGain_ = 1.0f;
    float sideGain_ = 1.0f;
    float inputEnvelope_;
    float outputEnvelope_;
    bool inputTransient_;
    bool outputTransient_;
    TransientPulse inputPulse_;
    TransientPulse outputPulse_;
    bool pendingManualSlice_;
};

} // namespace capicola_nt
