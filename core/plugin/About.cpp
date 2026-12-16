#include "About.h"

#include <BinaryData.h>

#include "Theme.h"
#include "UpdateCheck.h"

namespace ui {

namespace {
juce::TextLayout layout(const juce::String& text, const juce::Font& f, juce::Colour c, float width) {
    juce::AttributedString s(text);
    s.setFont(f);
    s.setColour(c);
    juce::TextLayout t;
    t.createLayout(s, width);
    return t;
}
}  // namespace

AboutPanel::Link::Link(const juce::String& name, const juce::String& where, const juce::String& url, bool isLit)
    : juce::Button(name), shown(where), lit(isLit) {
    setTooltip(url);
    onClick = [url] { juce::URL(url).launchInDefaultBrowser(); };
}

void AboutPanel::Link::paintButton(juce::Graphics& g, bool over, bool) {
    auto r = getLocalBounds().toFloat();
    if (over) {
        g.setColour(kHover);
        g.fillRoundedRectangle(r, 4.0f);
    }
    r.reduce(8.0f, 0.0f);
    g.setColour(lit ? kBrass : kDim);
    g.setFont(font(12.0f, false));
    g.drawText(shown, r, juce::Justification::centredRight, true);
    g.setColour(lit ? kAmber : kText);
    g.setFont(font(13.5f, false));
    g.drawText(getButtonText(), r, juce::Justification::centredLeft, true);
}

AboutPanel::AboutPanel(const juce::String& labName, const juce::String& what) : lab(labName), pitch(what) {
    logo = juce::Drawable::createFromImageData(BinaryData::logo60cycle_svg, BinaryData::logo60cycle_svgSize);

    const juce::String site = "https://github.com/60cycle/pedallab";
    const struct {
        const char *name, *shown;
        juce::String url;
        bool lit;
    } rows[] = {
        {"PedalLab website", "github.com/60cycle/pedallab", site, false},
        {"Check for updates", "Releases", UpdateCheck::kReleases, false},
        {"Report a bug", "Issues", site + "/issues", false},
        {"More from 60 Cycle", "github.com/60cycle", "https://github.com/60cycle", false},
        {"Support on Ko-fi", "ko-fi.com/patrickiel", "https://ko-fi.com/patrickiel", true},
    };
    for (const auto& row : rows) {
        links.push_back(std::make_unique<Link>(row.name, row.shown, row.url, row.lit));
        addAndMakeVisible(*links.back());
    }

    const float w = (float)(kWidth - 2 * kPad);
    pitchHeight = layout(pitch, font(14.0f, false), kText, w).getHeight();
    // the logo, the lab, its version, what it is, who made it; a rule; the links; a rule; the licence
    const int text = 20 + 28 + 14 + 20 + 2 + 16 + 12 + juce::roundToInt(pitchHeight) + 4 + 18;
    const int height = text + 14 + 1 + 6 + (int)links.size() * kRow + 6 + 1 + 10 + 16 + 14;
    setSize(kWidth, height);
}

void AboutPanel::resized() {
    float y = 20.0f + 28.0f + 14.0f + 20.0f + 2.0f + 16.0f + 12.0f + pitchHeight + 4.0f + 18.0f;
    textBottom = juce::roundToInt(y);
    int row = textBottom + 14 + 1 + 6;
    for (auto& link : links) {
        link->setBounds(kPad - 8, row, getWidth() - 2 * kPad + 16, kRow);
        row += kRow;
    }
    linksBottom = row;
}

void AboutPanel::paint(juce::Graphics& g) {
    g.fillAll(kPanel);
    const float x = (float)kPad, w = (float)(getWidth() - 2 * kPad);
    float y = 20.0f;
    if (logo != nullptr) {
        logo->drawWithin(g, {x, y, 158.0f, 28.0f}, juce::RectanglePlacement::xLeft, 1.0f);
    }
    y += 28.0f + 14.0f;
    g.setColour(kText);
    g.setFont(font(15.0f, true));
    g.drawText(lab, juce::Rectangle<float>(x, y, w, 20.0f), juce::Justification::centredLeft);
    y += 20.0f + 2.0f;
    g.setColour(kDim);
    g.setFont(font(12.5f, false));
    g.drawText("Version " + UpdateCheck::current(), juce::Rectangle<float>(x, y, w, 16.0f),
               juce::Justification::centredLeft);
    y += 16.0f + 12.0f;
    layout(pitch, font(14.0f, false), kText, w).draw(g, {x, y, w, pitchHeight});
    y += pitchHeight + 4.0f;
    g.setColour(kDim);
    g.setFont(font(13.0f, false));
    g.drawText("Part of PedalLab. Made by 60 Cycle.", juce::Rectangle<float>(x, y, w, 18.0f),
               juce::Justification::centredLeft);

    g.setColour(kLine);
    g.fillRect((float)kPad, (float)textBottom + 14.0f, w, 1.0f);
    g.fillRect((float)kPad, (float)linksBottom + 6.0f, w, 1.0f);
    g.setColour(kDim);
    g.setFont(font(11.5f, false));
    g.drawText("Free and open source software, GNU AGPL-3.0.",
               juce::Rectangle<float>(x, (float)linksBottom + 6.0f + 1.0f + 10.0f, w, 16.0f),
               juce::Justification::centredLeft);
}

}  // namespace ui
