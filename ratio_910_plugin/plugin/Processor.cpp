#include "Processor.h"
#include "Editor.h"

namespace {

constexpr const char* kDelayIds[4] = {"delay7", "delay15", "delay30", "delay60"};
constexpr const char* kDelay2Ids[4] = {"delay2_7", "delay2_15", "delay2_30", "delay2_60"};
constexpr int kCentreC = 60;

using Range = juce::NormalisableRange<float>;

// "Bandspread" around unity, as on the panel: fine near the centre, coarse at the ends.
Range ratioRange() {
    constexpr float bend = 1.7f;
    return {0.5f, 2.0f,
            [](float, float, float n) {
                const float x = 2.0f * n - 1.0f;
                return std::exp2(std::copysign(std::pow(std::abs(x), bend), x));
            },
            [](float, float, float r) {
                const float o = std::log2(r);
                return 0.5f + 0.5f * std::copysign(std::pow(std::abs(o), 1.0f / bend), o);
            },
            [](float, float, float r) { return juce::jlimit(0.5f, 2.0f, r); }};
}

Range skewed(float lo, float hi, float centre) {
    Range r(lo, hi);
    r.setSkewForCentre(centre);
    return r;
}

juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout out;
    auto add = [&](const char* id, const char* name, Range range, float def, int places, const char* unit) {
        out.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{id, 1}, name, range, def,
            juce::AudioParameterFloatAttributes().withLabel(unit).withStringFromValueFunction(
                [places](float v, int) { return juce::String(v, places); })));
    };
    auto percent = [&](const char* id, const char* name, float def) { add(id, name, {0.0f, 100.0f}, def, 0, "%"); };
    auto toggle = [&](const char* id, const char* name) {
        out.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, 1}, name, false));
    };

    add("input", "Input", {-24.0f, 24.0f}, 0.0f, 1, "dB");
    percent("feedback", "Feedback", 0.0f);
    out.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"control", 1}, "Pitch Control",
        juce::StringArray{"Manual", "Anti-Feedback", "Keyboard", "Envelope"}, 0));
    add("ratio", "Manual Ratio", ratioRange(), 1.0f, 3, "");
    percent("antifb", "Anti-Feedback", 30.0f);
    add("key", "Key", {-12.0f, 12.0f, 1.0f}, 0.0f, 0, "st");
    add("glide", "Glide", skewed(0.0f, 1000.0f, 150.0f), 0.0f, 0, "ms");
    toggle("hold", "Key Hold");
    add("sens", "Sensitivity", {-12.0f, 36.0f}, 6.0f, 1, "dB");
    add("attack", "Attack", skewed(1.0f, 1000.0f, 50.0f), 10.0f, 0, "ms");
    add("release", "Release", skewed(5.0f, 3000.0f, 300.0f), 200.0f, 0, "ms");
    toggle("delayonly", "Delay Only");
    toggle(kDelayIds[0], "Delay 7.5 ms");
    toggle(kDelayIds[1], "Delay 15 ms");
    toggle(kDelayIds[2], "Delay 30 ms");
    toggle(kDelayIds[3], "Delay 60 ms");
    toggle(kDelay2Ids[0], "Output 2 Delay 7.5 ms");
    toggle(kDelay2Ids[1], "Output 2 Delay 15 ms");
    toggle(kDelay2Ids[2], "Output 2 Delay 30 ms");
    toggle(kDelay2Ids[3], "Output 2 Delay 60 ms");
    percent("level2", "Output 2 Level", 0.0f);
    percent("mix", "Mix", 100.0f);
    percent("drift", "Drift", 50.0f);
    toggle("bypass", "Bypass");
    return out;
}

} // namespace

Processor::Processor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo())
                         .withOutput("Output", juce::AudioChannelSet::stereo())),
      params(*this, nullptr, "Ratio910", layout()) {}

bool Processor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto& out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

