#pragma once

#include "../dsp/engine.h"

#include <juce_audio_utils/juce_audio_utils.h>

class Processor final : public juce::AudioProcessor {
public:
    Processor();

    void prepareToPlay(double sampleRate, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState params;

    // Written by the audio thread for the front panel.
    std::atomic<float> shownRatio{1.0f};
    std::atomic<bool> limited{false};

private:
    float value(const char* id) const { return params.getRawParameterValue(id)->load(); }
    bool on(const char* id) const { return value(id) > 0.5f; }
    int delayButtons(const char* const (&ids)[4]) const;
    r910::Settings readSettings() const;
    void handleMidi(const juce::MidiMessage&);

    r910::Engine engine;
    std::array<bool, 128> held{};
    std::array<std::uint32_t, 128> order{};
    std::uint32_t noteCount = 0;
    int note = -1;                             // sounding note, or -1 for none

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Processor)
};
