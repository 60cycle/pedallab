#include "PluginEditor.h"

#include <BinaryData.h>

#include <cmath>

#include "SettingsPanel.h"
#include "Theme.h"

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
    {"knob_input", params::id::drive, "DRIVE", 180,
     "Drive: how hard the signal hits the wah's transistor. 0 dB is clean (full scale = 1 V, a hot single coil); "
     "turning up adds the circuit's own grit. Loudness is compensated, but heavy drive compresses."},
    {"knob_response", params::id::response, "RESPONSE", 120,
     "Pedal response: how the sweep follows the pedal. ORIG: the circuit's own pot taper, like the real pedal. "
     "EVEN: the peak moves evenly in pitch over the whole travel. LIN: the pot turns evenly. HEEL / TOE: more of the "
     "sweep near that end."},
    {"knob_q", params::id::q, "Q", 180,
     "Resonance: how sharp and vocal the peak is. Centre is the circuit as built; left is smoother, right is "
     "sharper and more nasal."},
    {"knob_range", params::id::range, "RANGE", 180,
     "Moves the whole sweep down or up, in semitones (a different inductor). Centre is the circuit as built."},
    {"knob_output", params::id::output, "LEVEL", 180, "Output level."},
    {"knob_boost", params::id::boostDb, "BOOST", 180, "How much the BOOST footswitch adds: a clean gain after the wah."},
    {"knob_sens", params::id::sens, "SENS", 180,
     "Envelope sensitivity: how little playing it takes to open the wah. Higher reacts to quieter playing."},
    {"knob_depth", params::id::depth, "DEPTH", 180,
     "How far the auto-wah moves the pedal. Right (UP): from the heel toward the toe as you play harder, or as "
     "the LFO rises. Left (DN): from the toe toward the heel. Centre: no movement."},
    {"knob_attack", params::id::attack, "ATTACK", 180, "How fast the envelope opens the wah when you pick."},
    {"knob_release", params::id::release, "RELEASE", 180, "How fast the envelope lets the wah fall back."},
    {"knob_rate", params::id::rate, "RATE", 180, "LFO speed."},
};

constexpr juce::uint32 kValueMillis = 1500;  // how long a turned control's value stays on the display

float toDb(float peak) { return peak > 1e-5f ? juce::Decibels::gainToDecibels(peak) : -100.0f; }

