// SPDX-License-Identifier: GPL-3.0-or-later
#include "conquest.hpp"
#include "game_mods.hpp"
#include "input_host.hpp"
#include "mod_extension.hpp"
#include "neo_equipment.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>

namespace {
using namespace bf;
using namespace std::string_literals;
const std::array<std::string,9> simulationHooks{
    "aircraftAction", "botAircraftRoute", "equipmentTemplates", "itemDeploy",
    "projectileImpact", "projectileSpawn", "vehicleForces", "vehicleStep", "weaponLock"
};

std::string digestArgument(std::string value) {
    if (value.size() != 64 || value.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        throw std::invalid_argument("Expected a 64-digit SHA-256 digest");
    for (auto& c : value) if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
    return value;
}

std::unique_ptr<ModExtensionRuntime> loadMod(const std::filesystem::path& directory,
                                            const std::optional<std::string>& approval = {}) {
    auto runtime = ModExtensionRuntime::load(directory, approval);
    if (!runtime) throw std::runtime_error("Missing openbf42/manifest in " + directory.string());
    std::cout << "mod_api=1\nscript_sha256=" << runtime->scriptDigest() << '\n';
    for (const auto& hook : simulationHooks)
        if (runtime->handles(hook)) std::cout << "hook=" << hook << '\n';
    return runtime;
}

void inspectMod(int argc, char** argv) {
    if (argc < 3) throw std::invalid_argument("Expected mod MOD_DIR [--require-digest SHA256] [HOOK ...]");
    int pos = 3;
    std::optional<std::string> approval;
    if (pos < argc && argv[pos] == "--require-digest"s) {
        if (++pos == argc) throw std::invalid_argument("--require-digest needs a SHA-256 value");
        approval = digestArgument(argv[pos++]);
    }
    auto runtime = loadMod(argv[2], approval);
    if (pos == argc) return;
    const std::string hook = argv[pos++];
    if ((argc-pos)%3 != 0) throw std::invalid_argument("Expected --string KEY VALUE or --number KEY VALUE");
    if (std::find(simulationHooks.begin(), simulationHooks.end(), hook) == simulationHooks.end())
        throw std::invalid_argument("Unknown server hook: " + hook);
    ModExtensionEvent event;
    for (int i=pos; i<argc; i+=3) {
        const std::string type = argv[i], key = argv[i+1], value = argv[i+2];
        if (key.empty() || event.numbers.count(key) || event.strings.count(key))
            throw std::invalid_argument("Empty or duplicate event field: " + key);
        if (type == "--string") event.strings.emplace(key, value);
        else if (type == "--number") {
            std::istringstream input(value);
            double number;
            if (!(input >> number) || !input.eof() || !std::isfinite(number))
                throw std::invalid_argument("Expected a finite number for " + key);
            event.numbers.emplace(key, number);
        } else throw std::invalid_argument("Expected --string or --number");
    }
    if (!runtime->handles(hook)) throw std::runtime_error("Selected mod does not export " + hook);
    for (const auto& command : runtime->dispatch(hook, event)) {
        std::cout << "command=" << std::quoted(command.strings.at("op"));
        for (const auto& [key, value] : command.strings)
            if (key != "op") std::cout << ' ' << key << '=' << std::quoted(value);
        for (const auto& [key, value] : command.numbers)
            std::cout << ' ' << key << '=' << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
        std::cout << '\n';
    }
    if (!runtime->diagnostics().empty()) throw std::runtime_error(runtime->diagnostics().back());
}

void inspectRound(int argc, char** argv) {
    bool extensions = false;
    std::optional<std::string> approval;
    if (argc == 6 && argv[5] == "--extensions"s) extensions = true;
    else if (argc == 8 && argv[5] == "--extensions"s && argv[6] == "--require-digest"s) {
        extensions = true;
        approval = digestArgument(argv[7]);
    } else if (argc != 5) {
        throw std::invalid_argument("Expected round DATA_DIR MOD MAP [--extensions [--require-digest SHA256]]");
    }
    const auto game = GameModCatalog::discover(argv[2]).activate(argv[3]);
    const auto map = canonical(argv[4]);
    const auto levels = game.levelArchives();
    const auto found = std::find_if(levels.begin(), levels.end(), [&](const auto& path) {
        return canonical(path.stem().string()) == map;
    });
    if (found == levels.end()) throw std::runtime_error("Map missing from selected mod: " + map);
    Vfs files;
    files.levelScriptMode.role = LevelScriptMode::Role::Server;
    game.mountLevel(files, *found);
    const ConquestState round(ConquestCatalog::load(files, files.levelPrefix()));
    std::cout << "mod=" << game.mod().id << "\nmap=" << map << "\ncontrol_points=" << round.points().size()
              << "\naxis_tickets=" << round.tickets()[1] << "\nallied_tickets=" << round.tickets()[2] << '\n';
    if (extensions) loadMod(game.mod().directory, approval);
    else std::cout << "mod_api=off\n";
}
}

int main(int argc, char** argv) try {
    const std::string command = argc > 1 ? argv[1] : "";
    if (command == "round") inspectRound(argc, argv);
    else if (command == "mod") inspectMod(argc, argv);
    else if (command == "mod-digest" && argc == 3)
        std::cout << ModExtensionRuntime::inspectDigest(argv[2]) << '\n';
    else if (command == "neo-equipment-con" && (argc == 3 || argc == 5)) {
        std::optional<std::string> approval;
        if (argc == 5) {
            if (std::string(argv[3]) != "--require-digest") throw std::invalid_argument("Expected --require-digest SHA256");
            approval = digestArgument(argv[4]);
        }
        auto game = GameModCatalog::discover(argv[2]).activate("DC_Neo");
        auto mod = ModExtensionRuntime::load(game.mod().directory, approval);
        if (!mod) throw std::runtime_error("DC_Neo has no extension manifest");
        std::cout << neoEquipmentSource(game, *mod);
    }
    else if (command == "input-host" && argc == 2) bf::net::runInputHost();
    else throw std::invalid_argument("See openbf42-server --help for the supported commands.");
    return 0;
} catch (const std::exception& error) {
    std::cerr << "openbf42-server: " << error.what() << '\n';
    return 1;
}
