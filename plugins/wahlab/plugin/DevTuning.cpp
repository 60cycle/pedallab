#include "DevTuning.h"

#include "models/Models.h"

namespace {
const juce::Identifier kDevTree{"dev"};
constexpr int kSettleMillis = 250;  // part values: rebuild once they stop changing this long

juce::String num(double v) { return juce::String(v, v >= 100.0 ? 0 : v >= 10.0 ? 1 : 3); }
}  // namespace

bool DevTweaks::any() const {
    if (!std::isnan(taper) || !std::isnan(heel) || !std::isnan(toe)) return true;
    for (const double p : parts)
        if (!std::isnan(p)) return true;
    return false;
}

DevTuning::DevTuning(juce::ValueTree& s)
    : state(s), model_(wah::models::all()[0]), uiModel(*model_), pendingTune(uiModel) {}

DevTuning::~DevTuning() { shutdown(); }

void DevTuning::shutdown() {
    ++generation;  // running measurements stop
    pool.removeAllJobs(true, 10000);
    stopTimer();
    cancelPendingUpdate();
}

DevTweaks DevTuning::tweaks() const {
    return tweaksIn(*model_, state.getChildWithName(kDevTree).getChildWithName(model_->id));
}

DevTweaks DevTuning::tweaksIn(const wah::WahModel& model, const juce::ValueTree& node) {
    DevTweaks t;
    if (!node.isValid()) return t;
    auto get = [&node](const char* key) {
        const auto v = node.getProperty(key);
        return v.isVoid() ? DevTweaks::kModel : (double)v;
    };
    t.taper = get("taper");
    t.heel = get("heel");
    t.toe = get("toe");
    for (int i = 0; i < model.numParts(); ++i) t.parts[(size_t)i] = PartTweaks::savedIn(node, model.parts[(size_t)i]);
    return t;
}

void DevTuning::setTweaks(const DevTweaks& t) {
    auto dev = state.getOrCreateChildWithName(kDevTree, nullptr);
    auto node = dev.getOrCreateChildWithName(model_->id, nullptr);
    node.removeAllProperties(nullptr);
    auto put = [&node](const char* key, double v) {
        if (!std::isnan(v)) node.setProperty(key, v, nullptr);
    };
    put("taper", t.taper);
    put("heel", t.heel);
    put("toe", t.toe);
    for (int i = 0; i < model_->numParts(); ++i) put(model_->parts[(size_t)i].key, t.parts[(size_t)i]);
    if (node.getNumProperties() == 0) dev.removeChild(node, nullptr);
    if (onStateChanged) onStateChanged();
    refresh();                   // the travel: at once
    startTimer(kSettleMillis);  // the parts, and the readout: once it settles
}

wah::PartValues DevTuning::parts() const { return partsFor(*model_, tweaks()); }

wah::PartValues DevTuning::partsFor(const wah::WahModel& model, const DevTweaks& t) {
    wah::PartValues v = model.defaultParts();
    for (int i = 0; i < model.numParts(); ++i) {
        const auto& spec = model.parts[(size_t)i];
        if (!std::isnan(t.parts[(size_t)i])) v[(size_t)i] = juce::jlimit(spec.min, spec.max, t.parts[(size_t)i]);
    }
    return v;
}

wah::WahModel DevTuning::withTravel(const wah::WahModel& base, const DevTweaks& t, const wah::PartValues& p) {
    wah::WahModel m = base;
    if (!std::isnan(t.taper)) m.taperBase = juce::jlimit(1.0, 1e6, t.taper);  // the panel's range
    else if (base.taperFor != nullptr) m.taperBase = base.taperFor(p);
    if (!std::isnan(t.heel)) m.heelRotation = juce::jlimit(0.0, 1.0, t.heel);
    if (!std::isnan(t.toe)) m.toeRotation = juce::jlimit(0.0, 1.0, t.toe);
    return m;
}

juce::NamedValueSet DevTuning::valuesIn(const wah::WahModel& model, const juce::ValueTree& changed) {
    const DevTweaks t = tweaksIn(model, changed);
    const wah::PartValues p = partsFor(model, t);
    const wah::WahModel m = withTravel(model, t, p);
    juce::NamedValueSet out;
    for (int i = 0; i < model.numParts(); ++i) out.set(model.parts[(size_t)i].key, p[(size_t)i]);
    out.set("taper", m.taperBase);
    out.set("heel", m.heelRotation);
    out.set("toe", m.toeRotation);
    return out;
}

void DevTuning::timerCallback() {
    stopTimer();
    if (onPartsSettled) onPartsSettled();
}

void DevTuning::refresh() {
    const auto& base = *model_;
    const DevTweaks t = tweaks();
    const wah::PartValues p = partsFor(base, t);
    wah::WahModel m = withTravel(base, t, p);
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
    pool.addJob([this, gen, base, resonance, p, table, pots] {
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
    const DevTweaks t = tweaks();
    const wah::PartValues p = parts();
    auto mark = [](double v) { return std::isnan(v) ? juce::String() : juce::String(" *"); };
    juce::String s = juce::String::fromUTF8(base.name) + ", Guts values (* = changed):\n";
    s << "  taperBase " << num(m.taperBase) << mark(t.taper) << " (model " << num(base.taperBase) << ")\n";
    s << "  heelRotation " << juce::String(m.heelRotation, 3) << mark(t.heel) << " (model "
      << juce::String(base.heelRotation, 3) << ")\n";
    s << "  toeRotation " << juce::String(m.toeRotation, 3) << mark(t.toe) << " (model "
      << juce::String(base.toeRotation, 3) << ")\n";
    for (int i = 0; i < base.numParts(); ++i) {
        const auto& spec = base.parts[(size_t)i];
        s << "  " << spec.name << " " << num(p[(size_t)i]) << " " << spec.unit << mark(t.parts[(size_t)i])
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
