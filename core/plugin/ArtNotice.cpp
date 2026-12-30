#include "ArtNotice.h"

#include "Theme.h"
#include "UpdateCheck.h"

namespace ui {

ArtNotice::ArtNotice(const juce::String& lab, ArtFolder::State state) {
    const bool other = state == ArtFolder::State::otherVersion;
    title = lab + (other ? "'s pictures are from another version" : "'s pictures are missing");
    const float w = (float)(kWidth - 2 * kPad);
    note = paragraph(juce::String("It plays as it should, but there is no pedal to show. Install ") +
                         (other ? "the latest PedalLab" : "PedalLab again") + ", then reopen this window.",
                     font(13.5f, false), kText, w, 4.0f);
    height = kPad + 20 + 6 + juce::roundToInt(note.getHeight()) + 16 + 30 + kPad;
    if (const auto shared = sharedArtFolders(); !shared.empty()) {
        const auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getFullPathName();
        auto folder = shared.front().getParentDirectory().getFullPathName();
        if (folder.startsWith(home + "/")) folder = "~" + folder.substring(home.length());
        byHand = paragraph("Installed by hand? The download's art folder goes in\n" + folder, font(12.0f, false), kDim, w,
                           3.0f);
        height += 10 + juce::roundToInt(byHand.getHeight());
    }
    get.setToggleState(true, juce::dontSendNotification);  // amber: the one to press
    get.setTooltip("The latest release, on GitHub");
    get.onClick = [] { juce::URL(UpdateCheck::kReleases).launchInDefaultBrowser(); };
    addAndMakeVisible(get);
    setOpaque(true);
}

juce::Rectangle<int> ArtNotice::card() const { return getLocalBounds().withSizeKeepingCentre(kWidth, height); }

void ArtNotice::resized() { get.setBounds(card().reduced(kPad).removeFromBottom(30).removeFromRight(116)); }

void ArtNotice::paint(juce::Graphics& g) {
    g.fillAll(kBackdrop);
    paintRaisedCard(g, card());
    auto r = card().reduced(kPad).toFloat();
    g.setColour(kText);
    g.setFont(font(15.0f, true));
    g.drawText(title, r.removeFromTop(20.0f), juce::Justification::centredLeft, true);
    r.removeFromTop(6.0f);
    note.draw(g, r.removeFromTop(note.getHeight()));
    r.removeFromTop(10.0f);
    byHand.draw(g, r.removeFromTop(byHand.getHeight()));
}

}  // namespace ui
