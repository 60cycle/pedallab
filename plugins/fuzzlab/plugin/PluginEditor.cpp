#include "PluginEditor.h"

namespace {
const juce::Colour kBackground{0xff222224}, kPedal{0xff6b1e1a}, kText{0xffe9e4d8}, kAmber{0xffeaa03c};
constexpr int kWidth = 720, kHeight = 400;
}  // namespace

FuzzLabEditor::FuzzLabEditor(FuzzLabProcessor& p) : AudioProcessorEditor(p), proc(p) {
    const auto models = fuzz::models::all();
    for (size_t i = 0; i < models.size(); ++i) modelBox.addItem(models[i]->name, (int)i + 1);
    modelBox.onChange = [this] {
        const int i = modelBox.getSelectedItemIndex();
        const auto all = fuzz::models::all();
        if (i >= 0 && i < (int)all.size()) proc.setModel(*all[(size_t)i]);
    };
    modelLabel.setText("Model", juce::dontSendNotification);
    addAndMakeVisible(modelBox);
    addAndMakeVisible(modelLabel);

    for (size_t i = 0; i < pedalKnobs.size(); ++i) addKnob(pedalKnobs[i], params::knobIds[i], "");
    addKnob(guitarVolume, params::id::guitarVolume, "Guitar volume");
    addKnob(drive, params::id::drive, "Drive");
    addKnob(output, params::id::output, "Output");
    addChoice(sourceBox, sourceLabel, sourceAttachment, params::id::source, "Source");
    addChoice(qualityBox, qualityLabel, qualityAttachment, params::id::quality, "Quality");
    onAttachment = std::make_unique<ButtonAttachment>(proc.apvts, params::id::fuzzOn, onButton);
    addAndMakeVisible(onButton);

    for (auto* l : {&modelLabel, &sourceLabel, &qualityLabel}) l->setColour(juce::Label::textColourId, kText);
    onButton.setColour(juce::ToggleButton::textColourId, kText);
    onButton.setColour(juce::ToggleButton::tickColourId, kAmber);

    proc.onModelChanged = [this] { showModel(); };
    showModel();
    setSize(kWidth, kHeight);
}

FuzzLabEditor::~FuzzLabEditor() { proc.onModelChanged = nullptr; }

void FuzzLabEditor::addKnob(Knob& k, const char* paramId, const juce::String& name) {
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
    k.slider.setColour(juce::Slider::rotarySliderFillColourId, kAmber);
    k.slider.setColour(juce::Slider::textBoxTextColourId, kText);
    k.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.attachment = std::make_unique<SliderAttachment>(proc.apvts, paramId, k.slider);
    k.label.setText(name, juce::dontSendNotification);
    k.label.setJustificationType(juce::Justification::centred);
    k.label.setColour(juce::Label::textColourId, kText);
    addAndMakeVisible(k.slider);
    addAndMakeVisible(k.label);
}

void FuzzLabEditor::addChoice(juce::ComboBox& box, juce::Label& label, std::unique_ptr<ComboAttachment>& att,
                              const char* paramId, const juce::String& name) {
    if (auto* prm = dynamic_cast<juce::AudioParameterChoice*>(proc.apvts.getParameter(paramId)))
        box.addItemList(prm->choices, 1);
    att = std::make_unique<ComboAttachment>(proc.apvts, paramId, box);
    label.setText(name, juce::dontSendNotification);
    addAndMakeVisible(box);
    addAndMakeVisible(label);
}

void FuzzLabEditor::showModel() {
    const auto& m = proc.model();
    modelBox.setSelectedItemIndex(fuzz::models::indexOf(m), juce::dontSendNotification);
    for (int i = 0; i < fuzz::kMaxKnobs; ++i) {
        const bool used = i < m.numKnobs();
        pedalKnobs[(size_t)i].slider.setVisible(used);
        pedalKnobs[(size_t)i].label.setVisible(used);
        if (used) pedalKnobs[(size_t)i].label.setText(m.knobs[(size_t)i].name, juce::dontSendNotification);
    }
    resized();
}

void FuzzLabEditor::paint(juce::Graphics& g) {
    g.fillAll(kBackground);
    auto pedal = getLocalBounds().reduced(16).withTrimmedTop(44).removeFromLeft(420).toFloat();
    g.setColour(kPedal);
    g.fillRoundedRectangle(pedal, 10.0f);
    g.setColour(kText);
    g.setFont(juce::FontOptions(22.0f, juce::Font::bold));
    g.drawText("FuzzLab", getLocalBounds().reduced(16).removeFromTop(32), juce::Justification::centredLeft);
}

void FuzzLabEditor::resized() {
    auto area = getLocalBounds().reduced(16);
    auto top = area.removeFromTop(32);
    top.removeFromLeft(130);
    modelLabel.setBounds(top.removeFromLeft(50));
    modelBox.setBounds(top.removeFromLeft(200).reduced(0, 3));
    onButton.setBounds(top.removeFromRight(100));
    area.removeFromTop(12);

    // the pedal: its own knobs, in a row
    auto pedal = area.removeFromLeft(420).reduced(16);
    const int used = proc.model().numKnobs();
    auto row = pedal.removeFromTop(150);
    const int w = row.getWidth() / juce::jmax(1, used);
    for (int i = 0; i < used; ++i) {
        auto cell = row.removeFromLeft(w).reduced(8, 0);
        pedalKnobs[(size_t)i].label.setBounds(cell.removeFromTop(20));
        pedalKnobs[(size_t)i].slider.setBounds(cell);
    }

    // around the pedal: the guitar, the input and the output
    area.removeFromLeft(16);
    auto side = area;
    auto knobs = side.removeFromTop(130);
    const int sw = knobs.getWidth() / 3;
    for (Knob* k : {&guitarVolume, &drive, &output}) {
        auto cell = knobs.removeFromLeft(sw).reduced(4, 0);
        k->label.setBounds(cell.removeFromTop(20));
        k->slider.setBounds(cell);
    }
    side.removeFromTop(16);
    for (auto [label, box] : {std::pair{&sourceLabel, &sourceBox}, std::pair{&qualityLabel, &qualityBox}}) {
        auto line = side.removeFromTop(28);
        label->setBounds(line.removeFromLeft(70));
        box->setBounds(line.reduced(0, 2));
        side.removeFromTop(8);
    }
}