juce::AudioProcessorParameter* Processor::getBypassParameter() const { return params.getParameter("bypass"); }

int Processor::delayButtons(const char* const (&ids)[4]) const {
    int steps = 0;
    for (int i = 0; i < 4; ++i) steps |= on(ids[i]) << i;
    return steps;
}

r910::Settings Processor::readSettings() const {
    r910::Settings s;
    s.control = (r910::Control) (int) value("control");
    s.manualRatio = value("ratio");
    s.antiFeedback = value("antifb") * 0.01;
    s.keySemitones = note >= 0 ? note - kCentreC : value("key");
    s.glideSeconds = value("glide") * 0.001;
    s.attackSeconds = value("attack") * 0.001;
    s.releaseSeconds = value("release") * 0.001;
    s.sensitivity = juce::Decibels::decibelsToGain(value("sens"));
    s.inputGain = juce::Decibels::decibelsToGain(value("input"));
    s.feedback = value("feedback") * 0.01;
    s.delayOnly = on("delayonly");
    s.delaySteps = delayButtons(kDelayIds);
    s.delay2Steps = delayButtons(kDelay2Ids);
    if ((s.delay2Steps & 8) != 0) s.delay2Steps &= ~4;      // 60 overrides 30: 82.5 ms maximum
    s.level2 = value("level2") * 0.01;
    // A bypass that still runs keeps the reported latency and fades instead of clicking.
    s.mix = on("bypass") ? 0.0 : value("mix") * 0.01;
    s.drift = value("drift") * 0.01;
    return s;
}

void Processor::prepareToPlay(double sampleRate, int) {
    held.fill(false);
    note = -1;
    engine.set(readSettings());
    engine.prepare(sampleRate);
    setLatencySamples(engine.latency());
}

void Processor::handleMidi(const juce::MidiMessage& m) {
    if (m.isNoteOn()) {
        const auto n = (size_t) m.getNoteNumber();
        held[n] = true;
        order[n] = ++noteCount;
        note = (int) n;
    } else if (m.isNoteOff()) {
        held[(size_t) m.getNoteNumber()] = false;
        int latest = -1;
        for (int i = 0; i < 128; ++i)
            if (held[(size_t) i] && (latest < 0 || order[(size_t) i] > order[(size_t) latest])) latest = i;
        if (latest >= 0 || !on("hold")) note = latest;
    } else if (m.isAllNotesOff() || m.isAllSoundOff()) {
        held.fill(false);
        note = -1;
    }
}

void Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    const juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin(getMainBusNumInputChannels(), buffer.getNumChannels());
    const int samples = buffer.getNumSamples();
    for (int c = channels; c < buffer.getNumChannels(); ++c) buffer.clear(c, 0, samples);

    // With Hold off, a note kept only by Hold is let go.
    if (note >= 0 && !held[(size_t) note] && !on("hold")) note = -1;

    int done = 0;
    auto runTo = [&](int end) {
        if (end <= done) return;
        engine.set(readSettings());
        float* data[r910::Engine::kMaxChannels] = {};
        for (int c = 0; c < channels; ++c) data[c] = buffer.getWritePointer(c, done);
        engine.process(data, channels, end - done);
        done = end;
    };
    for (const auto event : midi) {
        runTo(juce::jlimit(0, samples, event.samplePosition));
        handleMidi(event.getMessage());
    }
    runTo(samples);
    midi.clear();

    shownRatio.store((float) engine.ratio(), std::memory_order_relaxed);
    if (engine.takeLimit()) limited.store(true, std::memory_order_relaxed);
}

void Processor::getStateInformation(juce::MemoryBlock& block) {
    if (const auto xml = params.copyState().createXml()) copyXmlToBinary(*xml, block);
}

void Processor::setStateInformation(const void* data, int size) {
    if (const auto xml = getXmlFromBinary(data, size); xml != nullptr && xml->hasTagName(params.state.getType()))
        params.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
