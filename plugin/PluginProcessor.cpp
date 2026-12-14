#include "PluginProcessor.h"

#include <cmath>
#include <cstring>

#include "PluginEditor.h"

namespace {
const juce::StringArray kSources{"Buffered / line", "Vintage + single coil", "Vintage + humbucker"};
const juce::StringArray kQualities{"Normal (88-96 kHz)", "High (176-192 kHz)"};
// Order matches wah::Response.
const juce::StringArray kResponses{"Original", "Even sweep", "Linear", "Fast heel", "Fast toe"};
const juce::StringArray kAutoModes{"Off", "Envelope", "LFO"};

wah::Source toSource(int index) {
    switch (index) {
        case 0: return wah::Source::Line;
        case 2: return wah::Source::Humbucker;
        default: return wah::Source::SingleCoil;
    }
}

// MIDI pedals send 128 steps at most (cheap ones far fewer); 15 ms glides between
// steps without making the wah feel slow.
constexpr double kPedalSmoothingSeconds = 0.015;
constexpr double kAutoSmoothingSeconds = 0.002;  // the auto-wah: smooth already, but glides in and out
constexpr int kPedalUpdateInterval = 8;  // oversampled samples between pot updates
constexpr float kLearnMargin = 0.02f;    // learned ends pulled in so they are reached reliably
// Auto-wah envelope: at SENS s the pedal reaches the toe at -6 - 4.8 s dBFS and sits at the
// heel kEnvSpanDb below that.
constexpr double kEnvSpanDb = 30.0;
constexpr double kMixSeconds = 0.02;      // wah on/off crossfade

juce::NormalisableRange<float> logRange(float lo, float hi, float centre) {
    juce::NormalisableRange<float> r(lo, hi);
    r.setSkewForCentre(centre);
    return r;
}
}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout WahLabProcessor::createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{"pedal", 1}, "Pedal", NormalisableRange<float>(0.0f, 1.0f), 0.5f,
        AudioParameterFloatAttributes().withLabel("heel..toe").withStringFromValueFunction(
            [](float v, int) { return String(roundToInt(v * 100.0f)) + " %"; })));
    // For the host's MIDI learn: map an expression pedal here. Auto range and Learn
    // calibrate it, so pedals that only send part of their range still sweep fully.
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{"expression", 1}, "Expression", NormalisableRange<float>(0.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withLabel("MIDI learn").withStringFromValueFunction(
            [](float v, int) { return String(roundToInt(v * 127.0f)); })));
    layout.add(std::make_unique<AudioParameterChoice>(
        ParameterID{"source", 1}, "Source", kSources, 1, AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterFloat>(
        // Drive: volts at digital full scale, 0 dB = 1 V (a hot single coil). The ID stays "input".
        ParameterID{"input", 1}, "Drive", NormalisableRange<float>(0.0f, 36.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{"output", 1}, "Output", NormalisableRange<float>(-36.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<AudioParameterChoice>(
        ParameterID{"quality", 1}, "Quality", kQualities, 1, AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"response", 1}, "Pedal response", kResponses, 0,
                                                      AudioParameterChoiceAttributes().withAutomatable(false)));

    // Voicing: Q (the resistor across the tank) and Range (the tank inductor), 0 = stock.
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{"q", 1}, "Q", NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return std::abs(v) < 0.005f ? String("stock") : (v > 0 ? "+" : "") + String(roundToInt(v * 100.0f)) + " %";
        })));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{"range", 1}, "Range", NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel("st").withStringFromValueFunction([](float v, int) {
            return std::abs(v) < 0.05f ? String("stock") : (v > 0 ? "+" : "") + String(v, 1) + " st";
        })));

    // The extra knob some models have (WahModel::knobName: the Bad Horsie 2 Contour's CONTOUR).
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{"contour", 1}, "Contour", NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction(
            [](float v, int) { return String(roundToInt(v * 100.0f)) + " %"; })));

    // Auto-wah: an envelope follower or an LFO moves the pedal.
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"auto", 1}, "Auto mode", kAutoModes, 0));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"sens", 1}, "Auto sens",
                                                     NormalisableRange<float>(0.0f, 10.0f, 0.01f), 5.0f,
                                                     AudioParameterFloatAttributes().withStringFromValueFunction(
                                                         [](float v, int) { return String(v, 1); })));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{"depth", 1}, "Auto depth", NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 1.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return (v < 0 ? "down " : v > 0 ? "up " : "") + String(roundToInt(std::abs(v) * 100.0f)) + " %";
        })));
    auto ms = AudioParameterFloatAttributes().withLabel("ms").withStringFromValueFunction(
        [](float v, int) { return v >= 1000.0f ? String(v / 1000.0f, 2) + " s" : String(roundToInt(v)) + " ms"; });
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"attack", 1}, "Auto attack",
                                                     logRange(1.0f, 200.0f, 15.0f), 10.0f, ms));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"release", 1}, "Auto release",
                                                     logRange(20.0f, 2000.0f, 200.0f), 250.0f, ms));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{"rate", 1}, "Auto rate", logRange(0.1f, 10.0f, 1.0f), 1.5f,
        AudioParameterFloatAttributes().withLabel("Hz").withStringFromValueFunction(
            [](float v, int) { return String(v, v < 1.0f ? 2 : 1) + " Hz"; })));

    // Footswitches and the boost after the wah.
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{"wahon", 1}, "Wah on", true));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{"boost", 1}, "Boost on", false));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{"boostdb", 1}, "Boost", NormalisableRange<float>(0.0f, 12.0f, 0.1f), 6.0f,
        AudioParameterFloatAttributes().withLabel("dB")));

    // Expression pedal setup. Saved with the project; filled in automatically or by Learn.
    auto percent = AudioParameterFloatAttributes().withAutomatable(false).withStringFromValueFunction(
        [](float v, int) { return String(v * 100.0f, 1) + " %"; });
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"rangelow", 1}, "Pedal range low",
                                                     NormalisableRange<float>(0.0f, 1.0f), 0.0f, percent));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"rangehigh", 1}, "Pedal range high",
                                                     NormalisableRange<float>(0.0f, 1.0f), 1.0f, percent));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{"autorange", 1}, "Pedal auto range", true,
                                                    AudioParameterBoolAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{"invert", 1}, "Pedal invert", false,
                                                    AudioParameterBoolAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterInt>(
        ParameterID{"midichannel", 1}, "MIDI channel", 0, 16, 0,
        AudioParameterIntAttributes().withAutomatable(false).withStringFromValueFunction(
            [](int v, int) { return v == 0 ? String("Any") : String(v); })));
    layout.add(std::make_unique<AudioParameterInt>(
        ParameterID{"midicc", 1}, "MIDI CC", -1, 127, -1,
        AudioParameterIntAttributes().withAutomatable(false).withStringFromValueFunction(
            [](int v, int) { return v < 0 ? String("Auto") : String(v); })));
    return layout;
}

