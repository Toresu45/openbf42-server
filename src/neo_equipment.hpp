// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game_mods.hpp"
#include "mod_extension.hpp"
namespace bf {
// Produce the selected DC mortar declaration with the mod's startup rules applied.
std::string neoEquipmentSource(const GameModActivation&, ModExtensionRuntime&);
}
