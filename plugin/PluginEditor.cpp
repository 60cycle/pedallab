#include "PluginEditor.h"

#include <BinaryData.h>

#include <algorithm>
#include <cmath>

namespace {
const juce::Colour kAmber(0xffeaa03c), kText(0xffe9e4d8), kDim(0xff8f8f94), kPanel(0xff222224), kInk(0xff141415);
constexpr float kLayoutWidth = 2370.0f;  // original coordinates for vector artwork and display typography
constexpr int kCacheFrames = 6;
const juce::String kDot = juce::String::fromUTF8("  ·  ");

juce::String hzText(double hz) {
    return hz >= 1000.0 ? juce::String(hz / 1000.0, 2) + " kHz" : juce::String(juce::roundToInt(hz)) + " Hz";
}

juce::Image loadResource(const juce::String& file) {
    int size = 0;
    const auto resource = file.replaceCharacter('.', '_').replaceCharacter('-', '_');
    if (const char* data = BinaryData::getNamedResource(resource.toRawUTF8(), size))
        return juce::ImageFileFormat::loadFrom(data, (size_t)size);
    return {};
}

juce::var manifest() {
    int size = 0;
    if (const char* data = BinaryData::getNamedResource("manifest_json", size))
        return juce::JSON::parse(juce::String::fromUTF8(data, size));
    return {};
}

juce::Rectangle<int> rectOf(const juce::var& layer) {
    const auto r = layer["rect"];
    return r.isArray() && r.size() == 4 ? juce::Rectangle<int>((int)r[0], (int)r[1], (int)r[2], (int)r[3])
                                        : juce::Rectangle<int>();
}

int frameFor(float proportion, int frames) {
    return juce::jlimit(0, juce::jmax(0, frames - 1), juce::roundToInt(proportion * (float)(frames - 1)));
}
}  // namespace

namespace ui {

// ---------------------------------------------------------------- Layer
Layer::Layer(const juce::String& n, juce::Rectangle<int> r, int f, int featherPixels)
    : rect(r), frames(f), name(n), feather(juce::jmax(1, featherPixels)) {}

const juce::Image& Layer::frame(int index) {
    index = juce::jlimit(0, juce::jmax(0, frames - 1), index);
    if (auto it = cache.find(index); it != cache.end()) return it->second;

    auto decoded = loadResource(name + "_" + juce::String(index).paddedLeft('0', 3) + ".jpg");
    juce::Image img(juce::Image::ARGB, juce::jmax(1, decoded.getWidth()), juce::jmax(1, decoded.getHeight()), true);
    if (decoded.isValid()) {
        // Soft alpha ramp at the edges: any render noise difference to the background fades out.
        const int w = img.getWidth(), h = img.getHeight();
        juce::Image::BitmapData src(decoded, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dst(img, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y) {
            const int dy = juce::jmin(y, h - 1 - y);
            for (int x = 0; x < w; ++x) {
                const int d = juce::jmin(dy, x, w - 1 - x);
                const float a = juce::jmin(1.0f, (float)d / (float)feather);
                dst.setPixelColour(x, y, src.getPixelColour(x, y).withAlpha(a));
            }
        }
    }
    recent.push_back(index);
    if ((int)recent.size() > kCacheFrames) {
        cache.erase(recent.front());
        recent.erase(recent.begin());
    }
    return cache[index] = img;
}

// ---------------------------------------------------------------- controls
void HiddenSlider::mouseUp(const juce::MouseEvent& e) {
    juce::Slider::mouseUp(e);
    if (onClick && e.mouseWasClicked() && !e.mods.isPopupMenu()) onClick();
}

ThreeWayToggle::ThreeWayToggle(juce::RangedAudioParameter& param)
    : attachment(param, [this](float v) {
          current = juce::jlimit(0, 2, juce::roundToInt(v));
          if (onMoved) onMoved(userMove);
      }) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    attachment.sendInitialUpdate();
}

void ThreeWayToggle::moveTo(int target) {
    target = juce::jlimit(0, 2, target);
    if (target == current) return;
    userMove = true;
    attachment.setValueAsCompleteGesture((float)target);
    userMove = false;
}

void ThreeWayToggle::mouseDown(const juce::MouseEvent&) { dragStart = current; }

void ThreeWayToggle::mouseDrag(const juce::MouseEvent& e) {
    // up = toward the top position, one step per third of the toggle's height
    const float step = juce::jmax(8.0f, (float)getHeight() / 3.0f);
    moveTo(dragStart + juce::roundToInt((float)e.getDistanceFromDragStartY() / step));
}

void ThreeWayToggle::mouseUp(const juce::MouseEvent& e) {
    if (!e.mouseWasClicked()) return;  // it was a drag
    // vertical toggle: top, middle, bottom (the LEDs beside it are clickable too)
    const float third = (float)getHeight() / 3.0f;
    moveTo(e.position.y < third ? 0 : e.position.y > 2.0f * third ? 2 : 1);
}

void ThreeWayToggle::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) {
    // wheel up = toward the top position, one position per notch
    const float dy = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
    if (dy == 0.0f) return;
    if (!wheel.isSmooth) {
        wheelAccum = 0.0f;
        moveTo(current + (dy > 0.0f ? -1 : 1));
        return;
    }
    if ((dy > 0.0f) != (wheelAccum > 0.0f)) wheelAccum = 0.0f;  // direction changed
    wheelAccum += dy;
    constexpr float stepSize = 0.25f;
    if (std::abs(wheelAccum) < stepSize) return;
    moveTo(current + (wheelAccum > 0.0f ? -1 : 1));
    wheelAccum = 0.0f;
}

