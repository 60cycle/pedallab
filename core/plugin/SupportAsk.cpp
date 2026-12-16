#include "SupportAsk.h"

#include <BinaryData.h>

#include "Icons.h"
#include "Presets.h"
#include "Theme.h"

namespace ui {

namespace {
constexpr juce::int64 kHour = 60 * 60 * 1000, kDay = 24 * kHour;
constexpr int kFirstAsk = 10;  // sessions of a lab before it asks
constexpr juce::int64 kFirstWait = 2 * kDay, kLater = 14 * kDay, kUnanswered = kDay;

// Read fresh each time: other instances, and other labs, write it too.
std::unique_ptr<juce::PropertiesFile> settings() {
    static juce::InterProcessLock lock("PedalLabSupportAsk");
    juce::PropertiesFile::Options options;
    options.storageFormat = juce::PropertiesFile::storeAsXML;
    options.millisecondsBeforeSaving = -1;  // saved when asked
    options.processLock = &lock;
    const auto folder = Presets::makerFolder();
    folder.createDirectory();
    return std::make_unique<juce::PropertiesFile>(folder.getChildFile("SupportAsk.settings"), options);
}

juce::int64 longValue(juce::PropertiesFile& s, const juce::String& key) { return s.getValue(key).getLargeIntValue(); }

// The note, its lines opened up to read as a letter.
juce::TextLayout layout(const juce::String& text, const juce::Font& f, juce::Colour c, float width) {
    juce::AttributedString s(text);
    s.setFont(f);
    s.setColour(c);
    s.setLineSpacing(4.0f);
    juce::TextLayout t;
    t.createLayout(s, width);
    return t;
}

// "Don't show this again": a small dim box and its line, quieter than the buttons beside it.
class Tick : public juce::Button {
public:
    Tick() : juce::Button("Don't show this again") { setClickingTogglesState(true); }

private:
    void paintButton(juce::Graphics& g, bool over, bool) override {
        auto r = getLocalBounds().toFloat();
        const auto box = r.removeFromLeft(12.0f).withSizeKeepingCentre(12.0f, 12.0f);
        g.setColour(kDim.withAlpha(over ? 0.8f : 0.4f));
        g.drawRoundedRectangle(box.reduced(0.5f), 3.0f, 1.0f);
        if (getToggleState()) {
            g.setColour(kDim);
            g.fillRoundedRectangle(box.reduced(3.0f), 1.0f);
        }
        r.removeFromLeft(7.0f);
        g.setColour(over ? kText : kDim);
        g.setFont(font(11.5f, false));
        g.drawText(getButtonText(), r, juce::Justification::centredLeft, true);
    }
};

// The one to press: amber, a cup and its words.
class Coffee : public juce::Button {
public:
    Coffee() : juce::Button("Buy me a coffee") { setTooltip("ko-fi.com/patrickiel"); }
    static constexpr float kIcon = 15.0f, kGap = 6.0f, kSide = 14.0f;
    static juce::Font face() { return font(15.0f, false); }
    int widthNeeded() const {
        const float words = juce::GlyphArrangement::getStringWidth(face(), getButtonText());
        return juce::roundToInt(2.0f * kSide + kIcon + kGap + words + 1.0f);
    }

private:
    void paintButton(juce::Graphics& g, bool over, bool down) override {
        auto r = getLocalBounds().toFloat();
        g.setColour(down ? kAmber.darker(0.1f) : over ? kAmber.brighter(0.15f) : kAmber);
        g.fillRoundedRectangle(r, 4.0f);
        r.reduce(kSide, 0.0f);
        g.setColour(kInk);
        icons::stroke(g, icons::cup(), r.removeFromLeft(kIcon).withSizeKeepingCentre(kIcon, kIcon));
        r.removeFromLeft(kGap);
        g.setFont(face());
        g.drawText(getButtonText(), r, juce::Justification::centredLeft, false);
    }
};
}  // namespace

// ---- when to ask

int SupportAsk::opened(const juce::String& lab) {
    auto s = settings();
    const auto now = juce::Time::currentTimeMillis();
    int sessions = s->getIntValue(lab + "Sessions");
    if (now - longValue(*s, lab + "LastOpen") >= kHour) s->setValue(lab + "Sessions", ++sessions);
    s->setValue(lab + "LastOpen", now);
    if (!s->containsKey(lab + "FirstUse")) s->setValue(lab + "FirstUse", now);
    const bool due = s->getValue("Answer").isEmpty() && now >= longValue(*s, "AskAgain") && sessions >= kFirstAsk &&
                     now - longValue(*s, lab + "FirstUse") >= kFirstWait;
    if (due) s->setValue("AskAgain", now + kUnanswered);
    s->saveIfNeeded();
    return due ? sessions : 0;
}

void SupportAsk::answered(Answer answer) {
    auto s = settings();
    if (answer == Answer::later)
        s->setValue("AskAgain", juce::Time::currentTimeMillis() + kLater);
    else
        s->setValue("Answer", answer == Answer::never ? "never" : "supported");
    s->saveIfNeeded();
}

// ---- the card

SupportCard::SupportCard(const juce::String& lab, int sessions)
    : tick(std::make_unique<Tick>()), coffee(std::make_unique<Coffee>()) {
    int size = 0;
    if (const char* svg = BinaryData::getNamedResource((lab.toLowerCase() + "logolight_svg").toRawUTF8(), size))
        logo = juce::Drawable::createFromImageData(svg, (size_t)size);
    signature = juce::Drawable::createFromImageData(BinaryData::signature_svg, BinaryData::signature_svgSize);

    title = juce::String(sessions) + " sessions in. I hope it has earned its spot.";
    note = "I rebuild every PedalLab pedal from its real circuit, part by part, and give it away. If " + lab +
           " is worth a coffee to you, that is what keeps the next one coming.";
    noteHeight = layout(note, font(13.5f, false), kText, (float)(kWidth - 2 * kPad)).getHeight();
    // the logo, the title, the note, the signature and its line; a rule; the row
    height = kPad + 24 + 16 + 20 + 6 + juce::roundToInt(noteHeight) + 14 + 38 + 4 + 16 + 16 + 1 + 16 + 30 + 16;

    styleButton(notNow);
    tick->onClick = [this] { notNow.setButtonText(tick->getToggleState() ? "Close" : "Not now"); };
    notNow.onClick = [this] { dismiss(); };
    coffee->onClick = [this] {
        juce::URL(kKofi).launchInDefaultBrowser();
        answer(SupportAsk::Answer::supported);
    };
    for (auto* c : std::initializer_list<juce::Component*>{tick.get(), &notNow, coffee.get()}) addAndMakeVisible(c);
    setWantsKeyboardFocus(true);
}

SupportCard::~SupportCard() = default;

juce::Rectangle<int> SupportCard::card() const { return getLocalBounds().withSizeKeepingCentre(kWidth, height); }

void SupportCard::resized() {
    auto row = card().reduced(kPad, 0).removeFromBottom(16 + 30).removeFromTop(30);
    coffee->setBounds(row.removeFromRight(static_cast<Coffee&>(*coffee).widthNeeded()));
    row.removeFromRight(8);
    notNow.setBounds(row.removeFromRight(84));
    row.removeFromRight(8);
    tick->setBounds(row);
}

void SupportCard::paint(juce::Graphics& g) {
    g.fillAll(juce::Colours::black.withAlpha(0.5f));
    const auto c = card();
    juce::Path shape;
    shape.addRoundedRectangle(c.toFloat(), 8.0f);
    juce::DropShadow(juce::Colours::black.withAlpha(0.5f), 32, {0, 12}).drawForPath(g, shape);
    g.setColour(kPanel);
    g.fillPath(shape);
    g.setColour(kLine);
    g.strokePath(shape, juce::PathStrokeType(1.0f));

    const float x = (float)(c.getX() + kPad), w = (float)(kWidth - 2 * kPad);
    float y = (float)(c.getY() + kPad);
    if (logo != nullptr) logo->drawWithin(g, {x, y, 200.0f, 24.0f}, juce::RectanglePlacement::xLeft, 1.0f);
    y += 24.0f + 16.0f;
    g.setColour(kText);
    g.setFont(font(15.0f, true));
    g.drawText(title, juce::Rectangle<float>(x, y, w, 20.0f), juce::Justification::centredLeft, true);
    y += 20.0f + 6.0f;
    layout(note, font(13.5f, false), kText, w).draw(g, {x, y, w, noteHeight});
    y += noteHeight + 14.0f;
    if (signature != nullptr) signature->drawWithin(g, {x, y, 200.0f, 38.0f}, juce::RectanglePlacement::xLeft, 1.0f);
    y += 38.0f + 4.0f;
    g.setColour(kDim);
    g.setFont(font(12.0f, false));
    g.drawText("60 Cycle, maker of PedalLab", juce::Rectangle<float>(x, y, w, 16.0f), juce::Justification::centredLeft);
    y += 16.0f + 16.0f;
    g.setColour(kLine);
    g.fillRect((float)c.getX(), y, (float)c.getWidth(), 1.0f);
}

void SupportCard::mouseDown(const juce::MouseEvent& e) {
    if (!card().contains(e.getPosition())) dismiss();
}

bool SupportCard::keyPressed(const juce::KeyPress& key) {
    if (key != juce::KeyPress::escapeKey) return false;
    dismiss();
    return true;
}

void SupportCard::dismiss() { answer(tick->getToggleState() ? SupportAsk::Answer::never : SupportAsk::Answer::later); }

void SupportCard::answer(SupportAsk::Answer a) {
    const auto done = onAnswer;  // may delete this
    if (done) done(a);
}

}  // namespace ui
