// Pitch shifter / delay core. No framework dependencies; no allocation after prepare().
//
// The analogue parts run oversampled at the host clock. The converter, memory and pointer
// logic run on the unit's own write clock and variable read clock, so aliasing, zero-order-hold
// images and splice timing follow the hardware rather than the host sample rate.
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
    double attackSeconds = 0.01;    // the envelope mode is not on the original hardware
    double releaseSeconds = 0.2;
    double sensitivity = 1.0;       // linear gain into the follower
    double inputGain = 1.0;         // linear
    double feedback = 0.0;          // 0..1 knob position
    bool   delayOnly = false;
    int    delaySteps = 0;          // 0..15, bits are the 7.5 / 15 / 30 / 60 buttons
    int    delay2Steps = 0;         // 0..11
    double level2 = 0.0;            // linear
    double mix = 1.0;               // 0..1
    double drift = 0.5;             // 0..1
};

class Biquad {
public:
    void lowpass(double fs, double f, double q) {
        const double w = 2.0 * kPi * std::min(f, 0.45 * fs) / fs, c = std::cos(w);
        const double a = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + a);
        b0_ = b2_ = 0.5 * (1.0 - c) * n; b1_ = (1.0 - c) * n;
        a1_ = -2.0 * c * n; a2_ = (1.0 - a) * n;
    }
    void reset() { z1_ = z2_ = 0.0; }
    double process(double x) {
        const double y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }

private:
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0, z1_ = 0, z2_ = 0;
};

class OnePole {
public:
    void prepare(double fs, double f) {
        const double k = std::tan(kPi * std::min(f, 0.45 * fs) / fs);
        g_ = k / (1.0 + k);
    }
    void reset() { z_ = 0.0; }
    double lowpass(double x) {
        const double v = (x - z_) * g_, y = v + z_;
        z_ = y + v;
        return y;
    }
    double highpass(double x) { return x - lowpass(x); }

private:
    double g_ = 1, z_ = 0;
};

// RMS-detecting 2:1 compressor and its mirror-image expander.
class Compander {
public:
    void prepare(double fs) { k_ = 1.0 - std::exp(-1.0 / (hw::kDetectorSeconds * fs)); }
    void reset() { ms_ = 0.0; }
    double compress(double x) {
        const double y = std::clamp(x * hw::kUnityRms / rms(), -hw::kCompressorRail, hw::kCompressorRail);
        ms_ += k_ * (y * y - ms_);             // senses its own output, as the module does
        return y;
    }
    double expand(double x) {
        const double y = x * rms() / hw::kUnityRms;
        ms_ += k_ * (x * x - ms_);
        return y;
    }

private:
    double rms() const { return std::sqrt(ms_ + hw::kDetectorFloor * hw::kDetectorFloor); }
    double k_ = 1, ms_ = 0;
};

// Sample-and-hold output with a two-point band-limited step, at sub-sample timing.
class Hold {
public:
    void reset() { value_ = out_ = 0.0; }
    // `late` is the fraction of a tick elapsed since the edge. Output is one tick behind.
    void step(double v, double late) {
        const double h = v - value_, t = late, u = 1.0 - late;
        out_ += 0.5 * h * t * t;               // spill into the tick before the edge
        next_ = -0.5 * h * u * u;
        value_ = v;
    }
    double tick() {
        const double y = out_;
        out_ = value_ + next_;
        next_ = 0.0;
        return y;
    }

private:
    double value_ = 0, out_ = 0, next_ = 0;
};

