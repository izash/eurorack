#include "../dsp/engine.h"

#include <cstdio>
#include <memory>

using namespace r910;
static int failures = 0;

static void check(bool ok, const char* what, double got) {
    std::printf("%s  %-52s %.5g\n", ok ? "ok  " : "FAIL", what, got);
    failures += !ok;
}

static std::vector<float> run(const Settings& s, double fs, std::vector<float> x, int block = 64) {
    auto e = std::make_unique<Engine>();
    e->set(s);
    e->prepare(fs);
    for (size_t i = 0; i < x.size(); i += (size_t) block) {
        float* p[] = {x.data() + i};
        e->process(p, 1, (int) std::min(x.size() - i, (size_t) block));
    }
    return x;
}
static std::vector<float> sine(double fs, double f, double secs, double amp = 0.5) {
    std::vector<float> x((size_t) (fs * secs));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amp * std::sin(2 * kPi * f * (double) i / fs));
    return x;
}
static double magAt(const std::vector<float>& x, size_t from, double fs, double f) {
    double re = 0, im = 0, w = 0;
    const size_t n = x.size() - from;
    for (size_t i = 0; i < n; ++i) {
        const double h = 0.5 - 0.5 * std::cos(2 * kPi * (double) i / (double) n), p = 2 * kPi * f * (double) i / fs;
        re += h * x[from + i] * std::cos(p); im += h * x[from + i] * std::sin(p); w += h;
    }
    return 2 * std::hypot(re, im) / w;
}
static double rms(const std::vector<float>& x, size_t a, size_t b) {
    double s = 0;
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt(s / (double) (b - a));
}
static size_t argmax(const std::vector<float>& x) {
    size_t m = 0;
    for (size_t i = 0; i < x.size(); ++i) if (std::abs(x[i]) > std::abs(x[m])) m = i;
    return m;
}

