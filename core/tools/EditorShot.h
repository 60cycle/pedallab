// What every lab's editorshot does: builds the processor and its editor directly (not through
// VST3), offscreen, and renders them and its panels to PNG files for checking the layout without
// a host.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <vector>

#include "ArtNotice.h"
#include "BlindTest.h"
#include "Dialogs.h"
#include "DriveMatch.h"
#include "LabParameters.h"
#include "LabProcessor.h"
#include "PedalEditor.h"
#include "Sandbox.h"
#include "TopBar.h"
#include "UpdateCheck.h"

namespace editorshot {

// The processor prepared at 48 kHz, and its editor; `native`: at the art's full resolution.
template <typename Processor>
std::unique_ptr<juce::AudioProcessorEditor> openEditor(Processor& processor, bool native) {
    processor.setPlayConfigDetails(2, 2, 48000.0, 512);
    processor.prepareToPlay(48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    if (native) {
        const auto* limits = editor->getConstrainer();
        editor->setSize(limits->getMaximumWidth(), limits->getMaximumHeight());
    }
    return editor;
}

// Writes an image to a PNG file; prints the path.
inline void save(const juce::Image& image, const juce::File& file) {
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat().writeImageToStream(image, out);
    std::printf("%s\n", file.getFullPathName().toRawUTF8());
}

// Renders a component to a PNG once its timers have run for `waitMillis`; prints the path. One
// shown on its own (a panel, not the editor) gets the look it has in the editor.
inline void shoot(juce::Component& c, const juce::File& file, int waitMillis = 150) {
    ui::Look look;
    const bool alone = c.getParentComponent() == nullptr && dynamic_cast<ui::PedalEditor*>(&c) == nullptr;
    if (alone) c.setLookAndFeel(&look);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(waitMillis);
    save(c.createComponentSnapshot(c.getLocalBounds(), true, 1.0f), file);
    if (alone) c.setLookAndFeel(nullptr);
}

// A callout from the gear as it opens over the editor, its frame and shadow included; prints the path.
inline void shootCallout(juce::Component& editor, std::unique_ptr<juce::Component> content, const juce::File& file) {
    ui::TopBar* bar = nullptr;
    for (auto* c : editor.getChildren())
        if (auto* b = dynamic_cast<ui::TopBar*>(c)) bar = b;
    if (bar == nullptr) return;
    const auto gear = bar->gearBounds() + bar->getPosition();
    juce::CallOutBox box(*content, gear, &editor);
    box.updatePosition(gear, editor.getLocalBounds().withTop(gear.getBottom() - 4));
    juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
    save(editor.createComponentSnapshot(box.getBounds(), true, 1.0f), file);
}

// Shows each tooltip of the editor's controls as its tooltip window draws it, over the control,
// and renders that part of the editor to tip-<n>.png; prints the paths.
inline void shootTips(juce::Component& editor, const juce::File& dir) {
    juce::TooltipWindow* window = nullptr;
    for (auto* c : editor.getChildren())
        if (auto* w = dynamic_cast<juce::TooltipWindow*>(c)) window = w;
    if (window == nullptr) return;
    int n = 0;
    for (auto* c : editor.getChildren()) {
        auto* client = dynamic_cast<juce::TooltipClient*>(c);
        if (client == nullptr || !c->isVisible() || client->getTooltip().isEmpty()) continue;
        window->displayTip(editor.localPointToGlobal(c->getBounds().getCentre()), client->getTooltip());
        const auto area = window->getBounds().getUnion(c->getBounds()).getIntersection(editor.getLocalBounds());
        save(editor.createComponentSnapshot(area, true, 1.0f), dir.getChildFile("tip-" + juce::String(++n) + ".png"));
        window->hideTip();
    }
}

// The gear's callout as it opens, up to date (settings.png) and with a newer release out
// (settings-update.png), the top bar's tag for it (topbar-update.png), and About (about.png), each
// in its callout. Asks no one: the update check's answer is made up, and up to date after.
inline void shootSettings(juce::Component& editor, const juce::File& dir) {
    auto* pedal = dynamic_cast<ui::PedalEditor*>(&editor);
    if (pedal == nullptr) return;
    ui::UpdateCheck::pretend(ui::UpdateCheck::State::nothingNew, ui::UpdateCheck::current());
    shootCallout(editor, pedal->createSettings(), dir.getChildFile("settings.png"));
    ui::UpdateCheck::pretend(ui::UpdateCheck::State::available, "9.9.0");
    shootCallout(editor, pedal->createSettings(), dir.getChildFile("settings-update.png"));
    for (auto* c : editor.getChildren())
        if (auto* bar = dynamic_cast<ui::TopBar*>(c)) {
            juce::MessageManager::getInstance()->runDispatchLoopUntil(150);  // the bar sees it
            save(editor.createComponentSnapshot(bar->getBounds(), true, 1.0f), dir.getChildFile("topbar-update.png"));
        }
    ui::UpdateCheck::pretend(ui::UpdateCheck::State::nothingNew, ui::UpdateCheck::current());
    shootCallout(editor, pedal->createAbout(), dir.getChildFile("about.png"));
}

// Matching DRIVE to the guitar, in its callout from the gear: as it opens (match.png), Humbucker
// picked (match-humbucker.png), hearing a tone peaking at -20 dBFS through the processor for 2 s
// (match-listening.png), set once it has heard enough (match-set.png), the display showing the
// DRIVE it set (match-display.png), and the gear's panel remembering it (settings-matched.png). In
// real time, as the panel counts: about 6 s. SOURCE, DRIVE and the match are put back after.
inline void shootDriveMatch(juce::Component& editor, const juce::File& dir) {
    auto* pedal = dynamic_cast<ui::PedalEditor*>(&editor);
    auto* lab = pedal != nullptr ? dynamic_cast<CircuitLab*>(pedal->getAudioProcessor()) : nullptr;
    ui::TopBar* bar = nullptr;
    for (auto* c : editor.getChildren())
        if (auto* b = dynamic_cast<ui::TopBar*>(c)) bar = b;
    if (lab == nullptr || bar == nullptr) return;
    const float drive = driveMatch::drive(lab->apvts);
    auto* source = lab->apvts.getParameter(params::id::source);
    const float sourceWas = source->getValue();
    auto panel = pedal->createDriveMatch();
    const auto gear = bar->gearBounds() + bar->getPosition();
    juce::CallOutBox box(*panel, gear, &editor);
    box.updatePosition(gear, editor.getLocalBounds().withTop(gear.getBottom() - 4));
    auto shootBox = [&](const char* name) {
        save(editor.createComponentSnapshot(box.getBounds(), true, 1.0f), dir.getChildFile(name));
    };
    juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
    shootBox("match.png");
    for (auto* c : panel->getChildren())
        if (auto* pickups = dynamic_cast<ui::PickupChoice*>(c)) pickups->pick(2);  // Humbucker
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
    shootBox("match-humbucker.png");

    juce::AudioBuffer<float> buffer(2, 512);
    juce::MidiBuffer midi;
    int n = 0;
    auto playFor = [&](double seconds) {
        const double until = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;
        while (juce::Time::getMillisecondCounterHiRes() < until) {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    buffer.setSample(c, i, 0.1f * (float)std::sin(2.0 * std::numbers::pi * 220.0 * (n + i) / 48000.0));
            n += buffer.getNumSamples();
            lab->processBlock(buffer, midi);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
        }
    };
    playFor(2.0);
    shootBox("match-listening.png");
    playFor(3.6);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    shootBox("match-set.png");
    box.setVisible(false);
    save(editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f), dir.getChildFile("match-display.png"));
    shootCallout(editor, pedal->createSettings(), dir.getChildFile("settings-matched.png"));
    source->setValueNotifyingHost(sourceWas);
    driveMatch::setDrive(lab->apvts, drive);
    driveMatch::remember(std::nullopt);
}

// In a lab with an expression pedal, the first-open question from the gear, listening
// (pedal-question.png), then once CC 11 has rocked heel to toe and rests at 90 (pedal-found.png),
// the gear's panel with it kept (settings-pedal.png), and disconnected
// (settings-disconnected.png). The MIDI goes through the processor as a host's would. The pedal
// is back to automatic and connected after.
inline void shootPedalQuestion(juce::Component& editor, const juce::File& dir) {
    auto* pedal = dynamic_cast<ui::PedalEditor*>(&editor);
    auto* lab = pedal != nullptr ? dynamic_cast<CircuitLab*>(pedal->getAudioProcessor()) : nullptr;
    if (lab == nullptr || lab->pedal() == nullptr) return;
    shootCallout(editor, pedal->createPedalQuestion(), dir.getChildFile("pedal-question.png"));

    auto found = pedal->createPedalQuestion();
    juce::AudioBuffer<float> buffer(2, 512);
    auto send = [&](int v) {
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 11, v), 0);
        buffer.clear();
        lab->processBlock(buffer, midi);
    };
    for (int v = 12; v <= 118; v += 8) send(v);
    for (int v = 118; v >= 12; v -= 8) send(v);
    send(90);
    shootCallout(editor, std::move(found), dir.getChildFile("pedal-found.png"));

    lab->pedal()->startLearn();  // the question closed unanswered stopped it
    for (int v = 12; v <= 118; v += 8) send(v);
    lab->pedal()->finishLearn();
    send(90);
    shootCallout(editor, pedal->createSettings(), dir.getChildFile("settings-pedal.png"));
    lab->pedal()->reset();
    params::set(lab->apvts, params::id::pedalConnected, 0.0f);
    shootCallout(editor, pedal->createSettings(), dir.getChildFile("settings-disconnected.png"));
    params::set(lab->apvts, params::id::pedalConnected, 1.0f);
}

