// Pitch shifter / delay core. No framework dependencies; no allocation after prepare().
#pragma once

#include "hardware.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace r910 {

inline constexpr double kPi = 3.14159265358979323846;

enum class Control { Manual, AntiFeedback, Keyboard, Envelope };

struct Settings {
    Control control = Control::Manual;
    double manualRatio = 1.0;
    double antiFeedback = 0.0;      // 0..1
    double keySemitones = 0.0;      // -12..12, from centre C
    double glideSeconds = 0.0;
    double attackSeconds = 0.01;
    double releaseSeconds = 0.2;
    double sensitivity = 1.0;       // linear gain into the follower
    double inputGain = 1.0;         // linear
    double feedback = 0.0;          // 0..1 knob position
    bool   delayOnly = false;
    int    delaySteps = 0;          // 0..15, bits are the 7.5 / 15 / 30 / 60 buttons
    int    delay2Steps = 0;         // 0..15
    double level2 = 0.0;            // linear
    double mix = 1.0;               // 0..1
    double drift = 0.5;             // 0..1
};

class Biquad {
public:
    void lowpass(double fs, double f, double q) {
        const double w = 2.0 * kPi * f / fs, c = std::cos(w), a = std::sin(w) / (2.0 * q);
        set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a);
    }
    void highpass(double fs, double f, double q) {
        const double w = 2.0 * kPi * f / fs, c = std::cos(w), a = std::sin(w) / (2.0 * q);
        set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a);
    }
    void reset() { z1_ = z2_ = 0.0; }
    double process(double x) {
        const double y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }

private:
    void set(double b0, double b1, double b2, double a0, double a1, double a2) {
        b0_ = b0 / a0; b1_ = b1 / a0; b2_ = b2 / a0; a1_ = a1 / a0; a2_ = a2 / a0;
    }
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0, z1_ = 0, z2_ = 0;
};

// Sixth-order Butterworth, standing in for the analogue anti-alias/reconstruction filters.
class BandLimiter {
public:
    void prepare(double fs) {
        const double f = std::min(hw::kBandwidthHz, 0.45 * fs);
        constexpr double q[] = {0.51763809, 0.70710678, 1.93185165};
        for (int i = 0; i < 3; ++i) s_[(size_t) i].lowpass(fs, f, q[i]);
    }
    void reset() { for (auto& s : s_) s.reset(); }
    double process(double x) { for (auto& s : s_) x = s.process(x); return x; }

private:
    std::array<Biquad, 3> s_;
};

// The delay memory, read at a fractional delay through a 16-tap windowed sinc.
class Memory {
public:
    static constexpr int kTaps = 16, kPhases = 512;
    static constexpr double kMinDelay = kTaps / 2;   // samples

    void prepare(int maxDelaySamples) {
        size_t n = 1;
        while (n < (size_t) maxDelaySamples + kTaps + 2) n <<= 1;
        data_.assign(n, 0.0f);
        mask_ = n - 1;
        for (int p = 0; p <= kPhases; ++p) {
            double sum = 0.0;
            std::array<double, kTaps> h{};
            for (int t = 0; t < kTaps; ++t) {
                const double x = (t - (kTaps / 2 - 1)) - (double) p / kPhases;
                const double sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(kPi * x) / (kPi * x);
                const double u = x / (kTaps / 2);
                const double win = std::abs(u) >= 1.0 ? 0.0
                    : 0.42 + 0.5 * std::cos(kPi * u) + 0.08 * std::cos(2 * kPi * u);
                h[(size_t) t] = sinc * win;
                sum += h[(size_t) t];
            }
            for (int t = 0; t < kTaps; ++t) table_[(size_t) p][(size_t) t] = (float) (h[(size_t) t] / sum);
        }
    }
    void reset() { std::fill(data_.begin(), data_.end(), 0.0f); pos_ = 0; }
    void write(double x) { pos_ = (pos_ + 1) & mask_; data_[pos_] = (float) x; }

    double read(double delay) const {
        const double whole = std::floor(delay);
        const double phase = (delay - whole) * kPhases;
        const auto p = (size_t) phase;
        const float f = (float) (phase - (double) p);
        const auto& a = table_[p];
        const auto& b = table_[p + 1 > kPhases ? (size_t) kPhases : p + 1];
        const size_t start = pos_ - (size_t) whole + (size_t) (kTaps / 2 - 1);
        float y = 0.0f;
        for (size_t t = 0; t < kTaps; ++t)
            y += data_[(start - t) & mask_] * (a[t] + f * (b[t] - a[t]));
        return y;
    }

private:
    std::vector<float> data_;
    size_t mask_ = 0, pos_ = 0;
    std::array<std::array<float, kTaps>, kPhases + 1> table_{};
};