WahLabProcessor::WahLabProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "WahLab", createLayout()) {
    pedalParam = apvts.getRawParameterValue("pedal");
    expressionParam = apvts.getRawParameterValue("expression");
    lastExpression = expressionParam->load();  // only real moves count, not the default
    sourceParam = apvts.getRawParameterValue("source");
    inputParam = apvts.getRawParameterValue("input");
    outputParam = apvts.getRawParameterValue("output");
    qualityParam = apvts.getRawParameterValue("quality");
    responseParam = apvts.getRawParameterValue("response");
    qParam = apvts.getRawParameterValue("q");
    rangeParam = apvts.getRawParameterValue("range");
    contourParam = apvts.getRawParameterValue("contour");
    autoParam = apvts.getRawParameterValue("auto");
    sensParam = apvts.getRawParameterValue("sens");
    depthParam = apvts.getRawParameterValue("depth");
    attackParam = apvts.getRawParameterValue("attack");
    releaseParam = apvts.getRawParameterValue("release");
    rateParam = apvts.getRawParameterValue("rate");
    boostParam = apvts.getRawParameterValue("boost");
    boostDbParam = apvts.getRawParameterValue("boostdb");
    wahOnParam = apvts.getRawParameterValue("wahon");
    rangeLowParam = apvts.getRawParameterValue("rangelow");
    rangeHighParam = apvts.getRawParameterValue("rangehigh");
    autoRangeParam = apvts.getRawParameterValue("autorange");
    invertParam = apvts.getRawParameterValue("invert");
    midiChannelParam = apvts.getRawParameterValue("midichannel");
    midiCcParam = apvts.getRawParameterValue("midicc");
    apvts.addParameterListener("source", this);
    apvts.addParameterListener("quality", this);
}

