// About a lab, in a callout from the gear's settings: the 60 Cycle logo, the lab, its version and
// what it is, then links (the site, its releases, issues, 60 Cycle's other work, Ko-fi) and the
// licence.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace ui {

class AboutPanel : public juce::Component {
public:
    // `lab`: its name; `pitch`: what it is, in a sentence.
    AboutPanel(const juce::String& lab, const juce::String& pitch);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    // A link: its name on the left, where it goes on the right; opens the page.
    class Link : public juce::Button {
    public:
        Link(const juce::String& name, const juce::String& shown, const juce::String& url, bool lit);

    private:
        void paintButton(juce::Graphics& g, bool over, bool down) override;
        juce::String shown;
        bool lit;
    };

    static constexpr int kWidth = 340, kPad = 16, kRow = 32;
    juce::String lab, pitch;
    std::unique_ptr<juce::Drawable> logo;
    std::vector<std::unique_ptr<Link>> links;
    float pitchHeight = 20.0f;
    int textBottom = 0, linksBottom = 0;
};

}  // namespace ui