// A read pointer. Jumps are covered by a short fade from the old position.
class Reader {
public:
    void prepare(double fs) { fadeStep_ = 1.0 / std::max(1.0, hw::kSpliceFadeMs * 0.001 * fs); }
    void reset(double delay) { cur_ = old_ = delay; fade_ = 1.0; }
    bool fading() const { return fade_ < 1.0; }
    double delay() const { return cur_; }
    void jumpTo(double delay) { old_ = cur_; cur_ = delay; fade_ = 0.0; }

    // Reading at `ratio` times the write rate shortens the delay by ratio - 1 per sample.
    void advance(double ratio, double maxDelay) {
        cur_ = std::clamp(cur_ - (ratio - 1.0), Memory::kMinDelay, maxDelay);
        old_ = std::clamp(old_ - (ratio - 1.0), Memory::kMinDelay, maxDelay);
        if (fading()) fade_ = std::min(1.0, fade_ + fadeStep_);
    }
    double read(const Memory& m) const {
        const double y = m.read(cur_);
        return fading() ? y * fade_ + m.read(old_) * (1.0 - fade_) : y;
    }

private:
    double cur_ = Memory::kMinDelay, old_ = Memory::kMinDelay, fade_ = 1.0, fadeStep_ = 1.0;
};

// One control section driving up to two identical audio paths, so stereo stays phase-locked.
class Engine {
public:
    static constexpr int kMaxChannels = 2;

    void prepare(double fs) {
        fs_ = fs;
        maxDelay_ = 0.2 * fs;
        // Room for the outgoing pointer to keep moving while a splice fades at the top ratio.
        guard_ = Memory::kMinDelay + 1.25 * hw::kSpliceFadeMs * 0.001 * fs;
        splice_ = hw::kSpliceMs * 0.001 * fs;
        window_ = splice_ + hw::kSpliceMarginMs * 0.001 * fs;
        driftLen_ = std::max(1, (int) (hw::kDriftSegmentMs * 0.001 * fs));
        smooth_ = coeff(0.005);
        for (auto& c : ch_) {
            c.memory.prepare((int) std::ceil(maxDelay_));
            c.in.prepare(fs);
            c.out.prepare(fs);
            c.out2.prepare(fs);
            c.ac.highpass(fs, hw::kAcCouplingHz, 0.70710678);
        }
        main_.prepare(fs);
        second_.prepare(fs);
        set(settings_);
        reset();
    }

    void reset() {
        for (auto& c : ch_) {
            c.memory.reset(); c.in.reset(); c.out.reset(); c.out2.reset(); c.ac.reset();
            c.fb = 0.0;
        }
        main_.reset(settings_.delayOnly ? stepsToSamples(settings_.delaySteps) : guard_ + pitchDelay());
        second_.reset(stepsToSamples(settings_.delay2Steps));
        lfo_ = env_ = 0.0;
        driftFrom_ = driftTo_ = 0.0;
        driftPos_ = 0;
        rng_ = 0x9E3779B9u;
        key_ = settings_.keySemitones;
        octave_ = targetOctave();
        ratio_ = std::exp2(octave_);
        inGain_ = settings_.inputGain;
        fbGain_ = settings_.feedback * hw::kMaxFeedbackGain;
        level2_ = settings_.level2;
        mix_ = settings_.mix;
    }

    void set(const Settings& s) {
        settings_ = s;
        settings_.manualRatio = std::clamp(s.manualRatio, hw::kMinRatio, hw::kMaxRatio);
        settings_.keySemitones = std::clamp(s.keySemitones, -12.0, 12.0);
        settings_.delaySteps = std::clamp(s.delaySteps, 0, hw::kMaxDelaySteps);
        settings_.delay2Steps = std::clamp(s.delay2Steps, 0, hw::kMaxDelaySteps);
        glide_ = coeff(s.glideSeconds);
        attack_ = coeff(s.attackSeconds);
        release_ = coeff(s.releaseSeconds);
    }

    // In place. `channels` is 1 or 2.
    void process(float* const* audio, int channels, int samples) {
        channels = std::min(channels, kMaxChannels);
        for (int n = 0; n < samples; ++n) {
            double level = 0.0;
            for (int c = 0; c < channels; ++c)
                level = std::max(level, std::abs((double) audio[c][n]));
            updateControl(level);
            movePointers();

            for (int c = 0; c < channels; ++c) {
                auto& s = ch_[(size_t) c];
                const double dry = audio[c][n];
                const double x = dry * inGain_ + s.fb * fbGain_;
                peak_ = std::max(peak_, std::abs(x));
                s.memory.write(quantise(s.in.process(s.ac.process(softClip(x)))));

                const double wet = s.out.process(main_.read(s.memory));
                const double wet2 = s.out2.process(second_.read(s.memory));
                s.fb = wet;                                // output 2 never feeds back
                audio[c][n] = (float) (dry * (1.0 - mix_) + (wet + wet2 * level2_) * mix_);
            }
        }
    }

