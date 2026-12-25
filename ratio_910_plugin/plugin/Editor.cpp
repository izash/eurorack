#include "Editor.h"

namespace {

const juce::Colour kPanel{0xff17191c}, kSection{0xff202327}, kEdge{0xff363b41};
const juce::Colour kInk{0xffe6e3da}, kDim{0xffa3a39c}, kLit{0xffff4a36}, kCap{0xff2d3136};

constexpr int kWidth = 940, kHeight = 390, kTop = 46, kSplit = 262;

juce::Font font(float size, bool bold = false) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

struct Section { const char* title; juce::Rectangle<int> area; };
const Section kSections[] = {
    {"LEVEL", {12, kTop, 176, kSplit - kTop - 6}},
    {"PITCH", {194, kTop, 372, kSplit - kTop - 6}},
    {"DELAY", {572, kTop, 172, kSplit - kTop - 6}},
    {"OUTPUT 2", {750, kTop, 178, kSplit - kTop - 6}},
    {"KEYBOARD", {12, kSplit, 270, kHeight - kSplit - 12}},
    {"ENVELOPE", {288, kSplit, 278, kHeight - kSplit - 12}},
    {"CLOCK", {572, kSplit, 172, kHeight - kSplit - 12}},
    {"OUTPUT", {750, kSplit, 178, kHeight - kSplit - 12}},
};

} // namespace

PanelLook::PanelLook() {
    setColour(juce::Slider::textBoxTextColourId, kInk);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::textColourId, kDim);
    setColour(juce::TextEditor::backgroundColourId, kPanel);
    setColour(juce::TextButton::textColourOffId, kInk);
    setColour(juce::TextButton::textColourOnId, juce::Colour(0xff1a0805));
}

void PanelLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start,
                                 float end, juce::Slider& s) {
    const float alpha = s.isEnabled() ? 1.0f : 0.35f;
    const auto box = juce::Rectangle<int>(x, y, w, h).toFloat();
    const auto c = box.getCentre();
    const float r = juce::jmin(box.getWidth(), box.getHeight()) * 0.5f - 2.0f;

    g.setColour(kDim.withMultipliedAlpha(alpha));
    for (int i = 0; i <= 10; ++i) {
        const float a = start + (end - start) * (float) i / 10.0f;
        g.drawLine({c.getPointOnCircumference(r - 3.0f, a), c.getPointOnCircumference(r, a)}, 1.2f);
    }
    const auto cap = juce::Rectangle<float>(2 * (r - 6), 2 * (r - 6)).withCentre(c);
    g.setColour(kCap.withMultipliedAlpha(alpha));
    g.fillEllipse(cap);
    g.setColour((s.hasKeyboardFocus(true) ? kInk : kEdge).withMultipliedAlpha(alpha));
    g.drawEllipse(cap, 1.5f);
    const float a = start + (end - start) * pos;
    g.setColour(kInk.withMultipliedAlpha(alpha));
    g.drawLine({c.getPointOnCircumference(r * 0.3f, a), c.getPointOnCircumference(r - 8.0f, a)}, 2.6f);
}

void PanelLook::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) {
    const auto box = b.getLocalBounds().toFloat().reduced(1.0f);
    auto fill = b.getToggleState() ? kLit : kCap;
    if (over || down) fill = fill.brighter(0.12f);
    g.setColour(fill.withMultipliedAlpha(b.isEnabled() ? 1.0f : 0.4f));
    g.fillRoundedRectangle(box, 3.0f);
    g.setColour(b.hasKeyboardFocus(true) ? kInk : kEdge);
    g.drawRoundedRectangle(box, 3.0f, 1.0f);
}

void PanelLook::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    g.setFont(font(12.0f, true));
    g.setColour(b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                    .withMultipliedAlpha(b.isEnabled() ? 1.0f : 0.4f));
    g.drawText(b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

Readout::Readout() { setTitle("Pitch ratio"); }

void Readout::show(float ratio) {
    const int v = juce::jlimit(0, 999, juce::roundToInt(ratio * 100.0f));
    if (v == hundredths) return;
    hundredths = v;
    setDescription(juce::String(v / 100.0, 2));
    repaint();
}

void Readout::paint(juce::Graphics& g) {
    static constexpr int segments[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    const auto box = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff0c0606));
    g.fillRoundedRectangle(box, 4.0f);
    g.setColour(kEdge);
    g.drawRoundedRectangle(box.reduced(0.5f), 4.0f, 1.0f);

    const float h = box.getHeight() - 20.0f, w = h * 0.52f, gap = w * 0.42f, t = h * 0.11f;
    const float left = box.getCentreX() - (3 * w + 2 * gap) * 0.5f, top = 10.0f;
    const int digits[] = {hundredths / 100, hundredths / 10 % 10, hundredths % 10};
    for (int d = 0; d < 3; ++d) {
        const float x = left + (float) d * (w + gap), m = h * 0.5f;
        const juce::Rectangle<float> seg[] = {
            {x + t, top, w - 2 * t, t},               {x + w - t, top + t * 0.6f, t, m - t},
            {x + w - t, top + m + t * 0.4f, t, m - t}, {x + t, top + h - t, w - 2 * t, t},
            {x, top + m + t * 0.4f, t, m - t},         {x, top + t * 0.6f, t, m - t},
            {x + t, top + m - t * 0.5f, w - 2 * t, t}};
        for (int i = 0; i < 7; ++i) {
            g.setColour((segments[digits[d]] >> i & 1) != 0 ? kLit : kLit.withAlpha(0.07f));
            g.fillRoundedRectangle(seg[i], t * 0.4f);
        }
    }
    g.setColour(kLit);
    g.fillEllipse(left + w + gap * 0.5f - t * 0.5f, top + h - t, t, t);
}

