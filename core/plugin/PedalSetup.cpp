#include "PedalSetup.h"

#include <cmath>

#include "Presets.h"

namespace {
constexpr float kLearnMargin = 0.02f;  // learned ends pulled in so they are reached reliably
// The setup a new instance of any lab starts from, as Learn, Invert or Reset last left it (not what automatic
// mode found: a new instance finds the pedal plugged in then): the pedal and how it is read.
constexpr const char* kRig[] = {params::id::midiChannel, params::id::midiCc, params::id::autoRange,
                                params::id::rangeLow,    params::id::rangeHigh, params::id::invert};
std::unique_ptr<juce::PropertiesFile> rigFile() { return Presets::makerSettings("ExpressionPedal"); }
}  // namespace

PedalSetup::Values::Values(juce::AudioProcessorValueTreeState& a, const char* position)
    : pedal(a.getRawParameterValue(position)),
      expression(a.getRawParameterValue(params::id::expression)),
      rangeLow(a.getRawParameterValue(params::id::rangeLow)),
      rangeHigh(a.getRawParameterValue(params::id::rangeHigh)),
      autoRange(a.getRawParameterValue(params::id::autoRange)),
      invert(a.getRawParameterValue(params::id::invert)),
      midiChannel(a.getRawParameterValue(params::id::midiChannel)),
      midiCc(a.getRawParameterValue(params::id::midiCc)) {}

PedalSetup::PedalSetup(juce::AudioProcessorValueTreeState& state, const char* knobId)
    : apvts(state),
      values(state, knobId != nullptr ? knobId : params::id::pedal),
      knob(knobId != nullptr ? state.getParameter(knobId) : nullptr) {
    recall();
    lastExpression = values.expression->load();  // not the default: only real moves count
}

void PedalSetup::remember() const {
    auto file = rigFile();
    for (const auto* id : kRig) file->setValue(id, apvts.getRawParameterValue(id)->load());
    file->saveIfNeeded();
}

void PedalSetup::recall() {
    const auto file = rigFile();
    bool recalled = false;
    for (const auto* id : kRig)
        if (file->containsKey(id)) {
            params::set(apvts, id, (float)file->getDoubleValue(id));
            recalled = true;
        }
    if (recalled && apvts.processor.wrapperType == juce::AudioProcessor::wrapperType_LV2) triggerAsyncUpdate();
}

void PedalSetup::handleAsyncUpdate() {
    for (const auto* id : kRig) params::set(apvts, id, apvts.getRawParameterValue(id)->load());  // as it is now
}

PedalSettings PedalSetup::settings() const {
    PedalSettings s;
    s.channel = (int)values.midiChannel->load();
    s.cc = (int)values.midiCc->load();
    s.autoRange = params::isOn(values.autoRange);
    s.low = values.rangeLow->load();
    s.high = values.rangeHigh->load();
    s.invert = params::isOn(values.invert);
    return s;
}

double PedalSetup::readBlock(const juce::MidiBuffer& midi) {
    // The Pedal parameter (or the knob) when it moves, otherwise the Expression parameter or MIDI.
    input.beginBlock(settings());
    if (restored.exchange(false)) {
        lastParamPedal = -1.0f;
        lastExpression = values.expression->load();
    }
    const float paramPedal = values.pedal->load();
    if (!juce::exactlyEqual(paramPedal, lastParamPedal)) {
        lastParamPedal = paramPedal;
        input.onPedalParameter(paramPedal);
    }
    const float expression = values.expression->load();
    if (!juce::exactlyEqual(expression, lastExpression)) {
        lastExpression = expression;
        input.onExpressionParameter(expression);
    }
    for (const auto meta : midi) {
        const auto msg = meta.getMessage();
        if (msg.isController()) input.onController(msg.getChannel(), msg.getControllerNumber(), msg.getControllerValue());
    }
    const double at = input.target();
    if (knob != nullptr && std::abs((float)at - values.pedal->load()) > 1e-5f) {
        // The MIDI pedal or Expression moved it: the knob turns, the host sees it, and it is no
        // move of the knob's own next block.
        knob->setValueNotifyingHost(knob->convertTo0to1((float)at));
        lastParamPedal = values.pedal->load();
    }
    return at;
}

bool PedalSetup::hasSomethingToSave() const {
    return input.adoptRequest.load(std::memory_order_relaxed) >= 0 || input.rangeDirty.load(std::memory_order_relaxed);
}

