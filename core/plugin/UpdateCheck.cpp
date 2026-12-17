#include "UpdateCheck.h"

#include <atomic>
#include <mutex>

#include "DevBuild.h"

namespace ui {

namespace {
constexpr const char* kLatest = "https://api.github.com/repos/60cycle/pedallab/releases/latest";
constexpr int kTimeoutMs = 8000;

// The session's answer, shared by every lab in the process and kept when the editors close.
struct Result {
    std::atomic<UpdateCheck::State> state{UpdateCheck::State::idle};
    std::mutex lock;
    juce::String latest;
};
Result& result() {
    static Result r;
    return r;
}
}  // namespace

UpdateCheck::UpdateCheck() : juce::Thread("PedalLab update check") {}

UpdateCheck::~UpdateCheck() {
    {
        const std::lock_guard<std::mutex> l(streamLock);
        if (stream != nullptr) stream->cancel();
    }
    stopThread(kTimeoutMs + 1000);
    // Stopped half-way: the next editor may ask again.
    auto expected = State::checking;
    result().state.compare_exchange_strong(expected, State::idle);
}

void UpdateCheck::request() {
    if (build::kDev) return;  // a developer's build is ahead of any release
    auto expected = State::idle;
    if (result().state.compare_exchange_strong(expected, State::checking)) startThread(juce::Thread::Priority::low);
}

UpdateCheck::State UpdateCheck::state() const { return result().state.load(); }

juce::String UpdateCheck::latest() const {
    const std::lock_guard<std::mutex> l(result().lock);
    return result().latest;
}

juce::String UpdateCheck::current() { return juce::String(PEDALLAB_VERSION) + (build::kDev ? "-dev" : ""); }

bool UpdateCheck::isNewer(const juce::String& candidate, const juce::String& than) {
    auto parts = [](juce::String v) {
        v = v.trim().trimCharactersAtStart("vV");
        return juce::StringArray::fromTokens(v.upToFirstOccurrenceOf("-", false, false), ".", {});
    };
    const auto a = parts(candidate), b = parts(than);
    for (int i = 0; i < juce::jmax(a.size(), b.size()); ++i) {
        const int x = a[i].getIntValue(), y = b[i].getIntValue();
        if (x != y) return x > y;
    }
    return false;
}

void UpdateCheck::pretend(State state, const juce::String& latest) {
    const std::lock_guard<std::mutex> l(result().lock);
    result().latest = latest;
    result().state = state;
}

void UpdateCheck::run() {
    auto web = std::make_unique<juce::WebInputStream>(juce::URL(kLatest), false);
    web->withExtraHeaders("Accept: application/vnd.github+json\r\nUser-Agent: PedalLab/" + current())
        .withConnectionTimeout(kTimeoutMs);
    {
        const std::lock_guard<std::mutex> l(streamLock);
        stream = std::move(web);
    }
    juce::String version;
    if (stream->connect(nullptr) && stream->getStatusCode() == 200 && !threadShouldExit()) {
        const auto json = juce::JSON::parse(stream->readEntireStreamAsString());
        version = json["tag_name"].toString().trimCharactersAtStart("vV");
    }
    {
        const std::lock_guard<std::mutex> l(streamLock);
        stream.reset();
    }
    if (threadShouldExit()) return;  // the destructor sets the state back
    const std::lock_guard<std::mutex> l(result().lock);
    result().latest = version;
    result().state = !version.isEmpty() && isNewer(version, current()) ? State::available : State::nothingNew;
}

}  // namespace ui
