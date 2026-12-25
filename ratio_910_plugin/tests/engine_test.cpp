#include "../dsp/engine.h"

#include <cstdio>
#include <memory>

using namespace r910;
static int failures = 0;

static void check(bool ok, const char* what, double got) {
    std::printf("%s  %-56s %.5g\n", ok ? "ok  " : "FAIL", what, got);
    failures += !ok;
}

using Signal = std::vector<float>;

static std::unique_ptr<Engine> make(const Settings& s, double fs) {
    auto e = std::make_unique<Engine>();
    e->set(s);
    e->prepare(fs);
    return e;
}
static Signal run(const Settings& s, double fs, Signal x, size_t block = 64) {
    auto e = make(s, fs);
    for (size_t i = 0; i < x.size(); i += block) {
        float* p[] = {x.data() + i};
        e->process(p, 1, (int) std::min(x.size() - i, block));
    }
    return x;
}
static Signal sine(double fs, double f, double secs, double amp = 0.5) {
    Signal x((size_t) (fs * secs));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amp * std::sin(2 * kPi * f * (double) i / fs));
    return x;
}
static double magAt(const Signal& x, size_t from, double fs, double f) {
    double re = 0, im = 0, w = 0;
    const size_t n = x.size() - from;
    for (size_t i = 0; i < n; ++i) {
        const double h = 0.5 - 0.5 * std::cos(2 * kPi * (double) i / (double) n), p = 2 * kPi * f * (double) i / fs;
        re += h * x[from + i] * std::cos(p); im += h * x[from + i] * std::sin(p); w += h;
    }
    return 2 * std::hypot(re, im) / w;
}
static double rms(const Signal& x, double fs, double t0, double t1) {
    double s = 0;
    const auto a = (size_t) (t0 * fs), b = std::min(x.size(), (size_t) (t1 * fs));
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt(s / (double) (b - a));
}
static double db(double x) { return 20 * std::log10(x); }

// Delay by cross-correlating a noise burst with the output, in ms.
static double delayMs(const Settings& s, double fs) {
    Signal x((size_t) (fs * 0.3), 0.0f);
    std::uint32_t r = 7;
    double lp = 0;
    for (size_t i = 0; i < (size_t) (fs * 0.1); ++i) {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        lp += 0.2 * ((r / 2147483648.0 - 1.0) - lp);
        x[i] = (float) lp;
    }
    const auto y = run(s, fs, x);
    double best = 0; size_t at = 0;
    for (size_t d = 0; d < (size_t) (fs * 0.15); ++d) {
        double c = 0;
        for (size_t i = 0; i < (size_t) (fs * 0.1); ++i) c += (double) x[i] * y[i + d];
        if (c > best) { best = c; at = d; }
    }
    return (double) at / fs * 1000;
}