// Linear-phase FIR used both to interpolate and to decimate.
class Resampler {
public:
    static constexpr int kSpan = 24;           // host samples
    void prepare(int factor) {
        factor_ = factor;
        const int n = kSpan * factor;
        h_.assign((size_t) n + 1, 0.0);
        double sum = 0;
        for (int i = 0; i <= n; ++i) {
            const double x = (double) (i - n / 2) / factor, u = 2.0 * i / n - 1.0;
            const double sinc = i == n / 2 ? 1.0 : std::sin(kPi * x) / (kPi * x);
            h_[(size_t) i] = sinc * (0.42 + 0.5 * std::cos(kPi * u) + 0.08 * std::cos(2 * kPi * u));
            sum += h_[(size_t) i];
        }
        for (auto& v : h_) v /= sum;
        up_.assign(kSpan + 1, 0.0);
        down_.assign((size_t) n + 1, 0.0);
        reset();
    }
    void reset() {
        std::fill(up_.begin(), up_.end(), 0.0);
        std::fill(down_.begin(), down_.end(), 0.0);
        upPos_ = downPos_ = 0;
    }
    void push(double x) { upPos_ = upPos_ == 0 ? up_.size() - 1 : upPos_ - 1; up_[upPos_] = x; }
    double up(int phase) const {
        if (factor_ == 1) return up_[upPos_];
        double y = 0;
        size_t p = upPos_;
        for (size_t i = (size_t) phase; i < h_.size(); i += (size_t) factor_) {
            y += h_[i] * up_[p];
            if (++p == up_.size()) p = 0;
        }
        return y * factor_;
    }
    void pushDown(double x) { downPos_ = downPos_ == 0 ? down_.size() - 1 : downPos_ - 1; down_[downPos_] = x; }
    double down() const {
        if (factor_ == 1) return down_[downPos_];
        double y = 0;
        size_t p = downPos_;
        for (double h : h_) { y += h * down_[p]; if (++p == down_.size()) p = 0; }
        return y;
    }

private:
    std::vector<double> h_, up_, down_;
    int factor_ = 1;
    size_t upPos_ = 0, downPos_ = 0;
};

// One set of clocks and pointers driving up to two audio paths, so stereo stays phase-locked.
class Engine {
public:
    static constexpr int kMaxChannels = 2;

    void prepare(double fs) {
        fs_ = fs;
        factor_ = 1;
        while (fs * factor_ < 176000.0) factor_ *= 2;
        const double os = fs * factor_;
        writeStep_ = hw::kSampleRate / os;
        for (auto& c : ch_) {
            c.resampler.prepare(factor_);
            c.ac.prepare(os, hw::kAcCouplingHz);
            c.in1.lowpass(os, hw::kInput1Hz, hw::kInput1Q);
            c.in2.lowpass(os, hw::kInput2Hz, hw::kInput2Q);
            c.compressor.prepare(os);
            for (auto* o : {&c.main, &c.second}) {
                o->filter.lowpass(os, hw::kOutputHz, hw::kOutputQ);
                o->amp.prepare(os, hw::kOutputAmpHz);
                o->expander.prepare(os);
            }
        }
        dry_.assign((size_t) (kMaxChannels * (latency() + 1)), 0.0f);
        driftLen_ = std::max(1, (int) (hw::kDriftSegmentMs * 0.001 * fs));
        smooth_ = coeff(0.005);
        set(settings_);
        reset();
    }

    void reset() {
        for (auto& c : ch_) {
            c.resampler.reset(); c.ac.reset(); c.in1.reset(); c.in2.reset(); c.compressor.reset();
            for (auto* o : {&c.main, &c.second}) {
                o->hold.reset(); o->filter.reset(); o->amp.reset(); o->expander.reset();
            }
            c.memory.fill(0.0f);
            c.replica.fill(0.0f);
            c.fb = c.last = 0.0;
        }
        std::fill(dry_.begin(), dry_.end(), 0.0f);
        dryPos_ = 0;
        writePhase_ = readPhase_ = 0.0;
        write_ = 0;
        replicaPos_ = pending_ = 0;
        pointer_ = hw::kPage / 2;
        fade_ = hw::kFadeCounts;
        splices_ = 0;
        env_ = servo_ = sensor_ = 0.0;
        chop_ = false;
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
        // Selecting anti-feedback presets the pointer's top bits, away from a splice (AFST).
        if (s.control == Control::AntiFeedback && settings_.control != Control::AntiFeedback) {
            pointer_ = hw::kPage / 2 + pointer_ % (hw::kPage / 4);
            servo_ = sensor_ = 0.0;
        }
        settings_ = s;
        settings_.manualRatio = std::clamp(s.manualRatio, hw::kMinRatio, hw::kMaxRatio);
        settings_.keySemitones = std::clamp(s.keySemitones, -12.0, 12.0);
        settings_.delaySteps = std::clamp(s.delaySteps, 0, hw::kMaxDelaySteps);
        settings_.delay2Steps = std::clamp(s.delay2Steps, 0, hw::kMaxDelay2Steps);
        glide_ = coeff(s.glideSeconds);
        attack_ = coeff(s.attackSeconds);
        release_ = coeff(s.releaseSeconds);
    }

