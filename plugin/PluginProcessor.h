#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "Measure.h"
#include "PedalInput.h"
#include "Response.h"
#include "Wah.h"
#include "models/Models.h"

class WahLabProcessor : public juce::AudioProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater,
                        private juce::Timer {
public:
    WahLabProcessor();
    ~WahLabProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    juce::AudioProcessorValueTreeState apvts;
    PedalInput pedalInput;

    // Pedal position the circuit is actually at (after MIDI, range, smoothing and the
    // auto-wah), 0 = heel.
    float getEffectivePedal() const { return effectivePedal.load(std::memory_order_relaxed); }
    // Resonant peak (Hz) the display shows for the current model, response, Range and pedal;
    // 0 if the model has no peak table.
    double displayPeakHz() const;
    double rangeShift() const;  // the factor Range moves the sweep by (within the model's limit)
    // Peak levels since the last call (linear, 1 = full scale), for the display's meters.
    float takeInputPeak() { return inPeak.exchange(0.0f, std::memory_order_relaxed); }
    float takeOutputPeak() { return outPeak.exchange(0.0f, std::memory_order_relaxed); }
    // How the pedal travel maps to the pot (the "response" parameter).
    wah::Response response() const {
        return (wah::Response)juce::jlimit(0, wah::kNumResponses - 1, (int)responseParam->load());
    }

    // Wah model. Saved by id in the plugin state (not a parameter: switching rebuilds the
    // circuit, and an id survives models being added or reordered). Message thread only.
    const wah::WahModel& model() const { return *activeModel; }
    void setModel(const wah::WahModel& m);

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Dev panel: the current model with its pedal travel and part values changed, for
    // dialing a model in by ear. Saved per model in the plugin state. Message thread only.
    struct DevTweaks {
        static constexpr double kModel = NAN;  // not changed: the model's own value
        double taper = kModel, heel = kModel, toe = kModel;
        std::array<double, wah::kMaxParts> parts{kModel, kModel, kModel, kModel};
        bool any() const;
    };
    DevTweaks devTweaks() const;
    // Travel changes apply at once, part values once they stop changing for a moment (the
    // circuit is rebuilt then, which clicks).
    void setDevTweaks(const DevTweaks& t);
    // The model with the tweaks applied: travel, taper, and the peak table (measured, when
    // part values changed). Name, knob and the rest are the model's.
    const wah::WahModel& tunedModel() const { return uiModel; }
    wah::PartValues devParts() const;  // in effect (the model's where not changed)
    struct DevReadout {
        wah::PeakInfo heel, mid, toe;  // stock voicing, Original response
        bool valid = false, measuring = false;
    };
    DevReadout devReadout() const;
    void requestDevMeasure();
    juce::String devSummary() const;  // the values in effect, as text to paste back

    // Expression pedal setup (message thread).
    void startLearn() { pedalInput.startLearn(); }
    bool finishLearn();  // false if the pedal barely moved (settings unchanged)
    void resetPedalSetup();
    juce::String rangeText() const;
    juce::String midiText() const;

    // CPU load for the settings panel: share of the real-time budget one block took, smoothed.
    // Timed only while a panel holds it on, so a closed panel costs the audio thread nothing.
    void holdCpuMeter(bool on) { cpuMeterHolds.fetch_add(on ? 1 : -1, std::memory_order_relaxed); }
    double cpuLoad() const { return loadMeter.getLoadAsProportion(); }

private:
    void parameterChanged(const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    void timerCallback() override;  // the dev panel's part values: rebuild once they settle
    void refreshTune();             // uiModel from the model, the tweaks and the measured table
    void startDevMeasure();
    void configure();  // rebuilds circuits and oversampling; never on the audio thread while it runs
    void setParam(const char* id, float value);
    PedalSettings pedalSettings() const;

    std::mutex configLock;
    const wah::WahModel* modelFromState() const;

    static constexpr const char* kModelProperty = "model";
    const wah::WahModel* activeModel = wah::models::all()[0];  // message thread
    std::array<wah::Wah, 2> engines;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    double hostRate = 0.0;
    int maxBlock = 0;
    int numChannels = 0;
    bool secondEngineStale = false;  // channel 2 skipped while it equalled channel 1
    double pedalCoeff = 0.0, autoCoeff = 0.0;
    double smoothedPedal = 0.5;
    int osFactorLog2 = 0;
    // auto-wah: envelope follower / LFO at the host rate, one pedal value per host sample
    double envelope = 0.0, lfoPhase = 0.0;
    std::vector<float> autoPedal;
    // wah on/off: the dry signal, delayed by the oversampling latency, crossfaded with the wah
    juce::AudioBuffer<float> dryRing, dry;
    int dryWrite = 0, latency = 0;
    juce::SmoothedValue<float> wetMix, levelGain;
    juce::SmoothedValue<double> qSmooth, rangeSmooth, knobSmooth;
    std::atomic<float> inPeak{0.0f}, outPeak{0.0f};
    float lastParamPedal = -1.0f;
    float lastExpression = 0.0f;
    std::atomic<bool> needsConfigure{false};
    juce::SmoothedValue<double> inScale, outScale;
    double modelTrim = 1.0;  // WahModel::levelTrimDb as a gain

    // dev panel (see DevTweaks)
    wah::WahModel uiModel = *wah::models::all()[0];      // message thread
    wah::WahModel curveModel = uiModel;                  // audio thread: the curve's model
    bool curveStale = true;                              // audio thread
    wah::WahModel pendingTune = uiModel;                 // message -> audio, under tuneLock
    std::mutex tuneLock;
    std::atomic<bool> tunePending{false};
    wah::PartValues builtParts{};                        // what the engines were built with
    juce::ThreadPool devPool{1};
    std::atomic<int> devGen{0};
    mutable std::mutex devLock;                          // the measurement's results:
    DevReadout readout;
    std::array<double, 16> measuredPeaks{};
    const wah::WahModel* measuredModel = nullptr;
    wah::PartValues measuredParts{};
    std::atomic<bool> devResultReady{false};
    std::atomic<float> effectivePedal{0.5f};
    juce::AudioProcessLoadMeasurer loadMeter;
    std::atomic<int> cpuMeterHolds{0};

    std::atomic<float>* pedalParam = nullptr;
    std::atomic<float>* expressionParam = nullptr;
    std::atomic<float>* sourceParam = nullptr;
    std::atomic<float>* inputParam = nullptr;
    std::atomic<float>* outputParam = nullptr;
    std::atomic<float>* qualityParam = nullptr;
    std::atomic<float>* responseParam = nullptr;
    std::atomic<float>* qParam = nullptr;
    std::atomic<float>* rangeParam = nullptr;
    std::atomic<float>* contourParam = nullptr;
    std::atomic<float>* autoParam = nullptr;
    std::atomic<float>* sensParam = nullptr;
    std::atomic<float>* depthParam = nullptr;
    std::atomic<float>* attackParam = nullptr;
    std::atomic<float>* releaseParam = nullptr;
    std::atomic<float>* rateParam = nullptr;
    std::atomic<float>* boostParam = nullptr;
    std::atomic<float>* boostDbParam = nullptr;
    std::atomic<float>* wahOnParam = nullptr;
    wah::ResponseCurve curve;  // audio thread: pedal -> pot for the current model and response
    std::atomic<float>* rangeLowParam = nullptr;
    std::atomic<float>* rangeHighParam = nullptr;
    std::atomic<float>* autoRangeParam = nullptr;
    std::atomic<float>* invertParam = nullptr;
    std::atomic<float>* midiChannelParam = nullptr;
    std::atomic<float>* midiCcParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WahLabProcessor)
};
