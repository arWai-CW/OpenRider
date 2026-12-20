#include "PluginEditor.h"
#include "Core/FactoryPresets.h"

#include <string_view>

namespace
{
const juce::Colour background { 0xff1b242c }, screen { 0xff10191f }, rim { 0xff354652 },
                   ink { 0xffe8eff0 }, muted { 0xffa9bdc4 }, blue { 0xff91d9eb }, peach { 0xfff4b998 };
constexpr int normalHeight = 387;

constexpr std::array<std::pair<const char*, float openrider::FactoryPreset::*>, 4> presetControls {{
    { "range", &openrider::FactoryPreset::rangeDb },
    { "attack", &openrider::FactoryPreset::attackMs },
    { "release", &openrider::FactoryPreset::releaseMs },
    { "gate", &openrider::FactoryPreset::gateLufs },
}};

juce::Font font(float size, bool bold = false)
{
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

void textAt(juce::Graphics& g, const juce::String& label, juce::Rectangle<float> area, float size,
            juce::Colour colour, juce::Justification alignment = juce::Justification::centredLeft, bool bold = false)
{
    g.setFont(font(size, bold));
    g.setColour(colour);
    g.drawText(label, area, alignment, false);
}

juce::String gainString(float value)
{
    if (std::abs(value) < 0.05f)
        value = 0.0f;
    return (value > 0.0f ? "+" : "") + juce::String(value, 1) + " dB";
}
}

OpenRiderEditor::OpenRiderEditor(OpenRiderProcessor& owner)
    : AudioProcessorEditor(owner), processor(owner)
{
    setLookAndFeel(&knobLook);
    knobLook.setColour(juce::ComboBox::backgroundColourId, screen);
    knobLook.setColour(juce::ComboBox::outlineColourId, rim);
    knobLook.setColour(juce::ComboBox::textColourId, ink);
    knobLook.setColour(juce::PopupMenu::backgroundColourId, screen);
    knobLook.setColour(juce::PopupMenu::textColourId, ink);
    knobLook.setColour(juce::PopupMenu::highlightedBackgroundColourId, rim);
    knobLook.setColour(juce::Slider::textBoxTextColourId, ink);
    knobLook.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    knobLook.setColour(juce::Label::textColourId, muted);
    knobLook.setColour(juce::ToggleButton::textColourId, ink);
    knobLook.setColour(juce::ToggleButton::tickColourId, blue);
    knobLook.setColour(juce::TextButton::buttonColourId, rim);
    knobLook.setColour(juce::TextButton::textColourOffId, ink);

    preset.setTitle("Factory preset");
    preset.setTextWhenNothingSelected("Choose preset");
    for (std::size_t i = 0; i < openrider::factoryPresets.size(); ++i)
        preset.addItem(openrider::factoryPresets[i].name, static_cast<int>(i + 1));
    preset.onChange = [this]
    {
        const auto index = preset.getSelectedItemIndex();
        if (index < 0)
            return;
        const auto& profile = openrider::factoryPresets[static_cast<std::size_t>(index)];
        for (const auto& [id, value] : presetControls)
        {
            auto* parameter = processor.state.getParameter(id);
            const auto normalized = parameter->convertTo0to1(profile.*value);
            if (juce::approximatelyEqual(parameter->getValue(), normalized))
                continue;
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(normalized);
            parameter->endChangeGesture();
        }
        preset.setSelectedItemIndex(index, juce::dontSendNotification);
    };
    addAndMakeVisible(preset);

    targetMode.addItemList({ "Absolute", "Follow backing" }, 1);
    automation.addItemList({ "Off", "Read", "Write" }, 1);
    envelope.addItemList({ "Trim Volume", "Volume" }, 1);
    targetMode.setTitle("Target mode");
    automation.setTitle("Automation mode");
    envelope.setTitle("REAPER envelope");
    for (auto* combo : { &targetMode, &automation, &envelope })
        addChildComponent(*combo);
    targetMode.setVisible(true);
    automation.setVisible(true);
    addChildComponent(native);
    addChildComponent(capture);
    capture.onClick = [this] { processor.toggleReaperCapture(); };
    targetAttachment = std::make_unique<ComboAttachment>(processor.state, "mode", targetMode);
    automationAttachment = std::make_unique<ComboAttachment>(processor.state, "automation", automation);
    envelopeAttachment = std::make_unique<ComboAttachment>(processor.state, "envelope", envelope);
    nativeAttachment = std::make_unique<ButtonAttachment>(processor.state, "native", native);

    constexpr std::array<const char*, 8> ids { "target", "offset", "range", "attack", "release", "lookahead", "gate", "trim" };
    constexpr std::array<const char*, 8> names { "Target", "Backing offset", "Range", "Attack", "Release", "Lookahead", "Vocal gate", "Output trim" };
    constexpr std::array<const char*, 8> units { " LUFS", " dB", " dB", " ms", " ms", " ms", " LUFS", " dB" };
    for (std::size_t i = 0; i < ids.size(); ++i)
    {
        auto& slider = sliders[i];
        slider.setTitle(names[i]);
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 74, 22);
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.23f, juce::MathConstants<float>::pi * 2.77f, true);
        addAndMakeVisible(slider);
        sliderAttachments[i] = std::make_unique<SliderAttachment>(processor.state, ids[i], slider);
        slider.setTextValueSuffix(units[i]);
        if (std::any_of(presetControls.begin(), presetControls.end(), [&](const auto& control)
            { return std::string_view(ids[i]) == control.first; }))
        {
            slider.onValueChange = [this]
            {
                const auto index = preset.getSelectedItemIndex();
                if (index < 0)
                    return;
                const auto& profile = openrider::factoryPresets[static_cast<std::size_t>(index)];
                for (const auto& [id, value] : presetControls)
                {
                    auto* parameter = processor.state.getParameter(id);
                    if (!juce::approximatelyEqual(parameter->getValue(), parameter->convertTo0to1(profile.*value)))
                    {
                        preset.setSelectedId(0, juce::dontSendNotification);
                        break;
                    }
                }
            };
        }
        labels[i].setText(names[i], juce::dontSendNotification);
        labels[i].setFont(font(12.0f));
        labels[i].setJustificationType(juce::Justification::centred);
        addAndMakeVisible(labels[i]);
    }

    setSize(690, normalHeight);
    timerCallback();
    startTimerHz(30);
}