    // Delay of the whole engine, dry path included, in host samples.
    int latency() const { return factor_ == 1 ? 0 : Resampler::kSpan; }

    // In place. `channels` is 1 or 2.
    void process(float* const* audio, int channels, int samples) {
        channels = std::min(channels, kMaxChannels);
        for (int n = 0; n < samples; ++n) {
            double level = 0.0;
            for (int c = 0; c < channels; ++c) {
                level = std::max(level, std::abs((double) audio[c][n]));
                ch_[(size_t) c].resampler.push(audio[c][n]);
            }
            updateControl(level);
            for (int p = 0; p < factor_; ++p) tick(channels, p);

            for (int c = 0; c < channels; ++c) {
                const size_t base = (size_t) (c * (latency() + 1));
                dry_[base + (size_t) dryPos_] = audio[c][n];
                const int old = dryPos_ == latency() ? 0 : dryPos_ + 1;
                const double wet = ch_[(size_t) c].resampler.down();
                audio[c][n] = (float) (dry_[base + (size_t) old] * (1.0 - mix_) + wet * mix_);
            }
            dryPos_ = dryPos_ == latency() ? 0 : dryPos_ + 1;
        }
    }

    double ratio() const { return settings_.delayOnly ? 1.0 : ratio_; }
    int splices() const { return splices_; }
    bool takeLimit() { const bool l = limit_; limit_ = false; return l; }

private:
    static constexpr std::uint32_t kMemoryMask = 4 * hw::kPage - 1;

    struct Output {
        Hold hold;
        Biquad filter;
        OnePole amp;
        Compander expander;
        double tick() { return amp.lowpass(expander.expand(filter.process(hold.tick()))); }
    };
    struct Channel {
        Resampler resampler;
        OnePole ac;
        Compander compressor;
        Biquad in1, in2;
        std::array<float, 4 * hw::kPage> memory{};
        std::array<float, hw::kReplicaWords> replica{};
        Output main, second;
        double fb = 0, last = 0;
    };

    double coeff(double seconds) const { return seconds <= 0.0 ? 1.0 : 1.0 - std::exp(-1.0 / (seconds * fs_)); }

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

        if (settings_.control == Control::AntiFeedback) {
            const double size = hw::kServoOffsetMin
                + settings_.antiFeedback * (hw::kServoOffsetMax - hw::kServoOffsetMin);
            sensor_ += (servo_ - sensor_) / (hw::kServoSensorSeconds * fs_);
            servo_ += hw::kServoGain / fs_ * ((chop_ ? -size : size) - sensor_);
            ratio_ = std::exp2(octave_) + servo_;
            return;
        }