Footswitch::Footswitch(juce::RangedAudioParameter& param)
    : attachment(param, [this](float v) {
          on = v > 0.5f;
          if (onChanged) onChanged(userMove);
      }) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    attachment.sendInitialUpdate();
}

int Footswitch::advanceFrame() {
    // Complete even a short tap. Each depth has a pair of frames for the LED.
    if (descending) {
        depth = juce::jmin(4, depth + 1);
        descending = depth < 4;
    } else if (!held && depth > 0) {
        --depth;
    }
    return 2 * depth + (on ? 1 : 0);
}

void Footswitch::mouseDown(const juce::MouseEvent& e) {
    if (!e.mods.isPopupMenu() && e.mods.isLeftButtonDown())
        held = descending = true;
}

void Footswitch::mouseUp(const juce::MouseEvent& e) {
    if (!held) return;
    held = false;
    if (!getLocalBounds().contains(e.getPosition()) || e.mods.isPopupMenu()) {
        descending = false;
        return;
    }
    userMove = true;
    attachment.setValueAsCompleteGesture(on ? 0.0f : 1.0f);
    userMove = false;
}

// ---------------------------------------------------------------- settings
SettingsPanel::SettingsPanel(WahLabProcessor& p) : processor(p) {
    title.setText("Expression pedal", juce::dontSendNotification);
    title.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, kText);
    qualityLabel.setText("Quality", juce::dontSendNotification);
    qualityLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    qualityLabel.setColour(juce::Label::textColourId, kText);
    cpuLabel.setJustificationType(juce::Justification::centredRight);
    cpuLabel.setTooltip("How much of the time the audio allows this instance takes to run (on one core). "
                        "Quality is what changes it most.");
    processor.holdCpuMeter(true);  // timed only while this panel is open
    for (auto* l : {&rangeStatus, &midiStatus, &cpuLabel}) {
        l->setFont(juce::FontOptions(12.5f));
        l->setColour(juce::Label::textColourId, kDim);
        l->setMinimumHorizontalScale(0.75f);
    }
    for (auto* c : std::initializer_list<juce::Component*>{&title, &qualityLabel, &rangeStatus, &midiStatus,
                                                           &learnButton, &invertButton, &resetButton, &quality,
                                                           &devButton, &cpuLabel})
        addAndMakeVisible(c);
    for (auto* b : {&learnButton, &invertButton, &resetButton, &devButton}) {
        b->setColour(juce::TextButton::buttonColourId, kInk);
        b->setColour(juce::TextButton::buttonOnColourId, kAmber);
        b->setColour(juce::TextButton::textColourOffId, kText);
        b->setColour(juce::TextButton::textColourOnId, kInk);
    }
    learnButton.setTooltip("Usually not needed: any expression pedal is picked up and calibrated automatically. "
                           "Learn fixes it exactly: click, rock the pedal fully heel to toe a couple of times, "
                           "click Done.");
    invertButton.setTooltip("Swap heel and toe, for pedals that send the reverse direction.");
    resetButton.setTooltip("Back to automatic: any expression pedal, range calibrated as you play.");
    invertButton.setClickingTogglesState(true);
    invertAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts, "invert",
                                                                                      invertButton);
    learnButton.onClick = [this] {
        if (processor.pedalInput.learning.load()) {
            if (!processor.finishLearn()) learnFailedTicks = 45;  // ~3 s message
        } else {
            processor.startLearn();
            learnFailedTicks = 0;
        }
    };
    resetButton.onClick = [this] { processor.resetPedalSetup(); };
    devButton.setTooltip("For dialing a model in by ear: its pedal travel and part values, in a window of its own.");
    devButton.onClick = [this] {
        // The callout is modal: left open, it blocks the dev window's close button (JUCE ignores
        // a window manager close for a window blocked by a modal component). dismiss() is async.
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        if (onDev) onDev();
    };

    quality.addItemList(processor.apvts.getParameter("quality")->getAllValueStrings(), 1);
    quality.setColour(juce::ComboBox::backgroundColourId, kInk);
    quality.setColour(juce::ComboBox::textColourId, kText);
    quality.setColour(juce::ComboBox::arrowColourId, kAmber);
    const juce::String qualityTip = "How fast the circuit runs inside the plugin. High is the most faithful, with the "
                                    "least harshness when driven hard. Normal uses less CPU: pick it for many "
                                    "instances or a busy machine.";
    quality.setTooltip(qualityTip);
    qualityLabel.setTooltip(qualityTip);
    qualityAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, "quality",
                                                                                         quality);
    setSize(300, 236);
    startTimerHz(15);
    timerCallback();
}

SettingsPanel::~SettingsPanel() { processor.holdCpuMeter(false); }

void SettingsPanel::paint(juce::Graphics& g) { g.fillAll(kPanel); }

