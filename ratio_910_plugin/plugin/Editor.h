#pragma once

#include "Processor.h"

class PanelLook final : public juce::LookAndFeel_V4 {
public:
    PanelLook();
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
};

// Three-digit seven-segment display of the pitch ratio.
class Readout final : public juce::Component {
public:
    Readout();
    void show(float ratio);
    void paint(juce::Graphics&) override;

private:
    int hundredths = 100;
};

class Lamp final : public juce::Component {
public:
    void set(bool shouldBeLit);
    void paint(juce::Graphics&) override;

private:
    bool lit = false;
};

class Editor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit Editor(Processor&);
    ~Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    struct Knob {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::SliderParameterAttachment> attachment;
    };
    struct Toggle {
        juce::TextButton button;
        std::unique_ptr<juce::ButtonParameterAttachment> attachment;
    };

    Knob& addKnob(const char* id, const char* text);
    Toggle& addToggle(const char* id, const char* text);
    void place(Knob&, int centreX, int top, int size);
    void timerCallback() override;
    void updateEnablement();

    Processor& processor;
    PanelLook look;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<Toggle> toggles;

    Knob &input, &feedback, &manual, &antiFb, &level2, &mix;
    Knob &key, &glide, &sens, &attack, &release, &drift;
    Toggle &delayOnly, &hold;
    std::array<Toggle*, 4> delay{}, delay2{};
    std::array<juce::TextButton, 4> modes;
    juce::ParameterAttachment modeAttachment;
    int mode = 0;

    Readout readout;
    Lamp limit;
    juce::uint32 limitUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Editor)
};