        // The other modes run from a free-running VCO, which wanders against the write clock.
        if (++driftPos_ >= driftLen_) {
            driftPos_ = 0;
            driftFrom_ = driftTo_;
            rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
            driftTo_ = rng_ / 2147483648.0 - 1.0;
        }
        const double t = (double) driftPos_ / driftLen_;
        ratio_ = std::exp2(octave_)
            * (1.0 + (driftFrom_ + t * (driftTo_ - driftFrom_)) * hw::kVcoDrift * settings_.drift);
    }

    void movePointer(int by) {
        const int next = pointer_ + by, nibble = hw::kAntiFeedbackNibble;
        if (by < 0 && pointer_ % nibble == 0) chop_ = true;           // borrow: we were sharp
        if (by > 0 && next % nibble == 0) chop_ = false;              // carry: we were flat
        pointer_ = (next + hw::kPage) % hw::kPage;
        if (pointer_ != next) {
            ++splices_;
            if (fade_ >= hw::kFadeCounts) fade_ = 0;                  // ignored while running
        }
    }

    void tick(int channels, int phase) {
        // Write clock: convert, store, and refresh output 2 (and output 1 when delaying).
        writePhase_ += writeStep_;
        const bool writing = writePhase_ >= 1.0;
        if (writing) {
            writePhase_ -= 1.0;
            ++write_;
        }
        const double writeLate = writePhase_ / writeStep_;

        // Read clock. The pointer only counts the difference between the two clocks.
        bool reading = false;
        double readLate = 0.0;
        std::uint32_t newest = write_;
        if (!settings_.delayOnly) {
            const double step = writeStep_ * ratio_;
            readPhase_ += step;
            if (readPhase_ >= 1.0) {
                readPhase_ -= 1.0;
                readLate = std::min(1.0, readPhase_ / step);
                reading = true;
                // If both clocks tick at once, sub-tick timing decides which came first.
                const int after = writing && readLate > writeLate ? 1 : 0;
                pending_ += (writing ? 1 : 0) - after;
                if (pending_ != 1) movePointer(pending_ - 1);
                pending_ = after;
                newest = write_ - (std::uint32_t) after;
                if (fade_ < hw::kFadeCounts) ++fade_;
                replicaPos_ = (replicaPos_ + 1) % hw::kReplicaWords;
            } else if (writing) {
                ++pending_;
            }
        } else {
            pending_ = 0;
        }
        const double gainA = 1.0 - std::abs(1.0 - 2.0 * fade_ / hw::kFadeCounts);
        const auto extra = (std::uint32_t) (((settings_.delaySteps >> 2) & 3) == 3 ? 2 * hw::kPage
                         : ((settings_.delaySteps >> 2) & 3) != 0 ? hw::kPage : 0);

        for (int i = 0; i < channels; ++i) {
            auto& c = ch_[(size_t) i];
            const double x = c.resampler.up(phase) * inGain_ + c.fb * fbGain_;
            const double v = c.in2.process(c.in1.process(c.compressor.compress(c.ac.highpass(x))));
            if (writing) {
                c.memory[write_ & kMemoryMask] = convert(v + (c.last - v) * writeLate);
                c.second.hold.step(c.memory[(write_ - (std::uint32_t) (settings_.delay2Steps * hw::kDelayStep)) & kMemoryMask], writeLate);
                if (settings_.delayOnly)
                    c.main.hold.step(c.memory[(write_ - (std::uint32_t) (settings_.delaySteps * hw::kDelayStep)) & kMemoryMask], writeLate);
            }
            c.last = v;

            if (reading) {
                const float a = c.memory[(newest - (std::uint32_t) pointer_ - extra) & kMemoryMask];
                const float b = c.replica[(size_t) replicaPos_];
                c.replica[(size_t) replicaPos_] = a;
                c.main.hold.step(b + gainA * (a - b), readLate);
            }
            const double y = c.main.tick();
            c.fb = y;                                                 // output 2 never feeds back
            c.resampler.pushDown(y + c.second.tick() * level2_);
        }
    }

    float convert(double x) {
        constexpr double half = double(1 << (hw::kConverterBits - 1));
        const double code = std::floor(x * half + 0.5);
        if (code > half - 1 || code < -half) limit_ = true;
        return (float) (std::clamp(code, -half, half - 1) / half);
    }

    Settings settings_;
    std::array<Channel, kMaxChannels> ch_;
    std::vector<float> dry_;
    int dryPos_ = 0;
    double fs_ = 48000, writeStep_ = 0.1, writePhase_ = 0, readPhase_ = 0;
    int factor_ = 1;
    std::uint32_t write_ = 0;
    int pointer_ = 0, pending_ = 0, replicaPos_ = 0, fade_ = hw::kFadeCounts, splices_ = 0;
    double smooth_ = 1, glide_ = 1, attack_ = 1, release_ = 1;
    double inGain_ = 1, fbGain_ = 0, level2_ = 0, mix_ = 1;
    double octave_ = 0, ratio_ = 1, key_ = 0, env_ = 0;
    double servo_ = 0, sensor_ = 0;
    bool chop_ = false, limit_ = false;
    double driftFrom_ = 0, driftTo_ = 0;
    int driftPos_ = 0, driftLen_ = 1;
    std::uint32_t rng_ = 0x9E3779B9u;
};

} // namespace r910
