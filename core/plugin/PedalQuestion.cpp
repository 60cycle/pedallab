#include "PedalQuestion.h"

#include <cmath>

#include "Dialogs.h"
#include "Theme.h"

namespace ui {

namespace {
constexpr int kHintHeight = 32, kButtonWidth = 84, kButtonHeight = 30;
const juce::String kWaitingHint = "No MIDI from your host? Map the pedal to the Expression parameter.";
const juce::String kFoundHint = "Toe fills the bar. Wrong way? Invert.";
}  // namespace

PedalQuestion::PedalQuestion(PedalSetup& p, juce::AudioProcessorValueTreeState& apvts, const juce::String& labName,
                             const juce::String& bodyText)
    : pedal(p), title("Play " + labName + " with a pedal?"), body(bodyText), glass(p, apvts) {
    noPedalButton.onClick = [this] { noPedal(); };
    doneButton.onClick = [this] { done(); };
    doneButton.setToggleState(true, juce::dontSendNotification);  // amber: the one to press
    for (auto* c : std::initializer_list<juce::Component*>{&glass, &noPedalButton, &doneButton}) addAndMakeVisible(c);

    const int w = kWidth - 2 * kPad;
    glassY = kTop + 20 + 2 + (int)std::ceil(dimText(body, 13.0f).getHeight()) + 14;
    glass.setBounds(kPad, glassY, w, PedalGlass::kHeight);
    hintY = glass.getBottom() + 8;
    const int buttonsY = hintY + kHintHeight + 14;
    doneButton.setBounds(kPad + w - kButtonWidth, buttonsY, kButtonWidth, kButtonHeight);
    noPedalButton.setBounds(doneButton.getX() - 8 - kButtonWidth, buttonsY, kButtonWidth, kButtonHeight);
    setSize(kWidth, buttonsY + kButtonHeight + kTop);

    pedal.startLearn();  // listening from the start: moving the pedal is the answer
    startTimerHz(15);
    timerCallback();
}

PedalQuestion::~PedalQuestion() {
    if (!answered) pedal.stopLearn();  // closed unanswered: asked again next time
}

void PedalQuestion::noPedal() {
    answered = true;
    pedal.chooseNoPedal();
    const auto then = onNoPedal;
    close();
    if (then) then();
}

void PedalQuestion::done() {
    if (!pedal.finishLearn()) {  // barely moved: once more
        pedal.startLearn();
        glass.note("BARELY MOVED: ROCK IT ALL THE WAY");
        return;
    }
    answered = true;
    const auto then = onDone;
    close();
    if (then) then();
}

void PedalQuestion::close() {
    stopTimer();
    dismissCallout(*this);
}

void PedalQuestion::timerCallback() {
    const bool found = pedal.learnFound();
    doneButton.setEnabled(found);
    const auto& now = found ? kFoundHint : kWaitingHint;
    if (now != hint) {
        hint = now;
        repaint();
    }
}

juce::TextLayout PedalQuestion::dimText(const juce::String& text, float size) const {
    juce::AttributedString a;
    a.append(text, font(size, false), kDim);
    juce::TextLayout layout;
    layout.createLayout(a, (float)(kWidth - 2 * kPad));
    return layout;
}

void PedalQuestion::paint(juce::Graphics& g) {
    g.fillAll(kPanel);
    const float w = (float)(kWidth - 2 * kPad);
    g.setColour(kText);
    g.setFont(font(14.0f, true));
    g.drawText(title, kPad, kTop, (int)w, 20, juce::Justification::centredLeft, true);
    dimText(body, 13.0f).draw(g, {(float)kPad, (float)kTop + 22.0f, w, (float)(glassY - kTop - 22)});
    dimText(hint, 12.0f).draw(g, {(float)kPad, (float)hintY, w, (float)kHintHeight});
}

}  // namespace ui
