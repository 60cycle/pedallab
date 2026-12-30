#include "PedalEditor.h"

#include <cmath>

#include "DriveMatch.h"
#include "LabParameters.h"
#include "Screen.h"
#include "Theme.h"

namespace ui {

namespace {
constexpr juce::uint32 kValueMillis = 1500;  // how long a moved control's value stays on the display

float toDb(float peak) { return peak > 1e-5f ? juce::Decibels::gainToDecibels(peak) : -100.0f; }

// The Guts panel's window: beside the host's, above it, closed by hiding.
class GutsWindow : public juce::DocumentWindow {
public:
    explicit GutsWindow(std::unique_ptr<juce::Component> panel)
        : juce::DocumentWindow(juce::String(JucePlugin_Name) + " Guts", kPanel, juce::DocumentWindow::closeButton) {
        setLookAndFeel(&look);
        setUsingNativeTitleBar(true);
        setContentOwned(panel.release(), true);
        setResizable(false, false);
        setAlwaysOnTop(true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }
    ~GutsWindow() override {
        clearContentComponent();  // before its look goes
        setLookAndFeel(nullptr);
    }
    void closeButtonPressed() override { setVisible(false); }

private:
    Look look;
};

// A callout's content at most `room` tall, scrolling past that: in an editor too short for it,
// under the gear. Follows the content's size (the settings grow when an update is out).
// `onClosed`: the callout is gone.
class FitIn : public juce::Component, private juce::ComponentListener {
public:
    FitIn(std::unique_ptr<juce::Component> c, int roomHeight, std::function<void()> closed)
        : content(std::move(c)), room(roomHeight), onClosed(std::move(closed)) {
        scrollUpDown(view, *content);
        addAndMakeVisible(view);
        content->addComponentListener(this);
        fit();
    }
    ~FitIn() override {
        content->removeComponentListener(this);
        if (onClosed) onClosed();
    }
    void resized() override { view.setBounds(getLocalBounds()); }

private:
    void componentMovedOrResized(juce::Component&, bool, bool resized) override {
        if (resized) fit();
    }
    void fit() {
        const bool scrolls = content->getHeight() > room;
        setSize(content->getWidth() + (scrolls ? 10 : 0), std::min(content->getHeight(), room));
    }