// A slider the art stands in for: no text box, the wheel turns it, the hand shows it is a control.
void prepareHidden(juce::Slider& s) {
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setScrollWheelEnabled(true);
    s.setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

// Prints the wordmark into the background once, at art resolution, between the two switch patches.
void printWordmark(juce::Image& background, float artScale) {
    auto logo = juce::Drawable::createFromImageData(BinaryData::wahlab_svg, BinaryData::wahlab_svgSize);
    if (logo == nullptr) return;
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
}  // namespace

WahLabEditor::WahLabEditor(WahLabProcessor& p) : AudioProcessorEditor(&p), processor(p) {
    const auto man = ui::loadManifest();
    const auto size = man["size"];
    artSize = {size.isArray() ? (int)size[0] : 3840, size.isArray() ? (int)size[1] : 2576};
    artScale = (float)artSize.x / ui::kLayoutWidth;
    background = ui::loadImage("background.jpg");
    printWordmark(background, artScale);
    layers = man["layers"];
    displayArt = ui::rectOf(layers["display"]);

    pedalArt.layer = layer("pedal");
    pedalArt.frameNow = [this] { return ui::frameFor(processor.getEffectivePedal(), pedalArt.layer.frames); };
    modelArt.layer = layer("knob_model");
    modelArt.frameNow = [this] {
        const int nModels = (int)wah::models::all().size();
        return ui::frameFor(
            nModels > 1 ? (float)wah::models::indexOf(processor.model()) / (float)(nModels - 1) : 0.0f,
            modelArt.layer.frames);
    };
    animated = {&pedalArt, &modelArt};

    pedal.setSliderStyle(juce::Slider::LinearVertical);
    pedal.setMouseDragSensitivity(260);
    pedal.setTooltip("Drag up for toe, down for heel, or scroll. Any MIDI expression pedal works too (gear, top "
                     "right). With AUTO on, the auto-wah moves it.");
    pedalAtt = std::make_unique<SliderAttachment>(processor.apvts, params::id::pedal, pedal);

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
    for (auto* s : {&pedal, &model}) {
        prepareHidden(*s);
        addAndMakeVisible(*s);
    }

    for (const auto& spec : kKnobs) addKnob(spec.layer, spec.param, spec.label, spec.sensitivity, spec.tooltip);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: BUF = buffered or line level, SC = vintage single coil, HB = vintage humbucker. The wah's input "
              "reacts to the guitar's pickups. Drag or click.");
    addToggle("toggle_auto", params::id::autoMode, "AUTO",
              "Auto-wah: OFF = the pedal; ENV = your playing dynamics move the wah (SENS, ATTACK, RELEASE); LFO = it "
              "moves by itself (RATE). DEPTH sets how far, and which way. Drag or click.");
    addSwitch("footswitch_wah", params::id::wahOn, "WAH", "Wah on / off. Off is a clean bypass.");
    addSwitch("footswitch_boost", params::id::boost, "BOOST", "Boost on / off: adds the BOOST knob's gain after the wah.");

    // a model's extra knob: a row on the display, there only for that model
    extraKnob.setSliderStyle(juce::Slider::LinearHorizontal);
    extraKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    extraKnob.setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    extraKnob.setScrollWheelEnabled(true);
    extraKnob.setVelocityBasedMode(false);
    extraKnob.setSliderSnapsToMousePosition(false);
    extraKnob.setTooltip("Contour: the peak of the Contour mode, clockwise higher (about 470 Hz to "
                         "3.3 kHz). Drag, or scroll. Double-click to reset.");
    extraKnobAtt = std::make_unique<SliderAttachment>(processor.apvts, params::id::contour, extraKnob);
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

ui::Layer WahLabEditor::layer(const char* id) const {
    const auto l = layers[id];
    return ui::Layer(id, ui::rectOf(l), (int)l["frames"], juce::roundToInt(10.0f * artScale));
}

void WahLabEditor::addKnob(const char* layerId, const char* param, const char* label, int sensitivity,
                           const char* tooltip) {
    auto k = std::make_unique<Knob>();
    auto* raw = k.get();
    k->art.layer = layer(layerId);
    k->art.frameNow = [raw] {
        return ui::frameFor((float)raw->slider.valueToProportionOfLength(raw->slider.getValue()), raw->art.layer.frames);
    };
    k->label = label;
    auto& sl = k->slider;
    sl.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    sl.setMouseDragSensitivity(sensitivity);
    sl.setTooltip(juce::String(tooltip) + " Double-click to reset.");
    k->attachment = std::make_unique<SliderAttachment>(processor.apvts, param, sl);
    auto* prm = processor.apvts.getParameter(param);
    sl.setDoubleClickReturnValue(true, prm->convertFrom0to1(prm->getDefaultValue()));
    sl.onValueChange = [this, raw, prm] {
        if (raw->slider.isMouseOverOrDragging())  // the user, not automation
            showValue(raw->label, prm->getText(prm->convertTo0to1((float)raw->slider.getValue()), 32));
    };
    prepareHidden(sl);
    addAndMakeVisible(sl);
    animated.push_back(&k->art);
    knobs.push_back(std::move(k));
}

void WahLabEditor::addToggle(const char* layerId, const char* param, const char* label, const char* tooltip) {
    auto t = std::make_unique<Toggle>();
    auto* raw = t.get();
    t->art.layer = layer(layerId);
    auto* prm = processor.apvts.getParameter(param);
    t->control = std::make_unique<ui::ThreeWayToggle>(*prm);
    t->art.frameNow = [raw] { return raw->control->index(); };
    t->control->setTooltip(tooltip);
    t->control->onMoved = [this, raw, prm, name = juce::String(label)](bool byUser) {
        repaint(toScreen(raw->art.layer.rect));
        if (byUser) showValue(name, prm->getCurrentValueAsText());
    };
    addAndMakeVisible(*t->control);
    animated.push_back(&t->art);
    toggles.push_back(std::move(t));
}

void WahLabEditor::addSwitch(const char* layerId, const char* param, const char* label, const char* tooltip) {
    auto sw = std::make_unique<Switch>();
    auto* raw = sw.get();
    sw->art.layer = layer(layerId);
    sw->control = std::make_unique<ui::Footswitch>(*processor.apvts.getParameter(param));
    sw->art.frameNow = [raw] { return raw->control->advanceFrame(); };
    sw->control->setTooltip(tooltip);
    sw->control->onChanged = [this, raw, name = juce::String(label)](bool byUser) {
        repaint(toScreen(raw->art.layer.rect));
        if (byUser) showValue(name, raw->control->isOn() ? "ON" : "OFF");
    };
    addAndMakeVisible(*sw->control);
    animated.push_back(&sw->art);
    switches.push_back(std::move(sw));
}

juce::Rectangle<int> WahLabEditor::toScreen(juce::Rectangle<int> art) const {
    const float s = (float)getWidth() / (float)artSize.x;
    return art.toFloat().transformedBy(juce::AffineTransform::scale(s)).getSmallestIntegerContainer();
}

juce::Rectangle<float> WahLabEditor::glass() const { return displayArt.toFloat() / artScale; }

void WahLabEditor::resized() {
    const auto& pr = pedalArt.layer.rect;
    const auto& mr = modelArt.layer.rect;
    pedal.setBounds(toScreen(pr.reduced(pr.getWidth() / 10, 0)));
    model.setBounds(toScreen(mr.reduced(mr.getWidth() / 5)));
    for (auto& k : knobs) k->slider.setBounds(toScreen(k->art.layer.rect.reduced(k->art.layer.rect.getWidth() / 5)));
    // the toggle's patch also holds its LEDs and names, all clickable
    for (auto& t : toggles)
        t->control->setBounds(toScreen(t->art.layer.rect.reduced(t->art.layer.rect.getHeight() / 8)));
    for (auto& sw : switches)
        sw->control->setBounds(toScreen(sw->art.layer.rect.reduced(sw->art.layer.rect.getWidth() / 8)));
    display.setBounds(toScreen(displayArt));
    settings.setBounds(toScreen((ui::gearArea() * artScale).toNearestInt()));
    const auto extra = ui::displayRows(glass(), true).extra;
    extraKnob.setBounds(toScreen((extra.expanded(0.0f, 4.0f) * artScale).getSmallestIntegerContainer()));
}

void WahLabEditor::showValue(const juce::String& label, const juce::String& value) {
    valueLabel = label;
    valueText = value;
    valueUntil = juce::Time::getMillisecondCounter() + kValueMillis;
    repaint(toScreen(displayArt));
}

void WahLabEditor::timerCallback() {
    const auto& m = processor.model();
    const auto displayRect = toScreen(displayArt);
    if (&m != shownModel) {  // also after the host restored a project
        shownModel = &m;
        model.setValue(wah::models::indexOf(m), juce::dontSendNotification);
        extraKnob.setVisible(m.knobName != nullptr);
        repaint(displayRect);
    }
    for (auto* a : animated) {
        const int now = a->frameNow();
        if (now != a->shown) {
            a->shown = now;
            repaint(toScreen(a->layer.rect));
        }
    }

    const double peak = processor.displayPeakHz();
    if (std::abs(peak - shownPeak) > 0.5) {
        shownPeak = peak;
        repaint(displayRect);
    }
    const bool wahOn = processor.isWahOn();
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

ui::DisplayState WahLabEditor::displayState() {
    ui::DisplayState s;
    s.model = &processor.tunedModel();
    s.hover = display.isMouseOver(true);
    s.showingValue = valueUntil != 0;
    s.valueLabel = valueLabel;
    s.valueText = valueText;
    s.peakHz = shownPeak;
    s.wahOn = shownWahOn;
    s.rangeShift = processor.rangeShift();
    s.meterInDb = meterIn;
    s.meterOutDb = meterOut;
    s.extraKnob = (float)extraKnob.valueToProportionOfLength(extraKnob.getValue());
    s.extraKnobActive = extraKnob.isMouseOverOrDragging();
    return s;
}

void WahLabEditor::paint(juce::Graphics& g) {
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
    if (!displayArt.isEmpty()) ui::paintDisplay(g, glass(), displayState());
    ui::paintGear(g, ui::gearArea(), settings.isMouseOver());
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