void Lamp::set(bool shouldBeLit) {
    if (lit == shouldBeLit) return;
    lit = shouldBeLit;
    repaint();
}

void Lamp::paint(juce::Graphics& g) {
    const auto box = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(lit ? kLit : kLit.withMultipliedBrightness(0.28f));
    g.fillEllipse(box);
    g.setColour(kEdge);
    g.drawEllipse(box, 1.0f);
}

Editor::Editor(Processor& p)
    : AudioProcessorEditor(p), processor(p),
      input(addKnob("input", "INPUT")), feedback(addKnob("feedback", "FEEDBACK")),
      manual(addKnob("ratio", "MANUAL")), antiFb(addKnob("antifb", "ANTI-FEEDBACK")),
      level2(addKnob("level2", "LEVEL")), mix(addKnob("mix", "MIX")),
      key(addKnob("key", "KEY")), glide(addKnob("glide", "GLIDE")),
      sens(addKnob("sens", "SENSITIVITY")), attack(addKnob("attack", "ATTACK")),
      release(addKnob("release", "RELEASE")), drift(addKnob("drift", "DRIFT")),
      delayOnly(addToggle("delayonly", "DELAY ONLY")), hold(addToggle("hold", "HOLD")),
      modeAttachment(*p.params.getParameter("control"), [this](float v) {
          mode = juce::roundToInt(v);
          for (size_t i = 0; i < modes.size(); ++i)
              modes[i].setToggleState((int) i == mode, juce::dontSendNotification);
          updateEnablement();
      }) {
    setLookAndFeel(&look);

    const char* ids[] = {"delay7", "delay15", "delay30", "delay60"};
    const char* ids2[] = {"delay2_7", "delay2_15", "delay2_30", "delay2_60"};
    const char* names[] = {"7.5", "15", "30", "60"};
    for (size_t i = 0; i < 4; ++i) {
        delay[i] = &addToggle(ids[i], names[i]);
        delay2[i] = &addToggle(ids2[i], names[i]);
    }

    const char* modeNames[] = {"MAN", "A-F", "KYBD", "ENV"};
    const char* modeTitles[] = {"Manual control", "Anti-feedback control", "Keyboard control", "Envelope control"};
    for (size_t i = 0; i < modes.size(); ++i) {
        modes[i].setButtonText(modeNames[i]);
        modes[i].setTitle(modeTitles[i]);
        modes[i].onClick = [this, i] { modeAttachment.setValueAsCompleteGesture((float) i); };
        addAndMakeVisible(modes[i]);
    }
    limit.setTitle("Limit");
    addAndMakeVisible(readout);
    addAndMakeVisible(limit);

    modeAttachment.sendInitialUpdate();
    setSize(kWidth, kHeight);
    startTimerHz(20);
}

Editor::~Editor() { setLookAndFeel(nullptr); }

Editor::Knob& Editor::addKnob(const char* id, const char* text) {
    auto& k = *knobs.add(new Knob);
    auto& parameter = *processor.params.getParameter(id);
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 78, 18);
    k.slider.setTitle(parameter.getName(64));
    k.attachment = std::make_unique<juce::SliderParameterAttachment>(parameter, k.slider);
    if (parameter.getLabel().isNotEmpty()) k.slider.setTextValueSuffix(" " + parameter.getLabel());
    k.slider.setDoubleClickReturnValue(true, parameter.convertFrom0to1(parameter.getDefaultValue()));
    k.slider.updateText();
    k.label.setText(text, juce::dontSendNotification);
    k.label.setJustificationType(juce::Justification::centred);
    k.label.setFont(font(12.0f, true));
    k.label.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(k.slider);
    addAndMakeVisible(k.label);
    return k;
}