int main() {
    Settings base;
    base.drift = 0;

    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0}) {
        std::printf("-- %.0f Hz\n", fs);

        // Shifted tones carry splice sidebands at multiples of (r-1)/30 ms, so test that the
        // energy sits around the target: take the centroid over a band about it.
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
            std::snprintf(name, sizeof name, "ratio %.2f: 1 kHz comes out at (Hz)", r);
            check(std::abs(num / den - 1000 * r) < 17, name, num / den);
        }

        // Delay accuracy, relative to the fixed filter latency measured at one step.
        auto impulse = [&](int steps, int steps2, double level2) {
            auto s = base;
            s.delayOnly = true; s.delaySteps = steps; s.delay2Steps = steps2; s.level2 = level2;
            std::vector<float> x((size_t) (fs * 0.2), 0.0f);
            x[0] = 0.8f;
            return run(s, fs, x);
        };
        const double lat = (double) argmax(impulse(1, 0, 0)) - 0.0075 * fs;
        check(lat >= 0 && lat < 0.0002 * fs, "filter latency (samples)", lat);
        const double d15 = ((double) argmax(impulse(15, 0, 0)) - lat) / fs * 1000;
        check(std::abs(d15 - 112.5) < 0.03, "all four buttons (ms)", d15);
        const double d2 = ((double) argmax(impulse(15, 4, 2.0)) - lat) / fs * 1000;
        check(std::abs(d2 - 30.0) < 0.03, "output 2 (ms)", d2);

        // Feedback: just below unity decays, full setting self-oscillates but stays bounded.
        auto ring = [&](double fb, double out2) {
            auto s = base;
            s.delayOnly = true; s.delaySteps = 4; s.feedback = fb;
            s.level2 = out2; s.delay2Steps = 2;
            auto x = sine(fs, 500, 6);
            std::fill(x.begin() + (long) (fs * 0.05), x.end(), 0.0f);
            return run(s, fs, x);
        };
        const auto soft = ring(0.8, 0), loud = ring(1.0, 0);
        check(rms(soft, (size_t) (fs * 5), (size_t) (fs * 6)) < 1e-3, "feedback 0.8 decays (rms)", rms(soft, (size_t) (fs * 5), (size_t) (fs * 6)));
        const double sus = rms(loud, (size_t) (fs * 5), (size_t) (fs * 6));
        check(sus > 0.2 && sus < 1.1, "feedback 1.0 sustains, bounded (rms)", sus);

        // Output 2 must not reach the feedback path: with the main tap at 30 ms and no
        // feedback, raising its level adds one echo and nothing later.
        auto once = [&] {
            auto s = base;
            s.delayOnly = true; s.delaySteps = 1; s.level2 = 1; s.delay2Steps = 2;
            std::vector<float> x((size_t) (fs * 0.2), 0.0f);
            x[0] = 0.8f;
            return run(s, fs, x);
        }();
        check(rms(once, (size_t) (fs * 0.05), once.size()) < 1e-3, "output 2 gives a single echo (rms after)", rms(once, (size_t) (fs * 0.05), once.size()));

        double dc = 0;
        for (size_t i = (size_t) (fs * 5); i < loud.size(); ++i) dc += loud[i];
        check(std::abs(dc / fs) < 0.02, "no DC build-up in the loop", std::abs(dc / fs));
    }

    std::printf("-- behaviour\n");
    const double fs = 48000;
    {
        auto e = std::make_unique<Engine>();
        auto s = base;
        s.manualRatio = 2.0;
        e->set(s); e->prepare(fs);
        auto x = sine(fs, 300, 3);
        float* p[] = {x.data()};
        e->process(p, 1, (int) x.size());
        check(std::abs(e->splices() - 100) <= 2, "splices in 3 s at ratio 2 (30 ms each)", e->splices());
    }
    {
        auto e = std::make_unique<Engine>();
        auto s = base;
        s.drift = 1.0;
        e->set(s); e->prepare(fs);
        auto x = sine(fs, 300, 20);
        float* p[] = {x.data()};
        e->process(p, 1, (int) x.size());
        check(e->splices() < 10, "drift at unity does not chatter (splices in 20 s)", e->splices());
    }
    {
        auto s = base;
        s.control = Control::AntiFeedback; s.antiFeedback = 1; s.feedback = 0.7; s.drift = 1;
        const auto x = sine(fs, 440, 1);
        const auto a = run(s, fs, x, 1), b = run(s, fs, x, 479);
        check(a == b, "output independent of block size", a == b);
    }
    {
        auto e = std::make_unique<Engine>();
        auto s = base;
        s.control = Control::Envelope; s.manualRatio = 1.5; s.sensitivity = 4;
        e->set(s); e->prepare(fs);
        std::vector<float> quiet(48000, 0.0f);
        float* q[] = {quiet.data()};
        e->process(q, 1, 48000);
        check(std::abs(e->ratio() - 1.0) < 1e-6, "envelope: silence sits at unity", e->ratio());
        auto x = sine(fs, 440, 1);
        float* p[] = {x.data()};
        e->process(p, 1, 48000);
        check(std::abs(e->ratio() - 1.5) < 0.01, "envelope: signal reaches the manual ratio", e->ratio());
    }
    {
        auto e = std::make_unique<Engine>();
        auto s = base;
        s.control = Control::Keyboard; s.keySemitones = 7;
        e->set(s); e->prepare(fs);
        check(std::abs(e->ratio() - std::exp2(7 / 12.0)) < 1e-6, "keyboard: G above centre C", e->ratio());
    }
    {
        // Abuse: random settings every block, both channels.
        auto e = std::make_unique<Engine>();
        e->prepare(fs);
        std::uint32_t r = 1;
        auto rnd = [&] { r = r * 1664525u + 1013904223u; return (r >> 8) / 16777216.0; };
        double worst = 0;
        std::vector<float> l(97), rr(97);
        for (int b = 0; b < 20000; ++b) {
            Settings s;
            s.control = (Control) (int) (rnd() * 4); s.manualRatio = std::exp2(rnd() * 2 - 1);
            s.antiFeedback = rnd(); s.keySemitones = rnd() * 24 - 12; s.inputGain = rnd() * 8;
            s.feedback = rnd(); s.delayOnly = rnd() > 0.5; s.delaySteps = (int) (rnd() * 16);
            s.delay2Steps = (int) (rnd() * 16); s.level2 = rnd(); s.mix = rnd(); s.drift = rnd();
            e->set(s);
            for (size_t i = 0; i < l.size(); ++i) { l[i] = (float) (rnd() * 2 - 1); rr[i] = (float) (rnd() * 2 - 1); }
            float* p[] = {l.data(), rr.data()};
            e->process(p, 2, (int) l.size());
            for (float v : l) worst = std::isfinite(v) ? std::max(worst, (double) std::abs(v)) : 1e9;
        }
        check(worst < 6, "random settings stay finite and bounded (peak)", worst);
    }
    std::printf("%d failure(s)\n", failures);
    return failures != 0;
}
