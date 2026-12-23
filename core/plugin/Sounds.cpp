#include "Sounds.h"

#include <cmath>
#include <locale>
#include <sstream>

#include "LabParameters.h"
#include "LabProcessor.h"

namespace {
const juce::Identifier kPreset{"Preset"}, kParams{"params"}, kLab{"lab"}, kVersion{"version"};
constexpr float kSame = 1e-3f;  // two values, 0..1, closer than this are the same setting

// Six significant digits: 0.15, not the 0.14999998 a round trip through 0..1 left. A point in every
// locale, as the host may have set one with a comma. Not std::to_chars: it needs macOS 13.3.
template <typename T>
juce::String sixDigits(T value) {
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text.precision(6);
    text << value;
    return juce::String(text.str());
}

// A sound's value for a parameter, in its own units: what it holds, or the default.
float valueIn(const juce::ValueTree& sound, const juce::RangedAudioParameter& p) {
    const auto v = sound.getChildWithName(kParams).getProperty(juce::Identifier(p.paramID));
    return v.isVoid() ? p.convertFrom0to1(p.getDefaultValue()) : (float)v;
}

// A sound's Guts values: its model's node in its Guts child (invalid if none: the model's own).
juce::ValueTree gutsIn(const juce::ValueTree& sound) {
    const auto model = sound[Sounds::kModel].toString();
    return model.isEmpty() ? juce::ValueTree() : sound.getChildWithName(LabProcessor::kGuts).getChildWithName(model);
}
}  // namespace

Sounds::Sounds(LabProcessor& l) : lab(l) {}

bool Sounds::isInput(const juce::String& paramId) {
    return paramId == params::id::source || paramId == params::id::drive;
}

juce::Array<juce::RangedAudioParameter*> Sounds::soundParameters() const {
    const auto setup = lab.setupParameterIds();
    juce::Array<juce::RangedAudioParameter*> out;
    for (auto* p : lab.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(p))
            if (r->paramID != params::id::quality && !setup.contains(r->paramID)) out.add(r);
    return out;
}

juce::ValueTree Sounds::factory(const FactoryPreset& f) const {
    juce::ValueTree sound(kPreset);
    sound.setProperty(kVersion, 1, nullptr);
    sound.setProperty(kName, juce::String::fromUTF8(f.name), nullptr);
    sound.setProperty(kLab, lab.getName(), nullptr);
    sound.setProperty(kModel, juce::String(f.model), nullptr);
    sound.setProperty(kInput, false, nullptr);
    juce::ValueTree values(kParams);
    for (const auto& [id, value] : f.values) {
        jassert(lab.apvts.getParameter(id) != nullptr);  // a parameter the lab has
        values.setProperty(id, value, nullptr);
    }
    sound.appendChild(values, nullptr);
    jassert(lab.modelName(f.model).isNotEmpty());  // a model the lab has
    return sound;
}

juce::ValueTree Sounds::capture(bool withInput) const {
    juce::ValueTree sound(kPreset);
    sound.setProperty(kVersion, 1, nullptr);
    sound.setProperty(kLab, lab.getName(), nullptr);
    sound.setProperty(kModel, lab.modelId(), nullptr);
    sound.setProperty(kInput, withInput, nullptr);
    juce::ValueTree values(kParams);
    for (auto* p : soundParameters())
        if (withInput || !isInput(p->paramID))
            values.setProperty(p->paramID, p->convertFrom0to1(p->getValue()), nullptr);
    sound.appendChild(values, nullptr);
    // Every Guts value, the model's own too: a sound stays the same when a model's own change.
    juce::ValueTree gutsTree(LabProcessor::kGuts);
    if (const auto model = lab.modelId(); model.isNotEmpty()) {
        const auto changed = lab.apvts.state.getChildWithName(LabProcessor::kGuts).getChildWithName(model);
        const auto guts = lab.gutsValues(model, changed);
        juce::ValueTree node(model);
        for (const auto& v : guts) node.setProperty(v.name, v.value, nullptr);
        if (node.getNumProperties() > 0) gutsTree.appendChild(node, nullptr);
    }
    sound.appendChild(gutsTree, nullptr);
    return sound;
}

void Sounds::apply(const juce::ValueTree& sound) {
    const bool withInput = sound[kInput];
    for (auto* p : soundParameters()) {
        if (!withInput && isInput(p->paramID)) continue;
        const float target = p->convertTo0to1(valueIn(sound, *p));
        if (std::abs(target - p->getValue()) < 1e-6f) continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost(target);
        p->endChangeGesture();
    }
    lab.playModel(sound[kModel].toString(), gutsOf(sound));
}