Editor::Toggle& Editor::addToggle(const char* id, const char* text) {
    auto& t = *toggles.add(new Toggle);
    auto& parameter = *processor.params.getParameter(id);
    t.button.setButtonText(text);
    t.button.setTitle(parameter.getName(64));
    t.button.setClickingTogglesState(true);
    t.attachment = std::make_unique<juce::ButtonParameterAttachment>(parameter, t.button);
    addAndMakeVisible(t.button);
    return t;
}

void Editor::place(Knob& k, int centreX, int top, int size) {
    k.label.setBounds(centreX - 60, top, 120, 16);
    k.slider.setBounds(centreX - 42, top + 16, 84, size + 18);
}

void Editor::resized() {
    place(input, 58, kTop + 58, 70);
    place(feedback, 142, kTop + 58, 70);
    limit.setBounds(94, kTop + 172, 12, 12);

    readout.setBounds(208, kTop + 30, 150, 74);
    for (int i = 0; i < 4; ++i) modes[(size_t) i].setBounds(206 + i * 40, kTop + 154, 38, 30);
    manual.label.setBounds(366, kTop + 24, 100, 16);
    manual.slider.setBounds(364, kTop + 42, 104, 122);
    place(antiFb, 516, kTop + 58, 70);

    delayOnly.button.setBounds(586, kTop + 36, 144, 34);
    for (int i = 0; i < 4; ++i) {
        delay[(size_t) i]->button.setBounds(586 + i * 37, kTop + 118, 33, 34);
        delay2[(size_t) i]->button.setBounds(765 + i * 38, kTop + 36, 34, 34);
    }
    place(level2, 839, kTop + 90, 70);

    const int low = kSplit + 20;
    place(key, 60, low, 52);
    place(glide, 146, low, 52);
    hold.button.setBounds(204, low + 26, 62, 32);
    place(sens, 334, low, 52);
    place(attack, 427, low, 52);
    place(release, 520, low, 52);
    place(drift, 658, low, 52);
    place(mix, 839, low, 52);
}

void Editor::paint(juce::Graphics& g) {
    g.fillAll(kPanel);
    g.setColour(kInk);
    g.setFont(font(20.0f, true));
    g.drawText("RATIO 910", 16, 10, 200, 26, juce::Justification::centredLeft);
    g.setColour(kDim);
    g.setFont(font(13.0f));
    g.drawText("Pitch shifter and delay", kWidth - 260, 10, 244, 26, juce::Justification::centredRight);

    for (const auto& s : kSections) {
        g.setColour(kSection);
        g.fillRoundedRectangle(s.area.toFloat(), 5.0f);
        g.setColour(kDim);
        g.setFont(font(11.0f, true));
        g.drawText(s.title, s.area.getX() + 10, s.area.getY() + 6, 120, 14, juce::Justification::centredLeft);
    }
    g.setFont(font(12.0f));
    g.drawText("Limit", 111, kTop + 170, 50, 16, juce::Justification::centredLeft);
    g.drawText("Ratio", 208, kTop + 107, 150, 16, juce::Justification::centred);
    g.drawText("Controlled by", 206, kTop + 134, 154, 16, juce::Justification::centredLeft);
    const bool only = delayOnly.button.getToggleState();
    g.drawText(only ? "Add ms, up to 112.5" : "Add 30 ms each", 586, kTop + 98, 144, 16,
               juce::Justification::centredLeft);
}

void Editor::updateEnablement() {
    const bool pitch = !delayOnly.button.getToggleState();
    auto enable = [](Knob& k, bool yes) {
        k.slider.setEnabled(yes);
        k.label.setAlpha(yes ? 1.0f : 0.45f);
    };
    for (auto& b : modes) b.setEnabled(pitch);
    enable(manual, pitch && (mode == 0 || mode == 3));
    enable(antiFb, pitch && mode == 1);
    for (auto* k : {&key, &glide}) enable(*k, pitch && mode == 2);
    hold.button.setEnabled(pitch && mode == 2);
    for (auto* k : {&sens, &attack, &release}) enable(*k, pitch && mode == 3);
    enable(drift, pitch && mode != 1);

    // In pitch mode only the right-hand pair works, at 30 ms each.
    for (size_t i = 0; i < 2; ++i) if (delay[i] != nullptr) delay[i]->button.setEnabled(!pitch);
    if (delay[3] != nullptr && delay[3]->button.getButtonText() != (pitch ? "30" : "60")) {
        delay[3]->button.setButtonText(pitch ? "30" : "60");
        repaint();
    }
}

void Editor::timerCallback() {
    readout.show(processor.shownRatio.load(std::memory_order_relaxed));
    const auto now = juce::Time::getMillisecondCounter();
    if (processor.limited.exchange(false, std::memory_order_relaxed)) limitUntil = now + 150;
    limit.set(now < limitUntil);
    updateEnablement();
}
