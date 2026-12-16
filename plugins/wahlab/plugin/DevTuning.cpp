#include "DevTuning.h"

#include <cmath>
#include <span>

#include "models/Models.h"

namespace {
const juce::Identifier kDevTree{"dev"};
constexpr int kSettleMillis = 250;  // the travel: the readout once it stops changing this long
constexpr DevTuning::Travel kTravel[] = {DevTuning::Travel::taper, DevTuning::Travel::heel, DevTuning::Travel::toe};

const char* keyOf(DevTuning::Travel t) {  // what it is saved by, beside the part values' keys
    return t == DevTuning::Travel::taper ? "taper" : t == DevTuning::Travel::heel ? "heel" : "toe";
}

juce::String num(double v) { return juce::String(v, v >= 100.0 ? 0 : v >= 10.0 ? 1 : 3); }
}  // namespace

DevTuning::DevTuning(juce::ValueTree& s, const PartTweaks& p)
    : state(s), partValues(p), model_(wah::models::all()[0]), uiModel(*model_), pendingTune(uiModel) {}

DevTuning::~DevTuning() { shutdown(); }

void DevTuning::shutdown() {
    ++generation;  // running measurements stop
    if (pool != nullptr) pool->removeAllJobs(true, 10000);
    stopTimer();
    cancelPendingUpdate();
}

juce::ValueTree DevTuning::modelNode() const { return state.getChildWithName(kDevTree).getChildWithName(model_->id); }

double DevTuning::travelIn(const juce::ValueTree& node, Travel t) {
    const auto v = node.getProperty(keyOf(t));
    return v.isVoid() ? NAN : (double)v;
}

bool DevTuning::changed(Travel t) const { return !std::isnan(travelIn(modelNode(), t)); }

void DevTuning::setTravel(Travel t, double value) {
    auto dev = state.getOrCreateChildWithName(kDevTree, nullptr);
    auto node = dev.getOrCreateChildWithName(model_->id, nullptr);
    if (std::isnan(value)) node.removeProperty(keyOf(t), nullptr);
    else node.setProperty(keyOf(t), value, nullptr);
    if (node.getNumProperties() == 0) dev.removeChild(node, nullptr);
    if (onStateChanged) onStateChanged();
    refresh();                  // at once
    startTimer(kSettleMillis);  // the readout: once it settles
}

void DevTuning::resetTravel() {
    for (const auto t : kTravel)
        if (changed(t)) setTravel(t, NAN);
}

bool DevTuning::anyChanged() const {
    for (const auto t : kTravel)
        if (changed(t)) return true;
    for (int i = 0; i < partValues.numParts(); ++i)
        if (partValues.changed(i)) return true;
    return false;
}

wah::PartValues DevTuning::parts() const { return partValues.values<wah::kMaxParts>(); }

wah::WahModel DevTuning::withTravel(const wah::WahModel& base, const juce::ValueTree& node, const wah::PartValues& p) {
    wah::WahModel m = base;
    const double taper = travelIn(node, Travel::taper), heel = travelIn(node, Travel::heel),
                 toe = travelIn(node, Travel::toe);
    if (!std::isnan(taper)) m.taperBase = juce::jlimit(1.0, 1e6, taper);  // the panel's range
    else if (base.taperFor != nullptr) m.taperBase = base.taperFor(p);
    if (!std::isnan(heel)) m.heelRotation = juce::jlimit(0.0, 1.0, heel);
    if (!std::isnan(toe)) m.toeRotation = juce::jlimit(0.0, 1.0, toe);
    return m;
}

juce::NamedValueSet DevTuning::valuesIn(const wah::WahModel& model, const juce::ValueTree& changed) {
    const std::span<const pedal::PartSpec> specs(model.parts.data(), (size_t)model.numParts());
    juce::NamedValueSet out = PartTweaks::valuesIn(specs, changed);
    wah::PartValues p = model.defaultParts();
    for (size_t i = 0; i < specs.size(); ++i) p[i] = out[specs[i].key];
    const wah::WahModel m = withTravel(model, changed, p);
    out.set("taper", m.taperBase);
    out.set("heel", m.heelRotation);
    out.set("toe", m.toeRotation);
    return out;
}

void DevTuning::timerCallback() {
    stopTimer();
    measure();
}

void DevTuning::refresh() {
    const auto& base = *model_;
    const wah::PartValues p = parts();
    wah::WahModel m = withTravel(base, modelNode(), p);
    if (p != base.defaultParts()) {  // the SPICE table no longer holds: the measured one, once there
        std::lock_guard<std::mutex> lock(resultLock);
        if (measuredModel == &base && measuredParts == p) m.peakHz = measuredPeaks;
    }
    uiModel = m;
    std::lock_guard<std::mutex> lock(tuneLock);
    pendingTune = m;
    tunePending.store(true, std::memory_order_release);
}

