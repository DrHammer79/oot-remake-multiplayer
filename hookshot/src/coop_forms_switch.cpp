// SPDX-License-Identifier: GPL-3.0-or-later
//
// The enemy forms' switch in the Mods tab (coop_forms_switch.h).

#include "coop_forms_switch.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

#include "coop_enemy_forms.h"
#include "coop_mod_library.h"
#include "coop_mods.h"

namespace CoopFormsSwitch {

void Start(CoopMods::Loader& loader, const std::function<void(const std::string&)>& log) {
    const auto say = [&log](const std::string& line) {
        if (log) log("enemy forms: " + line);
    };
    const std::filesystem::path folder = loader.Root() / kId;
    const std::filesystem::path file = folder / CoopMods::kManifestFile;
    const std::string text = ManifestText();
    std::string have;
    if (std::ifstream in(file, std::ios::binary); in) {
        have.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    if (have != text) {
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << text;
        out.close();
        if (!out) {
            say("could not write " + CoopMods::ToUtf8(file) + ": no Enemy forms row in the Mods tab, forms stay off");
            return;
        }
        loader.Refresh();
    }
    // The host's value counts only while in his game: never saved as this player's own (off unless the player opts in).
    loader.KeepOwn(kId, kKey);
    loader.KeepOwn(kId, kUnlockKey);
    if (loader.PinOn(kId)) {
        say("its row in the Mods tab was off: switched on (its own Enemy forms setting is the switch)");
    }
    const bool on = On(loader.Value(kId, kKey));
    CoopEnemyForms::SetTabSwitch(on);
    say(std::string("Mods > Enemy forms is ") + (on ? "on" : "off") + " at the start");
    // design-form-buttons-0143: the player's own forms button (not shared: the host's never replaces it).
    const CoopEnemyForms::Opener opener = CoopEnemyForms::OpenerOf(loader.Value(kId, kButtonKey));
    CoopEnemyForms::SetOpener(opener);
    say("forms button: " + std::string(CoopEnemyForms::OpenerName(opener)));
    if (KeepAllOpen(loader.Saved(kId, kUnlockKey), loader.Saved(kId, kKey))) {
        // (phase 3: By kills is the default now; a player who had the forms on keeps what they had: written once)
        std::string problem;
        if (loader.Set(kId, kUnlockKey, "all", &problem)) {
            say("Unlock forms: you had Enemy forms on, so it stays All open (saved once; By kills is the new default)");
        } else {
            say("Unlock forms: could not keep All open for a player who had Enemy forms on: " + problem);
        }
    }
    const bool all = AllOpen(loader.Value(kId, kUnlockKey));
    CoopEnemyForms::SetAllOpen(all);
    say(std::string("Mods > Enemy forms > Unlock forms is ") + (all ? "all" : "kills") + " at the start");
    loader.OnSetting([log](const std::string& id, const std::string& key, const std::string& value) {
        if (id != kId) return;
        if (key == kButtonKey) {
            const CoopEnemyForms::Opener o = CoopEnemyForms::OpenerOf(value);
            CoopEnemyForms::SetOpener(o);
            if (log) log("enemy forms: forms button: " + std::string(CoopEnemyForms::OpenerName(o)));
        } else if (key == kKey) {
            CoopEnemyForms::SetTabSwitch(On(value));
            if (log) log(std::string("enemy forms: Mods > Enemy forms is ") + (On(value) ? "on" : "off") + " now");
        } else if (key == kUnlockKey) {
            CoopEnemyForms::SetAllOpen(AllOpen(value));
            if (log) {
                log(std::string("enemy forms: Mods > Enemy forms > Unlock forms is ") + (AllOpen(value) ? "all" : "kills") +
                    " now");
            }
        }
    });
}

}  // namespace CoopFormsSwitch