WahLabProcessor::~WahLabProcessor() {
    ++devGen;  // running measurements stop
    devPool.removeAllJobs(true, 10000);
    stopTimer();
    cancelPendingUpdate();
    apvts.removeParameterListener("source", this);
    apvts.removeParameterListener("quality", this);
}

bool WahLabProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void WahLabProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    hostRate = sampleRate;
    maxBlock = samplesPerBlock;
    numChannels = juce::jmin(2, getTotalNumOutputChannels());
    loadMeter.reset(sampleRate, samplesPerBlock);
    configure();
}

void WahLabProcessor::parameterChanged(const juce::String&, float) {
    needsConfigure.store(true);
    triggerAsyncUpdate();
}

void WahLabProcessor::handleAsyncUpdate() {
    if (needsConfigure.exchange(false) && hostRate > 0.0) configure();
    if (devResultReady.exchange(false)) refreshTune();  // a dev measurement finished
    // Persist what the pedal input worked out on its own.
    const int adopted = pedalInput.adoptRequest.exchange(-1);
    if (adopted >= 0) {
        setParam("midichannel", (float)(adopted / 128 + 1));
        setParam("midicc", (float)(adopted % 128));
    }
    if (pedalInput.rangeDirty.exchange(false) && autoRangeParam->load() > 0.5f) {
        setParam("rangelow", pedalInput.rangeLow.load());
        setParam("rangehigh", pedalInput.rangeHigh.load());
    }
}

void WahLabProcessor::setParam(const char* id, float value) {
    auto* prm = apvts.getParameter(id);
    prm->beginChangeGesture();
    prm->setValueNotifyingHost(prm->convertTo0to1(value));
    prm->endChangeGesture();
}

PedalSettings WahLabProcessor::pedalSettings() const {
    PedalSettings s;
    s.channel = (int)midiChannelParam->load();
    s.cc = (int)midiCcParam->load();
    s.autoRange = autoRangeParam->load() > 0.5f;
    s.low = rangeLowParam->load();
    s.high = rangeHighParam->load();
    s.invert = invertParam->load() > 0.5f;
    return s;
}

bool WahLabProcessor::finishLearn() {
    auto& in = pedalInput;
    in.learning.store(false);
    float lo, hi;
    const int best = in.learnBest.load();
    if (best >= 0 && in.learnBestCount.load() >= 3) {
        // A MIDI controller moved: listen to exactly that one from now on.
        lo = (float)in.learnBestLow.load() / 127.0f;
        hi = (float)in.learnBestHigh.load() / 127.0f;
        if (hi - lo < 0.05f) return false;
        setParam("midichannel", (float)(best / 128 + 1));
        setParam("midicc", (float)(best % 128));
    } else {
        // No MIDI reached the plugin: the host's MIDI learn drives the Expression parameter.
        lo = in.learnExprLow.load();
        hi = in.learnExprHigh.load();
        if (hi - lo < 0.05f) return false;
    }
    const float margin = kLearnMargin * (hi - lo);
    setParam("rangelow", lo + margin);
    setParam("rangehigh", hi - margin);
    setParam("autorange", 0.0f);
    return true;
}

void WahLabProcessor::resetPedalSetup() {
    pedalInput.learning.store(false);
    setParam("rangelow", 0.0f);
    setParam("rangehigh", 1.0f);
    setParam("autorange", 1.0f);
    setParam("invert", 0.0f);
    setParam("midichannel", 0.0f);
    setParam("midicc", -1.0f);
    pedalInput.requestReset();
}

juce::String WahLabProcessor::rangeText() const {
    auto pct = [](float v) { return juce::String(juce::roundToInt(v * 100.0f)) + "%"; };
    juce::String text;
    if (autoRangeParam->load() > 0.5f) {
        const float lo = pedalInput.observedLow.load(), hi = pedalInput.observedHigh.load();
        text = lo >= 0.0f && hi - lo >= 0.03f ? "Range auto: " + pct(lo) + "-" + pct(hi)
                                              : juce::String("Range auto: rock the pedal once");
    } else {
        text = "Range learned: " + pct(rangeLowParam->load()) + "-" + pct(rangeHighParam->load());
    }
    return text + (invertParam->load() > 0.5f ? ", inverted" : "");
}

