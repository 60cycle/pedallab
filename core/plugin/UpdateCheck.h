// Whether a newer PedalLab is out: asks GitHub for the latest release, once a session (the first
// time a lab's window is on screen, in any lab loaded in this process), on a thread of its own. It
// sends nothing but the request: no identifier, no settings. When a newer one is out, the top bar
// shows a tag and the settings a card; nothing otherwise: offline, or with no libcurl on Linux,
// it fails quietly.
//
// Every editor holds one through juce::SharedResourcePointer, so the thread lives while an editor
// is open and is stopped (its request cancelled) when the last one closes. The result outlives
// it, for the rest of the session.
#pragma once

#include <juce_core/juce_core.h>

#include <memory>
#include <mutex>

namespace ui {

class UpdateCheck : private juce::Thread {
public:
    enum class State { idle, checking, nothingNew, available };  // nothingNew: or no answer

    UpdateCheck();
    ~UpdateCheck() override;

    void request();  // asks GitHub, the first time this session; then does nothing
    State state() const;
    juce::String latest() const;  // the latest release's version, once known ("0.2.0")

    static juce::String current();  // this build's version ("0.1.0", a Dev build's "0.1.0-dev")
    // Whether `candidate` ("1.10.0", "v0.2.0") is a later version than `than`, part by part.
    static bool isNewer(const juce::String& candidate, const juce::String& than);
    // editorshot: shows `state` without asking anyone.
    static void pretend(State state, const juce::String& latest = {});

    static constexpr const char* kReleases = "https://github.com/60cycle/pedallab/releases";

private:
    void run() override;
    std::unique_ptr<juce::WebInputStream> stream;  // the request under way, to cancel
    std::mutex streamLock;
};

}  // namespace ui