void SettingsPanel::resized() {
    auto r = getLocalBounds().reduced(14, 10);
    title.setBounds(r.removeFromTop(22));
    auto row = r.removeFromTop(26);
    const int w = row.getWidth() / 3;
    learnButton.setBounds(row.removeFromLeft(w).withTrimmedRight(3));
    invertButton.setBounds(row.removeFromLeft(w).reduced(3, 0));
    resetButton.setBounds(row.withTrimmedLeft(3));
    r.removeFromTop(4);
    rangeStatus.setBounds(r.removeFromTop(20));
    midiStatus.setBounds(r.removeFromTop(20));
    r.removeFromTop(10);
    auto qualityRow = r.removeFromTop(22);
    cpuLabel.setBounds(qualityRow.removeFromRight(110));
    qualityLabel.setBounds(qualityRow);
    quality.setBounds(r.removeFromTop(26));
    r.removeFromTop(14);
    devButton.setBounds(r.removeFromTop(26).removeFromLeft(120));
}

void SettingsPanel::timerCallback() {
    if (cpuTicks-- <= 0) {  // a few times a second: readable, not flickering
        cpuTicks = 4;
        cpuLabel.setText("CPU " + juce::String(processor.cpuLoad() * 100.0, 1) + " %", juce::dontSendNotification);
    }
    auto& in = processor.pedalInput;
    const bool learning = in.learning.load();
    learnButton.setButtonText(learning ? "Done" : "Learn");
    learnButton.setToggleState(learning, juce::dontSendNotification);
    invertButton.setEnabled(!learning);
    resetButton.setEnabled(!learning);
    if (learning) {
        const int best = in.learnBest.load();
        if (best >= 0 && in.learnBestCount.load() >= 3) {
            rangeStatus.setText("Rock heel to toe...  seen " + juce::String(in.learnBestLow.load()) + "-" +
                                    juce::String(in.learnBestHigh.load()) + " of 127",
                                juce::dontSendNotification);
            midiStatus.setText("Found MIDI CC " + juce::String(best % 128) + ", channel " + juce::String(best / 128 + 1),
                               juce::dontSendNotification);
        } else if (in.learnExprHigh.load() >= in.learnExprLow.load()) {
            rangeStatus.setText("Rock heel to toe...  seen " +
                                    juce::String(juce::roundToInt(in.learnExprLow.load() * 100.0f)) + "-" +
                                    juce::String(juce::roundToInt(in.learnExprHigh.load() * 100.0f)) + "%",
                                juce::dontSendNotification);
            midiStatus.setText("Found: Expression parameter", juce::dontSendNotification);
        } else {
            rangeStatus.setText("Rock heel to toe, then click Done", juce::dontSendNotification);
            midiStatus.setText("Waiting for MIDI or the Expression parameter...", juce::dontSendNotification);
        }
    } else if (learnFailedTicks > 0) {
        --learnFailedTicks;
        rangeStatus.setText("Pedal barely moved: nothing changed", juce::dontSendNotification);
        midiStatus.setText(processor.midiText(), juce::dontSendNotification);
    } else {
        rangeStatus.setText(processor.rangeText(), juce::dontSendNotification);
        midiStatus.setText(processor.midiText(), juce::dontSendNotification);
    }
}

}  // namespace ui

// ---------------------------------------------------------------- editor
namespace {
struct KnobSpec {
    const char* layer;
    const char* param;
    const char* label;
    int sensitivity;  // pixels of drag for the whole range
    const char* tooltip;
};

// Every rendered knob on a parameter (the MODEL knob is not a parameter: see the editor).
const KnobSpec kKnobs[] = {
    {"knob_input", "input", "DRIVE", 180,
     "Drive: how hard the signal hits the wah's transistor. 0 dB is clean (full scale = 1 V, a hot single coil); "
     "turning up adds the circuit's own grit. Loudness is compensated, but heavy drive compresses."},
    {"knob_response", "response", "RESPONSE", 120,
     "Pedal response: how the sweep follows the pedal. ORIG: the circuit's own pot taper, like the real pedal. "
     "EVEN: the peak moves evenly in pitch over the whole travel. LIN: the pot turns evenly. HEEL / TOE: more of the "
     "sweep near that end."},
    {"knob_q", "q", "Q", 180,
     "Resonance: how sharp and vocal the peak is. Centre is the circuit as built; left is smoother, right is "
     "sharper and more nasal."},
    {"knob_range", "range", "RANGE", 180,
     "Moves the whole sweep down or up, in semitones (a different inductor). Centre is the circuit as built."},
    {"knob_output", "output", "LEVEL", 180, "Output level."},
    {"knob_boost", "boostdb", "BOOST", 180, "How much the BOOST footswitch adds: a clean gain after the wah."},
    {"knob_sens", "sens", "SENS", 180,
     "Envelope sensitivity: how little playing it takes to open the wah. Higher reacts to quieter playing."},
    {"knob_depth", "depth", "DEPTH", 180,
     "How far the auto-wah moves the pedal. Right (UP): from the heel toward the toe as you play harder, or as "
     "the LFO rises. Left (DN): from the toe toward the heel. Centre: no movement."},
    {"knob_attack", "attack", "ATTACK", 180, "How fast the envelope opens the wah when you pick."},
    {"knob_release", "release", "RELEASE", 180, "How fast the envelope lets the wah fall back."},
    {"knob_rate", "rate", "RATE", 180, "LFO speed."},
};

constexpr juce::uint32 kValueMillis = 1500;  // how long a turned control's value stays on the display

float toDb(float peak) { return peak > 1e-5f ? juce::Decibels::gainToDecibels(peak) : -100.0f; }
}  // namespace