juce::String WahLabProcessor::midiText() const {
    const int ch = (int)midiChannelParam->load(), cc = (int)midiCcParam->load();
    const juce::String chText = ch == 0 ? juce::String("any channel") : "channel " + juce::String(ch);
    if (cc >= 0) return "MIDI CC " + juce::String(cc) + ", " + chText;
    const int adopted = pedalInput.adopted.load();
    if (adopted >= 0) return "MIDI CC " + juce::String(adopted % 128) + ", channel " + juce::String(adopted / 128 + 1);
    if (pedalInput.expressionSeen.load()) return "Expression parameter (host MIDI learn)";
    return "Waiting: MIDI CC, or map the Expression parameter";
}

const wah::WahModel* WahLabProcessor::modelFromState() const {
    const auto id = apvts.state.getProperty(kModelProperty).toString();
    if (const auto* m = wah::models::find(id.toStdString())) return m;
    return wah::models::all()[0];  // new instance, or a model this build doesn't have
}

void WahLabProcessor::setModel(const wah::WahModel& m) {
    if (&m == activeModel) return;
    apvts.state.setProperty(kModelProperty, juce::String(m.id), nullptr);
    if (hostRate > 0.0) configure();
    else {
        activeModel = &m;
        refreshTune();
    }
    // Not a parameter, so tell the host the project changed.
    updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
}

