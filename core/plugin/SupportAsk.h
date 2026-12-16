// Asking for a coffee on Ko-fi once someone uses a lab regularly: a card over the pedal, a note
// signed by its maker. Never early: from a lab's 10th session, at least two days after its first,
// as its window opens. "Not now" asks again two weeks later; "Don't show this again", or Support
// pressed, never again, in any lab. Ko-fi also stays under the gear and in About.
//
// A session: the editor opened on screen (not in editorshot or plugintest) at least an hour after
// it last was. What it keeps is shared by every lab: SupportAsk.settings in the 60 Cycle folder,
// beside each lab's presets.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace ui {

inline constexpr const char* kKofi = "https://ko-fi.com/patrickiel";

namespace SupportAsk {
enum class Answer { later, never, supported };

// The lab's editor opened on screen: counts a session; the lab's sessions if it is time to ask,
// else 0. Asking holds off the next ask a day, in case the window closes unanswered.
int opened(const juce::String& lab);
void answered(Answer answer);
}  // namespace SupportAsk

// The card, centred over the pedal, which it dims: the lab's logo, a note, the signature, then
// "Don't show this again", Not now and Buy me a coffee. A click beside it or Escape is Not now.
class SupportCard : public juce::Component {
public:
    SupportCard(const juce::String& lab, int sessions);
    ~SupportCard() override;
    std::function<void(SupportAsk::Answer)> onAnswer;  // may delete the card

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    static constexpr int kWidth = 440, kPad = 20;
    void answer(SupportAsk::Answer a);
    void dismiss();  // Not now, or never if ticked
    juce::Rectangle<int> card() const;  // centred

    juce::String title, note;
    std::unique_ptr<juce::Drawable> logo, signature;
    float noteHeight = 0.0f;
    int height = 0;
    std::unique_ptr<juce::Button> tick, coffee;
    juce::TextButton notNow{"Not now"};
};

}  // namespace ui
