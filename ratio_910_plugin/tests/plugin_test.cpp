#include "../plugin/Processor.h"

#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}
static void set(Processor& p, const char* id, float v) {
    auto* q = p.params.getParameter(id);
    q->setValueNotifyingHost(q->convertTo0to1(v));
}
static float get(Processor& p, const char* id) { return p.params.getRawParameterValue(id)->load(); }
static juce::AudioBuffer<float> run(Processor& p, float level = 0.0f, juce::MidiMessage* m = nullptr) {
    juce::AudioBuffer<float> b(2, 9600);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample(c, i, level * std::sin(0.05f * (float) i));
    juce::MidiBuffer midi;
    if (m != nullptr) midi.addEvent(*m, 100);
    p.processBlock(b, midi);
    return b;
}
static bool near(double a, double b, double e = 1e-3) { return std::abs(a - b) < e; }

int main() {
    const juce::ScopedJuceInitialiser_GUI init;
    Processor p;
    p.setPlayConfigDetails(2, 2, 48000, 9600);
    p.prepareToPlay(48000, 9600);
    set(p, "drift", 0);

    auto g = juce::MidiMessage::noteOn(1, 67, 1.0f), c = juce::MidiMessage::noteOn(1, 72, 1.0f);
    auto gOff = juce::MidiMessage::noteOff(1, 67), cOff = juce::MidiMessage::noteOff(1, 72);
    set(p, "control", 2);
    run(p, 0, &g);
    check(near(p.shownRatio, std::exp2(7 / 12.0)), "note G gives a fifth");
    run(p, 0, &c);
    check(near(p.shownRatio, 2.0), "a second note takes over");
    run(p, 0, &cOff);
    check(near(p.shownRatio, std::exp2(7 / 12.0)), "releasing it returns to the first");
    run(p, 0, &gOff);
    check(near(p.shownRatio, 1.0), "no notes: unity");
    set(p, "hold", 1);
    run(p, 0, &g); run(p, 0, &gOff);
    check(near(p.shownRatio, std::exp2(7 / 12.0)), "hold keeps the last note");
    set(p, "hold", 0);
    run(p);
    check(near(p.shownRatio, 1.0), "turning hold off releases it");
    set(p, "key", -12); run(p);
    check(near(p.shownRatio, 0.5), "key knob works without MIDI");

    bool round = true;
    for (float r : {0.5f, 0.8f, 0.99f, 1.0f, 1.01f, 1.5f, 2.0f}) { set(p, "ratio", r); round &= near(get(p, "ratio"), r); }
    check(round, "ratio knob maps both ways");
    check(near(p.params.getParameter("ratio")->convertFrom0to1(0.5f), 1.0, 1e-7), "ratio knob centre is exactly 1");

    set(p, "ratio", 1.25f); set(p, "feedback", 42); set(p, "delay30", 1);
    juce::MemoryBlock state;
    p.getStateInformation(state);
    Processor q;
    q.setStateInformation(state.getData(), (int) state.getSize());
    check(near(get(q, "ratio"), 1.25) && near(get(q, "feedback"), 42) && get(q, "delay30") > 0.5f, "state survives save and load");

    set(p, "bypass", 1);
    run(p);
    const auto y = run(p, 0.5f);
    float worst = 0;
    const int lat = p.getLatencySamples();
    for (int i = lat; i < 9600; ++i) worst = std::max(worst, std::abs(y.getSample(1, i) - 0.5f * std::sin(0.05f * (float) (i - lat))));
    check(worst < 1e-5f && lat > 0, "bypass passes the input at the reported latency");

    std::printf("%d failure(s)\n", failures);
    return failures != 0;
}