void WahLabProcessor::configure() {
    // Oversample until the circuit runs at >= 88.2 kHz (normal) or >= 176.4 kHz (high).
    const bool high = qualityParam->load() > 0.5f;
    const double target = high ? 176000.0 : 88000.0;
    int factorLog2 = 0;
    while (hostRate * (1 << factorLog2) < target && factorLog2 < 3) ++factorLog2;

    auto os = std::make_unique<juce::dsp::Oversampling<float>>(
        (size_t)juce::jmax(1, numChannels), (size_t)factorLog2,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    os->initProcessing((size_t)juce::jmax(1, maxBlock));
    const double circuitRate = hostRate * (1 << factorLog2);
    const int osLatency = (int)std::lround(os->getLatencyInSamples());

    const wah::WahModel* m = modelFromState();
    activeModel = m;  // devParts() and refreshTune() read it
    const wah::PartValues parts = devParts();
    const wah::WahConfig cfg{.source = toSource((int)sourceParam->load()), .parts = parts};
    std::array<wah::Wah, 2> fresh;
    const double q = qParam->load(), range = rangeParam->load(), knob = contourParam->load();
    for (auto& e : fresh) {
        e.prepare(*m, circuitRate, cfg);
        e.setControls(wah::pedalToPot(*m, response(), effectivePedal.load(std::memory_order_relaxed)), q, range, knob);
    }
    const int ch = juce::jmax(1, numChannels), block = juce::jmax(1, maxBlock);
    builtParts = parts;
    refreshTune();

    {
        std::lock_guard<std::mutex> lock(configLock);
        engines = std::move(fresh);
        curveModel = uiModel;
        curveStale = true;
        secondEngineStale = false;
        oversampling = std::move(os);
        pedalCoeff = 1.0 - std::exp(-1.0 / (kPedalSmoothingSeconds * circuitRate));
        autoCoeff = 1.0 - std::exp(-1.0 / (kAutoSmoothingSeconds * circuitRate));
        modelTrim = juce::Decibels::decibelsToGain(m->levelTrimDb);
        const double voltsFullScale = juce::Decibels::decibelsToGain((double)inputParam->load());
        inScale.reset(circuitRate, 0.02);
        inScale.setCurrentAndTargetValue(voltsFullScale);
        outScale.reset(circuitRate, 0.02);
        outScale.setCurrentAndTargetValue(modelTrim / voltsFullScale);
        qSmooth.reset(circuitRate, 0.03);
        qSmooth.setCurrentAndTargetValue(q);
        knobSmooth.reset(circuitRate, 0.03);
        knobSmooth.setCurrentAndTargetValue(knob);
        rangeSmooth.reset(circuitRate, 0.03);
        rangeSmooth.setCurrentAndTargetValue(range);
        osFactorLog2 = factorLog2;
        latency = osLatency;
        dryRing.setSize(ch, latency + 1);
        dryRing.clear();
        dryWrite = 0;
        dry.setSize(ch, block);
        autoPedal.assign((size_t)block, 0.0f);
        wetMix.reset(hostRate, kMixSeconds);
        wetMix.setCurrentAndTargetValue(wahOnParam->load() > 0.5f ? 1.0f : 0.0f);
        levelGain.reset(hostRate, 0.02);
    }
    setLatencySamples(latency);
    if (devTweaks().any() || devReadout().valid) startDevMeasure();  // the readout, and the table that goes with the parts
}

void WahLabProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    std::optional<juce::AudioProcessLoadMeasurer::ScopedTimer> loadTimer;
    if (cpuMeterHolds.load(std::memory_order_relaxed) > 0) loadTimer.emplace(loadMeter, buffer.getNumSamples());
    std::unique_lock<std::mutex> lock(configLock, std::try_to_lock);
    if (!lock.owns_lock() || oversampling == nullptr) {
        buffer.clear();
        return;
    }

    // Pedal: the parameter when it moves, otherwise the expression pedal's MIDI.
    pedalInput.beginBlock(pedalSettings());
    const float paramPedal = pedalParam->load();
    if (!juce::exactlyEqual(paramPedal, lastParamPedal)) {
        lastParamPedal = paramPedal;
        pedalInput.onPedalParameter(paramPedal);
    }
    const float expression = expressionParam->load();
    if (!juce::exactlyEqual(expression, lastExpression)) {
        lastExpression = expression;
        pedalInput.onExpressionParameter(expression);
    }
    for (const auto meta : midi) {
        const auto msg = meta.getMessage();
        if (msg.isController())
            pedalInput.onController(msg.getChannel(), msg.getControllerNumber(), msg.getControllerValue());
    }
    const double pedalTarget = pedalInput.target();
    if (pedalInput.adoptRequest.load(std::memory_order_relaxed) >= 0 ||
        pedalInput.rangeDirty.load(std::memory_order_relaxed))
        triggerAsyncUpdate();  // persist into parameters on the message thread

    // Volts at digital full scale: drives the circuit harder without changing loudness. The
    // model's level trim on the way out, so switching models keeps the loudness too.
    const double voltsFullScale = juce::Decibels::decibelsToGain((double)inputParam->load());
    inScale.setTargetValue(voltsFullScale);
    outScale.setTargetValue(modelTrim / voltsFullScale);
    qSmooth.setTargetValue((double)qParam->load());
    knobSmooth.setTargetValue((double)contourParam->load());
    rangeSmooth.setTargetValue((double)rangeParam->load());
    wetMix.setTargetValue(wahOnParam->load() > 0.5f ? 1.0f : 0.0f);
    // level out, and the boost footswitch on top: after the wah, on the wah and the dry signal
    const float boostDb = boostParam->load() > 0.5f ? boostDbParam->load() : 0.0f;
    levelGain.setTargetValue(juce::Decibels::decibelsToGain(outputParam->load() + boostDb));

    const int channels = juce::jmin(numChannels, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    if (numSamples > dry.getNumSamples() || (int)autoPedal.size() < numSamples) {  // host sent more than promised
        dry.setSize(juce::jmax(1, numChannels), numSamples, false, false, true);
        autoPedal.resize((size_t)numSamples);
    }

    // input meter, the dry path (delayed like the wah), and the auto-wah's pedal per sample
    float peakIn = 0.0f;
    for (int c = 0; c < channels; ++c) peakIn = juce::jmax(peakIn, buffer.getMagnitude(c, 0, numSamples));
    if (peakIn > inPeak.load(std::memory_order_relaxed)) inPeak.store(peakIn, std::memory_order_relaxed);
    const int ringSize = dryRing.getNumSamples();
    for (int c = 0; c < channels; ++c) {
        const float* in = buffer.getReadPointer(c);
        float* ring = dryRing.getWritePointer(c);
        float* d = dry.getWritePointer(c);
        int w = dryWrite;
        for (int i = 0; i < numSamples; ++i) {
            ring[w] = in[i];
            w = (w + 1) % ringSize;
            d[i] = ring[w];  // written `latency` samples ago
        }
    }
    dryWrite = (dryWrite + numSamples) % ringSize;

    const int autoMode = (int)autoParam->load();
    if (autoMode > 0) {
        const double depth = depthParam->load();
        if (autoMode == 1) {
            const double ca = 1.0 - std::exp(-1000.0 / (attackParam->load() * hostRate));
            const double cr = 1.0 - std::exp(-1000.0 / (releaseParam->load() * hostRate));
            const double toeDb = -6.0 - 4.8 * sensParam->load(), heelDb = toeDb - kEnvSpanDb;
            for (int i = 0; i < numSamples; ++i) {
                double x = 0.0;
                for (int c = 0; c < channels; ++c) x = std::max(x, (double)std::abs(buffer.getSample(c, i)));
                envelope += (x > envelope ? ca : cr) * (x - envelope);
                const double db = 20.0 * std::log10(envelope + 1e-9);
                const double a = juce::jlimit(0.0, 1.0, (db - heelDb) / kEnvSpanDb);
                autoPedal[(size_t)i] = (float)(depth >= 0.0 ? depth * a : 1.0 + depth * a);
            }
        } else {
            const double inc = rateParam->load() / hostRate;
            for (int i = 0; i < numSamples; ++i) {
                lfoPhase += inc;
                if (lfoPhase >= 1.0) lfoPhase -= 1.0;
                const double a = 0.5 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * lfoPhase);
                autoPedal[(size_t)i] = (float)(depth >= 0.0 ? depth * a : 1.0 + depth * a);
            }
        }
    } else {
        envelope = 0.0;
    }

    // A mono source on a stereo track: run the circuit once and copy.
    const bool same = channels == 2 &&
                      std::memcmp(buffer.getReadPointer(0), buffer.getReadPointer(1),
                                  sizeof(float) * (size_t)numSamples) == 0;
    if (!same && secondEngineStale) {
        engines[1] = engines[0];  // same sizes: copies without allocating
        secondEngineStale = false;
    }
    const int active = same ? 1 : channels;

    juce::dsp::AudioBlock<float> block(buffer);
    auto sub = block.getSubsetChannelBlock(0, (size_t)channels);
    auto up = oversampling->processSamplesUp(sub);
    const int n = (int)up.getNumSamples();

    if (tunePending.load(std::memory_order_acquire)) {  // the dev panel moved the travel
        std::unique_lock<std::mutex> tune(tuneLock, std::try_to_lock);
        if (tune.owns_lock()) {
            curveModel = pendingTune;  // plain data, no allocation
            tunePending.store(false, std::memory_order_relaxed);
            curveStale = true;
        }
    }
    const auto resp = response();
    if (curveStale || !curve.matches(curveModel, resp)) {  // on change only
        curve.build(curveModel, resp);
        curveStale = false;
    }
    for (int s = 0; s < n; ++s) {
        // the auto-wah takes the pedal over
        if (autoMode > 0) smoothedPedal += autoCoeff * ((double)autoPedal[(size_t)(s >> osFactorLog2)] - smoothedPedal);
        else smoothedPedal += pedalCoeff * (pedalTarget - smoothedPedal);
        const double pedalNow = smoothedPedal;
        const double qv = qSmooth.getNextValue(), rv = rangeSmooth.getNextValue(), kv = knobSmooth.getNextValue();
        if (s % kPedalUpdateInterval == 0)
            for (int c = 0; c < active; ++c) engines[(size_t)c].setControls(curve(pedalNow), qv, rv, kv);
        const double gin = inScale.getNextValue(), gout = outScale.getNextValue();
        for (int c = 0; c < active; ++c) {
            double y = engines[(size_t)c].process(up.getSample(c, s) * gin) * gout;
            if (!std::isfinite(y)) y = 0.0;
            up.setSample(c, s, (float)juce::jlimit(-8.0, 8.0, y));
        }
    }
    if (same) {
        up.getSingleChannelBlock(1).copyFrom(up.getSingleChannelBlock(0));
        secondEngineStale = true;
    }
    oversampling->processSamplesDown(sub);

    // wah on/off crossfade with the dry signal, then level and boost
    float peakOut = 0.0f;
    for (int i = 0; i < numSamples; ++i) {
        const float mix = wetMix.getNextValue(), gain = levelGain.getNextValue();
        for (int c = 0; c < channels; ++c) {
            const float y = (buffer.getSample(c, i) * mix + dry.getSample(c, i) * (1.0f - mix)) * gain;
            buffer.setSample(c, i, y);
            peakOut = juce::jmax(peakOut, std::abs(y));
        }
    }
    if (peakOut > outPeak.load(std::memory_order_relaxed)) outPeak.store(peakOut, std::memory_order_relaxed);
    effectivePedal.store((float)smoothedPedal, std::memory_order_relaxed);
}