    std::unique_ptr<juce::Component> content;
    juce::Viewport view;
    const int room;
    std::function<void()> onClosed;
};
}  // namespace

PedalEditor::PedalEditor(CircuitLab& p) : AudioProcessorEditor(&p), lab(p), modelNames(p.modelNames()) {
    setLookAndFeel(&look);  // its callouts and dialogs too
    const auto manifest = loadManifest();
    layers = manifest["layers"];
    const auto size = manifest["size"];
    artSize = {(int)size[0], (int)size[1]};
    heightMm = (double)manifest["height_mm"];
    // the layout units span the pedal's frame, not the floor some art adds on the right
    scale = (float)manifest.getProperty("layout_width", artSize.x) / kLayoutWidth;
    auto art = findArt(lab.getName());
    artFolder = art.folder;
    if (art.state == ArtFolder::State::found) backgroundImage = loadImage(artFolder.getChildFile("background.jxl"));
    if (backgroundImage.isNull()) {
        // The controls are laid out as ever, from the manifest, under a notice; what the lab prints
        // on the background goes nowhere.
        if (art.state == ArtFolder::State::found) art.state = ArtFolder::State::missing;
        artNotice = std::make_unique<ArtNotice>(lab.getName(), art.state);
        backgroundImage = juce::Image(juce::Image::RGB, artSize.x, artSize.y, true);
    }
    displayArt = rectOf(layers["display"]);
    corner = radiusOf(layers["display"]) / scale;

    const int last = juce::jmax(1, modelNames.size() - 1);
    auto& knob = addPatch("knob_model", [this, last](int frames) {
        // a position per model: the art's detents in order while there are fewer models (a lab
        // still adding them), else spread over them
        if (frames > modelNames.size()) return juce::jlimit(0, frames - 1, modelIndex());
        return frameFor((float)modelIndex() / (float)last, frames);
    });
    knob.cover(modelKnob, knob.layer.rect.reduced(knob.layer.rect.getWidth() / 5));
    modelKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    modelKnob.setRange(0.0, (double)last, 1.0);
    modelKnob.setMouseDragSensitivity(140);
    modelKnob.onValueChange = [this] {
        const int k = juce::roundToInt(modelKnob.getValue());
        if (k != modelIndex()) lab.setModel(k);
        if (k != modelIndex()) modelKnob.setValue(modelIndex(), juce::dontSendNotification);  // none there yet
    };
    modelKnob.onClick = [this] { showModelMenu(); };
    setUpArtSlider(modelKnob);
    addAndMakeVisible(modelKnob);

    display.onClick = [this] {
        if (!overIn()) showModelMenu();
        else if (juce::Time::getMillisecondCounter() - inClosedAt > 400) showMatch(true);  // not the click closing it
    };
    display.onHover = [this] {
        displayHover();
        repaintDisplay();
    };
    display.onMove = [this] { displayHover(); };
    display.tipHere = [this] {
        return overIn() ? juce::String("Click to match DRIVE to your guitar.") : juce::String();
    };
    addAndMakeVisible(display);

    bar.onSettings = [this] { showSettings(); };
    bar.onBlind = [this] { blindChanged(); };
    bar.notify = [this](const juce::String& line) { toast.show(line); };
    addAndMakeVisible(bar);
    if (artNotice != nullptr) addAndMakeVisible(*artNotice);
    veil.onChanged = [this] { blindChanged(); };
    addChildComponent(veil);
    addChildComponent(toast);
}

PedalEditor::~PedalEditor() { setLookAndFeel(nullptr); }

void PedalEditor::start() {
    // Every pedal opens at the same scale, WahLab's 363.6 mm tall frame at 795 px, so a smaller
    // pedal (and its floor) gets a smaller window.
    constexpr double pxPerMm = 795.0 / 363.6;
    const double artAspect = (double)artSize.x / (double)artSize.y;
    const int initialHeight = juce::roundToInt(heightMm * pxPerMm);
    const int minWidth = juce::roundToInt(initialHeight * 0.6 * artAspect);
    const int width = juce::roundToInt(initialHeight * artAspect);
    // The art's own aspect under the bar, whose height stays: dragging the corner keeps that shape.
    // A host resizing it (VST3 reads only a fixed ratio, that of this size) gets the art fitted.
    shape.artAspect = artAspect;
    shape.setSizeLimits(minWidth, shape.heightFor(minWidth), artSize.x, shape.heightFor(artSize.x));
    shape.setFixedAspectRatio((double)width / shape.heightFor(width));
    setConstrainer(&shape);
    setResizable(true, true);
    setSize(width, shape.heightFor(width));
    startTimerHz(30);
    timerCallback();
}

Layer PedalEditor::layerOf(const char* id) const {
    return Layer(artFolder, id, layers[id], juce::roundToInt(10.0f * scale));
}

PedalEditor::Patch& PedalEditor::addPatch(const char* layerId, std::function<int(int)> frameNow) {
    auto p = std::make_unique<Patch>();
    p->layer = layerOf(layerId);
    p->frameNow = std::move(frameNow);
    patches.push_back(std::move(p));
    return *patches.back();
}

void PedalEditor::addKnobs(std::span<const KnobArt> knobs) {
    for (const auto& k : knobs) addKnob(k);
}

void PedalEditor::addKnob(const KnobArt& k) {
    auto owned = std::make_unique<HiddenSlider>();
    auto& sl = *owned;
    const auto& info = layers[k.layer];
    const int variants = juce::jmax(1, info["variants"].size());
    const int bare = info.getProperty("bare", -1);
    auto& patch = addPatch(k.layer, [this, &sl, variants, bare, id = juce::String(k.param)](int frames) {
        const int steps = (bare >= 0 ? bare : frames) / variants;
        const int variant = variants > 1 ? juce::jlimit(0, variants - 1, knobVariant(id)) : 0;
        return variant * steps + frameFor((float)sl.valueToProportionOfLength(sl.getValue()), steps);
    });
    patch.paramId = k.param;
    patch.bare = bare;
    patch.cover(sl, patch.layer.rect.reduced(patch.layer.rect.getWidth() / 5));
    sl.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    sl.setMouseDragSensitivity(k.drag);
    juce::String tip(k.tooltip);
    if (juce::String(k.param) == params::id::drive) tip << " To match it to your guitar, click IN on the display.";
    sl.setTooltip(tip + " Double-click to reset.");
    sliderAttachments.push_back(
        std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(lab.apvts, k.param, sl));
    auto* prm = lab.apvts.getParameter(k.param);
    sl.setDoubleClickReturnValue(true, prm->convertFrom0to1(prm->getDefaultValue()));
    sl.onValueChange = [this, &sl, prm, label = juce::String(k.label)] {
        if (sl.isMouseOverOrDragging()) controlMoved(label, *prm);  // the user, not automation
    };
    setUpArtSlider(sl);
    addAndMakeVisible(sl);
    controls.push_back(std::move(owned));
}

HiddenSlider& PedalEditor::addTreadle(const char* layerId, const char* paramId, const juce::String& tooltip,
                                      std::function<float()> position,
                                      std::function<juce::Rectangle<int>(juce::Rectangle<int>)> hit) {
    auto owned = std::make_unique<HiddenSlider>();
    auto& sl = *owned;
    auto& patch = addPatch(layerId, [at = std::move(position)](int frames) { return frameFor(at(), frames); });
    patch.cover(sl, hit(patch.layer.rect));
    sl.setSliderStyle(juce::Slider::LinearVertical);
    sl.setMouseDragSensitivity(260);
    sl.setTooltip(tooltip);
    sliderAttachments.push_back(
        std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(lab.apvts, paramId, sl));
    setUpArtSlider(sl);
    addAndMakeVisible(sl);
    controls.push_back(std::move(owned));
    return sl;
}

HiddenSlider& PedalEditor::addDisplaySlider(const char* paramId, const juce::String& tooltip) {
    auto owned = std::make_unique<HiddenSlider>();
    auto& sl = *owned;
    setUpDisplaySlider(sl);
    sl.setTooltip(tooltip + " Drag, or scroll. Double-click to reset.");
    sliderAttachments.push_back(
        std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(lab.apvts, paramId, sl));
    auto* prm = lab.apvts.getParameter(paramId);
    sl.setDoubleClickReturnValue(true, prm->convertFrom0to1(prm->getDefaultValue()));
    // turned here or by automation; lit while dragged
    sl.onValueChange = sl.onDragStart = sl.onDragEnd = [this] { repaintDisplay(); };
    addChildComponent(sl);  // over the display
    controls.push_back(std::move(owned));
    return sl;
}

void PedalEditor::addToggle(const char* layerId, const char* paramId, const juce::String& label,
                            const juce::String& tooltip) {
    auto* prm = lab.apvts.getParameter(paramId);
    auto owned = std::make_unique<Toggle>(*prm);
    auto& t = *owned;
    auto& patch = addPatch(layerId, [&t](int) { return t.index(); });
    // the toggle's patch also holds its LEDs and names, all clickable
    patch.paramId = paramId;
    patch.cover(t, patch.layer.rect.reduced(patch.layer.rect.getHeight() / 8));
    t.setTooltip(tooltip);
    const bool isSource = prm->paramID == params::id::source;
    if (isSource) shownSource = t.index();
    t.onMoved = [this, &patch, &t, prm, label, isSource](bool byUser) {
        repaint(toScreen(patch.layer.rect));
        if (isSource) {  // the player switched pickups: DRIVE follows, if it was matched
            if (byUser)
                driveMatch::followSource(lab.apvts, params::toSource(shownSource), params::toSource(t.index()));
            shownSource = t.index();
        }
        if (byUser) controlMoved(label, *prm);
    };
    addAndMakeVisible(t);
    controls.push_back(std::move(owned));
}

void PedalEditor::addSwitch(const char* layerId, const char* paramId, const juce::String& label,
                            const juce::String& tooltip, bool momentary) {
    auto owned = std::make_unique<Footswitch>(*lab.apvts.getParameter(paramId), momentary);
    auto& sw = *owned;
    auto& patch = addPatch(layerId, [&sw](int) { return sw.advanceFrame(); });
    patch.cover(sw, patch.layer.rect.reduced(patch.layer.rect.getWidth() / 8));
    sw.setTooltip(tooltip);
    sw.onChanged = [this, &patch, &sw, label, momentary](bool byUser) {
        repaint(toScreen(patch.layer.rect));
        if (!byUser) return;
        if (!momentary) showValue(label, sw.isOn() ? "ON" : "OFF");
        else if (sw.isOn()) showValue(label, {});
    };
    addAndMakeVisible(sw);
    controls.push_back(std::move(owned));
}

void PedalEditor::addLamp(const char* layerId, std::function<float()> level) {
    lamps.push_back({Lamp(layerOf(layerId), layers[layerId]["levels"]), std::move(level)});
}

void PedalEditor::controlMoved(const juce::String& label, juce::RangedAudioParameter& param) {
    if (param.paramID == params::id::source)
        showValue(label, params::sourceName(juce::roundToInt(param.convertFrom0to1(param.getValue()))));
    else showValue(label, withUnit(param));
}

void PedalEditor::Shape::checkBounds(juce::Rectangle<int>& bounds, const juce::Rectangle<int>& previous,
                                     const juce::Rectangle<int>&, bool top, bool left, bool bottom, bool right) {
    const bool sideways = left || right, upDown = top || bottom;
    const bool byHeight = upDown ? !sideways
                                 : !sideways && bounds.getWidth() == previous.getWidth() &&
                                       bounds.getHeight() != previous.getHeight();
    int w = byHeight ? juce::roundToInt((bounds.getHeight() - TopBar::kHeight) * artAspect) : bounds.getWidth();
    w = juce::jlimit(getMinimumWidth(), getMaximumWidth(), w);
    const int h = heightFor(w);
    bounds = {left ? bounds.getRight() - w : bounds.getX(), top ? bounds.getBottom() - h : bounds.getY(), w, h};
}

juce::AffineTransform PedalEditor::artTransform() const {
    const auto area = getLocalBounds().withTrimmedTop(barHeight()).toFloat();
    const float s = juce::jmin(area.getWidth() / (float)artSize.x, area.getHeight() / (float)artSize.y);
    return juce::AffineTransform::scale(s).translated(area.getX() + (area.getWidth() - s * (float)artSize.x) / 2.0f,
                                                      area.getY() + (area.getHeight() - s * (float)artSize.y) / 2.0f);
}

juce::Rectangle<int> PedalEditor::toScreen(juce::Rectangle<int> art) const {
    return art.toFloat().transformedBy(artTransform()).getSmallestIntegerContainer();
}

juce::Rectangle<int> PedalEditor::toScreen(juce::Rectangle<float> layout) const {
    return toScreen((layout * scale).getSmallestIntegerContainer());
}

juce::Rectangle<float> PedalEditor::glass() const { return displayArt.toFloat() / scale; }

void PedalEditor::resized() {
    for (auto& p : patches)
        if (p->control != nullptr) p->control->setBounds(toScreen(p->hit));
    display.setBounds(toScreen(displayArt));
    bar.setBounds(0, 0, getWidth(), barHeight());
    auto art = getLocalBounds().withTrimmedTop(barHeight());
    veil.setBounds(art);
    if (artNotice != nullptr) artNotice->setBounds(art);
    if (supportCard != nullptr) supportCard->setBounds(art);
    toast.setBounds(art.removeFromBottom(60));
    layOut();
}

void PedalEditor::showValue(const juce::String& label, const juce::String& value) {
    shownLabel = label;
    shownText = value;
    valueUntil = juce::Time::getMillisecondCounter() + kValueMillis;
    repaintDisplay();
}

void PedalEditor::showKnob(const char* name, juce::RangedAudioParameter& param) {
    if (name != nullptr) showValue(juce::String(name).toUpperCase(), withUnit(param));
}

juce::String PedalEditor::withUnit(juce::RangedAudioParameter& param) {
    const auto unit = param.getLabel();
    return param.getCurrentValueAsText() + (unit.isEmpty() ? "" : " " + unit);
}

void PedalEditor::repaintDisplay() { repaint(toScreen(displayArt)); }

void PedalEditor::repaintRow(juce::Rectangle<float> row) { repaint(toScreen(row.expanded(kGlow))); }

void PedalEditor::paintTitle(juce::Graphics& g, juce::Rectangle<float> row, float nameHeight, bool on, bool hover,
                             juce::Colour amber, juce::Colour dim) const {
    if (showingValue()) {
        glowText(g, valueLabel(), row.removeFromLeft(row.getWidth() * 0.42f), 24.0f, false,
                 juce::Justification::centredLeft, dim);
        glowText(g, valueText(), row, 32.0f, true, juce::Justification::centredRight, amber);
        return;
    }
    juce::Path arrow;  // ▾
    const auto ab = row.removeFromRight(20.0f).withSizeKeepingCentre(14.0f, 9.0f);
    arrow.addTriangle(ab.getX(), ab.getY(), ab.getRight(), ab.getY(), ab.getCentreX(), ab.getBottom());
    g.setColour(hover ? amber : dim);
    g.fillPath(arrow);
    row.removeFromRight(8.0f);
    if (!on) glowText(g, "BYPASS", row.removeFromRight(92.0f), 22.0f, true, juce::Justification::centredRight, dim);
    glowText(g, modelNames[modelIndex()].toUpperCase(), row, nameHeight, false, juce::Justification::centredLeft,
             on ? amber : dim);
}

PedalEditor::DisplayRows PedalEditor::displayRows(bool withMiddle) const {
    DisplayRows rows;
    auto r = glass();
    r.reduce(24.0f, juce::jmin(24.0f, 0.11f * r.getHeight()));  // less above and below on a low glass (EchoLab)
    const float h = r.getHeight();
    rows.top = r.removeFromTop(h * (withMiddle ? 0.3f : 0.32f));
    r.removeFromTop(h * 0.05f);
    const float gap = h * 0.03f;
    const int n = withMiddle ? 3 : 2;
    const float row = (r.getHeight() - gap * (float)(n - 1)) / (float)n;
    if (withMiddle) {
        rows.middle = r.removeFromTop(row);
        r.removeFromTop(gap);
    }
    rows.in = r.removeFromTop(row);
    r.removeFromTop(gap);
    rows.out = r;
    return rows;
}

void PedalEditor::paintDisplayFrame(juce::Graphics& g, const DisplayStyle& style, const MiddleRow& middle) {
    const auto glassArea = glass();
    const auto amber = kAmber.brighter(0.15f);
    const auto dim = amber.withAlpha(0.8f);
    paintGlass(g, glassArea, glassCorner(), amber, displayLit());

    const auto rows = displayRows(middle != nullptr);
    paintTitle(g, rows.top, style.nameHeight, pedalOn(), menuLit(), amber, dim);
    if (middle != nullptr) middle(rows.middle, amber, dim);
    paintInMeter(g, rows.in, amber, dim, style.meterSegments, style.meterText);
    paintOutMeter(g, rows.out, amber, dim, style.meterSegments, style.meterText);
    paintReflection(g, glassArea, glassCorner());
}

void PedalEditor::paintInMeter(juce::Graphics& g, juce::Rectangle<float> row, juce::Colour amber, juce::Colour dim,
                               int segments, float textHeight) {
    inRow = row;
    const bool lit = inLit || inCallout != nullptr;
    paintMeter(g, row, "IN", meterInDb(), amber, lit ? amber : dim, segments, textHeight);
}

void PedalEditor::paintOutMeter(juce::Graphics& g, juce::Rectangle<float> row, juce::Colour amber, juce::Colour dim,
                                int segments, float textHeight) {
    outRow = row;
    paintMeter(g, row, "OUT", meterOutDb(), amber, dim, segments, textHeight);
}

bool PedalEditor::displayLit() const { return display.isMouseOver(true) || inCallout != nullptr; }

bool PedalEditor::overIn() const {
    if (!display.isMouseOver(true) || inRow.isEmpty()) return false;
    return toScreen(inRow).contains(display.getMouseXYRelative() + display.getPosition());
}

void PedalEditor::displayHover() {
    if (const bool now = overIn(); now != inLit) {
        inLit = now;
        repaintDisplay();
    }
}

void PedalEditor::timerCallback() {
    if (const int m = modelIndex(); m != shownModel) {  // also after the host restored a project
        shownModel = m;
        modelKnob.setValue(m, juce::dontSendNotification);
        valueUntil = 0;
        modelChanged();
        resized();
        repaintDisplay();
    }
    for (auto& p : patches) {
        if (p->paramId.isNotEmpty()) {
            const bool available = controlAvailable(p->paramId);
            if (available != p->control->isVisible()) {
                p->control->setVisible(available);
                if (!available && p->tape.isNull()) {
                    const auto switchUp = dynamic_cast<Toggle*>(p->control) ? p->layer.art(0) : juce::Image();
                    const auto bare = p->bare >= 0 ? p->layer.art(p->bare) : juce::Image();
                    p->tape = tapedControl(backgroundImage, p->layer.rect, switchUp, bare);
                }
                repaint(toScreen(p->layer.rect));
            }
            if (!available) continue;
        }
        const int now = p->frameNow(p->layer.frames);
        if (now != p->shown) {
            p->shown = now;
            repaint(toScreen(p->layer.rect));
        }
    }
    for (auto& l : lamps) {
        constexpr float kDark = 0.001f, kStep = 0.03f;  // of its brightness: no less is seen
        float now = juce::jlimit(0.0f, 1.0f, l.level());
        if (now < kDark) now = 0.0f;
        if (std::abs(now - l.shown) > kStep * l.shown || (now <= 0.0f && l.shown > 0.0f)) {
            l.shown = now;
            repaint(toScreen(l.lamp.rect()));
        }
    }
    if (const bool on = lab.isOn(); on != shownOn) {  // here, or by the host
        shownOn = on;
        repaintDisplay();
    }
    update();
    bar.update();
    // meters: jump up to a new peak, fall at 30 dB/s
    auto meter = [this](float& shown, float peakNow, juce::Rectangle<float> row) {
        const float next = juce::jmax(-100.0f, toDb(peakNow), shown - 1.0f);
        // its cells light just above whole or half dB, its number changes halfway between two dB
        const auto step = [](float db) { return (int)std::ceil(2.0f * db); };
        if (step(next) != step(shown)) repaintRow(row);
        shown = next;
    };
    meter(meterIn, lab.inputMeter().take(), inRow);
    meter(meterOut, lab.outputMeter().take(), outRow);
    if (valueUntil != 0 && (juce::int32)(juce::Time::getMillisecondCounter() - valueUntil) > 0) {  // wrap-safe
        valueUntil = 0;
        repaintDisplay();
    }
}

void PedalEditor::paint(juce::Graphics& g) {
    if (artNotice != nullptr) return;  // it covers the pedal's place
    const auto art = toScreen(juce::Rectangle<int>(artSize.x, artSize.y)).reduced(1);  // whole pixels of it
    if (!art.contains(g.getClipBounds())) g.fillAll(kBackdrop);
    {
        const juce::Graphics::ScopedSaveState state(g);
        paintArt(g);
    }
    // Vector overlays use the original layout units, independent of the render resolution.
    g.addTransform(juce::AffineTransform::scale(scale).followedBy(artTransform()));
    paintOverArt(g);
    if (g.reduceClipRegion(glass().getSmallestIntegerContainer())) paintDisplay(g);
}

// In the screen's own pixels, which the pictures are resampled to once (Fitted): resampling the
// art, or decoding a frame, at every repaint costs many times what copying them does.
void PedalEditor::paintArt(juce::Graphics& g) {
    pixelScale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (const auto toPixels = artTransform().scaled(pixelScale); toPixels != shownAt) {
        shownAt = toPixels;
        backgroundShown = fit(backgroundImage, {}, shownAt);
        for (auto& p : patches) p->tapeShown = {};
    }
    g.addTransform(juce::AffineTransform::scale(1.0f / pixelScale));
    g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);  // only copied
    const auto copy = [&g](const Fitted& f) { g.drawImageAt(f.image, f.at.x, f.at.y); };
    const auto areaOf = [this](juce::Rectangle<int> art) {
        return art.toFloat().transformedBy(shownAt).getSmallestIntegerContainer();
    };
    {
        // Not under the patches, which cover it but for their feathered edges (resampled, those
        // reach a pixel of the art further in).
        const juce::Graphics::ScopedSaveState state(g);
        for (auto& p : patches)
            if (p->layer.frames > 0 && p->shown >= 0)
                g.excludeClipRegion(areaOf(p->layer.rect.reduced(p->layer.feather + 2)).reduced(1));
        copy(backgroundShown);
    }
    for (auto& p : patches) {
        if (p->layer.frames == 0 || !g.clipRegionIntersects(areaOf(p->layer.rect))) continue;
        if (p->tape.isValid() && !p->control->isVisible()) {
            // Over the control's own frame (or its bare one), not the bare background: the art renders
            // the two a pixel or two apart, and the scale and label would jump when the tape goes on.
            copy(p->layer.frame(p->bare >= 0 ? p->bare : p->shown, shownAt));
            if (p->tapeShown.image.isNull()) p->tapeShown = fit(p->tape, p->layer.rect.getPosition(), shownAt);
            copy(p->tapeShown);
        } else if (p->shown >= 0)
            copy(p->layer.frame(p->shown, shownAt));
    }
    for (auto& l : lamps)
        if (l.shown > 0.0f && g.clipRegionIntersects(areaOf(l.lamp.rect())))
            copy(l.lamp.light(l.shown, backgroundImage, shownAt));
}

void PedalEditor::showModelMenu(juce::Component* parent) {
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);  // the top bar's menus' look, not JUCE's own
    const int current = modelIndex();
    for (int k = 0; k < modelNames.size(); ++k) menu.addItem(k + 1, modelNames[k], true, k == current);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&display).withParentComponent(parent),
                       [safe = SafePointer<PedalEditor>(this)](int id) {
                           if (safe != nullptr && id > 0 && id <= safe->modelNames.size()) safe->lab.setModel(id - 1);
                       });
}

