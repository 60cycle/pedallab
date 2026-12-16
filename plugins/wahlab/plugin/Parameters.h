// WahLab's parameters: those every lab has (LabParameters.h) and its own; the layout (IDs, names,
// ranges, value text), their IDs as constants, and lock-free access to their values for the
// audio thread.
//
// IDs, names and the order are what hosts automate and projects save: never change them.
#pragma once

#include <atomic>

#include "LabParameters.h"

namespace params {

namespace id {
inline constexpr const char* response = "response";
inline constexpr const char* q = "q";
inline constexpr const char* range = "range";
inline constexpr const char* contour = "contour";
inline constexpr const char* autoMode = "auto";
inline constexpr const char* sens = "sens";
inline constexpr const char* depth = "depth";
inline constexpr const char* attack = "attack";
inline constexpr const char* release = "release";
inline constexpr const char* rate = "rate";
inline constexpr const char* wahOn = "wahon";
inline constexpr const char* boost = "boost";
inline constexpr const char* boostDb = "boostdb";
}  // namespace id

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Every parameter's value, bound once.
struct Values {
    explicit Values(juce::AudioProcessorValueTreeState& apvts);
    std::atomic<float>* source;
    std::atomic<float>* drive;
    std::atomic<float>* output;
    std::atomic<float>* quality;
    std::atomic<float>* response;
    std::atomic<float>* q;
    std::atomic<float>* range;
    std::atomic<float>* contour;
    std::atomic<float>* autoMode;
    std::atomic<float>* sens;
    std::atomic<float>* depth;
    std::atomic<float>* attack;
    std::atomic<float>* release;
    std::atomic<float>* rate;
    std::atomic<float>* wahOn;
    std::atomic<float>* boost;
    std::atomic<float>* boostDb;
};

}  // namespace params
