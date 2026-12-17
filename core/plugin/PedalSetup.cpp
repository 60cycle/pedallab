#include "PedalSetup.h"

#include <cmath>

namespace {
constexpr float kLearnMargin = 0.02f;  // learned ends pulled in so they are reached reliably
constexpr int kLearnMinChanges = 3;    // a controller that changed this often is a pedal moving
const juce::Identifier kAnswered{"pedalanswered"};  // the first-open question has an answer
}  // namespace

PedalSetup::Values::Values(juce::AudioProcessorValueTreeState& a, const char* position)
    : pedal(a.getRawParameterValue(position)),
      expression(a.getRawParameterValue(params::id::expression)),
      rangeLow(a.getRawParameterValue(params::id::rangeLow)),
      rangeHigh(a.getRawParameterValue(params::id::rangeHigh)),
      autoRange(a.getRawParameterValue(params::id::autoRange)),
      invert(a.getRawParameterValue(params::id::invert)),
      midiChannel(a.getRawParameterValue(params::id::midiChannel)),
      midiCc(a.getRawParameterValue(params::id::midiCc)),
      connected(a.getRawParameterValue(params::id::pedalConnected)) {}

PedalSetup::PedalSetup(juce::AudioProcessorValueTreeState& state, const char* knobId)
    : apvts(state),
      values(state, knobId != nullptr ? knobId : params::id::pedal),
      knob(knobId != nullptr ? state.getParameter(knobId) : nullptr) {
    lastExpression = values.expression->load();  // not the default: only real moves count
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
    // Disconnected, Expression and MIDI move nothing; Expression counts again once it moves.
    const bool connected = isConnected();
    const float expression = values.expression->load();
    if (!juce::exactlyEqual(expression, lastExpression)) {
        lastExpression = expression;
        if (connected) input.onExpressionParameter(expression);
    }
    if (connected)
        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            if (msg.isController())
                input.onController(msg.getChannel(), msg.getControllerNumber(), msg.getControllerValue());
        }
    const double at = input.target();
    if (knob != nullptr && std::abs((float)at - values.pedal->load()) > 1e-5f) {
        // The MIDI pedal or Expression moved it: the knob turns, the host sees it, and it is no
        // move of the knob's own next block.
        knob->setValueNotifyingHost(knob->convertTo0to1((float)at));
        lastParamPedal = values.pedal->load();
    }
    lastPosition.store((float)at);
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
    if (best >= 0 && input.learnBestCount.load() >= kLearnMinChanges) {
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
    markAnswered();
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
    markAnswered();
}

bool PedalSetup::answered() const { return apvts.state.getProperty(kAnswered, false); }

void PedalSetup::markAnswered() {
    if (answered()) return;
    apvts.state.setProperty(kAnswered, true, nullptr);
    apvts.processor.updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
}

void PedalSetup::chooseNoPedal() {
    stopLearn();
    params::set(apvts, params::id::pedalConnected, 0.0f);
    markAnswered();
}

bool PedalSetup::learnFound() const {
    return (input.learnBest.load() >= 0 && input.learnBestCount.load() >= kLearnMinChanges) ||
           input.learnExprHigh.load() > input.learnExprLow.load();
}

namespace {
const juce::String kDot = juce::String::fromUTF8(" \xc2\xb7 "), kDash = juce::String::fromUTF8("\xe2\x80\x93");
juce::String percent(float lo, float hi) {
    return juce::String(juce::roundToInt(lo * 100.0f)) + kDash + juce::String(juce::roundToInt(hi * 100.0f)) + " %";
}
juce::String controller(int index) {  // (channel - 1) * 128 + cc
    return "CC " + juce::String(index % 128) + kDot + "CH " + juce::String(index / 128 + 1);
}
}  // namespace

juce::String PedalSetup::source() const {
    const int cc = (int)values.midiCc->load(), ch = (int)values.midiChannel->load();
    if (cc >= 0) return "CC " + juce::String(cc) + kDot + (ch == 0 ? juce::String("ANY CH") : "CH " + juce::String(ch));
    const int followed = input.followed.load();
    if (followed >= 0) return controller(followed);
    if (followed == -2) return "EXPRESSION";
    return {};
}

PedalSetup::Shown PedalSetup::shown() const {
    if (!isConnected()) return {"DISCONNECTED", {}, false, -1.0f};
    if (isLearning()) return learnShown();
    Shown s;
    s.what = source();
    if (s.what.isEmpty()) {
        s.what = "WAITING FOR YOUR PEDAL";
        return s;
    }
    s.lit = true;
    s.position = lastPosition.load();
    if (!params::isOn(values.autoRange)) {
        s.range = "LEARNED " + percent(values.rangeLow->load(), values.rangeHigh->load());
    } else {
        const float lo = input.observedLow.load(), hi = input.observedHigh.load();
        s.range = lo >= 0.0f && hi - lo >= 0.03f ? "AUTO " + percent(lo, hi) : juce::String("AUTO");
    }
    return s;
}

PedalSetup::Shown PedalSetup::learnShown() const {
    Shown s;
    float lo = 0.0f, hi = 0.0f, at = 0.0f;
    const int best = input.learnBest.load();
    if (best >= 0 && input.learnBestCount.load() >= kLearnMinChanges) {
        lo = (float)input.learnBestLow.load();
        hi = (float)input.learnBestHigh.load();
        at = (float)input.learnBestValue.load();
        s.what = controller(best);
        s.range = "SEEN " + juce::String((int)lo) + kDash + juce::String((int)hi) + " OF 127";
    } else if (input.learnExprHigh.load() > input.learnExprLow.load()) {
        lo = input.learnExprLow.load();
        hi = input.learnExprHigh.load();
        at = input.learnExprValue.load();
        s.what = "EXPRESSION";
        s.range = "SEEN " + percent(lo, hi);
    } else {
        s.what = "WAITING FOR YOUR PEDAL";
        return s;
    }
    const float v = hi > lo ? juce::jlimit(0.0f, 1.0f, (at - lo) / (hi - lo)) : 0.0f;
    s.lit = true;
    s.position = params::isOn(values.invert) ? 1.0f - v : v;
    return s;
}