std::unique_ptr<SettingsCallout> PedalEditor::createSettings() {
    return std::make_unique<SettingsCallout>(lab.apvts, params::id::quality, lab.cpuMeter(), lab.getName(), gutsTip,
                                             createSettingsTop());
}

std::unique_ptr<AboutPanel> PedalEditor::createAbout() { return std::make_unique<AboutPanel>(lab.getName(), aboutLine); }

std::unique_ptr<PedalQuestion> PedalEditor::createPedalQuestion() {
    return std::make_unique<PedalQuestion>(*lab.pedal(), lab.apvts, lab.getName(), pedalBody);
}

std::unique_ptr<DriveMatchPanel> PedalEditor::createDriveMatch() {
    auto panel = std::make_unique<DriveMatchPanel>(lab.apvts, lab.matchMeter());
    panel->onDriveSet = [safe = SafePointer<PedalEditor>(this)] {
        if (safe != nullptr) safe->showValue("DRIVE", withUnit(*safe->lab.apvts.getParameter(params::id::drive)));
    };
    return panel;
}

void PedalEditor::showMatch(bool fromDisplay) {
    if (!fromDisplay) {
        showBelowGear(createDriveMatch());
        return;
    }
    // under the display, its arrow at IN: the glass stays lit while it is open
    constexpr int border = 20, arrowIndent = 4;  // as showBelowGear's
    const auto in = toScreen(inRow);
    const auto below = getLocalBounds().withTop(in.getBottom() - arrowIndent);
    const auto closed = [safe = SafePointer<PedalEditor>(this)] {
        if (safe == nullptr) return;
        safe->inClosedAt = juce::Time::getMillisecondCounter();
        safe->repaintDisplay();
    };
    auto& box = juce::CallOutBox::launchAsynchronously(
        std::make_unique<FitIn>(createDriveMatch(), below.getHeight() - 2 * border, closed), in, this);
    box.updatePosition(in, below);
    inCallout = &box;
    repaintDisplay();
}