OpenRiderEditor::~OpenRiderEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void OpenRiderEditor::KnobLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float value,
                                                float start, float end, juce::Slider& slider)
{
    const auto rect = juce::Rectangle<int>(x, y, w, h).toFloat();
    const auto center = rect.getCentre();
    const auto radius = juce::jmin(rect.getWidth(), rect.getHeight()) * 0.42f;
    const auto drawArc = [&](float from, float to, juce::Colour colour)
    {
        juce::Path arc;
        arc.addCentredArc(center.x, center.y, radius, radius, 0, from, to, true);
        g.setColour(colour);
        g.strokePath(arc, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    drawArc(start, end, rim);
    drawArc(start, start + value * (end - start), slider.isEnabled() ? blue : muted);
    g.setColour(screen);
    const auto r = radius - 5.0f;
    g.fillEllipse(center.x - r, center.y - r, r * 2.0f, r * 2.0f);
    const auto point = center.getPointOnCircumference(r - 4.0f, start + value * (end - start));
    g.setColour(ink);
    g.fillEllipse(point.x - 1.5f, point.y - 1.5f, 3.0f, 3.0f);
}

void OpenRiderEditor::drawTrace(juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setColour(screen);
    g.fillRoundedRectangle(area, 7.0f);
    auto inner = area.reduced(13.0f, 7.0f);
    auto heading = inner.removeFromTop(27.0f);
    textAt(g, "Rider gain", heading, 14.0f, ink, juce::Justification::centredLeft, true);
    textAt(g, gainString(processor.gainMeter()), heading, 20.0f, blue, juce::Justification::centredRight, true);
    auto footer = inner.removeFromBottom(17.0f);
    textAt(g, "6 s ago", footer, 11.0f, muted);
    textAt(g, "Now", footer, 11.0f, muted, juce::Justification::centredRight);

    const auto plot = inner.withTrimmedLeft(35.0f);
    const auto y = [&](float db) { return juce::jmap(db, 24.0f, -24.0f, plot.getY() + 5.0f, plot.getBottom() - 5.0f); };
    for (const auto db : { 24.0f, 0.0f, -24.0f })
    {
        const auto line = y(db);
        g.setColour(rim);
        g.drawHorizontalLine(juce::roundToInt(line), plot.getX(), plot.getRight());
        textAt(g, db > 0 ? "+24" : juce::String(static_cast<int>(db)),
               { inner.getX(), line - 7.0f, 33.0f, 14.0f }, 11.0f, muted);
    }

    juce::Path trace;
    for (std::size_t i = 0; i < history.size(); ++i)
    {
        const auto x = plot.getX() + plot.getWidth() * static_cast<float>(i) / static_cast<float>(history.size() - 1);
        const auto level = y(history[(writeIndex + i) % history.size()]);
        if (i == 0)
            trace.startNewSubPath(x, level);
        else
            trace.lineTo(x, level);
    }
    g.setColour(blue);
    g.strokePath(trace, juce::PathStrokeType(1.7f));
}

void OpenRiderEditor::drawMeter(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& label,
                                float db, juce::Colour colour, bool signal) const
{
    textAt(g, label, area.removeFromTop(18.0f), 14.0f, ink, juce::Justification::centredLeft, true);
    textAt(g, signal ? juce::String(db, 1) + " LUFS" : "No signal", area.removeFromTop(23.0f), 12.0f, muted);
    auto bar = area.removeFromTop(7.0f);
    g.setColour(rim);
    g.fillRoundedRectangle(bar, 3.0f);
    g.setColour(colour);
    const auto amount = signal ? juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f) : 0.0f;
    if (amount > 0.0f)
        g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * amount), 3.0f);
}