// ---------------------------------------------------------------- dev panel
namespace {
const juce::Identifier kDevTree{"dev"};
const char* const kPartKeys[wah::kMaxParts] = {"part0", "part1", "part2", "part3"};
constexpr int kDevSettleMillis = 250;  // part values: rebuild once they stop changing this long

juce::String num(double v) { return juce::String(v, v >= 100.0 ? 0 : v >= 10.0 ? 1 : 3); }
}  // namespace

bool WahLabProcessor::DevTweaks::any() const {
    if (!std::isnan(taper) || !std::isnan(heel) || !std::isnan(toe)) return true;
    for (const double p : parts)
        if (!std::isnan(p)) return true;
    return false;
}

WahLabProcessor::DevTweaks WahLabProcessor::devTweaks() const {
    DevTweaks t;
    const auto node = apvts.state.getChildWithName(kDevTree).getChildWithName(activeModel->id);
    if (!node.isValid()) return t;
    auto get = [&node](const char* key) {
        const auto v = node.getProperty(key);
        return v.isVoid() ? DevTweaks::kModel : (double)v;
    };
    t.taper = get("taper");
    t.heel = get("heel");
    t.toe = get("toe");
    for (int i = 0; i < activeModel->numParts(); ++i) t.parts[(size_t)i] = get(kPartKeys[i]);
    return t;
}