void PedalEditor::askAboutPedal() {
    auto* pedal = lab.pedal();
    if (pedal == nullptr || pedal->answered() || gearCallout != nullptr || blindTest.on) return;
    auto question = createPedalQuestion();
    question->onNoPedal = [this] { toast.show("No pedal. Yours can be set up in the gear, top right."); };
    question->onDone = [this, pedal] { toast.show("Pedal set: " + pedal->shown().what); };
    showBelowGear(std::move(question));
}

void PedalEditor::showSettings() {
    // A click on the gear while a callout of it is open closes that (on the press); the release
    // opens nothing.
    if (gearCallout != nullptr) {
        gearCallout->dismiss();
        return;
    }
    if (juce::Time::getMillisecondCounter() - gearClosedAt < 400) return;
    auto settings = createSettings();
    settings->onMatch = [this] { showMatch(false); };
    settings->onGuts = [this] { openGuts(); };
    settings->onAbout = [this] { showAbout(); };
    showBelowGear(std::move(settings));
}

void PedalEditor::showAbout() { showBelowGear(createAbout()); }

void PedalEditor::showBelowGear(std::unique_ptr<juce::Component> content) {
    // JUCE puts a tall callout beside its target, which at the editor's edge means over the gear:
    // given only the area under the gear (less the arrow's indent in the border), it goes there.
    constexpr int border = 20, arrowIndent = 4;  // JUCE's callout border round its content, the arrow in it
    const auto gear = bar.gearBounds() + bar.getPosition();
    const auto below = getLocalBounds().withTop(gear.getBottom() - arrowIndent);
    const auto closed = [safe = SafePointer<PedalEditor>(this)] {
        if (safe != nullptr) safe->gearClosedAt = juce::Time::getMillisecondCounter();
    };
    auto& box = juce::CallOutBox::launchAsynchronously(
        std::make_unique<FitIn>(std::move(content), below.getHeight() - 2 * border, closed), gear, this);
    box.updatePosition(gear, below);
    gearCallout = &box;
}

