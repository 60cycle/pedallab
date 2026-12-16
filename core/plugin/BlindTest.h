// Blind mode, for choosing between the A/B slots by ear (Presets.h): the slots become X and Y in
// a random order, shuffled after every pick, and a veil hides the pedal (its knobs and display
// would tell them apart) until you reveal which you preferred.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <vector>

#include "Presets.h"

namespace ui {

// The test: which slot X and Y are, and the slot picked each round. Message thread.
struct BlindTest {
    bool on = false, revealed = false;
    std::array<int, 2> slots{0, 1};  // X's and Y's
    std::vector<int> picks;          // the slot preferred, per round

    void start() {
        on = true;
        revealed = false;
        picks.clear();
        shuffle();
    }
    void shuffle() { slots = juce::Random::getSystemRandom().nextBool() ? std::array{0, 1} : std::array{1, 0}; }
    void prefer(int xy) {
        picks.push_back(slots[(size_t)xy]);
        shuffle();
    }
    int slotFor(int xy) const { return slots[(size_t)xy]; }
    int xyFor(int slot) const { return slots[0] == slot ? 0 : 1; }
};

// The veil over the pedal while the test is on: the pedal blurred past reading, and a card with X
// and Y to play, a choice per round and Reveal; then which slot won and what A and B were.
class BlindVeil : public juce::Component {
public:
    BlindVeil(BlindTest& test, Presets& presets);
    // The pedal as it looks now, blurred: taken once when the test starts, so flipping the
    // slots changes nothing behind the veil.
    void cover(const juce::Image& pedal);
    void setScale(float s) { veilScale = s; }  // the top bar's
    std::function<void()> onChanged;  // a slot was chosen, or the test ended: the bar shows it
    // Its buttons: X or Y (0, 1) to play, preferred; Reveal; Listen again; Done.
    void play(int xy);
    void prefer(int xy);
    void reveal();
    void again();
    void done();
    int xyOf(int slot) const { return test.xyFor(slot); }  // which of X and Y the slot is now

    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    enum class Hit { none, x, y, preferX, preferY, reveal, again, done };
    // Its layout, in the top bar's units.
    float scale() const { return veilScale; }
    juce::Rectangle<float> card() const;
    juce::Rectangle<float> area(Hit h) const;
    Hit hitAt(juce::Point<float> p) const;
    void button(juce::Graphics& g, Hit h, const juce::String& text, bool primary) const;
    juce::String resultLine() const;
    void changed();

    BlindTest& test;
    Presets& presets;
    juce::Image blurred;
    float veilScale = 1.0f;
    Hit hover = Hit::none;
};

}  // namespace ui