int main() {
    Settings base;
    base.drift = 0;
    auto dly = base;
    dly.delayOnly = true;
    const double step = hw::kDelayStep / hw::kSampleRate * 1000;

    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0}) {
        std::printf("-- %.0f Hz\n", fs);

        for (double f : {30.0, 100.0, 3000.0, 6000.0, 9000.0, 12000.0}) {
            const auto ref = magAt(run(dly, fs, sine(fs, 1000, 1, 0.3)), (size_t) (fs * 0.4), fs, 1000);
            const auto m = magAt(run(dly, fs, sine(fs, f, 1, 0.3)), (size_t) (fs * 0.4), fs, f);
            char name[64];
            std::snprintf(name, sizeof name, "response at %.0f Hz, re 1 kHz (dB); spec +/-1", f);
            check(std::abs(db(m / ref)) < 1.0, name, db(m / ref));
        }

        for (double r : {0.5, 0.75, 1.01, 1.5, 2.0}) {
            auto s = base;
            s.manualRatio = r;
            const auto y = run(s, fs, sine(fs, 1000, 1.5));
            double num = 0, den = 0;
            for (double f = 1000 * r - 150; f <= 1000 * r + 150; f += 1) {
                const double m = magAt(y, (size_t) (fs * 0.5), fs, f);
                num += f * m * m; den += m * m;
            }
            char name[64];
            std::snprintf(name, sizeof name, "ratio %.2f: 1 kHz comes out near (Hz)", r);
            check(std::abs(num / den - 1000 * r) < 35, name, num / den);
        }

        const double zero = delayMs(dly, fs);
        auto s = dly;
        s.delaySteps = 15;
        double d = delayMs(s, fs) - zero;
        check(std::abs(d - 15 * step) < 0.06, "all four buttons (ms), 114.67 on this clock", d);
        s = dly;
        s.delaySteps = 0; s.delay2Steps = 11; s.level2 = 3;
        d = delayMs(s, fs) - zero;
        check(std::abs(d - 11 * step) < 0.06, "output 2 maximum (ms), 84.09 on this clock", d);

        auto ring = [&](double fb) {
            auto q = dly;
            q.delaySteps = 4; q.feedback = fb;
            auto x = sine(fs, 500, 8);
            std::fill(x.begin() + (long) (fs * 0.05), x.end(), 0.0f);
            return run(q, fs, x);
        };
        const auto soft = ring(0.8), loud = ring(1.0);
        check(rms(soft, fs, 7, 8) < 1e-3, "feedback 0.8 decays (rms)", rms(soft, fs, 7, 8));
        const double sus = rms(loud, fs, 7, 8);
        check(sus > 0.1 && sus < 2.1, "feedback 1.0 sustains, bounded (rms)", sus);
        double dc = 0;
        for (size_t i = (size_t) (fs * 7); i < loud.size(); ++i) dc += loud[i];
        check(std::abs(dc / fs) < 0.02, "no DC build-up in the loop", std::abs(dc / fs));
    }

    const double fs = 48000;
    std::printf("-- splicing\n");
    {
        auto s = base;
        s.manualRatio = 2.0;
        auto e = make(s, fs);
        auto x = sine(fs, 300, 3);
        float* p[] = {x.data()};
        e->process(p, 1, (int) x.size());
        check(std::abs(e->splices() - 98) <= 2, "splices in 3 s at ratio 2 (one per 1024 words)", e->splices());
    }
    for (double r : {0.6, 0.94, 1.06, 1.7}) {
        // Both pointer jumps must fall where their output is faded out: no step in a low tone.
        auto s = base;
        s.manualRatio = r;
        const auto y = run(s, fs, sine(fs, 60, 4));
        double worst = 0;
        for (size_t i = (size_t) fs; i + 1 < y.size(); ++i) worst = std::max(worst, (double) std::abs(y[i + 1] - y[i]));
        const double slope = 0.5 * 2 * kPi * 60 * r / fs;
        char name[64];
        std::snprintf(name, sizeof name, "ratio %.2f: largest step / tone's own slope", r);
        check(worst / slope < 8, name, worst / slope);
    }
    {
        auto s = base;
        s.drift = 1.0;
        auto e = make(s, fs);
        auto x = sine(fs, 300, 20);
        float* p[] = {x.data()};
        e->process(p, 1, (int) x.size());
        check(e->splices() < 10, "drift at unity does not chatter (splices in 20 s)", e->splices());
    }

    std::printf("-- anti-feedback\n");
    for (double knob : {0.0, 0.5, 1.0}) {
        auto s = base;
        s.control = Control::AntiFeedback; s.antiFeedback = knob;
        auto e = make(s, fs);
        double lo = 9, hi = 0, prev = 1; int ups = 0;
        for (int i = 0; i < (int) fs * 11; ++i) {
            float v = 0; float* p[] = {&v};
            e->process(p, 1, 1);
            const double r = e->ratio();
            if (i > fs) { lo = std::min(lo, r); hi = std::max(hi, r); ups += prev < 1 && r >= 1; }
            prev = r;
        }
        std::printf("      knob %.1f: %+.2f / %+.2f cents at %.1f Hz, %d splices\n", knob,
                    1200 * std::log2(lo), 1200 * std::log2(hi), ups / 10.0, e->splices());
        check((knob == 0.0 || ups > 5) && ups < 5000 && e->splices() == 0, "oscillates about unity without splicing (Hz)", ups / 10.0);
    }

    std::printf("-- compander and converter\n");
    {
        const auto tone = [&](double a) { return magAt(run(dly, fs, sine(fs, 1000, 2, a)), (size_t) fs, fs, 1000) / a; };
        const double tr = db(tone(0.5) / tone(0.005));
        check(std::abs(tr) < 0.5, "level tracking over 40 dB (dB)", tr);
        const double quiet = db(tone(0.5) / tone(3.16e-5));
        check(std::abs(quiet) < 3, "level error at -90 dBFS (dB)", quiet);
        const auto y = run(dly, fs, sine(fs, 1000, 2, 0.5));
        const double f1 = magAt(y, (size_t) fs, fs, 1000);
        double h = 0;
        for (int k = 2; k < 10; ++k) h += std::pow(magAt(y, (size_t) fs, fs, 1000.0 * k), 2);
        check(std::sqrt(h) / f1 < 0.01, "harmonic distortion at 1 kHz (ratio); spec 0.002", std::sqrt(h) / f1);
    }

    std::printf("-- behaviour\n");
    {
        auto s = base;
        s.manualRatio = 1.3; s.feedback = 0.7; s.drift = 1;
        const auto x = sine(fs, 440, 1);
        check(run(s, fs, x, 1) == run(s, fs, x, 479), "output independent of block size", 1);
        s.mix = 0;
        const auto y = run(s, fs, x);
        const auto lat = (size_t) make(s, fs)->latency();
        double worst = 0;
        for (size_t i = lat; i < x.size(); ++i) worst = std::max(worst, (double) std::abs(y[i] - x[i - lat]));
        check(worst < 1e-6, "mix 0 is the input, delayed by latency()", (double) lat);
    }
    {
        auto s = base;
        s.control = Control::Envelope; s.manualRatio = 1.5; s.sensitivity = 4;
        auto e = make(s, fs);
        Signal quiet(48000, 0.0f);
        float* q[] = {quiet.data()};
        e->process(q, 1, 48000);
        check(std::abs(e->ratio() - 1.0) < 1e-6, "envelope: silence sits at unity", e->ratio());
        auto x = sine(fs, 440, 1);
        float* p[] = {x.data()};
        e->process(p, 1, 48000);
        check(std::abs(e->ratio() - 1.5) < 0.01, "envelope: signal reaches the manual ratio", e->ratio());
        s.control = Control::Keyboard; s.keySemitones = 7;
        check(std::abs(make(s, fs)->ratio() - std::exp2(7 / 12.0)) < 1e-6, "keyboard: G above centre C", make(s, fs)->ratio());
    }
    {
        auto e = make(base, fs);
        std::uint32_t r = 1;
        auto rnd = [&] { r = r * 1664525u + 1013904223u; return (r >> 8) / 16777216.0; };
        double worst = 0;
        Signal l(97), rr(97);
        for (int b = 0; b < 5000; ++b) {
            Settings s;
            s.control = (Control) (int) (rnd() * 4); s.manualRatio = std::exp2(rnd() * 2 - 1);
            s.antiFeedback = rnd(); s.keySemitones = rnd() * 24 - 12; s.inputGain = rnd() * 8;
            s.feedback = rnd(); s.delayOnly = rnd() > 0.5; s.delaySteps = (int) (rnd() * 16);
            s.delay2Steps = (int) (rnd() * 12); s.level2 = rnd(); s.mix = rnd(); s.drift = rnd();
            e->set(s);
            for (size_t i = 0; i < l.size(); ++i) { l[i] = (float) (rnd() * 2 - 1); rr[i] = (float) (rnd() * 2 - 1); }
            float* p[] = {l.data(), rr.data()};
            e->process(p, 2, (int) l.size());
            for (const auto* c : {&l, &rr})
                for (float v : *c) worst = std::isfinite(v) ? std::max(worst, (double) std::abs(v)) : 1e9;
        }
        check(worst < 12, "random settings stay finite and bounded (peak)", worst);
    }
    std::printf("%d failure(s)\n", failures);
    return failures != 0;
}