void WahLabProcessor::setDevTweaks(const DevTweaks& t) {
    auto dev = apvts.state.getOrCreateChildWithName(kDevTree, nullptr);
    auto node = dev.getOrCreateChildWithName(activeModel->id, nullptr);
    node.removeAllProperties(nullptr);
    auto put = [&node](const char* key, double v) {
        if (!std::isnan(v)) node.setProperty(key, v, nullptr);
    };
    put("taper", t.taper);
    put("heel", t.heel);
    put("toe", t.toe);
    for (int i = 0; i < activeModel->numParts(); ++i) put(kPartKeys[i], t.parts[(size_t)i]);
    if (node.getNumProperties() == 0) dev.removeChild(node, nullptr);
    updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
    refreshTune();               // the travel: at once
    startTimer(kDevSettleMillis);  // the parts, and the readout: once it settles
}

wah::PartValues WahLabProcessor::devParts() const {
    wah::PartValues v = activeModel->defaultParts();
    const DevTweaks t = devTweaks();
    for (int i = 0; i < activeModel->numParts(); ++i) {
        const auto& spec = activeModel->parts[(size_t)i];
        if (!std::isnan(t.parts[(size_t)i])) v[(size_t)i] = juce::jlimit(spec.min, spec.max, t.parts[(size_t)i]);
    }
    return v;
}

void WahLabProcessor::timerCallback() {
    stopTimer();
    if (devParts() != builtParts && hostRate > 0.0) configure();  // also measures
    else startDevMeasure();
}

void WahLabProcessor::refreshTune() {
    const auto& base = *activeModel;
    const DevTweaks t = devTweaks();
    const wah::PartValues parts = devParts();
    wah::WahModel m = base;
    if (!std::isnan(t.taper)) m.taperBase = t.taper;
    else if (base.taperFor != nullptr) m.taperBase = base.taperFor(parts);
    if (!std::isnan(t.heel)) m.heelRotation = juce::jlimit(0.0, 1.0, t.heel);
    if (!std::isnan(t.toe)) m.toeRotation = juce::jlimit(0.0, 1.0, t.toe);
    if (parts != base.defaultParts()) {  // the SPICE table no longer holds: the measured one, once there
        std::lock_guard<std::mutex> lock(devLock);
        if (measuredModel == &base && measuredParts == parts) m.peakHz = measuredPeaks;
    }
    uiModel = m;
    std::lock_guard<std::mutex> lock(tuneLock);
    pendingTune = m;
    tunePending.store(true, std::memory_order_release);
}