WahLabEditor::WahLabEditor(WahLabProcessor& p) : AudioProcessorEditor(&p), processor(p) {
    const auto man = manifest();
    const auto size = man["size"];
    artSize = {size.isArray() ? (int)size[0] : 3840, size.isArray() ? (int)size[1] : 2576};
    artScale = (float)artSize.x / kLayoutWidth;
    background = loadResource("background.jpg");
    // Print the wordmark once at art resolution, between the two switch patches.
    if (auto logo = juce::Drawable::createFromImageData(BinaryData::wahlab_svg, BinaryData::wahlab_svgSize)) {
        const int pad = juce::roundToInt(3.0f * artScale);
        const auto mark = (juce::Rectangle<float>{786, 1327, 355, 52} * artScale).toNearestInt();
        const auto bounds = mark.expanded(pad);
        juce::Image ink(juce::Image::ARGB, bounds.getWidth(), bounds.getHeight(), true);
        {
            juce::Graphics g(ink);
            logo->drawWithin(g, ink.getBounds().reduced(pad).toFloat(), juce::RectanglePlacement::centred, 0.91f);
        }
        juce::ImageConvolutionKernel blur(2 * pad + 1);
        blur.createGaussianBlur(0.9f * artScale);
        blur.applyToImage(ink, ink.createCopy(), ink.getBounds());
        juce::Graphics(background).drawImageAt(ink, bounds.getX(), bounds.getY());
    }
    layers = man["layers"];
    auto layer = [this](const char* id) {
        const auto l = layers[id];
        return ui::Layer(id, rectOf(l), (int)l["frames"], juce::roundToInt(10.0f * artScale));
    };
    pedalLayer = layer("pedal");
    modelLayer = layer("knob_model");
    displayArt = rectOf(layers["display"]);

    pedal.setSliderStyle(juce::Slider::LinearVertical);
    pedal.setMouseDragSensitivity(260);
    pedal.setTooltip("Drag up for toe, down for heel, or scroll. Any MIDI expression pedal works too (gear, top "
                     "right). With AUTO on, the auto-wah moves it.");
    pedalAtt = std::make_unique<SliderAttachment>(processor.apvts, "pedal", pedal);

    for (const auto& spec : kKnobs) {
        auto k = std::make_unique<Knob>();
        k->layer = layer(spec.layer);
        k->label = spec.label;
        auto& sl = k->slider;
        sl.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        sl.setMouseDragSensitivity(spec.sensitivity);
        sl.setTooltip(juce::String(spec.tooltip) + " Double-click to reset.");
        k->attachment = std::make_unique<SliderAttachment>(processor.apvts, spec.param, sl);
        auto* param = processor.apvts.getParameter(spec.param);
        sl.setDoubleClickReturnValue(true, param->convertFrom0to1(param->getDefaultValue()));
        sl.onValueChange = [this, raw = k.get(), param] {
            if (raw->slider.isMouseOverOrDragging())  // the user, not automation
                showValue(raw->label, param->getText(param->convertTo0to1((float)raw->slider.getValue()), 32));
        };
        knobs.push_back(std::move(k));
    }

    const int nModels = (int)wah::models::all().size();
    model.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    model.setRange(0.0, (double)juce::jmax(1, nModels - 1), 1.0);
    model.setMouseDragSensitivity(140);
    model.setTooltip("Which wah circuit to simulate. Turn it, or click it or the display for the list.");
    model.onValueChange = [this] {
        const auto all = wah::models::all();
        const int k = juce::roundToInt(model.getValue());
        if (k >= 0 && k < (int)all.size() && all[(size_t)k] != &processor.model()) processor.setModel(*all[(size_t)k]);
    };
    model.onClick = [this] { showModelMenu(); };

    for (auto* s : {&pedal, &model}) addAndMakeVisible(*s);
    for (auto& k : knobs) addAndMakeVisible(k->slider);
    for (auto* s : std::initializer_list<juce::Slider*>{&pedal, &model}) {
        s->setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s->setScrollWheelEnabled(true);
        s->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    for (auto& k : knobs) {
        k->slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        k->slider.setScrollWheelEnabled(true);
        k->slider.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    auto addToggle = [&](const char* id, const char* param, const char* label, const char* tip) {
        auto t = std::make_unique<Toggle>();
        t->layer = layer(id);
        auto* prm = processor.apvts.getParameter(param);
        t->control = std::make_unique<ui::ThreeWayToggle>(*prm);
        t->control->setTooltip(tip);
        t->control->onMoved = [this, raw = t.get(), prm, label = juce::String(label)](bool byUser) {
            repaint(toScreen(raw->layer.rect));
            if (byUser) showValue(label, prm->getCurrentValueAsText());
        };
        addAndMakeVisible(*t->control);
        toggles.push_back(std::move(t));
    };
    addToggle("toggle_source", "source", "SOURCE",
              "Source: BUF = buffered or line level, SC = vintage single coil, HB = vintage humbucker. The wah's input "
              "reacts to the guitar's pickups. Drag or click.");
    addToggle("toggle_auto", "auto", "AUTO",
              "Auto-wah: OFF = the pedal; ENV = your playing dynamics move the wah (SENS, ATTACK, RELEASE); LFO = it "
              "moves by itself (RATE). DEPTH sets how far, and which way. Drag or click.");

    auto addSwitch = [&](const char* id, const char* param, const char* label, const char* tip) {
        auto sw = std::make_unique<Switch>();
        sw->layer = layer(id);
        sw->control = std::make_unique<ui::Footswitch>(*processor.apvts.getParameter(param));
        sw->control->setTooltip(tip);
        sw->control->onChanged = [this, raw = sw.get(), label = juce::String(label)](bool byUser) {
            repaint(toScreen(raw->layer.rect));
            if (byUser) showValue(label, raw->control->isOn() ? "ON" : "OFF");
        };
        addAndMakeVisible(*sw->control);
        switches.push_back(std::move(sw));
    };
    addSwitch("footswitch_wah", "wahon", "WAH", "Wah on / off. Off is a clean bypass.");
    addSwitch("footswitch_boost", "boost", "BOOST", "Boost on / off: adds the BOOST knob's gain after the wah.");

    // a model's extra knob: a row on the display, there only for that model
    extraKnob.setSliderStyle(juce::Slider::LinearHorizontal);
    extraKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    extraKnob.setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    extraKnob.setScrollWheelEnabled(true);
    extraKnob.setVelocityBasedMode(false);
    extraKnob.setSliderSnapsToMousePosition(false);
    extraKnob.setTooltip("Contour: the peak of the Contour mode, clockwise higher (about 470 Hz to "
                         "3.3 kHz). Drag, or scroll. Double-click to reset.");
    extraKnobAtt = std::make_unique<SliderAttachment>(processor.apvts, "contour", extraKnob);
    extraKnob.setDoubleClickReturnValue(true, 0.5);
    extraKnob.onValueChange = [this] { repaint(toScreen(displayArt)); };

    display.setTooltip("Click to choose the wah circuit.");
    display.onClick = [this] { showModelMenu(); };
    display.onHover = [this] { repaint(toScreen(displayArt)); };
    addAndMakeVisible(display);

    settings.setTooltip("Expression pedal and quality settings");
    settings.onClick = [this] { showSettings(); };
    settings.onHover = [this] { repaint(settings.getBounds()); };
    addAndMakeVisible(settings);
    addChildComponent(extraKnob);  // above the display

    setResizable(true, true);
    const double aspect = (double)artSize.x / (double)artSize.y;
    getConstrainer()->setFixedAspectRatio(aspect);
    setResizeLimits(711, 477, artSize.x, artSize.y);
    setSize(1185, 795);
    startTimerHz(30);
    timerCallback();
}

WahLabEditor::~WahLabEditor() = default;

juce::Rectangle<int> WahLabEditor::toScreen(juce::Rectangle<int> art) const {
    const float s = (float)getWidth() / (float)artSize.x;
    return art.toFloat().transformedBy(juce::AffineTransform::scale(s)).getSmallestIntegerContainer();
}

juce::Rectangle<float> WahLabEditor::gearArt() const {
    return {kLayoutWidth - 106.0f, 26.0f, 80.0f, 80.0f};  // on the floor, top right
}

int WahLabEditor::modelIndex() const {
    const auto all = wah::models::all();
    for (size_t k = 0; k < all.size(); ++k)
        if (all[k] == &processor.model()) return (int)k;
    return 0;
}

void WahLabEditor::resized() {
    pedal.setBounds(toScreen(pedalLayer.rect.reduced(pedalLayer.rect.getWidth() / 10, 0)));
    model.setBounds(toScreen(modelLayer.rect.reduced(modelLayer.rect.getWidth() / 5)));
    for (auto& k : knobs) k->slider.setBounds(toScreen(k->layer.rect.reduced(k->layer.rect.getWidth() / 5)));
    // the toggle's patch also holds its LEDs and names, all clickable
    for (auto& t : toggles) t->control->setBounds(toScreen(t->layer.rect.reduced(t->layer.rect.getHeight() / 8)));
    for (auto& sw : switches) sw->control->setBounds(toScreen(sw->layer.rect.reduced(sw->layer.rect.getWidth() / 8)));
    display.setBounds(toScreen(displayArt));
    settings.setBounds(toScreen((gearArt() * artScale).toNearestInt()));
    const auto extra = displayRows(true).extra;
    extraKnob.setBounds(toScreen((extra.expanded(0.0f, 4.0f) * artScale).getSmallestIntegerContainer()));
}

WahLabEditor::DisplayRows WahLabEditor::displayRows(bool withExtra) const {
    auto r = (displayArt.toFloat() / artScale).reduced(16.0f, 10.0f);
    DisplayRows rows;
    if (withExtra) {  // tighter, to make room for the extra knob's row
        rows.top = r.removeFromTop(38.0f);
        r.removeFromTop(2.0f);
        rows.mid = r.removeFromTop(40.0f);
        r.removeFromTop(4.0f);
        rows.meters = r.removeFromTop(26.0f);
        r.removeFromTop(8.0f);
        rows.extra = r.removeFromTop(28.0f);
    } else {
        rows.top = r.removeFromTop(44.0f);
        r.removeFromTop(6.0f);
        rows.mid = r.removeFromTop(48.0f);
        r.removeFromTop(6.0f);
        rows.meters = r.removeFromTop(30.0f);
    }
    return rows;
}

void WahLabEditor::showValue(const juce::String& label, const juce::String& value) {
    valueLabel = label;
    valueText = value;
    valueUntil = juce::Time::getMillisecondCounter() + kValueMillis;
    repaint(toScreen(displayArt));
}

void WahLabEditor::timerCallback() {
    auto changed = [this](int& shown, int now, const ui::Layer& l) {
        if (now != shown) {
            shown = now;
            repaint(toScreen(l.rect));
        }
    };
    changed(shownPedal, frameFor(processor.getEffectivePedal(), pedalLayer.frames), pedalLayer);
    for (auto& k : knobs)
        changed(k->shown, frameFor((float)k->slider.valueToProportionOfLength(k->slider.getValue()), k->layer.frames),
                k->layer);
    for (auto& t : toggles) changed(t->shown, t->control->index(), t->layer);
    for (auto& sw : switches) changed(sw->shown, sw->control->advanceFrame(), sw->layer);

    const auto& m = processor.model();
    const auto displayRect = toScreen(displayArt);
    if (&m != shownModelPtr) {  // also after the host restored a project
        shownModelPtr = &m;
        model.setValue(modelIndex(), juce::dontSendNotification);
        extraKnob.setVisible(m.knobName != nullptr);
        repaint(displayRect);
    }
    const int nModels = (int)wah::models::all().size();
    changed(shownModel, frameFor(nModels > 1 ? (float)modelIndex() / (float)(nModels - 1) : 0.0f, modelLayer.frames),
            modelLayer);

    const double peak = processor.displayPeakHz();
    if (std::abs(peak - shownPeak) > 0.5) {
        shownPeak = peak;
        repaint(displayRect);
    }
    const bool wahOn = processor.apvts.getRawParameterValue("wahon")->load() > 0.5f;
    if (wahOn != shownWahOn) {
        shownWahOn = wahOn;
        repaint(displayRect);
    }
    // meters: jump up to a new peak, fall at 30 dB/s
    auto meter = [&](float& shown, float peakNow) {
        const float next = juce::jmax(toDb(peakNow), shown - 1.0f);
        if (std::abs(next - shown) > 0.05f) repaint(displayRect);
        shown = juce::jmax(-100.0f, next);
    };
    meter(meterIn, processor.takeInputPeak());
    meter(meterOut, processor.takeOutputPeak());
    if (valueUntil != 0 && juce::Time::getMillisecondCounter() > valueUntil) {
        valueUntil = 0;
        repaint(displayRect);
    }
}

void WahLabEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff58585b));
    const float s = (float)getWidth() / (float)artSize.x;
    g.addTransform(juce::AffineTransform::scale(s));
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    if (background.isValid()) g.drawImageAt(background, 0, 0);

    auto draw = [&g](ui::Layer& l, int frame) {
        if (l.frames > 0 && frame >= 0) g.drawImageAt(l.frame(frame), l.rect.getX(), l.rect.getY());
    };
    draw(pedalLayer, shownPedal);
    draw(modelLayer, shownModel);
    for (auto& k : knobs) draw(k->layer, k->shown);
    for (auto& t : toggles) draw(t->layer, t->shown);
    for (auto& sw : switches) draw(sw->layer, sw->shown);

    // Vector overlays use the original layout units, independent of the render resolution.
    g.addTransform(juce::AffineTransform::scale(artScale));
    if (!displayArt.isEmpty()) paintDisplay(g, displayArt.toFloat() / artScale);
    paintGear(g);
}