// The Guts panel of the model playing, as the settings open it; `waitMillis` as shoot's.
inline void shootGuts(juce::Component& editor, const juce::File& file, int waitMillis = 150) {
    auto* pedal = dynamic_cast<ui::PedalEditor*>(&editor);
    if (pedal == nullptr) return;
    const auto panel = pedal->createGuts();
    shoot(*panel, file, waitMillis);
}

// The card asking for a coffee over the pedal, 24 sessions in (support.png). Writes nothing: the
// sessions are made up and the card is closed unanswered.
inline void shootSupport(juce::Component& editor, const juce::File& dir) {
    auto* pedal = dynamic_cast<ui::PedalEditor*>(&editor);
    if (pedal == nullptr) return;
    pedal->askForSupport(24);
    shoot(editor, dir.getChildFile("support.png"));
    pedal->closeSupport();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
}

// What the editor shows in the pedal's place when its art isn't installed (art-missing.png), or is
// another version's (art-other-version.png), in the smallest window the lab opens in.
inline void shootArtNotice(juce::Component& editor, const juce::File& dir) {
    auto* pedal = dynamic_cast<ui::PedalEditor*>(&editor);
    if (pedal == nullptr) return;
    const auto* limits = pedal->getConstrainer();
    for (const auto& [state, name] : {std::pair{ArtFolder::State::missing, "art-missing.png"},
                                      std::pair{ArtFolder::State::otherVersion, "art-other-version.png"}}) {
        ui::ArtNotice notice(pedal->getAudioProcessor()->getName(), state);
        notice.setSize(limits->getMinimumWidth(), limits->getMinimumHeight() - ui::TopBar::kHeight);
        shoot(notice, dir.getChildFile(name));
    }
}

