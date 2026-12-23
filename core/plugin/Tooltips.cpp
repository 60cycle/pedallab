#include "Tooltips.h"

#include <algorithm>
#include <cmath>
#include <regex>
#include <string>
#include <utility>
#include <vector>

#include "Theme.h"

namespace ui {

namespace {
constexpr float kMaxWidth = 370.0f;  // the box, at most
constexpr float kPadX = 13.0f, kPadTop = 10.0f, kPadBottom = 11.0f, kCorner = 7.0f;
constexpr int kShadow = 12;  // room around the box for its shadow
const juce::Colour kBezel{0xff4a4640}, kRing{0xff1a1917}, kRule{0xff2a2724};

// A choice's key, as printed on the pedal: capitals ("BUF", "HEEL / TOE").
const std::string kKey = "[A-Z][A-Z0-9/ ]*[A-Z0-9]";

// A tooltip's parts, in the order they show.
struct Tip {
    struct Block {
        juce::String text;                                           // a paragraph, or
        std::vector<std::pair<juce::String, juce::String>> choices;  // KEY, what it is
    };
    juce::String title, hint;
    std::vector<Block> blocks;
};

// Split after each ". " that the next sentence doesn't continue in lower case.
juce::StringArray sentences(const juce::String& text) {
    juce::StringArray out;
    int start = 0;
    for (int i = 0; i + 2 < text.length(); ++i)
        if (text[i] == '.' && text[i + 1] == ' ' && !juce::CharacterFunctions::isLowerCase(text[i + 2])) {
            out.add(text.substring(start, i + 1));
            start = i + 2;
        }
    out.add(text.substring(start));
    out.removeEmptyStrings();
    return out;
}

bool isHint(const juce::String& sentence) {
    for (const char* gesture : {"Drag", "Click", "Double-click", "Turn it", "Scroll"})
        if (sentence.startsWith(gesture)) return true;
    return false;
}

Tip parse(const juce::String& text) {
    static const std::regex key("^" + kKey + "$"), item("^(" + kKey + ") = (.*)$"),
        between("[,;] (?=" + kKey + " = )"), named("^(" + kKey + "): (.*)$");
    Tip tip;
    auto rest = text.trim();

    // a name of a word or two before the first colon ("Source: ...") is the title
    const int colon = rest.indexOf(": ");
    if (colon > 0) {
        const auto name = rest.substring(0, colon);
        if (!name.containsAnyOf(".,()") && juce::StringArray::fromTokens(name, false).size() <= 2 &&
            !std::regex_match(name.toStdString(), key)) {
            tip.title = name;
            rest = rest.substring(colon + 2);
            rest = rest.substring(0, 1).toUpperCase() + rest.substring(1);
        }
    }

    // how to use it: the sentences at the end that say so, unless that is all there is
    auto parts = sentences(rest);
    while (parts.size() > 1 && isHint(parts[parts.size() - 1])) {
        tip.hint = parts[parts.size() - 1] + (tip.hint.isEmpty() ? "" : " " + tip.hint);
        parts.remove(parts.size() - 1);
    }
    tip.hint = tip.hint.trimCharactersAtEnd(".");

    // the rest: paragraphs, and choices ("BUF = ..., SC = ...", or "ORIG: ...")
    for (const auto& sentence : parts) {
        const auto s = sentence.trimCharactersAtEnd(".").toStdString();
        std::vector<std::pair<juce::String, juce::String>> found;
        std::smatch m;
        if (std::regex_match(s, item)) {
            for (std::sregex_token_iterator it(s.begin(), s.end(), between, -1), end; it != end; ++it) {
                const std::string one = *it;
                if (std::regex_match(one, m, item)) found.emplace_back(m[1].str(), m[2].str());
            }
        } else if (std::regex_match(s, m, named)) {
            found.emplace_back(m[1].str(), m[2].str());
        }
        const bool list = !found.empty();
        if (tip.blocks.empty() || tip.blocks.back().choices.empty() == list) tip.blocks.emplace_back();
        auto& block = tip.blocks.back();
        if (list)
            block.choices.insert(block.choices.end(), found.begin(), found.end());
        else
            block.text += (block.text.isEmpty() ? "" : " ") + sentence;
    }
    return tip;
}

// The tip laid out in its box, from the box's top left corner.
struct Laid {
    struct Part {
        juce::TextLayout layout;
        juce::Point<float> at;
    };
    std::vector<Part> parts;
    float ruleY = -1.0f;  // the line over the hint, if any
    juce::Point<int> size;
};

juce::TextLayout textLayout(const juce::String& text, const juce::FontOptions& font, juce::Colour colour,
                            float width) {
    juce::AttributedString s;
    s.setLineSpacing(2.0f);
    s.append(text, font, colour);
    juce::TextLayout layout;
    layout.createLayout(s, width);
    return layout;
}

Laid layOut(const Tip& tip) {
    const float width = kMaxWidth - 2.0f * kPadX;
    const juce::FontOptions body(14.0f), bold(14.0f, juce::Font::bold),
        title = juce::FontOptions(13.5f, juce::Font::bold).withKerningFactor(0.09f), hint(13.0f);
    Laid laid;
    float y = kPadTop, right = 0.0f;
    auto place = [&](juce::TextLayout layout, float x) {  // at y; its height
        const float h = layout.getHeight();
        right = std::max(right, x + layout.getWidth());
        laid.parts.push_back({std::move(layout), {kPadX + x, y}});
        return h;
    };

    if (tip.title.isNotEmpty()) y += place(textLayout(tip.title.toUpperCase(), title, kAmber, width), 0.0f) + 3.0f;
    for (size_t b = 0; b < tip.blocks.size(); ++b) {
        const auto& block = tip.blocks[b];
        if (b > 0) y += 6.0f;
        if (block.choices.empty()) {
            y += place(textLayout(block.text, body, kText, width), 0.0f);
            continue;
        }
        float keys = 0.0f;
        for (const auto& [k, what] : block.choices)
            keys = std::max(keys, textLayout(k, bold, kAmber, width).getWidth());
        keys += 10.0f;
        for (size_t c = 0; c < block.choices.size(); ++c) {
            if (c > 0) y += 2.0f;
            const auto& [k, what] = block.choices[c];
            const float hk = place(textLayout(k, bold, kAmber, width), 0.0f);
            y += std::max(hk, place(textLayout(what, body, kText, width - keys), keys));
        }
    }
    if (tip.hint.isNotEmpty()) {
        laid.ruleY = y + 7.0f;
        y = laid.ruleY + 6.0f;
        y += place(textLayout(tip.hint, hint, kDim, width), 0.0f);
    }
    laid.size = {(int)std::ceil(right + 2.0f * kPadX), (int)std::ceil(y + kPadBottom)};
    return laid;
}
}  // namespace

Tooltips::Tooltips(juce::Component* parent) : juce::TooltipWindow(parent, 600) {
    setLookAndFeel(&look);
    setOpaque(false);  // the rounded corners and the shadow show the editor
    // Never the component under the mouse: JUCE's window would then find no tip there, hide, and
    // show again on its next tick, flickering.
    setInterceptsMouseClicks(false, false);
}

Tooltips::~Tooltips() { setLookAndFeel(nullptr); }

juce::Rectangle<int> Tooltips::Look::getTooltipBounds(const juce::String& tip, juce::Point<int> pos,
                                                      juce::Rectangle<int> parentArea) {
    const auto size = layOut(parse(tip)).size;
    // below right of the pointer; in the far half, above or left of it, its shadow clear of it too
    const int x = pos.x > parentArea.getCentreX() ? pos.x - size.x - kShadow - 4 : pos.x + 16;
    const int y = pos.y > parentArea.getCentreY() ? pos.y - size.y - kShadow - 4 : pos.y + 24;
    return juce::Rectangle<int>(x, y, size.x, size.y).constrainedWithin(parentArea).expanded(kShadow);
}

void Tooltips::Look::drawTooltip(juce::Graphics& g, const juce::String& tip, int width, int height) {
    const auto laid = layOut(parse(tip));
    const auto box = juce::Rectangle<float>((float)width, (float)height).reduced((float)kShadow);

    // the display's glass: a dark pane in a thin bezel
    juce::Path outline;
    outline.addRoundedRectangle(box.expanded(2.0f), kCorner + 2.0f);
    juce::DropShadow(juce::Colours::black.withAlpha(0.55f), kShadow - 2, {0, 3}).drawForPath(g, outline);
    g.setColour(kRing);
    g.fillPath(outline);
    g.setColour(kScreen);
    g.fillRoundedRectangle(box, kCorner);
    g.setColour(kBezel);
    g.drawRoundedRectangle(box.reduced(0.5f), kCorner, 1.0f);

    for (const auto& p : laid.parts)
        p.layout.draw(g, {box.getX() + p.at.x, box.getY() + p.at.y, p.layout.getWidth(), p.layout.getHeight()});
    if (laid.ruleY >= 0.0f) {
        g.setColour(kRule);
        g.fillRect(box.getX() + kPadX, box.getY() + laid.ruleY, box.getWidth() - 2.0f * kPadX, 1.0f);
    }
}

}  // namespace ui