bool DevTuning::takeTuned(wah::WahModel& out) {
    if (!tunePending.load(std::memory_order_acquire)) return false;
    std::unique_lock<std::mutex> lock(tuneLock, std::try_to_lock);
    if (!lock.owns_lock()) return false;
    out = pendingTune;  // plain data, no allocation
    tunePending.store(false, std::memory_order_relaxed);
    return true;
}

void DevTuning::measure() {
    const int gen = ++generation;  // a measurement still running stops
    const wah::WahModel* base = model_;
    const wah::WahModel* resonance = base->resonanceModel != nullptr ? base->resonanceModel : base;
    const wah::PartValues p = parts();
    const bool table = p != base->defaultParts();
    const std::array<double, 3> pots{uiModel.pedalToPot(0.0), uiModel.pedalToPot(0.5), uiModel.pedalToPot(1.0)};
    {
        std::lock_guard<std::mutex> lock(resultLock);
        readout_.measuring = true;
    }
    if (pool == nullptr) pool = std::make_unique<juce::ThreadPool>(1);  // no idle thread until the panel asks
    pool->addJob([this, gen, base, resonance, p, table, pots] {
        const auto cancelled = [this, gen] { return generation.load() != gen; };
        const wah::MeasureOptions opt{.parts = p, .cancelled = cancelled};
        DevReadout r;
        std::array<double, 16> peaks{};
        try {
            r.heel = wah::measurePeak(*resonance, pots[0], opt);
            r.mid = wah::measurePeak(*resonance, pots[1], opt);
            r.toe = wah::measurePeak(*resonance, pots[2], opt);
            if (table)  // at the pot positions of WahModel::peakHz
                for (int k = 0; k < 16 && !cancelled(); ++k)
                    peaks[(size_t)k] = wah::measurePeak(*resonance, std::pow(10.0, -3.0 + k / 5.0), opt).hz;
        } catch (const std::exception&) {  // no DC operating point: nothing to measure
            if (cancelled()) return;
            DevReadout none;
            none.noOperatingPoint = true;
            std::lock_guard<std::mutex> lock(resultLock);
            readout_ = none;
            return;
        }
        if (cancelled()) return;
        r.valid = true;
        {
            std::lock_guard<std::mutex> lock(resultLock);
            readout_ = r;
            if (table) {
                measuredPeaks = peaks;
                measuredModel = base;
                measuredParts = p;
            }
        }
        triggerAsyncUpdate();
    });
}

void DevTuning::handleAsyncUpdate() { refresh(); }

DevReadout DevTuning::readout() const {
    std::lock_guard<std::mutex> lock(resultLock);
    return readout_;
}

juce::String DevTuning::summary() const {
    const auto& base = *model_;
    const auto& m = uiModel;
    const wah::PartValues p = parts();
    auto mark = [](bool changed) { return changed ? juce::String(" *") : juce::String(); };
    juce::String s = juce::String::fromUTF8(base.name) + ", Guts values (* = changed):\n";
    s << "  taperBase " << num(m.taperBase) << mark(changed(Travel::taper)) << " (model " << num(base.taperBase)
      << ")\n";
    s << "  heelRotation " << juce::String(m.heelRotation, 3) << mark(changed(Travel::heel)) << " (model "
      << juce::String(base.heelRotation, 3) << ")\n";
    s << "  toeRotation " << juce::String(m.toeRotation, 3) << mark(changed(Travel::toe)) << " (model "
      << juce::String(base.toeRotation, 3) << ")\n";
    for (int i = 0; i < base.numParts(); ++i) {
        const auto& spec = base.parts[(size_t)i];
        s << "  " << spec.name << " " << num(p[(size_t)i]) << " " << spec.unit << mark(partValues.changed(i))
          << " (model " << num(spec.value) << ")\n";
    }
    const DevReadout r = readout();
    if (r.valid && !r.measuring) {
        auto peak = [](const wah::PeakInfo& pk) {
            return juce::String(juce::roundToInt(pk.hz)) + " Hz Q " + juce::String(pk.q, 1) +
                   (pk.stable ? "" : " UNSTABLE");
        };
        s << "  measured (stock Q and Range, Original response): heel " << peak(r.heel) << ", mid " << peak(r.mid)
          << ", toe " << peak(r.toe) << "\n";
    }
    return s;
}
