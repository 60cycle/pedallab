#include "PluginEditor.h"

#include <cmath>

#include "Screen.h"
#include "Theme.h"

namespace {
struct KnobSpec {
    const char* layer;
    const char* param;
    const char* label;  // as printed on the pedal
    int role;           // the model's knob (FuzzModel::knobs), or -1
    const char* tooltip;
};

// Every rendered knob on a parameter (the MODEL knob is not a parameter: see the editor). The
// pedal's own knobs are printed by role; the display names them as the model does. A model's
// third knob, Tone, is on the display.
const KnobSpec kKnobs[] = {
    {"knob_input", params::id::drive, "DRIVE", -1,
     "Drive: the level into the pedal. 0 dB takes full scale as 1 V, a hot single coil; turn it up for hotter "
     "pickups or a boost in front."},
    {"knob_guitarvol", params::id::guitarVolume, "GUITAR", -1,
     "Your guitar's volume knob, in front of the pedal: turn it down to clean the fuzz up. With SOURCE on BUF there "
     "is no guitar in front, so it does nothing."},
    {"knob_volume", params::id::volume, "VOLUME", 0, "The pedal's volume."},
    {"knob_fuzz", params::id::fuzz, "FUZZ", 1, "The pedal's fuzz: how much gain."},
    {"knob_output", params::id::output, "LEVEL", -1, "Output level, after the pedal."},
};

constexpr int kKnobDrag = 180;               // pixels of drag for a knob's whole range
constexpr juce::uint32 kValueMillis = 1500;  // how long a turned control's value stays on the display
const char* const kSourceNames[] = {"BUFFERED", "SINGLE COIL", "HUMBUCKER"};  // the Source choices, short

float toDb(float peak) { return peak > 1e-5f ? juce::Decibels::gainToDecibels(peak) : -100.0f; }

// A slider the art stands in for: no text box, the wheel turns it, the hand shows it is a control.
void prepareHidden(juce::Slider& s) {
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setScrollWheelEnabled(true);
    s.setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

// A parameter's value as the display shows it, with its unit.
juce::String displayText(juce::RangedAudioParameter& prm) {
    const auto unit = prm.getLabel();
    return prm.getCurrentValueAsText() + (unit.isEmpty() ? "" : " " + unit);
}
}  // namespace

FuzzLabEditor::FuzzLabEditor(FuzzLabProcessor& p)
    : AudioProcessorEditor(&p), proc(p), fuzzOn(p.apvts.getRawParameterValue(params::id::fuzzOn)) {
    const auto manifest = ui::loadManifest("manifest.json");
    layers = manifest["layers"];
    const auto size = manifest["size"];
    artSize = {size.isArray() ? (int)size[0] : 3840, size.isArray() ? (int)size[1] : 2576};
    artScale = (float)artSize.x / ui::kLayoutWidth;
    background = ui::loadImage("background.jpg");
    displayArt = ui::rectOf(layers["display"]);

    for (const auto& spec : kKnobs) addKnob(spec.layer, spec.param, spec.label, spec.role, spec.tooltip);

    modelArt.id = "knob_model";
    modelArt.frameNow = [this] {  // a position per model
        return juce::jmin(fuzz::models::indexOf(proc.model()), juce::jmax(0, modelArt.layer.frames - 1));
    };
    const int nModels = (int)fuzz::models::all().size();
    model.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    model.setRange(0.0, (double)juce::jmax(1, nModels - 1), 1.0);
    model.setMouseDragSensitivity(140);
    model.setTooltip("Which fuzz circuit to simulate. Turn it, or click it or the display for the list.");
    model.onValueChange = [this] {
        const auto all = fuzz::models::all();
        const int k = juce::roundToInt(model.getValue());
        if (k < (int)all.size()) proc.setModel(*all[(size_t)k]);
        else model.setValue(fuzz::models::indexOf(proc.model()), juce::dontSendNotification);
    };
    model.onClick = [this] { showModelMenu(); };
    prepareHidden(model);
    addAndMakeVisible(model);

    auto* sourceParam = proc.apvts.getParameter(params::id::source);
    sourceArt.id = "toggle_source";
    source = std::make_unique<ui::ThreeWayToggle>(*sourceParam);
    sourceArt.frameNow = [this] { return source->index(); };
    source->setTooltip("Source: what feeds the pedal. BUF = a buffered or line-level signal, SC = a vintage single "
                       "coil, HB = a vintage humbucker. A fuzz reacts strongly to the pickups and the guitar's "
                       "volume knob. Drag or click.");
    source->onMoved = [this](bool byUser) {
        repaint(toScreen(sourceArt.layer.rect));
        if (byUser) showValue("SOURCE", kSourceNames[juce::jlimit(0, 2, source->index())]);
    };
    addAndMakeVisible(*source);

    switchArt.id = "footswitch_fuzz";
    fuzzSwitch = std::make_unique<ui::Footswitch>(*proc.apvts.getParameter(params::id::fuzzOn));
    switchArt.frameNow = [this] { return fuzzSwitch->advanceFrame(); };
    fuzzSwitch->setTooltip("Fuzz on / off. Off is a clean bypass.");
    fuzzSwitch->onChanged = [this](bool byUser) {
        repaint(toScreen(switchArt.layer.rect));
        if (byUser) showValue("FUZZ", fuzzSwitch->isOn() ? "ON" : "OFF");
    };
    addAndMakeVisible(*fuzzSwitch);

    for (auto* a : {&modelArt, &sourceArt, &switchArt}) animated.push_back(a);
    for (auto* a : animated) a->layer = layerOf(a->id);

    display.setTooltip("Click to choose the fuzz circuit.");
    display.onClick = [this] { showModelMenu(); };
    display.onHover = [this] { repaint(toScreen(displayArt)); };
    addAndMakeVisible(display);

    tone.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    tone.setMouseDragSensitivity(kKnobDrag);
    tone.setTooltip("The pedal's tone. Drag or scroll; double-click to reset.");
    toneAttachment = std::make_unique<SliderAttachment>(proc.apvts, params::id::tone, tone);
    auto* toneParam = proc.apvts.getParameter(params::id::tone);
    tone.setDoubleClickReturnValue(true, toneParam->convertFrom0to1(toneParam->getDefaultValue()));
    tone.onDragStart = tone.onDragEnd = [this] { repaint(toScreen(displayArt)); };
    prepareHidden(tone);
    addChildComponent(tone);  // over the display; shown for models with a Tone

    settings.setTooltip("Quality, and the Guts: the circuit's parts");
    settings.onClick = [this] { showSettings(); };
    settings.onHover = [this] { repaint(settings.getBounds()); };
    addAndMakeVisible(settings);

    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio((double)artSize.x / (double)artSize.y);
    setResizeLimits(711, 477, artSize.x, artSize.y);
    setSize(1185, 795);
    startTimerHz(30);
    timerCallback();
}

FuzzLabEditor::~FuzzLabEditor() = default;

ui::Layer FuzzLabEditor::layerOf(const char* id) const {
    const auto l = layers[id];
    return ui::Layer(id, ui::rectOf(l), (int)l["frames"], juce::roundToInt(10.0f * artScale));
}

void FuzzLabEditor::addKnob(const char* layerId, const char* param, const char* label, int role,
                            const char* tooltip) {
    auto k = std::make_unique<Knob>();
    auto* raw = k.get();
    k->art.id = layerId;
    k->art.frameNow = [raw] {
        return ui::frameFor((float)raw->slider.valueToProportionOfLength(raw->slider.getValue()), raw->art.layer.frames);
    };
    k->label = label;
    k->role = role;
    auto& sl = k->slider;
    sl.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    sl.setMouseDragSensitivity(kKnobDrag);
    sl.setTooltip(juce::String(tooltip) + " Double-click to reset.");
    k->attachment = std::make_unique<SliderAttachment>(proc.apvts, param, sl);
    auto* prm = proc.apvts.getParameter(param);
    sl.setDoubleClickReturnValue(true, prm->convertFrom0to1(prm->getDefaultValue()));
    sl.onValueChange = [this, raw, prm] {
        if (!raw->slider.isMouseOverOrDragging()) return;  // automation, not the user
        const auto& m = proc.model();
        if (raw->role >= m.numKnobs()) {  // a knob on the art this model doesn't have (the Rangemaster's FUZZ)
            showValue(raw->label, "NO EFFECT");
            return;
        }
        const bool named = raw->role >= 0;
        showValue(named ? juce::String(m.knobs[(size_t)raw->role].name).toUpperCase() : raw->label, displayText(*prm));
    };
    prepareHidden(sl);
    addAndMakeVisible(sl);
    animated.push_back(&k->art);
    knobs.push_back(std::move(k));
}

juce::Rectangle<int> FuzzLabEditor::toScreen(juce::Rectangle<int> art) const {
    const float s = (float)getWidth() / (float)artSize.x;
    return art.toFloat().transformedBy(juce::AffineTransform::scale(s)).getSmallestIntegerContainer();
}

juce::Rectangle<float> FuzzLabEditor::glass() const { return displayArt.toFloat() / artScale; }

FuzzLabEditor::DisplayRows FuzzLabEditor::displayRows() const {
    DisplayRows rows;
    auto r = glass().reduced(18.0f, 14.0f);
    const float h = r.getHeight();
    rows.top = r.removeFromTop(h * (hasTone() ? 0.3f : 0.4f));
    r.removeFromTop(h * 0.06f);
    const float gap = h * 0.04f;
    const int n = hasTone() ? 3 : 2;
    const float row = (r.getHeight() - gap * (float)(n - 1)) / (float)n;
    if (hasTone()) {
        rows.tone = r.removeFromTop(row);
        r.removeFromTop(gap);
    }
    rows.in = r.removeFromTop(row);
    r.removeFromTop(gap);
    rows.out = r;
    return rows;
}

void FuzzLabEditor::resized() {
    const auto& mr = modelArt.layer.rect;
    model.setBounds(toScreen(mr.reduced(mr.getWidth() / 5)));
    for (auto& k : knobs) k->slider.setBounds(toScreen(k->art.layer.rect.reduced(k->art.layer.rect.getWidth() / 5)));
    // the toggle's patch also holds its LEDs and names, all clickable
    source->setBounds(toScreen(sourceArt.layer.rect.reduced(sourceArt.layer.rect.getHeight() / 8)));
    fuzzSwitch->setBounds(toScreen(switchArt.layer.rect.reduced(switchArt.layer.rect.getWidth() / 8)));
    display.setBounds(toScreen(displayArt));
    tone.setBounds(toScreen((displayRows().tone * artScale).getSmallestIntegerContainer()));
    settings.setBounds(toScreen((ui::gearArea() * artScale).toNearestInt()));
}

void FuzzLabEditor::showValue(const juce::String& label, const juce::String& value) {
    valueLabel = label;
    valueText = value;
    valueUntil = juce::Time::getMillisecondCounter() + kValueMillis;
    repaint(toScreen(displayArt));
}

void FuzzLabEditor::timerCallback() {
    const auto& m = proc.model();
    const auto displayRect = toScreen(displayArt);
    if (&m != shownModel) {  // also after the host restored a project
        shownModel = &m;
        model.setValue(fuzz::models::indexOf(m), juce::dontSendNotification);
        tone.setVisible(hasTone());
        resized();
        repaint(displayRect);
    }
    if (hasTone() && !juce::exactlyEqual(tone.getValue(), shownTone)) {  // turned here, or by automation
        shownTone = tone.getValue();
        repaint(displayRect);
    }
    for (auto* a : animated) {
        const int now = a->frameNow();
        if (now != a->shown) {
            a->shown = now;
            repaint(toScreen(a->layer.rect));
        }
    }
    const bool on = fuzzOn->load() > 0.5f;
    if (on != shownOn) {
        shownOn = on;
        repaint(displayRect);
    }
    // meters: jump up to a new peak, fall at 30 dB/s
    auto meter = [&](float& shown, float peakNow) {
        const float next = juce::jmax(toDb(peakNow), shown - 1.0f);
        if (std::abs(next - shown) > 0.05f) repaint(displayRect);
        shown = juce::jmax(-100.0f, next);
    };
    meter(meterIn, proc.takeInputPeak());
    meter(meterOut, proc.takeOutputPeak());
    if (valueUntil != 0 && juce::Time::getMillisecondCounter() > valueUntil) {
        valueUntil = 0;
        repaint(displayRect);
    }
}

// The display: the model (click for the list), or for a moment the control being turned and its
// value; the model's Tone, if it has one; the input and output level meters.
void FuzzLabEditor::paintDisplay(juce::Graphics& g) {
    const auto glassArea = glass();
    const auto amber = ui::kAmber.brighter(0.15f);
    const auto dim = amber.withAlpha(0.8f);
    const bool hover = display.isMouseOver(true) && !tone.isMouseOverOrDragging();
    ui::paintGlass(g, glassArea, amber, display.isMouseOver(true));

    const auto rows = displayRows();
    auto top = rows.top;

    if (valueUntil != 0) {
        ui::glowText(g, valueLabel, top.removeFromLeft(top.getWidth() * 0.42f), 24.0f, false,
                     juce::Justification::centredLeft, dim);
        ui::glowText(g, valueText, top, 32.0f, true, juce::Justification::centredRight, amber);
    } else {
        juce::Path arrow;  // ▾: the display is a menu
        const auto ab = top.removeFromRight(20.0f).withSizeKeepingCentre(14.0f, 9.0f);
        arrow.addTriangle(ab.getX(), ab.getY(), ab.getRight(), ab.getY(), ab.getCentreX(), ab.getBottom());
        g.setColour(hover ? amber : dim);
        g.fillPath(arrow);
        top.removeFromRight(8.0f);
        if (!shownOn)
            ui::glowText(g, "BYPASS", top.removeFromRight(92.0f), 22.0f, true, juce::Justification::centredRight, dim);
        ui::glowText(g, juce::String::fromUTF8(proc.model().name).toUpperCase(), top, 30.0f, false,
                     juce::Justification::centredLeft, shownOn ? amber : dim);
    }
    if (hasTone()) {
        const auto& m = proc.model();
        ui::paintSetting(g, rows.tone, juce::String(m.knobs[2].name).toUpperCase(),
                         (float)tone.valueToProportionOfLength(tone.getValue()), tone.getTextFromValue(tone.getValue()),
                         amber, tone.isMouseOverOrDragging() ? amber : dim);
    }
    ui::paintMeter(g, rows.in, "IN", meterIn, amber, dim);
    ui::paintMeter(g, rows.out, "OUT", meterOut, amber, dim);
    ui::paintReflection(g, glassArea);
}

void FuzzLabEditor::paint(juce::Graphics& g) {
    g.fillAll(ui::kBackdrop);
    const float s = (float)getWidth() / (float)artSize.x;
    g.addTransform(juce::AffineTransform::scale(s));
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    if (background.isValid()) g.drawImageAt(background, 0, 0);
    for (auto* a : animated)
        if (a->layer.frames > 0 && a->shown >= 0)
            g.drawImageAt(a->layer.frame(a->shown), a->layer.rect.getX(), a->layer.rect.getY());

    // Vector overlays use the original layout units, independent of the render resolution.
    g.addTransform(juce::AffineTransform::scale(artScale));
    if (!displayArt.isEmpty()) paintDisplay(g);
    ui::paintGear(g, ui::gearArea(), settings.isMouseOver());
}

void FuzzLabEditor::showModelMenu() {
    juce::PopupMenu menu;
    const auto all = fuzz::models::all();
    for (size_t k = 0; k < all.size(); ++k)
        menu.addItem((int)k + 1, juce::String::fromUTF8(all[k]->name), true, all[k] == &proc.model());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&display), [this](int id) {
        const auto models = fuzz::models::all();
        if (id > 0 && id <= (int)models.size()) proc.setModel(*models[(size_t)id - 1]);
    });
}

void FuzzLabEditor::showSettings() {
    auto* quality = dynamic_cast<juce::AudioParameterChoice*>(proc.apvts.getParameter(params::id::quality));
    if (quality == nullptr) return;
    juce::PopupMenu menu;
    menu.addSectionHeader("Quality");
    for (int i = 0; i < quality->choices.size(); ++i)
        menu.addItem(i + 1, quality->choices[i], true, quality->getIndex() == i);
    menu.addSeparator();
    constexpr int kDevItem = 100;
    menu.addItem(kDevItem, "Guts...");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&settings), [this, quality](int id) {
        if (id == kDevItem) return showDev();
        if (id <= 0) return;
        quality->beginChangeGesture();
        quality->setValueNotifyingHost(quality->convertTo0to1((float)(id - 1)));
        quality->endChangeGesture();
    });
}

void FuzzLabEditor::showDev() {
    if (devWindow == nullptr) devWindow = std::make_unique<ui::DevWindow>(proc);
    devWindow->setVisible(true);
    devWindow->toFront(true);
}