void OpenRiderEditor::paint(juce::Graphics& g)
{
    g.fillAll(background);
    textAt(g, "OpenRider", { 20.0f, 12.0f, 205.0f, 30.0f }, 27.0f, ink, juce::Justification::centredLeft, true);
    textAt(g, "Vocal level rider", { 22.0f, 42.0f, 145.0f, 15.0f }, 12.0f, muted);
    textAt(g, "Factory preset", { 201.0f, 14.0f, 152.0f, 15.0f }, 12.0f, muted);
    textAt(g, "Target mode", { 365.0f, 14.0f, 139.0f, 15.0f }, 12.0f, muted);
    textAt(g, "Plug-in automation", { 527.0f, 14.0f, 143.0f, 15.0f }, 12.0f, muted);

    drawTrace(g, { 20.0f, 72.0f, 461.0f, 166.0f });
    g.setColour(screen);
    g.fillRoundedRectangle({ 493.0f, 72.0f, 177.0f, 166.0f }, 7.0f);
    const auto vocal = processor.vocalMeter();
    drawMeter(g, { 506.0f, 90.0f, 151.0f, 54.0f }, "Vocal", vocal, blue, vocal > openrider::silence);
    drawMeter(g, { 506.0f, 156.0f, 151.0f, 54.0f }, "Backing", processor.backingMeter(), peach, processor.hasBackingSignal());

    g.setColour(rim);
    g.drawHorizontalLine(254, 20.0f, 670.0f);
    g.drawHorizontalLine(354, 20.0f, 670.0f);
    textAt(g, processor.usesNativeGain() ? "Unity output: the track envelope applies the gain"
                                        : "Range limits the ride; output trim is applied afterward.",
           { 20.0f, 363.0f, 650.0f, 17.0f }, 12.0f, muted);

    if (showReaper)
    {
        g.setColour(screen);
        g.fillRoundedRectangle({ 20.0f, 391.0f, 650.0f, 71.0f }, 7.0f);
        textAt(g, "REAPER envelope", { 33.0f, 401.0f, 127.0f, 24.0f }, 13.0f, ink, juce::Justification::centredLeft, true);
        textAt(g, processor.reaperStatus(), { 33.0f, 432.0f, 624.0f, 19.0f }, 12.0f, muted);
    }
}

void OpenRiderEditor::resized()
{
    preset.setBounds(201, 32, 152, 25);
    targetMode.setBounds(365, 32, 150, 25);
    automation.setBounds(527, 32, 143, 25);
    auto strip = juce::Rectangle<int>(20, 261, getWidth() - 40, 87);
    for (std::size_t i = 0; i < sliders.size(); ++i)
    {
        auto cell = strip.removeFromLeft(strip.getWidth() / static_cast<int>(sliders.size() - i));
        labels[i].setBounds(cell.removeFromBottom(16));
        sliders[i].setBounds(cell.reduced(2, 0));
    }
    envelope.setBounds(161, 401, 134, 25);
    capture.setBounds(308, 401, 153, 25);
    native.setBounds(475, 401, 178, 25);
}

void OpenRiderEditor::timerCallback()
{
    if (showReaper != processor.hasReaperWriter())
    {
        showReaper = processor.hasReaperWriter();
        envelope.setVisible(showReaper);
        native.setVisible(showReaper);
        capture.setVisible(showReaper);
        setSize(getWidth(), showReaper ? 476 : normalHeight);
    }
    const auto captured = processor.isReaperArmed();
    envelope.setEnabled(!captured);
    capture.setButtonText(captured ? "Stop envelope pass" : "Arm envelope pass");
    const auto trackGain = processor.usesNativeGain();
    automation.setEnabled(!trackGain);
    const auto compare = automation.getSelectedItemIndex() != OpenRiderProcessor::read || trackGain;
    preset.setEnabled(compare && !captured);
    for (std::size_t i = 0; i < sliders.size(); ++i)
        sliders[i].setEnabled(i == sliders.size() - 1 ? !trackGain : compare);
    history[writeIndex] = processor.gainMeter();
    writeIndex = (writeIndex + 1) % history.size();
    repaint();
}