// The screen above the rocker, drawn over the rendered glass like a backlit amber LCD:
//   top:    the model (click for the list), or for a moment the control being turned and its value
//   middle: the resonant peak on a log scale over the model's heel-to-toe sweep, with its frequency
//   bottom: input and output level meters
void WahLabEditor::paintDisplay(juce::Graphics& g, juce::Rectangle<float> glass) {
    const auto& m = processor.tunedModel();  // the model, with the dev panel's travel
    const bool hover = display.isMouseOver(true);
    const auto amber = kAmber.brighter(0.15f);
    const float corner = 6.0f;

    // dark screen: near-black, a faint warm backlight rising from the bottom, inner shadow at the top
    g.setColour(juce::Colour(0xff0b0a09));
    g.fillRoundedRectangle(glass, corner);
    g.setGradientFill(juce::ColourGradient(amber.withAlpha(hover ? 0.16f : 0.10f), glass.getCentreX(),
                                           glass.getBottom(), amber.withAlpha(0.0f), glass.getCentreX(),
                                           glass.getY() + glass.getHeight() * 0.25f, true));
    g.fillRoundedRectangle(glass, corner);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.7f), glass.getX(), glass.getY(),
                                           juce::Colours::black.withAlpha(0.0f), glass.getX(), glass.getY() + 14.0f, false));
    g.fillRoundedRectangle(glass, corner);
    g.setColour(hover ? amber.withAlpha(0.35f) : juce::Colours::white.withAlpha(0.06f));  // lit edge of the glass
    g.drawRoundedRectangle(glass.reduced(0.75f), corner, 1.5f);

    // glowing text: the glyph outline, a soft amber halo behind it, then the fill
    auto glowText = [&g](const juce::String& text, juce::Rectangle<float> box, float height, bool bold,
                         juce::Justification just, juce::Colour colour) {
        juce::GlyphArrangement ga;
        const juce::Font font(juce::FontOptions(height, bold ? juce::Font::bold : juce::Font::plain));
        ga.addFittedText(font, text, box.getX(), box.getY(), box.getWidth(), box.getHeight(), just, 1, 0.6f);
        juce::Path path;
        ga.createPath(path);
        juce::DropShadow(colour.withAlpha(0.55f * colour.getFloatAlpha()), 10, {}).drawForPath(g, path);
        g.setColour(colour);
        g.fillPath(path);
    };
    const auto dim = amber.withAlpha(0.8f);

    const bool withExtra = m.knobName != nullptr;
    const auto rows = displayRows(withExtra);
    // top row: model name and a menu arrow, or the control being turned
    auto top = rows.top;
    if (valueUntil != 0) {
        glowText(valueLabel, top.removeFromLeft(top.getWidth() * 0.42f), 22.0f, false, juce::Justification::centredLeft,
                 dim);
        glowText(valueText, top, 30.0f, true, juce::Justification::centredRight, amber);
    } else {
        juce::Path arrow;  // ▾: the display is a menu
        const auto ab = top.removeFromRight(20.0f).withSizeKeepingCentre(14.0f, 9.0f);
        arrow.addTriangle(ab.getX(), ab.getY(), ab.getRight(), ab.getY(), ab.getCentreX(), ab.getBottom());
        g.setColour(hover ? amber : dim);
        g.fillPath(arrow);
        glowText(juce::String::fromUTF8(m.name).toUpperCase(), top.withTrimmedRight(6.0f), 26.0f, false,
                 juce::Justification::centredLeft, amber);
    }

    // middle: peak frequency on the right, the scale 100 Hz .. 5 kHz to its left: a thin lit line
    // with decade ticks, the model's sweep as a brighter band, a glowing dot at the current peak
    auto mid = rows.mid;
    const double peak = shownPeak;
    const auto readout = mid.removeFromRight(104.0f);
    if (!shownWahOn) glowText("BYPASS", readout, 22.0f, true, juce::Justification::centredRight, dim);
    else if (peak > 0.0) glowText(hzText(peak), readout, 26.0f, true, juce::Justification::centredRight, amber);
    const auto bar = mid.withTrimmedRight(14.0f);
    const double lo = std::log(100.0), hi = std::log(5000.0);
    auto xAt = [&](double hz) {
        return bar.getX() + bar.getWidth() * (float)juce::jlimit(0.0, 1.0, (std::log(hz) - lo) / (hi - lo));
    };
    const float axis = bar.getCentreY();
    g.setColour(amber.withAlpha(0.45f));
    g.fillRect(bar.getX(), axis - 0.75f, bar.getWidth(), 1.5f);
    for (const int hz : {100, 200, 500, 1000, 2000, 5000}) {  // decade marks, no labels
        const float h = (hz == 100 || hz == 5000) ? 18.0f : hz == 1000 ? 14.0f : 10.0f;
        g.fillRect(xAt((double)hz) - 0.75f, axis - h / 2.0f, 1.5f, h);
    }
    const double shift = processor.rangeShift();  // Range moves the whole sweep
    const double heel = m.peakHzAt(m.pedalToPot(0.0)) * shift, toe = m.peakHzAt(m.pedalToPot(1.0)) * shift;
    if (heel > 0.0 && toe > 0.0) {
        const float x0 = xAt(std::min(heel, toe)), x1 = xAt(std::max(heel, toe));
        juce::Path band;
        band.addRoundedRectangle(x0, axis - 3.5f, juce::jmax(7.0f, x1 - x0), 7.0f, 3.5f);
        juce::DropShadow(amber.withAlpha(0.35f), 8, {}).drawForPath(g, band);
        g.setColour(amber.withAlpha(0.55f));
        g.fillPath(band);
    }
    if (peak > 0.0) {
        const float x = xAt(peak);
        const float a = shownWahOn ? 1.0f : 0.35f;
        g.setGradientFill(juce::ColourGradient(amber.withAlpha(0.45f * a), x, axis, amber.withAlpha(0.0f), x + 16.0f,
                                               axis, true));
        g.fillEllipse(juce::Rectangle<float>(32.0f, 32.0f).withCentre({x, axis}));
        g.setColour(amber.brighter(0.4f).withAlpha(a));
        g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({x, axis}));
    }

    // bottom: IN and OUT meters, -60 .. 0 dBFS, segmented like an LED bar, the level in dB after it
    auto meters = rows.meters;
    auto meterRow = [&](juce::Rectangle<float> box, const char* name, float db) {
        glowText(name, box.removeFromLeft(44.0f), 20.0f, true, juce::Justification::centredLeft, dim);
        glowText(db > -99.0f ? juce::String(juce::roundToInt(db)) : juce::String::fromUTF8("–"),
                 box.removeFromRight(42.0f), 21.0f, false, juce::Justification::centredRight,
                 db > -0.5f ? juce::Colour(0xffff5a3c) : amber);
        const auto seg = box.reduced(4.0f, 0.0f).withSizeKeepingCentre(box.getWidth() - 8.0f, 9.0f);
        const int n = 12;
        const float w = seg.getWidth() / (float)n;
        const float lit = (db + 60.0f) / 60.0f * (float)n;
        for (int i = 0; i < n; ++i) {
            const auto cell = juce::Rectangle<float>(seg.getX() + w * (float)i, seg.getY(), w - 2.0f, seg.getHeight());
            const bool on = (float)i < lit;
            const auto c = i >= n - 1 ? juce::Colour(0xffff5a3c) : amber;  // the last cell: 0 dB
            g.setColour(on ? c : c.withAlpha(0.10f));
            g.fillRoundedRectangle(cell, 1.5f);
        }
    };
    meterRow(meters.removeFromLeft(meters.getWidth() * 0.5f).withTrimmedRight(8.0f), "IN", meterIn);
    meterRow(meters.withTrimmedLeft(8.0f), "OUT", meterOut);

    // the model's extra knob: its name, a lit track with a dot to drag, its value
    if (withExtra) {
        auto row = rows.extra;
        const bool active = extraKnob.isMouseOverOrDragging();
        glowText(juce::String::fromUTF8(m.knobName), row.removeFromLeft(124.0f), 21.0f, true,
                 juce::Justification::centredLeft, active ? amber : dim);
        const float v = (float)extraKnob.valueToProportionOfLength(extraKnob.getValue());
        glowText(juce::String(juce::roundToInt(v * 100.0f)) + " %", row.removeFromRight(64.0f), 21.0f, false,
                 juce::Justification::centredRight, amber);
        const auto track = row.reduced(8.0f, 0.0f);
        const float y = track.getCentreY(), x = track.getX() + track.getWidth() * v;
        g.setColour(amber.withAlpha(0.3f));
        g.fillRoundedRectangle(track.getX(), y - 1.5f, track.getWidth(), 3.0f, 1.5f);
        g.setColour(amber.withAlpha(0.7f));
        g.fillRoundedRectangle(track.getX(), y - 1.5f, x - track.getX(), 3.0f, 1.5f);
        g.setGradientFill(juce::ColourGradient(amber.withAlpha(0.45f), x, y, amber.withAlpha(0.0f), x + 14.0f, y, true));
        g.fillEllipse(juce::Rectangle<float>(28.0f, 28.0f).withCentre({x, y}));
        g.setColour(amber.brighter(active ? 0.6f : 0.4f));
        g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({x, y}));
    }

    // faint reflection across the top half of the glass
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.045f), glass.getX(), glass.getY(),
                                           juce::Colours::white.withAlpha(0.0f), glass.getX(), glass.getCentreY(), false));
    g.fillRoundedRectangle(glass.reduced(2.0f), corner);
}