// The model menu, as the model knob or the display opens it (model-menu.png): the same look as
// the top bar's. Where it opens is the screen's, as for menu.png (shootPresets).
inline void shootModelMenu(juce::Component& editor, const juce::File& dir) {
    auto* pedal = dynamic_cast<ui::PedalEditor*>(&editor);
    if (pedal == nullptr) return;
    pedal->showModelMenu(&editor);
    save(editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f), dir.getChildFile("model-menu.png"));
    juce::PopupMenu::dismissAllActiveMenus();
}

// The top bar's presets and A/B, and blind mode, without touching your presets' folder: a factory
// preset loaded (preset.png), changed (preset-edited.png, the bar), slot B with another (slot-b.png,
// the bar), blind (blind.png) and revealed after three picks (blind-reveal.png), the preset list's
// look (menu.png), the boxes for saving one and renaming it (savebox.png, rename.png) and the copy
// button's question in its callout (copy.png). Leaves slot A playing its preset.
inline void shootPresets(juce::Component& editor, LabProcessor& lab, const juce::File& dir) {
    ui::TopBar* bar = nullptr;
    ui::BlindVeil* veil = nullptr;
    for (auto* c : editor.getChildren()) {
        if (auto* b = dynamic_cast<ui::TopBar*>(c)) bar = b;
        if (auto* v = dynamic_cast<ui::BlindVeil*>(c)) veil = v;
    }
    if (bar == nullptr || veil == nullptr) return;
    auto& presets = lab.presets();
    const auto& list = presets.list();
    auto shootBar = [&](const char* name) {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
        save(editor.createComponentSnapshot(bar->getBounds(), true, 1.0f), dir.getChildFile(name));
    };
    presets.load(list[1]);
    shoot(editor, dir.getChildFile("preset.png"));
    auto* output = lab.apvts.getParameter(params::id::output);
    output->setValueNotifyingHost(output->convertTo0to1(3.0f));
    shootBar("preset-edited.png");
    presets.slots().select(1);
    presets.load(list.back());
    shootBar("slot-b.png");
    presets.slots().select(0);
    bar->toggleBlind();
    shoot(editor, dir.getChildFile("blind.png"));
    for (int slot : {0, 0, 1}) veil->prefer(veil->xyOf(slot));  // A preferred, 2 of 3
    veil->reveal();
    shoot(editor, dir.getChildFile("blind-reveal.png"));
    veil->done();
    // The list's look; where it opens is the screen's (it keeps to the part of the editor on a
    // display, and this one is on none). At once: a menu closes when its app isn't in front.
    bar->showMenu(&editor);
    save(editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f), dir.getChildFile("menu.png"));
    juce::PopupMenu::dismissAllActiveMenus();
    ui::SaveBox box(lab, false);
    shoot(box, dir.getChildFile("savebox.png"));
    ui::SaveBox rename(lab, true);
    shoot(rename, dir.getChildFile("rename.png"));
    bar->confirmCopy();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
    for (auto* c : editor.getChildren())
        if (auto* callout = dynamic_cast<juce::CallOutBox*>(c)) {
            save(editor.createComponentSnapshot(callout->getBounds(), true, 1.0f), dir.getChildFile("copy.png"));
            callout->dismiss();
        }
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
}

}  // namespace editorshot