void PedalSetup::save() {
    const int adopted = input.adoptRequest.exchange(-1);
    if (adopted >= 0) {
        params::set(apvts, params::id::midiChannel, (float)(adopted / 128 + 1));
        params::set(apvts, params::id::midiCc, (float)(adopted % 128));
    }
    if (input.rangeDirty.exchange(false) && params::isOn(values.autoRange)) {
        params::set(apvts, params::id::rangeLow, input.rangeLow.load());
        params::set(apvts, params::id::rangeHigh, input.rangeHigh.load());
    }
}

bool PedalSetup::finishLearn() {
    input.learning.store(false);
    float lo, hi;
    const int best = input.learnBest.load();
    if (best >= 0 && input.learnBestCount.load() >= 3) {
        // A MIDI controller moved: listen to exactly that one from now on.
        lo = (float)input.learnBestLow.load() / 127.0f;
        hi = (float)input.learnBestHigh.load() / 127.0f;
        if (hi - lo < 0.05f) return false;
        params::set(apvts, params::id::midiChannel, (float)(best / 128 + 1));
        params::set(apvts, params::id::midiCc, (float)(best % 128));
    } else {
        // No MIDI reached the plugin: the host's MIDI learn drives the Expression parameter.
        lo = input.learnExprLow.load();
        hi = input.learnExprHigh.load();
        if (hi - lo < 0.05f) return false;
    }
    const float margin = kLearnMargin * (hi - lo);
    params::set(apvts, params::id::rangeLow, lo + margin);
    params::set(apvts, params::id::rangeHigh, hi - margin);
    params::set(apvts, params::id::autoRange, 0.0f);
    remember();
    return true;
}

void PedalSetup::reset() {
    input.learning.store(false);
    params::set(apvts, params::id::rangeLow, 0.0f);
    params::set(apvts, params::id::rangeHigh, 1.0f);
    params::set(apvts, params::id::autoRange, 1.0f);
    params::set(apvts, params::id::invert, 0.0f);
    params::set(apvts, params::id::midiChannel, 0.0f);
    params::set(apvts, params::id::midiCc, -1.0f);
    input.requestReset();
    remember();
}

juce::String PedalSetup::rangeText() const {
    auto pct = [](float v) { return juce::String(juce::roundToInt(v * 100.0f)) + "%"; };
    juce::String text;
    if (params::isOn(values.autoRange)) {
        const float lo = input.observedLow.load(), hi = input.observedHigh.load();
        text = lo >= 0.0f && hi - lo >= 0.03f ? "Range auto: " + pct(lo) + "-" + pct(hi)
                                              : juce::String("Range auto: rock the pedal once");
    } else {
        text = "Range learned: " + pct(values.rangeLow->load()) + "-" + pct(values.rangeHigh->load());
    }
    return text + (params::isOn(values.invert) ? ", inverted" : "");
}

juce::String PedalSetup::midiText() const {
    const int ch = (int)values.midiChannel->load(), cc = (int)values.midiCc->load();
    const juce::String chText = ch == 0 ? juce::String("any channel") : "channel " + juce::String(ch);
    if (cc >= 0) return "MIDI CC " + juce::String(cc) + ", " + chText;
    const int adopted = input.adopted.load();
    if (adopted >= 0) return "MIDI CC " + juce::String(adopted % 128) + ", channel " + juce::String(adopted / 128 + 1);
    if (input.expressionSeen.load()) return "Expression parameter (host MIDI learn)";
    return "Waiting: MIDI CC, or map the Expression parameter";
}

PedalSetup::Status PedalSetup::status() const {
    if (!isLearning()) return {rangeText(), midiText()};
    const int best = input.learnBest.load();
    if (best >= 0 && input.learnBestCount.load() >= 3)
        return {"Rock heel to toe...  seen " + juce::String(input.learnBestLow.load()) + "-" +
                    juce::String(input.learnBestHigh.load()) + " of 127",
                "Found MIDI CC " + juce::String(best % 128) + ", channel " + juce::String(best / 128 + 1)};
    if (input.learnExprHigh.load() >= input.learnExprLow.load())
        return {"Rock heel to toe...  seen " + juce::String(juce::roundToInt(input.learnExprLow.load() * 100.0f)) + "-" +
                    juce::String(juce::roundToInt(input.learnExprHigh.load() * 100.0f)) + "%",
                "Found: Expression parameter"};
    return {"Rock heel to toe, then click Done", "Waiting for MIDI or the Expression parameter..."};
}