void PedalEditor::parentHierarchyChanged() {
    // Counted once the host has put the window on screen; editorshot and plugintest never do.
    if (counted || getPeer() == nullptr) return;
    counted = true;
    updates->request();  // a newer PedalLab: the top bar's tag and the settings' card
    const int sessions = SupportAsk::opened(lab.getName());
    // A new instance asks about the pedal first; the support card waits for another session.
    if (lab.pedal() != nullptr && !lab.pedal()->answered() && pedalBody.isNotEmpty()) {
        juce::Timer::callAfterDelay(500, [safe = SafePointer<PedalEditor>(this)] {
            if (safe != nullptr) safe->askAboutPedal();
        });
        return;
    }
    if (sessions == 0 || artNotice != nullptr) return;
    // a moment after the pedal shows, not over it as the window appears
    juce::Timer::callAfterDelay(700, [safe = SafePointer<PedalEditor>(this), sessions] {
        if (safe != nullptr && !safe->blindTest.on) safe->askForSupport(sessions);
    });
}

void PedalEditor::askForSupport(int sessions) {
    supportCard = std::make_unique<SupportCard>(lab.getName(), sessions);
    supportCard->onAnswer = [this](SupportAsk::Answer answer) {
        SupportAsk::answered(answer);
        closeSupport();
    };
    addAndMakeVisible(*supportCard);
    tooltips.toFront(false);  // its tooltips over it
    resized();
    if (isShowing()) supportCard->grabKeyboardFocus();
}