void WahLabProcessor::startDevMeasure() {
    const int gen = ++devGen;  // a measurement still running stops
    const wah::WahModel* base = activeModel;
    const wah::WahModel* resonance = base->resonanceModel != nullptr ? base->resonanceModel : base;
    const wah::PartValues parts = devParts();
    const bool table = parts != base->defaultParts();
    const std::array<double, 3> pots{uiModel.pedalToPot(0.0), uiModel.pedalToPot(0.5), uiModel.pedalToPot(1.0)};
    {
        std::lock_guard<std::mutex> lock(devLock);
        readout.measuring = true;
    }
    devPool.addJob([this, gen, base, resonance, parts, table, pots] {
        const auto cancelled = [this, gen] { return devGen.load() != gen; };
        const wah::MeasureOptions opt{.parts = parts, .cancelled = cancelled};
        DevReadout r;
        r.heel = wah::measurePeak(*resonance, pots[0], opt);
        r.mid = wah::measurePeak(*resonance, pots[1], opt);
        r.toe = wah::measurePeak(*resonance, pots[2], opt);
        std::array<double, 16> peaks{};
        if (table)  // at the pot positions of WahModel::peakHz
            for (int k = 0; k < 16 && !cancelled(); ++k)
                peaks[(size_t)k] = wah::measurePeak(*resonance, std::pow(10.0, -3.0 + k / 5.0), opt).hz;
        if (cancelled()) return;
        r.valid = true;
        {
            std::lock_guard<std::mutex> lock(devLock);
            readout = r;
            if (table) {
                measuredPeaks = peaks;
                measuredModel = base;
                measuredParts = parts;
            }
        }
        devResultReady.store(true);
        triggerAsyncUpdate();
    });
}

void WahLabProcessor::requestDevMeasure() { startDevMeasure(); }

WahLabProcessor::DevReadout WahLabProcessor::devReadout() const {
    std::lock_guard<std::mutex> lock(devLock);
    return readout;
}

juce::String WahLabProcessor::devSummary() const {
    const auto& base = *activeModel;
    const auto& m = uiModel;
    const DevTweaks t = devTweaks();
    const wah::PartValues parts = devParts();
    auto mark = [](double v) { return std::isnan(v) ? juce::String() : juce::String(" *"); };
    juce::String s = juce::String::fromUTF8(base.name) + " (" + base.id + "), dev panel values (* = changed):\n";
    s << "  taperBase " << num(m.taperBase) << mark(t.taper) << " (model " << num(base.taperBase) << ")\n";
    s << "  heelRotation " << juce::String(m.heelRotation, 3) << mark(t.heel) << " (model "
      << juce::String(base.heelRotation, 3) << ")\n";
    s << "  toeRotation " << juce::String(m.toeRotation, 3) << mark(t.toe) << " (model "
      << juce::String(base.toeRotation, 3) << ")\n";
    for (int i = 0; i < base.numParts(); ++i) {
        const auto& spec = base.parts[(size_t)i];
        s << "  " << spec.name << " " << num(parts[(size_t)i]) << " " << spec.unit << mark(t.parts[(size_t)i])
          << " (model " << num(spec.value) << ")\n";
    }
    const DevReadout r = devReadout();
    if (r.valid && !r.measuring) {
        auto peak = [](const wah::PeakInfo& p) {
            return juce::String(juce::roundToInt(p.hz)) + " Hz Q " + juce::String(p.q, 1) + (p.stable ? "" : " UNSTABLE");
        };
        s << "  measured (stock Q and Range, Original response): heel " << peak(r.heel) << ", mid " << peak(r.mid)
          << ", toe " << peak(r.toe) << "\n";
    }
    return s;
}

double WahLabProcessor::displayPeakHz() const {
    const auto& m = tunedModel();
    return m.peakHzAt(wah::pedalToPot(m, response(), getEffectivePedal())) * rangeShift();
}

double WahLabProcessor::rangeShift() const {
    // Range moves the sweep by about that interval (wah::Wah::setVoicing), within the model's limit
    return std::pow(2.0, std::max((double)rangeParam->load(), model().rangeMin) / 12.0);
}

void WahLabProcessor::getStateInformation(juce::MemoryBlock& dest) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, dest);
}

void WahLabProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType())) {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            needsConfigure.store(true);  // the model may have changed
            triggerAsyncUpdate();
        }
}

juce::AudioProcessorEditor* WahLabProcessor::createEditor() { return new WahLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WahLabProcessor(); }