    double ratio() const { return settings_.delayOnly ? 1.0 : ratio_; }
    int splices() const { return splices_; }
    double takePeak() { const double p = peak_; peak_ = 0.0; return p; }

private:
    struct Channel {
        Memory memory;
        BandLimiter in, out, out2;
        Biquad ac;
        double fb = 0.0;
    };

    double coeff(double seconds) const { return seconds <= 0.0 ? 1.0 : 1.0 - std::exp(-1.0 / (seconds * fs_)); }

    double stepsToSamples(int steps) const {
        return std::max(Memory::kMinDelay, steps * hw::kDelayStepMs * 0.001 * fs_);
    }
    double pitchDelay() const {
        const int buttons = ((settings_.delaySteps >> 2) & 1) + ((settings_.delaySteps >> 3) & 1);
        return buttons * hw::kPitchModeDelayMs * 0.001 * fs_;
    }

    double targetOctave() const {
        switch (settings_.control) {
            case Control::Manual:       return std::log2(settings_.manualRatio);
            case Control::Keyboard:     return key_ / 12.0;
            case Control::Envelope:     return std::log2(settings_.manualRatio) * std::min(1.0, env_);
            case Control::AntiFeedback: break;
        }
        return 0.0;
    }

    void updateControl(double level) {
        inGain_ += smooth_ * (settings_.inputGain - inGain_);
        fbGain_ += smooth_ * (settings_.feedback * hw::kMaxFeedbackGain - fbGain_);
        level2_ += smooth_ * (settings_.level2 - level2_);
        mix_ += smooth_ * (settings_.mix - mix_);

        level *= settings_.sensitivity;
        env_ += (level > env_ ? attack_ : release_) * (level - env_);
        key_ += glide_ * (settings_.keySemitones - key_);
        octave_ += smooth_ * (targetOctave() - octave_);

        lfo_ += hw::kAntiFeedbackHz / fs_;
        if (lfo_ >= 1.0) lfo_ -= 1.0;
        double mod = 0.0;
        if (settings_.control == Control::AntiFeedback) {
            const double p = lfo_ + 0.25 - std::floor(lfo_ + 0.25);
            mod = (1.0 - 4.0 * std::abs(p - 0.5)) * hw::kAntiFeedbackDepth * settings_.antiFeedback;
        }

        if (++driftPos_ >= driftLen_) {
            driftPos_ = 0;
            driftFrom_ = driftTo_;
            rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
            driftTo_ = rng_ / 2147483648.0 - 1.0;
        }
        const double t = (double) driftPos_ / driftLen_;
        const double drift = (driftFrom_ + t * (driftTo_ - driftFrom_)) * hw::kDriftDepth * settings_.drift;

        ratio_ = std::exp2(octave_) * (1.0 + mod + drift);
    }

    void movePointers() {
        if (settings_.delayOnly) {
            main_.advance(1.0, maxDelay_);
            const double want = stepsToSamples(settings_.delaySteps);
            if (!main_.fading() && main_.delay() != want) main_.jumpTo(want);
        } else {
            main_.advance(ratio_, maxDelay_);
            const double lo = guard_ + pitchDelay(), hi = lo + window_, d = main_.delay();
            if (!main_.fading() && (d < lo || d > hi)) {
                const double jump = d < lo ? std::ceil((lo - d) / splice_) : -std::ceil((d - hi) / splice_);
                main_.jumpTo(d + jump * splice_);
                ++splices_;
            }
        }
        second_.advance(1.0, maxDelay_);
        const double want2 = stepsToSamples(settings_.delay2Steps);
        if (!second_.fading() && second_.delay() != want2) second_.jumpTo(want2);
    }

    static double softClip(double x) {
        constexpr double knee = 0.9;
        const double a = std::abs(x);
        return a <= knee ? x : std::copysign(knee + (1 - knee) * std::tanh((a - knee) / (1 - knee)), x);
    }
    static double quantise(double x) {
        constexpr double steps = double(1 << (hw::kConverterBits - 1));
        return std::clamp(std::nearbyint(x * steps), -steps, steps - 1) / steps;
    }

    Settings settings_;
    std::array<Channel, kMaxChannels> ch_;
    Reader main_, second_;
    double fs_ = 48000, maxDelay_ = 0, guard_ = 0, splice_ = 1, window_ = 1;
    double smooth_ = 1, glide_ = 1, attack_ = 1, release_ = 1;
    double inGain_ = 1, fbGain_ = 0, level2_ = 0, mix_ = 1;
    double octave_ = 0, ratio_ = 1, key_ = 0, env_ = 0, lfo_ = 0, peak_ = 0;
    double driftFrom_ = 0, driftTo_ = 0;
    int driftPos_ = 0, driftLen_ = 1, splices_ = 0;
    std::uint32_t rng_ = 0x9E3779B9u;
};

} // namespace r910