void WahLabEditor::paintGear(juce::Graphics& g) {
    const bool hover = settings.isMouseOver();
    const auto disc = gearArt();
    const auto r = disc.reduced(14.0f);
    const auto c = r.getCentre();
    juce::Path gear;
    const int teeth = 8;
    const float ro = r.getWidth() * 0.46f, ri = ro * 0.74f;
    for (int i = 0; i < teeth * 2; ++i) {
        const float a0 = juce::MathConstants<float>::twoPi * (float)i / (float)(teeth * 2);
        const float a1 = juce::MathConstants<float>::twoPi * (float)(i + 1) / (float)(teeth * 2);
        const float rad = (i % 2 == 0) ? ro : ri;
        const auto p0 = c.getPointOnCircumference(rad, a0), p1 = c.getPointOnCircumference(rad, a1);
        if (i == 0) gear.startNewSubPath(p0);
        else gear.lineTo(p0);
        gear.lineTo(p1);
    }
    gear.closeSubPath();
    gear.addEllipse(juce::Rectangle<float>(ro * 0.8f, ro * 0.8f).withCentre(c));
    gear.setUsingNonZeroWinding(false);

    // Dark badge so the gear reads against the busy wood floor.
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillEllipse(disc.translated(0.0f, 3.0f));
    g.setColour(kInk.withAlpha(0.85f));
    g.fillEllipse(disc);
    g.setColour(hover ? kAmber.withAlpha(0.85f) : juce::Colours::white.withAlpha(0.12f));
    g.drawEllipse(disc.reduced(0.75f), 1.5f);

    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillPath(gear, juce::AffineTransform::translation(0.0f, 2.0f));
    g.setColour(hover ? kAmber.brighter(0.15f) : kText);
    g.fillPath(gear);
}

void WahLabEditor::showModelMenu() {
    juce::PopupMenu menu;
    const auto all = wah::models::all();
    for (size_t k = 0; k < all.size(); ++k)
        menu.addItem((int)k + 1, juce::String::fromUTF8(all[k]->name), true, all[k] == &processor.model());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&display), [this](int id) {
        const auto models = wah::models::all();
        if (id > 0 && id <= (int)models.size()) processor.setModel(*models[(size_t)id - 1]);
    });
}

void WahLabEditor::showSettings() {
    auto panel = std::make_unique<ui::SettingsPanel>(processor);
    panel->onDev = [this] { showDev(); };
    juce::CallOutBox::launchAsynchronously(std::move(panel), settings.getBounds(), this);
}

void WahLabEditor::showDev() {
    if (devWindow == nullptr) devWindow = std::make_unique<ui::DevWindow>(processor);
    devWindow->setVisible(true);
    devWindow->toFront(true);
}
