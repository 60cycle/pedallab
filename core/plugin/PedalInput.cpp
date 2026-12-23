#include "PedalInput.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr int kAdoptAfterChanges = 4;  // value changes in a row before a controller is adopted
constexpr float kMinSpan = 0.03f;      // auto range needs at least ~4 MIDI steps of travel

// Controllers that are never an expression pedal: data entry, sustain-type switches,
// (N)RPN, channel mode messages. Bank select (CC 0/32) is allowed: some pedals send on
// CC 0, and a real bank change is one value, never the run of changes adoption needs.
bool neverAPedal(int cc) {
    return cc == 6 || cc == 38 || (cc >= 64 && cc <= 69) || (cc >= 96 && cc <= 101) || cc >= 120;
}
}  // namespace

void PedalInput::startLearn() {
    learnBest.store(-1);
    learnBestCount.store(0);
    learnBestLow.store(127);
    learnBestHigh.store(0);
    learnBestValue.store(-1);
    learnExprLow.store(1.0f);
    learnExprHigh.store(0.0f);
    learnReset.store(true);
    learning.store(true);
}

void PedalInput::beginBlock(const PedalSettings& s) {
    settings = s;
    if (resetRequested.exchange(false)) {
        sawStandardCc = false;
        adoptedIdx = -1;
        adopted.store(-1);
        candidateIdx = -1;
        candidateCount = 0;
        assignmentKey = -1;
        obsLow = 2.0f;
        obsHigh = -1.0f;
        observedLow.store(-1.0f);
        observedHigh.store(-1.0f);
        expressionSeen.store(false);
        followed.store(-1);
    }
    if (settings.cc >= 0 && adoptedIdx >= 0) {  // adoption persisted (or explicit assignment)
        adoptedIdx = -1;
        adopted.store(-1);
    }

    // The observed range belongs to the physical pedal. Switching between two different
    // MIDI controllers starts over; an adoption being persisted keeps it.
    const int key = settings.cc >= 0 ? (settings.channel > 0 ? 4096 + (settings.channel - 1) * 128 + settings.cc
                                                             : 8192 + settings.cc)
                    : adoptedIdx >= 0 ? 4096 + adoptedIdx
                                      : -1;
    if (key != assignmentKey) {
        if (assignmentKey != -1 && key != -1) {
            obsLow = 2.0f;
            obsHigh = -1.0f;
        }
        assignmentKey = key;
    }

    // A stored auto range (an earlier session, or loaded with the project) applies
    // right away; our own published values come back here too and change nothing.
    if (settings.autoRange && (std::abs(settings.low - storedLow) > 1e-7f || std::abs(settings.high - storedHigh) > 1e-7f)) {
        storedLow = settings.low;
        storedHigh = settings.high;
        if (!(storedLow <= 0.0f && storedHigh >= 1.0f)) {
            obsLow = std::min(obsLow, storedLow);
            obsHigh = std::max(obsHigh, storedHigh);
        }
    }
    observedLow.store(obsHigh >= obsLow ? obsLow : -1.0f);
    observedHigh.store(obsHigh >= obsLow ? obsHigh : -1.0f);

    if (learnReset.exchange(false)) {
        changes.fill(0);
        last.fill(-1);
        lows.fill(127);
        highs.fill(0);
    }
}

void PedalInput::onPedalParameter(float value) {
    rawTarget = value;
    from = From::Pedal;
}

void PedalInput::onExpressionParameter(float value) {
    rawTarget = value;
    from = From::Expression;
    expressionSeen.store(true, std::memory_order_relaxed);
    followed.store(-2, std::memory_order_relaxed);
    if (learning.load(std::memory_order_relaxed)) {
        if (value < learnExprLow.load()) learnExprLow.store(value);
        if (value > learnExprHigh.load()) learnExprHigh.store(value);
        learnExprValue.store(value);
    }
    observe(value);
}

bool PedalInput::accepts(int channel, int cc) const {
    if (settings.channel != 0 && channel != settings.channel) return false;
    if (settings.cc >= 0) return cc == settings.cc;
    if (adoptedIdx >= 0) return (channel - 1) * 128 + cc == adoptedIdx;
    return cc == 11 || cc == 4;
}

void PedalInput::observe(float value) {
    bool grew = false;
    if (value < obsLow) { obsLow = value; grew = true; }
    if (value > obsHigh) { obsHigh = value; grew = true; }
    if (!grew) return;
    observedLow.store(obsLow);
    observedHigh.store(obsHigh);
    if (settings.autoRange && obsHigh - obsLow >= kMinSpan) {
        rangeLow.store(obsLow);
        rangeHigh.store(obsHigh);
        rangeDirty.store(true);
    }
}

void PedalInput::onController(int channel, int cc, int value) {
    const int idx = (channel - 1) * 128 + cc;
    const bool isLearning = learning.load(std::memory_order_relaxed);

    if (isLearning && !neverAPedal(cc)) {
        // Count value changes per channel/CC; the busiest one is the expression pedal.
        const auto i = (size_t)idx;
        if (last[i] != value) {
            last[i] = (int8_t)value;
            ++changes[i];
            lows[i] = (int8_t)std::min((int)lows[i], value);
            highs[i] = (int8_t)std::max((int)highs[i], value);
            if (changes[i] > learnBestCount.load() || idx == learnBest.load()) {
                learnBestLow.store(lows[i]);
                learnBestHigh.store(highs[i]);
                learnBestCount.store(changes[i]);
                learnBest.store(idx);
            }
            if (idx == learnBest.load()) learnBestValue.store(value);
        }
    }

    bool follow = accepts(channel, cc);
    if (follow && settings.cc < 0 && adoptedIdx < 0) sawStandardCc = true;

    // Automatic adoption of a non-standard pedal.
    if (!follow && settings.cc < 0 && adoptedIdx < 0 && !sawStandardCc && !isLearning && !neverAPedal(cc) &&
        (settings.channel == 0 || channel == settings.channel)) {
        if (idx != candidateIdx) {
            candidateIdx = idx;
            candidateCount = 0;
            candidateLast = value;
        } else if (value != candidateLast) {
            candidateLast = value;
            if (++candidateCount >= kAdoptAfterChanges) {
                adoptedIdx = idx;
                adopted.store(idx);
                adoptRequest.store(idx);
                follow = true;
            }
        }
    }

    if (follow) {
        rawTarget = value / 127.0;
        from = From::Midi;
        followed.store(idx, std::memory_order_relaxed);
        observe((float)rawTarget);
    }
}

double PedalInput::target() const {
    if (from == From::Pedal) return rawTarget;  // rocker and automation: used as is
    double lo = 0.0, hi = 1.0;
    if (!settings.autoRange) {
        lo = settings.low;
        hi = settings.high;
    } else if (obsHigh - obsLow >= kMinSpan) {
        lo = obsLow;
        hi = obsHigh;
    }
    const double v = hi - lo > 1e-3 ? std::clamp((rawTarget - lo) / (hi - lo), 0.0, 1.0) : rawTarget;
    return settings.invert ? 1.0 - v : v;
}
