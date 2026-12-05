// SPDX-License-Identifier: GPL-3.0-or-later
#include "neo_equipment.hpp"
#include <cmath>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>

namespace bf {
namespace {
struct Change { std::string type, con; };
std::string number(const ModExtensionEvent& command, const char* key) {
    const auto found = command.numbers.find(key);
    if (found == command.numbers.end() || !std::isfinite(float(found->second)))
        throw std::runtime_error(std::string("Invalid Neo equipment field: ") + key);
    std::ostringstream value;
    value << std::setprecision(std::numeric_limits<float>::max_digits10) << float(found->second);
    return value.str();
}
std::string flag(const ModExtensionEvent& command, const char* key) {
    auto value = number(command, key);
    if (command.numbers.at(key) != 0 && command.numbers.at(key) != 1)
        throw std::runtime_error(std::string("Expected a boolean for ") + key);
    return value;
}
Change translate(const ModExtensionEvent& command) {
    const auto& op = command.strings.at("op");
    if (op == "setMountedLaunch") {
        auto velocity = number(command, "velocity");
        if (command.numbers.at("velocity") < 0) throw std::runtime_error("Negative launch speed");
        return {"firearms", "ObjectTemplate.velocity " + velocity + "\r\n"};
    }
    if (op == "setPointProjectile") {
        const auto gravity = number(command, "gravityModifier"), lifetime = number(command, "lifetime");
        if (command.numbers.at("lifetime") <= 0) throw std::runtime_error("Invalid projectile lifetime");
        return {"projectile", "ObjectTemplate.gravityModifier " + gravity +
            "\r\nObjectTemplate.timeToLive CRD_NONE/" + lifetime + "/0/0\r\nObjectTemplate.hasOnTimeEffect " +
            flag(command, "onTimeEffect") + "\r\nObjectTemplate.invisibleAtEndEffect " + flag(command, "invisibleAtEndEffect") + "\r\n"};
    }
    throw std::runtime_error("Unsupported classic equipment operation: " + op);
}
}

std::string neoEquipmentSource(const GameModActivation& game, ModExtensionRuntime& mod) {
    Vfs files;
    game.mountShared(files);
    const auto source = files.text("objects/vehicles/land/mortar/weapons.con");
    if (!mod.handles("equipmentTemplates")) throw std::runtime_error("Missing equipmentTemplates hook");
    std::map<std::string, Change> changes;
    for (const auto& cmd : mod.dispatch("equipmentTemplates", {})) {
        auto name = cmd.strings.find("name");
        if (name == cmd.strings.end() || name->second.empty())
            throw std::runtime_error("Missing target name in equipmentTemplates");
        auto key = canonical(name->second);
        if (!changes.emplace(key, translate(cmd)).second) throw std::runtime_error("Duplicate equipment override: " + key);
    }
    if (!mod.diagnostics().empty()) throw std::runtime_error(mod.diagnostics().back());
    if (changes.empty()) throw std::runtime_error("Mod provided no equipment overrides");
    // The DC declaration is a flat run of ObjectTemplate.create blocks. Insert before
    // the next create so includes which call this script retain their active template.
    std::string result, active;
    std::set<std::string> applied;
    auto finish = [&] {
        const auto it = changes.find(active);
        if (it != changes.end()) {
            result += "\r\n" + it->second.con;
            applied.insert(active);
            changes.erase(it);
        }
    };
    std::istringstream lines(source);
    for (std::string line; std::getline(lines, line); ) {
        std::istringstream words(line);
        std::string command, type, name;
        words >> command;
        command = canonical(command);
        if (command == "objecttemplate.create") {
            finish();
            if (!(words >> type >> name)) throw std::runtime_error("Malformed equipment template declaration");
            active = canonical(name);
            if (applied.count(active)) throw std::runtime_error("Ambiguous equipment definition: " + active);
            auto it = changes.find(active);
            if (it != changes.end() && it->second.type != canonical(type))
                throw std::runtime_error("Unexpected equipment template type: " + name);
        } else if (!command.empty() && command != "rem" &&
                   (command.rfind("objecttemplate.",0) != 0 || command == "objecttemplate.active")) {
            throw std::runtime_error("Unsupported control or template selection in DC equipment source: " + command);
        }
        result += line + "\n";
    }
    finish();
    if (!changes.empty()) throw std::runtime_error("Missing DC equipment template: " + changes.begin()->first);
    return result;
}
}