void PedalEditor::closeSupport() {
    if (supportCard == nullptr) return;
    supportCard->setVisible(false);
    // deleted after the click that answered it has been handled
    juce::MessageManager::callAsync([safe = SafePointer<PedalEditor>(this)] {
        if (safe != nullptr) safe->supportCard.reset();
    });
}

void PedalEditor::blindChanged() {
    if (blindTest.on && !veil.isVisible()) {
        // The pedal, before the veil: drawn at exactly the screen's scale, which its pictures are
        // kept at (createComponentSnapshot rounds it).
        const auto area = veil.getBounds();
        juce::Image pedal(juce::Image::RGB, juce::roundToInt(pixelScale * (float)area.getWidth()),
                          juce::roundToInt(pixelScale * (float)area.getHeight()), true);
        {
            juce::Graphics g(pedal);
            g.addTransform(juce::AffineTransform::scale(pixelScale));
            g.setOrigin(-area.getPosition());
            paintEntireComponent(g, true);
        }
        veil.cover(pedal);
        veil.setVisible(true);
    } else if (!blindTest.on) {
        veil.setVisible(false);
    }
    veil.repaint();
    bar.repaint();
}

void PedalEditor::openGuts() {
    if (gutsWindow == nullptr) gutsWindow = std::make_unique<GutsWindow>(createGuts());
    gutsWindow->setVisible(true);
    gutsWindow->toFront(true);
}

}  // namespace ui