template <typename ValueOf>
bool Sounds::sameAs(const juce::ValueTree& preset, const juce::String& model, ValueOf valueOf,
                    const juce::NamedValueSet& guts) const {
    if (model != preset[kModel].toString()) return false;
    const bool withInput = preset[kInput];
    const auto playing = lab.playingParameterIds();
    for (auto* p : soundParameters()) {
        if ((!withInput && isInput(p->paramID)) || playing.contains(p->paramID)) continue;
        if (std::abs(valueOf(*p) - p->convertTo0to1(valueIn(preset, *p))) > kSame) return false;
    }
    return LabProcessor::sameGuts(guts, gutsOf(preset));
}

bool Sounds::same(const juce::ValueTree& sound, const juce::ValueTree& preset) const {
    return sameAs(
        preset, sound[kModel].toString(),
        [&sound](const juce::RangedAudioParameter& p) { return p.convertTo0to1(valueIn(sound, p)); }, gutsOf(sound));
}

bool Sounds::playsLike(const juce::ValueTree& preset) const {
    const auto model = lab.modelId();
    juce::NamedValueSet guts;
    if (model.isNotEmpty())
        guts = lab.gutsValues(model, lab.apvts.state.getChildWithName(LabProcessor::kGuts).getChildWithName(model));
    // each value as a captured sound holds it, in its own units
    return sameAs(
        preset, model,
        [](const juce::RangedAudioParameter& p) { return p.convertTo0to1(p.convertFrom0to1(p.getValue())); }, guts);
}

juce::NamedValueSet Sounds::gutsOf(const juce::ValueTree& sound) const {
    return lab.gutsValues(sound[kModel].toString(), gutsIn(sound));
}

juce::ValueTree Sounds::read(const juce::String& text, juce::String& error) const {
    const auto xml = juce::XmlDocument::parse(text);
    auto sound = xml != nullptr ? juce::ValueTree::fromXml(*xml) : juce::ValueTree();
    if (!sound.hasType(kPreset)) {
        error = "not a preset";
        return {};
    }
    if (sound[kLab].toString() != lab.getName()) {
        error = "a preset for " + (sound[kLab].toString().isEmpty() ? "another plugin" : sound[kLab].toString());
        return {};
    }
    if (lab.modelName(sound[kModel]).isEmpty()) {
        error = "its model is not in this version";
        return {};
    }
    // Its Guts values: its model's, numbers only (one it lacks: the model's own).
    juce::ValueTree gutsTree(LabProcessor::kGuts);
    if (const auto guts = gutsIn(sound); guts.isValid()) {
        juce::ValueTree clean(guts.getType());
        for (int i = 0; i < guts.getNumProperties(); ++i) {
            const auto key = guts.getPropertyName(i);
            const auto number = guts[key].toString().trim();
            auto rest = number.getCharPointer();
            const double v = juce::CharacterFunctions::readDoubleValue(rest);
            if (number.isNotEmpty() && rest.isEmpty() && std::isfinite(v)) clean.setProperty(key, v, nullptr);
        }
        if (clean.getNumProperties() > 0) gutsTree.appendChild(clean, nullptr);
    }
    sound.removeChild(sound.getChildWithName(LabProcessor::kGuts), nullptr);
    sound.appendChild(gutsTree, nullptr);
    if (sound[kName].toString().trim().isEmpty()) sound.setProperty(kName, "Preset", nullptr);
    return sound;
}

juce::ValueTree Sounds::readFile(const juce::File& file, juce::String& error) const {
    return read(file.loadFileAsString(), error);
}

juce::Result Sounds::write(const juce::ValueTree& sound, const juce::File& file) const {
    if (!file.getParentDirectory().createDirectory())
        return juce::Result::fail("Couldn't make the folder " + file.getParentDirectory().getFullPathName());
    // Each value to six significant digits.
    auto copy = sound.createCopy();
    auto values = copy.getChildWithName(kParams);
    for (int i = 0; i < values.getNumProperties(); ++i) {
        const auto key = values.getPropertyName(i);
        values.setProperty(key, sixDigits((float)values[key]), nullptr);
    }
    if (auto guts = gutsIn(copy); guts.isValid())
        for (int i = 0; i < guts.getNumProperties(); ++i) {
            const auto key = guts.getPropertyName(i);
            guts.setProperty(key, sixDigits((double)guts[key]), nullptr);
        }
    const auto xml = copy.createXml();
    if (xml == nullptr || !xml->writeTo(file)) return juce::Result::fail("Couldn't write " + file.getFullPathName());
    return juce::Result::ok();
}
